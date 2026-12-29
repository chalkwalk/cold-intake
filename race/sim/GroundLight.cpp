#include "GroundLight.h"
#include <algorithm>
#include <cmath>
#include "Standing.h"
#include "Threads.h"
#include "Track.h"

namespace race {

V3 GroundLight::albedo(SurfaceType t, bool stage, float verge, bool street) {
  constexpr V3 kTarmac{0.090f, 0.091f, 0.090f}, kGrass{0.072f, 0.096f, 0.030f}, kTrap{0.292f, 0.240f, 0.167f}, kStage{0.235f, 0.194f, 0.137f},
      kWood{0.139f, 0.118f, 0.058f}, kConcrete{0.318f, 0.296f, 0.252f};
  // (a street's old tarmac is drawn paler and warmer than a circuit's: measured off the picture at the Harbour, 2026-12-28. A circuit's came
  // out at 0.11, 0.10, 0.09)
  constexpr V3 kStreet{0.161f, 0.150f, 0.133f};
  if (street && !stage && t == SurfaceType::Tarmac) return kStreet;
  if (stage && t == SurfaceType::Tarmac) return kTarmac * (1.f - verge) + kWood * verge;
  if (stage && t != SurfaceType::Snow && t != SurfaceType::DeepSnow) return kStage * (1.f - verge) + kWood * verge;
  switch (t) {
    case SurfaceType::Snow: case SurfaceType::DeepSnow: return {0.62f, 0.64f, 0.67f};  // (clean snow gives back 0.8 to 0.9; a road's, driven on, less: a prior)
    case SurfaceType::Grass: return kGrass;
    case SurfaceType::Gravel: case SurfaceType::Sand: return kTrap;
    case SurfaceType::Mud: return {0.062f, 0.044f, 0.029f};
    case SurfaceType::Painted: return {0.045f, 0.125f, 0.060f};
    case SurfaceType::Dirt: return kWood;
    case SurfaceType::Kerb: case SurfaceType::Wall: case SurfaceType::Rock: return kConcrete;
    default: return kTarmac;
  }
}

float GroundLight::sunned(const Standing* st, V3 p, V3 sun, V3 car, V3 fwd, float hx, float hy, float high) {
  const float flat = std::hypot(sun.x, sun.y);
  if (sun.z <= 0.f) return 0.f;
  if (flat < 1e-3f) return 1.f;
  const float dx = sun.x / flat, dy = sun.y / flat, slope = sun.z / flat;
  // the car itself: where the ray crosses its box in plan
  const V3 d = p - car;
  const float ox = d.x * fwd.x + d.y * fwd.y, oy = -d.x * fwd.y + d.y * fwd.x, rx = dx * fwd.x + dy * fwd.y, ry = -dx * fwd.y + dy * fwd.x;
  float in = 0.f, out = 1e9f;
  for (auto [o, r, h] : {std::array<float, 3>{ox, rx, hx}, std::array<float, 3>{oy, ry, hy}}) {
    if (std::fabs(r) < 1e-5f) { if (std::fabs(o) > h) out = -1.f; continue; }
    const float a = (-h - o) / r, b = (h - o) / r;
    in = std::max(in, std::min(a, b)); out = std::min(out, std::max(a, b));
  }
  if (out > in && slope * in < high) return 0.f;
  if (!st) return 1.f;
  return st->meets(p + V3{0, 0, 1.0f}, dx, dy, slope, std::min(120.f, 45.f / slope)) < 0.f ? 1.f : 0.f;
}

GroundLight GroundLight::at(const Track& t, const Standing* st, V3 car, V3 fwd, float hx, float hy, float high, V3 sun, float sunLit, float skyLit, float wet) {
  GroundLight g;
  const float n = std::max(std::hypot(fwd.x, fwd.y), 1e-3f);
  const V3 f{fwd.x / n, fwd.y / n, 0.f}, l{-f.y, f.x, 0.f};
  for (int k = 0; k < 4; ++k) {
    const V3 way = k == 0 ? f : k == 1 ? f * -1.f : k == 2 ? l : l * -1.f, side = k < 2 ? l : f;
    const float half = k < 2 ? hx : hy, along = k < 2 ? hy : hx;
    V3 sum{};
    // six places from 0.6 to 3 m off: most of what a sill or a door sees of the ground
    for (int i = 0; i < 6; ++i) {
      const float off = half + (i < 3 ? 0.6f : 2.4f), to = along * 0.7f * float(i % 3 - 1);
      const V3 q = car + way * off + side * to;
      const TrackHit h = t.query(q.x, q.y);
      const V3 at{q.x, q.y, h.height};
      sum = sum + albedo(h.type, h.stage, h.verge, t.kind() == TrackKind::Street) * (skyLit + (sunLit > 0.f ? sunLit * sunned(st, at, sun, {car.x, car.y, h.height}, f, hx, hy, high) : 0.f));
    }
    g.side[size_t(k)] = sum * ((1.f - 0.33f * wet) / 6.f);
  }
  return g;
}

GroundMap::GroundMap(const Track& t, int n_, float x, float y, float s) : n(n_), x0(x), y0(y), side(s) {
  const size_t all = size_t(n) * size_t(n);
  colour.resize(all); height.resize(all); sun.assign(all, 1.f); sky.assign(all, 1.f); skyUp.assign(all, 1.f); round.assign(all, V3{});
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      const size_t k = size_t(j) * size_t(n) + size_t(i);
      const V3 p = at(i, j);
      const TrackHit h = t.query(p.x, p.y);
      colour[k] = GroundLight::albedo(h.type, h.stage, h.verge, t.kind() == TrackKind::Street);
      height[k] = h.height;
    }
}

namespace { constexpr int kWays = 12; float wayAt(int w) { return 6.2831853f * (float(w) + 0.5f) / float(kWays); } }

void GroundMap::open(const Standing& st) {
  // twelve ways round, how high the tallest thing stands over the horizon: a sky of even brightness gives level ground the
  // share sin^2 of what lies below that height. A crown or a fence lets some through: kSolid is a prior
  constexpr float kSolid = 0.85f, kFar = 90.f;
  constexpr int kCrew = 4;
  std::vector<Seen> part[kCrew];
  seenFrom.assign(size_t(n) * size_t(n) + 1, 0);
  auto rows = [&](int from, int to, std::vector<Seen>& out) {
    for (int j = from; j < to; ++j)
      for (int i = 0; i < n; ++i) {
        const size_t k = size_t(j) * size_t(n) + size_t(i);
        const V3 p = at(i, j);
        for (const bool up : {false, true}) {
          const float z = p.z + (up ? kUp : 0.8f);
          float hidden = 0.f;
          V3 by{};
          for (int w = 0; w < kWays; ++w) {
            const float a = wayAt(w), dx = std::cos(a), dy = std::sin(a);
            float best = 0.f, far = 0.f;
            const float* what = nullptr;
            for (float t = 0.75f * st.cell; t < kFar; t *= 1.35f) {
              const int x = int((p.x + dx * t - st.x0) / st.cell), y = int((p.y + dy * t - st.y0) / st.cell);
              if (x < 0 || y < 0 || x >= st.n || y >= st.n) break;
              const float* q = &st.rgbz[(size_t(y) * size_t(st.n) + size_t(x)) * 4];
              if ((q[3] - z) > best * t) best = (q[3] - z) / t, what = q, far = t;
            }
            if (!what) continue;
            const float share = kSolid * best * best / (1.f + best * best) / float(kWays);
            hidden += share;
            by = by + V3{what[0], what[1], what[2]} * share;
            if (!up && share > 0.002f) out.push_back({{what[0], what[1], what[2]}, share, far, (unsigned char)w}), ++seenFrom[k + 1];
          }
          (up ? skyUp : sky)[k] = 1.f - hidden;
          if (!up) round[k] = by;
        }
      }
  };
  std::vector<Worker> crew;
  for (int c = 0; c < kCrew; ++c) crew.emplace_back([&, c] { rows(n * c / kCrew, n * (c + 1) / kCrew, part[c]); });
  for (Worker& w : crew) w.join();
  seen.clear();
  for (const auto& p : part) seen.insert(seen.end(), p.begin(), p.end());
  for (size_t k = 1; k < seenFrom.size(); ++k) seenFrom[k] += seenFrom[k - 1];
  roundSun.assign(sky.size(), 0.5f);
}

void GroundMap::bounce(V3 way) {
  // a wall seen looking one way faces the other: the sun strikes it by the cosine between, against its height's sine on level ground.
  // Where the ground before it lies in shadow the wall is taken to be 0.3 lit (its top may be). A tenth comes through or round
  // whatever is lit from behind. (Both priors)
  if (way.z < 0.01f) return;
  float face[kWays];
  for (int w = 0; w < kWays; ++w) face[w] = std::min(std::max(-(std::cos(wayAt(w)) * way.x + std::sin(wayAt(w)) * way.y), 0.f) / std::max(way.z, 0.1f), 4.f);
  const float per = float(n) / side;
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      const size_t k = size_t(j) * size_t(n) + size_t(i);
      if (seenFrom[k] == seenFrom[k + 1]) continue;
      V3 all{}, lit{};
      float share = 0.f, got = 0.f;
      for (unsigned s = seenFrom[k]; s < seenFrom[k + 1]; ++s) {
        const Seen& q = seen[s];
        const float t = std::max(q.gap - 1.5f / per, 0.f) * per, a = wayAt(q.way);
        const int x = std::clamp(int(std::lround(float(i) + std::cos(a) * t)), 0, n - 1), y = std::clamp(int(std::lround(float(j) + std::sin(a) * t)), 0, n - 1);
        const float sunny = std::max(face[q.way] * (0.3f + 0.7f * sun[size_t(y) * size_t(n) + size_t(x)]), 0.1f);
        all = all + q.colour * q.share;
        lit = lit + q.colour * (q.share * (0.2f + sunny));  // (0.2: the sky's part of it)
        share += q.share;
        got += q.share * sunny;
      }
      const float bright = all.x + all.y + all.z, l = lit.x + lit.y + lit.z;
      round[k] = l > 1e-6f ? lit * (bright / l) : all;
      roundSun[k] = got / share;
    }
}

float GroundMap::openRound(float x, float y) const {
  auto one = [&](float px, float py) {
    const float u = std::clamp((px - x0) / side * float(n) - 0.5f, 0.f, float(n) - 1.001f), v = std::clamp((py - y0) / side * float(n) - 0.5f, 0.f, float(n) - 1.001f);
    const int i = int(u), j = int(v);
    const float a = u - float(i), b = v - float(j);
    auto q = [&](int c, int r) { return sky[size_t(r) * size_t(n) + size_t(c)]; };
    return (q(i, j) * (1.f - a) + q(i + 1, j) * a) * (1.f - b) + (q(i, j + 1) * (1.f - a) + q(i + 1, j + 1) * a) * b;
  };
  float sum = one(x, y);
  for (int k = 0; k < 8; ++k) {
    const float a = 0.7853982f * float(k), r = k % 2 ? 7.f : 14.f;
    sum += one(x + r * std::cos(a), y + r * std::sin(a));
  }
  return sum / 9.f;
}

void GroundMap::light(const Standing* st, V3 way, int from, int to) {
  for (int j = from; j < std::min(to, n); ++j)
    for (int i = 0; i < n; ++i) sun[size_t(j) * size_t(n) + size_t(i)] = GroundLight::sunned(st, at(i, j), way, {1e6f, 1e6f, 0}, {1, 0, 0}, 1.f, 1.f, 1.f);
}

}  // namespace race
