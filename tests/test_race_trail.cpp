// The 4x4 course (DESIGN §16.46): its obstacles are where and as steep as they say, its water stands level between dry banks,
// and it asks for what a four-wheel drive has.
#include <doctest/doctest.h>
#include "CarStyle.h"
#include "Debris.h"
#include "PaceNotes.h"
#include "vehicle/RaceCar.h"
#include "vehicle/Ruts.h"
#include "Terrain.h"
#include "Track.h"
#include "Wake.h"
#include "es/PresetIO.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
using namespace race;

namespace {
std::vector<int> trailLayouts() {
  std::vector<int> v;
  for (int i = 0; i < Track::layouts(); ++i) if (Track::layoutCover(i) == Cover::Earth) v.push_back(i);
  return v;
}
int trailLayout() { return trailLayouts().front(); }  // (the Quarry)
V3 at(const Track& t, float s, float lat) {
  const V3 c = t.centre(s);
  const float h = t.heading(s);
  return {c.x - std::sin(h) * lat, c.y + std::cos(h) * lat, 0.f};
}
// a patient driver from s0 to s1: the middle of the trail at `go` m/s, through water at `wade`. How far they got
float crawl(const Track& t, const RaceCarSpec& sp, float s0, float s1, bool low, bool lock, float go = 2.5f, Ruts* ruts = nullptr,
            const char* preset = "v8_crossplane_tube_headers", float line = 0.f, float wade = 2.f) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + preset + ".json").rdbuf();
  std::string err;
  const auto cfg = es::parseConfig(ss.str(), &err);
  REQUIRE(cfg);
  RaceCar car(sp, cfg->engine, cfg->car, t, cfg->turbo);
  car.setRuts(ruts);
  car.reset(t.centre(s0), t.heading(s0));
  float best = s0, stuck = 0.f, held = 0.f;
  while (best < s1 && stuck < 12.f) {
    const V3 p = car.pos();
    const TrackHit q = t.query(p.x, p.y);
    const float v = car.speedMs();
    float pace = go;
    for (const TrailPart& o : t.trailParts()) if (o.kind == TrailPart::Ford && q.s > o.s0 - 6.f && q.s < o.s1) pace = std::min(go, wade);
    const float e = pace - v;
    float lat = 0.f;  // (off the middle, to the gentler side, where there is one)
    for (const TrailPart& o : t.trailParts()) if (q.s > o.s0 - 16.f && q.s < o.s1) lat = line * o.easy;
    const V3 rel = car.rot().toMat3().transpose().mul(t.centre(q.s + 5.f + v) + at(t, q.s + 5.f + v, lat) - at(t, q.s + 5.f + v, 0.f) - p);
    held = std::clamp(held + 0.35f * e * 1e-3f, 0.f, 0.9f);
    RaceInput in;
    in.steer = std::clamp(2.f * std::atan2(rel.y, rel.x), -1.f, 1.f);
    in.gear = 1; in.low = low; in.diffLock = lock; in.tractionControl = !lock; in.stability = false;
    in.brake = std::clamp(-0.5f * (e + 0.5f), 0.f, 1.f);
    in.throttle = in.brake > 0.f ? 0.f : std::clamp(held + 0.35f * e, 0.f, 1.f);
    car.step(in, 1e-3f);
    if (q.s > best + 0.05f) { best = q.s; stuck = 0.f; } else stuck += 1e-3f;
  }
  return best;
}
}  // namespace

TEST_CASE("a_4x4_courses_obstacles_follow_one_another_and_its_climbs_are_as_steep_as_they_say") {
  REQUIRE(trailLayouts().size() == 3);
  for (int course : trailLayouts()) {
  const Track t = Track::layout(course);
  REQUIRE(t.trail());
  CHECK_FALSE(Track::layoutRaced(course));
  float last = 0.f;
  for (const TrailPart& p : t.trailParts()) {
    CHECK(p.s0 > last + 10.f);
    CHECK(p.s1 > p.s0);
    last = p.s1;
    if (p.kind != TrailPart::Climb) continue;
    float steepest = 0.f, down = 0.f;
    for (float s = p.s0; s < p.s1; s += 1.f) {
      const float g = (t.centre(s + 0.5f).z - t.centre(s - 0.5f).z);
      steepest = std::max(steepest, g); down = std::min(down, g);
    }
    CHECK(steepest == doctest::Approx(p.grade).epsilon(course == trailLayouts()[2] ? 0.25 : 0.15));  // (the Moor's own hills besides)
    CHECK(-down < 0.8f * p.grade);
  }
  CHECK(last < t.finish());
  }
}

TEST_CASE("a_4x4_courses_ground_is_even_enough_to_stand_on_and_the_forest_floor_stays_under_it") {
  for (int course : trailLayouts()) {
  const Track t = Track::layout(course);
  const Terrain g(t);
  float up = 0.f, over = -10.f;
  for (float s = 5.f; s < t.length() - 5.f; s += 0.37f)
    for (float lat = -6.f; lat <= 6.f; lat += 0.5f) {
      const V3 p = at(t, s, lat);
      const TrackHit h = t.query(p.x, p.y);
      CHECK(h.normal.z > 0.05f);
      CHECK(std::isfinite(h.height));
      up = std::max(up, std::fabs(t.query(at(t, s + 0.05f, lat).x, at(t, s + 0.05f, lat).y).height - h.height));
      over = std::max(over, g.height(p.x, p.y) - h.height);
    }
  CHECK(up < 0.25f);  // (over 5 cm: a stone's foot stands near upright, and nothing is a cliff)
  CHECK(over < 0.f);
  }
}

TEST_CASE("a_fords_water_stands_level_between_dry_banks") {
  for (int course : trailLayouts()) {
  const Track t = Track::layout(course);
  int fords = 0;
  for (const TrailPart& p : t.trailParts()) {
    if (p.kind != TrailPart::Ford) continue;
    ++fords;
    float deepest = 0.f;
    for (float s = p.s0 + 0.1f; s < p.s1; s += 0.5f)
      for (float lat = -t.tarmacHalf() - 5.9f; lat <= t.tarmacHalf() + 5.9f; lat += 0.5f) {
        const V3 q = at(t, s, lat);
        const TrackHit h = t.query(q.x, q.y);
        if (h.water > 0.f) CHECK(h.height + h.water == doctest::Approx(t.fordLevel(p)).epsilon(0.001));
        // dry at the edge of what is drawn as water, all the way round
        if (s < p.s0 + 1.f || s > p.s1 - 1.f || std::fabs(lat) > t.tarmacHalf() + 5.8f) CHECK_MESSAGE(h.height > t.fordLevel(p), "s ", s, " lateral ", lat);
        deepest = std::max(deepest, h.water);
      }
    CHECK(deepest > 0.4f);
    CHECK(deepest < (course == trailLayouts()[2] ? 1.0f : 0.8f));  // (what a pickup may wade; the Moor asks for a snorkel)
  }
  CHECK(fords == (course == trailLayouts()[2] ? 3 : 2));
  }
}

TEST_CASE("low_range_shortens_every_gear_and_goes_in_at_a_walk_only") {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/v8_crossplane_tube_headers.json").rdbuf();
  std::string err;
  const auto cfg = es::parseConfig(ss.str(), &err);
  REQUIRE(cfg);
  const Track flat = Track::flat(SurfaceType::Dirt);
  const RaceCarSpec sp = withSetup(raceSpecFor("v8_crossplane_tube_headers"), Setup::Rally, Cover::Earth);
  REQUIRE(sp.lowRange > 2.f);
  CHECK(raceSpecFor("v8_crossplane_tube_headers").lowRange == 0.f);
  RaceCar car(sp, cfg->engine, cfg->car, flat, cfg->turbo);
  const float high = car.gearRatio(1), back = car.gearRatio(-1);
  RaceInput in;
  in.low = true;
  car.step(in, 1e-3f);
  CHECK(car.lowRange());
  CHECK(car.gearRatio(1) == doctest::Approx(high * sp.lowRange));
  CHECK(car.gearRatio(-1) == doctest::Approx(back * sp.lowRange));
  car.setVelocity({8.f, 0, 0});
  in.low = false;
  car.step(in, 1e-3f);
  CHECK(car.lowRange());  // (no synchromesh)
}

TEST_CASE("four_wheel_drive_gets_up_what_stops_the_pickup_as_it_is_sold") {
  for (int course : trailLayouts()) {
  const Track t = Track::layout(course);
  const RaceCarSpec stock = raceSpecFor("v8_crossplane_tube_headers"), off = withSetup(stock, Setup::Rally, Cover::Earth);
  const TrailPart* climb = nullptr;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Climb && (!climb || p.grade > climb->grade)) climb = &p;
  REQUIRE(climb);
  const float top = climb->s0 + 1.5f * climb->size / climb->grade;
  CHECK(crawl(t, off, climb->s0 - 8.f, climb->s1, true, true) >= climb->s1);
  CHECK(crawl(t, stock, climb->s0 - 8.f, climb->s1, false, false) < top);
  }
}

TEST_CASE("the_pickup_off_road_crosses_every_obstacle") {
  const Track t = Track::layout(trailLayout());
  const RaceCarSpec off = withSetup(raceSpecFor("v8_crossplane_tube_headers"), Setup::Rally, Cover::Earth);
  Ruts ruts;  // (the ground giving way under it)
  CHECK(crawl(t, off, 40.f, 960.f, true, true, 4.f, &ruts) >= 960.f);
  CHECK(crawl(t, off, 960.f, 1590.f, true, true, 4.f, &ruts) >= 1590.f);
  // (the last ford taken at 6 m/s: the wave the car pushes is over its intake, and the engine, turning fast in low range, is done for)
  CHECK(crawl(t, off, 1490.f, 1590.f, true, true, 6.f, nullptr, "v8_crossplane_tube_headers", 0.f, 6.f) < 1575.f);
}

TEST_CASE("the_pickup_off_road_crosses_every_obstacle_of_the_ridge") {
  const Track t = Track::layout(trailLayouts()[1]);
  const RaceCarSpec off = withSetup(raceSpecFor("v8_crossplane_tube_headers"), Setup::Rally, Cover::Earth);
  Ruts ruts;
  CHECK(crawl(t, off, 40.f, 840.f, true, true, 4.f, &ruts) >= 840.f);
  CHECK(crawl(t, off, 840.f, 1460.f, true, true, 4.f, &ruts) >= 1460.f);
  CHECK(crawl(t, off, 1460.f, 2060.f, true, true, 4.f, &ruts) >= 2060.f);
}

TEST_CASE("a_4x4_courses_obstacles_are_read_out_in_order") {
  for (int course : trailLayouts()) {
  const Track t = Track::layout(course);
  const std::vector<PaceNote> n = paceNotes(t);
  REQUIRE(n.size() == t.trailParts().size() + 1);
  for (size_t i = 0; i + 1 < n.size(); ++i) {
    CHECK(n[i].kind == PaceNote::Obstacle);
    CHECK_FALSE(n[i].words().empty());
    CHECK(n[i].s < n[i + 1].s);
  }
  CHECK(n[course == trailLayouts()[1] ? 1 : 2].words() == (course == trailLayout() ? "climb 25%" : course == trailLayouts()[1] ? "climb 33%" : "climb 40%"));
  CHECK(n.back().kind == PaceNote::Finish);
  }
}

TEST_CASE("a_rut_deepens_with_each_pass_by_the_power_rule") {
  Ruts r;
  auto pass = [&] { for (float x = -1.f; x < 1.f; x += 0.01f) r.press({x, 0.06f, 0.f}, {1, 0, 0}, 0.12f, 5000.f, 0.01f, SurfaceType::Sand); return r.depth(0.f, 0.06f); };
  const float one = pass();
  CHECK(one == doctest::Approx(Ruts::first(SurfaceType::Sand)).epsilon(0.12));
  for (int i = 1; i < 8; ++i) pass();
  CHECK(r.depth(0.f, 0.06f) == doctest::Approx(one * std::pow(8.f, 1.f / Ruts::kPower)).epsilon(0.05));
  CHECK(r.depth(0.f, 0.3125f) < -0.004f);  // (heaped beside it)
  CHECK(r.depth(0.f, 1.f) == 0.f);
  for (int i = 0; i < 4000; ++i) pass();
  CHECK(r.depth(0.f, 0.06f) <= Ruts::deepest(SurfaceType::Sand) + 1e-4f);
}

TEST_CASE("sand_ruts_deeper_lap_by_lap_and_a_spinning_wheel_digs_itself_in") {
  const Track t = Track::layout(trailLayout());
  const RaceCarSpec off = withSetup(raceSpecFor("v8_crossplane_tube_headers"), Setup::Rally, Cover::Earth);
  Ruts ruts;
  auto deepest = [&] { float d = 0.f; for (float s = 555.f; s < 590.f; s += 0.25f) for (float l = -1.6f; l <= 1.6f; l += 0.1f) { const V3 p = at(t, s, l); d = std::max(d, ruts.depth(p.x, p.y)); } return d; };
  CHECK(crawl(t, off, 535.f, 610.f, true, true, 4.f, &ruts) >= 610.f);
  const float one = deepest();
  int through = 1;
  for (int i = 0; i < 4; ++i) through += crawl(t, off, 535.f, 610.f, true, true, 4.f, &ruts) >= 610.f;
  MESSAGE("one pass " << one << " m, five " << deepest() << " m, got through " << through);
  CHECK(one > 0.02f);
  CHECK(deepest() > 1.2f * one);
  CHECK(through == 5);
  // standing in the sand with the wheels spinning
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/v8_crossplane_tube_headers.json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  RaceCar car(raceSpecFor("v8_crossplane_tube_headers"), cfg->engine, cfg->car, t, cfg->turbo);  // (two driven wheels)
  ruts.clear();
  car.setRuts(&ruts);
  car.reset(t.centre(572.f), t.heading(572.f));
  RaceInput in;
  for (int i = 0; i < 300; ++i) car.step(in, 1e-3f);
  in.gear = 1; in.throttle = 1.f; in.tractionControl = false; in.stability = false;
  const V3 stood = car.wheel(2).contact;
  for (int i = 0; i < 3000; ++i) car.step(in, 1e-3f);
  float dug = 0.f;
  for (float x = -1.f; x < 1.f; x += 0.1f) for (float y = -1.f; y < 1.f; y += 0.1f) dug = std::max(dug, ruts.depth(stood.x + x, stood.y + y));
  MESSAGE("spinning away, " << dug << " m deep where it stood");
  CHECK(dug > 1.5f * one);
}

TEST_CASE("mud_is_thrown_in_clods_and_raises_no_dust") {
  Debris d;
  for (int i = 0; i < 200; ++i) d.emit(SurfaceType::Mud, {0, 0, 0}, {1, 0, 0}, {5, 0, 0}, 4.f, 1.f, 0.01f, 0.f);
  int clods = 0;
  for (const DebrisParticle& p : d.particles()) { CHECK(p.kind != DebrisKind::Dust); clods += p.kind == DebrisKind::Mud; }
  CHECK(clods > 50);
}

// The drag of sinking in is in the surface's own rolling resistance: furrows must not change how a trap stops a car, nor hold it
TEST_CASE("a_gravel_trap_keeps_the_furrows_and_stops_a_car_as_before") {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/i4_na.json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  const Track t = Track::flat(SurfaceType::Gravel);
  float stop[2], away[2];
  Ruts ruts;
  for (int k = 0; k < 2; ++k) {
    RaceCar car(raceSpecFor("i4_na"), cfg->engine, cfg->car, t, cfg->turbo);
    if (k) car.setRuts(&ruts);
    car.reset({0, 0, 0}, 0.f);
    car.setVelocity({25.f, 0, 0});
    RaceInput in;
    in.gear = 0;
    for (int i = 0; i < 15000 && (i < 100 || car.speedMs() > 0.05f); ++i) car.step(in, 1e-3f);
    stop[k] = car.pos().x;
    in.gear = 1; in.throttle = 1.f;
    for (int i = 0; i < 6000; ++i) car.step(in, 1e-3f);
    away[k] = car.speedMs();
  }
  MESSAGE("stops in " << stop[0] << " m, with furrows " << stop[1] << " m; pulls away to " << away[0] << " and " << away[1] << " m/s");
  CHECK(stop[1] == doctest::Approx(stop[0]).epsilon(0.08));
  CHECK(away[1] > 0.7f * away[0]);
  float deep = 0.f;
  for (float x = 5.f; x < 20.f; x += 0.1f) for (float y = -1.2f; y < 1.2f; y += 0.1f) deep = std::max(deep, ruts.depth(x, y));
  CHECK(deep > 0.04f);  // (both axles have been over it)
  CHECK(deep < 0.10f);
}

TEST_CASE("a_low_belly_grounds_on_rocks_that_pass_between_its_wheels") {
  // (the Moor's second lot, 0.30 m at most and no gentler side: higher than a road car's floor, lower than the 4x4's)
  const Track t = Track::layout(trailLayouts()[2]);
  const TrailPart* rocks = nullptr;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Rocks && p.easy == 0.f) { rocks = &p; break; }
  REQUIRE(rocks);
  CHECK(crawl(t, raceSpecFor("ev_dual_motor"), rocks->s0 - 8.f, rocks->s1, false, false, 1.6f, nullptr, "ev_dual_motor", 2.f) < rocks->s1);
  CHECK(crawl(t, withSetup(raceSpecFor("i6_pushrod"), Setup::Stock, Cover::Earth), rocks->s0 - 8.f, rocks->s1, true, true, 1.6f, nullptr, "i6_pushrod", 2.f) >= rocks->s1);
}

TEST_CASE("the_short_4x4_gets_round_the_quarry_as_it_is_sold") {
  const Track t = Track::layout(trailLayout());
  const RaceCarSpec sp = withSetup(raceSpecFor("i6_pushrod"), Setup::Stock, Cover::Earth);
  REQUIRE(sp.drive == Drive::All);
  CHECK(withSetup(raceSpecFor("i6_pushrod"), Setup::Stock, Cover::Tarmac).drive == Drive::Rear);  // (tied axles would fight each other)
  Ruts ruts;
  CHECK(crawl(t, sp, 40.f, 800.f, true, true, 4.f, &ruts, "i6_pushrod") >= 800.f);
  CHECK(crawl(t, sp, 800.f, 1590.f, true, true, 4.f, &ruts, "i6_pushrod") >= 1590.f);
}

TEST_CASE("the_short_4x4_off_road_gets_round_the_ridge") {
  const Track t = Track::layout(trailLayouts()[1]);
  const RaceCarSpec off = withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth);
  Ruts ruts;
  CHECK(crawl(t, off, 40.f, 840.f, true, true, 4.f, &ruts, "i6_pushrod") >= 840.f);
  CHECK(crawl(t, off, 840.f, 1460.f, true, true, 4.f, &ruts, "i6_pushrod") >= 1460.f);
  CHECK(crawl(t, off, 1460.f, 2060.f, true, true, 4.f, &ruts, "i6_pushrod") >= 2060.f);
}

TEST_CASE("a_beam_axle_twists_further_than_wheels_sprung_alone") {
  // one front wheel raised 25 cm on a ramp's edge: with its springs set in, the axle takes it up and the others stay down
  RaceCarSpec sp = withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth);
  REQUIRE(sp.springBase > 0.5f);
  REQUIRE(sp.springBase < 0.7f);
  auto least = [&](float base) {
    sp.springBase = base;
    const Track t = Track::layout(trailLayout());
    const TrailPart* w = nullptr;
    for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Twister) { w = &p; break; }
    REQUIRE(w);
    std::stringstream ss;
    ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/i6_pushrod.json").rdbuf();
    const auto cfg = es::parseConfig(ss.str(), nullptr);
    RaceCar car(sp, cfg->engine, cfg->car, t, cfg->turbo);
    float lost = 0.f;
    for (float s = w->s0 + 3.f; s < w->s1 - 3.f; s += 1.5f) {
      car.reset(t.centre(s), t.heading(s));
      RaceInput in;
      in.brake = 1.f; in.clutch = 0.f;
      for (int i = 0; i < 2500; ++i) car.step(in, 1e-3f);
      float a = 1e9f;
      for (int i = 0; i < 4; ++i) a = std::min(a, car.wheel(i).load);
      lost += std::max(0.f, 2000.f - a);
    }
    return lost;
  };
  const float beam = least(sp.springBase), alone = least(0.f);
  MESSAGE("load missing under the lightest wheel: beam axle " << beam << " N, sprung alone " << alone);
  CHECK(beam < 0.9f * alone);
}

namespace {
RaceCar carOf(const char* preset, const RaceCarSpec& sp, const Track& t) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + preset + ".json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  REQUIRE(cfg);
  return RaceCar(sp, cfg->engine, cfg->car, t, cfg->turbo);
}
}  // namespace

// UNSW Water Research Laboratory's full-size tests (TR 2017/07): a 1.05 t small car floats in 0.6 m of water, a 2.5 t 4x4 in 0.95
TEST_CASE("cars_float_as_deep_as_full_size_ones_did_then_fill_and_sink") {
  RaceCarSpec small = raceSpecFor("i4_na"), big = raceSpecFor("v8_crossplane_tube_headers");
  small.mass = 1050.f; small.boxSize = {3.75f, 1.66f, 1.50f};
  big.mass = 2500.f; big.boxSize = {5.0f, 1.84f, 1.85f}; big.hullUp = 0.55f;
  // the share of its weight still on its wheels
  auto on = [](const char* preset, const RaceCarSpec& sp, float depth, int ms) {
    const Track t = Track::flat(SurfaceType::Tarmac, -1.f, depth);
    RaceCar car = carOf(preset, sp, t);
    car.reset({0, 0, 0}, 0.f);
    float sum = 0.f;
    for (int i = 0; i < ms; ++i) { car.step({}, 1e-3f); if (i >= ms - 500) for (int w = 0; w < 4; ++w) sum += car.wheel(w).load / 500.f; }
    return sum / (sp.mass * 9.81f);
  };
  const float a = on("i4_na", small, 0.30f, 2500), b = on("i4_na", small, 0.45f, 2500), c = on("i4_na", small, 0.65f, 2500);
  const float d = on("v8_crossplane_tube_headers", big, 0.60f, 2500), e = on("v8_crossplane_tube_headers", big, 1.02f, 2500);
  MESSAGE("small car's weight on its wheels: " << a << " in 0.30 m, " << b << " in 0.45, " << c << " in 0.65; the 4x4's " << d << " in 0.60, " << e << " in 1.02");
  CHECK(a > 0.80f);
  CHECK(b < a);
  CHECK(b > 0.25f);
  CHECK(c < 0.05f);
  CHECK(d > 0.75f);
  CHECK(e < 0.12f);
  CHECK(on("i4_na", small, 0.65f, 60000) > 0.3f);  // (it has leaked in)
}

TEST_CASE("water_over_its_intake_stops_an_engine_and_a_snorkel_keeps_it_running") {
  const Track t = Track::flat(SurfaceType::Tarmac, -1.f, 0.80f);
  auto wade = [&](const char* preset, float go) {
    RaceCar car = carOf(preset, withSetup(raceSpecFor(preset), Setup::Stock, Cover::Earth), t);
    car.reset({0, 0, 0}, 0.f);
    RaceInput in;
    in.gear = 1;
    bool drowned = false;
    for (int i = 0; i < 9000; ++i) { in.throttle = car.speedMs() < go ? 0.7f : 0.f; car.step(in, 1e-3f); drowned |= car.drowned(); }
    return drowned;
  };
  CHECK(wade("i4_na", 0.5f));                            // (a hatchback's mouth is under)
  CHECK_FALSE(wade("i6_pushrod", 4.f));                  // (a snorkel)
  // it starts again once it has been clear for a while
  RaceCar car = carOf("i4_na", raceSpecFor("i4_na"), t);
  car.reset({0, 0, 0}, 0.f);
  for (int i = 0; i < 2000; ++i) car.step({}, 1e-3f);
  REQUIRE(car.drowned());
  CHECK(car.engineRpm() < 200.f);
}

TEST_CASE("an_engine_that_drowns_turning_fast_bends_its_rods") {
  const Track t = Track::flat(SurfaceType::Tarmac, -1.f, 0.80f);
  auto after = [&](float speed, bool on, bool& saidSo) {
    RaceCar car = carOf("i4_na", raceSpecFor("i4_na"), t);
    car.damageOn = on;
    car.reset({0, 0, 0}, 0.f);
    RaceInput in;
    in.gear = speed > 0.f ? 1 : 0;
    in.throttle = speed > 0.f ? 0.5f : 0.f;
    if (speed > 0.f) car.setVelocity({speed, 0.f, 0.f});
    for (int i = 0; i < 1500; ++i) car.step(in, 1e-3f);
    REQUIRE(car.drowned());
    saidSo = car.damage().any();
    return car.damage().power();
  };
  bool said = false;
  CHECK(after(0.f, true, said) == 1.f);  // idling: it only stops
  CHECK_FALSE(said);
  CHECK(after(12.f, true, said) < 0.7f);
  CHECK(said);
  CHECK(after(12.f, false, said) == 1.f);  // damage switched off
  Damage d;
  CHECK(d.drawWater(1000.f) == 0);
  CHECK(d.drawWater(3000.f) == 1);
  CHECK(d.power() == doctest::Approx(0.6f));
  CHECK(d.drawWater(6000.f) == 2);
  CHECK(d.power() == 0.f);
  d.repair();
  CHECK(d.power() == 1.f);
  CHECK(d.rods() == 0);
}

TEST_CASE("a_wheel_out_of_the_water_dries_as_it_rolls") {
  const Track t = Track::layout(trailLayouts()[2]);
  const TrailPart* ford = nullptr;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Ford) { ford = &p; break; }
  RaceCar car = carOf("i6_pushrod", withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), t);
  car.reset(t.centre(ford->s1 - 8.f), t.heading(ford->s1 - 8.f));
  RaceInput in;
  in.gear = 1; in.low = true;
  float wettest = 0.f;
  for (int i = 0; i < 40000 && t.query(car.pos().x, car.pos().y).s < ford->s1 + 25.f; ++i) {
    in.throttle = car.speedMs() < 2.5f ? 0.6f : 0.f;
    car.step(in, 1e-3f);
    wettest = std::max(wettest, car.wheelWetness(3));
  }
  CHECK(wettest == 1.f);
  CHECK(t.query(car.pos().x, car.pos().y).s > ford->s1 + 24.f);
  CHECK(car.wheelWetness(3) < 0.05f);
}

TEST_CASE("mud_packs_a_tread_at_a_crawl_and_is_flung_out_of_a_spinning_one") {
  const Track t = Track::flat(SurfaceType::Mud);
  const RaceCarSpec sp = withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth);
  auto clog = [&](float throttle) {
    RaceCar car = carOf("i6_pushrod", sp, t);
    car.reset({0, 0, 0}, 0.f);
    RaceInput in;
    in.gear = 1; in.low = throttle < 0.9f; in.diffLock = true; in.tractionControl = false;  // (in low range the wheels cannot go round fast enough)
    for (int i = 0; i < 9000; ++i) { in.throttle = throttle > 0.9f || car.speedMs() < 2.f ? throttle : 0.f; car.step(in, 1e-3f); }
    return 0.25f * (car.wheel(0).clog + car.wheel(1).clog + car.wheel(2).clog + car.wheel(3).clog);
  };
  const float crawl = clog(0.4f), spin = clog(1.f);
  MESSAGE("clogged " << crawl << " at a crawl, " << spin << " flat out");
  CHECK(crawl > 0.7f);
  CHECK(spin < 0.6f * crawl);
}

TEST_CASE("the_moors_bogs_hold_two_driven_wheels_and_the_gentler_line_lets_the_4x4_round") {
  const Track t = Track::layout(trailLayouts()[2]);
  const TrailPart& bog = t.trailParts()[t.trailParts().size() - 3];
  REQUIRE(bog.kind == TrailPart::Bog);
  CHECK(crawl(t, raceSpecFor("v8_crossplane_tube_headers"), bog.s0 - 8.f, bog.s1, false, false, 3.f) < bog.s1);
  const RaceCarSpec off = withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth);
  float deepest = 0.f;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Bog) for (float s = p.s0; s < p.s1; s += 0.5f) { const V3 q = at(t, s, -2.f * p.easy); deepest = std::max(deepest, t.query(q.x, q.y).bog); }
  CHECK(deepest > 0.45f);  // (over the hubs)
  CHECK(deepest < 0.80f);
}
TEST_CASE("the_short_4x4_gets_round_the_moor_1") { const Track t = Track::layout(trailLayouts()[2]); Ruts r; CHECK(crawl(t, withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), 40.f, 900.f, true, true, 3.f, &r, "i6_pushrod", 2.f) >= 900.f); }
TEST_CASE("the_short_4x4_gets_round_the_moor_2") { const Track t = Track::layout(trailLayouts()[2]); Ruts r; CHECK(crawl(t, withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), 900.f, 1770.f, true, true, 3.f, &r, "i6_pushrod", 2.f) >= 1770.f); }
TEST_CASE("the_short_4x4_gets_round_the_moor_3") { const Track t = Track::layout(trailLayouts()[2]); Ruts r; CHECK(crawl(t, withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), 1770.f, 2560.f, true, true, 3.f, &r, "i6_pushrod", 2.f) >= 2560.f); }
TEST_CASE("the_short_4x4_gets_round_the_moor_4") { const Track t = Track::layout(trailLayouts()[2]); Ruts r; CHECK(crawl(t, withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), 2560.f, 3180.f, true, true, 3.f, &r, "i6_pushrod", 2.f) >= 3180.f); }

TEST_CASE("a_wading_car_pushes_a_wave_ahead_of_it_and_still_water_stays_still") {
  const Track t = Track::layout(trailLayouts()[2]);
  const TrailPart* ford = nullptr;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Ford) { ford = &p; break; }
  REQUIRE(ford);
  const float mid = 0.5f * (ford->s0 + ford->s1);
  RaceCar car = carOf("i6_pushrod", withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), t);
  car.reset(t.centre(mid - 12.f), t.heading(mid - 12.f));
  for (int i = 0; i < 2000; ++i) car.step({}, 1e-3f);
  Wake w;
  for (int i = 0; i < 60; ++i) w.step(t, car, 1.f / 60.f);
  REQUIRE(w.pool() >= 0);
  CHECK(w.highest() < 0.02f);
  RaceInput in;
  in.gear = 1; in.low = true;
  float most = 0.f;
  for (int i = 0; i < 6000; ++i) {
    in.throttle = car.speedMs() < 2.5f ? 0.6f : 0.f;
    car.step(in, 1e-3f);
    if (i % 16 == 0) { w.step(t, car, 0.016f); most = std::max(most, w.highest()); }
  }
  MESSAGE("wave " << most << " m");
  CHECK(most > 0.05f);
  CHECK(most < 0.45f);
}

TEST_CASE("a_winch_pulls_the_4x4_out_where_its_wheels_cannot") {
  const Track t = Track::layout(trailLayouts()[2]);
  const TrailPart& bog = t.trailParts()[t.trailParts().size() - 3];
  const RaceCarSpec off = withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth);
  const float s0 = bog.s0 + 20.f, lat = -2.f * bog.easy;  // (in its deeper half)
  RaceCar car = carOf("i6_pushrod", off, t);
  car.reset(t.centre(s0) + at(t, s0, lat) - at(t, s0, 0.f), t.heading(s0));
  RaceInput in;
  in.gear = 0;
  for (int i = 0; i < 1500; ++i) car.step(in, 1e-3f);
  V3 tree = at(t, s0 + 24.f, lat);
  tree.z = t.query(tree.x, tree.y).height + 0.8f;
  const V3 began = car.pos();
  REQUIRE(car.hook(tree));
  in.reel = true;
  float most = 0.f;
  int i = 0;
  for (; i < 120000 && car.hooked(); ++i) { car.step(in, 1e-3f); most = std::max(most, car.ropePull()); }
  MESSAGE("wound in " << len(car.pos() - began) << " m in " << i / 1000 << " s, pulling up to " << most << " N");
  CHECK_FALSE(car.hooked());  // (it got there)
  CHECK(len(car.pos() - began) > 15.f);
  CHECK(most > 3000.f);
  CHECK(most < 1.15f * off.winchN);
  CHECK_FALSE(carOf("v8_crossplane_tube_headers", raceSpecFor("v8_crossplane_tube_headers"), t).hook(tree));  // (no winch)
}

TEST_CASE("tyres_let_down_go_better_in_sand") {
  const Track t = Track::flat(SurfaceType::Sand);
  auto pulls = [&](float bar) {
    RaceCar car = carOf("i6_pushrod", withSetup(raceSpecFor("i6_pushrod"), Setup::Stock, Cover::Earth), t);
    car.addPressure(bar);
    car.reset({0, 0, 0}, 0.f);
    RaceInput in;
    in.gear = 2; in.diffLock = true; in.tractionControl = false; in.throttle = 1.f;
    for (int i = 0; i < 6000; ++i) car.step(in, 1e-3f);
    return car.speedMs();
  };
  const float hard = pulls(0.f), down = pulls(-1.1f);
  MESSAGE("after 6 s in sand: " << hard << " m/s, let down " << down);
  CHECK(down > 1.05f * hard);
}

TEST_CASE("a_ford_takes_power_that_is_heard_and_dry_ground_none") {
  const Track t = Track::layout(trailLayouts()[2]);
  const TrailPart* ford = nullptr;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Ford) { ford = &p; break; }
  auto stirred = [&](float s, float v) {
    RaceCar car = carOf("i6_pushrod", withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), t);
    car.reset(t.centre(s), t.heading(s));
    car.setVelocity(V3{std::cos(t.heading(s)), std::sin(t.heading(s)), 0.f} * v);
    RaceInput in; in.gear = 0;
    float most = 0.f;
    for (int i = 0; i < 300; ++i) { car.step(in, 1e-3f); float w = 0.f; for (int k = 0; k < 4; ++k) w += car.wheel(k).stirW; most = std::max(most, w); }
    return most;
  };
  const float mid = 0.5f * (ford->s0 + ford->s1), slow = stirred(mid, 1.f), fast = stirred(mid, 3.f);
  MESSAGE("power lost to the ford: " << slow << " W at 1 m/s, " << fast << " at 3");
  CHECK(stirred(ford->s0 - 25.f, 3.f) == 0.f);
  CHECK(slow > 50.f);
  CHECK(fast > 8.f * slow);
  CHECK(fast < 60e3f);
}

TEST_CASE("a_wading_wheel_throws_water_aside") {
  auto thrown = [](float v, float depth) {
    Debris d;
    for (int i = 0; i < 60; ++i) d.part({0, 0, 0}, {0, 1, 0}, {v, 0, 0}, depth, 1.f / 60.f);
    return d;
  };
  CHECK(thrown(0.8f, 0.4f).count() == 0);  // (it only ripples)
  CHECK(thrown(3.f, 0.f).count() == 0);
  const Debris slow = thrown(2.5f, 0.4f), fast = thrown(6.f, 0.4f);
  CHECK(slow.count() > 5);
  CHECK(fast.count() > 2 * slow.count());
  for (const DebrisParticle& q : fast.particles()) { CHECK(q.v.y > 0.f); CHECK(q.v.z > 0.f); CHECK(len(q.v - V3{q.v.x, 0, 0}) <= 6.01f); }
}

TEST_CASE("a_car_put_down_on_any_obstacle_is_whole") {
  for (int course : trailLayouts()) {
    const Track t = Track::layout(course);
    int bad = 0;
    float low = 1.f;
    for (float s = 45.f; s < t.length() - 45.f; s += 23.f) {
      RaceCar car = carOf("i6_pushrod", withSetup(raceSpecFor("i6_pushrod"), Setup::Stock, Cover::Earth), t);
      car.reset(t.centre(s), t.heading(s));
      RaceInput in; in.gear = 0; in.brake = 1.f;
      for (int i = 0; i < 700; ++i) car.step(in, 1e-3f);
      for (int i = 0; i < 4; ++i) bad += car.damage().broken(i) || car.damage().flat(i);
      low = std::min(low, car.rot().toMat3().col(2).z);
    }
    CHECK(bad == 0);
    CHECK(low > 0.75f);
  }
}

TEST_CASE("a_stages_soaked_edge_is_rutted_and_its_road_is_not") {
  const Track t = Track::layout(4);
  // the softest place beside the road
  float at = 0.f, lat = 0.f, most = 0.f;
  for (float s = 60.f; s < t.length() - 60.f; s += 5.f)
    for (float l = 2.5f; l < 6.f; l += 0.25f) {
      const V3 c = t.centre(s);
      const float h = t.heading(s);
      const TrackHit q = t.query(c.x - std::sin(h) * l, c.y + std::cos(h) * l);
      if (q.stage && q.soft > most) { most = q.soft; at = s; lat = l; }
    }
  REQUIRE(most > 0.5f);
  auto deepest = [&](float soak) {
    RaceCar car = carOf("flat4_turbo_unequal", withSetup(raceSpecFor("flat4_turbo_unequal"), Setup::Rally, Cover::Gravel), t);
    Ruts ruts;
    ruts.coarse = true;
    car.setRuts(&ruts);
    car.setSoak(soak);
    const float h = t.heading(at);
    const V3 c = t.centre(at);
    car.reset({c.x - std::sin(h) * (lat - 0.75f), c.y + std::cos(h) * (lat - 0.75f), 0.f}, h);
    RaceInput in;
    in.gear = 1;
    in.throttle = 0.3f;
    float d = 0.f;
    for (int i = 0; i < 2500; ++i) {
      car.step(in, 1e-3f);
      for (int w = 0; w < 4; ++w) d = std::max(d, ruts.depth(car.wheel(w).contact.x, car.wheel(w).contact.y));
    }
    return d;
  };
  CHECK(deepest(0.f) == 0.f);
  const float wet = deepest(1.f);
  CHECK(wet > 0.01f);
  CHECK(wet <= Ruts::deepest(SurfaceType::Mud));
}
