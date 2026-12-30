#include "Television.h"
#include "EchoWalls.h"
#include "Terrain.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {

constexpr float kMastClear = 10.f;  // m, from a lens to the nearest mast: 1 to 2 m of picture across there, four masts' widths and more (a prior)

// how high something stands that hides a car; 0: nothing to speak of
float hides(const std::string& p) {
  if (const float h = EchoWalls::high(p); h > 0.f) return p == "stand" ? 11.f : p == "pits" ? 9.f : h;
  if (p == "marquee") return 5.f;
  if (p == "kiosk" || p == "shelter" || p == "marshal" || p == "gazebo" || p == "column") return 3.f;
  return p.rfind("parked", 0) == 0 ? 1.6f : 0.f;
}

// the line from a to b, against a box on the ground
bool through(const SceneryInstance& in, float high, V3 a, V3 b) {
  const Footprint f = in.part == "truck" ? Footprint{8.f, 1.3f} : sceneryFootprint(in.part);
  if (f.halfX <= 0.f) return false;
  const float c = std::cos(in.yaw), sn = std::sin(in.yaw);
  auto own = [&](V3 p) { const float x = p.x - in.pos.x, y = p.y - in.pos.y; return V3{x * c + y * sn, -x * sn + y * c, p.z - in.pos.z}; };
  const V3 p = own(a), q = own(b);
  float t0 = 0.f, t1 = 1.f;
  auto slab = [&](float from, float to, float lo, float hi) {
    const float d = to - from;
    if (std::fabs(d) < 1e-6f) { if (from < lo || from > hi) t1 = -1.f; return; }
    const float u = (lo - from) / d, v = (hi - from) / d;
    t0 = std::max(t0, std::min(u, v)), t1 = std::min(t1, std::max(u, v));
  };
  const float x = f.halfX * in.stretchX * in.scale + 0.5f, y = f.halfY * in.scale + 0.5f;
  slab(p.x, q.x, -x, x), slab(p.y, q.y, -y, y), slab(p.z, q.z, -5.f, high * in.scale);
  return t0 <= t1;
}

// a camera tower's two side panels (scenery.sculta camera_tower), on the line from a to b: its own camera's lens is 0.3 m past the front one, and
// looks back through it where the track bends round behind. A margin, for the car is wider than its middle
bool panelled(const SceneryInstance& in, V3 a, V3 b) {
  const float c = std::cos(in.yaw), sn = std::sin(in.yaw);
  auto own = [&](V3 p) { const float x = p.x - in.pos.x, y = p.y - in.pos.y; return V3{x * c + y * sn, -x * sn + y * c, p.z - in.pos.z}; };
  const V3 p = own(a), q = own(b);
  for (float y : {1.1f, -1.1f}) {
    if ((p.y - y) * (q.y - y) >= 0.f) continue;
    const V3 at = p + (q - p) * ((y - p.y) / (q.y - p.y));
    if (std::fabs(at.x) < 1.35f && at.z > 5.9f && at.z < 7.4f) return true;
  }
  return false;
}

}  // namespace

bool tvClear(const Track& t, const Terrain& g, const std::vector<SceneryInstance>& things, const std::vector<V3>& trees, V3 e, V3 car) {
  const float dx = car.x - e.x, dy = car.y - e.y, l2 = dx * dx + dy * dy, l = std::sqrt(l2);
  for (const V3& q : trees) {
    if (std::fabs(q.x - e.x) > l + q.z || std::fabs(q.y - e.y) > l + q.z) continue;
    const float u = std::clamp(((q.x - e.x) * dx + (q.y - e.y) * dy) / std::max(l2, 1e-6f), 0.f, 1.f);
    const float qx = e.x + u * dx - q.x, qy = e.y + u * dy - q.y;
    if (qx * qx + qy * qy < q.z * q.z) return false;
  }
  for (const SceneryInstance& in : things)
    if (std::hypot(in.pos.x - e.x, in.pos.y - e.y) < l + 70.f) {
      if (in.part == "camera" && panelled(in, e, car)) return false;
      if (const float h = hides(in.part); h > 0.f && through(in, h, e, car)) return false;
    }
  if (billboardBetween(things, e, car)) return false;
  // the ground: over most of the car, from the camera to a couple of metres short of it
  const V3 top = car + V3{0, 0, 0.4f};
  const int n = std::max(2, int(l / 5.f));
  const bool stage = t.kind() == TrackKind::Rally;  // (a circuit's land is gentle: its 25 m grid will do, and is quick)
  for (int i = 1; i < n; ++i) {
    const V3 p = e + (top - e) * (float(i) / float(n));
    if (len(p - top) > 3.f && (stage ? forestFloor(t, g, p.x, p.y) : g.drawn(p.x, p.y)) > p.z) return false;
  }
  return true;
}

std::vector<TvPost> placeTvPosts(const Track& t, const Terrain& g, const std::vector<SceneryInstance>& things, const std::vector<V3>& trees) {
  const float L = t.length();
  const bool stage = t.kind() == TrackKind::Rally;
  const int posts = std::max(1, int(L / kPostGap)), marks = std::max(1, int(L / kTvStep));
  auto at = [&](float s, float lat) {
    s = std::fmod(std::fmod(s, L) + L, L);
    const float h = t.heading(s);
    return t.centre(s) + V3{-std::sin(h) * lat, std::cos(h) * lat, 0.f};
  };
  std::vector<V3> road;
  for (int i = 0; i < marks; ++i) road.push_back(t.centre(float(i) * kTvStep) + V3{0, 0, 0.6f});
  std::vector<TvPost> out;
  for (int k = 0; k < posts; ++k) {
    TvPost best;
    float most = -1.f;
    auto consider = [&](TvPost p, float worth) {
      // (what is not round here cannot stand in its way)
      std::vector<V3> wood;
      for (const V3& q : trees) {
        const float d = std::hypot(q.x - p.eye.x, q.y - p.eye.y);
        if (d < q.z * (stage ? kCrownFull : 1.f)) return;  // in a tree
        if (d < kTvReach + 10.f) wood.push_back(q);
      }
      std::vector<SceneryInstance> near;
      for (const SceneryInstance& in : things) if (std::hypot(in.pos.x - p.eye.x, in.pos.y - p.eye.y) < kTvReach + 70.f) near.push_back(in);
      for (const SceneryInstance& in : near) if (const float h = hides(in.part); h > 0.f && through(in, h, p.eye, p.eye + V3{0.01f, 0, 0})) return;
      // (nor a mast close by: a long lens sees only 0.3 to 0.7 m across at 3 m)
      for (const SceneryInstance& in : near)
        if ((in.part == "light_pole" || in.part == "flagpole" || in.part == "signal") && std::hypot(in.pos.x - p.eye.x, in.pos.y - p.eye.y) < kMastClear) return;
      if (p.tower) near.push_back(p.on);  // (its own panels hide the road too)
      p.seen.assign(size_t(marks), 0);
      float sum = 0.f;
      for (int i = 0; i < marks; ++i) {
        const float d = len(road[size_t(i)] - p.eye);
        if (d > kTvReach || !tvClear(t, g, near, wood, p.eye, road[size_t(i)])) continue;
        p.seen[size_t(i)] = 1;
        sum += d < 120.f ? 1.f : 0.4f;
      }
      if (sum * worth > most) { most = sum * worth; best = std::move(p); }
    };
    for (float off : stage ? std::vector<float>{0.f, -15.f, 15.f, -30.f, 30.f, -45.f, 45.f} : std::vector<float>{0.f, -20.f, 20.f, -40.f, 40.f})
      for (float side : {1.f, -1.f}) {
        const float s = std::fmod(float(k) * kPostGap + off + L, L), h = t.heading(s);
        TvPost p;
        p.s = s;
        if (stage) {
          p.eye = at(s, side * (t.tarmacHalf() + 1.2f));
          p.eye.z = t.query(p.eye.x, p.eye.y).height + 2.4f;
          consider(p, 1.f);
          continue;
        }
        const float own = t.barrier(side);
        // a speedway's wall has a tall fence on it: seen over from 15 m up (bakeOvalFence)
        if (side * t.outerSide() > 0.f) {
          p.eye = at(s, side * (own + 3.6f));
          p.eye.z = std::max(t.centre(s).z, t.query(p.eye.x, p.eye.y).height) + 15.f;
          consider(p, 1.f);
          continue;
        }
        for (float lat : {own + 3.6f, own + 0.8f}) {
          // the tower a little back from the wall, its lens past its own rail (scenery.sculta camera_tower, camera_box)
          const bool tower = lat > own + 2.f;
          p.tower = tower;
          p.eye = at(s, side * (tower ? lat - 1.4f : lat));
          const V3 foot = at(s, side * lat);
          // (clear of another part of the track, too)
          if (const float q = t.query(foot.x, foot.y).lateral; std::fabs(q) < t.barrier(q) + (tower ? 1.6f : 0.4f)) continue;
          if (tower) {
            p.on = {"camera", foot, side < 0.f ? h : h + 3.14159265f, 1, 1, {1, 1, 1}};
            p.on.pos.z = forestFloor(t, g, foot.x, foot.y);
            if (std::any_of(things.begin(), things.end(), [&](const SceneryInstance& o) { return !spansRoad(o.part) && plansMeet(p.on, o, 0.4f); })) continue;
          }
          p.eye.z = std::max(t.query(p.eye.x, p.eye.y).height + 4.f, (tower ? p.on.pos.z + 6.85f : t.query(p.eye.x, p.eye.y).height + 5.f));
          consider(p, tower ? 1.15f : 1.f);  // (one that can be seen, where it is about as good)
        }
      }
    if (most > 0.f) out.push_back(std::move(best));
  }
  return out;
}

void TvDirector::step(int layout, V3 car, V3 vel, float dt) {
  const LaidOut& laid = laidOut(layout);
  const std::vector<TvPost>& posts = laid.tv;
  if (posts.empty()) return;
  if (layout != layout_) { post_ = -1; layout_ = layout; }
  held_ += dt;
  look_ -= dt;
  const V3 lens = car + V3{0, 0, 0.5f};
  const bool lost = post_ < 0 || len(eye_ - lens) > 1.7f * kTvReach;  // (put back on the road somewhere else)
  if (!lost && (held_ < kHold || look_ > 0.f)) return;
  look_ = 0.1f;
  const Track& t = laid.track;
  const TrackHit q = t.query(car.x, car.y);
  const float L = t.length(), h = t.heading(q.s), along = vel.x * std::cos(h) + vel.y * std::sin(h), v = std::max(std::fabs(along), 3.f), way = along < -1.f ? -1.f : 1.f;
  const std::vector<V3>& trees = treesFor(layout);
  const int marks = int(posts[0].seen.size());
  // how long a camera will have the car, s, driven on as it goes now
  auto will = [&](const TvPost& p) {
    constexpr float kMost = 8.f;
    int gone = 0;
    float to = 0.f;
    for (float d = kTvStep; d < kMost * v + kTvStep; d += kTvStep) {
      if (t.finish() > 0.f && (q.s + way * d < 0.f || q.s + way * d > L)) break;
      const int i = int(std::fmod(q.s + way * d + 2.f * L, L) / kTvStep) % marks;
      gone = p.seen[size_t(i)] ? 0 : gone + 1;
      if (gone > 1) return std::min(to / v, kMost);  // (behind a lone tree for a moment is no matter)
      if (gone == 0) to = d;
    }
    return kMost;
  };
  auto near = [&](const TvPost& p) { return len(p.eye - lens); };
  auto clear = [&](const TvPost& p) { return near(p) < kTvReach && tvClear(t, laid.ground, laid.things, trees, p.eye, lens); };
  // seconds of it, sooner from nearby
  auto worth = [&](const TvPost& p) { return will(p) - near(p) / 60.f; };
  bool sees = false;
  if (!lost) {
    const TvPost& p = posts[size_t(post_)];
    sees = clear(p);
    const bool going = dot(vel, lens - p.eye) > 0.f;
    if (sees && !(going && near(p) > 45.f) && near(p) < 0.8f * kTvReach) return;  // a good shot stays
  }
  const float has = sees ? worth(posts[size_t(post_)]) + 1.f : -1e9f;
  std::vector<std::pair<float, int>> by;
  for (int i = 0; i < int(posts.size()); ++i)
    if (i != post_ && near(posts[size_t(i)]) < kTvReach) by.push_back({worth(posts[size_t(i)]), i});
  std::sort(by.rbegin(), by.rend());
  for (const auto& [w, i] : by) {
    if (!lost && (w <= has || (sees && will(posts[size_t(i)]) < kHold))) break;
    if (!clear(posts[size_t(i)])) continue;
    post_ = i; eye_ = posts[size_t(i)].eye; held_ = 0.f;
    return;
  }
  if (lost) {  // nobody sees it: the nearest
    float d = 1e9f;
    for (int i = 0; i < int(posts.size()); ++i) if (near(posts[size_t(i)]) < d) { d = near(posts[size_t(i)]); post_ = i; }
    eye_ = posts[size_t(post_)].eye;
    held_ = 0.f;
  }
}

}  // namespace race
