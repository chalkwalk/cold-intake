#include <string>
#include <vector>
#include <map>
#include <set>
#include <filesystem>
#include <doctest/doctest.h>
#include <future>
#include "CarModel.h"
#include "CarStyle.h"
#include "vehicle/Contact.h"
#include "Field.h"
#include "TrackWater.h"
#include "es/PresetIO.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <cstdlib>

using namespace race;

namespace {
es::CarConfig cfgOf(const std::string& stem) {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}
}  // namespace

// (the owner, 2026-12-28: bumpers were seen to pass through each other. The rectangle was centred on the centre of gravity,
// which left 0.3 m of a rally car's tail and 0.8 m of a single-seater's nose outside it)
TEST_CASE("cars_touch_where_their_bumpers_and_sides_are_drawn") {
  const Track t = Track::flat();
  static const std::set<std::string> apart = {"tyre", "rim", "disc", "caliper", "upright", "arm_lower", "arm_upper", "spring", "damper", "wheel_steer", "mirrors"};
  for (const char* p : {"v6_60", "v8_flatplane", "i4_na", "formula_v10", "v8_crossplane_tube_headers", "ev_dual_motor", "vtwin", "i6_pushrod", "v12", "v8_crossplane", "flat4_turbo_unequal", "i6"}) {
    CAPTURE(p);
    const CarStyle st = carStyleFor(p);
    std::map<std::string, CarPart> parts;
    REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + st.model, parts));
    float nose = 0, tail = 0, side = 0;
    for (const auto& [n, c] : parts)
      if (!apart.count(n)) { nose = std::max(nose, c.maxX); tail = std::max(tail, -c.minX); side = std::max({side, c.maxY, -c.minY}); }
    const RaceCarSpec spec = raceSpecFor(p);
    if (spec.openWheels) side = 0.5f * spec.trackF + 0.165f;
    const es::CarConfig cfg = cfgOf(p);
    RaceCar a(spec, cfg.engine, cfg.car, t), b(spec, cfg.engine, cfg.car, t);
    a.reset({0, 0, 0}, 0);
    const auto touch = [&](float x, float y) { b.reset({x, y, 0}, 0); return carContact(a, b); };
    CHECK(touch(nose + tail - 0.05f, 0) > 0.f);   // bumpers 5 cm into each other
    CHECK(touch(nose + tail + 0.03f, 0) == 0.f);  // and 3 cm apart
    CHECK(touch(-(nose + tail - 0.05f), 0) > 0.f);
    CHECK(touch(0, 2 * side - 0.05f) > 0.f);
    CHECK(touch(0, 2 * side + 0.03f) == 0.f);
    // its nose and tail each where they are drawn, against the other car turned about
    b.reset({2 * (nose + spec.wheelbase * (0.5f - spec.frontWeight)) - 0.05f, 0, 0}, 3.14159265f);
    CHECK(carContact(a, b) > 0.f);
    b.reset({2 * (nose + spec.wheelbase * (0.5f - spec.frontWeight)) + 0.03f, 0, 0}, 3.14159265f);
    CHECK(carContact(a, b) == 0.f);
  }
}

TEST_CASE("cars_in_contact_push_apart") {
  const Track t = Track::flat();
  const es::CarConfig cfg = cfgOf("i4_na");
  RaceCar a(raceSpecFor("i4_na"), cfg.engine, cfg.car, t), b(raceSpecFor("i4_na"), cfg.engine, cfg.car, t);
  a.reset({0, 0, 0}, 0);
  b.reset({0, 1.6f, 0}, 0);  // 0.2 m overlapping side by side
  a.setVelocity({20, 2, 0});  // a drifting into b
  b.setVelocity({20, 0, 0});
  float deepest = 0, bSide = 0;
  RaceInput in; in.gear = 0;
  for (int i = 0; i < 1000; ++i) {
    deepest = std::fmax(deepest, carContact(a, b));
    a.step(in, 1e-3f); b.step(in, 1e-3f);
    bSide = std::fmax(bSide, b.vel().y);
  }
  CHECK(b.pos().y - a.pos().y > 1.8f);         // apart (the bodies are 1.8 m wide)
  CHECK(bSide > 0.5f);                          // b was pushed sideways (its tyres then hold it)
  CHECK(a.vel().y < 1.f);                      // a was stopped drifting
  CHECK(deepest < 0.4f);
}

TEST_CASE("a_field_races_two_laps_without_wrecking") {
  const Track t = Track::layout(2);
  const std::string stem = "i4_na";
  const es::CarConfig cfg = cfgOf(stem);
  for (int level = 0; level < kFieldLevels; ++level) {
    Field f(t);
    f.setup(5, FieldLevel(level), cfg, stem, 11u + uint32_t(level), 5, 0);
    // the "player": a club driver from the back
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, t);
    V3 p; float h;
    Field::gridSlot(t, 5, p, h);
    me.reset(p, h);
    const RacingLine line(t, driverLineMargin(me.spec()));
    Driver d(t, line, me, personality(FieldLevel::Club, 99));
    float myS = t.query(p.x, p.y).s, myProg = myS - t.length(), clock = 0;
    const float dt = 1e-3f;
    int worstPlace = 0, flips = 0;
    float firstFinish = -1;
    while (clock < 300.f) {
      const bool held = clock < 3.f;
      f.step(dt, held, me, 101325.f);
      if (int(clock * 1000.f + 0.5f) % 5 == 0) {  // (it sees the others, as they see it: blind, it pushed one off)
        std::vector<SeenCar> seen;
        for (const Racer& r : f.racers()) {
          const TrackHit q = t.query(r.car->pos().x, r.car->pos().y);
          float ds = q.s - myS;
          if (ds > 0.5f * t.length()) ds -= t.length();
          if (ds < -0.5f * t.length()) ds += t.length();
          seen.push_back({ds, q.lateral, r.car->speedMs()});
        }
        d.setTraffic(seen);
      }
      RaceInput in = d.drive(me, dt);
      if (held) { in.brake = 1; in.throttle = 0; in.gear = 1; }
      me.step(in, dt);
      clock += dt;
      f.track(clock, 2);
      myProg += Field::advance(t, me.pos(), myS);
      worstPlace = std::max(worstPlace, f.place(myProg));
      for (const Racer& r : f.racers()) if (r.car->rot().toMat3().col(2).z < 0.3f) ++flips;
      bool all = myProg >= 2 * t.length();
      for (const Racer& r : f.racers()) {
        all = all && r.finishTime > 0.f;
        if (r.finishTime > 0.f && firstFinish < 0.f) firstFinish = r.finishTime;
      }
      if (all) break;
    }
    int finished = 0;
    for (const Racer& r : f.racers()) finished += r.finishTime > 0.f;
    std::printf("field %s: %d of 5 finished, first in %.1f s, player %s (place %d)\n", fieldLevelName(level), finished,
                firstFinish, myProg >= 2 * t.length() ? "finished" : "not finished", f.place(myProg));
    CHECK(finished == 5);
    CHECK(flips == 0);
    CHECK(myProg >= 2 * t.length());
  }
}

TEST_CASE("a_handicap_race_brings_mixed_cars_home_together") {
  const Track t = Track::layout(2);
  const int laps = 2;
  std::vector<Entrant> field;
  std::vector<std::future<ReferenceLap>> laps4;  // (independent of one another: at the same time)
  for (const char* stem : {"formula_v10", "v12", "flat4_turbo_unequal", "i4_na"})
    laps4.push_back(std::async(std::launch::async, [&t, stem] { return referenceLap(t, cfgOf(stem), stem); }));
  size_t lapAt = 0;
  for (const char* stem : {"formula_v10", "v12", "flat4_turbo_unequal"}) {
    Entrant e{stem, cfgOf(stem), 0};
    const ReferenceLap r = laps4[lapAt++].get();
    REQUIRE(r.flying > 0.f);
    e.referenceRace = r.standing + (laps - 1) * r.flying;
    std::printf("reference %-20s standing %.1f s, flying %.1f s\n", stem, r.standing, r.flying);
    field.push_back(e);
  }
  Entrant me{"i4_na", cfgOf("i4_na"), 0};
  {
    const ReferenceLap r = laps4[lapAt++].get();
    me.referenceRace = r.standing + (laps - 1) * r.flying;
    std::printf("reference %-20s standing %.1f s, flying %.1f s\n", "i4_na", r.standing, r.flying);
  }
  Field f(t);
  V3 p; float h;
  const float myRelease = f.setupHandicap(field, me, FieldLevel::Pro, 3u, 0, p, h);
  RaceCar car(raceSpecFor("i4_na"), me.cfg.engine, me.cfg.car, t);
  car.reset(p, h);
  const RacingLine line(t, driverLineMargin(car.spec()));
  Driver d(t, line, car, personality(FieldLevel::Pro, 5));
  float myS = t.query(p.x, p.y).s, myProg = myS - t.length(), clock = 0, myFinish = -1;
  int passes = 0;
  std::vector<float> lastProg;
  for (const Racer& r : f.racers()) std::printf("  %-20s releases at %.1f s%s\n", r.preset.c_str(), r.releaseAt, r.fromPits ? " (pits)" : "");
  std::printf("  player i4_na releases at %.1f s\n", myRelease);
  CHECK(myRelease == doctest::Approx(0.f));  // the slowest: on pole
  const float dt = 1e-3f;
  while (clock < 400.f) {
    f.step(dt, false, car, 101325.f);
    RaceInput in = d.drive(car, dt);
    if (clock < myRelease) { in.brake = 1; in.throttle = 0; }
    car.step(in, dt);
    clock += dt;
    f.track(clock, laps);
    if (std::getenv("ES_FIELD_LOG") && int(clock * 1000) % 2000 == 0)
      for (const Racer& r : f.racers())
        if (r.preset == (std::getenv("ES_FIELD_CAR") ? std::getenv("ES_FIELD_CAR") : "formula_v10")) {
          const TrackHit q = t.query(r.car->pos().x, r.car->pos().y);
          std::printf("    t %.0f F1 s %.0f lat %.1f v %.1f gear %d off %.1f prog %.0f\n", clock, q.s, q.lateral, r.car->speedMs(), r.car->gear(), r.driver->offset(), r.progress);
        }
    myProg += Field::advance(t, car.pos(), myS);
    if (myFinish < 0.f && myProg >= laps * t.length()) myFinish = clock;
    // passes: one car's progress crossing another's while within 30 m (only
    // after both are under way)
    {
      std::vector<float> pr{myProg};
      std::vector<float> rel{myRelease};
      for (const Racer& r : f.racers()) { pr.push_back(r.progress); rel.push_back(r.releaseAt); }
      if (lastProg.size() == pr.size())
        for (size_t a2 = 0; a2 < pr.size(); ++a2)
          for (size_t b2 = 0; b2 < pr.size(); ++b2)
            if (a2 != b2 && clock > rel[a2] + 1.f && clock > rel[b2] + 1.f && lastProg[a2] < lastProg[b2] && pr[a2] >= pr[b2] &&
                std::fabs(pr[a2] - pr[b2]) < 30.f) ++passes;
      lastProg = pr;
    }
    bool all = myFinish > 0.f;
    for (const Racer& r : f.racers()) all = all && r.finishTime > 0.f;
    if (all) break;
  }
  float first = myFinish, last = myFinish;
  for (const Racer& r : f.racers()) {
    std::printf("  %-20s finished at %.1f s (damage %.2f: %d dents, aero %.2f/%.2f, power %.2f%s)\n", r.preset.c_str(), r.finishTime,
                r.car->damage().severity(), r.car->damage().dentCount(), r.car->damage().frontAero(), r.car->damage().rearAero(),
                r.car->damage().power(), r.retired ? ", retired" : "");
    CHECK(r.finishTime > 0.f);
    first = std::fmin(first, r.finishTime); last = std::fmax(last, r.finishTime);
  }
  std::printf("  player finished at %.1f s; spread %.1f s; %d passes\n", myFinish, last - first, passes);
  CHECK(myFinish > 0.f);
  // home together, give or take traffic, skill and spins (the open-wheel car
  // on the keys spins now and then: 23 s apart on 2026-12-19)
  CHECK(last - first < 30.f);
}

TEST_CASE("a_faster_car_gets_by_a_slower_one") {
  // the open-wheel car 30 m behind the i4 hatch, both pro drivers; within a lap
  // and a half the faster one should be ahead, without the two touching hard
  const Track t = Track::layout(0);
  std::vector<Entrant> field{{"i4_na", cfgOf("i4_na"), 200.f}, {"formula_v10", cfgOf("formula_v10"), 200.f}};
  Field f(t);
  f.setup(0, FieldLevel::Pro, cfgOf("i4_na"), "i4_na", 1u, 99, 0);  // (an empty field; the two below)
  struct Car { std::string stem; std::unique_ptr<RaceCar> car; std::unique_ptr<RacingLine> line; std::unique_ptr<Driver> d; float s, prog; };
  std::vector<Car> cars;
  const float s0[2] = {200.f, 170.f};
  for (int i = 0; i < 2; ++i) {
    Car c;
    c.stem = field[size_t(i)].preset;
    const es::CarConfig& cfg = field[size_t(i)].cfg;
    c.car = std::make_unique<RaceCar>(raceSpecFor(c.stem), cfg.engine, cfg.car, t, cfg.turbo);
    c.car->reset(t.centre(s0[i]), t.heading(s0[i]));
    c.car->setVelocity(V3{std::cos(t.heading(s0[i])), std::sin(t.heading(s0[i])), 0} * 30.f);
    c.line = std::make_unique<RacingLine>(t, driverLineMargin(c.car->spec()));
    DriverSkill sk = personality(FieldLevel::Pro, 11u + uint32_t(i));
    c.d = std::make_unique<Driver>(t, *c.line, *c.car, sk);
    c.s = s0[i];
    c.prog = s0[i];
    cars.push_back(std::move(c));
  }
  const float dt = 1e-3f;
  float clock = 0, deepest = 0, passedAt = -1;
  int step = 0;
  while (clock < 150.f) {
    if (step++ % 5 == 0)
      for (int i = 0; i < 2; ++i) {
        const Car& o = cars[size_t(1 - i)];
        const TrackHit me = t.query(cars[size_t(i)].car->pos().x, cars[size_t(i)].car->pos().y);
        const TrackHit q = t.query(o.car->pos().x, o.car->pos().y);
        float ds = q.s - me.s;
        if (ds > 0.5f * t.length()) ds -= t.length();
        if (ds < -0.5f * t.length()) ds += t.length();
        cars[size_t(i)].d->setTraffic({{ds, q.lateral, o.car->speedMs()}});
      }
    deepest = std::fmax(deepest, carContact(*cars[0].car, *cars[1].car));
    for (auto& c : cars) c.car->step(c.d->drive(*c.car, dt), dt);
    for (auto& c : cars) c.prog += Field::advance(t, c.car->pos(), c.s);
    clock += dt;
    if (passedAt < 0.f && cars[1].prog > cars[0].prog + 10.f) passedAt = clock;
    if (passedAt > 0.f && clock > passedAt + 5.f) break;
  }
  std::printf("pass: the open-wheel car by at %.1f s, deepest contact %.2f m\n", passedAt, deepest);
  CHECK(passedAt > 0.f);
  CHECK(passedAt < 60.f);
  CHECK(deepest < 0.15f);
}

// (the owner, 2026-12-22: novice, club and pro drivers seemed alike. They were: a pro's later braking
// sent them wide of the last corner, and across the grass, on most laps)
TEST_CASE("each_level_is_quicker_than_the_one_below_it") {
  const Track t = Track::layout(0);
  const std::string stem = "flat4_turbo_unequal";
  const es::CarConfig cfg = cfgOf(stem);
  const RaceCarSpec spec = withSetup(raceSpecFor(stem), aiSetupFor(t), t.cover());
  auto flying = [&](int level, uint32_t seed) {
    const DriverSkill skill = personality(FieldLevel(level), seed);
    const RacingLine line = driverLine(t, spec, skill);
    RaceCar car(spec, cfg.engine, cfg.car, t, cfg.turbo);
    car.setManifoldVolume(cfg.intake.plenumVolume);
    V3 p; float h;
    Field::gridSlot(t, 0, p, h);
    car.reset(p, h);
    Driver d(t, line, car, skill);
    BoostLag boost;
    float lastS = t.query(p.x, p.y).s, prog = lastS - t.length(), clock = 0, began = -1;
    while (clock < 400.f) {
      const RaceInput in = d.drive(car, 1e-3f);
      car.step(in, 1e-3f, boost.step(cfg.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), 1e-3f));
      clock += 1e-3f;
      prog += Field::advance(t, car.pos(), lastS);
      if (began < 0.f && prog >= t.length()) began = clock;
      if (prog >= 2.f * t.length()) return clock - began;
    }
    return 999.f;
  };
  float mean[kFieldLevels], worst[kFieldLevels], spread[kFieldLevels];
  for (int level = 0; level < kFieldLevels; ++level) {
    std::future<float> laps[4];
    for (uint32_t k = 0; k < 4; ++k) laps[k] = std::async(std::launch::async, flying, level, 2390u + k);
    mean[level] = worst[level] = 0.f;
    float best = 1e9f;
    for (auto& l : laps) { const float x = l.get(); mean[level] += 0.25f * x; worst[level] = std::fmax(worst[level], x); best = std::fmin(best, x); }
    spread[level] = worst[level] - best;
  }
  MESSAGE("flying laps, Grand Prix, flat four turbo: novice " << mean[0] << " s, amateur " << mean[1] << ", club " << mean[2] << ", pro " << mean[3]);
  CHECK(mean[0] > 1.06f * mean[1]);
  CHECK(mean[1] > 1.025f * mean[2]);
  CHECK(mean[2] > 1.015f * mean[3]);
  CHECK(worst[3] < mean[2]);  // a pro does not throw a lap away
  // the owner, 2026-12-23: pros "are all much closer to ideal", novices vary a lot
  CHECK(spread[3] < 1.5f);
  CHECK(spread[0] > 2.f * spread[3]);
}

// (the owner, 2026-12-22: a race of five against one of each, "so (hopefully) 4th place is achievable, 3rd is harder")
TEST_CASE("one_driver_of_each_level_finishes_in_order") {
  const Track t = Track::layout(0);
  const std::string stem = "flat4_turbo_unequal";
  const es::CarConfig cfg = cfgOf(stem);
  auto race = [&](uint32_t seed) {
    Field f(t);
    f.setup(mixedLevels(), cfg, stem, seed, 4, 0);
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, t, cfg.turbo);  // (parked out of the way)
    const float h = t.heading(400.f);
    me.reset(t.centre(400.f) + V3{-std::sin(h), std::cos(h), 0} * (t.barrier() - 3.f), h);
    RaceInput stay; stay.brake = 1; stay.handbrake = 1;
    std::vector<float> home(4, -1.f);
    for (float clock = 0; clock < 460.f; clock += 1e-3f) {
      f.step(1e-3f, false, me, 101325.f);
      me.step(stay, 1e-3f);
      f.track(clock, 3);
      bool all = true;
      for (const Racer& r : f.racers()) all = all && r.finishTime > 0.f;
      if (all) break;
    }
    for (size_t i = 0; i < 4; ++i) home[i] = f.racers()[i].finishTime;
    return home;
  };
  std::future<std::vector<float>> runs[3];
  for (uint32_t k = 0; k < 3; ++k) runs[k] = std::async(std::launch::async, race, 21u + k);
  for (auto& run : runs) {
    const std::vector<float> home = run.get();
    MESSAGE("3 laps: pro " << home[0] << " s, club " << home[1] << ", amateur " << home[2] << ", novice " << home[3]);
    for (float x : home) CHECK(x > 0.f);
    CHECK(home[0] < home[1]);
    CHECK(home[1] < home[2]);
    CHECK(home[2] < home[3]);
  }
}

// (the owner, 2026-12-23: the grid turned round, "since the best drivers would try to get through")
TEST_CASE("on_a_reversed_grid_the_quick_drivers_come_through") {
  const std::string stem = "flat4_turbo_unequal";
  const es::CarConfig cfg = cfgOf(stem);
  struct Out { std::vector<float> home; std::vector<int> lap1; int passes = 0; bool sound = true; };
  auto race = [&](int layout, uint32_t seed) {
    const Track t = Track::layout(layout);
    Field f(t);
    f.setup(mixedLevels(MixedGrid::SlowFirst), cfg, stem, seed, 4, 0);
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, t, cfg.turbo);  // (parked out of the way)
    const float h = t.heading(400.f);
    me.reset(t.centre(400.f) + V3{-std::sin(h), std::cos(h), 0} * (t.barrier() - 3.f), h);
    RaceInput stay; stay.brake = 1; stay.handbrake = 1;
    Out o;
    std::vector<int> before;
    for (float clock = 0; clock < 460.f; clock += 1e-3f) {
      f.step(1e-3f, false, me, 101325.f);
      me.step(stay, 1e-3f);
      f.track(clock, 3);
      std::vector<int> now;
      bool all = true, lap = true;
      for (const Racer& r : f.racers()) {
        all = all && (r.finishTime > 0.f || r.retired);
        lap = lap && r.progress > t.length();
        now.push_back(int(std::count_if(f.racers().begin(), f.racers().end(), [&](const Racer& x) { return x.progress > r.progress; })));
        o.sound = o.sound && !r.retired;
      }
      if (lap && o.lap1.empty()) o.lap1 = now;
      if (!before.empty()) for (size_t i = 0; i < 4; ++i) o.passes += now[i] < before[i];
      before = now;
      if (all) break;
    }
    for (const Racer& r : f.racers()) o.home.push_back(r.finishTime);
    return o;
  };
  std::future<Out> runs[4];
  for (int k = 0; k < 4; ++k) runs[k] = std::async(std::launch::async, race, k % 2 ? 2 : 0, 31u + uint32_t(k));
  for (int k = 0; k < 4; ++k) {
    const Out o = runs[k].get();
    CAPTURE(k);
    REQUIRE(o.lap1.size() == 4);
    MESSAGE(std::string(k % 2 ? "Club" : "Grand Prix") << ": novice " << o.home[0] << " s, amateur " << o.home[1] << ", club " << o.home[2] << ", pro " << o.home[3] << "; " << o.passes
            << " passes; places after a lap " << o.lap1[0] + 1 << o.lap1[1] + 1 << o.lap1[2] + 1 << o.lap1[3] + 1);
    CHECK(o.sound);
    for (float x : o.home) CHECK(x > 0.f);
    CHECK(o.home[3] < o.home[0]);  // the pro from the back is ahead of the novice from pole
    CHECK(o.home[3] < o.home[1]);
    CHECK(o.passes >= 4);
  }
}

// (the owner, 2026-12-23: two novices, two amateurs, two club drivers, a pro, then the player: five laps)
TEST_CASE("seven_on_a_reversed_grid_get_through_and_all_come_home") {
  const std::string stem = "flat4_turbo_unequal";
  const es::CarConfig cfg = cfgOf(stem);
  struct Out { std::vector<float> home; bool sound = true; };
  auto race = [&](int layout, uint32_t seed) {
    const Track t = Track::layout(layout);
    Field f(t);
    f.setup(mixedLevels(MixedGrid::Traffic), cfg, stem, seed, 7, 0);
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, t, cfg.turbo);  // (parked out of the way)
    const float h = t.heading(400.f);
    me.reset(t.centre(400.f) + V3{-std::sin(h), std::cos(h), 0} * (t.barrier() - 3.f), h);
    RaceInput stay; stay.brake = 1; stay.handbrake = 1;
    Out o;
    for (float clock = 0; clock < 700.f; clock += 1e-3f) {
      f.step(1e-3f, false, me, 101325.f);
      me.step(stay, 1e-3f);
      f.track(clock, 5);
      if (std::all_of(f.racers().begin(), f.racers().end(), [](const Racer& r) { return r.finishTime > 0.f || r.retired; })) break;
    }
    for (const Racer& r : f.racers()) { o.home.push_back(r.finishTime); o.sound = o.sound && !r.retired; }
    return o;
  };
  std::future<Out> runs[2];
  for (int k = 0; k < 2; ++k) runs[k] = std::async(std::launch::async, race, k ? 2 : 0, 41u + uint32_t(k));
  for (int k = 0; k < 2; ++k) {
    const Out o = runs[k].get();
    CAPTURE(k);
    REQUIRE(o.home.size() == 7);
    MESSAGE("5 laps: novices " << o.home[0] << " and " << o.home[1] << " s, amateurs " << o.home[2] << ", " << o.home[3] << ", club " << o.home[4] << ", " << o.home[5] << ", pro " << o.home[6]);
    CHECK(o.sound);
    for (float x : o.home) CHECK(x > 0.f);
    for (int i = 0; i < 4; ++i) CHECK(o.home[6] < o.home[size_t(i)]);  // the pro, from the back, beats novices and amateurs
  }
}

// A lap of the Club circuit by seven single-seaters, twelve times over. They used to break each other: too close for cars that brake at 4 g, and
// no room between bare wheels. One race is no judge, since it turns on how a compiler rounds. Of these 84 the drivers before 2026-12-29
// hurt 17, today's none; over 48 such races on four circuits (docs/COMPLETED.md) it was 14 % and 2 %.
// And quick ones coming through slow ones, and a field in the rain on slicks: the queue swung between throttle and brakes until its tail was hit
TEST_CASE("single_seaters_race_without_breaking_each_other") {
  const std::string stem = "formula_v10";
  const es::CarConfig cfg = cfgOf(stem);
  enum Kind { Dry, Mixed, Rain };
  auto race = [&](int layout, FieldLevel level, uint32_t seed, Kind kind) {
    const Track t = Track::layout(layout);
    Field f(t);
    if (kind == Mixed) f.setup(mixedLevels(MixedGrid::Traffic), cfg, stem, seed, 7, 0);
    else f.setup(7, level, cfg, stem, seed, 7, 0);
    const float mm = 6.f;  // (of rain an hour)
    TrackWater water(t);
    water.reset(kind == Rain ? 1.f : 0.f, mm);
    float wet = 0.f;
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, t, cfg.turbo);
    me.reset(t.centre(400.f) + V3{20000.f, 20000.f, 0}, 0.f);  // (nobody there: a contact is judged from above, whatever the height)
    int tick = 0;
    for (float clock = 0; clock < 150.f; clock += 1e-3f) {
      if (kind == Rain && tick++ % 16 == 0) {
        float sum = 0;
        water.step(0.016f, mm);
        f.applySurface([&](RaceCar& c) {
          c.setRain(mm); c.setSoak(1.f);
          for (int i = 0; i < 4; ++i) {
            const TrackHit q = t.query(c.wheel(i).contact.x, c.wheel(i).contact.y);
            c.setWheelWetness(i, water.wetness(q.s, q.lateral));
            if (c.wheel(i).grounded) water.tyre(q.s, q.lateral, std::fabs(c.speedMs()), 0.016f);
            sum += c.wheelWetness(i);
          }
        }, wetGrip(t.roadSurface(), wet, 30.f, me.spec().slicks));
        wet = std::round(sum / float(4 * f.racers().size()) * 20.f) / 20.f;
      }
      f.step(1e-3f, clock < 3.f, me, 101325.f);
      f.track(clock, 1);
      if (std::all_of(f.racers().begin(), f.racers().end(), [](const Racer& r) { return r.finishTime > 0.f || r.retired; })) break;
    }
    int hurt = 0;  // (home is not enough: they limped home with a wing or a wheel gone)
    for (const Racer& r : f.racers()) hurt += r.finishTime <= 0.f || r.retired || r.car->damage().severity() > 0.3f;
    return hurt;
  };
  auto many = [&](const std::string& what, std::vector<std::future<int>> runs) {
    int hurt = 0;
    for (auto& r : runs) hurt += r.get();
    MESSAGE(what << ": " << hurt << " of " << 7 * runs.size() << " hurt");
    return hurt;
  };
  std::vector<std::future<int>> dry, mixed, rain;
  for (FieldLevel level : {FieldLevel::Amateur, FieldLevel::Pro})
    for (uint32_t seed = 21; seed <= 26; ++seed) dry.push_back(std::async(std::launch::async, race, 2, level, seed, Dry));
  CHECK(many("equal, dry", std::move(dry)) <= 7);
  for (int layout : {1, 2, 3}) for (uint32_t seed = 21; seed <= 23; ++seed) mixed.push_back(std::async(std::launch::async, race, layout, FieldLevel::Pro, seed, Mixed));
  CHECK(many("mixed", std::move(mixed)) <= 14);
  for (int layout : {1, 2, 3}) for (uint32_t seed = 21; seed <= 23; ++seed) rain.push_back(std::async(std::launch::async, race, layout, FieldLevel::Pro, seed, Rain));
  CHECK(many("rain, on slicks", std::move(rain)) <= 16);
}

// the gap they keep is the one they mean to: their nature's, and less with the race running out
TEST_CASE("a_bold_single_seater_follows_closer_than_a_timid_one") {
  const std::string stem = "formula_v10";
  const es::CarConfig cfg = cfgOf(stem);
  const Track t = Track::layout(2);
  auto gap = [&](float aggression, float raceDone) {  // (mean time behind a car as quick, s)
    std::vector<std::unique_ptr<RaceCar>> cars;
    std::vector<std::unique_ptr<Driver>> drivers;
    const RacingLine line(t, driverLineMargin(raceSpecFor(stem)));
    for (int i = 0; i < 2; ++i) {
      const float s = 200.f - 25.f * float(i), h = t.heading(s);
      cars.push_back(std::make_unique<RaceCar>(raceSpecFor(stem), cfg.engine, cfg.car, t, cfg.turbo));
      cars[size_t(i)]->reset(t.centre(s), h);
      cars[size_t(i)]->setVelocity(V3{std::cos(h), std::sin(h), 0} * 30.f);
      DriverSkill k;
      if (i == 1) k.aggression = aggression;
      if (i == 0) k.confidence = 0.84f;  // (a little slower, so that the other comes up to it)
      drivers.push_back(std::make_unique<Driver>(t, line, *cars[size_t(i)], k));
    }
    drivers[1]->setStanding(2, 2, raceDone);
    float sum = 0; int n = 0;
    for (int step = 0; step < 60000; ++step) {
      const TrackHit a = t.query(cars[0]->pos().x, cars[0]->pos().y), b = t.query(cars[1]->pos().x, cars[1]->pos().y);
      const float ds = std::remainder(a.s - b.s, t.length());
      if (step % 5 == 0) drivers[1]->setTraffic({SeenCar{ds, a.lateral, cars[0]->speedMs(), 0.f, &cars[0]->spec(), cars[0]->peakPowerW()}});
      if (step > 10000 && ds > 5.f && ds < 60.f && std::fabs(a.lateral - b.lateral) < 1.5f) { sum += (ds - 5.f) / std::max(cars[1]->speedMs(), 5.f); ++n; }
      for (size_t i = 0; i < 2; ++i) cars[i]->step(drivers[i]->drive(*cars[i], 1e-3f), 1e-3f);
    }
    MESSAGE("aggression " << aggression << ", " << raceDone << " of the race done: " << sum / float(std::max(n, 1)) << " s behind, over " << n / 1000 << " s");
    return n > 2000 ? sum / float(n) : -1.f;
  };
  auto timid = std::async(std::launch::async, gap, 0.f, 0.f), bold = std::async(std::launch::async, gap, 0.8f, 0.f), late = std::async(std::launch::async, gap, 0.f, 1.f);
  const float a = timid.get(), b = bold.get(), c = late.get();
  CHECK(b > 0.f);
  CHECK(c > 0.f);
  CHECK(a > 1.15f * b);
  CHECK(a > 1.1f * c);
}

// Side by side (Air.h): the two sources it is drawn from
TEST_CASE("a_car_alongside_drags_the_one_ahead_and_shelters_behind_it") {
  auto stock = [](float ahead, float gap) { return 1.f + sideAir(ahead, gap) / 0.374f; };  // (their car's Cd)
  // Gan et al. 2020, fig. 19: 1.61, 1.50, 1.41 for the one half a car ahead; 0.85 for the one behind
  CHECK(stock(0.5f, 0.125f) == doctest::Approx(1.61f).epsilon(0.1));
  CHECK(stock(0.5f, 0.25f) == doctest::Approx(1.50f).epsilon(0.1));
  CHECK(stock(0.5f, 0.375f) == doctest::Approx(1.41f).epsilon(0.1));
  CHECK(stock(-0.5f, 0.25f) == doctest::Approx(0.85f).epsilon(0.15));
  // Uystepruyst & Krajnovic, fig. 10: a plain body gains 0.105 and 0.085 at 0.5 and 0.7 widths
  CHECK(sideAir(0.5f, 0.5f) == doctest::Approx(0.105f).epsilon(0.15));
  CHECK(sideAir(0.5f, 0.7f) == doctest::Approx(0.085f).epsilon(0.15));
  CHECK(sideAir(2.f, 0.2f) == 0.f);
  CHECK(sideAir(-2.5f, 0.2f) == 0.f);
}

TEST_CASE("whoever_is_not_leading_grows_urgent_as_the_race_runs_out") {
  const Track t = Track::layout(2);
  const es::CarConfig cfg = cfgOf("i4_na");
  RaceCar car(raceSpecFor("i4_na"), cfg.engine, cfg.car, t);
  const RacingLine line(t, driverLineMargin(car.spec()));
  Driver d(t, line, car);
  auto at = [&](int place, float share) { d.setStanding(place, 5, share); return d.urgency(); };
  CHECK(at(1, 1.f) == 0.f);
  CHECK(at(3, 0.f) == 0.f);
  CHECK(at(3, 0.9f) > 2.f * at(3, 0.4f));
  CHECK(at(5, 0.9f) > at(2, 0.9f));
  CHECK(at(5, 1.f) <= 1.f);
}

// Nobody tells them about tows, side drafts or lanes: they come of looking ahead (Racecraft.cpp)
TEST_CASE("pros_race_each_other_on_the_speedway_and_bring_the_cars_home") {
  const Track t = Track::layout(5);
  const std::string stem = "flat4_turbo_unequal";
  const es::CarConfig cfg = cfgOf(stem);
  struct Got { int passes = 0, home = 0; float dmg = 0, spread = 0; };
  auto race = [&](uint32_t seed) {
    Track own = t;
    Field f(own);
    f.setup(std::vector<FieldLevel>(4, FieldLevel::Pro), cfg, stem, seed, 4, 0);
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, own, cfg.turbo);  // (parked far away)
    me.reset(own.centre(5.f) + V3{0, 5000.f, 0}, 0.f);
    std::vector<int> order{0, 1, 2, 3};
    Got g;
    for (int i = 0; i < 160000; ++i) {
      f.step(1e-3f, false, me, 101325.f);
      f.track(float(i) * 1e-3f, 2);
      if (i % 100) continue;
      auto now = order;
      std::stable_sort(now.begin(), now.end(), [&](int a, int b) { return f.racers()[size_t(a)].progress > f.racers()[size_t(b)].progress; });
      int moved = 0;
      bool all = true;
      for (size_t k = 0; k < 4; ++k) { moved += now[k] != order[k]; all = all && f.racers()[k].finishTime > 0.f; }
      g.passes += moved / 2;
      order = now;
      if (all) break;
    }
    float first = 1e9f, last = 0.f;
    for (const Racer& r : f.racers()) {
      g.home += r.finishTime > 0.f;
      g.dmg = std::max(g.dmg, r.car->damage().severity());
      first = std::min(first, r.finishTime); last = std::max(last, r.finishTime);
    }
    g.spread = last - first;
    return g;
  };
  std::future<Got> r[4];
  for (uint32_t k = 0; k < 4; ++k) r[k] = std::async(std::launch::async, race, 501u + k);
  int passes = 0, home = 0, hurt = 0;
  for (auto& x : r) { const Got g = x.get(); passes += g.passes; home += g.home; hurt += g.dmg > 0.3f; MESSAGE("passes " << g.passes << ", home " << g.home << ", worst damage " << g.dmg << ", first to last " << g.spread << " s"); }
  CHECK(passes >= 8);  // (before 2026-12-23: none, in grid order)
  CHECK(home >= 15);
  CHECK(hurt <= 1);
}

// Struck, they do nothing about it for their reaction time, then gather the car up
TEST_CASE("a_driver_who_is_knocked_holds_on_before_catching_it") {
  const Track t = Track::layout(0);
  const es::CarConfig cfg = cfgOf("i4_na");
  for (float reaction : {0.18f, 0.36f}) {
    RaceCar car(raceSpecFor("i4_na"), cfg.engine, cfg.car, t);
    const RacingLine line(t, driverLineMargin(car.spec()));
    DriverSkill sk; sk.reaction = reaction;
    Driver d(t, line, car, sk);
    const float h = t.heading(150.f);
    car.reset(t.centre(150.f), h);
    car.setVelocity(V3{std::cos(h), std::sin(h), 0} * 25.f);
    const float dt = 1e-3f;
    RaceInput in;
    int early = 0, frozen = 0;
    float widest = 0;
    bool after = false;
    for (int i = 0; i < 9000; ++i) {
      if (i % 5 == 0) {
        in = d.drive(car, 5 * dt);
        if (d.reacting()) { ++frozen; if (i < 4000) ++early; }
      }
      if (i >= 4000 && i < 4040) {  // a shove from the side at the rear, 1.5 m/s and 0.6 rad/s in 40 ms
        const V3 fwd = car.rot().rotate({1, 0, 0}), left = car.rot().rotate({0, 1, 0});
        car.addExternalForce(left * (car.spec().mass * 1.5f / 0.04f), car.pos() - fwd * 0.6f);
      }
      car.step(in, dt);
      if (i > 4040) widest = std::max(widest, std::fabs(t.query(car.pos().x, car.pos().y).lateral));
      after = i > 8000 && car.speedMs() > 15.f;
    }
    MESSAGE("reaction " << reaction << " s: held for " << frozen * 0.005f << " s, went " << widest << " m from the middle");
    CHECK(early == 0);  // (starting off, braking and turning are no knocks)
    CHECK(std::fabs(float(frozen) * 0.005f - reaction) < 0.02f);
    CHECK(after);
  }
}

// About to be lapped, they let the quicker car by; racing it for a place, they do not
TEST_CASE("a_driver_being_lapped_gives_way") {
  const Track t = Track::layout(0);
  const es::CarConfig cfg = cfgOf("i6");
  auto timeToPass = [&](bool lapping, float& deepest) {
    std::unique_ptr<RaceCar> car[2];
    std::unique_ptr<RacingLine> line[2];
    std::unique_ptr<Driver> d[2];
    float s[2] = {230.f, 205.f}, prog[2] = {230.f, 205.f};
    for (int i = 0; i < 2; ++i) {
      car[i] = std::make_unique<RaceCar>(raceSpecFor("i6"), cfg.engine, cfg.car, t, cfg.turbo);
      car[i]->reset(t.centre(s[i]), t.heading(s[i]));
      car[i]->setVelocity(V3{std::cos(t.heading(s[i])), std::sin(t.heading(s[i])), 0} * 30.f);
      const DriverSkill sk = personality(i ? FieldLevel::Pro : FieldLevel::Amateur, 21u);
      line[i] = std::make_unique<RacingLine>(driverLine(t, car[i]->spec(), sk));
      d[i] = std::make_unique<Driver>(t, *line[i], *car[i], sk);
    }
    RaceInput in[2];
    deepest = 0;
    for (int step = 0; step < 120000; ++step) {
      if (step % 5 == 0)
        for (int i = 0; i < 2; ++i) {
          const TrackHit o = t.query(car[1 - i]->pos().x, car[1 - i]->pos().y);
          SeenCar c{prog[1 - i] - prog[i], o.lateral, car[1 - i]->speedMs()};
          c.lapping = lapping && i == 0;
          d[i]->setTraffic({c});
          in[i] = d[i]->drive(*car[i], 5e-3f);
        }
      deepest = std::max(deepest, carContact(*car[0], *car[1]));
      for (int i = 0; i < 2; ++i) { car[i]->step(in[i], 1e-3f); prog[i] += Field::advance(t, car[i]->pos(), s[i]); }
      if (prog[1] > prog[0] + 10.f) return float(step) * 1e-3f;
    }
    return 120.f;
  };
  float touch[2];
  const float raced = timeToPass(false, touch[0]), lapped = timeToPass(true, touch[1]);
  MESSAGE("by in " << lapped << " s when lapping, " << raced << " s for a place; touches " << touch[1] << ", " << touch[0] << " m");
  CHECK(lapped < raced);
  CHECK(lapped < 45.f);
  CHECK(touch[1] < 0.1f);
}

// The player's blue flag: shown for a racer a lap up who is just behind, not for one fought for a place
TEST_CASE("a_blue_flag_shows_for_a_car_a_lap_ahead_close_behind") {
  const Track t = Track::layout(2);
  const es::CarConfig cfg = cfgOf("i4_na");
  Field f(t);
  f.setup(1, FieldLevel::Club, cfg, "i4_na", 11u, 1, 0);
  const float L = t.length(), them = f.racers()[0].progress;
  CHECK(f.lapping(them - L + 30.f, 60.f));
  CHECK_FALSE(f.lapping(them - L + 90.f, 60.f));
  CHECK_FALSE(f.lapping(them - L - 10.f, 60.f));   // it has gone by
  CHECK_FALSE(f.lapping(them + 30.f, 60.f));       // racing for a place
  CHECK(f.lapping(them - 2.f * L + 30.f, 60.f));   // two laps down
}

// (race/assets/reference_laps.txt, for the handicap race: when this fails, run es-race-laps)
TEST_CASE("the_reference_laps_shipped_are_todays") {
  std::ifstream f(ES_SOURCE_DIR "/race/assets/reference_laps.txt");
  REQUIRE(f.good());
  std::map<std::string, ReferenceLap> have;
  for (std::string line; std::getline(f, line);) {
    std::istringstream is(line);
    int k; std::string car; ReferenceLap r;
    if (is >> k >> car >> r.standing >> r.flying) have[std::to_string(k) + car] = r;
  }
  int cars = 0;
  for (const auto& e : std::filesystem::directory_iterator(ES_SOUND_DIR "/presets"))
    if (e.path().extension() == ".json") {
      ++cars;
      for (int k = 0; k < Track::layouts(); ++k) if (Track::layoutRaced(k)) CHECK_MESSAGE(have.count(std::to_string(k) + e.path().stem().string()) == 1, e.path().stem().string());
    }
  CHECK(cars > 0);
  // a rear, a front and a four-wheel drive car, on tarmac, a street and gravel
  const std::pair<int, const char*> some[] = {{2, "i6"}, {3, "i4_na"}, {4, "flat4_turbo_unequal"}};
  for (const auto& [k, car] : some) {
    std::stringstream ss;
    ss << std::ifstream(std::string(ES_SOUND_DIR "/presets/") + car + ".json").rdbuf();
    std::string err;
    const auto cfg = es::parseConfig(ss.str(), &err);
    REQUIRE(cfg);
    const ReferenceLap now = referenceLap(Track::layout(k), *cfg, car), then = have[std::to_string(k) + car];
    CHECK(now.standing == doctest::Approx(then.standing).epsilon(0.005));
    CHECK(now.flying == doctest::Approx(then.flying).epsilon(0.005));
  }
}
