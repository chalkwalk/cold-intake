#include <mutex>
#include "Scenery.h"
#include "SceneryLight.h"
#include "Countryside.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace race {

namespace {

float hash01(uint32_t a, uint32_t b) {
  uint32_t h = a * 374761393u + b * 668265263u + 0x9E3779B9u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xFFFFFFu) / float(0x1000000);
}

V3 leftOf(float heading) { return {-std::sin(heading), std::cos(heading), 0}; }

}  // namespace

std::vector<std::string> sceneryParts(const std::string& p) {
  if (p == "pine") return {"pine_trunk", "pine_leaves"};
  if (p == "pine_lo") return {"pine_lo_trunk", "pine_lo_leaves"};
  if (p == "birch") return {"birch_trunk", "birch_leaves"};
  if (p == "broad") return {"broad_trunk", "broad_leaves"};
  if (p == "fence") return {"fence_post", "fence_rails", "fence_mesh"};
  if (p == "fence_town") return {"fence_town", "fence_mesh"};
  if (p == "fence_oval") return {};  // (bakeOvalFence)
  if (p == "pits") return {"pit_building", "pit_doors", "pit_fit", "pit_tyres", "pit_head_a", "pit_head_b", "pit_head_c", "pit_head_d", "pit_glass", "pit_ends", "pit_band", "pit_rail", "pit_roof"};
  if (p == "stand") return {"grandstand", "stand_roof"};
  if (p == "tower") return {"tower", "tower_cab", "tower_top"};
  if (p == "gantry") return {"gantry", "gantry_lights", "gantry_panel"};
  if (p == "bridge") return {"bridge", "bridge_panel"};
  if (p == "checkpoint") return {"checkpoint", "checkpoint_panel"};
  if (p == "board3" || p == "board2" || p == "board1") return {p, p + "_stripes"};
  if (p == "truck") return {"truck", "truck_wheels", "truck_stripe"};
  if (p == "camera") return {"camera_tower", "camera_box"};
  if (p == "light_pole") return {"light_pole", "light_pole_lamp"};
  if (p == "hotel") return {"hotel", "hotel_glass"};
  if (p == "block_a" || p == "block_b" || p == "block_c") return {p, p + "_glass"};
  if (p == "block_d") return {"block_d", "block_d_glass", "block_d_roof", "block_d_dormers", "block_d_panes"};
  if (p == "block_e") return {"block_e", "block_e_foot", "block_e_glass", "block_e_crown"};
  if (p == "signal") return {"signal", "signal_head", "signal_red", "signal_amber", "signal_green"};
  if (p == "kiosk") return {"kiosk", "kiosk_front", "kiosk_awning"};
  if (p == "road_sign") return {"road_sign", "road_sign_blue", "road_sign_white"};
  if (p == "bench") return {"bench", "bench_legs"};
  if (p == "hangar") return {"hangar", "hangar_roof", "hangar_doors"};
  if (p.rfind("parked", 0) == 0) return {p, p + "_glass", p + "_dark", p + "_clear", p + "_red", p + "_plate"};
  if (p == "gazebo") return {"gazebo", "gazebo_walls", "gazebo_frame"};
  if (p == "water") return {"water_tower", "water_tank"};
  return {p};
}

Footprint sceneryFootprint(const std::string& p) {
  // from scenery.sculta's boxes (roofs and canopies included)
  if (p == "pits") return {60.f, 7.f};  // the building (its roof overhangs the pit lane)
  if (p == "pit_front") return {60.f, 0.3f};  // (kept clear before the garages; nothing stands there)
  if (p == "stand") return {31.f, 7.5f};
  if (p == "tower") return {4.5f, 4.5f};
  if (p == "hotel") return {46.f, 10.f};
  if (p == "block_a") return {15.5f, 8.5f};
  if (p == "block_b") return {11.5f, 7.5f};
  if (p == "block_c") return {18.5f, 9.5f};
  if (p == "block_d") return {13.6f, 8.3f};
  if (p == "block_e") return {14.7f, 9.2f};
  if (p == "shelter") return {2.3f, 0.9f};
  if (p == "column") return {0.75f, 0.75f};
  if (p == "kiosk") return {1.6f, 1.3f};
  if (p == "road_sign") return {1.4f, 0.2f};
  if (p == "bench") return {0.9f, 0.35f};
  if (p == "litter_bin") return {0.3f, 0.3f};
  if (p == "marshal") return {1.1f, 1.1f};
  if (p == "hangar") return {61.f, 28.5f};
  if (p == "water") return {7.6f, 7.6f};
  if (p.rfind("parked", 0) == 0) return {p == "parked_van" ? 2.6f : 2.3f, 0.95f};
  if (p == "gazebo") return {2.05f, 2.05f};
  if (p == "marquee") return {5.f, 5.f};
  return {};
}

bool footprintClear(const SceneryInstance& in, const Track& t, float margin) {
  const Footprint f = sceneryFootprint(in.part);
  if (f.halfX <= 0.f) return true;
  const float c = std::cos(in.yaw), sn = std::sin(in.yaw);
  for (int i = -8; i <= 8; ++i)
    for (int j = -2; j <= 2; ++j) {
      const float x = f.halfX * float(i) / 8.f, y = f.halfY * float(j) / 2.f;
      const V3 q{in.pos.x + x * c - y * sn, in.pos.y + x * sn + y * c, 0};
      const float lat = t.query(q.x, q.y).lateral;
      if (std::fabs(lat) < t.runoff(lat) + margin) return false;
    }
  return true;
}

bool plansMeet(const SceneryInstance& a, const SceneryInstance& b, float gap) {
  auto plan = [](const std::string& p) -> Footprint {
    return p == "bridge" ? Footprint{18.6f, 1.6f} : p == "truck" ? Footprint{8.3f, 1.4f} : p == "camera" ? Footprint{1.5f, 1.5f} : sceneryFootprint(p);
  };
  const Footprint fa = plan(a.part), fb = plan(b.part);
  if (fa.halfX <= 0.f || fb.halfX <= 0.f) return false;
  // (two rectangles: apart if they are along either's sides)
  const V3 ax{std::cos(a.yaw), std::sin(a.yaw), 0}, ay{-ax.y, ax.x, 0}, bx{std::cos(b.yaw), std::sin(b.yaw), 0}, by{-bx.y, bx.x, 0}, d = b.pos - a.pos;
  for (V3 n : {ax, ay, bx, by}) {
    auto reach = [&](Footprint f, V3 x, V3 y) { return f.halfX * std::fabs(dot(x, n)) + f.halfY * std::fabs(dot(y, n)); };
    if (std::fabs(d.x * n.x + d.y * n.y) > reach(fa, ax, ay) + reach(fb, bx, by) + gap) return false;
  }
  return true;
}

std::vector<Clearing> clearings(const Track& t) {
  std::vector<Clearing> out;
  if (t.kind() != TrackKind::Rally) return out;
  const float L = t.length();
  constexpr int kMany = 7;
  for (int k = 0; k < kMany; ++k) {
    // the straightest, most level place within its share of the stage, on the inside of what bend there is
    float best = 1e9f;
    Clearing at{0, 1};
    for (float off = -0.3f; off <= 0.3f; off += 0.02f) {
      const float s = std::fmod((float(k) + 0.5f + off) * L / float(kMany) + L, L);
      float cost = 0.f;
      auto wrapped = [&](float d) { return std::fmod(s + d + L, L); };
      const float h0 = t.heading(s);
      float bend = 0.f;
      for (float d = -kClearHalf; d <= kClearHalf; d += 4.75f) {
        const float dh = std::remainder(t.heading(wrapped(d)) - h0, 6.2831853f);
        cost += std::fabs(dh);
        bend += d > 0.f ? dh : -dh;
      }
      for (int j = 0; j < 4; ++j)  // (nor at the start, the finish, or a split's arch)
        if (std::fabs(std::remainder(s - t.finish() * float(j) / 3.f, L)) < 30.f) cost += 100.f;
      const float side = std::fabs(bend) > 0.2f ? (bend > 0.f ? 1.f : -1.f) : hash01(uint32_t(k), 41) < 0.5f ? -1.f : 1.f;
      for (float d : {-kClearHalf, 0.f, kClearHalf}) {
        const V3 p = t.centre(wrapped(d)) + leftOf(t.heading(wrapped(d))) * (side * 19.f);
        const TrackHit q = t.query(p.x, p.y);
        if (std::fabs(std::fabs(q.lateral) - 19.f) > 1.5f) cost += 100.f;  // (another stretch of road is near)
        cost += 0.15f * std::fabs(q.height - t.centre(wrapped(d)).z);
      }
      if (cost < best) { best = cost; at = {s, side}; }
    }
    if (best < 50.f) out.push_back(at);
  }
  return out;
}

bool inClearing(const Track& t, const std::vector<Clearing>& all, float x, float y) {
  if (all.empty()) return false;
  const TrackHit q = t.query(x, y);
  const float lat = std::fabs(q.lateral);
  if (lat < 7.f || lat > 21.f) return false;
  for (const Clearing& c : all)
    if (q.lateral * c.side > 0.f && std::fabs(std::remainder(q.s - c.s, t.length())) < kClearHalf) return true;
  return false;
}

bool spansRoad(const std::string& p) { return p == "gantry" || p == "checkpoint" || p == "bridge"; }

namespace {
// What spans the road is level, high enough for the highest part of the road under it (a banked turn's outer edge
// stands 8 m over its inner), each leg reaching down to its own ground.
void stand(const Track& t, const Terrain& terrain, std::vector<SceneryInstance>& out) {
  for (SceneryInstance& in : out) {
    if (!spansRoad(in.part)) continue;
    if (in.part == "gantry" && t.kind() == TrackKind::Speedway) in.stretchX = 1.7f;  // (its legs clear of the apron)
    const V3 across{std::cos(in.yaw), std::sin(in.yaw), 0.f};
    float top = -1e9f;
    for (float y = -t.tarmacHalf(); y <= t.tarmacHalf() + 0.01f; y += 0.5f) top = std::fmax(top, t.query(in.pos.x + across.x * y, in.pos.y + across.y * y).height);
    in.pos.z = top;
    const float leg = in.part == "gantry" ? 10.4f * in.stretchX : 17.f, wide = in.part == "bridge" ? 1.5f : 0.5f;
    for (float side : {1.f, -1.f}) {
      float z = 1e9f;
      for (float d : {-wide, wide}) {
        const float x = in.pos.x + across.x * (side * leg + d), y = in.pos.y + across.y * (side * leg + d);
        const TrackHit q = t.query(x, y);
        // (a speedway's embankment is the track's own, 20 m out; a stage's ground as far as its barrier)
        const float reach = t.kind() == TrackKind::Rally ? t.barrier() : q.lateral * t.outerSide() > 0.f ? t.barrier(q.lateral) + 19.f : t.runoff(q.lateral);
        z = std::fmin(z, std::fabs(q.lateral) < reach ? q.height : terrain.drawn(x, y));
      }
      (side > 0.f ? in.legLeft : in.legRight) = z - 0.2f - top;
    }
  }
}
}  // namespace

std::vector<SceneryInstance> placeScenery(const Track& t, const Terrain& terrain) {
  std::vector<SceneryInstance> out;
  const float L = t.length();
  // which side is the infield: the loop's winding (counter-clockwise: left)
  double area = 0;
  std::vector<V3> loop;
  for (float s = 0; s < L; s += 10.f) loop.push_back(t.centre(s));
  for (size_t i = 0; i < loop.size(); ++i) {
    const V3 a = loop[i], b = loop[(i + 1) % loop.size()];
    area += double(a.x) * b.y - double(b.x) * a.y;
  }
  const float inside = area > 0 ? 1.f : -1.f;  // sign of lateral towards the infield
  auto ground = [&](V3 p) { return terrain.height(p.x, p.y); };
  auto clearOfTrack = [&](V3 p, float d) { return std::fabs(t.query(p.x, p.y).lateral) > d; };
  auto clearOfRunoff = [&](V3 p, float d) { const float lat = t.query(p.x, p.y).lateral; return std::fabs(lat) > t.runoff(lat) + d; };
  auto at = [&](float s, float lat) {
    s = std::fmod(s + L, L);
    V3 p = t.centre(s) + leftOf(t.heading(s)) * lat;
    p.z = ground(p);
    return p;
  };
  // footprints kept free of trees (centre, radius)
  std::vector<std::pair<V3, float>> busy;
  // a building facing the track at (s, lateral); +y of the part towards it
  auto facingAt = [&](const char* part, float s, float lat) {
    const float h = t.heading(std::fmod(s + L, L));
    // +y must point back across the track: left of the heading for a part on
    // the right (lat < 0), so turn round for one on the left
    return SceneryInstance{part, at(s, lat), lat < 0 ? h : h + 3.14159265f, 1, 1, {1, 1, 1}};
  };
  auto facing = [&](const char* part, float s, float lat, float radius) {
    const SceneryInstance in = facingAt(part, s, lat);
    out.push_back(in);
    busy.push_back({in.pos, radius});
  };
  // a car park: cars side by side across the road's direction, from s0 at `lat`, with a gap for
  // `keep` metres either side of its middle; some places empty
  auto carAt = [&](V3 p, float yaw, uint32_t id) {
    for (const SceneryInstance& o : out)  // (one row may run into another on the inside of a bend)
      if (o.part.rfind("parked", 0) == 0 && std::hypot(o.pos.x - p.x, o.pos.y - p.y) < 2.6f) return;
    const float k = hash01(id, 51);
    // (white is the commonest: about a third, and vans nearly all: priors)
    static const V3 kPaints[] = {{0.80f, 0.80f, 0.78f}, {0.82f, 0.82f, 0.81f}, {0.80f, 0.80f, 0.79f}, {0.62f, 0.63f, 0.63f}, {0.70f, 0.70f, 0.69f}, {0.30f, 0.31f, 0.33f}, {0.10f, 0.105f, 0.115f}, {0.020f, 0.021f, 0.024f}, {0.025f, 0.055f, 0.17f}, {0.05f, 0.13f, 0.30f}, {0.32f, 0.02f, 0.018f}, {0.035f, 0.08f, 0.05f}, {0.30f, 0.26f, 0.19f}};
    SceneryInstance in{k < 0.36f ? "parked_hatch" : k < 0.64f ? "parked_estate" : k < 0.88f ? "parked_saloon" : "parked_van", p, yaw, 1, 1, kPaints[size_t(12.99f * hash01(id, 52))]};
    if (in.part == "parked_van" && hash01(id, 53) < 0.8f) in.tint = kPaints[1];
    // on its four wheels
    auto h = [&](float a, float b) {
      const float x = p.x + a * std::cos(yaw) - b * std::sin(yaw), y = p.y + a * std::sin(yaw) + b * std::cos(yaw);
      return t.kind() == TrackKind::Rally ? forestFloor(t, terrain, x, y) : terrain.height(x, y);
    };
    const float fl = h(1.35f, 0.8f), fr = h(1.35f, -0.8f), bl = h(-1.35f, 0.8f), br = h(-1.35f, -0.8f);
    const V3 f{std::cos(yaw), std::sin(yaw), 0.f}, l{-f.y, f.x, 0.f};
    in.up = norm(V3{0, 0, 1} - f * ((fl + fr - bl - br) / 5.4f) - l * ((fl + bl - fr - br) / 3.2f));
    in.pos.z = 0.25f * (fl + fr + bl + br) - 0.02f;
    out.push_back(in);
  };
  auto carRow = [&](float sMid, float lat, float half, float keep, uint32_t id) {
    V3 last{1e9f, 0, 0};
    for (float u = -half; u <= half; u += 0.95f) {
      const V3 place = at(sMid + u, lat);
      if (std::hypot(place.x - last.x, place.y - last.y) < 2.8f) continue;  // (closer together on the inside of a bend)
      last = place;
      ++id;
      if (std::fabs(u) < keep || hash01(id, 53) < 0.2f) continue;
      const float s = sMid + u + 0.2f * (hash01(id, 54) - 0.5f);
      const float yaw = t.heading(std::fmod(s + L, L)) + (hash01(id, 55) < 0.6f ? 1.5707963f : -1.5707963f) + 0.09f * (hash01(id, 56) - 0.5f);
      carAt(at(s, lat + 0.5f * (hash01(id, 57) - 0.5f)), yaw, id);
    }
  };
  // a gazebo open to the road, a flag at each front corner
  auto gazeboAt = [&](float s, float lat, uint32_t id) {
    static const V3 kCanvas[] = {{0.55f, 0.05f, 0.04f}, {0.05f, 0.12f, 0.38f}, {0.78f, 0.78f, 0.75f}, {0.05f, 0.26f, 0.13f}, {0.75f, 0.42f, 0.03f}, {0.07f, 0.07f, 0.08f}};
    SceneryInstance g = facingAt("gazebo", s, lat);
    auto floorAt = [&](V3 p) { return t.kind() == TrackKind::Rally ? forestFloor(t, terrain, p.x, p.y) : terrain.height(p.x, p.y); };
    const float c = std::cos(g.yaw), sn = std::sin(g.yaw);
    float low = 1e9f;
    for (float a : {-1.95f, 1.95f})
      for (float b : {-1.95f, 1.95f}) low = std::min(low, floorAt(g.pos + V3{a * c - b * sn, a * sn + b * c, 0.f}));
    g.pos.z = low;
    g.tint = kCanvas[size_t(5.99f * hash01(id, 58))];
    out.push_back(g);
    for (float a : {-2.12f, 2.12f}) {
      const V3 p = g.pos + V3{a * c - 2.12f * sn, a * sn + 2.12f * c, 0.f};
      out.push_back({"flagpole", p, g.yaw, 1, 1, {1, 1, 1}});
    }
  };
  // a street circuit: city blocks along both sides, behind the pavement, with
  // gaps for side streets; first, so the rest fits round them
  if (t.kind() == TrackKind::Street) {
    static const char* const kBlocks[] = {"block_a", "block_b", "block_c", "block_d", "block_e", "block_d", "block_c"};
    uint32_t x = 12345u;
    for (float side : {-1.f, 1.f}) {
      float s = 0.f;
      while (s < L) {
        x = x * 1664525u + 1013904223u;
        const char* part = kBlocks[(x >> 16) % 7];
        const Footprint f = sceneryFootprint(part);
        const float lat = side * (t.barrier() + 6.f + f.halfY);
        SceneryInstance in = facingAt(part, s + f.halfX, lat);
        // (their render and brick, a little each its own; the terraces painted)
        static const V3 kPaint[] = {{1.f, 0.96f, 0.86f}, {0.98f, 0.80f, 0.56f}, {0.92f, 0.70f, 0.62f}, {0.80f, 0.88f, 0.92f}, {0.86f, 0.90f, 0.78f}, {1.f, 1.f, 1.f}};
        const float shade = 0.84f + 0.24f * hash01(x >> 8, 61);
        in.tint = (in.part == "block_d" ? kPaint[std::min(int(6.f * hash01(x >> 8, 62)), 5)] : V3{1.f, 0.97f + 0.05f * hash01(x >> 8, 63), 0.94f + 0.10f * hash01(x >> 8, 64)}) * shade;
        bool clear = footprintClear(in, t, 5.f);
        // and clear of the blocks already placed (each one's corners and middle
        // outside the other's plan, both ways)
        auto within = [&](const SceneryInstance& a, V3 q) {
          const Footprint fa = sceneryFootprint(a.part);
          const V3 d = q - a.pos;
          const float c = std::cos(a.yaw), sn = std::sin(a.yaw);
          return std::fabs(d.x * c + d.y * sn) < fa.halfX + 1.f && std::fabs(-d.x * sn + d.y * c) < fa.halfY + 1.f;
        };
        auto pts = [&](const SceneryInstance& a) {
          const Footprint fa = sceneryFootprint(a.part);
          const float c = std::cos(a.yaw), sn = std::sin(a.yaw);
          std::vector<V3> v{a.pos};
          for (float u : {-1.f, 1.f})
            for (float w : {-1.f, 1.f})
              v.push_back(a.pos + V3{u * fa.halfX * c - w * fa.halfY * sn, u * fa.halfX * sn + w * fa.halfY * c, 0});
          return v;
        };
        for (const SceneryInstance& b : out) {
          if (!clear) break;
          for (V3 q : pts(in)) clear = clear && !within(b, q);
          for (V3 q : pts(b)) clear = clear && !within(in, q);
        }
        if (clear) {
          out.push_back(in);
          busy.push_back({in.pos, std::hypot(f.halfX, f.halfY)});
          s += 2.f * f.halfX + ((x >> 8) % 4 == 0 ? 14.f : 2.f);  // now and then a side street
        } else {
          s += 6.f;
        }
      }
    }
  }

  // a stage: the start arch, two split arches and the finish, then forest: close-set
  // conifers and birches from just beyond the tree line (Track::barrier) out
  // to 35 m, thinning into scattered woods across the hills (light trees,
  // ~130 triangles each: the baked mesh stays inside the scenery budget)
  if (t.kind() == TrackKind::Rally) {
    for (float s : {0.f, t.finish()}) out.push_back({"gantry", at(s, 0.f), t.heading(s) + 1.5707963f, 1, 1, {1, 1, 1}});
    for (int k = 1; k < 3; ++k) {
      const float s = t.finish() * float(k) / 3.f;
      out.push_back({"checkpoint", at(s, 0.f), t.heading(s) + 1.5707963f, 1, 1, {1, 1, 1}});
      out.back().sign = k + 1;
    }
    // the clearings: cars along the back, a gazebo among them
    static const bool none = std::getenv("ES_NO_CAR_PARKS") != nullptr;
    for (const Clearing& c : none ? std::vector<Clearing>{} : clearings(t)) {
      const uint32_t id = 5000u + uint32_t(c.s) * 40u;
      gazeboAt(c.s, c.side * 16.6f, id);
      carRow(c.s, c.side * 17.2f, 15.7f, 4.f, id);
    }
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const V3& p : loop) { x0 = std::fmin(x0, p.x); y0 = std::fmin(y0, p.y); x1 = std::fmax(x1, p.x); y1 = std::fmax(y1, p.y); }
    uint32_t gi = 0;
    auto tree = [&](V3 p, uint32_t id, float pinShare, float roadDist) {
      p.z = terrain.height(p.x, p.y);
      const float kind = hash01(id, 14);
      const char* part = kind < pinShare ? (roadDist <= 14.5f ? "pine" : "pine_lo") : kind < 0.95f ? "birch" : "bush";
      const float v = 0.8f + 0.3f * hash01(id, 15);
      out.push_back({part, p, 6.2831853f * hash01(id, 16), 0.85f + 0.55f * hash01(id, 17), 1,
                     {v * (0.85f + 0.2f * hash01(id, 18)), v, v * (0.85f + 0.2f * hash01(id, 19))}});
    };
    for (float cell : {8.f, 30.f}) {
      const float margin = cell < 10.f ? 60.f : 400.f;
      for (float y = y0 - margin; y < y1 + margin; y += cell)
        for (float x = x0 - margin; x < x1 + margin; x += cell) {
          ++gi;
          const V3 p{x + (hash01(gi, 11) - 0.5f) * cell, y + (hash01(gi, 12) - 0.5f) * cell, 0};
          const float d = std::fabs(t.query(p.x, p.y).lateral);
          if (d < t.treeLine() + 0.6f) continue;
          if (cell < 10.f ? d > 35.f : d <= 35.f) continue;  // (the near band, then the rest)
          // clearings: a low-frequency mask
          const float clump = hash01(uint32_t(std::floor(p.x / 70.f)) + 7919u, uint32_t(std::floor(p.y / 70.f)) + 104729u);
          const float keep = cell < 10.f ? (clump > 0.15f ? 0.75f : 0.2f) : (clump > 0.3f ? 0.55f : 0.1f);
          if (hash01(gi, 13) > keep) continue;
          tree(p, gi, 0.72f, d);
        }
    }
    { stand(t, terrain, out); return out; }
  }

  // the nearest place to s0 (searching both ways, up to `range`) where a
  // building's footprint stays off the run-off; s0 if there is none
  auto fitAlong = [&](const char* part, float s0, float lat, float range, float margin = 2.f) {
    for (float d = 0; d <= range; d += 10.f)
      for (float sg : {-1.f, 1.f}) {
        if (d == 0.f && sg > 0.f) continue;
        const float s = s0 + sg * d;
        if (footprintClear(facingAt(part, s, lat), t, margin)) return s;
      }
    return s0;
  };

  // the start straight: pits and tower inside, grandstand outside
  // (each slid along to where its footprint clears every stretch of track: on
  // a circuit whose line follows a bend, the straight buildings move onto the
  // straight)
  const float sStart = L - 60.f;
  float sPits = sStart - 70.f;
  for (float d = 0; d <= 600.f; d += 10.f) {
    bool ok = false;
    for (float sg : {-1.f, 1.f}) {
      const float s = sStart - 70.f + sg * d;
      if (footprintClear(facingAt("pits", s, inside * (t.runoff(inside) + 10.f)), t, 1.f) &&
          footprintClear(facingAt("pit_front", s, inside * (t.runoff(inside) + 2.5f)), t, 0.5f)) { sPits = s; ok = true; break; }
    }
    if (ok) break;
  }
  facing("pits", sPits, inside * (t.runoff(inside) + 10.f), 66.f);
  // (past the pits' end, however the road bends between)
  float sTower = sPits + 72.f;
  for (float d = 0.f; d <= 200.f; d += 10.f) {
    const SceneryInstance in = facingAt("tower", sPits + 72.f + d, inside * (t.runoff(inside) + 12.f));
    if (footprintClear(in, t, 2.f) && !plansMeet(in, out.back(), 0.5f)) { sTower = sPits + 72.f + d; break; }
  }
  facing("tower", sTower, inside * (t.runoff(inside) + 12.f), 8.f);
  const float sStand1 = fitAlong("stand", sPits + 30.f, -inside * (t.runoff(-inside) + 12.f), 300.f);
  facing("stand", sStand1, -inside * (t.runoff(-inside) + 12.f), 34.f);
  float sStand2 = sStand1 - 70.f;
  for (float d = 0; d <= 400.f; d += 10.f) {
    const float s = sStand1 - 70.f - d;
    if (footprintClear(facingAt("stand", s, -inside * (t.runoff(-inside) + 12.f)), t, 2.f)) { sStand2 = s; break; }
  }
  facing("stand", sStand2, -inside * (t.runoff(-inside) + 12.f), 34.f);

  // a speedway's stands on its wall and curves in over the track (from race photographs)
  if (t.kind() == TrackKind::Speedway) {
    const float lat = t.outerSide() * (t.barrier(t.outerSide()) + 0.62f);
    const int bays = int(L / 5.f);
    for (int i = 0; i < bays; ++i) {
      auto foot = [&](int k) { V3 p = at(L * float(k % bays) / float(bays), lat); p.z = t.query(p.x, p.y).height; return p; };  // (the banking's own height: the ground's grid is too coarse)
      const V3 p0 = foot(i), p1 = foot(i + 1);
      const bool fromStart = lat < 0;
      const V3 o = fromStart ? p0 : p1, d = (fromStart ? p1 : p0) - o;
      out.push_back({"fence_oval", o, std::atan2(d.y, d.x), 1, std::hypot(d.x, d.y) / 5.f, {1, 1, 1}});
      out.back().rise = d.z;
    }
  }
  // catch fence round the outside, 5 m bays where the line is clear of the
  // track elsewhere; billboards and marshal posts along it
  // (a street's stands close behind its walls, on both sides, as street circuits' debris fences do: half a metre is a prior)
  const bool town = t.kind() == TrackKind::Street;
  for (const float fenceSide : {-inside, inside})
  for (float s = 0; s < L && t.kind() != TrackKind::Speedway && (town || fenceSide != inside); s += 5.f) {
    const float fenceLat = fenceSide * (town ? t.barrier(fenceSide) + 0.55f : t.runoff(fenceSide) + 4.f), room_ = town ? 0.3f : 3.f;
    const V3 p0 = at(s, fenceLat), p1 = at(s + 5.f, fenceLat);
    if (!clearOfRunoff(p0, room_) || !clearOfRunoff(p1, room_)) continue;
    const V3 d = p1 - p0;
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1.f || len > 9.f) continue;
    // the fence's +y faces the track: start the bay at whichever end keeps it so
    const bool fromStart = fenceLat < 0;  // on the right, +y (left of travel) is the track
    const V3 o = fromStart ? p0 : p1;
    const float yaw = std::atan2(fromStart ? d.y : -d.y, fromStart ? d.x : -d.x);
    out.push_back({town ? "fence_town" : "fence", o, yaw, 1, len / 5.f, {1, 1, 1}});
    // adverts along it, six bays in fifteen, three of each (a prior)
    const int bay = int(s / 5.f);
    if (t.kind() != TrackKind::Street && bay % 15 < 6) {
      out.push_back({"hoarding", o, yaw, 1, len / 5.f, {1, 1, 1}});
      out.back().sign = bay / 15 * 7 + bay % 15 / 3;
    }
  }
  int board = int(L) % 12;
  for (float s = 150.f; s < L - 200.f; s += 330.f) {
    const V3 p = at(s, -inside * (t.runoff(-inside) + 2.6f));
    if (clearOfRunoff(p, 1.5f)) {
      const float h = t.heading(s);
      out.push_back({"billboard", p, inside > 0 ? h : h + 3.14159265f, 1, 1,
                     {1, 1, 1}});
      out.back().sign = board;
      board += 5;  // (each in turn: 5 and 12 share no factor)
    }
  }
  for (float s = 80.f; s < L; s += 420.f) {
    const float side = (int(s / 420.f) % 2) ? 1.f : -1.f;
    // (moved along from a building it would stand in: on the speedway one stood in the garages)
    for (float d = 0.f; d <= 150.f; d += 10.f) {
      const float sp = std::fmod(s + d, L);
      const V3 p = at(sp, side * (t.runoff(side) + 3.5f));
      if (!clearOfRunoff(p, 2.f)) { if (d == 0.f) break; continue; }
      const SceneryInstance hut{"marshal", p, t.heading(sp) + (side > 0 ? 3.14159265f : 0.f), 1, 1, {1, 1, 1}};
      if (std::any_of(out.begin(), out.end(), [&](const SceneryInstance& in) { return plansMeet(in, hut, 1.5f); })) continue;
      out.push_back(hut);
      busy.push_back({p, 3.f});
      break;
    }
  }
  // a grandstand outside the tightest corner (the hairpin)
  {
    float best = 0, sBest = 0;
    for (float s = 0; s < L; s += 5.f) {
      float dh = t.heading(std::fmod(s + 5.f, L)) - t.heading(s);
      while (dh > 3.14159f) dh -= 6.28318f;
      while (dh < -3.14159f) dh += 6.28318f;
      if (std::fabs(dh) > best) { best = std::fabs(dh); sBest = s; }
    }
    float dh = t.heading(std::fmod(sBest + 5.f, L)) - t.heading(sBest);
    while (dh > 3.14159f) dh -= 6.28318f;
    while (dh < -3.14159f) dh += 6.28318f;
    const float outside = dh > 0 ? -1.f : 1.f;
    const V3 p = at(sBest, outside * (t.runoff(outside) + 14.f));
    if (clearOfRunoff(p, 8.f) && footprintClear(facingAt("stand", sBest, outside * (t.runoff(outside) + 14.f)), t, 2.f))
      facing("stand", sBest, outside * (t.runoff(outside) + 14.f), 34.f);
  }

  // corners: where the heading turns more than 20 degrees with radius under
  // 120 m; entry s, turn direction (+ left) and apex
  struct Corner { float entry, apex, turn; };
  std::vector<Corner> corners;
  {
    auto curv = [&](float s) {
      float d = t.heading(std::fmod(s + 5.f + L, L)) - t.heading(std::fmod(s - 5.f + L, L));
      while (d > 3.14159f) d -= 6.28318f;
      while (d < -3.14159f) d += 6.28318f;
      return d / 10.f;
    };
    bool in = false; Corner c{};
    float kmax = 0;
    for (float s = 0; s < L; s += 2.f) {
      const float k = curv(s);
      if (std::fabs(k) > 1.f / 120.f) {
        if (!in) { in = true; c = {s, s, 0}; kmax = 0; }
        c.turn += k * 2.f;
        if (std::fabs(k) > kmax) { kmax = std::fabs(k); c.apex = s; }
      } else if (in) {
        in = false;
        if (std::fabs(c.turn) > 0.35f) corners.push_back(c);
      }
    }
    // countdown boards before each corner, on the outside; camera towers outside the apex
    for (const Corner& k : corners) {
      const float outside = k.turn > 0 ? -1.f : 1.f;
      for (int n = 1; n <= 3; ++n) {
        const float s = std::fmod(k.entry - 100.f * n + L, L);
        if (std::fabs(curv(s)) > 1.f / 150.f) break;  // into the previous corner
        // (in the run-off; on a street, just behind the wall)
        if (t.kind() == TrackKind::Speedway) continue;  // (nothing inside its wall)
        const float lat = t.kind() == TrackKind::Street ? t.barrier() + 1.5f : t.tarmacHalf() + 3.5f;
        V3 p = at(s, outside * lat);
        if (!clearOfTrack(p, lat - 1.f)) continue;
        p.z = std::max(p.z, t.query(p.x, p.y).height);  // (on the verge, which the terrain passes beneath)
        out.push_back({n == 3 ? "board3" : n == 2 ? "board2" : "board1", p, t.heading(s), 1, 1, {1, 1, 1}});
      }
      // (beside a stand where one is in the way)
      for (float off : {0.f, 20.f, -20.f, 36.f, -36.f, 44.f, -44.f}) {
        const float sc = std::fmod(k.apex + off + L, L), lat = outside * (t.runoff(outside) + 8.f);
        const SceneryInstance in = facingAt("camera", sc, lat);
        if (!clearOfRunoff(in.pos, 5.f)) continue;
        if (std::any_of(out.begin(), out.end(), [&](const SceneryInstance& o) { return o.part == "stand" && plansMeet(in, o, 0.5f); })) continue;
        facing("camera", sc, lat, 3.f);
        break;
      }
    }
  }
  // start gantry over the line, a checkpoint over each sector line (the lap
  // timer's, k·L/3); a footbridge over the straightest stretch away from them
  out.push_back({"gantry", at(0.f, 0.f), t.heading(0.f) + 1.5707963f, 1, 1, {1, 1, 1}});
  for (int k = 1; k < 3; ++k) {
    const float s = L * float(k) / 3.f;
    out.push_back({"checkpoint", at(s, 0.f), t.heading(s) + 1.5707963f, 1, 1, {1, 1, 1}});
    out.back().sign = k - 1;
    busy.push_back({at(s, 17.f), 4.f});
    busy.push_back({at(s, -17.f), 4.f});
  }
  {
    float best = 1e9f, sBest = 0.5f * L;
    for (float s = 0.3f * L; s < 0.8f * L; s += 10.f) {
      if (std::fabs(s - L / 3.f) < 150.f || std::fabs(s - 2.f * L / 3.f) < 150.f) continue;
      float bend = 0;
      for (float a = -60.f; a <= 60.f; a += 10.f) {
        float d = t.heading(std::fmod(s + a + 10.f, L)) - t.heading(std::fmod(s + a, L));
        while (d > 3.14159f) d -= 6.28318f;
        while (d < -3.14159f) d += 6.28318f;
        bend += std::fabs(d);
      }
      if (bend < best) { best = bend; sBest = s; }
    }
    out.push_back({"bridge", at(sBest, 0.f), t.heading(sBest) + 1.5707963f, 1, 1, {0.9f, 0.55f, 0.15f}});
    busy.push_back({at(sBest, 17.f), 4.f});
    busy.push_back({at(sBest, -17.f), 4.f});
  }
  // (before the garages nothing stands but the barrier, which stops a car)
  busy.push_back({facingAt("pit_front", sPits, inside * (t.runoff(inside) + 2.5f)).pos, 62.f});
  // the city's blocks went up first: those the pits, a stand, the tower or the footbridge ran into step back behind them
  if (t.kind() == TrackKind::Street) {
    auto isBlock = [](const std::string& p) { return p.rfind("block_", 0) == 0; };
    std::vector<SceneryInstance> kept;
    for (size_t i = 0; i < out.size(); ++i) {
      SceneryInstance in = out[i];
      auto meets = [&] {
        for (size_t j = 0; j < out.size(); ++j)
          if (j != i && plansMeet(in, j < i && isBlock(out[j].part) ? kept[j] : out[j], 0.5f)) return true;
        return false;
      };
      bool free = !isBlock(in.part) || !meets();
      const TrackHit q = t.query(in.pos.x, in.pos.y);
      for (float back = 2.f; back <= 40.f && !free; back += 2.f) {
        in = facingAt(out[i].part.c_str(), q.s, q.lateral + (q.lateral > 0.f ? back : -back));
        free = footprintClear(in, t, 5.f) && !meets();
      }
      if (!free) in.part.clear();
      kept.push_back(in);
      if (free && isBlock(in.part)) busy.push_back({in.pos, std::hypot(sceneryFootprint(in.part).halfX, sceneryFootprint(in.part).halfY)});
    }
    kept.erase(std::remove_if(kept.begin(), kept.end(), [](const SceneryInstance& in) { return in.part.empty(); }), kept.end());
    out = kept;
  }
  auto clearOfAll = [&](const SceneryInstance& in) {
    return std::none_of(out.begin(), out.end(), [&](const SceneryInstance& o) { return plansMeet(in, o, 0.5f); });
  };
  // the paddock behind them: transporters and marquees
  for (int i = 0; i < 13; ++i) {
    const float s = sPits - 48.f + 8.f * i;
    const V3 p = at(s, inside * 56.f);
    if (!clearOfTrack(p, 40.f)) continue;
    V3 team{0.3f + 0.7f * hash01(uint32_t(i), 21), 0.3f + 0.7f * hash01(uint32_t(i), 22), 0.3f + 0.7f * hash01(uint32_t(i), 23)};
    if (i % 2) team = {0.92f, 0.92f, 0.91f};
    const SceneryInstance truck{"truck", p, t.heading(s) + 1.5707963f * inside, 1, 1, team};
    if (!clearOfAll(truck)) continue;
    out.push_back(truck);
    busy.push_back({p, 9.f});
  }
  for (int i = 0; i < 4; ++i) {
    const float s = sPits - 40.f + 26.f * i;
    const V3 p = at(s, inside * 76.f);
    if (!clearOfTrack(p, 40.f)) continue;
    const SceneryInstance tent{"marquee", p, t.heading(s), 1, 1, {1, 1, 1}};
    if (!clearOfAll(tent)) continue;
    out.push_back(tent);
    busy.push_back({p, 8.f});
  }
  // behind those, the teams' vans and cars in rows, off into the distance: in photographs a paddock never ends (how many: a prior)
  if (t.kind() == TrackKind::Circuit)
    for (int row = 0; row < 1; ++row) {
      const float lat = inside * (90.f + 8.f * float(row));
      if (clearOfTrack(at(sPits, lat), 45.f)) carRow(sPits, lat, 52.f, 3.f, 30000u + 200u * uint32_t(row));
    }
  // floodlights along the start straight and round the outside
  for (float s = sStart - 260.f; s < sStart + 80.f && t.kind() != TrackKind::Street; s += 55.f) {
    for (float side : {1.f, -1.f}) {
      const float lat = side * inside > 0 ? inside * (t.runoff(inside) + 22.f) : -inside * (t.runoff(-inside) + 6.5f);
      const V3 p = at(s, lat);
      if (clearOfRunoff(p, 3.f)) { facing("light_pole", s, lat, 2.f); }
    }
  }
  // and the rest of the lap lit for racing at night: a pole every 60 m,
  // alternating sides, where one stands clear of the track
  // (on a street: lamp posts on the pavement, every 40 m)
  const bool street = t.kind() == TrackKind::Street;
  const float poleLat = street ? t.barrier() + 2.5f : t.runoff() + 6.5f, poleStep = street ? 40.f : 60.f;
  const float s0 = street ? sStart : sStart + 140.f, s1 = street ? sStart + L - 5.f : sStart - 300.f + L;
  for (float s = s0, k = 0; s < s1; s += poleStep, k += 1) {
    float side = std::fmod(k, 2.f) < 0.5f ? -inside : inside;
    for (int tries = 0; tries < 2; ++tries, side = -side) {
      const float lat = side * poleLat;
      if (clearOfTrack(at(s, lat), poleLat - 2.5f)) { facing("light_pole", s, lat, 2.f); break; }
    }
  }
  // street trees on the pavement, between the lamp posts: pruned to a town's height, now and then one missing
  if (street) {
    uint32_t n = 0;
    for (float s = sStart + 30.f; s < sStart + L - 25.f; s += 20.f)
      for (float side : {-1.f, 1.f}) {
        const uint32_t k = ++n;
        if (std::fmod(s - sStart, 40.f) < 5.f || hash01(k, 71) < 0.35f) continue;
        const float lat = side * (t.barrier() + 3.0f);
        const V3 p = at(s + 3.f * (hash01(k, 72) - 0.5f), lat);
        if (!clearOfTrack(p, t.barrier() + 2.5f)) continue;
        bool free = true;
        for (const auto& [c, r] : busy) free = free && std::hypot(p.x - c.x, p.y - c.y) > std::min(r, 2.f) + 2.5f;
        if (!free) continue;
        const float v = 0.9f + 0.2f * hash01(k, 73);
        out.push_back({hash01(k / 12u, 74) < 0.7f ? "birch" : "broad", p, 6.2831853f * hash01(k, 75), 0.60f + 0.12f * hash01(k, 76), 1, {v, v, v}});
        busy.push_back({p, 1.5f});
      }
  }

  // what stands along a street's kerb, behind the wall: traffic lights at the crossings (drawn on the road by the shader, whose
  // places these are), bus shelters, kiosks, advertising columns, direction boards, benches and bins (spacings: priors)
  if (street) {
    std::vector<V3> thin;  // lamp posts and trees, which have no plan
    for (const SceneryInstance& o : out)
      if (o.part == "light_pole" || o.part == "broad" || o.part == "birch" || o.part.rfind("board", 0) == 0) thin.push_back(o.pos);  // (the fence stands before all of it: below)
    auto stands = [&](const SceneryInstance& in, float room) {
      if (std::fabs(t.query(in.pos.x, in.pos.y).lateral) < t.barrier() + 0.55f || !footprintClear(in, t, 0.45f)) return false;
      const float c = std::cos(in.yaw), sn = std::sin(in.yaw);
      const Footprint f = sceneryFootprint(in.part);
      for (V3 q : thin) {
        const float x = (q.x - in.pos.x) * c + (q.y - in.pos.y) * sn, y = -(q.x - in.pos.x) * sn + (q.y - in.pos.y) * c;
        if (std::fabs(x) < f.halfX + room && std::fabs(y) < f.halfY + room) return false;
      }
      if (!clearOfAll(in)) return false;
      out.push_back(in);
      if (f.halfX <= 0.f) thin.push_back(in.pos);
      return true;
    };
    auto shaderHash = [](uint32_t x, uint32_t y) {
      uint32_t h = x * 374761393u + y * 668265263u;
      h = (h ^ (h >> 13)) * 1274126177u;
      return float(double(h ^ (h >> 16)) / 4294967295.0);
    };
    for (int cell = 0; float(cell) * 230.f < L; ++cell) {
      const float mid = 230.f * float(cell) + 60.f + 110.f * shaderHash(uint32_t(cell), 301u);
      if (mid > L - 6.f || std::fabs(t.heading(mid + 12.f) - t.heading(mid - 12.f)) > 0.1f) continue;  // (not on a bend)
      for (float d : {1.f, -1.f}) {
        const float s = mid - 4.2f * d, lat = -d * (t.barrier() + 1.05f);
        stands({"signal", at(s, lat), t.heading(s) + (d > 0.f ? 0.f : 3.14159265f), 1, 1, {1, 1, 1}}, 0.5f);
      }
    }
    uint32_t n = 0;
    for (float s = 14.f; s < L - 10.f; s += 17.f)
      for (float side : {-1.f, 1.f}) {
        const uint32_t k = ++n;
        const float r = hash01(k, 91), on = s + 5.f * (hash01(k, 92) - 0.5f);
        const char* part = r < 0.05f ? "shelter" : r < 0.10f ? "kiosk" : r < 0.17f ? "column" : r < 0.23f ? "road_sign" : r < 0.62f ? "bench" : r < 0.88f ? "litter_bin" : nullptr;
        if (!part) continue;
        const float in = part[0] == 'r' ? 2.0f : part[0] == 'k' ? 2.7f : part[0] == 'b' || part[0] == 'l' ? 1.1f : 1.7f;
        SceneryInstance it = facingAt(part, on, side * (t.barrier() + in));
        if (it.part == "road_sign") it.yaw = t.heading(on) + (side < 0.f ? 1.5707963f : -1.5707963f);  // (read by those who come up on its side)
        stands(it, 0.35f);
      }
  }

  // landmarks, each at the first spot along its search that is clear of every
  // stretch of track: a hotel behind the main grandstand, an old airfield's
  // hangar, a water tower in the infield; wind turbines on the hills
  auto landmark = [&](const char* part, float s0, float lat, float clear, float radius) {
    for (float s = s0; s < s0 + L; s += 97.f) {
      const V3 p = at(s, lat);
      if (!clearOfTrack(p, clear) || !footprintClear(facingAt(part, s, lat), t, 10.f)) continue;
      bool free = true;
      for (const auto& [c, r] : busy)
        if ((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y) < (r + radius) * (r + radius)) { free = false; break; }
      if (!free) continue;
      facing(part, s, lat, radius);
      return;
    }
  };
  landmark("hotel", sStart - 260.f, -inside * (t.runoff(-inside) + 85.f), t.runoff() + 60.f, 55.f);
  landmark("hangar", 0.38f * L, -inside * (t.runoff(-inside) + 110.f), t.runoff() + 70.f, 75.f);
  landmark("water", 0.62f * L, inside * (t.runoff(inside) + 70.f), t.runoff() + 40.f, 12.f);
  for (int k = 0; k < 7; ++k) {
    const float s = (float(k) + 0.3f) * L / 7.f;
    const V3 p = at(s, -inside * (650.f + 350.f * hash01(uint32_t(k), 21)));
    if (!clearOfTrack(p, 450.f)) continue;
    // all facing the same wind (from the west-south-west)
    out.push_back({"turbine", p, 0.35f + 0.1f * hash01(uint32_t(k), 22), 1, 1, {1, 1, 1}});
  }

  // the public's car parks, behind the fence: gazebos in front, two rows of cars, a marquee at the end
  static const bool none = std::getenv("ES_NO_CAR_PARKS") != nullptr;  // (checks: what they cost)
  if (t.kind() != TrackKind::Street && !none)
    for (int k = 0; k < 6; ++k) {
      bool done = false;
      for (float off = 0.f; off < L / 7.f && !done; off += 15.f)
        for (float sg : {-1.f, 1.f}) {
          const float s = std::fmod((float(k) + 0.45f) * L / 6.f + sg * off + L, L), side = k % 3 == 2 ? inside : -inside, front = t.runoff(side);
          bool clear = true;
          for (float u = -25.f; u <= 41.f && clear; u += 11.f)
            for (float lat : {front + 7.f, front + 17.f, front + 28.f}) {
              const V3 p = at(s + u, side * lat);
              const float q = t.query(p.x, p.y).lateral;
              clear = clear && std::fabs(q) > t.runoff(q) + 6.f;
              for (const auto& [c, rad] : busy) clear = clear && std::hypot(p.x - c.x, p.y - c.y) > rad + 6.5f;
            }
          if (!clear) continue;
          const uint32_t id = 9000u + uint32_t(k) * 400u;
          gazeboAt(s - 9.f, side * (front + 9.5f), id + 1u);
          gazeboAt(s + 7.f, side * (front + 9.5f), id + 2u);
          carRow(s, side * (front + 17.f), 22.f, 0.f, id + 10u);
          carRow(s, side * (front + 25.f), 22.f, 0.f, id + 60u);
          {  // (and a third further back where there is room)
            const float lat = side * (front + 35.f);
            bool room = true;
            for (float u = -22.f; u <= 22.f && room; u += 11.f) {
              const V3 p = at(s + u, lat);
              const float q = t.query(p.x, p.y).lateral;
              room = std::fabs(q) > t.runoff(q) + 8.f;
              for (const auto& [c, rad] : busy) room = room && std::hypot(p.x - c.x, p.y - c.y) > rad + 5.f;
            }
            if (room && k % 3 == 0) carRow(s, lat, 22.f, 0.f, id + 110u);
          }
          SceneryInstance tent = facingAt("marquee", s + 34.f, side * (front + 20.f));
          for (float on = 35.f; on < 44.f && !clearOfAll(tent); on += 1.f) tent = facingAt("marquee", s + on, side * (front + 20.f));
          out.push_back(tent);
          busy.push_back({at(s, side * (front + 17.f)), 27.f});
          busy.push_back({at(s + 34.f, side * (front + 20.f)), 8.f});
          done = true;
          break;
        }
    }

  // trees and bushes on a jittered grid: thick in the infield, thinner
  // outside, none within 34 m of the track or on a footprint
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (const V3& p : loop) { x0 = std::fmin(x0, p.x); y0 = std::fmin(y0, p.y); x1 = std::fmax(x1, p.x); y1 = std::fmax(y1, p.y); }
  const float cell = 22.f, margin = 160.f;
  uint32_t gi = 0;
  for (float y = y0 - margin; y < y1 + margin; y += cell)
    for (float x = x0 - margin; x < x1 + margin; x += cell) {
      ++gi;
      V3 p{x + (hash01(gi, 11) - 0.5f) * cell, y + (hash01(gi, 12) - 0.5f) * cell, 0};
      const TrackHit q = t.query(p.x, p.y);
      if (std::fabs(q.lateral) < 34.f) continue;
      // infield: on the inside of the nearest stretch, within the loop's span
      const bool infield = q.lateral * inside > 0;
      // they gather in the country's woods, with a few left standing between them
      const Field land = fieldAt(p.x, p.y);
      const float keep = (infield ? 0.45f : 0.30f) * (land.crop == Crop::Wood ? 1.8f : 0.22f);
      if (hash01(gi, 13) > keep) continue;
      bool free = true;
      for (const auto& [c, r] : busy)
        if ((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y) < (r + 6.f) * (r + 6.f)) { free = false; break; }
      if (!free) continue;
      p.z = terrain.height(p.x, p.y);
      const float kind = hash01(gi, 14);
      // (a wood is of one sort, with a few of the other; what stands alone in a field is broadleaved)
      const float firs = firWood(land) ? 0.88f : land.crop == Crop::Wood ? 0.06f : 0.f;
      const char* part = kind < firs ? "pine" : kind < 0.90f ? "broad" : "bush";
      const float v = 0.85f + 0.3f * hash01(gi, 15);
      out.push_back({part, p, 6.2831853f * hash01(gi, 16), 0.8f + 0.5f * hash01(gi, 17), 1,
                     {v * (0.9f + 0.2f * hash01(gi, 18)), v, v * (0.9f + 0.2f * hash01(gi, 19))}});
    }
  { stand(t, terrain, out); return out; }
}

bool strikable(const Track& t, const SceneryInstance& in) {
  if (spansRoad(in.part)) return false;  // (they span the track, high above it)
  // (trees stand outside a circuit's barrier; a stage's are forestTrees, added by obstaclesFor)
  if (in.part == "pine" || in.part == "pine_lo" || in.part == "broad" || in.part == "birch" || in.part == "bush") return false;
  const float lat = t.query(in.pos.x, in.pos.y).lateral;
  return std::fabs(lat) <= t.barrier(lat);
}

const LaidOut& laidOut(int layout) {
  static std::mutex m;
  static std::map<int, LaidOut> kept;
  std::lock_guard<std::mutex> l(m);
  if (const auto it = kept.find(layout); it != kept.end()) return it->second;
  Track t = Track::layout(layout);
  Terrain g(t);
  std::vector<SceneryInstance> things = placeScenery(t, g);
  LaidOut out{std::move(t), std::move(g), std::move(things), {}, 0};
  if (out.track.kind() == TrackKind::Rally) out.wood = forestTrees(out.track, out.ground, &out.seeds);
  return kept.emplace(layout, std::move(out)).first->second;
}

const std::vector<Obstacle>& obstaclesFor(int layout) {
  static std::mutex m;
  static std::map<int, std::vector<Obstacle>> cache;
  std::lock_guard<std::mutex> l(m);
  auto it = cache.find(layout);
  if (it != cache.end()) return it->second;
  const LaidOut& laid = laidOut(layout);
  const Track& t = laid.track;
  const Terrain& g = laid.ground;
  std::vector<Obstacle> out, more;  // (more: after everything that has an instance of its own)
  for (const SceneryInstance& in : laid.things) {
    if (!strikable(t, in)) continue;
    // a board on its post folds (a third of a rigid hit); anything else is rigid
    const bool board = in.part.rfind("board", 0) == 0;
    out.push_back({in.pos.x, in.pos.y, board ? 0.35f : in.part == "gazebo" ? 0.5f : in.part == "flagpole" ? 0.05f : in.part.rfind("parked", 0) == 0 ? 0.92f : 0.6f, board ? 0.3f : 1.f});
    // a parked car is as long as it is, and a gazebo stands on four legs
    const float c = std::cos(in.yaw), s = std::sin(in.yaw);
    if (in.part.rfind("parked", 0) == 0)
      for (float a : {-1.f, 1.f}) more.push_back({in.pos.x + a * c * (sceneryFootprint(in.part).halfX - 0.9f), in.pos.y + a * s * (sceneryFootprint(in.part).halfX - 0.9f), 0.9f, 1.f});
    if (in.part == "gazebo")
      for (float a : {-1.95f, 1.95f})
        for (float b : {-1.95f, 1.95f}) more.push_back({in.pos.x + a * c - b * s, in.pos.y + a * s + b * c, 0.05f, 1.f});
  }
  out.insert(out.end(), more.begin(), more.end());
  // a stage's trees, as thick as they are drawn (after the rest: the renderer counts on their order)
  for (const ForestTree& f : laid.wood)
    if (f.trunk() > 0.f && std::fabs(t.query(f.p.x, f.p.y).lateral) < t.barrier() + 1.f) out.push_back({f.p.x, f.p.y, f.trunk(), 1.f});
  return cache.emplace(layout, std::move(out)).first->second;
}

float treeHash01(uint32_t a, uint32_t b) {
  uint32_t h = a * 374761393u + b * 668265263u + 0x9E3779B9u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xFFFFFFu) / float(0x1000000);
}

float forestFloor(const Track& t, const Terrain& terrain, float px, float py) {
  const TrackHit q = t.query(px, py);
  return std::fabs(q.lateral) < t.barrier() ? q.height : terrain.drawn(px, py);
}

std::vector<ForestTree> forestTrees(const Track& t, const Terrain& terrain, uint32_t* seeds) {
  std::vector<ForestTree> out;
  if (t.kind() != TrackKind::Rally) return out;
  auto add = [&](ForestTree::Kind k, V3 at, float yaw, float sc, float tall, float phase, V3 tint) {
    if (t.cover() == Cover::Snow) {  // (firs only: no leaf is out in winter, and the undergrowth lies under the snow)
      if (k == ForestTree::Shrub) return;
      if (k == ForestTree::Birch) k = ForestTree::Fir;
    }
    out.push_back({k, at, yaw, sc, tall, phase, tint});
  };
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (float s = 0.f; s < t.length(); s += 10.f) {
    const V3 q = t.centre(s);
    x0 = std::min(x0, q.x); y0 = std::min(y0, q.y);
    x1 = std::max(x1, q.x); y1 = std::max(y1, q.y);
  }
  const std::vector<Clearing> open = clearings(t);
  uint32_t gi = 0;
  // 1. Dense near conifer + birch wall (d = 8.4..24 m, 4.8 m jittered grid)
      for (float y = y0 - 40.f; y < y1 + 40.f; y += 4.8f)
    for (float x = x0 - 40.f; x < x1 + 40.f; x += 4.8f) {
      ++gi;
      const float px = x + (treeHash01(gi, 1u) - 0.5f) * 4.8f;
      const float py = y + (treeHash01(gi, 2u) - 0.5f) * 4.8f;
      const float d = std::fabs(t.query(px, py).lateral);
      if (d < 8.4f || d > 24.f) continue;
      if (treeHash01(gi, 3u) > 0.78f || inClearing(t, open, px, py)) continue;
      const float pz = forestFloor(t, terrain, px, py);
      const float kind = treeHash01(gi, 4u);
      const float v = 0.74f + 0.32f * treeHash01(gi, 5u);
      const V3 tint{v * (0.88f + 0.16f * treeHash01(gi, 6u)), v * 0.96f, v * (0.84f + 0.16f * treeHash01(gi, 7u))};
      const float sc = 0.76f + 0.68f * treeHash01(gi, 8u);
      const float hSc = 0.86f + 0.38f * treeHash01(gi, 9u);
      const float yaw = 6.2831853f * treeHash01(gi, 10u);
      if (kind < 0.46f) add(ForestTree::TallFir, {px, py, pz}, yaw, sc, hSc, treeHash01(gi, 11u) * 6.28f, tint);
      else if (kind < 0.68f) add(ForestTree::Fir, {px, py, pz}, yaw, sc, hSc, treeHash01(gi, 11u) * 6.28f, tint);
      else if (kind < 0.92f) add(ForestTree::Birch, {px, py, pz}, yaw, sc * 0.95f, hSc, treeHash01(gi, 11u) * 6.28f, tint);
      else add(ForestTree::Shrub, {px, py, pz}, yaw, sc * 0.9f, 1.f, treeHash01(gi, 11u) * 6.28f, tint);
    }
  // 2. Dense mid & far forest blanket (spruceMid crossed-card decals covering every hill!)
  for (float cell : {10.5f, 20.f}) {
    const float rMin = cell < 15.f ? 24.f : 110.f;
    const float rMax = cell < 15.f ? 110.f : 280.f;
    const float mgn = rMax + 20.f;
    for (float y = y0 - mgn; y < y1 + mgn; y += cell)
      for (float x = x0 - mgn; x < x1 + mgn; x += cell) {
        ++gi;
        const float px = x + (treeHash01(gi, 21u) - 0.5f) * cell;
        const float py = y + (treeHash01(gi, 22u) - 0.5f) * cell;
        const float d = std::fabs(t.query(px, py).lateral);
        if (d < rMin || d > rMax) continue;
        if (treeHash01(gi, 23u) > 0.76f) continue;
        const float pz = forestFloor(t, terrain, px, py);
        const float v = 0.72f + 0.36f * treeHash01(gi, 24u);
        const V3 tint{v * (0.92f + 0.16f * treeHash01(gi, 25u)), v, v * (0.88f + 0.16f * treeHash01(gi, 26u))};
        add(ForestTree::FarFir, {px, py, pz}, 6.2831853f * treeHash01(gi, 27u),
                 0.82f + 0.65f * treeHash01(gi, 28u), 0.85f + 0.38f * treeHash01(gi, 29u),
                 treeHash01(gi, 30u) * 6.28f, tint);
      }
  }
  // the thicket: two rows of young firs, 2.4 m apart and staggered, where the ground a car can reach
  // ends. The gaps are narrower than a car, so it is trees that stop it, never the barrier behind
  uint32_t id = 40000000u;
  for (float s = 0.f; s < t.length(); s += 2.4f)
    for (float side : {-1.f, 1.f})
      for (int row = 0; row < 2; ++row) {
        ++id;
        const float at = s + 1.2f * float(row) + 0.4f * (treeHash01(id, 1u) - 0.5f), h = t.heading(at);
        const float lat = side * (22.4f + 1.5f * float(row) + 0.4f * (treeHash01(id, 2u) - 0.5f));
        const V3 c = t.centre(at);
        const float px = c.x - std::sin(h) * lat, py = c.y + std::cos(h) * lat;
        if (std::fabs(t.query(px, py).lateral) < 21.8f) continue;  // (inside a tight bend the rows would cross)
        const float v = 0.70f + 0.30f * treeHash01(id, 3u);
        add(ForestTree::FarFir, {px, py, forestFloor(t, terrain, px, py)}, 6.2831853f * treeHash01(id, 4u), 0.50f + 0.30f * treeHash01(id, 5u),
            0.9f + 0.3f * treeHash01(id, 6u), 6.28f * treeHash01(id, 7u), {v * 0.95f, v, v * 0.9f});
      }
  if (seeds) *seeds = gi;
  return out;
}

bool buildingBetween(const std::vector<SceneryInstance>& things, V3 a, V3 b) {
  for (const SceneryInstance& in : things) {
    const Footprint f = sceneryFootprint(in.part);
    if (std::min(f.halfX, f.halfY) < 4.f || in.part == "water") continue;  // (street furniture is low; a water tower stands on legs)
    const float c = std::cos(in.yaw), sn = std::sin(in.yaw);
    auto own = [&](V3 p) { const float x = p.x - in.pos.x, y = p.y - in.pos.y; return V3{x * c + y * sn, -x * sn + y * c, 0}; };
    const V3 p = own(a), q = own(b);
    float t0 = 0.f, t1 = 1.f;  // the part of the line within the plan's two slabs
    auto slab = [&](float from, float to, float half) {
      const float d = to - from;
      if (std::fabs(d) < 1e-6f) { if (std::fabs(from) > half) t1 = -1.f; return; }
      const float u = (-half - from) / d, v = (half - from) / d;
      t0 = std::max(t0, std::min(u, v)), t1 = std::min(t1, std::max(u, v));
    };
    slab(p.x, q.x, f.halfX * in.stretchX * in.scale + 0.5f), slab(p.y, q.y, f.halfY * in.scale + 0.5f);
    if (t0 <= t1) return true;
  }
  return false;
}

bool billboardBetween(const std::vector<SceneryInstance>& things, V3 eye, V3 car) {
  for (const SceneryInstance& in : things) {
    if (in.part != "billboard") continue;
    // its face (scenery.sculta): 6 m to either side along its own x, from 2 to 5 m up
    const float c = std::cos(in.yaw), sn = std::sin(in.yaw);
    auto own = [&](V3 p) { const float x = p.x - in.pos.x, y = p.y - in.pos.y; return V3{x * c + y * sn, -x * sn + y * c, p.z - in.pos.z}; };
    const V3 p = own(eye), q = own(car);
    if (std::fabs(p.y - q.y) < 1e-4f || p.y * q.y > 0.f) continue;  // (both on one side of it)
    const V3 at = p + (q - p) * (p.y / (p.y - q.y));
    // (and a metre round it: the car is more than its middle)
    if (std::fabs(at.x) < 7.f && at.z > 1.f && at.z < 6.f) return true;
  }
  return false;
}

V3 televisionEye(int layout, const Track& track, V3 car) {
  const float L = track.length(), s = track.query(car.x, car.y).s;
  const int n = std::max(1, int(L / kPostGap));
  const std::vector<V3>* stage = track.kind() == TrackKind::Rally ? &stagePosts(layout) : nullptr;
  const float off = track.barrier() + 4.6f;
  // behind a speedway's wall, on a tower: the catch fence's top is 6.4 m up and 1.6 m in over the track (bakeOvalFence), and
  // from 3.6 m behind it a car 5 m off the wall is seen over that from 15 m
  auto up = [&](float side) { return side * track.outerSide() > 0.f ? 15.f : 5.f; };
  auto post = [&](int k, bool across, bool close) {
    const int kk = ((k % n) + n) % n;
    if (stage) return (*stage)[size_t(kk)];
    const float side = (kk % 2 != 0) != across ? 1.f : -1.f, own = track.barrier(side);
    const float sp = std::fmod(float(kk) * kPostGap, L), lat = side * (close ? own + 0.8f : own < track.barrier() ? own + 3.6f : off), h = track.heading(sp);
    V3 e = track.centre(sp) + V3{-std::sin(h) * lat, std::cos(h) * lat, 0.f};
    e.z = std::max(e.z, track.query(e.x, e.y).height) + up(side);
    return e;
  };
  const std::vector<V3>& trees = treesFor(layout);
  const std::vector<SceneryInstance>& things = laidOut(layout).things;
  auto clear = [&](V3 e) {
    const float dx = car.x - e.x, dy = car.y - e.y, l2 = dx * dx + dy * dy;
    for (const V3& t : trees) {
      const float u = std::min(1.f, std::max(0.f, ((t.x - e.x) * dx + (t.y - e.y) * dy) / std::max(l2, 1e-6f)));
      const float qx = e.x + u * dx - t.x, qy = e.y + u * dy - t.y;
      if (qx * qx + qy * qy < t.z * t.z) return false;
    }
    return !buildingBetween(things, e, car) && !billboardBetween(things, e, car);
  };
  // the post the car is coming to; if something stands in its way, the next one with a clear view (a director cutting
  // away), else the one behind, else one across the track, else (between a town's
  // blocks) one right behind the barrier
  const int k0 = int(std::ceil((s - 30.f) / kPostGap));
  for (int way = 0; way < (stage ? 1 : 4); ++way)
    for (int k : {k0, k0 + 1, k0 - 1, k0 + 2}) {
      const V3 e = post(k, way % 2 != 0, way >= 2);
      if (len(e - car) < 220.f && clear(e)) return e;
    }
  // none: at least not from inside a building
  for (int way = 0; way < 4; ++way)
    if (const V3 e = post(k0, way % 2 != 0, way >= 2); !buildingBetween(things, e, e)) return e;
  return post(k0, false, false);
}

const std::vector<V3>& stagePosts(int layout) {
  static std::mutex m;
  static std::map<int, std::vector<V3>> cache;
  const std::vector<V3>& trees = treesFor(layout);
  std::lock_guard<std::mutex> l(m);
  auto it = cache.find(layout);
  if (it != cache.end()) return it->second;
  const Track t = Track::layout(layout);
  std::vector<V3> out;
  const int n = std::max(1, int(t.length() / kPostGap));
  for (int k = 0; k < n; ++k) {
    // within 40 m either way, the spot on either verge furthest from the crowns
    float best = -1e9f;
    V3 at{};
    for (float off = -40.f; off <= 40.f; off += 4.f)
      for (float lat : {-1.f, 1.f}) {
        const float s = std::fmod(float(k) * kPostGap + off + t.length(), t.length()), h = t.heading(s);
        const float y = lat * (t.tarmacHalf() + 1.2f);
        V3 e = t.centre(s) + V3{-std::sin(h) * y, std::cos(h) * y, 0.f};
        float room = 6.f;
        for (const V3& c : trees) room = std::min(room, std::hypot(c.x - e.x, c.y - e.y) - kCrownFull * c.z);
        room -= 0.01f * std::fabs(off);
        if (room > best) { best = room; e.z = t.query(e.x, e.y).height + 2.4f; at = e; }
      }
    out.push_back(at);
  }
  return cache.emplace(layout, std::move(out)).first->second;
}

float leafiness(int layout, V3 p) {
  constexpr float kFar = 50.f, kUp = 2.f;
  float sum = 0.f;
  for (const V3& t : treesFor(layout)) {
    const float d2 = (t.x - p.x) * (t.x - p.x) + (t.y - p.y) * (t.y - p.y);
    if (d2 < kFar * kFar) sum += 3.14159265f * t.z * t.z / (d2 + kUp * kUp + t.z * t.z);
  }
  return std::min(sum / (0.5f * 3.14159265f * std::log(1.f + kFar * kFar / (kUp * kUp))), 1.f);
}

const std::vector<V3>& treesFor(int layout) {
  static std::mutex m;
  static std::map<int, std::vector<V3>> cache;
  std::lock_guard<std::mutex> l(m);
  auto it = cache.find(layout);
  if (it != cache.end()) return it->second;
  const LaidOut& laid = laidOut(layout);
  const Track& t = laid.track;
  const Terrain& g = laid.ground;
  std::vector<V3> out;
  // (a stage's wood is its own; 2.9 m: most of a crown 3.8 m at its widest, scale 1. The far
  // hills are left out, further from the road than a camera sees)
  if (t.kind() == TrackKind::Rally) {
    for (const ForestTree& f : laid.wood)
      if (f.kind != ForestTree::Shrub && std::fabs(t.query(f.p.x, f.p.y).lateral) < 110.f) out.push_back({f.p.x, f.p.y, 2.9f * f.scale});
    return cache.emplace(layout, std::move(out)).first->second;
  }
  for (const SceneryInstance& in : laid.things) {
    const bool pine = in.part == "pine" || in.part == "pine_lo", broad = in.part == "broad" || in.part == "birch";
    if (pine || broad) out.push_back({in.pos.x, in.pos.y, (pine ? 2.2f : 2.0f) * in.scale});
  }
  return cache.emplace(layout, std::move(out)).first->second;
}

namespace {

// Procedural multi-frond conifer ported from outoffocus/src/art/flora.cpp:
// drooping 3-lobed branch fronds + inner shaded core skirt (or open-crown pine
// with upswept bark limbs & tufted needle pads), Z-up, 12 floats/vertex.
// uv.x carries spine-to-rim edge weight (0 spine, 1 rim) for shader needle fraying.
void bakeFrondPine(std::vector<float>& out, const SceneryInstance& in) {
  const uint32_t seed = uint32_t(std::abs(int(std::floor(in.pos.x * 7.f)))) * 374761393u
                      + uint32_t(std::abs(int(std::floor(in.pos.y * 7.f)))) * 668265263u + 1442695041u;
  auto rnd = [&](uint32_t k) { return hash01(seed, k); };
  const float sc = in.scale;
  const float cy = std::cos(in.yaw), sy = std::sin(in.yaw);
  auto emitV = [&](V3 lp, V3 ln, V3 col, float u, float v, float kind) {
    const float wx = in.pos.x + (cy * lp.x - sy * lp.y) * sc;
    const float wy = in.pos.y + (sy * lp.x + cy * lp.y) * sc;
    const float wz = in.pos.z + lp.z * sc;
    const float nl = std::sqrt(ln.x * ln.x + ln.y * ln.y + ln.z * ln.z) + 1e-8f;
    const float wnx = (cy * ln.x - sy * ln.y) / nl;
    const float wny = (sy * ln.x + cy * ln.y) / nl;
    const float wnz = ln.z / nl;
    const float data[12] = {wx, wy, wz, wnx, wny, wnz,
                            col.x * in.tint.x, col.y * in.tint.y, col.z * in.tint.z,
                            u, v, kind};
    out.insert(out.end(), data, data + 12);
  };
  auto emitTri = [&](V3 a, V3 b, V3 c, V3 na, V3 nb, V3 nc, V3 ca, V3 cb, V3 cc,
                     float ea, float eb, float ec, float rough, float kind) {
    emitV(a, na, ca, ea, rough, kind);
    emitV(b, nb, cb, eb, rough, kind);
    emitV(c, nc, cc, ec, rough, kind);
  };
  auto addFrustum = [&](V3 p0, V3 p1, float r0, float r1, int segs, V3 c0, V3 c1, float kind) {
    V3 d{p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
    const float dl = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) + 1e-8f;
    d = {d.x / dl, d.y / dl, d.z / dl};
    V3 ref = std::fabs(d.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0};
    V3 u{d.y * ref.z - d.z * ref.y, d.z * ref.x - d.x * ref.z, d.x * ref.y - d.y * ref.x};
    const float ul = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z) + 1e-8f;
    u = {u.x / ul, u.y / ul, u.z / ul};
    V3 w{d.y * u.z - d.z * u.y, d.z * u.x - d.x * u.z, d.x * u.y - d.y * u.x};
    for (int i = 0; i < segs; ++i) {
      const float a0 = 6.2831853f * float(i) / float(segs);
      const float a1 = 6.2831853f * float(i + 1) / float(segs);
      const float ca0 = std::cos(a0), sa0 = std::sin(a0), ca1 = std::cos(a1), sa1 = std::sin(a1);
      V3 n0{u.x * ca0 + w.x * sa0, u.y * ca0 + w.y * sa0, u.z * ca0 + w.z * sa0};
      V3 n1{u.x * ca1 + w.x * sa1, u.y * ca1 + w.y * sa1, u.z * ca1 + w.z * sa1};
      V3 q00{p0.x + n0.x * r0, p0.y + n0.y * r0, p0.z + n0.z * r0};
      V3 q01{p0.x + n1.x * r0, p0.y + n1.y * r0, p0.z + n1.z * r0};
      V3 q10{p1.x + n0.x * r1, p1.y + n0.y * r1, p1.z + n0.z * r1};
      V3 q11{p1.x + n1.x * r1, p1.y + n1.y * r1, p1.z + n1.z * r1};
      emitTri(q00, q01, q11, n0, n1, n1, c0, c0, c1, 0.f, 0.f, 0.f, 0.94f, kind);
      emitTri(q00, q11, q10, n0, n1, n0, c0, c1, c1, 0.f, 0.f, 0.f, 0.94f, kind);
    }
  };
  auto addFrond = [&](V3 base, float ang, float len, float wid, float droop, V3 cIn, V3 cTop, V3 cTip) {
    const float fx = std::cos(ang), fy = std::sin(ang);
    const float sx = -fy, sy2 = fx;
    auto at = [&](float u, float s, float dk) {
      return V3{base.x + fx * len * u + sx * wid * s, base.y + fy * len * u + sy2 * wid * s, base.z - droop * dk};
    };
    const V3 l1 = at(0.42f, 0.72f, 0.25f);
    const V3 r1 = at(0.42f, -0.72f, 0.25f);
    const V3 mid = at(0.54f, 0.0f, 0.22f);
    const V3 l2 = at(0.84f, 0.85f, 0.78f);
    const V3 r2 = at(0.84f, -0.85f, 0.78f);
    const V3 tip = at(1.04f, 0.0f, 0.98f);
    const V3 nUp{fx * 0.18f, fy * 0.18f, 0.98f};
    const V3 nl{fx * 0.18f + sx * 0.42f, fy * 0.18f + sy2 * 0.42f, 0.88f};
    const V3 nr{fx * 0.18f - sx * 0.42f, fy * 0.18f - sy2 * 0.42f, 0.88f};
    // 6-tri drooping 3-lobed spray; edge weight 0 on spine/base -> 1 on outer rim/lobes
    emitTri(base, l1, mid, nUp, nl, nUp, cIn, cTop, cTop, 0.0f, 1.0f, 0.0f, 0.88f, float(kMatFoliage));
    emitTri(base, mid, r1, nUp, nUp, nr, cIn, cTop, cTop, 0.0f, 0.0f, 1.0f, 0.88f, float(kMatFoliage));
    emitTri(l1, l2, mid, nl, nl, nUp, cTop, cTip, cTop, 1.0f, 1.0f, 0.0f, 0.88f, float(kMatFoliage));
    emitTri(mid, r2, r1, nUp, nr, nr, cTop, cTip, cTop, 0.0f, 1.0f, 1.0f, 0.88f, float(kMatFoliage));
    emitTri(mid, l2, tip, nUp, nl, nUp, cTop, cTip, cTip, 0.0f, 1.0f, 0.92f, 0.88f, float(kMatFoliage));
    emitTri(mid, tip, r2, nUp, nUp, nr, cTop, cTip, cTip, 0.0f, 0.92f, 1.0f, 0.88f, float(kMatFoliage));
  };
  auto addSkirt = [&](V3 ctr, float rad, float h, int n, V3 cTop, V3 cRim, uint32_t sKey) {
    const V3 apex{ctr.x, ctr.y, ctr.z + h};
    std::vector<V3> ring(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
      const float a = 6.2831853f * (float(i) + 0.25f * rnd(sKey + uint32_t(i))) / float(n);
      const float rr = rad * ((i & 1) ? 0.68f : 1.0f) * (0.86f + 0.26f * rnd(sKey + 29u + uint32_t(i)));
      const float dz = ((i & 1) ? 0.14f : -0.06f) * h;
      ring[size_t(i)] = {ctr.x + rr * std::cos(a), ctr.y + rr * std::sin(a), ctr.z + dz};
    }
    for (int i = 0; i < n; ++i) {
      const V3 a = ring[size_t(i)], b = ring[size_t((i + 1) % n)];
      V3 na{a.x - ctr.x, a.y - ctr.y, rad * 0.85f};
      V3 nb{b.x - ctr.x, b.y - ctr.y, rad * 0.85f};
      emitTri(a, b, apex, na, nb, {0, 0, 1}, cRim, cRim, cTop, 0.65f, 0.65f, 0.0f, 0.90f, float(kMatFoliage));
    }
  };

  const bool openHabit = rnd(1u) < 0.20f;
  const V3 barkLow{0.23f, 0.16f, 0.11f}, barkHigh{0.18f, 0.13f, 0.10f};
  const float tintVar = rnd(2u);
  if (openHabit) {
    // Open-crown pine: bare flared trunk + 5 golden-angle upswept limbs + flattened needle pads
    const float H = 11.4f + 2.2f * rnd(3u);
    addFrustum({0, 0, -0.15f}, {0, 0, 1.3f}, 0.34f, 0.23f, 6, barkLow, barkLow, float(kMatBark));
    addFrustum({0, 0, 1.3f}, {0, 0, 6.2f}, 0.23f, 0.15f, 6, barkLow, barkHigh, float(kMatBark));
    addFrustum({0, 0, 6.2f}, {0, 0, H * 0.92f}, 0.15f, 0.05f, 6, barkHigh, barkHigh, float(kMatBark));
    float a = rnd(4u) * 6.2831853f;
    for (int i = 0; i < 5; ++i) {
      const float f = (float(i) + 0.35f * rnd(10u + uint32_t(i))) / 5.0f;
      a += 2.39996f + 0.45f * (rnd(20u + uint32_t(i)) - 0.5f);
      const float reach = (1.5f + 1.0f * rnd(30u + uint32_t(i))) * (1.0f - 0.42f * f);
      const float el = 0.26f + 0.32f * rnd(40u + uint32_t(i));
      const V3 p{0, 0, 5.4f + (H * 0.88f - 5.4f) * f};
      const V3 e{std::cos(a) * std::cos(el) * reach, std::sin(a) * std::cos(el) * reach, p.z + std::sin(el) * reach};
      addFrustum(p, e, 0.085f, 0.03f, 5, barkLow, barkHigh, float(kMatBark));
      const float pr = 1.05f + 0.35f * rnd(50u + uint32_t(i));
      const V3 cIn{0.05f, 0.12f, 0.06f};
      const V3 cTop{0.08f + 0.03f * (f + tintVar), 0.20f + 0.05f * f, 0.08f + 0.02f * tintVar};
      const V3 cTip{0.12f + 0.04f * (f + tintVar), 0.25f + 0.06f * f, 0.10f};
      addSkirt({e.x, e.y, e.z - pr * 0.15f}, pr * 0.65f, pr * 0.42f, 5, cTop, cIn, 100u + uint32_t(i) * 17u);
      const float a0 = rnd(60u + uint32_t(i)) * 6.2831853f;
      for (int k = 0; k < 4; ++k) {
        const float fa = a0 + 6.2831853f * float(k) / 4.0f + 0.35f * (rnd(70u + uint32_t(i * 4 + k)) - 0.5f);
        addFrond({e.x, e.y, e.z + pr * 0.06f}, fa, pr * (0.95f + 0.28f * rnd(90u + uint32_t(i * 4 + k))), pr * 0.48f, pr * 0.26f, cIn, cTop, cTip);
      }
    }
    const V3 topC{0.0f, 0.0f, H * 0.94f};
    const V3 cIn{0.06f, 0.14f, 0.06f}, cTop{0.11f, 0.24f, 0.09f}, cTip{0.14f, 0.29f, 0.11f};
    addSkirt({topC.x, topC.y, topC.z - 0.15f}, 0.9f, 0.65f, 5, cTop, cIn, 200u);
    for (int k = 0; k < 4; ++k)
      addFrond(topC, 1.5708f * float(k) + a, 1.15f, 0.52f, 0.28f, cIn, cTop, cTip);
    return;
  }

  // Standard drooping spruce habit: flared bark trunk + 5 tiered frond whorls + jagged spire
  const float H = 12.2f + 1.4f * rnd(5u);
  const float cb = 1.9f;
  const float R = 2.65f + 0.35f * rnd(6u);
  addFrustum({0, 0, -0.15f}, {0, 0, 1.1f}, 0.32f, 0.22f, 5, barkLow, barkLow, float(kMatBark));
  addFrustum({0, 0, 1.1f}, {0, 0, 5.5f}, 0.22f, 0.13f, 5, barkLow, barkHigh, float(kMatBark));
  addFrustum({0, 0, 5.5f}, {0, 0, H * 0.92f}, 0.13f, 0.04f, 5, barkHigh, barkHigh, float(kMatBark));
  const int layers = 5;
  const float span = H - cb - 1.6f;
  for (int i = 0; i < layers; ++i) {
    const float f = float(i) / float(layers);
    const float z = cb + span * f * 0.92f;
    const float rad = R * (1.0f - f * 0.76f);
    const float h = (span / float(layers)) * 1.85f * (1.0f - f * 0.10f);
    const float sun = 0.55f + 0.45f * f;
    const V3 cIn{0.045f * sun, 0.105f * sun, 0.052f * sun};
    const V3 cTop{(0.075f + 0.025f * tintVar) * (0.72f + 0.42f * f),
                  (0.175f + 0.045f * tintVar) * (0.72f + 0.42f * f),
                  (0.072f + 0.015f * tintVar) * (0.72f + 0.42f * f)};
    const V3 cTip{cTop.x * 1.24f + 0.018f, cTop.y * 1.22f + 0.015f, cTop.z * 1.05f};
    addSkirt({0, 0, z}, rad * 0.62f, h * 1.08f, 5, cTop, cIn, 300u + uint32_t(i) * 41u);
    const int nf = i < 3 ? 6 : 5;
    const float a0 = rnd(400u + uint32_t(i)) * 6.2831853f;
    for (int k = 0; k < nf; ++k) {
      const uint32_t ks = 500u + uint32_t(i * 19 + k * 7);
      if (i > 0 && rnd(ks) < 0.12f) continue;  // missing branch gap
      const float ang = a0 + 6.2831853f * (float(k) + 0.35f * (rnd(ks + 1u) - 0.5f)) / float(nf);
      const float len = rad * (0.82f + 0.36f * rnd(ks + 2u));
      const float wid = len * 0.38f * (0.85f + 0.30f * rnd(ks + 3u));
      const float droop = h * (0.55f + 0.35f * rnd(ks + 4u)) + len * 0.18f;
      addFrond({0, 0, z + h * 0.48f}, ang, len, wid, droop, cIn, cTop, cTip);
    }
  }
  const V3 spTop{0.10f + 0.02f * tintVar, 0.22f + 0.04f * tintVar, 0.09f};
  const V3 spRim{0.055f, 0.13f, 0.06f};
  addSkirt({0, 0, cb + span * 0.90f}, R * 0.34f, 2.3f, 5, spTop, spRim, 900u);
  addSkirt({0, 0, cb + span * 0.90f + 1.15f}, R * 0.18f, 2.2f, 5, spTop, spRim, 930u);
}

// Lightweight conifer silhouette (84 tris) for distant forest trees:
// 4 drooping multi-lobe bough tiers with gaps + slender bark trunk + sharp spire,
// eliminating blocky pyramid cones while staying under the 112 MB Forest budget.
void bakeMidPine(std::vector<float>& out, const SceneryInstance& in) {
  const uint32_t seed = uint32_t(std::abs(int(std::floor(in.pos.x * 7.f)))) * 374761393u
                      + uint32_t(std::abs(int(std::floor(in.pos.y * 7.f)))) * 668265263u + 9912345u;
  auto rnd = [&](uint32_t k) { return hash01(seed, k); };
  const float sc = in.scale;
  const float cy = std::cos(in.yaw), sy = std::sin(in.yaw);
  auto emitV = [&](V3 lp, V3 ln, V3 col, float u, float v, float kind) {
    const float wx = in.pos.x + (cy * lp.x - sy * lp.y) * sc;
    const float wy = in.pos.y + (sy * lp.x + cy * lp.y) * sc;
    const float wz = in.pos.z + lp.z * sc;
    const float nl = std::sqrt(ln.x * ln.x + ln.y * ln.y + ln.z * ln.z) + 1e-8f;
    const float data[12] = {wx, wy, wz, (cy * ln.x - sy * ln.y) / nl, (sy * ln.x + cy * ln.y) / nl, ln.z / nl,
                            col.x * in.tint.x, col.y * in.tint.y, col.z * in.tint.z, u, v, kind};
    out.insert(out.end(), data, data + 12);
  };
  auto tri = [&](V3 a, V3 b, V3 c, V3 na, V3 nb, V3 nc, V3 ca, V3 cb, V3 cc, float ea, float eb, float ec, float kind) {
    emitV(a, na, ca, ea, 0.9f, kind);
    emitV(b, nb, cb, eb, 0.9f, kind);
    emitV(c, nc, cc, ec, 0.9f, kind);
  };
  // 4-sided tapered bark trunk (8 tris)
  const V3 bCol{0.18f, 0.13f, 0.09f};
  for (int i = 0; i < 4; ++i) {
    const float a0 = 1.5708f * float(i), a1 = 1.5708f * float(i + 1);
    const V3 n0{std::cos(a0), std::sin(a0), 0}, n1{std::cos(a1), std::sin(a1), 0};
    tri({n0.x * 0.24f, n0.y * 0.24f, -0.1f}, {n1.x * 0.24f, n1.y * 0.24f, -0.1f}, {n1.x * 0.05f, n1.y * 0.05f, 10.6f},
        n0, n1, n1, bCol, bCol, bCol, 0, 0, 0, float(kMatBark));
    tri({n0.x * 0.24f, n0.y * 0.24f, -0.1f}, {n1.x * 0.05f, n1.y * 0.05f, 10.6f}, {n0.x * 0.05f, n0.y * 0.05f, 10.6f},
        n0, n1, n0, bCol, bCol, bCol, 0, 0, 0, float(kMatBark));
  }
  // 4 ragged drooping frond tiers (6-lobe star skirts w/ frayed rims = 12 tris each -> 48) + narrow spire (6)
  // Actually each tier = 6 drooping individual triangular fronds (12 tris if 2-tri kite!) = 4*12 + 6 = 54 + 8 = 62 tris!
  // Better: 5 tiers × 5 2-tri drooping diamond fronds (50) + spire (6) + trunk (8) = 64 tris total!
  const float tintVar = rnd(2u);
  const float R = 2.6f + 0.4f * rnd(3u);
  for (int t = 0; t < 5; ++t) {
    const float f = float(t) / 5.0f;
    const float z = 1.9f + f * 7.2f;
    const float rad = R * (1.0f - f * 0.72f);
    const float droop = 1.45f * (1.0f - f * 0.3f);
    const float sun = 0.50f + 0.50f * f;
    const V3 cIn{0.032f * sun, 0.072f * sun, 0.036f * sun};
    const V3 cTip{(0.055f + 0.02f * tintVar) * sun, (0.135f + 0.035f * tintVar) * sun, (0.052f + 0.012f * tintVar) * sun};
    const float a0 = rnd(10u + uint32_t(t)) * 6.2831853f;
    for (int k = 0; k < 5; ++k) {
      const uint32_t ks = 30u + uint32_t(t * 11 + k * 5);
      const float ang = a0 + 6.2831853f * (float(k) + 0.35f * (rnd(ks) - 0.5f)) / 5.0f;
      const float len = rad * (0.82f + 0.38f * rnd(ks + 1u));
      const float wid = len * 0.44f;
      const float fx = std::cos(ang), fy = std::sin(ang), sx = -fy, sy2 = fx;
      const V3 base{0, 0, z + 0.35f};
      const V3 l{fx * len * 0.48f + sx * wid, fy * len * 0.48f + sy2 * wid, z - droop * 0.45f};
      const V3 r{fx * len * 0.48f - sx * wid, fy * len * 0.48f - sy2 * wid, z - droop * 0.45f};
      const V3 tip{fx * len, fy * len, z - droop * (0.85f + 0.3f * rnd(ks + 2u))};
      const V3 nUp{fx * 0.25f, fy * 0.25f, 0.96f};
      tri(base, l, tip, nUp, nUp, nUp, cIn, cTip, cTip, 0.0f, 0.95f, 1.0f, float(kMatFoliage));
      tri(base, tip, r, nUp, nUp, nUp, cIn, cTip, cTip, 0.0f, 1.0f, 0.95f, float(kMatFoliage));
    }
  }
  const V3 spTop{0.055f + 0.02f * tintVar, 0.135f + 0.03f * tintVar, 0.055f};
  const V3 spIn{0.030f, 0.068f, 0.034f};
  for (int i = 0; i < 4; ++i) {
    const float a0 = 1.5708f * float(i), a1 = 1.5708f * float(i + 1);
    const V3 p0{std::cos(a0) * 0.72f, std::sin(a0) * 0.72f, 8.9f};
    const V3 p1{std::cos(a1) * 0.72f, std::sin(a1) * 0.72f, 8.9f};
    tri(p0, p1, {0, 0, 12.2f}, {std::cos(a0), std::sin(a0), 0.7f}, {std::cos(a1), std::sin(a1), 0.7f}, {0, 0, 1},
        spIn, spIn, spTop, 0.8f, 0.8f, 0.0f, float(kMatFoliage));
  }
}

}  // namespace

SignCell signCell(const std::string& name, int sign) {
  const int n = std::max(sign, 0);
  float x = 0, y = 0, w = 1024, h = 0;
  if (name == "checkpoint_panel") { x = float(n % 2) * 1024.f; y = 1536.f + float(n / 2 % 2) * 102.f; h = 102.f; }
  else if (name == "bridge_panel") { y = 1740.f + float(n % 2) * 110.f; w = 2048.f; h = 109.f; }
  else if (name == "gantry_panel") { y = 1960.f; h = 64.f; }
  else { x = float(n % 12 % 2) * 1024.f; y = float(n % 12 / 2) * 256.f; h = 256.f; }
  // (a pixel in from its edges, so that its neighbours do not show)
  return {(x + 1.f) / 2048.f, (y + 1.f) / 2048.f, (w - 2.f) / 2048.f, (h - 2.f) / 2048.f};
}

std::vector<StandSeat> standSeats(const SceneryInstance& in) {
  std::vector<StandSeat> out;
  const float c = std::cos(in.yaw), s = std::sin(in.yaw);
  const uint32_t which = uint32_t(int(in.pos.x) * 31 + int(in.pos.y) * 17);
  for (int row = 0; row < 10; ++row)
    for (int k = 0; k < 108; ++k) {
      if (k % 22 > 19) continue;  // an aisle, two seats wide
      const float x = -29.4f + 0.55f * float(k), y = 5.12f - 1.2f * float(row), z = 0.9f * float(row + 1);
      const uint32_t id = which + uint32_t(row * 211 + k);
      // three seats in four taken, people in parties and the ends emptier (priors)
      const float party = hash01(which + uint32_t(row * 37 + k / 3), 91u);
      const bool taken = hash01(id, 92u) < (party < 0.18f ? 0.15f : 0.93f) - 0.25f * std::pow(std::fabs(x) / 29.4f, 4.f);
      out.push_back({{in.pos.x + c * x - s * y, in.pos.y + s * x + c * y, in.pos.z + z}, in.yaw + 1.5707963f, row, taken});
    }
  return out;
}

namespace {
// Triangles made here from `from` on, wound to face their own normals: seen from the other side the shader turns a normal over, and shop signs,
// awnings' valances, seats and parked cars' wheels were lit from behind and mirrored the sky as at a glancing angle
void faceAsLit(std::vector<float>& out, size_t from) {
  for (size_t i = from; i + 36 <= out.size(); i += 36) {
    auto at = [&](size_t k) { return V3{out[i + 12 * k], out[i + 12 * k + 1], out[i + 12 * k + 2]}; };
    if (dot(cross(at(1) - at(0), at(2) - at(0)), V3{out[i + 3], out[i + 4], out[i + 5]}) < 0.f)
      std::swap_ranges(out.begin() + std::ptrdiff_t(i + 12), out.begin() + std::ptrdiff_t(i + 24), out.begin() + std::ptrdiff_t(i + 24));
  }
}

void bakeSeats(std::vector<float>& out, const SceneryInstance& in) {
  for (const StandSeat& q : standSeats(in)) {
    const V3 f{std::cos(q.yaw), std::sin(q.yaw), 0.f}, l{-f.y, f.x, 0.f}, up{0, 0, 1};
    auto quad = [&](V3 a, V3 b, V3 d, V3 n) {
      const V3 e = b + (d - a);
      for (V3 p : {a, b, e, a, e, d}) out.insert(out.end(), {p.x, p.y, p.z, n.x, n.y, n.z, 0.020f, 0.085f, 0.33f, 0.f, 0.45f, float(kMatPlain)});
    };
    const V3 o = q.pos + up * kSeatHigh, r = l * -0.23f, across = l * 0.46f;
    if (!q.taken) {  // (under a sitter these are out of sight; left out, they save the baked mesh 3 MB)
      quad(o + r - f * 0.18f, o + r - f * 0.18f + across, o + r + f * 0.24f, up);                           // the pan
      quad(o + r + f * 0.24f - up * 0.09f, o + r + f * 0.24f - up * 0.09f + across, o + r + f * 0.24f, f);  // its lip
    }
    quad(o + r - f * 0.18f, o + r - f * 0.18f + across, o + r - f * 0.25f + up * 0.38f, norm(f + up * 0.18f));      // the back
  }
}

// The posters on street furniture: round an advertising column, on a bus shelter's end, over a kiosk's hatch
void bakePosters(std::vector<float>& out, const SceneryInstance& in) {
  const float c = std::cos(in.yaw), s = std::sin(in.yaw);
  const uint32_t id = uint32_t(int(in.pos.x) * 89 + int(in.pos.y) * 151);
  // a picture `w` wide from corner a along e (unit), its foot at a.z, facing n
  auto poster = [&](V3 a, V3 e, V3 n, float w, float h, int sign, float u0, float u1) {
    const SignCell cell = signCell("billboard", sign);
    const float X[6] = {0, 1, 1, 0, 1, 0}, Z[6] = {0, 0, 1, 0, 1, 1};
    for (int i = 0; i < 6; ++i) {
      const V3 p = a + e * (w * X[i]) + V3{0, 0, h * Z[i]};
      out.insert(out.end(), {in.pos.x + c * p.x - s * p.y, in.pos.y + s * p.x + c * p.y, in.pos.z + p.z, c * n.x - s * n.y, s * n.x + c * n.y, 0.f, 1.f, 1.f, 1.f,
                             cell.u + cell.w * (u0 + (u1 - u0) * X[i]), cell.v + cell.h * (1.f - Z[i]), float(kMatAdvert)});
    }
  };
  auto sign = [&](uint32_t k) { return std::min(int(12.f * hash01(id + k, 81)), 11); };
  if (in.part == "column") {
    // three bands of posters, four round it, each over five of its twenty sides
    const int sides = 20;
    for (int band = 0; band < 3; ++band)
      for (int k = 0; k < sides; ++k) {
        const float a0 = 6.2831853f * (float(k) + 5.f * 0.31f * float(band)) / float(sides), a1 = a0 + 6.2831853f / float(sides), r = 0.632f;
        const V3 p0{r * std::cos(a0), r * std::sin(a0), 0.42f + 0.94f * float(band)}, p1{r * std::cos(a1), r * std::sin(a1), p0.z};
        const float am = 0.5f * (a0 + a1), u = float(k % 5) / 5.f;
        poster(p0, norm(p1 - p0), {std::cos(am), std::sin(am), 0.f}, len(p1 - p0), 0.88f, sign(uint32_t(band * 4 + k / 5)), 0.2f + 0.6f * u, 0.2f + 0.6f * (u + 0.2f));
      }
  } else if (in.part == "shelter") {
    // (its middle part, a tall poster out of a wide picture)
    for (int k = 0; k < 2; ++k) {
      const float d = k ? -1.f : 1.f;
      const V3 a{k ? 1.94f : 2.16f, -0.05f - 0.55f * d, 0.f}, e{0, d, 0}, n{d, 0, 0};
      const int of = sign(1u + uint32_t(k));
      poster(a + V3{0, 0, 0.30f}, e, n, 1.10f, 0.85f, of, 0.03f, 0.02f);  // (its ground)
      poster(a + V3{0, 0, 1.15f}, e, n, 1.10f, 0.30f, of, 0.f, 1.f);
      poster(a + V3{0, 0, 1.45f}, e, n, 1.10f, 0.60f, of, 0.03f, 0.02f);
    }
  } else {
    poster({-1.10f, 1.29f, 2.42f - 0.02f}, {1, 0, 0}, {0, 1, 0}, 2.2f, 0.20f, sign(3), 1.f, 0.f);
  }
}

// One bay of a speedway's catch fence, +y the track's side: a post at its start, steel cables along it, and the mesh, all upright to
// 4.8 m and then bent in over the track. (Posts up to 6 m apart and cables 0.25 to 0.5 m apart are what the makers of tested fences
// give; the height and the bend are priors, after photographs.)
void bakeOvalFence(std::vector<float>& out, const SceneryInstance& in) {
  const float c = std::cos(in.yaw), s = std::sin(in.yaw), L = 5.f * in.stretchX;
  constexpr int kBends = 5;
  static const V3 line[kBends] = {{0, 0, 0}, {0, 0, 4.8f}, {0, 0.30f, 5.50f}, {0, 0.85f, 6.05f}, {0, 1.60f, 6.40f}};
  auto quad = [&](V3 a, V3 b, V3 e, V3 d, V3 n, V3 col, float metal, float rough, CarMaterial m) {
    const V3 k[6] = {a, b, e, a, e, d};
    for (const V3& p : k)
      out.insert(out.end(), {in.pos.x + c * p.x - s * p.y, in.pos.y + s * p.x + c * p.y, in.pos.z + p.z + in.rise * p.x / L, c * n.x - s * n.y, s * n.x + c * n.y, n.z,
                             col.x, col.y, col.z, metal, rough, float(m)});
  };
  const V3 steel{0.55f, 0.57f, 0.58f}, zinc{0.25f, 0.25f, 0.245f};  // (weathered: matt and grey; as bare metal it mirrored the sky. Priors)
  for (int i = 0; i + 1 < kBends; ++i) {
    const V3 a = line[i], b = line[i + 1], along = norm(b - a), n{0, along.z, -along.y};
    const V3 x{0.05f, 0, 0};
    // the back, 13 cm behind, mitred where the post bends (squared off, each length left a gap at the joint)
    auto backAt = [&](int k) {
      auto across = [&](int j) { const V3 g = norm(line[j + 1] - line[j]); return V3{0, g.z, -g.y}; };
      const V3 m = across(std::max(k - 1, 0)) + across(std::min(k, kBends - 2));
      return m * (-0.26f / dot(m, m));
    };
    const V3 back = backAt(i), end = backAt(i + 1);
    quad(a - x, a + x, b + x, b - x, n, zinc, 0.1f, 0.7f, kMatPlain);
    quad(a + x + back, a - x + back, b - x + end, b + x + end, n * -1.f, zinc, 0.1f, 0.7f, kMatPlain);
    quad(a + x, a + x + back, b + x + end, b + x, {1, 0, 0}, zinc, 0.1f, 0.7f, kMatPlain);
    quad(a - x + back, a - x, b - x, b - x + end, {-1, 0, 0}, zinc, 0.1f, 0.7f, kMatPlain);
    const V3 e{L, 0, 0}, off = n * 0.012f;
    quad(a + off, a + e + off, b + e + off, b + off, n, steel, 0.f, 0.5f, kMatFence);
  }
  // the cables, as flat bands their own width (19 mm), on the track's side of the mesh
  float walked = 0.f, next = 1.25f;
  for (int i = 0; i + 1 < kBends; ++i) {
    const V3 a = line[i], b = line[i + 1], along = norm(b - a), n{0, along.z, -along.y};
    const float l = len(b - a);
    for (; next <= walked + l; next += 0.5f) {
      const V3 p = a + along * (next - walked) + n * 0.03f, w = along * 0.0095f, e{L, 0, 0};
      quad(p - w, p + e - w, p + e + w, p + w, {0.f, 0.35f, 0.94f}, {0.21f, 0.21f, 0.205f}, 0.1f, 0.7f, kMatPlain);  // (round: lit from above, whichever way the band faces)
    }
    walked += l;
  }
}

// A parked car's wheels, on the dark dishes of the model (scenery.sculta): five spokes, a hub and the rim's edge, flat
void bakeWheels(std::vector<float>& out, const SceneryInstance& in) {
  struct Axles { const char* name; float front, rear, y, r; };
  static const Axles all[] = {{"parked_hatch", 1.27f, -1.25f, 0.77f, 0.30f}, {"parked_estate", 1.40f, -1.35f, 0.80f, 0.34f}, {"parked_saloon", 1.42f, -1.35f, 0.79f, 0.32f}, {"parked_van", 1.62f, -1.55f, 0.84f, 0.34f}};
  const float c = std::cos(in.yaw), s = std::sin(in.yaw), turned = 6.28f * hash01(uint32_t(int(in.pos.x * 7.f)), uint32_t(int(in.pos.y * 7.f)));
  for (const Axles& a : all) {
    if (in.part != a.name) continue;
    for (int w = 0; w < 4; ++w) {
      const float side = w % 2 ? -1.f : 1.f, x0 = w < 2 ? a.front : a.rear;
      auto tri = [&](V3 p, V3 q, V3 u) {  // (x along the car, y out from the dish, z up from the axle)
        const V3 three[3] = {p, side > 0.f ? u : q, side > 0.f ? q : u};
        for (V3 k : three) {
          const V3 at{x0 + k.x, side * (a.y + 0.10f + k.y), a.r + k.z};
          out.insert(out.end(), {in.pos.x + c * at.x - s * at.y, in.pos.y + s * at.x + c * at.y, in.pos.z + at.z, -s * side, c * side, 0.f, 0.42f, 0.43f, 0.45f, 0.7f, 0.35f, float(kMatPlain)});
        }
      };
      auto rim = [&](float r, float ang, float y) { return V3{r * std::cos(ang), y, r * std::sin(ang)}; };
      const float t0 = turned + 1.7f * float(w);
      for (int k = 0; k < 5; ++k) {
        const float g = t0 + 1.2566371f * float(k);
        const V3 p = rim(0.12f * a.r, g - 0.75f, 0.018f), q = rim(0.12f * a.r, g + 0.75f, 0.018f), u = rim(0.66f * a.r, g + 0.13f, 0.025f), v = rim(0.66f * a.r, g - 0.13f, 0.025f);
        tri(p, q, u); tri(p, u, v);
      }
      const int n = 18;
      for (int k = 0; k < n; ++k) {
        const float g0 = 6.2831853f * float(k) / float(n), g1 = 6.2831853f * float(k + 1) / float(n);
        const V3 p = rim(0.62f * a.r, g0, 0.025f), q = rim(0.62f * a.r, g1, 0.025f), u = rim(0.70f * a.r, g1, 0.025f), v = rim(0.70f * a.r, g0, 0.025f);
        tri(p, q, u); tri(p, u, v);
      }
    }
  }
}

// A parked car's window frames, the gaps round its doors and their handles, laid on its paint as flat strips in the part's own
// frame (a sixth of the triangles they took as solids in the model, which put two circuits over their share of memory). The side
// glass's outline is scenery.sculta's; the rest of the sizes are priors
std::vector<float> parkedTrim(const std::string& part, const std::vector<float>& paint) {
  struct Sides { const char* name; std::vector<std::array<float, 2>> glass; float gaps[3], z0, z1, handles[2], handleZ; };
  static const Sides all[] = {
      {"parked_hatch", {{-1.42f, 0.98f}, {0.80f, 0.96f}, {0.28f, 1.36f}, {-0.2f, 1.385f}, {-1.2f, 1.36f}}, {0.84f, 0.02f, -0.86f}, 0.32f, 0.95f, {0.16f, -0.72f}, 0.82f},
      {"parked_estate", {{-1.90f, 1.05f}, {0.78f, 1.03f}, {0.26f, 1.53f}, {-0.2f, 1.565f}, {-1.75f, 1.50f}}, {0.93f, -0.06f, -0.92f}, 0.38f, 1.02f, {0.08f, -0.78f}, 0.88f},
      {"parked_saloon", {{-1.36f, 0.97f}, {0.84f, 0.95f}, {0.30f, 1.32f}, {-0.2f, 1.345f}, {-0.86f, 1.31f}}, {0.95f, 0.02f, -0.94f}, 0.32f, 0.94f, {0.16f, -0.78f}, 0.81f},
      {"parked_van", {{0.36f, 1.15f}, {1.70f, 1.13f}, {1.20f, 1.74f}, {0.36f, 1.80f}}, {1.17f, 0.30f, -1.1f}, 0.38f, 1.12f, {0.44f, 0.14f}, 0.98f}};
  std::vector<float> out;
  for (const Sides& a : all) {
    if (part != a.name) continue;
    for (float side : {1.f, -1.f}) {
      // the skin's place at (x, z), seen from the side: the innermost face turned outward there (a mirror stands outside it)
      auto skin = [&](float x, float z, float proud) {
        float y = 1e9f;
        for (size_t i = 0; i + 36 <= paint.size(); i += 36) {
          auto at = [&](size_t k) { return V3{paint[i + 12 * k], side * paint[i + 12 * k + 1], paint[i + 12 * k + 2]}; };
          if (side * paint[i + 4] < 0.1f) continue;
          const V3 p = at(0), q = at(1), r = at(2);
          const float d = (q.x - p.x) * (r.z - p.z) - (r.x - p.x) * (q.z - p.z);
          if (std::fabs(d) < 1e-9f) continue;
          const float u = ((x - p.x) * (r.z - p.z) - (r.x - p.x) * (z - p.z)) / d, v = ((q.x - p.x) * (z - p.z) - (x - p.x) * (q.z - p.z)) / d;
          if (u < -1e-4f || v < -1e-4f || u + v > 1.0001f) continue;
          const float here = p.y + u * (q.y - p.y) + v * (r.y - p.y);
          if (here > 0.f) y = std::min(y, here);
        }
        return V3{x, y > 1e8f ? 1e9f : side * (y + proud), z};
      };
      auto quad = [&](V3 p, V3 q, V3 r, V3 t) {
        for (V3 k : {p, q, r, t}) if (std::fabs(k.y) > 1e8f) return;  // (off the skin's edge)
        V3 n = norm(cross(q - p, t - p));
        if (n.y * side < 0.f) n = n * -1.f;
        for (V3 k : {p, q, r, p, r, t}) out.insert(out.end(), {k.x, k.y, k.z, n.x, n.y, n.z, 0.022f, 0.022f, 0.024f, 0.f, 0.5f, float(kMatPlain)});
      };
      // the frame: a band round the glass, its inner edge under it
      float xc = 0.f, zc = 0.f;
      for (const auto& g : a.glass) { xc += g[0] / float(a.glass.size()); zc += g[1] / float(a.glass.size()); }
      for (size_t i = 0; i < a.glass.size(); ++i) {
        const auto &g = a.glass[i], &h = a.glass[(i + 1) % a.glass.size()];
        const int bits = std::max(1, int(std::hypot(h[0] - g[0], h[1] - g[1]) / 0.55f + 0.5f));
        auto edge = [&](int k, float gx, float gz) {
          const float u = float(k) / float(bits), x = g[0] + u * (h[0] - g[0]), z = g[1] + u * (h[1] - g[1]);
          return skin(xc + (x - xc) * gx, zc + (z - zc) * gz, 0.006f);
        };
        for (int k = 0; k < bits; ++k) quad(edge(k, 0.98f, 0.94f), edge(k + 1, 0.98f, 0.94f), edge(k + 1, 1.04f, 1.14f), edge(k, 1.04f, 1.14f));
      }
      for (float x : a.gaps)
        for (int k = 0; k < 5; ++k) {
          const float z0 = a.z0 + (a.z1 - a.z0) * float(k) / 5.f, z1 = a.z0 + (a.z1 - a.z0) * float(k + 1) / 5.f;
          quad(skin(x - 0.0045f, z0, 0.007f), skin(x + 0.0045f, z0, 0.007f), skin(x + 0.0045f, z1, 0.007f), skin(x - 0.0045f, z1, 0.007f));
        }
      for (float x : a.handles) {
        const V3 p = skin(x - 0.085f, a.handleZ, 0.022f), q = skin(x + 0.085f, a.handleZ, 0.022f), up{0, 0, 0.026f};
        quad(p, q, q + up, p + up);
        quad(p + up, q + up, skin(x + 0.085f, a.handleZ + 0.034f, 0.f), skin(x - 0.085f, a.handleZ + 0.034f, 0.f));
      }
    }
  }
  return out;
}

// What a city block carries beyond its walls (sizes and shares are priors): a sign over each shop, awnings, units on
// the ledges, downpipes, and on the roof its stair head, plant, a water tank and masts. Its shape: scenery.sculta.
struct Block { float half, wall, pier, bay, first, ledge0, floor, roof; int floors, bays; float eaves = 0.f; };  // (eaves: under a pitched roof)
const Block* blockShape(const std::string& part) {
  static const std::map<std::string, Block> m = {
      {"block_a", {15.f, 8.f, 8.5f, 6.f, -15.f, 4.6f, 3.3f, 19.8f, 5, 5}},
      {"block_b", {11.f, 7.f, 7.5f, 5.5f, -11.f, 4.85f, 3.4f, 28.f, 7, 4}},
      {"block_c", {18.f, 9.f, 9.5f, 6.f, -18.f, 4.9f, 3.4f, 11.7f, 2, 6}},
      {"block_d", {13.f, 7.5f, 8.f, 5.2f, -13.f, 4.95f, 3.9f, 20.9f, 1, 5, 16.f}},
      {"block_e", {14.f, 8.5f, 9.f, 5.6f, -14.f, 4.85f, 3.5f, 25.2f, 1, 5}}};
  const auto it = m.find(part);
  return it == m.end() ? nullptr : &it->second;
}
void bakeBlock(std::vector<float>& out, const SceneryInstance& in) {
  const Block& b = *blockShape(in.part);
  const float c = std::cos(in.yaw), s = std::sin(in.yaw);
  const uint32_t id = uint32_t(int(in.pos.x) * 73 + int(in.pos.y) * 179);
  auto rnd = [&](uint32_t k) { return hash01(id + k * 131u, 57u + k); };
  auto put = [&](V3 p, V3 n, V3 col, float u, float v, int mat) {
    out.insert(out.end(), {in.pos.x + c * p.x - s * p.y, in.pos.y + s * p.x + c * p.y, in.pos.z + p.z, c * n.x - s * n.y, s * n.x + c * n.y, n.z,
                           col.x, col.y, col.z, u, v, float(mat)});
  };
  auto quad = [&](V3 a, V3 e1, V3 e2, V3 n, V3 col, float metal, float rough, int mat) {
    for (V3 p : {a, a + e1, a + e1 + e2, a, a + e1 + e2, a + e2}) put(p, n, col, metal, rough, mat);
  };
  // a box from corner lo, without its underside
  auto box = [&](V3 lo, V3 d, V3 col, float metal, float rough, int mat) {
    const V3 x{d.x, 0, 0}, y{0, d.y, 0}, z{0, 0, d.z};
    quad(lo + y, x, z, {0, 1, 0}, col, metal, rough, mat);
    quad(lo, x, z, {0, -1, 0}, col, metal, rough, mat);
    quad(lo + x, y, z, {1, 0, 0}, col, metal, rough, mat);
    quad(lo, y, z, {-1, 0, 0}, col, metal, rough, mat);
    quad(lo + z, x, y, {0, 0, 1}, col, metal, rough, mat);
  };
  const V3 zinc{0.42f, 0.43f, 0.44f}, dark{0.09f, 0.095f, 0.10f}, pale{0.70f, 0.69f, 0.66f};
  // the signs' own grounds (make_signs.py's adverts, in linear light)
  static const V3 grounds[12] = {{0.007f, 0.007f, 0.008f}, {0.445f, 0.008f, 0.012f}, {0.855f, 0.855f, 0.823f}, {0.004f, 0.045f, 0.216f},
                                 {0.003f, 0.122f, 0.048f}, {0.922f, 0.631f, 0.012f}, {0.013f, 0.027f, 0.021f}, {0.871f, 0.122f, 0.008f},
                                 {0.838f, 0.855f, 0.871f}, {0.005f, 0.006f, 0.013f}, {0.025f, 0.009f, 0.089f}, {0.617f, 0.644f, 0.658f}};
  static const V3 canvas[5] = {{0.30f, 0.02f, 0.02f}, {0.02f, 0.10f, 0.05f}, {0.03f, 0.05f, 0.16f}, {0.42f, 0.22f, 0.03f}, {0.10f, 0.10f, 0.10f}};
  const float top = b.ledge0 - 0.45f;  // (the first ledge's underside)
  for (int k = 0; k < b.bays; ++k) {
    const uint32_t q = 10u + 20u * uint32_t(k);
    const float x0 = b.first + b.bay * float(k) + 0.32f, w = b.bay - 0.64f;
    if (rnd(q) > 0.82f) continue;  // no shop: a lobby
    const int sign = std::min(int(12.f * rnd(q + 1)), 11);
    const float y0 = b.wall + 0.27f, z0 = top - 0.74f;
    box({x0, y0, z0}, {w, 0.10f, 0.70f}, grounds[sign], 0.f, 0.5f, kMatPlain);
    const SignCell cell = signCell("billboard", sign);
    const float wide = 2.6f, px = x0 + 0.5f * (w - wide), py = y0 + 0.14f;  // (its picture 4 cm out from the board: 5 mm flickered from 100 m)
    const float X[6] = {0, 1, 1, 0, 1, 0}, Z[6] = {0, 0, 1, 0, 1, 1};
    for (int i = 0; i < 6; ++i) put({px + wide * X[i], py, z0 + 0.03f + 0.64f * Z[i]}, {0, 1, 0}, {1, 1, 1}, cell.u + cell.w * (1.f - X[i]), cell.v + cell.h * (1.f - Z[i]), kMatAdvert);
    if (rnd(q + 2) < 0.45f) {
      // an awning out over the pavement, striped or plain, with a valance
      const float out_ = 1.1f + 0.5f * rnd(q + 3), z1 = z0 - 0.02f, z2 = z1 - 0.55f, y1 = y0 + 0.02f;
      const V3 col = canvas[std::min(int(5.f * rnd(q + 4)), 4)];
      const bool striped = rnd(q + 5) < 0.6f;
      const int n = 12;
      const V3 slope = norm(V3{0, 0.55f, out_});
      for (int i = 0; i < n; ++i) {
        const V3 cc = striped && i % 2 ? V3{0.66f, 0.64f, 0.58f} : col;
        const float dx = w / float(n), xx = x0 + dx * float(i);
        quad({xx, y1, z1}, {dx, 0, 0}, {0, out_, z2 - z1}, slope, cc, 0.f, 0.85f, kMatPlain);
        quad({xx, y1, z1 - 0.012f}, {dx, 0, 0}, {0, out_, z2 - z1}, slope * -1.f, cc * 0.55f, 0.f, 0.85f, kMatPlain);
        quad({xx, y1 + out_, z2 - 0.20f}, {dx, 0, 0}, {0, 0, 0.20f}, {0, 1, 0}, cc, 0.f, 0.85f, kMatPlain);
      }
    }
  }
  // cooling units standing on the ledges, under some of the windows
  for (int f = 0; f < b.floors - 1; ++f)
    for (int k = 0; k < b.bays; ++k) {
      const uint32_t q = 200u + 7u * uint32_t(f * b.bays + k);
      if (rnd(q) > 0.16f) continue;
      const float x = b.first + b.bay * float(k) + 0.6f + (b.bay - 2.2f) * rnd(q + 1), z = b.ledge0 + b.floor * float(f);
      box({x, b.wall + 0.02f, z}, {0.85f, 0.32f, 0.55f}, pale, 0.f, 0.55f, kMatPlain);
      quad({x + 0.08f, b.wall + 0.37f, z + 0.06f}, {0.45f, 0, 0}, {0, 0, 0.43f}, {0, 1, 0}, dark, 0.f, 0.6f, kMatPlain);  // (its fan)
    }
  // downpipes, one by each end pier
  for (float side : {-1.f, 1.f}) box({side * (b.half - 0.62f) - 0.055f, b.pier + 0.02f, 0.f}, {0.11f, 0.11f, (b.eaves > 0.f ? b.eaves : b.roof) - 0.4f}, side > 0.f ? zinc : dark, 0.3f, 0.6f, kMatPlain);
  if (in.part == "block_c" || in.part == "block_a") {
    // cables slung along the front from pier to pier, over the shops
    for (int k = 0; k < b.bays; ++k)
      for (int c = 0; c < 2; ++c) {
        const float z = b.ledge0 - 0.42f - 0.10f * float(c), drop = 0.05f + 0.12f * rnd(560u + 2u * uint32_t(k) + uint32_t(c)), x = b.first + b.bay * float(k), w = b.bay / 4.f;
        const float hang[5] = {0.f, 0.75f, 1.f, 0.75f, 0.f};
        for (int i = 0; i < 4; ++i)
          quad({x + w * float(i), b.pier + 0.04f, z - drop * hang[i]}, {w, 0, drop * (hang[i] - hang[i + 1])}, {0, 0, 0.028f}, {0, 1, 0}, {0.018f, 0.018f, 0.02f}, 0.f, 0.7f, kMatPlain);
      }
    // an iron fire escape down two bays in some: a landing at each floor, its rail, and a flight between (which have one, and its sizes: priors)
    if (rnd(540) < 0.6f && b.floors > 1) {
      const V3 iron{0.045f, 0.043f, 0.042f};
      const float x0 = b.first + b.bay * float(int(rnd(541) * float(b.bays - 1))) + 0.7f, wide = b.bay - 1.4f, out_ = 1.05f, y0 = b.wall + 0.03f;
      const int top = std::min(b.floors, 4);
      for (int f = 0; f < top; ++f) {
        const float z = b.ledge0 + b.floor * float(f) + 0.02f;
        box({x0, y0, z}, {wide, out_, 0.06f}, iron, 0.3f, 0.7f, kMatPlain);
        for (float h : {0.52f, 1.02f}) {
          box({x0, y0 + out_ - 0.03f, z + h}, {wide, 0.03f, 0.03f}, iron, 0.3f, 0.7f, kMatPlain);
          for (float e : {0.f, wide - 0.03f}) box({x0 + e, y0, z + h}, {0.03f, out_, 0.03f}, iron, 0.3f, 0.7f, kMatPlain);
        }
        for (int i = 0; i < 6; ++i) box({x0 + (wide - 0.03f) * float(i) / 5.f, y0 + out_ - 0.03f, z}, {0.03f, 0.03f, 1.05f}, iron, 0.3f, 0.7f, kMatPlain);
        if (f + 1 == top) continue;
        const float dir = f % 2 ? -1.f : 1.f, xa = dir > 0.f ? x0 + 0.5f : x0 + wide - 0.5f, run = (wide - 1.0f) * dir;
        for (float y : {y0 + 0.30f, y0 + 0.92f})
          for (float n : {1.f, -1.f}) quad({xa, y, z}, {run, 0, b.floor}, {0, 0, 0.16f}, {0, n, 0}, iron, 0.3f, 0.7f, kMatPlain);
        for (int i = 1; i < 12; ++i) box({xa + run * float(i) / 12.f - 0.11f, y0 + 0.30f, z + b.floor * float(i) / 12.f}, {0.22f, 0.62f, 0.025f}, iron, 0.3f, 0.7f, kMatPlain);
      }
    }
  }
  // adverts painted on the bare end walls long ago, between two ledges (on half of them: a prior). Their colour is the wall's
  // own, for the shader to show through where the paint has gone
  if (in.part != "block_b" && in.part != "block_e")  // (their windows go all the way round)
    for (float d : {-1.f, 1.f}) {
      const uint32_t q = d > 0.f ? 500u : 510u;
      if (rnd(q) > 0.5f) continue;
      const bool tall = in.part == "block_d";
      const float x = d * (tall ? 13.785f : b.half + 0.335f), high = tall ? 3.2f : 2.7f, wide = 4.f * high;
      const float z = tall ? 5.6f + 3.f * rnd(q + 1) : b.ledge0 + b.floor * std::floor(rnd(q + 1) * float(std::min(b.floors - 1, 3))) + 0.10f;
      const V3 base = in.part == "block_a" ? V3{0.72f, 0.66f, 0.56f} : tall ? V3{0.86f, 0.84f, 0.80f} : V3{0.52f, 0.30f, 0.22f};
      const V3 col{0.98f * base.x * in.tint.x, 0.98f * base.y * in.tint.y, 0.98f * base.z * in.tint.z};
      const SignCell cell = signCell("billboard", std::min(int(12.f * rnd(q + 2)), 11));
      const float Y[6] = {0, 1, 1, 0, 1, 0}, Z[6] = {0, 0, 1, 0, 1, 1};
      for (int i = 0; i < 6; ++i) put({x, d * wide * (Y[i] - 0.5f), z + high * Z[i]}, {d, 0, 0}, col, cell.u + cell.w * Y[i], cell.v + cell.h * (1.f - Z[i]), kMatAdvert);
    }
  if (in.part == "block_e") {
    // the curtain wall's fins, each a strip on the outside with its two sides
    const V3 alu{0.60f, 0.62f, 0.64f};
    const float z0 = 4.4f, z1 = 25.72f, half = 0.045f, wallX = 14.2f, wallY = 8.7f, out_ = 0.38f;
    auto fin = [&](V3 at, V3 n) {
      const V3 e{-n.y, n.x, 0}, up{0, 0, z1 - z0};
      quad(at + n * out_ - e * half, e * (2.f * half), up, n, alu, 0.6f, 0.4f, kMatPlain);
      for (float d : {-1.f, 1.f}) quad(at + e * (half * d), n * out_, up, e * d, alu, 0.6f, 0.4f, kMatPlain);
    };
    for (int i = 0; i < 21; ++i) for (float d : {-1.f, 1.f}) fin({-14.f + 1.4f * float(i), d * wallY, z0}, {0, d, 0});
    for (int i = 0; i < 13; ++i) for (float d : {-1.f, 1.f}) fin({d * wallX, -8.4f + 1.4f * float(i), z0}, {d, 0, 0});
  }
  // the roof
  if (b.eaves > 0.f) return;  // (a pitched one has its chimneys)
  const bool has = in.part == "block_b";  // (it has a stair head of its own: 10 x 8 m, 3 m high)
  const float hx = b.half - 2.f, hy = b.wall - 2.f;
  if (!has) box({-hx + (2.f * hx - 4.f) * rnd(400), -3.f, b.roof - 0.1f}, {4.f, 3.4f, 2.6f}, pale, 0.f, 0.85f, kMatPlain);
  const int n = 3 + int(4.f * rnd(401));
  for (int i = 0; i < n; ++i) {
    const uint32_t q = 410u + 6u * uint32_t(i);
    const float w = 1.f + 1.8f * rnd(q), d = 0.8f + 1.2f * rnd(q + 1), h = 0.8f + 1.1f * rnd(q + 2);
    const float x = has ? (rnd(q + 3) < 0.5f ? -1.f : 1.f) * (6.2f + 2.f * rnd(q + 4)) - 0.5f * w : -hx + (2.f * hx - w) * rnd(q + 3);
    box({x, 1.0f + (hy - 1.f - d) * rnd(q + 5), b.roof - 0.1f}, {w, d, h}, zinc, 0.5f, 0.55f, kMatPlain);
  }
  if (rnd(402) < 0.45f) {
    // a water tank on legs
    const V3 o{-hx + 2.f * hx * rnd(403), -0.5f * hy, b.roof + (has ? 2.9f : -0.1f)};
    const V3 at = has ? V3{-2.5f + 5.f * rnd(403), 0.f, o.z} : o;
    for (float lx : {-0.9f, 0.9f})
      for (float ly : {-0.9f, 0.9f}) box(at + V3{lx - 0.06f, ly - 0.06f, 0.f}, {0.12f, 0.12f, 1.9f}, dark, 0.5f, 0.6f, kMatPlain);
    const int sides = 14;
    for (int i = 0; i < sides; ++i) {
      const float a0 = 6.2831853f * float(i) / float(sides), a1 = 6.2831853f * float(i + 1) / float(sides), r = 1.35f;
      const V3 p0{r * std::cos(a0), r * std::sin(a0), 1.9f}, p1{r * std::cos(a1), r * std::sin(a1), 1.9f}, up{0, 0, 2.3f};
      const V3 col{0.20f, 0.13f, 0.08f};
      quad(at + p0, p1 - p0, up, norm(V3{p0.x + p1.x, p0.y + p1.y, 0.f}), col, 0.f, 0.85f, kMatPlain);
      const V3 nn = norm(V3{p0.x + p1.x, p0.y + p1.y, 2.6f});
      for (V3 p : {p0 + up, p1 + up, V3{0, 0, 5.1f}}) put(at + p, nn, col * 0.7f, 0.f, 0.85f, kMatPlain);
    }
  }
  for (int i = 0; i < 2; ++i)
    if (rnd(405u + uint32_t(i)) < 0.6f) {
      const float x = (i ? 1.f : -1.f) * (0.3f + 0.6f * rnd(407u + uint32_t(i))) * hx, z = b.roof - 0.1f, h = 2.5f + 3.f * rnd(409u + uint32_t(i));
      box({x, -hy + 0.9f, z}, {0.05f, 0.05f, h}, dark, 0.5f, 0.5f, kMatPlain);
      for (int k = 0; k < 4; ++k) box({x - 0.5f + 0.06f * float(k), -hy + 0.9f, z + h - 0.25f * float(k) - 0.1f}, {1.0f - 0.12f * float(k), 0.03f, 0.03f}, dark, 0.5f, 0.5f, kMatPlain);
    }
}
}  // namespace

bool loadScenery(const std::string& dir, std::map<std::string, CarPart>& parts, std::string* error) {
  return loadCarModel(dir + "/scenery.glb", parts, error) && loadCarModel(dir + "/buildings.glb", parts, error);
}

std::vector<float> bakeScenery(const std::vector<SceneryInstance>& inst, const std::map<std::string, CarPart>& parts,
                               const std::map<std::string, std::vector<DayShare>>* shares, std::vector<float>* light) {
  std::vector<float> out;
  if (light) light->clear();
  std::map<std::string, std::vector<float>> trims;
  for (const SceneryInstance& in : inst) {
    if (in.part == "pine") { bakeFrondPine(out, in); continue; }
    if (in.part == "pine_lo") { bakeMidPine(out, in); continue; }
    if (in.part == "fence_oval") { bakeOvalFence(out, in); continue; }
    if (in.part == "stand") {
      const size_t from = out.size();
      { const size_t made = out.size(); bakeSeats(out, in); faceAsLit(out, made); }
      if (light && shares) {
        const std::array<DayShare, 10> rows = standRows(parts, *shares);
        light->resize(from / 4, 0.f);
        for (size_t i = from; i < out.size(); i += 12) {
          const DayShare& d = rows[size_t(std::clamp(int((out[i + 2] - in.pos.z) / 0.9f + 0.05f) - 1, 0, 9))];
          light->insert(light->end(), {1.f + d.sky, d.ground, d.own});
        }
      }
    }
    const Block* block = blockShape(in.part);
    if (block) { const size_t made = out.size(); bakeBlock(out, in); faceAsLit(out, made); }
    if (in.part.rfind("parked", 0) == 0) {
      const size_t made = out.size();
      bakeWheels(out, in);
      if (const auto paint = parts.find(in.part); paint != parts.end()) {
        if (!trims.count(in.part)) trims[in.part] = parkedTrim(in.part, paint->second.verts);
        const std::vector<float>& v = trims[in.part];
        const float c = std::cos(in.yaw), s = std::sin(in.yaw);
        for (size_t i = 0; i + 12 <= v.size(); i += 12)
          out.insert(out.end(), {in.pos.x + c * v[i] - s * v[i + 1], in.pos.y + s * v[i] + c * v[i + 1], in.pos.z + v[i + 2], c * v[i + 3] - s * v[i + 4], s * v[i + 3] + c * v[i + 4],
                                 v[i + 5], v[i + 6], v[i + 7], v[i + 8], v[i + 9], v[i + 10], v[i + 11]});
      }
      // both lie as the car does on a slope (as its body is sheared, below)
      for (size_t i = made; in.up.z < 1.f && i + 12 <= out.size(); i += 12) {
        out[i + 2] -= (in.up.x * (out[i] - in.pos.x) + in.up.y * (out[i + 1] - in.pos.y)) / in.up.z;
        const V3 n = norm(V3{out[i + 3], out[i + 4], out[i + 5]} + V3{in.up.x, in.up.y, 0.f} * out[i + 5]);
        out[i + 3] = n.x; out[i + 4] = n.y; out[i + 5] = n.z;
      }
      faceAsLit(out, made);
    }
    if (in.part == "column" || in.part == "shelter" || in.part == "kiosk") { const size_t made = out.size(); bakePosters(out, in); faceAsLit(out, made); }
    const float c = std::cos(in.yaw), s = std::sin(in.yaw);
    for (const std::string& name : sceneryParts(in.part)) {
      auto it = parts.find(name);
      if (it == parts.end()) continue;
      const std::vector<float>& v = it->second.verts;
      if (light && shares) {
        const auto known = shares->find(name);
        light->resize(out.size() / 4, 0.f);  // (12 floats a vertex, 3 here)
        if (known != shares->end())
          for (const DayShare& d : known->second) light->insert(light->end(), {1.f + d.sky, d.ground, d.own});
      }
      // the tint varies trees, billboard faces, team stripes and advert panels
      const bool tree = in.part == "pine" || in.part == "broad" || in.part == "bush" || in.part == "pine_lo" || in.part == "birch";
      const bool tintAll = tree || name == "gazebo" || name == "block_a" || name == "block_b" || name == "block_c" || name == "block_d" || name == "block_d_dormers" || (name == in.part && name.rfind("parked", 0) == 0) || name == "truck_stripe" || name == "bridge_panel";
      // the pictures' faces: half their width, their top and height (scenery.sculta)
      struct Face { const char* name; float half, x0, top, tall; };
      static const Face faces[] = {{"billboard", 6.f, 0.f, 5.f, 3.f}, {"checkpoint_panel", 7.f, 0.f, 7.9f, 1.4f}, {"bridge_panel", 15.f, 0.f, 9.2f, 1.6f}, {"gantry_panel", 8.f, 0.f, 8.3f, 1.f}, {"hoarding", 2.4f, 2.5f, 2.15f, 1.2f}};
      const Face* face = nullptr;
      for (const Face& f : faces) if (name == f.name) face = &f;
      const SignCell cell = face ? signCell(name, in.sign) : SignCell{};
      // the windows' storeys: the first floor's height, and from floor to floor
      struct Storeys { const char* name; float first, each; };
      static const Storeys houses[] = {{"block_a_glass", 4.4f, 3.3f}, {"block_b_glass", 4.7f, 3.4f}, {"block_c_glass", 4.65f, 3.4f}, {"block_d_glass", 4.7f, 3.9f}, {"block_e_glass", 4.4f, 3.5f}, {"hotel_glass", 3.8f, 3.6f}, {"pit_glass", 4.2f, 3.3f}, {"tower_cab", 15.8f, 3.4f}};
      const Storeys* house = nullptr;
      for (const Storeys& h : houses) if (name == h.name) house = &h;
      const float apart = 96.f * float((&in - inst.data()) % 40);  // (no two buildings' rooms alike)
      for (size_t i = 0; i + 12 <= v.size(); i += 12) {
        const float lx = v[i] * in.scale * in.stretchX, ly = v[i + 1] * in.scale, lz = v[i + 2] * in.scale;
        const float nx = v[i + 3] / in.stretchX, ny = v[i + 4], nz = v[i + 5];
        const float nl = std::sqrt(nx * nx + ny * ny + nz * nz) + 1e-9f;
        const bool tint = tintAll;
        V3 p{c * lx - s * ly, s * lx + c * ly, lz}, n{(c * nx - s * ny) / nl, (s * nx + c * ny) / nl, nz / nl};
        if (in.legLeft != 0.f || in.legRight != 0.f) p.z += (v[i] > 0.f ? in.legLeft : in.legRight) * std::clamp(1.f - lz / 5.f, 0.f, 1.f);
        if (in.up.z < 1.f) {  // (sheared for the place, which a slope this gentle cannot be told from turned)
          p.z -= (in.up.x * p.x + in.up.y * p.y) / in.up.z;
          n = norm(n + V3{in.up.x, in.up.y, 0.f} * n.z);
        }
        const float w[12] = {in.pos.x + p.x, in.pos.y + p.y, in.pos.z + p.z, n.x, n.y, n.z,
                             v[i + 6] * (tint ? in.tint.x : 1.f), v[i + 7] * (tint ? in.tint.y : 1.f), v[i + 8] * (tint ? in.tint.z : 1.f),
                             v[i + 9], v[i + 10], v[i + 11]};
        out.insert(out.end(), w, w + 12);
        if (int(v[i + 11]) == kMatFabric) {
          // cloth: where on its own piece this is (a wall: metres along it and up from its foot; a roof: from its middle), for its folds
          const bool upright = std::fabs(nz / nl) < 0.4f;
          out[out.size() - 3] = upright ? (lx * ny - ly * nx) / std::max(std::hypot(nx, ny), 1e-6f) : lx;
          out[out.size() - 2] = upright ? lz : ly;
        }
        if (face) {
          // (a whole triangle or none of it: posts and hangers reach up behind the picture)
          bool on = true;
          for (size_t k = i - i % 36; k < i - i % 36 + 36; k += 12) on = on && std::fabs(v[k + 4]) > 0.99f && v[k + 2] > face->top - face->tall - 0.01f;
          const float along = 0.5f - (ny > 0.f ? 0.5f : -0.5f) * (v[i] - face->x0) / face->half;
          out[out.size() - 3] = on ? cell.u + cell.w * along : -1.f;
          if (on) std::fill(out.end() - 6, out.end() - 3, 1.f);  // (white: a board, not one painted on a wall in the wall's colour)
          out[out.size() - 2] = on ? cell.v + cell.h * (face->top - v[i + 2]) / face->tall : -1.f;
        } else if (house) {
          // (a block's shops fall between its piers: every 6 of these from 0 is a bay)
          const float per = block && std::fabs(ny) > 0.5f ? 6.f / block->bay : 1.f, from = block && std::fabs(ny) > 0.5f ? -block->first * per * ny : 0.f;
          out[out.size() - 3] = (lx * ny - ly * nx) * per + from + apart;  // (the way the shader runs along a wall: normal x up)
          out[out.size() - 2] = lz < house->first ? lz / house->first : 1.f + (lz - house->first) / house->each;
          if (name == "block_c_glass") out[out.size() - 2] += 64.f;  // (a brick works: the shader gives it small panes in steel)
        }
      }
    }
  }
  if (light) light->resize(out.size() / 4, 0.f);
  return out;
}

}  // namespace race
