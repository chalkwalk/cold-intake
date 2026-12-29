#include <array>
#include <doctest/doctest.h>
#include "Countryside.h"
#include "CarModel.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <tuple>

using namespace race;

TEST_CASE("car_model_loads_with_its_parts_in_place") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_coupe.glb", parts, &err), err);
  for (const char* n : {"body", "glass", "tyre", "rim", "disc", "caliper", "upright", "arm_lower", "arm_upper", "spring", "damper", "wheel_steer"})
    CHECK_MESSAGE(parts.count(n) == 1, n);
  const CarPart& body = parts["body"];
  MESSAGE("body " << body.maxX - body.minX << " x " << body.maxY - body.minY << " x " << body.maxZ << " m");
  // z up, x forward: 4.42 m long, 1.8 m wide, roof near 1.3 m, sills above the ground
  // (panelled: the bumpers are parts of their own, so the length runs bumper to bumper)
  REQUIRE(parts.count("bumper_front") == 1);
  REQUIRE(parts.count("bumper_rear") == 1);
  CHECK(parts["bumper_front"].maxX - parts["bumper_rear"].minX == doctest::Approx(4.32).epsilon(0.01));
  CHECK(body.maxY - body.minY == doctest::Approx(1.855).epsilon(0.01));  // (over the flared rear arches)
  CHECK(body.maxZ == doctest::Approx(1.32).epsilon(0.02));
  CHECK(body.minZ > 0.1f);
  // corner parts at their pivots: the tyre round the wheel centre, axle along y
  const CarPart& t = parts["tyre"];
  CHECK(t.maxZ == doctest::Approx(0.32).epsilon(0.01));
  CHECK(t.maxY - t.minY == doctest::Approx(0.226).epsilon(0.03));
  // the lower arm runs out along +y from its inner pivot, the spring down -z
  CHECK(parts["arm_lower"].maxY > 0.4f);
  CHECK(parts["spring"].minZ < -0.9f);
  // the wing is at the back (-x)
  CHECK(parts["wing"].maxX < -1.6f);
  CHECK(parts["body"].verts.size() % 36 == 0);
}

#include "Scenery.h"

namespace {
// what the game bakes into one mesh: all but the trees, which are drawn as plants
std::vector<SceneryInstance> baked(std::vector<SceneryInstance> all) {
  all.erase(std::remove_if(all.begin(), all.end(), [](const SceneryInstance& in) { return in.part == "pine" || in.part == "pine_lo" || in.part == "broad" || in.part == "birch" || in.part == "bush"; }), all.end());
  return all;
}
}  // namespace

TEST_CASE("scenery_is_placed_off_the_track") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    const Terrain terrain(t);
    const auto inst = placeScenery(t, terrain);
    int trees = 0, fence = 0, stands = 0, pits = 0, checkpoints = 0;
    float closestTree = 1e9f;
    for (const auto& in : inst) {
      const float d = std::fabs(t.query(in.pos.x, in.pos.y).lateral);
      if (in.part == "pine" || in.part == "broad" || in.part == "bush" || in.part == "pine_lo" || in.part == "birch") { ++trees; closestTree = std::fmin(closestTree, d); }
      if (in.part == "fence") { ++fence; CHECK(d > t.runoff() + 2.f); }
      if (in.part == "fence_town") { ++fence; CHECK(t.kind() == TrackKind::Street); }
      if (in.part == "fence_oval") { ++fence; CHECK(d > t.barrier(t.outerSide()) + 0.5f); CHECK(t.query(in.pos.x, in.pos.y).lateral * t.outerSide() > 0.f); }
      if (in.part == "stand") ++stands;
      if (in.part == "pits") ++pits;
    }
    MESSAGE(trees << " trees, " << fence << " fence bays (" << fence * 5 << " m), " << stands << " grandstands; nearest tree " << closestTree << " m from the centre line");
    CHECK(trees > 300);
    if (t.kind() == TrackKind::Rally) {
      // a stage: forest from just beyond the tree line, nothing of a circuit's
      CHECK(closestTree > t.treeLine());
      CHECK(fence + stands + pits == 0);
      std::map<std::string, CarPart> parts;
      std::string err;
      REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
      for (const auto& in : inst)
        for (const auto& p : sceneryParts(in.part)) CHECK_MESSAGE(parts.count(p) == 1, p);
      const auto verts = bakeScenery(baked(inst), parts);
      MESSAGE("baked scenery: " << verts.size() / 36 << " triangles, " << verts.size() * 4 / 1048576 << " MB");
      CHECK(verts.size() * 4 < 48u * 1048576u);
      continue;
    }
    CHECK(fence * 5.f > 0.6f * t.length());
    CHECK(stands >= 2);
    CHECK(pits == 1);
    // a circuit's trees stand well back; a street's grow on the pavement, behind the wall with room for the trunk
    CHECK(closestTree > (t.kind() == TrackKind::Street ? t.barrier() + 2.f : 34.f));
    // the structures: two span the track (gantry, footbridge); every other piece
    // stands clear of the tarmac, the countdown boards on the verge before corners
    std::map<std::string, int> count;
    for (const auto& in : inst) {
      ++count[in.part];
      const auto q = t.query(in.pos.x, in.pos.y);
      const float d = std::fabs(q.lateral);
      if (in.part == "gantry" || in.part == "bridge" || in.part == "checkpoint") {
        // spanning the track: the start gantry, the footbridge, a checkpoint
        // over each of the lap timer's sector lines
        CHECK(d < 1.f);
        if (in.part == "checkpoint") {
          const float k = q.s * 3.f / t.length();
          CHECK(std::fabs(k - std::round(k)) < 0.01f);
          ++checkpoints;
        }
        if (in.part == "bridge") MESSAGE("footbridge at s = " << q.s << " m");
      } else if (in.part.rfind("board", 0) == 0) {
        CHECK(d > t.tarmacHalf() + 2.f);
        if (t.kind() == TrackKind::Street) CHECK(d > t.barrier());  // behind the wall
        else CHECK(d < t.runoff());
      } else if (in.part == "fence_town") {
        CHECK_MESSAGE(d > t.barrier() + 0.3f, "fence at " << d << " m from the centre line");  // on the back of the wall, which no car gets past
      } else if (in.part != "fence_oval") {
        CHECK_MESSAGE(d > t.runoff() + 1.f, in.part << " at " << d << " m from the centre line");
      }
    }
    CHECK(checkpoints == 2);
    // and no two of them in one place (the harbour's pits and stands once stood inside its city blocks)
    for (size_t i = 0; i < inst.size(); ++i)
      for (size_t j = i + 1; j < inst.size(); ++j) {
        const bool cars = inst[i].part.rfind("parked", 0) == 0 && inst[j].part.rfind("parked", 0) == 0;
        if (!cars && plansMeet(inst[i], inst[j])) FAIL_CHECK(inst[j].part << " stands in " << inst[i].part << ", track " << t.query(inst[j].pos.x, inst[j].pos.y).s << " m along");
      }
    // every building's whole footprint clear of the run-off, on every stretch
    for (const auto& in : inst)
      CHECK_MESSAGE(footprintClear(in, t, 0.4f), in.part << " overlaps the track's run-off");

    std::string summary;
    for (const auto& [k, n] : count) summary += k + " " + std::to_string(n) + ", ";
    MESSAGE(summary);
    CHECK(count["gantry"] == 1);
    const bool stage = t.kind() == TrackKind::Rally;
    if (!stage) {
    CHECK(count["bridge"] == 1);
    CHECK(count["pits"] == 1);
    CHECK(count["pitwall"] == 0);  // (it hid the garages, a hand's breadth before their doors)
    if (t.kind() != TrackKind::Speedway) {  // (flat out all round: no braking boards)
      CHECK(count["board3"] + count["board2"] + count["board1"] >= 9);
      CHECK(count["camera"] >= 4);
    }
    CHECK(count["truck"] >= 4);
    CHECK(count["light_pole"] >= 6);
    }
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
    for (const auto& in : inst)
      for (const auto& p : sceneryParts(in.part)) CHECK_MESSAGE(parts.count(p) == 1, p);
    const auto verts = bakeScenery(baked(inst), parts);
    MESSAGE("baked scenery: " << verts.size() / 36 << " triangles, " << verts.size() * 4 / 1048576 << " MB");
    // (one baked mesh in GPU memory, which the iGPU shares with the system; 48 MB until the streets' shops, signs and
    // roofs of 2026-12-23, which took 60, the terraces, offices and street furniture of 2026-12-25, to 68, and the pits, stands and trucks of make_buildings.py, to 80)
    CHECK(verts.size() * 4 < 84u * 1048576u);
  }
}

TEST_CASE("terrain_has_no_steps") {
  // near the circuit (inside the flat band before the hills) the relaxed
  // ground has no steps; out on the hills no cliffs (chalk downland scarps
  // reach ~35%)
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    const Terrain g(t);
    float worst = 0, steepest = 0; int wi = 0, wj = 0;
    for (int j = 0; j < g.ny(); ++j)
      for (int i = 0; i < g.nx(); ++i) {
        const float d = std::fmax(std::fabs(g.node(i + 1, j) - g.node(i, j)), std::fabs(g.node(i, j + 1) - g.node(i, j)));
        const float x = g.x0() + i * g.cell(), y = g.y0() + j * g.cell();
        if (std::fabs(t.query(x, y).lateral) < t.runoff() + 90.f) {
          if (d > worst) { worst = d; wi = i; wj = j; }
        } else {
          steepest = std::fmax(steepest, d / g.cell());
        }
      }
    const float x = g.x0() + wi * g.cell(), y = g.y0() + wj * g.cell();
    MESSAGE("largest height step between neighbouring nodes near the track: " << worst << " m at node " << wi << "," << wj
            << " (" << std::fabs(t.query(x, y).lateral) << " m from the centre line); steepest hill " << steepest * 100.f << "%");
    // (a stage's switchbacks climb the hillside: the stretches either side of a
    // hairpin stand a few metres apart in height; the Pass has five of them, one over the other)
    // (over a 25 m cell: the Moor's knolls fall away beside its 9 m climbs at up to 1 in 2, a steep grass hillside)
    CHECK(worst < (layout == "Moor 4x4 course" ? 12.5f : t.trail() ? 8.f : t.cover() == Cover::Tarmac && t.kind() == TrackKind::Rally ? 6.f : t.kind() == TrackKind::Rally ? 5.f : 2.3f));
    CHECK(steepest < 0.4f);
  }
}

#include "CarStyle.h"

TEST_CASE("each_engine_has_a_car_whose_arches_fit_its_wheels") {
  const char* presets[] = {"flat4_turbo_unequal", "i4_na", "i6", "single", "v12", "v6_60",
                           "v8_crossplane", "v8_crossplane_tube_headers", "v8_flatplane", "vtwin", "i6_pushrod"};
  for (const char* p : presets) {
    const CarStyle st = carStyleFor(p);
    const RaceCarSpec spec = raceSpecFor(p);
    CHECK(spec.wheelbase == st.wheelbase);
    CHECK(spec.trackF == st.track);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + st.model, parts, &err), std::string(p) << ": " << err);
    for (const char* n : {"body", "glass", "tyre", "rim", "wheel_steer", "dash", "seats"})
      CHECK_MESSAGE(parts.count(n) == 1, std::string(p) << " lacks " << n);
    // no body vertex inside any tyre (at the style's wheel centres and spec radius):
    // the arches sit over the wheels
    CHECK(parts["tyre"].maxZ == doctest::Approx(spec.tyre.radius).epsilon(0.01));
    const float tyreR = spec.tyre.radius;
    const float tyreHalf = std::fmax(0.115f, 0.5f * (parts["tyre"].maxY - parts["tyre"].minY));
    int inside = 0;
    // every part but the wheel's own and the suspension's (which turn with it)
    static const std::set<std::string> wheelParts = {"tyre", "rim", "disc", "caliper", "upright", "arm_lower",
                                                     "arm_upper", "spring", "damper", "wheel_steer"};
    for (const auto& [part, cp] : parts) {
      if (wheelParts.count(part)) continue;
      const auto& v = cp.verts;
      for (size_t i = 0; i + 2 < v.size(); i += 12)
        for (float sx : {1.f, -1.f})
          for (float sy : {1.f, -1.f}) {
            const float dx = v[i] - sx * 0.5f * st.wheelbase, dy = v[i + 1] - sy * 0.5f * st.track, dz = v[i + 2] - tyreR;
            if (std::fabs(dy) < tyreHalf && dx * dx + dz * dz < (tyreR + 0.01f) * (tyreR + 0.01f)) {
              if (!inside) MESSAGE(std::string(p) << ": " << part << " reaches into a tyre");
              ++inside;
            }
          }
    }
    CHECK_MESSAGE(inside == 0, std::string(p) << ": " << inside << " body vertices inside a tyre");
    // the body covers the wheels: overhangs front and back, tyres inside its width
    const CarPart& b = parts["body"];
    CHECK(b.maxX > 0.5f * st.wheelbase + 0.5f);
    CHECK(b.minX < -0.5f * st.wheelbase - 0.5f);
    CHECK(b.maxY > 0.5f * st.track + 0.05f);
    // the driver's eye is inside the cabin, under the roof (or, in an open
    // car, below the windscreen's top)
    CHECK(st.eye.z < std::fmax(b.maxZ, parts["glass"].maxZ) - 0.05f);
    CHECK(st.eye.z > st.steeringWheel.z);
  }
}

TEST_CASE("panelled_glass_shows_only_its_outer_face") {
  // the hatch is built from one hollow skin: its windows are slabs of the wall,
  // whose inside faces are "hidden" so the cockpit sees out (back faces culled)
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_hatch.glb", parts, &err), err);
  REQUIRE(parts.count("glass") == 1);
  const auto& v = parts["glass"].verts;
  REQUIRE(v.size() >= 36);
  // by area: faces turned more than 60 degrees towards the cabin's middle (at the
  // driver's eye height) against all of it. The 12 mm cut edges round the windows
  // are allowed (a seal's width); the inside of each pane is not.
  double inward = 0, total = 0;
  for (size_t i = 0; i + 35 < v.size(); i += 36) {  // one triangle: 3 x 12 floats
    float p[3][3], c[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k)
      for (int a = 0; a < 3; ++a) { p[k][a] = v[i + 12 * k + a]; c[a] += p[k][a] / 3; }
    const float e1[3] = {p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]};
    const float e2[3] = {p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
    const float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
    const float area2 = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    const float d[3] = {c[0] + 0.3f, c[1], c[2] - 1.15f};
    const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (d[0] * n[0] + d[1] * n[1] + d[2] * n[2] < -0.5f * dl * area2) inward += area2;
    total += area2;
  }
  CHECK_MESSAGE(inward < 0.03 * total, (100 * inward / total) << "% of the glass faces the cabin");
}

TEST_CASE("the_pillar_between_the_doors_is_behind_the_driver") {
  // In a measured car (a 2007 Honda Odyssey, arXiv:2302.07088) the pillar's front edge is 13 to 25 cm behind the eyes.
  // Here: the front side window reaches back past the eye, at the eye's height, and the front door past that.
  for (const char* car : {"i6", "flat4", "ev_fastback", "v8_crossplane_tube_headers"}) {
    const CarStyle st = carStyleFor(car);
    CAPTURE(st.body);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + st.model, parts, &err), err);
    // the frame's foremost point near the eye's x and height, on the left: the pillar's front edge
    const auto& v = parts["pillar_trim"].verts;
    float edge = -9.f;
    for (size_t k = 0; k + 35 < v.size(); k += 36)
      for (int a = 0; a < 3; ++a) {
        const float* p = &v[k + 12 * size_t(a)]; const float* q = &v[k + 12 * size_t((a + 1) % 3)];
        if (p[1] < 0.4f || (p[2] > st.eye.z) == (q[2] > st.eye.z)) continue;
        const float x = p[0] + (q[0] - p[0]) * (st.eye.z - p[2]) / (q[2] - p[2]);
        if (x < 0.25f) edge = std::max(edge, x);  // (the A-pillar's is ahead of that)
      }
    const float door = parts[parts.count("door_l") ? "door_l" : "door_fl"].minX;
    MESSAGE(st.body << ": eye " << st.eye.x << ", pillar's front edge " << edge << ", front door ends " << door);
    CHECK(edge < st.eye.x - 0.015f);
    CHECK(door < edge + 0.02f);
  }
}

TEST_CASE("a_pillars_are_even") {
  // The A-pillar is the wall between the windscreen and the front side window.
  // At each height along it, the horizontal distance from the screen glass's
  // outermost point to the side glass's foremost point is the pillar's width;
  // it should sit near a real pillar's (published A-pillar obstruction widths
  // are ~6-10 cm a face) and not wander along its length.
  for (const char* body : {"coupe", "muscle", "saloon", "supercar", "gt", "truck", "rally", "fastback", "hatch"}) {
    const std::string name = body;
    CAPTURE(name);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_" + body + ".glb", parts, &err), err);
    const auto& v = parts["glass"].verts;
    struct P { float x, y, z; };
    // The panes are separate pieces of the glass mesh (the pillars divide them):
    // join triangles that share a corner, then take the piece reaching furthest
    // forward (the windscreen) and the left piece furthest forward (the front
    // side window)
    const size_t nv = v.size() / 12;
    std::vector<size_t> up(nv);
    for (size_t k = 0; k < nv; ++k) up[k] = k;
    auto root = [&](size_t k) { while (up[k] != k) k = up[k] = up[up[k]]; return k; };
    std::map<std::tuple<long, long, long>, size_t> seen;
    for (size_t k = 0; k < nv; ++k) {
      const auto key = std::make_tuple(std::lround(v[12 * k] * 1e4f), std::lround(v[12 * k + 1] * 1e4f), std::lround(v[12 * k + 2] * 1e4f));
      auto [it, fresh] = seen.emplace(key, k);
      if (!fresh) up[root(k)] = root(it->second);
      if (k % 3 == 2) { up[root(k - 1)] = root(k - 2); up[root(k)] = root(k - 2); }
    }
    // each piece as its triangles (vertex index of each triangle's first corner)
    std::map<size_t, std::vector<size_t>> pieces;
    for (size_t k = 0; k < nv; k += 3) pieces[root(k)].push_back(k);
    auto at = [&](size_t k) { return P{v[12 * k], v[12 * k + 1], v[12 * k + 2]}; };
    const std::vector<size_t>* best[2] = {nullptr, nullptr};
    float bestX[2] = {-9, -9};
    for (const auto& [r, tris] : pieces) {
      float cy = 0, mx = -9;
      for (size_t t : tris)
        for (int c = 0; c < 3; ++c) { cy += at(t + c).y; mx = std::fmax(mx, at(t + c).x); }
      cy /= 3.f * tris.size();
      const int kind = std::fabs(cy) < 0.2f ? 0 : (cy > 0.4f ? 1 : -1);  // screen or back window; left side
      if (kind >= 0 && mx > bestX[kind]) { bestX[kind] = mx; best[kind] = &tris; }
    }
    REQUIRE_MESSAGE(best[0], "no windscreen apart from the side glass: no A-pillar divides them");
    REQUIRE_MESSAGE(best[1], "no left side window");
    // where a pane's edges cross the height z
    auto slice = [&](const std::vector<size_t>& tris, float z) {
      std::vector<P> out;
      for (size_t t : tris)
        for (int c = 0; c < 3; ++c) {
          const P a = at(t + c), b = at(t + (c + 1) % 3);
          if ((a.z - z) * (b.z - z) >= 0 || a.z == b.z) continue;
          const float f = (z - a.z) / (b.z - a.z);
          out.push_back({a.x + f * (b.x - a.x), a.y + f * (b.y - a.y), z});
        }
      return out;
    };
    float s0 = 9, s1 = -9, w0 = 9, w1 = -9;
    for (size_t t : *best[0]) for (int c = 0; c < 3; ++c) { s0 = std::fmin(s0, at(t + c).z); s1 = std::fmax(s1, at(t + c).z); }
    for (size_t t : *best[1]) for (int c = 0; c < 3; ++c) { w0 = std::fmin(w0, at(t + c).z); w1 = std::fmax(w1, at(t + c).z); }
    const float z0 = std::fmax(s0, w0), z1 = std::fmin(s1, w1), dz = z1 - z0;
    REQUIRE(dz > 0.1f);
    std::vector<float> widths;
    for (float z = z0 + 0.15f * dz; z < z1 - 0.15f * dz; z += 0.02f) {
      const auto sp = slice(*best[0], z), wp = slice(*best[1], z);
      const P* sm = nullptr;
      const P* wm = nullptr;
      for (const P& p : sp) if (!sm || p.y > sm->y) sm = &p;
      for (const P& p : wp) if (!wm || p.x > wm->x) wm = &p;
      if (sm && wm) widths.push_back(std::hypot(sm->x - wm->x, sm->y - wm->y));
    }
    REQUIRE(widths.size() >= 4);
    const float lo = *std::min_element(widths.begin(), widths.end());
    const float hi = *std::max_element(widths.begin(), widths.end());
    MESSAGE(std::string(body) << ": A-pillar " << widths.size() << " heights, width " << lo << " to " << hi << " m");
    CHECK(lo > 0.05f);
    CHECK(hi < 0.16f);
    CHECK(hi - lo < 0.04f);
  }
}

TEST_CASE("formula_car_has_open_wheels_clear_of_its_body") {
  const CarStyle st = carStyleFor("formula_v10");
  const RaceCarSpec spec = raceSpecFor("formula_v10");
  CHECK(st.body == "formula");
  CHECK(spec.wheelbase == st.wheelbase);
  CHECK(spec.trackF == st.track);
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + st.model, parts, &err), err);
  for (const char* n : {"body", "floor", "wing", "wing_front", "tyre", "tyre_rear", "rim", "rim_rear", "wheel_steer"})
    CHECK_MESSAGE(parts.count(n) == 1, n);
  // tyres at the spec's radius; the rears wider
  CHECK(parts["tyre"].maxZ == doctest::Approx(spec.tyre.radius).epsilon(0.01));
  CHECK(parts["tyre_rear"].maxY - parts["tyre_rear"].minY > parts["tyre"].maxY - parts["tyre"].minY + 0.05f);
  // no part fixed to the body inside any tyre, each at its own width and track
  static const std::set<std::string> wheelParts = {"tyre", "rim", "tyre_rear", "rim_rear", "disc", "caliper", "upright",
                                                   "arm_lower", "arm_upper", "spring", "damper", "wheel_steer"};
  int inside = 0;
  for (const auto& [part, cp] : parts) {
    if (wheelParts.count(part)) continue;
    const auto& v = cp.verts;
    for (size_t i = 0; i + 2 < v.size(); i += 12)
      for (int w = 0; w < 4; ++w) {
        const bool front = w < 2;
        const float cx = (front ? 0.5f : -0.5f) * st.wheelbase, cy = (w % 2 ? -0.5f : 0.5f) * (front ? spec.trackF : spec.trackR);
        const float half = 0.5f * (front ? parts["tyre"].maxY - parts["tyre"].minY : parts["tyre_rear"].maxY - parts["tyre_rear"].minY);
        const float dx = v[i] - cx, dy = v[i + 1] - cy, dz = v[i + 2] - spec.tyre.radius;
        if (std::fabs(dy) < half + 0.01f && dx * dx + dz * dz < (spec.tyre.radius + 0.01f) * (spec.tyre.radius + 0.01f)) {
          if (!inside) MESSAGE(part << " reaches into a tyre");
          ++inside;
        }
      }
  }
  CHECK(inside == 0);
  // open wheels: bodywork within 1.4 m between the axles (the class's rule),
  // the tyres' outer walls well outside it
  CHECK(parts["body"].maxY <= 0.70f);
  CHECK(0.5f * spec.trackF + 0.5f * (parts["tyre"].maxY - parts["tyre"].minY) > parts["body"].maxY + 0.15f);
  // the floor rides about 4 cm off the ground; the wings sit fore and aft
  CHECK(parts["floor"].minZ == doctest::Approx(0.04f).epsilon(0.1));
  CHECK(parts["wing_front"].minX > 0.5f * st.wheelbase + spec.tyre.radius);
  CHECK(parts["wing"].maxX < -0.5f * st.wheelbase - spec.tyre.radius + 0.05f);
  // the driver's eye: above the steering wheel, below the airbox's top
  CHECK(st.eye.z > st.steeringWheel.z);
  CHECK(st.eye.z < parts["body"].maxZ);
}

TEST_CASE("each_cars_two_dials_are_found_whatever_their_sizes") {
  int unequal = 0;
  for (const char* n : {"hatch", "coupe", "muscle", "gt", "supercar", "rally", "saloon", "truck", "trail", "fastback", "roadster"}) {
    CAPTURE(n);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_" + n + ".glb", parts, &err), err);
    V3 at[2];
    float r[2] = {0, 0};
    dialPlaces(parts["gauges"], at, r);
    for (int k = 0; k < 2; ++k) { CHECK(r[k] > 0.035f); CHECK(r[k] < 0.075f); }
    CHECK(at[0].y - r[0] > at[1].y + r[1]);  // side by side, the rev counter to the left
    CHECK(at[0].x == doctest::Approx(at[1].x).epsilon(0.01));
    if (std::fabs(r[0] - r[1]) > 0.005f) ++unequal;
    // the marks lie on the dials: some within each one's rim, close to its edge
    const auto& m = parts["gauge_marks"].verts;
    int on[2] = {0, 0};
    for (size_t i = 0; i + 12 <= m.size(); i += 12)
      for (int k = 0; k < 2; ++k) {
        const float d = std::hypot(m[i + 1] - at[k].y, m[i + 2] - at[k].z) / r[k];
        if (d > 0.7f && d < 1.f) ++on[k];
      }
    CHECK(on[0] > 100); CHECK(on[1] > 100);
  }
  CHECK(unequal == 2);  // the coupe's and the supercar's
}

TEST_CASE("a_city_blocks_windows_reach_from_the_shops_to_the_top_floor") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
  auto reach = [&](const std::string& name) {
    float lo = 1e9f, hi = -1e9f;
    const auto& v = parts.at(name).verts;
    for (size_t i = 0; i + 12 <= v.size(); i += 12) { lo = std::fmin(lo, v[i + 2]); hi = std::fmax(hi, v[i + 2]); }
    return std::pair<float, float>{lo, hi};
  };
  // (their rows were once all dropped to the ground, and the top floors stood blank)
  const std::pair<const char*, float> walls[] = {{"block_a", 19.f}, {"block_b", 28.f}, {"block_c", 11.f}, {"block_d", 16.4f}, {"block_e", 25.2f}, {"hotel", 49.f}};
  for (const auto& [name, top] : walls) {
    const auto glass = reach(std::string(name) + "_glass");
    CHECK_MESSAGE(glass.first > 0.3f, name);
    CHECK_MESSAGE(glass.second > top - 2.6f, name);
    CHECK_MESSAGE(glass.second < top + 1.5f, name);
  }
}

// The harbour's kerbs: a pair of traffic lights to a crossing, one each way, and the rest behind the wall clear of posts and trees.
TEST_CASE("a_street_has_its_lights_shelters_and_signs_behind_the_wall") {
  const Track t = Track::layout(3);
  REQUIRE(t.kind() == TrackKind::Street);
  const Terrain terrain(t);
  std::map<std::string, int> n;
  std::vector<SceneryInstance> thin, kept;
  std::vector<std::pair<float, float>> lights;  // where, and which side
  for (const SceneryInstance& in : placeScenery(t, terrain)) {
    ++n[in.part];
    const TrackHit q = t.query(in.pos.x, in.pos.y);
    if (in.part == "light_pole" || in.part == "birch" || in.part == "broad") thin.push_back(in);
    if (in.part == "signal") {
      lights.push_back({q.s, q.lateral});
      // its lamps look back at whoever drives up to it: against the way along on the right, with it on the left
      const float along = std::cos(in.yaw - t.heading(q.s));
      CHECK(along * (q.lateral < 0.f ? 1.f : -1.f) > 0.99f);
    }
    for (const char* k : {"shelter", "kiosk", "column", "road_sign", "bench", "litter_bin", "signal"})
      if (in.part == k) { kept.push_back(in); CHECK_MESSAGE(std::fabs(q.lateral) > t.barrier() + 0.5f, k); }
  }
  for (const char* k : {"shelter", "kiosk", "column", "road_sign", "bench", "litter_bin", "block_d", "block_e"}) CHECK_MESSAGE(n[k] >= 5, k);
  REQUIRE(lights.size() >= 8);
  REQUIRE(lights.size() % 2 == 0);
  for (size_t i = 0; i < lights.size(); i += 2) {
    CHECK(lights[i].second * lights[i + 1].second < 0.f);
    CHECK(std::fabs(lights[i].first - lights[i + 1].first) == doctest::Approx(8.4f).epsilon(0.1));
  }
  for (const SceneryInstance& in : kept)
    for (const SceneryInstance& o : thin) {
      const float c = std::cos(in.yaw), s = std::sin(in.yaw), dx = o.pos.x - in.pos.x, dy = o.pos.y - in.pos.y;
      const Footprint f = sceneryFootprint(in.part);
      CHECK_MESSAGE((std::fabs(dx * c + dy * s) > f.halfX + 0.2f || std::fabs(-dx * s + dy * c) > f.halfY + 0.2f), in.part << " into " << o.part);
    }
}

// Two faces that look the same way with less between them than a depth buffer can tell apart flicker from afar.
TEST_CASE("a_buildings_faces_stand_far_enough_apart_not_to_flicker") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
  struct Face { V3 a[3], n, col; float mat; };
  for (const char* name : {"block_a", "block_b", "block_c", "block_d", "block_e", "hotel", "tower", "shelter", "column", "kiosk", "pits", "stand", "gantry", "truck", "marshal", "marquee", "light_pole"})
    for (float x : {0.f, 40.f, 80.f, 120.f}) {  // (what a block carries goes by where it stands)
      if (x > 0.f && std::string(name).rfind("block", 0) != 0) break;
      const std::vector<float> v = bakeScenery({SceneryInstance{name, {x, 0, 0}}}, parts);
      std::vector<Face> walls[4];  // by where they face: +x, -x, +y, -y
      for (size_t k = 0; k + 36 <= v.size(); k += 36) {
        Face f;
        for (size_t j = 0; j < 3; ++j) f.a[j] = {v[k + 12 * j] - x, v[k + 12 * j + 1], v[k + 12 * j + 2]};
        f.n = {v[k + 3], v[k + 4], v[k + 5]}; f.col = {v[k + 6], v[k + 7], v[k + 8]}; f.mat = v[k + 11];
        for (int w = 0; w < 4; ++w) if ((w < 2 ? f.n.x : f.n.y) * (w % 2 ? -1.f : 1.f) > 0.999f) walls[w].push_back(f);
      }
      float worst = 0.f;
      for (int w = 0; w < 4; ++w)
        for (size_t i = 0; i < walls[w].size(); ++i)
          for (size_t j = i + 1; j < walls[w].size(); ++j) {
            const Face &p = walls[w][i], &q = walls[w][j];
            const float gap = std::fabs(w < 2 ? p.a[0].x - q.a[0].x : p.a[0].y - q.a[0].y);
            if (gap > 0.025f || (p.mat == q.mat && len(p.col - q.col) < 0.01f)) continue;
            auto span = [&](const Face& f, bool up) {
              float lo = 1e9f, hi = -1e9f;
              for (V3 a : f.a) { const float u = up ? a.z : w < 2 ? a.y : a.x; lo = std::min(lo, u); hi = std::max(hi, u); }
              return std::pair<float, float>{lo, hi};
            };
            const auto pu = span(p, false), qu = span(q, false), pz = span(p, true), qz = span(q, true);
            if (std::getenv("ES_FACES") && std::max(0.f, std::min(pu.second, qu.second) - std::max(pu.first, qu.first)) * std::max(0.f, std::min(pz.second, qz.second) - std::max(pz.first, qz.first)) > 0.05f)
              MESSAGE(name << " wall " << w << ": " << pu.first << ".." << pu.second << " x " << pz.first << ".." << pz.second << ", " << qu.first << ".." << qu.second << " x " << qz.first << ".." << qz.second << ", " << gap);
            worst = std::max(worst, std::max(0.f, std::min(pu.second, qu.second) - std::max(pu.first, qu.first)) * std::max(0.f, std::min(pz.second, qz.second) - std::max(pz.first, qz.first)));
          }
      CHECK_MESSAGE(worst < 0.05f, name << ": " << worst << " m2 shared by two faces under 25 mm apart");
    }
}

TEST_CASE("a_wood_is_of_one_sort_and_no_fir_stands_alone_in_a_field") {
  for (int k : {0, 1, 2}) {
    const Track t = Track::layout(k);
    const Terrain g(t);
    int lone = 0, firs[2] = {0, 0}, all[2] = {0, 0};
    for (const SceneryInstance& in : placeScenery(t, g)) {
      if (in.part != "pine" && in.part != "broad") continue;
      const Field f = fieldAt(in.pos.x, in.pos.y);
      if (f.crop != Crop::Wood) { lone += in.part == "pine"; continue; }
      const int w = firWood(f);
      ++all[w];
      firs[w] += in.part == "pine";
    }
    INFO("track " << k << ": fir woods " << firs[1] << " of " << all[1] << ", others " << firs[0] << " of " << all[0]);
    CHECK(lone == 0);
    if (all[1] > 20) CHECK(firs[1] > 0.7f * all[1]);
    if (all[0] > 20) CHECK(firs[0] < 0.2f * all[0]);
  }
}

// (sculta stores a box as another box's mesh with a scale: unread, the control tower was a second pit wall across the track)
TEST_CASE("a_part_that_is_another_one_stretched_has_its_own_size") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
  const CarPart &tower = parts.at("tower"), &wall = parts.at("pit_wall");
  CHECK(tower.maxX - tower.minX == doctest::Approx(5.f).epsilon(0.04)); CHECK(tower.maxY - tower.minY == doctest::Approx(5.f).epsilon(0.04));  // (its plinth and sills stand proud)
  CHECK(tower.minZ == doctest::Approx(0.f)); CHECK(tower.maxZ == doctest::Approx(15.6f));
  CHECK(wall.maxX - wall.minX == doctest::Approx(120.f)); CHECK(wall.maxZ == doctest::Approx(1.2f));
  // and no part of a building reaches past the plan its place was chosen by (its roof and hangings aside)
  for (const char* name : {"tower", "pits", "stand", "hotel", "hangar"}) {
    const Footprint f = sceneryFootprint(name);
    for (const std::string& p : sceneryParts(name)) {
      CAPTURE(p);
      CHECK(std::max(parts.at(p).maxX, -parts.at(p).minX) < f.halfX + 2.5f);
      CHECK(std::max(parts.at(p).maxY, -parts.at(p).minY) < f.halfY + 4.f);
    }
  }
}

TEST_CASE("long_edges_are_split_with_no_crack_and_the_shape_kept") {
  // two triangles that share a long edge, given the other way round, and a small one
  auto corner = [](float x, float y, float z) { std::vector<float> c(13, 0.f); c[0] = x; c[1] = y; c[2] = z; c[11] = -4.f; c[12] = x; return c; };
  const std::vector<std::vector<float>> v{corner(0, 0, 0), corner(1.1f, 0.3f, 0.2f), corner(0.2f, 0.9f, 0), corner(1.1f, 0.3f, 0.2f), corner(0, 0, 0), corner(0.5f, -0.7f, 0.1f),
                                          corner(3, 0, 0), corner(3.05f, 0, 0), corner(3, 0.05f, 0)};
  std::vector<float> m;
  for (const auto& c : v) m.insert(m.end(), c.begin(), c.end());
  auto area = [](const std::vector<float>& f) {
    double a = 0;
    for (size_t i = 0; i + 39 <= f.size(); i += 39) {
      const V3 p{f[i], f[i + 1], f[i + 2]}, q{f[i + 13], f[i + 14], f[i + 15]}, r{f[i + 26], f[i + 27], f[i + 28]};
      a += 0.5 * double(len(cross(q - p, r - p)));
    }
    return a;
  };
  const double before = area(m);
  splitLongEdges(m, 0.12f, 13);
  CHECK(area(m) == doctest::Approx(before).epsilon(1e-4));
  using P = std::array<float, 3>;
  std::map<std::pair<P, P>, int> edges;
  size_t small = 0;
  for (size_t i = 0; i + 39 <= m.size(); i += 39) {
    P c[3];
    for (int k = 0; k < 3; ++k) { const float* f = &m[i + size_t(k) * 13]; c[k] = {f[0], f[1], f[2]}; CHECK(f[11] == -4.f); CHECK(f[12] == doctest::Approx(f[0]).epsilon(1e-4)); }
    small += c[0][0] >= 3.f;
    for (int k = 0; k < 3; ++k) {
      const P &a = c[k], &b = c[(k + 1) % 3];
      CHECK(std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) <= 0.1201f);
      ++edges[std::minmax(a, b)];
    }
  }
  CHECK(small == 1);  // short enough already
  // along the shared edge every piece has a neighbour with the very same corners
  int along = 0;
  for (const auto& [e, n] : edges) {
    auto on = [](const P& p) { return std::fabs(p[1] - p[0] * 0.3f / 1.1f) < 1e-5f && std::fabs(p[2] - p[0] * 0.2f / 1.1f) < 1e-5f && p[0] < 2.f; };
    if (on(e.first) && on(e.second)) { ++along; CHECK(n == 2); }
  }
  CHECK(along == 16);
}

TEST_CASE("no car's rubber, plastic, hide or cloth is blacker than such things are") {
  for (const char* body : {"coupe", "trail", "rally", "formula"}) {
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_" + body + ".glb", parts, &err), err);
    int seen = 0;
    for (const auto& [name, p] : parts)
      for (size_t i = 0; i + 12 <= p.verts.size(); i += 12) {
        const int kind = int(p.verts[i + 11]);
        if (kind != kMatRubber && kind != kMatPlastic && kind != kMatLeather && kind != kMatFabric) continue;
        ++seen;
        if (p.verts[i + 6] < 0.0239f) { FAIL_CHECK(body << " " << name << " " << p.verts[i + 6]); break; }
      }
    CHECK(seen > 1000);
  }
}

TEST_CASE("what_is_baked_faces_the_way_it_is_lit") {
  // the shader turns a face's normal over where it is seen from behind (gl_FrontFacing): one wound the wrong way round is lit from its back
  std::map<std::string, CarPart> parts;
  REQUIRE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, nullptr));
  std::map<std::string, std::array<int, 2>> of;
  for (int layout : {0, 3}) {
    const Track t = Track::layout(layout);
    const Terrain terrain(t);
    std::map<std::string, SceneryInstance> one;
    for (const SceneryInstance& in : baked(placeScenery(t, terrain)))
      one[in.part + (one.count(in.part) ? "+" : "")] = in;  // (two of each: what a block carries is by its place)
    for (const auto& [name, in] : one) {
      const std::vector<float> v = bakeScenery({in}, parts);
      for (size_t i = 0; i + 36 <= v.size(); i += 36) {
        auto at = [&](size_t k) { return V3{v[i + 12 * k], v[i + 12 * k + 1], v[i + 12 * k + 2]}; };
        const V3 n{v[i + 3], v[i + 4], v[i + 5]}, w = cross(at(1) - at(0), at(2) - at(0));
        const int mat = int(v[i + 11]);
        if (len(w) < 1e-9f || mat == kMatFence || mat == kMatFoliage) continue;
        ++of[name][dot(norm(w), n) < -0.05f];
      }
    }
  }
  for (const auto& [name, n] : of)
    CHECK_MESSAGE(n[1] == 0, name << ": " << n[1] << " of " << n[0] + n[1] << " triangles the wrong way round");
}
