#include "OldMarks.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace race {
namespace {

struct Rand {
  uint32_t x;
  float operator()() {  // 0..1
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return float(x >> 8) / 16777216.f;
  }
  float in(float a, float b) { return a + (b - a) * (*this)(); }
};

constexpr float kStep = 0.8f;  // m between points
constexpr float kFront = 1.3f, kHalfTrack = 0.77f;

}  // namespace

void layOldMarks(const Track& t, const RacingLine& line, uint32_t seed, const std::function<void(const MarkPoint&)>& pen) {
  if (t.roadSurface() != SurfaceType::Tarmac || t.length() < 200.f) return;
  const float L = t.length(), dS = 4.f;
  const int n = int(L / dS);
  auto wrap = [&](float s) { s = std::fmod(s, L); return s < 0 ? s + L : s; };
  auto at = [&](float s) {
    s = wrap(s);
    const V3 c = t.centre(s);
    const float h = t.heading(s), l = line.lateral(s);
    return V3{c.x - std::sin(h) * l, c.y + std::cos(h) * l, 0.f};
  };
  auto way = [&](float s) { const V3 a = at(s - 3.f), b = at(s + 3.f); return std::atan2(b.y - a.y, b.x - a.x); };
  auto turn = [](float a) { return std::remainder(a, 6.2831853f); };
  std::vector<float> bend(size_t(n), 0.f);
  for (int i = 0; i < n; ++i) bend[size_t(i)] = turn(way(float(i) * dS + 8.f) - way(float(i) * dS - 8.f)) / 16.f;

  // one tyre's mark, or a lift of the pen where there is none to leave
  auto touch = [&](int wheel, V3 centre, float yaw, float dark) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float fx = wheel < 2 ? kFront : -kFront, fy = wheel % 2 ? -kHalfTrack : kHalfTrack;
    MarkPoint m{wheel, dark > 0.f, {centre.x + c * fx - s * fy, centre.y + s * fx + c * fy, 0.f}, {-s, c, 0.f}, {0, 0, 1}, dark, false};
    if (m.on) {
      const TrackHit h = t.query(m.at.x, m.at.y);
      // (nothing goes through a wall)
      if (std::fabs(h.lateral) > t.barrier(h.lateral) - 1.0f || h.type == SurfaceType::Wall) m.on = false;
      m.at.z = h.height;
      m.up = h.normal;
      m.soil = h.type == SurfaceType::Grass || h.type == SurfaceType::Gravel;
    }
    pen(m);
    return m.on;
  };
  auto lift = [&] { for (int w = 0; w < 4; ++w) pen({w, false, {}, {0, 1, 0}, {0, 0, 1}, 0.f, false}); };

  // wheels by a bit each, sliding along a path that keeps `follow` of the line's turning
  auto slide = [&](float s, float aside, int wheels, float length, float follow, float dark, float step = kStep) {
    V3 p = at(s);
    float yaw = way(s);
    p.x -= std::sin(yaw) * aside; p.y += std::cos(yaw) * aside;
    lift();
    for (float d = 0; d < length; d += step) {
      // (in long pieces: from next to nothing at the first point to the same at the last, or it would start and stop at an edge)
      const float ends = step > kStep ? std::max(0.01f, std::min({1.f, d / (2.f * step), (std::floor((length - 0.01f) / step) * step - d) / (2.f * step)}))
                                      : std::min({1.f, d / 3.f, (length - d) / 4.f});
      bool any = false;
      for (int w = 0; w < 4; ++w) any |= touch(w, p, yaw, wheels >> w & 1 ? dark * std::max(ends, 0.f) : 0.f);
      if (!any && d > 4.f) break;
      yaw += follow * turn(way(s + d + step) - way(s + d));
      p.x += std::cos(yaw) * step; p.y += std::sin(yaw) * step;
    }
    lift();
  };
  auto spin = [&](float s, float aside, float speed, float rate, float dark) {
    V3 p = at(s);
    const float go = way(s);
    p.x -= std::sin(go) * aside; p.y += std::cos(go) * aside;
    float yaw = go, v = speed;
    lift();
    while (v > 1.5f) {
      const float dt = kStep / v, off = std::fabs(std::sin(yaw - go));
      bool any = off < 0.14f;
      for (int w = 0; w < 4; ++w) any |= touch(w, p, yaw, off < 0.14f ? 0.f : dark * std::min(1.f, 0.4f + off));
      if (!any) break;
      p.x += std::cos(go) * kStep; p.y += std::sin(go) * kStep;
      yaw += rate * std::min(1.f, 0.25f + (speed - v) / (0.35f * speed)) * dt;
      v -= 0.9f * 9.81f * dt;
    }
    lift();
  };

  // the corners: where the line bends tighter than 140 m
  Rand r{seed * 2654435761u | 1u};
  const float tight = 1.f / 140.f;
  int from = 0;
  while (from < n && std::fabs(bend[size_t(from)]) > tight) ++from;
  float fast = 60.f, since = 0.f;  // (speed out of the last corner, and how far back it was)
  for (int k = 0; k < n; ++k) {
    const int i = (from + k) % n;
    since += dS;
    if (std::fabs(bend[size_t(i)]) <= tight) continue;
    int j = k, top = k;
    while (j < n && std::fabs(bend[size_t((from + j) % n)]) > tight) {
      if (std::fabs(bend[size_t((from + j) % n)]) > std::fabs(bend[size_t((from + top) % n)])) top = j;
      ++j;
    }
    const float sIn = wrap(float(from + k) * dS), sTop = wrap(float(from + top) * dS), sharp = bend[size_t((from + top) % n)];
    const float vTop = std::sqrt(14.f / std::fabs(sharp)), vIn = std::min(70.f, std::sqrt(fast * fast + 2.f * 5.f * since));
    const float lose = vIn - vTop;
    fast = vTop; since = 0.f;
    // tyres pressed hard through it, near their limit: long faint arcs side by side, some crossing, that keep most of the
    // bend; one side's pair (the outer) or the rear's (how many and how dark: priors, after photographs of club circuits)
    for (int m = std::clamp(int(3.f + 0.5f * lose + 2.f * r()), 3, 14); m > 0; --m) {
      const int outer = sharp > 0.f ? 2 | 8 : 1 | 4;
      const float dark = 0.14f + 0.40f * r() * r();
      slide(sTop + r.in(-34.f, 16.f), r.in(-2.6f, 2.6f), r() < 0.65f ? outer : 12, r.in(16.f, 46.f), r.in(0.86f, 1.10f), dark);
    }
    if (lose > 4.f) {
      const float zone = (vIn * vIn - vTop * vTop) / (2.f * 11.f);
      // locked into it: most often the one inside front, light on its feet
      const int inner = sharp > 0.f ? 1 : 2;
      for (int m = std::min(9, int(lose / 4.f + r())); m > 0; --m) {
        const float back = r(), dark = 0.12f + 0.5f * r() * r();
        slide(sIn - zone * back * back + r.in(0.f, 12.f), r.in(-1.3f, 1.3f), r() < 0.55f ? inner : 3, r.in(7.f, 38.f), r.in(0.5f, 0.95f), dark);
      }
      // the driven pair, out of it
      for (int m = int(3.f * r()); m > 0; --m) slide(sTop + r.in(0.f, 10.f), r.in(-0.8f, 0.8f), 12, r.in(8.f, 26.f), r.in(0.90f, 1.0f), 0.10f + 0.3f * r());
      if (r() < 0.45f) slide(sIn + r.in(-12.f, 6.f), r.in(-1.f, 1.f), 15, r.in(35.f, 60.f), 0.25f, r.in(0.2f, 0.45f));  // on, straight
      for (int m = int(lose / 14.f + r()); m > 0; --m)
        spin(sTop + r.in(-14.f, 14.f), r.in(-1.5f, 1.5f), std::min(vTop, 34.f) * r.in(0.65f, 1.f), (sharp > 0.f ? 1.f : -1.f) * r.in(1.6f, 3.6f), r.in(0.2f, 0.6f));
    }
    k = j;
  }
  // everywhere, the straights too: cars gathered up, swerved, braked from speed: long pairs or single lines that drift across the
  // line, most faint, one in five dark (one every 34 m, how long and how dark: priors, after the pictures 09, 11 and 12)
  // (a street, driven all year by everybody, has twice as many, longer and more of them dark: a prior, after pair 05 of the third set)
  const bool street = t.kind() == TrackKind::Street;
  for (int m = int(L / (street ? 17.f : 34.f)); m > 0; --m) {
    const float across = r.in(-3.2f, 3.2f), dark = street ? 0.16f + 0.50f * std::pow(r(), 2.f) : 0.10f + 0.42f * std::pow(r(), 3.f);
    const int wheels = r() < 0.45f ? 12 : r() < 0.5f ? 1 | 4 : 2 | 8;
    slide(L * r(), across, wheels, street ? r.in(18.f, 80.f) : r.in(14.f, 60.f), r.in(0.80f, 1.20f), dark, street ? 3.f * kStep : kStep);  // (nearly straight: longer pieces do, but under the 3 m the pen takes for a jump)
  }
  // and the grid, where they leave from (Field::gridSlot: 10 m before the line, 8 m apart, 2.5 m either side)
  for (int slot = 0; slot < 12; ++slot)
    for (int m = 0; m < 2; ++m) {
      const float s = L - 10.f - 8.f * float(slot) + r.in(-1.f, 1.f);
      slide(s, (slot % 2 ? -2.5f : 2.5f) - line.lateral(wrap(s)) + r.in(-0.25f, 0.25f), 12, r.in(5.f, 14.f), 1.f, r.in(0.25f, 0.6f));
    }
}

}  // namespace race
