// A lap driven again (race/sim/Replay), and the driving kept with it (LapTimer).
#include "../race/sim/CarStyle.h"
#include "../race/sim/Driver.h"
#include "../race/sim/Field.h"
#include "../race/sim/Replay.h"
#include "es/PresetIO.h"
#include <cmath>
#include <cstdio>
#include <doctest/doctest.h>
#include <fstream>
#include <random>
#include <sstream>

using namespace race;

namespace {
es::CarConfig cfg(const std::string& stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  return *es::parseConfig(s.str(), &err);
}

struct Drove { GhostLap lap; std::vector<float> rpm; };
// `seconds` of a computer driver's lap, from `after` seconds past the lights
Drove driven(const Track& t, const std::string& stem, float after, float seconds, bool inputs) {
  const es::CarConfig c = cfg(stem);
  const RaceCarSpec spec = raceSpecFor(stem);
  const RacingLine line = driverLine(t, spec);
  RaceCar car(spec, c.engine, c.car, t, c.turbo);
  V3 p; float h;
  Field::gridSlot(t, 0, p, h);
  car.reset(p, h);
  Driver d(t, line, car, DriverSkill{});
  BoostLag boost;
  Drove out;
  float next = after, frame = after;
  std::mt19937 rng(3);
  for (int i = 0; float(i) * 1e-3f < after + seconds; ++i) {
    const RaceInput in = d.drive(car, 1e-3f);
    car.step(in, 1e-3f, boost.step(c.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), 1e-3f));
    if (float(i) * 1e-3f < (inputs ? next : frame)) continue;
    if (!inputs) {  // (as it was: the first frame past the time, and frames of 12 to 24 ms)
      frame += 1e-3f * float(12 + rng() % 13);
      if (float(i) * 1e-3f < next) continue;
    }
    next += 1.f / GhostLap::kRate;
    CarPose q;
    q.pos = car.pos(); q.rot = car.rot(); q.steer = car.wheel(0).steerAngle;
    if (inputs) { q.wheel = in.steer; q.throttle = in.throttle; q.brake = in.brake; q.handbrake = in.handbrake; q.gear = in.gear; }
    out.lap.add(q);
    out.rpm.push_back(car.engineRpm());
  }
  return out;
}

struct Off { float most = 0, nose = 0, rpm = 0; };
Off replayed(const Track& t, const std::string& stem, const Drove& was) {
  const es::CarConfig c = cfg(stem);
  RaceCar car(raceSpecFor(stem), c.engine, c.car, t, c.turbo);
  BoostLag boost;
  Replay r(was.lap);
  r.begin(car);
  Off off;
  double sum = 0;
  int n = 0;
  while (!r.over()) {
    const RaceInput in = r.drive(car, 1e-3f);
    car.step(in, 1e-3f, boost.step(c.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), 1e-3f));
    const CarPose q = was.lap.at(r.time());
    off.most = std::max(off.most, len(q.pos - car.pos()));
    off.nose = std::max(off.nose, len(q.rot.rotate({1, 0, 0}) - car.rot().rotate({1, 0, 0})));
    const float then = was.rpm[std::min(size_t(r.time() * GhostLap::kRate), was.rpm.size() - 1)];
    sum += std::fabs(car.engineRpm() / then - 1.f);
    ++n;
  }
  off.rpm = float(sum / n);
  MESSAGE(stem << ": " << off.most << " m, nose " << off.nose << ", rpm " << off.rpm);
  return off;
}
}  // namespace

TEST_CASE("a_replayed_lap_follows_the_lap") {
  for (const auto& [k, stem, after] : {std::tuple{0, "i6", 20.f}, std::tuple{2, "formula_v10", 15.f}, std::tuple{4, "flat4_turbo_unequal", 0.f}, std::tuple{3, "ev_dual_motor", 12.f}}) {
    INFO(k << " " << stem);
    const Track t = Track::layout(k);
    const Off off = replayed(t, stem, driven(t, stem, after, 40.f, true));
    CHECK(off.most < 0.3f);
    CHECK(off.nose < 0.05f);
    CHECK(off.rpm < 0.04f);
  }
}

TEST_CASE("a_lap_from_before_inputs_were_kept_replays_too") {
  const Track t = Track::layout(2);
  for (const char* stem : {"i4_na", "v8_crossplane"}) {
    const Off off = replayed(t, stem, driven(t, stem, 15.f, 40.f, false));
    CHECK(off.most < 1.5f);
    CHECK(off.nose < 0.08f);
    CHECK(off.rpm < 0.25f);  // (the gears are a guess)
  }
}

TEST_CASE("the_driving_is_kept_with_the_best_lap") {
  const std::string path = "replay_best.lap";
  LapTimer lt(300.f);
  lt.setDay({2, 1, 21.f, LapDay::kLine + LapDay::kGears});
  float s = 290.f;
  const auto lap = [&](float v) {
    for (float go = 0.f; go < 300.f; go += 0.01f * v) {
      s = std::fmod(s + 0.01f * v, 300.f);
      CarPose p;
      p.pos = {s, 0, 0}; p.wheel = -0.25f; p.throttle = 0.75f; p.brake = 0.1f; p.gear = 3; p.locked = true;
      lt.update(s, 0.01f, p);
    }
  };
  lap(10.f); lap(12.f);
  REQUIRE(lt.bestLap() > 0.f);
  CHECK(lt.sittingBest() == lt.bestLap());
  REQUIRE(lt.saveBest(path, 7u));
  LapTimer back(300.f);
  REQUIRE(back.loadBest(path, 7u));
  CHECK(back.ghost().day.setup == 2);
  CHECK(back.ghost().day.weather == 1);
  CHECK(back.ghost().day.hour == 21.f);
  CHECK(back.ghost().day.help == LapDay::kLine + LapDay::kGears);
  CHECK(back.ghost().at(3.f).throttle == 0.75f);
  CHECK(back.ghost().at(3.f).wheel == -0.25f);
  CHECK(back.ghost().at(3.f).gear == 3);
  CHECK(back.ghost().at(3.f).locked);
  CHECK_FALSE(back.ghost().at(3.f).low);
  CHECK(back.sittingBest() == 0.f);  // (it was another day's)

  // a record from before: the same without its last part
  std::string all;
  { std::stringstream b; b << std::ifstream(path, std::ios::binary).rdbuf(); all = b.str(); }
  const size_t poses = back.ghost().poses().size();
  std::ofstream(path, std::ios::binary) << all.substr(0, all.size() - 8 - 16 - 24 * poses);
  LapTimer old(300.f);
  REQUIRE(old.loadBest(path, 7u));
  CHECK(old.bestLap() == back.bestLap());
  CHECK(old.ghost().day.setup == -1);
  CHECK(old.ghost().at(3.f).gear == CarPose::kUnknown);
  std::remove(path.c_str());
}

TEST_CASE("a_slower_lap_than_the_record_is_still_this_sittings_best") {
  LapTimer lt(300.f);
  lt.setBest(5.f, {1.f, 2.f, 5.f}, GhostLap{});
  float s = 290.f;
  for (int i = 0; i < 6500; ++i) { s = std::fmod(s + 0.1f, 300.f); CarPose p; p.pos = {s, 0, 0}; lt.update(s, 0.01f, p); }
  CHECK(lt.bestLap() == 5.f);
  CHECK(lt.sittingBest() == doctest::Approx(30.f).epsilon(0.01));
  CHECK_FALSE(lt.sittingLap().empty());
}

TEST_CASE("a_lap_is_recorded_as_the_car_was_at_each_pose's_own_time") {
  LapTimer lt(300.f);
  float s = 290.f, t = 0.f, began = -1.f;
  std::mt19937 rng(3);
  while (lt.bestLap() <= 0.f) {
    const float dt = 1e-3f * float(12 + rng() % 13);
    const bool on = lt.timing();
    t += dt;
    s = std::fmod(s + 10.f * dt, 300.f);
    CarPose p;
    p.pos = {10.f * t, 0, 0};
    lt.update(s, dt, p);
    if (!on && lt.timing()) began = 10.f * t;
  }
  const auto& p = lt.ghost().poses();
  for (size_t i = 0; i + 1 < p.size(); ++i) CHECK(p[i].pos.x - began == doctest::Approx(10.f * float(i) / GhostLap::kRate).epsilon(0.001).scale(10.0));
}
