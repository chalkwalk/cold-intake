#include "Wake.h"
#include "vehicle/RaceCar.h"
#include "Track.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kG = 9.81f, kStep = 1.f / 120.f, kShown = 0.42f;
constexpr size_t kAll = size_t(Wake::kN) * Wake::kN;
}  // namespace

float Wake::highest() const { return h_.empty() ? 0.f : *std::max_element(h_.begin(), h_.end()); }

// the window's corner to (x0, y0): what it still covers goes with it, and the depth is asked for only where it is new
void Wake::move(const Track& t, int x0, int y0) {
  const bool fresh = h_.size() != kAll;
  const int per = int(std::lround(1.f / kCell)), dx = (x0 - x0_) * per, dy = (y0 - y0_) * per;
  auto shift = [&](std::vector<float>& a, float fill) {
    tmp_.assign(kAll, fill);
    if (!fresh)
      for (int j = std::max(0, -dy); j < std::min(kN, kN - dy); ++j)
        for (int i = std::max(0, -dx); i < std::min(kN, kN - dx); ++i) tmp_[size_t(j * kN + i)] = a[size_t((j + dy) * kN + i + dx)];
    a.swap(tmp_);
  };
  shift(h_, 0.f); shift(v_, 0.f); shift(sunk_, 0.f); shift(foam_, 0.f); shift(depth_, -1.f);
  cut_.assign(kAll, 1e9f);
  x0_ = x0; y0_ = y0;
  for (int j = 0; j < kN; ++j)
    for (int i = 0; i < kN; ++i) {
      float& d = depth_[size_t(j * kN + i)];
      if (d >= 0.f) continue;
      const TrackHit q = t.query(float(x0) + (float(i) + 0.5f) * kCell, float(y0) + (float(j) + 0.5f) * kCell);
      d = std::max(q.water, q.bog);
    }
}

void Wake::step(const Track& t, const RaceCar& car, float dt) {
  if (!t.trail()) { pool_ = -1; return; }
  const V3 p = car.pos();
  const float s = t.query(p.x, p.y).s;
  int at = -1;
  const auto& parts = t.trailParts();
  for (size_t k = 0; k < parts.size(); ++k)
    if (parts[k].pool() && s > parts[k].s0 - 7.f && s < parts[k].s1 + 7.f) at = int(k);
  if (at != pool_) { h_.clear(); left_ = 0.f; }
  pool_ = at;
  if (at < 0) return;
  mud_ = parts[size_t(at)].kind == TrailPart::Bog;
  level_ = t.fordLevel(parts[size_t(at)]);
  const int half = int(kN * kCell) / 2, x0 = int(std::lround(p.x)) - half, y0 = int(std::lround(p.y)) - half;
  const bool first = h_.size() != kAll;
  if (first || x0 != x0_ || y0 != y0_) move(t, x0, y0);

  // what the car holds down in each cell: its body from the floor, and its wheels
  const M3 R = car.rot().toMat3();
  const RaceCarSpec& sp = car.spec();
  const float floorUp = floorOf(sp), hx = 0.5f * sp.boxSize.x, hy = 0.5f * sp.boxSize.y;
  std::fill(cut_.begin(), cut_.end(), 1e9f);
  for (int j = 0; j < kN; ++j)
    for (int i = 0; i < kN; ++i) {
      const size_t k = size_t(j * kN + i);
      const V3 q{float(x0_) + (float(i) + 0.5f) * kCell - p.x, float(y0_) + (float(j) + 0.5f) * kCell - p.y, 0.f};
      const float x = dot(q, R.col(0)), y = dot(q, R.col(1));
      float b = 0.f;
      if (std::fabs(x) < hx + 0.2f && std::fabs(y) < hy + 0.2f && depth_[k] > 0.f) {
        const float share = std::clamp((hx + 0.12f - std::fabs(x)) / kCell, 0.f, 1.f) * std::clamp((hy + 0.12f - std::fabs(y)) / kCell, 0.f, 1.f);
        const float under = p.z + R.col(0).z * x + R.col(1).z * y + floorUp - sp.cgHeight;
        b = share * std::clamp(level_ - under, 0.f, 0.6f);
        if (std::fabs(x) < hx - 0.15f && std::fabs(y) < hy - 0.15f && car.flooded() < 0.9f) cut_[k] = under - level_ - 0.02f;
        for (int w = 0; w < 4; ++w) {
          const V3 c = car.wheel(w).centre;
          const float wx = std::fabs(x - dot(V3{c.x - p.x, c.y - p.y, 0.f}, R.col(0))), wy = std::fabs(y - dot(V3{c.x - p.x, c.y - p.y, 0.f}, R.col(1)));
          if (wx < sp.tyre.radius && wy < 0.2f) b = std::max(b, 0.7f * std::clamp(level_ - (c.z - sp.tyre.radius), 0.f, 0.6f));
        }
      }
      if (first) sunk_[k] = b;  // (it was standing here)
      if (depth_[k] > 0.02f) h_[k] += kShown * (b - sunk_[k]);
      sunk_[k] = b;
    }

  left_ = std::min(left_ + dt, 4.f * kStep);
  const float damp = mud_ ? 14.f : 0.5f, wave = (mud_ ? 0.05f : 1.f) * kG / (kCell * kCell);
  while (left_ >= kStep) {
    left_ -= kStep;
    for (int j = 1; j < kN - 1; ++j)
      for (int i = 1; i < kN - 1; ++i) {
        const size_t k = size_t(j * kN + i);
        if (depth_[k] <= 0.02f) { h_[k] = v_[k] = 0.f; continue; }
        // (a dry neighbour gives the wave back: it stands as high as this cell)
        auto by = [&](size_t n) { return depth_[n] > 0.02f ? h_[n] : h_[k]; };
        const float lap = by(k - 1) + by(k + 1) + by(k - size_t(kN)) + by(k + size_t(kN)) - 4.f * h_[k];
        v_[k] += kStep * (wave * std::min(depth_[k], 1.f) * lap - damp * v_[k]);
      }
    // what the coarse cells cannot carry is lost: each cell's speed drawn toward its neighbours' (a prior; long waves hardly notice)
    tmp_ = v_;
    for (int j = 1; j < kN - 1; ++j)
      for (int i = 1; i < kN - 1; ++i) {
        const size_t k = size_t(j * kN + i);
        if (depth_[k] > 0.02f) v_[k] += 0.05f * (tmp_[k - 1] + tmp_[k + 1] + tmp_[k - size_t(kN)] + tmp_[k + size_t(kN)] - 4.f * tmp_[k]);
      }
    for (int j = 0; j < kN; ++j)
      for (int i = 0; i < kN; ++i) {
        const size_t k = size_t(j * kN + i);
        const int edge = std::min({i, j, kN - 1 - i, kN - 1 - j});  // (nothing comes back from the window's edge)
        const float keep = edge >= 8 ? 1.f : 0.90f + 0.0125f * float(edge);
        v_[k] *= keep;
        h_[k] = edge == 0 ? 0.f : std::clamp((h_[k] + kStep * v_[k]) * keep, -0.35f, 0.45f);
      }
  }
  for (int j = 1; j < kN - 1; ++j)
    for (int i = 1; i < kN - 1; ++i) {
      const size_t k = size_t(j * kN + i);
      const float steep = std::hypot(h_[k + 1] - h_[k - 1], h_[k + size_t(kN)] - h_[k - size_t(kN)]) / (2.f * kCell);
      foam_[k] = mud_ ? 0.f : std::min(foam_[k] * (1.f - std::min(0.9f * dt, 1.f)) + 3.f * dt * std::max(steep - 0.20f, 0.f), 1.f);
    }
}

}  // namespace race
