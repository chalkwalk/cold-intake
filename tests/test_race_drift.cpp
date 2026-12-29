#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <future>
#include <sstream>
#include "CarStyle.h"
#include "DustPlume.h"
#include "vehicle/RaceCar.h"
#include "Track.h"
#include "es/PresetIO.h"

using namespace race;

namespace {
es::CarConfig cfgOf(const std::string& stem) {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}

struct Slide {
  float held = 0, mean = 0, lock = 0;  // share of 4-8 s between 12 and 55 degrees, their mean, the most countersteer
  float turned = -1;                   // s from asking for the other way to 20 degrees of it
  float back = 0;                      // let go of at the end: how far past straight it swings
  float rearGrip = 1;
};

// A player on the arrow keys: on or off, a choice every 150 ms about what was seen 100 ms before, slewed as Game slews
// them. In at 16 m/s, a tug of the handbrake, a slide of about 30 degrees held; at 8 s the other way; at 14 s let go.
// (`caught`: no slide held, just let go of 2.5 s in: does it come back?)
Slide drift(const std::string& stem, Setup set, float spin, bool caught = false, SurfaceType on = SurfaceType::Tarmac, float lead = -1.f) {
  const es::CarConfig cfg = cfgOf(stem);
  const Track t = Track::flat(on);
  RaceCarSpec s = withSetup(raceSpecFor(stem), set);
  if (lead >= 0.f) s.slideLead = lead;
  RaceCar car(s, cfg.engine, cfg.car, t, cfg.turbo);
  car.reset({0, 0, 0}, 0);
  car.setVelocity({16, 0, 0});
  int gear = 1;
  while (gear < int(cfg.car.gearRatios.size()) && 16.f * spin / s.tyre.radius * std::fabs(car.gearRatio(gear)) * 9.549f > 0.9f * cfg.engine.redlineRpm) ++gear;
  float seenS[100] = {}, seenR[100] = {}, kSteer = 0, kThr = 0, drv = 0, thr = 0, hb = 0;
  int n = 0, held = 0;
  Slide o;
  auto ap = [](float x, float y, float d) { return x < y ? std::min(x + d, y) : std::max(x - d, y); };
  for (int i = 0; i < 18000; ++i) {
    const float T = float(i) * 1e-3f, dir = T > 8.f ? -1.f : 1.f;
    const M3 R = car.rot().toMat3();
    const float r = dot(car.angVel(), R.col(2)), slip = -std::atan2(dot(car.vel(), R.col(1)), dot(car.vel(), R.col(0)));
    const float wasS = seenS[i % 100], wasR = seenR[i % 100];
    seenS[i % 100] = slip; seenR[i % 100] = r;
    if (std::fabs(slip) > 1.6f) { o.held = 0; o.mean = 180.f; return o; }  // (spun)
    if (T < 0.45f) { kSteer = 1; kThr = 0; }
    else if (T < 0.9f) { kSteer = 1; kThr = 1; }
    else if (T > (caught ? 2.5f : 14.f)) { kSteer = 0; kThr = 0; }
    else if (i % 150 == 0) {
      const float e = 0.56f - (dir * wasS + 0.25f * (dir * wasR - 0.7f));
      kSteer = e > 0.12f ? dir : e < -0.12f ? -dir : 0.f;
      kThr = e < -0.45f ? 0.f : 1.f;
    }
    if (i % 16 == 0) {
      drv = ap(drv, kSteer, 0.016f * (kSteer == 0.f || kSteer * drv < 0.f ? 4.f : 2.5f));
      thr = ap(thr, kThr, 0.016f * (kThr > thr ? 1.25f : 8.f));
      hb = ap(hb, T > 0.3f && T < 0.6f ? 1.f : 0.f, 0.016f * (T < 0.6f ? 4.f : 10.f));
    }
    RaceInput in;
    in.gear = gear; in.throttle = thr; in.handbrake = hb; in.steer = car.steerFor(drv);
    car.step(in, 1e-3f, 101325.f + (cfg.turbo.fitted ? cfg.turbo.wastegateBoostPa * thr : 0.f));
    const float deg = slip * 57.3f;
    if (T > 4.f && T < 8.f) { ++n; o.mean += deg; held += deg > 12.f && deg < 55.f; o.lock = std::max(o.lock, -28.65f * (car.wheel(0).steerAngle + car.wheel(1).steerAngle)); }
    if (T > 8.f && o.turned < 0.f && deg < -20.f) o.turned = T - 8.f;
    if (T > 14.f) o.back = std::max(o.back, deg);
  }
  o.held = float(held) / float(n);
  o.mean /= float(n);
  o.rearGrip = car.wheel(2).heat.grip(s.heat);
  return o;
}
}  // namespace

// (the owner, 2026-12-23: the rally setup "drifts a bit", snaps back, and has not the lock to catch a big slide)
TEST_CASE("the_drift_setup_holds_a_slide_changes_sides_and_lets_go_cleanly") {
  // (the small engines in the gear below: `spin` is the wheel speed the gear must reach, against the road's)
  const std::pair<const char*, float> cars[] = {{"ev_dual_motor", 1.7f}, {"flat4_turbo_unequal", 1.7f}, {"i6", 1.25f}, {"single", 1.25f}, {"v12", 1.7f}, {"v6_60", 1.25f},
                                                {"v8_crossplane", 1.7f}, {"v8_crossplane_tube_headers", 1.7f}, {"v8_flatplane", 1.7f}, {"vtwin", 1.25f}};
  std::vector<std::future<Slide>> runs;
  for (const auto& c : cars) runs.push_back(std::async(std::launch::async, drift, std::string(c.first), Setup::Drift, c.second, false, SurfaceType::Tarmac, -1.f));
  for (size_t i = 0; i < runs.size(); ++i) {
    const Slide s = runs[i].get();
    const std::string name = cars[i].first;
    CAPTURE(name);
    MESSAGE(name << ": held " << 100.f * s.held << "% at " << s.mean << " deg, countersteer to " << s.lock << "; other way in " << s.turned << " s; let go, " << s.back << " deg past straight; rear grip left "
                 << s.rearGrip);
    CHECK(s.held > 0.9f);
    CHECK(s.mean > 18.f);
    CHECK(s.mean < 42.f);
    CHECK(s.turned > 0.f);
    CHECK(s.turned < 3.5f);
    CHECK(s.back < 4.f);
    CHECK(s.rearGrip > 0.85f);
  }
}

// (the owner: "an inability to catch a really big slide" in the rally setup)
TEST_CASE("the_rally_setup_comes_back_from_a_big_slide") {
  const char* cars[] = {"ev_dual_motor", "flat4_turbo_unequal", "i4_na", "i6", "single", "v12", "v6_60", "v8_crossplane", "v8_flatplane", "vtwin"};
  int spun = 0, blind = 0;
  for (SurfaceType on : {SurfaceType::Tarmac, SurfaceType::Dirt}) {
    std::vector<std::future<Slide>> ahead, without;
    for (const char* c : cars) {
      ahead.push_back(std::async(std::launch::async, drift, std::string(c), Setup::Rally, 1.3f, true, on, -1.f));
      without.push_back(std::async(std::launch::async, drift, std::string(c), Setup::Rally, 1.3f, true, on, 0.f));
    }
    for (size_t i = 0; i < ahead.size(); ++i) { spun += ahead[i].get().mean == 180.f; blind += without[i].get().mean == 180.f; }
  }
  MESSAGE("spun: " << spun << " of 20 looking ahead, " << blind << " without");
  CHECK(spun <= 2);
  CHECK(blind >= 2 * spun);
}

TEST_CASE("only_cars_that_can_drift_are_set_up_to") {
  CHECK_FALSE(setupFits(raceSpecFor("i4_na"), Setup::Drift));
  CHECK_FALSE(setupFits(raceSpecFor("formula_v10"), Setup::Drift));
  CHECK_FALSE(withSetup(raceSpecFor("i4_na"), Setup::Drift).drift);
  for (const char* n : {"flat4_turbo_unequal", "ev_dual_motor"}) {
    const RaceCarSpec s = withSetup(raceSpecFor(n), Setup::Drift);
    CHECK(s.drift);
    CHECK(s.drive == Drive::Rear);
  }
}

TEST_CASE("a_sliding_tyre_smokes_on_a_dry_road_only") {
  auto puffs = [](float watts, float wet) {
    DustPlume d;
    for (int i = 0; i < 60; ++i) { d.smoke(0, 2, {0, 0, 0}, {15, 0, 0}, watts, wet, 1.f / 60.f); d.step(1.f / 60.f); }
    for (const DustPuff& q : d.puffs()) CHECK(q.smoke);
    return int(d.puffs().size());
  };
  CHECK(puffs(15000.f, 0.f) == 0);  // (a corner taken near the limit)
  CHECK(puffs(40000.f, 0.f) > 8);
  CHECK(puffs(80000.f, 0.f) > puffs(30000.f, 0.f));
  CHECK(puffs(80000.f, 0.5f) == 0);
}
