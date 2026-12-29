#include "DriftZones.h"
#include "vehicle/RaceCar.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kBend = 0.006f, kTight = 0.0085f;  // 1/m: a bend begins, and one tight enough to be slid (a radius under 120 m; priors)
constexpr float kEdge = 0.25f;                     // the zone's outer edge inside the tarmac's: the painted line
constexpr float kClip = 5.f;                       // a clip's length (m)
}  // namespace

DriftZones::DriftZones(const Track& t) : track_(t) {
  const float L = t.length();
  const int n = int(L / 2.f);
  auto bend = [&](int i) {
    const float s = L * float((i % n + n) % n) / float(n);
    return std::remainder(t.heading(std::fmod(s + 8.f, L)) - t.heading(std::fmod(s - 8.f + L, L)), 6.2831853f) / 16.f;
  };
  std::vector<float> k(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) k[size_t(i)] = bend(i);
  auto sign = [&](int i) { const float b = k[size_t((i % n + n) % n)]; return b > kBend ? 1 : b < -kBend ? -1 : 0; };
  int from = 0;
  while (from < n && sign(from) != 0) ++from;  // (start on a straight)
  for (int i = from; i < from + n;) {
    const int way = sign(i);
    if (way == 0) { ++i; continue; }
    int j = i, top = i;
    float most = 0.f;
    for (; j < from + n && sign(j) == way; ++j)
      if (const float b = std::fabs(k[size_t(j % n)]); b > most) { most = b; top = j; }
    const float a = 2.f * float(i), b = 2.f * float(j), m = 0.5f * (2.f * float(top) + 0.5f * (a + b));
    i = j;
    if (most < kTight || b - a < 14.f) continue;
    const float each = L / float(n) * 0.5f;  // (points are not quite 2 m apart)
    auto zone = [&](float s0, float s1, float side, bool clip) {
      s0 *= each; s1 *= each;
      if (s0 >= L) { s0 -= L; s1 -= L; }
      zones_.push_back({s0, s1, side, clip});
    };
    const float outer = -float(way), long_ = std::clamp(0.35f * (b - a), 12.f, 30.f);
    if (b - a > 90.f) zone(a + 0.12f * (b - a), a + 0.12f * (b - a) + long_, outer, false);  // (a long bend: one on the way in)
    zone(m - 0.5f * kClip, m + 0.5f * kClip, float(way), true);
    const float out = std::max(m + 8.f, b - 0.6f * long_);
    zone(out, out + long_, outer, false);
  }
  std::sort(zones_.begin(), zones_.end(), [](const DriftZone& x, const DriftZone& y) { return x.s0 < y.s0; });
  // room between one and the next, so that each is left before the next begins
  for (size_t i = 1; i < zones_.size();) {
    DriftZone& z = zones_[i];
    const float clear = zones_[i - 1].s1 + 8.f;
    if (z.s0 >= clear) { ++i; continue; }
    if (z.clip) {  // (the zone before gives way: a clip belongs at its bend's middle)
      DriftZone& was = zones_[i - 1];
      was.s1 = z.s0 - 8.f;
      if (was.s1 - was.s0 < 10.f) zones_.erase(zones_.begin() + long(i) - 1); else ++i;
      if (i > 1 && zones_[i - 1].s0 < zones_[i - 2].s1 + 8.f) --i;
    } else {
      z.s0 = clear;
      if (z.s1 - z.s0 < 10.f) zones_.erase(zones_.begin() + long(i)); else ++i;
    }
  }
  reset();
}

void DriftZones::reset() {
  score_.assign(zones_.size(), -1.f);
  at_ = last_ = -1;
  passed_ = 0;
  share_ = 0.f;
  near_ = 1e9f;
  lastLap_ = -1.f;
}

float DriftZones::along(int zone, float s) const { return std::remainder(s - zones_[size_t(zone)].s0, track_.length()); }

float DriftZones::line() const {
  float sum = 0.f;
  for (float x : score_) sum += std::max(x, 0.f);
  return passed_ > 0 ? sum / float(passed_) : 0.f;
}

bool DriftZones::update(const RaceCar& car, bool sliding) {
  if (zones_.empty()) return false;
  const float s = track_.query(car.pos().x, car.pos().y).s, half = track_.tarmacHalf();
  if (at_ < 0) {
    // the next zone to come to, from where the car stands
    float best = 1e9f;
    for (int i = 0; i < int(zones_.size()); ++i)
      if (const float d = -along(i, s); d > 3.f && d < best) { best = d; at_ = i; }
    if (at_ < 0) return false;
    const DriftZone& z = zones_[size_t(at_)];
    full_.assign(size_t((z.s1 - z.s0) / kAlong) * size_t(kWide / kAcross), 0);
    over_.assign(size_t((z.s1 - z.s0) / kAlong) * size_t(kNoGo / kAcross), 0);
    near_ = 1e9f;
  }
  const DriftZone& z = zones_[size_t(at_)];
  const float size = z.s1 - z.s0, here = along(at_, s);
  if (sliding && here > -6.f && here < size + 6.f) {
    // on the zone's own squares: x along it, y in from the tarmac's edge
    auto place = [&](V3 p) {
      const TrackHit h = track_.query(p.x, p.y);
      return V3{along(at_, h.s), half - z.side * h.lateral, 0.f};
    };
    if (z.clip) {
      const M3 R = car.rot().toMat3();
      for (float w : {-0.45f, 0.45f}) {
        const V3 p = place(car.pos() + R.col(0) * (0.5f * car.spec().boxSize.x) + R.col(1) * (w * car.spec().boxSize.y));
        if (p.x > 0.f && p.x < size) near_ = std::min(near_, std::max(p.y, 0.f));
      }
    } else {
      V3 q[4];
      static constexpr int order[4] = {0, 1, 3, 2};
      for (int i = 0; i < 4; ++i) q[i] = place(car.wheel(order[i]).contact);
      auto in = [&](float x, float y) {
        int side = 0;
        for (int i = 0; i < 4; ++i) {
          const V3 a = q[i], b = q[(i + 1) % 4];
          side += (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) > 0.f ? 1 : -1;
        }
        return side == 4 || side == -4;
      };
      auto sweep = [&](std::vector<unsigned char>& cells, float y0, int across) {
        const int m = int(cells.size()) / across;
        for (int i = 0; i < m; ++i)
          for (int j = 0; j < across; ++j)
            if (in((float(i) + 0.5f) * kAlong, y0 + (float(j) + 0.5f) * kAcross)) cells[size_t(i * across + j)] = 1;
      };
      sweep(full_, kEdge, int(kWide / kAcross));
      sweep(over_, -kNoGo, int(kNoGo / kAcross));  // (off the tarmac)
    }
  }
  if (here < size + 4.f) return false;
  if (z.clip) share_ = std::clamp((kFar - near_) / (kFar - kNear), 0.f, 1.f);
  else {
    auto share = [](const std::vector<unsigned char>& c) { return float(std::count(c.begin(), c.end(), 1)) / float(std::max<size_t>(c.size(), 1)); };
    share_ = std::max(share(full_) - share(over_), 0.f);
  }
  last_ = at_;
  if (score_[size_t(at_)] < 0.f) ++passed_;
  score_[size_t(at_)] = share_;
  at_ = -1;
  if (last_ == int(zones_.size()) - 1) {  // (round again)
    lastLap_ = passed_ == int(zones_.size()) ? line() : -1.f;
  } else if (last_ == 0 && passed_ > 1) {
    const float first = score_[0];
    score_.assign(zones_.size(), -1.f);
    score_[0] = first;
    passed_ = 1;
  }
  return true;
}

std::vector<V3> DriftZones::cones() const {
  std::vector<V3> v;
  const float half = track_.tarmacHalf(), L = track_.length();
  auto put = [&](float s, float side, float past) {
    s = std::fmod(s + L, L);
    const float h = track_.heading(s), l = side * std::min(half + past, track_.barrier(side * half) - 0.30f);
    V3 p = track_.centre(s) + V3{-std::sin(h), std::cos(h), 0.f} * l;
    p.z = track_.query(p.x, p.y).height;
    v.push_back(p);
  };
  for (const DriftZone& z : zones_) {
    if (z.clip) { put(0.5f * (z.s0 + z.s1), z.side, 0.35f); continue; }
    put(z.s0, z.side, kNoGo + 0.25f);
    put(z.s1, z.side, kNoGo + 0.25f);
  }
  return v;
}

std::vector<float> DriftZones::paint() const {
  std::vector<float> v;
  const float half = track_.tarmacHalf(), L = track_.length();
  for (const DriftZone& z : zones_) {
    // a point x along the zone and y in from the tarmac's edge, on the road
    auto at = [&](float x, float y) {
      const float s = std::fmod(z.s0 + x + L, L), h = track_.heading(s);
      V3 p = track_.centre(s) + V3{-std::sin(h), std::cos(h), 0.f} * (z.side * (half - y));
      p.z = track_.query(p.x, p.y).height + 0.010f;
      return p;
    };
    const float kind = z.clip ? -1.f : 1.f;
    auto quad = [&](V3 a, V3 b, V3 c, V3 d) {
      for (const V3& p : {a, b, c, a, c, d}) v.insert(v.end(), {p.x, p.y, p.z, 1.f, 2.f, kind});
    };
    // a band from (x0, y0) to (x1, y1), in pieces short enough to lie on the road; w: its half width, along x or across
    auto band = [&](float x0, float y0, float x1, float y1, float wx, float wy) {
      const int n = std::max(1, int(std::ceil(std::hypot(x1 - x0, y1 - y0))));
      for (int i = 0; i < n; ++i) {
        const float a = float(i) / float(n), b = float(i + 1) / float(n);
        const float xa = x0 + (x1 - x0) * a, xb = x0 + (x1 - x0) * b, ya = y0 + (y1 - y0) * a, yb = y0 + (y1 - y0) * b;
        quad(at(xa - wx, ya - wy), at(xa + wx, ya + wy), at(xb + wx, yb + wy), at(xb - wx, yb - wy));
      }
    };
    const float l = z.s1 - z.s0, y0 = kEdge + 0.12f, y1 = z.clip ? 1.0f : kEdge + kWide, w = 0.06f;
    band(0, y0, l, y0, 0, w);
    band(0, y1, l, y1, 0, w);
    band(w, y0, w, y1, w, 0);
    band(l - w, y0, l - w, y1, w, 0);
    // and stripes across it
    const float lean = y1 - y0, each = z.clip ? 1.0f : 3.0f, thick = z.clip ? 0.16f : 0.12f;
    for (float x = 0.4f * each; x + lean < l; x += each) band(x, y0, x + lean, y1, thick, 0);
  }
  return v;
}

}  // namespace race
