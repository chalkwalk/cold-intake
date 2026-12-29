#include <doctest/doctest.h>
#include "CarStyle.h"
#include "Driver.h"
#include "vehicle/RaceCar.h"
#include "RacingLine.h"
#include "Track.h"
#include "es/PresetIO.h"
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

using namespace race;

namespace {
es::CarConfig preset(const std::string& name) {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + name + ".json");
  std::stringstream s;
  s << f.rdbuf();
  return *es::parseConfig(s.str(), nullptr);
}
struct Run { bool lapped = false; float lap = 0, worstLat = 0, meanTurn = 0, mostLoad = 0, least = 1e9f; };
Run aiLap(const char* name, const Track& t) {
  const es::CarConfig cfg = preset(name);
  const RaceCarSpec spec = withSetup(raceSpecFor(name), aiSetupFor(t), t.cover());
  RaceCar car(spec, cfg.engine, cfg.car, t, cfg.turbo);
  car.reset(t.startPos(), t.startHeading());
  const RacingLine line(t, driverLineMargin(spec, 0.f));
  Driver d(t, line, car, DriverSkill{});
  Run r;
  float prog = -60.f, last = t.query(car.pos().x, car.pos().y).s, start = -1, sum = 0;
  int n = 0;
  for (int i = 0; i < 260000; ++i) {
    car.step(d.drive(car, 1e-3f), 1e-3f);
    const TrackHit q = t.query(car.pos().x, car.pos().y);
    float ds = q.s - last;
    if (ds < -0.5f * t.length()) ds += t.length();
    if (ds > 0.5f * t.length()) ds -= t.length();
    prog += ds; last = q.s;
    if (prog < t.length()) continue;  // (the flying lap)
    if (start < 0) start = float(i) * 1e-3f;
    r.worstLat = std::fmax(r.worstLat, std::fabs(q.lateral));
    r.least = std::fmin(r.least, car.speedMs());
    if (t.bank(q.s) > 0.55f) {
      float fz = 0;
      for (int w = 0; w < 4; ++w) fz += car.wheel(w).load;
      sum += car.speedMs(); ++n;
      r.mostLoad = std::fmax(r.mostLoad, fz / (spec.mass * 9.81f));
    }
    if (prog > 2.f * t.length()) { r.lapped = true; r.lap = float(i) * 1e-3f - start; break; }
  }
  r.meanTurn = n ? sum / float(n) : 0;
  return r;
}
}  // namespace

// parked on the tri-oval's 18 degrees with the brake on, a car stays put
TEST_CASE("a_car_stands_on_the_banked_grid") {
  const Track t = Track::layout(5);
  const es::CarConfig cfg = preset("i6");
  RaceCar car(raceSpecFor("i6"), cfg.engine, cfg.car, t);
  car.reset(t.startPos(), t.startHeading());
  RaceInput in;
  in.brake = 1.f;
  for (int i = 0; i < 1000; ++i) car.step(in, 1e-3f);
  const V3 a = car.pos();
  for (int i = 0; i < 5000; ++i) car.step(in, 1e-3f);
  MESSAGE("moved " << len(car.pos() - a) << " m in 5 s");
  CHECK(len(car.pos() - a) < 0.1f);
}

// a turn banked at 31 degrees presses the car into the road: flat out round a
// 290 m radius it weighs over 1.5 times its weight, where on the level it
// would slide off at about 55 m/s
TEST_CASE("a_banked_turn_carries_the_car") {
  const Track t = Track::layout(5);
  for (const char* p : {"i6", "formula_v10"}) {
    const std::string name = p;
    CAPTURE(name);
    const Run r = aiLap(p, t);
    MESSAGE(name << ": lap " << r.lap << " s, " << r.meanTurn * 3.6f << " km/h in the turns, load up to " << r.mostLoad << " times its weight, widest " << r.worstLat << " m");
    CHECK(r.lapped);
    CHECK(r.worstLat < 6.f);
    CHECK(r.mostLoad > 1.3f);
  }
}

// they plan for the banking
TEST_CASE("the_driver_goes_faster_round_a_banked_turn") {
  const Track oval = Track::layout(5);
  const es::CarConfig cfg = preset("i6");
  const RaceCar car(raceSpecFor("i6"), cfg.engine, cfg.car, oval);
  const RacingLine line(oval, 1.2f);
  const Driver d(oval, line, car, DriverSkill{});
  const float flat = std::sqrt(car.gripAccel(0.f) * 290.f);  // what the same radius allows on the level
  float least = 1e9f;
  for (float s = 700.f; s < 1300.f; s += 20.f) least = std::fmin(least, d.targetSpeed(s));
  MESSAGE("planned " << least << " m/s banked, " << flat << " m/s level");
  CHECK(least > 1.3f * flat);
}
