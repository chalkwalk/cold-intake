#include "EchoWalls.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include "Scenery.h"
#include "Terrain.h"
#include "Track.h"

namespace race {

float EchoWalls::high(const std::string& p) {
  // (the walls' heights in scenery.glb; a stand's people and its slope scatter: its back wall and roof edge alone, a prior)
  if (p == "pits") return 7.5f;
  if (p == "stand") return 4.f;
  if (p == "tower") return 16.f;
  if (p == "hotel") return 53.f;
  if (p == "block_a") return 19.8f;
  if (p == "block_b") return 31.f;
  if (p == "block_c") return 11.7f;
  if (p == "block_d") return 16.6f;
  if (p == "block_e") return 25.9f;
  if (p == "hangar") return 14.f;
  if (p == "truck") return 4.3f;
  return 0.f;
}

EchoWalls::EchoWalls(const Track&, const std::vector<SceneryInstance>& all) {
  for (const SceneryInstance& in : all) {
    const float h = high(in.part);
    if (h <= 0.f) continue;
    const Footprint f = in.part == "truck" ? Footprint{8.f, 1.3f} : sceneryFootprint(in.part);
    if (f.halfX <= 0.f) continue;
    const V3 ax{std::cos(in.yaw), std::sin(in.yaw), 0};
    box_.push_back({{in.pos.x, in.pos.y, 0}, ax, {-ax.y, ax.x, 0}, f.halfX * in.scale * in.stretchX, f.halfY * in.scale, h * in.scale});
  }
}

const EchoWalls& EchoWalls::of(int layout) {
  static std::mutex m;
  static std::map<int, EchoWalls> kept;
  std::lock_guard<std::mutex> hold(m);
  const auto it = kept.find(layout);
  if (it != kept.end()) return it->second;
  const LaidOut& laid = laidOut(layout);
  return kept.emplace(layout, laid.track.kind() == TrackKind::Rally ? EchoWalls{} : EchoWalls(laid.track, laid.things)).first->second;
}

es::EchoSet EchoWalls::from(const Track& t, V3 car, V3 ear, V3 fwd, int most) const {
  struct Face { V3 out; float d, share, high; int id; };  // its way out, how far the car is before it
  struct Heard { V3 at; float much, d, above; int id; };
  Face near[12];
  int n = 0;
  const auto add = [&](const Face& f) {
    if (n < 12) { near[n++] = f; return; }
    Face* w = std::max_element(near, near + n, [](const Face& a, const Face& b) { return a.d < b.d; });
    if (f.d < w->d) *w = f;
  };
  const V3 p{car.x, car.y, 0}, to{ear.x - car.x, ear.y - car.y, 0};  // (from the car to the ear)
  const float len2 = std::max(std::hypot(fwd.x, fwd.y), 1e-3f);
  const V3 f{fwd.x / len2, fwd.y / len2, 0}, l{-f.y, f.x, 0};
  // the concrete along the road
  if (t.kind() == TrackKind::Street || t.kind() == TrackKind::Speedway) {
    const TrackHit q = t.query(car.x, car.y);
    const float side = q.lateral >= 0.f ? 1.f : -1.f;
    const V3 left = q.inward * -side;
    if (dot(left, left) > 0.5f)
      for (float s : {1.f, -1.f}) {
        if (t.kind() == TrackKind::Speedway && s * t.outerSide() <= 0.f) continue;  // (a wall on its outside only)
        const float d = t.barrier(s) - s * q.lateral;
        if (d > 0.5f && d < kFar && d + dot(to, left * -s) > 0.3f) add({left * -s, d, 1.f, 1.1f, s > 0.f ? 1 : 2});
      }
  }
  for (size_t i = 0; i < box_.size(); ++i) {
    const Box& b = box_[i];
    const V3 r = p - b.at;
    if (dot(r, r) > (kFar + b.hx + b.hy) * (kFar + b.hx + b.hy)) continue;
    const float x = dot(r, b.ax), y = dot(r, b.ay);
    const auto face = [&](V3 out, V3 side, float before, float along, float half, int k) {
      const float ears = before + dot(to, out);
      if (before < 0.5f || before > kFar || ears < 0.3f) return;
      along += dot(to, side) * before / (before + ears);  // (it comes off the face where the angles in and out are the same)
      // (what it gives back comes off a patch the first Fresnel zone wide, for 300 Hz: past the corner it dies over as much)
      const float zone = std::sqrt(0.57f * before), u = std::clamp((half - std::fabs(along)) / (2.f * zone) + 0.5f, 0.f, 1.f);
      const float share = u * u * (3.f - 2.f * u) * std::clamp((kFar - before) / 20.f, 0.f, 1.f);
      if (share > 0.01f) add({out, before, share, b.high, 8 + int(i) * 4 + k});
    };
    face(b.ax, b.ay, x - b.hx, y, b.hy, 0);
    face(b.ax * -1.f, b.ay, -x - b.hx, y, b.hy, 1);
    face(b.ay, b.ax, y - b.hy, x, b.hx, 2);
    face(b.ay * -1.f, b.ax, -y - b.hy, x, b.hx, 3);
  }
  // one behind another gives nothing back over the nearer one's roof
  const auto hidden = [&](const Face& a) {
    for (int j = 0; j < n; ++j) {
      const Face& b = near[j];
      if (b.d < a.d - 1.f && b.high >= 0.5f * a.high && b.share > 0.5f && dot(a.out, b.out) > 0.9f) return true;
    }
    return false;
  };
  Heard all[64];
  int m = 0;
  const auto hear = [&](V3 at, float much, float d, float high, int id) {
    if (m < 64 && much > 0.02f) all[m++] = {at, much, d, 343.f * d / (2.f * high * high), id};
  };
  bool hides[12];
  for (int i = 0; i < n; ++i) hides[i] = hidden(near[i]);
  for (int i = 0; i < n; ++i) {
    if (hides[i]) continue;
    const Face& a = near[i];
    hear(a.out * (-2.f * a.d), kGivesBack * a.share, a.d, a.high, a.id * 64);
    // and across to one that faces it, back, and across once more
    for (int j = 0; j < n; ++j) {
      const Face& b = near[j];
      if (j == i || hides[j] || dot(a.out, b.out) > -0.95f) continue;
      const float wide = a.d + b.d, low = std::min(a.high, b.high);
      float much = kGivesBack * a.share;
      V3 at = a.out * (-2.f * a.d);
      for (int k = 2; k <= 4; ++k) {
        const Face& c = k % 2 == 0 ? b : a;
        much *= kGivesBack * c.share;
        // (each turn takes it twice the street's width further to the other side)
        at = c.out * (-2.f * (k % 2 == 0 ? (float(k) / 2.f) * wide : float(k / 2) * wide + a.d));
        hear(at, much, wide, low, (a.id * 64 + k) ^ (b.id << 18));
      }
    }
  }
  for (int i = 0; i < m; ++i) all[i].at = all[i].at - to;  // (as they lie from the ear)
  const auto level = [](const Heard& h) { return h.much / std::max(len(h.at), 1.f); };
  std::sort(all, all + m, [&](const Heard& a, const Heard& b) { return level(a) > level(b); });
  es::EchoSet out;
  for (int i = 0; i < m && out.n < std::min(most, es::EchoSet::kMost); ++i) {
    es::Echo e;
    e.id = all[i].id;
    e.x = dot(all[i].at, f); e.y = dot(all[i].at, l);
    e.much = all[i].much; e.above = std::min(all[i].above, 4000.f);
    out.e[out.n++] = e;
  }
  return out;
}

}  // namespace race
