#include <doctest/doctest.h>
#include "CarStyle.h"
#include "Driver.h"
#include "Field.h"
#include "es/PresetIO.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace race;
#ifdef _WIN32
static int setenv(const char* k, const char* v, int) { return _putenv_s(k, v); }
static int unsetenv(const char* k) { return _putenv_s(k, ""); }
#endif


namespace {
es::CarConfig presetConfig(const std::string& stem) {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}

struct DriverLap { float time = -1, worstOff = 0; int offs = 0; float topKmh = 0; };

// The computer driver from the grid round one flying lap (timed from the line on
// the second pass), on the given circuit.
DriverLap driverLap(const std::string& stem, int layout, DriverSkill skill = {}, float wet = 0.f) {
  const Track t = Track::layout(layout);
  const es::CarConfig cfg = presetConfig(stem);
  const RacingLine line = driverLine(t, raceSpecFor(stem), skill);
  RaceCar car(withSetup(raceSpecFor(stem), std::getenv("ES_DRIVER_SETUP") ? Setup(std::atoi(std::getenv("ES_DRIVER_SETUP"))) : aiSetupFor(t), t.cover()), cfg.engine, cfg.car, t);
  car.reset(t.startPos(), t.startHeading());
  Driver d(t, line, car, skill);
  if (wet > 0.f) {
    car.setWetness(wet);
    d.setGrip(wetGrip(t.roadSurface(), wet, 30.f, car.spec().slicks));
  }
  const float L = t.length(), dt = 1e-3f;
  float lastS = t.query(t.startPos().x, t.startPos().y).s, travelled = 0, clock = 0, lapStart = -1;
  bool off = false;
  float lastOff = -1e9f;
  DriverLap r;
  while (clock < 400.f * t.length() / 4500.f + 200.f) {
    const float sev0 = car.damage().severity();
    car.step(d.drive(car, dt), dt);
    clock += dt;
    if (std::getenv("ES_DRIVER_LOG") && car.damage().severity() != sev0) {
      const TrackHit h = t.query(car.pos().x, car.pos().y);
      std::printf("  struck at t %.2f s %.0f lat %.2f v %.1f power %.2f\n", clock, h.s, h.lateral, car.speedMs(), car.damage().power());
    }
    const TrackHit q = t.query(car.pos().x, car.pos().y);
    float ds = q.s - lastS;
    if (ds < -L / 2) ds += L;
    if (ds > L / 2) ds -= L;
    travelled += ds;
    lastS = q.s;
    if (lapStart < 0 && travelled >= L) lapStart = clock;
    if (lapStart >= 0) {
      r.topKmh = std::fmax(r.topKmh, car.speedMs() * 3.6f);
      bool anyOff = false;
      for (int w = 0; w < 4; ++w) anyOff |= car.wheel(w).surface != t.roadSurface() && car.wheel(w).surface != SurfaceType::Kerb;
      // (a wheel over a stage's patchy edge goes on and off it: one excursion until 20 m clear of it)
      if (anyOff && !off && (t.kind() != TrackKind::Rally || travelled - lastOff > 20.f)) {
        ++r.offs;
        if (std::getenv("ES_DRIVER_LOG")) {
          int ws = 0; for (int w = 0; w < 4; ++w) if (car.wheel(w).surface != t.roadSurface() && car.wheel(w).surface != SurfaceType::Kerb) ws = int(car.wheel(w).surface);
          std::printf("  off at s %.0f lat %.2f v %.1f target %.1f surface %d\n", q.s, q.lateral, car.speedMs(), d.targetSpeed(q.s), ws);
        }
      }
      if (std::getenv("ES_DRIVER_LOG") && (int(clock * 1000) % 1000 == 0 || (std::getenv("ES_DRIVER_FROM") && q.s > std::atof(std::getenv("ES_DRIVER_FROM")) && q.s < std::atof(std::getenv("ES_DRIVER_FROM")) + 120.f && int(clock * 1000) % 100 == 0)))
        std::printf("  t %.0f s %.0f lat %.2f line %.2f v %.1f target %.1f gear %d rpm %.0f thr %.2f brk %.2f\n", clock, q.s, q.lateral, line.lateral(q.s), car.speedMs(), d.targetSpeed(q.s), car.gear(), car.engineRpm(), car.throttle(), car.wheel(2).f.slipRatio); if (std::getenv("ES_DRIVER_TC")) std::printf("    tc %d slip %.2f %.2f %.2f %.2f\n", int(car.tractionCutting()), car.wheel(0).f.slipRatio, car.wheel(1).f.slipRatio, car.wheel(2).f.slipRatio, car.wheel(3).f.slipRatio);
      off = anyOff;
      if (anyOff) lastOff = travelled;
      r.worstOff = std::fmax(r.worstOff, std::fabs(q.lateral) - t.tarmacHalf());
    }
    if (lapStart >= 0 && travelled >= 2 * L) { r.time = clock - lapStart; break; }
    if (std::getenv("ES_DRIVER_LOG") && lapStart < 0 && int(clock * 1000) % (std::getenv("ES_DRIVER_FINE") ? 100 : 5000) == 0)
      std::printf("  out t %.1f s %.0f lat %.2f v %.1f gear %d z %.2f ground %.2f wz %.1f rpm %.0f\n", clock, q.s, q.lateral, car.speedMs(), car.gear(), car.pos().z, q.height, car.angVel().z, car.engineRpm());
  }
  std::printf("driver %-20s layout %d: lap %.2f s, top %.0f km/h, %d offs (worst %.2f m past the edge)%s\n",
              stem.c_str(), layout, r.time, r.topKmh, r.offs, r.worstOff, car.damage().any() ? (", damaged: power " + std::to_string(car.damage().power()).substr(0,4) + " grip " + std::to_string(car.damage().wheelGrip(0)).substr(0,4) + "/" + std::to_string(car.damage().wheelGrip(1)).substr(0,4) + "/" + std::to_string(car.damage().wheelGrip(2)).substr(0,4) + "/" + std::to_string(car.damage().wheelGrip(3)).substr(0,4)).c_str() : "");
  return r;
}
}  // namespace

TEST_CASE("computer_driver_laps_the_grand_prix_circuit_cleanly") {
  // the owner's novice times there: V12 2:04 (with a spin), the open-wheel car
  // 1:23. (Not the turbo coupé: off the game its turbo gives no boost.)
  const DriverLap gt = driverLap("v12", 0);
  CHECK(gt.time > 0.f);
  CHECK(gt.offs == 0);
  CHECK(gt.time < 124.f);
  const DriverLap f1 = driverLap("formula_v10", 0);
  CHECK(f1.time > 0.f);
  CHECK(f1.offs <= 1);  // (a wheel over the edge in the fast sweepers, at most)
  CHECK(f1.time < 83.f);
}

TEST_CASE("computer_driver_laps_every_circuit_and_the_wet") {
  for (int layout = 1; layout < Track::layouts(); ++layout) {
    if (!Track::layoutRaced(layout)) continue;  // (a 4x4 course: no computer driver takes it)
    const DriverLap r = driverLap("vtwin", layout);
    CHECK(r.time > 0.f);
    if (Track::layout(layout).kind() == TrackKind::Rally) {
      // on the stage's gravel it reaches the hairpins too fast and runs wide:
      // a wheel on the verge now and then, never into the trees (open work)
      CHECK(r.offs <= 3);
      CHECK(r.worstOff < Track::layout(layout).treeLine() - Track::layout(layout).tarmacHalf() - 0.5f);
    } else {
      CHECK(r.offs == 0);
    }
  }
  // in the rain it slows for the grip it has (the wet grip at 30 m/s), and stays on
  const DriverLap dry = driverLap("v12", 2), wet = driverLap("v12", 2, {}, 1.f);
  CHECK(wet.time > 0.f);
  CHECK(wet.offs == 0);
  CHECK(wet.time > dry.time * 1.08f);
}

TEST_CASE("a_wandering_driver_is_slower_and_still_finishes") {
  DriverSkill club; club.line = 1.5f; club.confidence = 0.8f; club.braking = 0.7f; club.wander = 1.f; club.limitRead = 0.08f; club.brakeJudge = 0.1f; club.seed = 7;
  const DriverLap pro = driverLap("i4_na", 2), am = driverLap("i4_na", 2, club);
  CHECK(am.time > 0.f);
  CHECK(am.time > pro.time + 2.f);
  CHECK(am.offs == 0);
}

TEST_CASE("driver_log_one" * doctest::skip()) { driverLap(std::getenv("ES_DRIVER_CAR") ? std::getenv("ES_DRIVER_CAR") : "vtwin", std::getenv("ES_DRIVER_LAYOUT") ? std::atoi(std::getenv("ES_DRIVER_LAYOUT")) : 2); }

TEST_CASE("a_driver_on_the_keys_laps_a_little_slower_than_with_exact_inputs") {
  DriverSkill keys; keys.keys = true;
  const DriverLap exact = driverLap("i4_na", 2), onKeys = driverLap("i4_na", 2, keys);
  CHECK(onKeys.time > 0.f);
  CHECK(onKeys.offs == 0);
  CHECK(onKeys.time > exact.time);
  CHECK(onKeys.time < exact.time * 1.06f);
}

TEST_CASE("driver_log_keys" * doctest::skip()) {
  DriverSkill k; k.keys = true;
  if (std::getenv("ES_DRIVER_PRO")) { k = personality(FieldLevel::Pro, uint32_t(std::atoi(std::getenv("ES_DRIVER_PRO")))); }
  driverLap(std::getenv("ES_DRIVER_CAR") ? std::getenv("ES_DRIVER_CAR") : "formula_v10", std::getenv("ES_DRIVER_LAYOUT") ? std::atoi(std::getenv("ES_DRIVER_LAYOUT")) : 2, k);
}


// Owner, 2026-12-19: stock, track and rally setups for each car. Each should be
// the quicker where it belongs: rally on the gravel stage, track on a circuit.
TEST_CASE("each_setup_is_quicker_where_it_belongs") {
  auto lap = [](int layout, Setup su) {
    setenv("ES_DRIVER_SETUP", std::to_string(int(su)).c_str(), 1);
    const DriverLap r = driverLap("v12", layout);
    unsetenv("ES_DRIVER_SETUP");
    return r.time;
  };
  const float stageStock = lap(4, Setup::Stock), stageRally = lap(4, Setup::Rally);
  const float clubStock = lap(2, Setup::Stock), clubTrack = lap(2, Setup::Track);
  MESSAGE("stage: stock " << stageStock << " s, rally " << stageRally << " s; club: stock " << clubStock << " s, track " << clubTrack << " s");
  CHECK(stageRally > 0.f);
  CHECK(stageRally < stageStock);
  CHECK(clubTrack > 0.f);
  CHECK(clubTrack < clubStock);
}

// The racing line bends least, not goes shortest (the owner, 2026-12-23, of drivers who kept to the inside of
// every corner: "is that a bug?" It was). The other lines are for drivers short of it (DriverSkill::line).
TEST_CASE("the_racing_line_enters_wide_cuts_the_apex_and_leaves_wide") {
  const Track t = Track::layout(0);
  const RacingLine race(t, 1.f), apex(t, 1.f, 1.f), middle(t, 1.f, 0.f);
  auto bend = [&](const RacingLine& l, float s) {  // the path's curvature over 20 m
    auto at = [&](float u) { const float h = t.heading(u); return t.centre(u) + V3{-std::sin(h), std::cos(h), 0} * l.lateral(u); };
    const V3 a = at(s - 10.f), b = at(s), c = at(s + 10.f), d = a + c - b * 2.f;
    return std::hypot(d.x, d.y) / 100.f;
  };
  float sum[3] = {}, tight[3] = {};
  for (float s = 0; s < t.length(); s += 5.f) {
    const RacingLine* l[3] = {&middle, &apex, &race};
    for (int i = 0; i < 3; ++i) { const float k = bend(*l[i], s); sum[i] += k * k; tight[i] = std::fmax(tight[i], k); }
    CHECK(std::fabs(race.lateral(s)) <= t.tarmacHalf() - 1.f + 1e-3f);
    CHECK(middle.lateral(s) == 0.f);
  }
  CHECK(sum[1] < sum[0]);
  CHECK(sum[2] < sum[1]);
  // each proper corner: nearer the inside in its middle than 40 m before and after
  int corners = 0, cut = 0;
  for (float s = 0; s < t.length(); s += 5.f) {
    auto k = [&](float u) { return std::remainder(t.heading(u + 5.f) - t.heading(u - 5.f), 6.2831853f) / 10.f; };
    if (std::fabs(k(s)) < 1.f / 120.f) continue;
    const float from = s, side = k(s) > 0 ? 1.f : -1.f;
    while (s < t.length() && k(s) * side > 1.f / 120.f) s += 5.f;
    if (s - from < 20.f) continue;
    ++corners;
    float in = -1e9f;
    for (float u = from; u <= s; u += 5.f) in = std::fmax(in, side * race.lateral(u));
    cut += in > 2.f && in > side * race.lateral(from - 40.f) + 1.f && in > side * race.lateral(s + 40.f) + 1.f;
    for (float u = from; u <= s; u += 5.f) CHECK(side * apex.lateral(u) > -1e-3f);  // never on the outside
  }
  MESSAGE(corners << " corners, " << cut << " cut from wide to wide");
  CHECK(corners >= 4);
  CHECK(cut >= corners - 1);
}

// On the speedway the turns are all but flat out and the shorter way round wins: sweeping across it as
// on a road circuit cost the flat four 4 s a lap.
TEST_CASE("on_the_speedway_the_line_keeps_low_and_quick") {
  const DriverLap r = driverLap("v12", 5);
  MESSAGE("v12, speedway: " << r.time << " s");
  CHECK(r.offs == 0);
  CHECK(r.time > 0.f);
  CHECK(r.time < 54.f);  // (57 on the least-bend line)
}

// Owner, 2026-12-23: on the speedway too the pro takes the best line, and the less experienced simpler ones. A turn
// good for 90 m/s must not be swerved into (the amateur's line) nor its banking braked for as a crest (the middle).
TEST_CASE("simpler_lines_on_the_speedway_are_slower_but_smooth") {
  const Track t = Track::layout(5);
  float turn = 0.f, sharp[3] = {}, apart = 0.f;
  const RacingLine lines[3] = {RacingLine(t, 1.3f, 0.f), RacingLine(t, 1.3f, 1.f), RacingLine(t, 1.3f, 2.f)};
  auto at = [&](const RacingLine& l, float s) { const float h = t.heading(s); return t.centre(s) + V3{-std::sin(h), std::cos(h), 0} * l.lateral(s); };
  for (float s = 0; s < t.length(); s += 4.f)
    for (int k = 0; k < 3; ++k) {
      const V3 a = at(lines[k], s - 12.f), b = at(lines[k], s), c = at(lines[k], s + 12.f);
      sharp[k] = std::max(sharp[k], std::fabs(std::remainder(std::atan2(c.y - b.y, c.x - b.x) - std::atan2(b.y - a.y, b.x - a.x), 6.2831853f)) / 12.f);
      apart = std::max(apart, std::fabs(lines[0].lateral(s) - lines[2].lateral(s)));
      turn = std::max(turn, std::fabs(std::remainder(t.heading(s + 6.f) - t.heading(s - 6.f), 6.2831853f)) / 12.f);
    }
  MESSAGE("tightest radius: the road " << 1 / turn << " m, middle " << 1 / sharp[0] << ", to the apex " << 1 / sharp[1] << ", racing line " << 1 / sharp[2]);
  CHECK(apart > 3.f);
  for (float k : sharp) CHECK(k < 1.25f * turn);
  DriverSkill mid; mid.line = 0.f;
  const es::CarConfig cfg = presetConfig("v12");
  RaceCar car(raceSpecFor("v12"), cfg.engine, cfg.car, t);
  const Driver d(t, lines[0], car, mid);
  float least = 1e9f;
  for (float s = 0; s < t.length(); s += 4.f) least = std::min(least, d.targetSpeed(s));
  MESSAGE("least planned speed along the middle " << least << " m/s");
  CHECK(least > 60.f);
}

// A tall, heavy pickup corners on 0.84 of its tyres' nominal friction, the others on 0.93 or more; its driver believed all of it, and
// ran into the Harbour's outer walls at the same corners every lap.
TEST_CASE("a driver knows how much of the tyres' grip the car can use") {
  using namespace race;
  const Track t = Track::layout(3);
  const std::string pickup = "v8_crossplane_tube_headers";
  CHECK(Driver::ownGrip(withSetup(raceSpecFor(pickup), aiSetupFor(t), t.cover())) < 0.95f);
  for (const char* other : {"i4_na", "i6", "v12", "v8_flatplane", "single", "formula_v10"})
    CHECK(Driver::ownGrip(withSetup(raceSpecFor(other), aiSetupFor(t), t.cover())) > 0.985f);
  const RacingLine line = driverLine(t, raceSpecFor(pickup), {});
  const es::CarConfig cfg = presetConfig(pickup);
  RaceCar car(withSetup(raceSpecFor(pickup), aiSetupFor(t), t.cover()), cfg.engine, cfg.car, t);
  car.reset(t.startPos(), t.startHeading());
  Driver d(t, line, car, {});
  for (int k = 0; k < 70000; ++k) car.step(d.drive(car, 1e-3f), 1e-3f);
  CHECK(car.blow().count == 0);  // (it struck three walls in this time)
  CHECK(t.query(car.pos().x, car.pos().y).s > 1700.f);
}
