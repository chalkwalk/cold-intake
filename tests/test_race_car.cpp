#include <doctest/doctest.h>
#include "Field.h"
#include "vehicle/RaceCar.h"
#include "CarStyle.h"
#include "TestConfigs.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include "es/PresetIO.h"

using namespace race;

namespace {
constexpr float DT = 1e-3f;

struct Rig {
  Track track;
  RaceCar car;
  explicit Rig(SurfaceType s = SurfaceType::Tarmac, float kerbAtX = -1.f, RaceCarSpec spec = {})
      : track(Track::flat(s, kerbAtX)), car(spec, es::test::i4(), es::test::hatch(), track) {
    car.reset({0, 0, 0}, 0);
  }
  void run(float seconds, const RaceInput& in) {
    for (int i = 0; i < int(seconds / DT); ++i) car.step(in, DT);
  }
};

float yaw(const RaceCar& c) {
  const V3 f = c.rot().rotate({1, 0, 0});
  return std::atan2(f.y, f.x);
}
bool finiteCar(const RaceCar& c) {
  if (!finite(c.pos()) || !finite(c.vel()) || !finite(c.angVel()) || !std::isfinite(c.engineRpm())) return false;
  for (int i = 0; i < 4; ++i)
    if (!std::isfinite(c.wheel(i).omega)) return false;
  return true;
}
}  // namespace

TEST_CASE("car_rests_still") {
  Rig r;
  RaceInput in; in.gear = 0;
  r.run(3.f, in);
  const V3 p3 = r.car.pos();
  r.run(2.f, in);
  const V3 d = r.car.pos() - p3;
  MESSAGE("drift over 2 s: " << std::hypot(d.x, d.y) * 1000 << " mm, speed " << len(r.car.vel()));
  CHECK(len(r.car.vel()) < 0.01f);
  CHECK(std::hypot(d.x, d.y) < 0.005f);
  // static compression follows the corner loads: k scales with corner mass, so
  // compression is g/(2πf)² at each end
  const RaceCarSpec s;
  const float cf = 0.5f * (r.car.wheel(0).compression + r.car.wheel(1).compression);
  const float cr = 0.5f * (r.car.wheel(2).compression + r.car.wheel(3).compression);
  const float ef = 9.81f / std::pow(2 * float(M_PI) * s.rideFreqF, 2.f), er = 9.81f / std::pow(2 * float(M_PI) * s.rideFreqR, 2.f);
  CHECK(cf == doctest::Approx(ef).epsilon(0.1));
  CHECK(cr == doctest::Approx(er).epsilon(0.1));
  // the loads carry the weight split
  const float lf = r.car.wheel(0).load + r.car.wheel(1).load, lr = r.car.wheel(2).load + r.car.wheel(3).load;
  CHECK(lf / (lf + lr) == doctest::Approx(s.frontWeight).epsilon(0.05));
}

TEST_CASE("accelerates_and_shifts") {
  Rig r;
  RaceInput in; in.throttle = 1; in.gear = 1;
  const float redline = es::test::i4().redlineRpm;
  float t100 = -1, maxRpm = 0;
  for (int i = 0; i < 15000; ++i) {
    if (r.car.engineRpm() > 0.95f * redline && in.gear < 5) ++in.gear;
    r.car.step(in, DT);
    maxRpm = std::fmax(maxRpm, r.car.engineRpm());
    if (t100 < 0 && r.car.speedMs() > 100.f / 3.6f) t100 = i * DT;
  }
  MESSAGE("0-100 km/h " << t100 << " s; top rpm " << maxRpm << "; speed after 15 s " << r.car.speedMs() * 3.6f << " km/h");
  CHECK(t100 > 0.f);
  CHECK(t100 < 12.f);  // ~103 kW in 1300 kg: 9.5-10 s on the road, plus 0.2 s shifts
  CHECK(maxRpm < redline + 200.f);
}

TEST_CASE("steady_corner_lateral_g") {
  Rig r;
  const float R = 60.f, v = 20.f;
  RaceInput in; in.gear = 2;
  float latG = 0, beta = 0;
  for (int i = 0; i < 20000; ++i) {
    const float sp = r.car.speedMs();
    const float target = std::fmin(v, 3.f + i * DT * 3.f);
    in.throttle = std::fmin(std::fmax((target - sp) * 0.5f, 0.f), 1.f);
    in.brake = std::fmin(std::fmax((sp - target - 1.f) * 0.3f, 0.f), 1.f);
    if (sp > 16.f) in.gear = 3;  // once: each change is a real shift now
    const float yawRate = r.car.angVel().z;
    const float ff = std::atan(2.6f / R) / (32.f * float(M_PI) / 180.f);
    in.steer = std::fmin(std::fmax(ff + 2.0f * (sp / R - yawRate), -1.f), 1.f);
    r.car.step(in, DT);
    if (i > 15000) {
      latG = std::fmax(latG, std::fabs(sp * yawRate) / 9.81f);
      const V3 vb = r.car.rot().conj().rotate(r.car.vel());
      beta = std::fmax(beta, std::fabs(std::atan2(vb.y, std::fabs(vb.x))));
    }
  }
  MESSAGE("lateral " << latG << " g at " << r.car.speedMs() << " m/s, body slip " << beta * 57.3f << " deg");
  CHECK(latG > 0.5f);
  CHECK(latG < 1.2f);
  CHECK(beta < 15.f / 57.3f);
}

TEST_CASE("brake_to_stop_holds") {
  Rig r;
  RaceInput in; in.throttle = 1; in.gear = 1;
  // build speed to 30 m/s
  for (int i = 0; i < 30000 && r.car.speedMs() < 30.f; ++i) {
    if (r.car.engineRpm() > 6500 && in.gear < 5) ++in.gear;
    r.car.step(in, DT);
  }
  REQUIRE(r.car.speedMs() >= 29.f);
  const float x0 = r.car.pos().x;
  in.throttle = 0; in.brake = 1; in.clutch = 0;
  float minOmega = 0;
  for (int i = 0; i < 8000; ++i) {
    r.car.step(in, DT);
    for (int w = 0; w < 4; ++w) minOmega = std::fmin(minOmega, r.car.wheel(w).omega);
  }
  const float dist = r.car.pos().x - x0;
  MESSAGE("stopped in " << dist << " m; speed after " << r.car.speedMs());
  CHECK(dist < 70.f);
  CHECK(std::fabs(r.car.speedMs()) < 0.05f);
  CHECK(minOmega > -0.1f);
}

TEST_CASE("grass_slows_and_slides") {
  auto peakLat = [](SurfaceType s) {
    Rig r(s);
    RaceInput in; in.gear = 2;
    float best = 0, lat = 0;
    for (int i = 0; i < 12000; ++i) {
      const float sp = r.car.speedMs();
      in.throttle = std::fmin(std::fmax((15.f - sp) * 0.5f, 0.f), 1.f);
      in.steer = i > 6000 ? 1.f : 0.f;
      const V3 v0 = r.car.vel();
      r.car.step(in, DT);
      // the acceleration across the path, smoothed over 50 ms (speed times yaw rate, used before,
      // reads high while the car spins about itself)
      const V3 v = r.car.vel(), a = (v - v0) * (1.f / DT);
      const float h = std::hypot(v.x, v.y);
      lat += ((h > 1.f ? (v.x * a.y - v.y * a.x) / h : 0.f) - lat) * DT / 0.05f;
      if (i > 6000) best = std::fmax(best, std::fabs(lat));
    }
    return best;
  };
  auto coastDecel = [](SurfaceType s) {
    Rig r(s);
    RaceInput in; in.gear = 0;
    RaceInput go; go.gear = 2; go.throttle = 1;
    for (int i = 0; i < 20000 && r.car.speedMs() < 15.f; ++i) r.car.step(go, DT);
    const float v0 = r.car.speedMs();
    r.run(2.f, in);
    return (v0 - r.car.speedMs()) / 2.f;
  };
  const float tar = peakLat(SurfaceType::Tarmac), gr = peakLat(SurfaceType::Grass);
  const float dTar = coastDecel(SurfaceType::Tarmac), dGr = coastDecel(SurfaceType::Grass);
  MESSAGE("peak lateral: tarmac " << tar << ", grass " << gr << " m/s²; coasting decel tarmac " << dTar << ", grass " << dGr);
  CHECK(gr < 0.6f * tar);
  CHECK(dGr > dTar);
}

TEST_CASE("kerb_strike_bounded") {
  Rig r(SurfaceType::Tarmac, 200.f);
  RaceInput in; in.gear = 1; in.throttle = 1;
  float vz = 0, upMin = 1;
  for (int i = 0; i < 20000; ++i) {
    if (r.car.engineRpm() > 6500 && in.gear < 5) ++in.gear;
    if (r.car.speedMs() > 30.f) in.throttle = 0.3f;
    r.car.step(in, DT);
    const float x = r.car.pos().x;
    if (x > 195.f && x < 210.f) {
      vz = std::fmax(vz, std::fabs(r.car.vel().z));
      upMin = std::fmin(upMin, r.car.rot().rotate({0, 0, 1}).z);
    }
    if (x > 210.f) break;
  }
  MESSAGE("crossing the kerb at " << r.car.speedMs() << " m/s: peak vertical speed " << vz << " m/s, up.z min " << upMin);
  CHECK(r.car.pos().x > 210.f);
  CHECK(r.car.speedMs() > 27.f);
  CHECK(vz < 1.5f);
  CHECK(upMin > 0.8f);
}

TEST_CASE("downshift_overrev_refused") {
  Rig r;
  RaceInput in; in.throttle = 1; in.gear = 1;
  for (int i = 0; i < 30000 && r.car.speedMs() < 40.f; ++i) {
    if (r.car.engineRpm() > 6500 && in.gear < 4) ++in.gear;
    r.car.step(in, DT);
  }
  REQUIRE(r.car.gear() == 4);
  in.gear = 1; in.throttle = 0;
  float maxRpm = 0;
  for (int i = 0; i < 2000; ++i) { r.car.step(in, DT); maxRpm = std::fmax(maxRpm, r.car.engineRpm()); }
  MESSAGE("asked for 1st at " << r.car.speedMs() << " m/s: in gear " << r.car.gear() << ", max rpm " << maxRpm);
  CHECK(finiteCar(r.car));
  CHECK(r.car.gear() > 1);
  CHECK(maxRpm < es::test::i4().redlineRpm + 200.f);
}

TEST_CASE("handbrake_turn_rotates") {
  Rig r;
  RaceInput in; in.gear = 1; in.throttle = 1;
  for (int i = 0; i < 20000 && r.car.speedMs() < 15.f; ++i) {
    if (r.car.engineRpm() > 6500 && in.gear < 3) ++in.gear;
    r.car.step(in, DT);
  }
  in.throttle = 0; in.steer = 1; in.handbrake = 1; in.clutch = 0;
  float yawRate = 0;
  for (int i = 0; i < 1000; ++i) { r.car.step(in, DT); yawRate = std::fmax(yawRate, std::fabs(r.car.angVel().z)); }
  MESSAGE("handbrake turn from 15 m/s: peak yaw rate " << yawRate << " rad/s");
  CHECK(yawRate > 0.8f);
  CHECK(finiteCar(r.car));
}

TEST_CASE("launch_from_rest_with_auto_clutch") {
  Rig r;
  RaceInput in; in.gear = 1;
  r.run(1.f, in);  // idling in gear, clutch slipping/open: the engine must not stall
  CHECK(r.car.engineRpm() > 0.8f * es::test::i4().idleRpm);
  in.throttle = 0.5f;
  r.run(3.f, in);
  MESSAGE("after 3 s at half throttle: " << r.car.speedMs() << " m/s, " << r.car.engineRpm() << " rpm");
  CHECK(r.car.speedMs() > 5.f);
  CHECK(r.car.clutchLocked());
}

namespace {
float launchSlip(bool tc) {
  // a V8-like torque: rear-wheel drive with a big engine
  es::EngineSpec e = es::test::i4();
  e.cylinders = 8; e.bank = {0, 1, 0, 1, 0, 1, 0, 1}; e.crankPinDeg = {0, 0, 90, 90, 270, 270, 180, 180};
  e.firingOrder = {1, 5, 4, 8, 6, 3, 7, 2}; e.bore = 0.102f; e.stroke = 0.088f; e.layout = es::Layout::V; e.bankAngleDeg = 90;
  Track t = Track::flat();
  RaceCar car(RaceCarSpec{}, e, es::test::hatch(), t);
  car.reset({0, 0, 0}, 0);
  RaceInput in; in.gear = 1; in.throttle = 1; in.tractionControl = tc;
  float s = 0; int n = 0;
  for (int i = 0; i < 3000; ++i) {
    car.step(in, DT);
    if (i > 500) { s += car.wheel(2).f.slipRatio; ++n; }
  }
  return s / n;
}
}  // namespace

TEST_CASE("traction_control_limits_launch_wheelspin") {
  const float off = launchSlip(false), on = launchSlip(true);
  MESSAGE("V8 launch, mean rear slip ratio 0.5-3 s: traction control off " << off << ", on " << on);
  CHECK(off > 0.5f);
  CHECK(on < 0.25f);
}

TEST_CASE("steering_limit_shrinks_with_speed") {
  CHECK(steerLimit(0.f) == doctest::Approx(1.f));
  // at 30 m/s the limit still reaches past the grip limit (~5° of 32°) but not far
  CHECK(steerLimit(30.f) * 32.f > 5.f);
  CHECK(steerLimit(30.f) * 32.f < 8.f);
}

TEST_CASE("rolling_backwards_in_gear_keeps_the_engine_running") {
  Rig r;
  RaceInput in; in.gear = 0;
  r.run(1.f, in);
  // after a spin: rolling backwards at 6 m/s with 2nd selected, throttle shut
  r.car.setVelocity({-6.f, 0, 0});
  in.gear = 2;
  float minRpm = 1e9f;
  for (int i = 0; i < 2000; ++i) { r.car.step(in, DT); minRpm = std::fmin(minRpm, r.car.engineRpm()); }
  MESSAGE("lowest rpm while rolling backwards in gear: " << minRpm);
  CHECK(minRpm > 0.7f * es::test::i4().idleRpm);
}

TEST_CASE("upshift_does_not_break_traction") {
  Rig r;
  RaceInput in; in.gear = 1; in.throttle = 1; in.tractionControl = false;
  float worst = 0, jerkPeak = 0;
  int shifts = 0;
  float prevA = 0, prevV = 0;
  for (int i = 0; i < 12000; ++i) {
    if (r.car.engineRpm() > 6000 && in.gear < 4) { ++in.gear; ++shifts; }
    r.car.step(in, DT);
    const float v = r.car.speedMs();
    const float a = (v - prevV) / DT;
    if (i > 2000) {
      worst = std::fmax(worst, std::fmax(r.car.wheel(2).f.slipRatio, r.car.wheel(3).f.slipRatio));
      // longitudinal acceleration change per 10 ms, smoothed by the sampling
      if (i % 10 == 0) { jerkPeak = std::fmax(jerkPeak, std::fabs(a - prevA)); prevA = a; }
    }
    prevV = v;
  }
  MESSAGE(shifts << " upshifts: worst rear slip ratio after launch " << worst << ", largest accel step per 10 ms " << jerkPeak);
  CHECK(shifts >= 2);
  CHECK(worst < 0.15f);
}

TEST_CASE("reverse_gear") {
  Rig r;
  RaceInput in; in.gear = -1; in.throttle = 0.5f;
  r.run(3.f, in);
  MESSAGE("reverse after 3 s at half throttle: " << r.car.speedMs() << " m/s, " << r.car.engineRpm() << " rpm, gear " << r.car.gear());
  CHECK(r.car.gear() == -1);
  CHECK(r.car.speedMs() < -2.f);
  CHECK(r.car.engineRpm() > es::test::i4().idleRpm);
  // and reverse can't be selected while rolling forwards
  Rig f;
  RaceInput go; go.gear = 1; go.throttle = 1;
  f.run(3.f, go);
  go.gear = -1;
  f.run(0.2f, go);
  CHECK(f.car.gear() >= 0);
}

// a quarter-second handbrake pull with a little steer at 25 m/s, then the
// driver lets go of everything: the car must not end up facing backwards
static float handbrakeTapYaw(bool aid) {
  Rig r;
  RaceInput in; in.gear = 3; in.throttle = 0.35f;
  r.car.setVelocity({25.f, 0, 0});
  for (int i = 0; i < 1000; ++i) r.car.step(in, DT);
  float worst = 0;
  for (int i = 0; i < 5000; ++i) {
    const float t = i * DT;

    in.handbrake = t < 0.25f ? 1.f : 0.f;
    in.throttle = t < 0.25f ? 0.f : 0.2f;
    const float driver = t < 0.4f ? 0.5f : 0.f;
    in.steer = aid ? r.car.steerFor(driver) : driver * steerLimit(std::fabs(r.car.speedMs()));
    r.car.step(in, DT);
    const V3 f = r.car.rot().rotate({1, 0, 0}), v = r.car.vel();
    if (std::sqrt(dot(v, v)) > 2.f)
      worst = std::fmax(worst, std::acos(std::clamp(dot(f, v) / std::sqrt(dot(v, v)), -1.f, 1.f)));
  }
  return worst * 57.3f;
}

TEST_CASE("handbrake_tap_is_recoverable") {
  const float off = handbrakeTapYaw(false), on = handbrakeTapYaw(true);
  MESSAGE("largest body slip after a 0.25 s handbrake tap: wheels straight " << off << " deg, wheels following the slide " << on << " deg");
  CHECK(on < 35.f);
}


// holding a steering key through a corner, as the game's keyboard does (the
// input slews to full over 0.4 s): the car corners at its limit, near 1 g,
// without the rear stepping out (the user's report: sliding out at 50 mph in
// 5th on a modest corner)
TEST_CASE("held_steering_key_corners_at_the_limit") {
  // the game's specs for each body: coupé (AWD), hatch (FWD), muscle, supercar,
  // saloon and roadster (RWD)
  for (const char* car : {"flat4_turbo_unequal", "i4_na", "v8_crossplane", "v12", "i6", "single"}) {
    const RaceCarSpec spec = raceSpecFor(car);
    for (float v0 : {22.4f, 35.f}) {
      Rig r(SurfaceType::Tarmac, -1.f, spec);
      RaceInput in; in.gear = v0 < 30.f ? 5 : 6; in.throttle = 0.3f;
      r.car.setVelocity({v0, 0, 0});
      for (int i = 0; i < 500; ++i) r.car.step(in, DT);
      float driver = 0, worst = 0, lat = 0, rear = 0;
      for (int i = 0; i < 4000; ++i) {
        driver = std::min(driver + 2.5f * DT, 1.f);
        in.steer = r.car.steerFor(driver);
        in.throttle = std::clamp(0.3f + 0.5f * (v0 - r.car.speedMs()), 0.f, 1.f);
        r.car.step(in, DT);
        const V3 f = r.car.rot().rotate({1, 0, 0}), v = r.car.vel();
        worst = std::fmax(worst, std::fabs(std::atan2(dot(v, r.car.rot().rotate({0, 1, 0})), dot(v, f))) * 57.3f);
        if (i > 3000) lat = std::fabs(r.car.angVel().z * r.car.speedMs()) / 9.81f;
        rear = std::fmax(rear, std::fmax(std::fabs(r.car.wheel(2).f.slipAngle), std::fabs(r.car.wheel(3).f.slipAngle)));
      }
      MESSAGE(std::string(car) << " at " << v0 << " m/s, key held: body slip up to " << worst << " deg, rear slip angle up to "
              << rear * 57.3f << " deg, " << lat << " g");
      // the rears stay short of their peak (the turn-in transient of the
      // rear-drive cars reaches ~95% of it), so the tail never steps out
      CHECK(rear < 0.97f * peakSlipAngle(spec.tyre));
      CHECK(worst < 7.5f);
      CHECK(lat > 0.85f);
    }
  }
}


TEST_CASE("left_and_right_corners_match") {
  for (float v0 : {15.f, 25.f}) {
    float g[2];
    for (int dir = 0; dir < 2; ++dir) {
      Rig r;
      RaceInput in; in.gear = 3; in.throttle = 0.3f;
      r.car.setVelocity({v0, 0, 0});
      for (int i = 0; i < 500; ++i) r.car.step(in, DT);
      float driver = 0;
      for (int i = 0; i < 4000; ++i) {
        driver = std::min(driver + 2.5f * DT, 1.f);
        in.steer = r.car.steerFor(dir == 0 ? driver : -driver);
        in.throttle = std::clamp(0.3f + 0.5f * (v0 - r.car.speedMs()), 0.f, 1.f);
        r.car.step(in, DT);
      }
      g[dir] = r.car.angVel().z * r.car.speedMs() / 9.81f;
    }
    MESSAGE("at " << v0 << " m/s, key held: left " << g[0] << " g, right " << g[1] << " g");
    CHECK(g[0] == doctest::Approx(-g[1]).epsilon(0.03));
  }
}


// braking hard while turning in (the owner: tight corners slide even when
// slowing a lot): with ABS no wheel locks and the car keeps turning
TEST_CASE("abs_keeps_wheels_rolling_braking_into_a_corner") {
  for (int abs = 0; abs < 2; ++abs) {
    RaceCarSpec spec; spec.drive = Drive::All; spec.mass = 1350; spec.frontWeight = 0.58f; spec.cgHeight = 0.50f;
    Rig r(SurfaceType::Tarmac, -1.f, spec);
    RaceInput in; in.gear = 3; in.abs = abs == 1;
    r.car.setVelocity({25.f, 0, 0});
    for (int i = 0; i < 300; ++i) r.car.step(in, DT);
    float brake = 0, minSlip = 0, driver = 0;
    for (int i = 0; i < 2500 && r.car.speedMs() > 3.f; ++i) {
      brake = std::min(brake + 4.f * DT, 1.f);
      driver = std::min(driver + 2.5f * DT, 1.f);
      in.brake = brake; in.throttle = 0; in.steer = r.car.steerFor(driver);
      r.car.step(in, DT);
      if (i > 400) for (int w = 0; w < 4; ++w) minSlip = std::min(minSlip, r.car.wheel(w).f.slipRatio);
    }
    MESSAGE("braking into a corner, ABS " << (abs ? "on" : "off") << ": most negative slip ratio " << minSlip);
    if (abs) CHECK(minSlip > -0.3f);
    else CHECK(minSlip < -0.5f);
  }
}

// Owner: the cars spin into the gravel braking for the left-hander at the end
// of the straight. Hard braking with the small corrections a driver makes on
// the keys must stay straight (the light rear wheels must not lock first).
TEST_CASE("hard_braking_with_steering_corrections_stays_straight") {
  for (const char* car : {"flat4_turbo_unequal", "i4_na", "v8_crossplane", "v12"}) {
    Rig r(SurfaceType::Tarmac, -1.f, raceSpecFor(car));
    RaceInput in; in.gear = 4;
    r.car.setVelocity({40.f, 0, 0});
    float worstBeta = 0, worstRearK = 0, t = 0;
    while (r.car.speedMs() > 8.f && t < 10.f) {
      in.brake = std::min(in.brake + 4.f * DT, 1.f);
      const float driver = 0.3f * std::sin(2.f * float(M_PI) * t);
      in.steer = r.car.steerFor(driver);
      r.car.step(in, DT);
      t += DT;
      const V3 vb = r.car.rot().conj().rotate(r.car.vel());
      worstBeta = std::fmax(worstBeta, std::fabs(std::atan2(vb.y, std::fabs(vb.x))) * 57.3f);
      worstRearK = std::fmin(worstRearK, std::fmin(r.car.wheel(2).f.slipRatio, r.car.wheel(3).f.slipRatio));
    }
    MESSAGE(std::string(car) << ": 40 -> 8 m/s in " << t << " s (" << 32.f / t / 9.81f << " g), body slip up to " << worstBeta
            << " deg, rear slip ratio down to " << worstRearK);
    CHECK(worstBeta < 4.f);
    CHECK(t < 32.f / (0.75f * 9.81f));  // still a hard stop: better than 0.75 g
  }
}

// Owner: stuck in the gravel, 3rd gear (low torque at the wheels, so little
// wheelspin) hardly moved the car; only 1st did. Three faults did it: the
// wheels' rolling resistance was applied outside their implicit update (and
// pinned them at walking pace), the clutch relocked at zero slip and threw the
// engine's torque away, and the launch clutch bit on its own capacity and
// bogged the engine. Gravel's rolling resistance (0.2, loose sand and gravel
// in Gillespie's table) still makes 3rd slow, as in a real gravel trap.
TEST_CASE("pulls_away_from_rest_on_gravel_in_low_gears") {
  for (bool tc : {false, true}) {
    for (int g = 1; g <= 3; ++g) {
      Rig r(SurfaceType::Gravel, -1.f, raceSpecFor("i4_na"));
      RaceInput in; in.gear = g; in.throttle = 1; in.tractionControl = tc;
      for (int i = 0; i < 6000; ++i) r.car.step(in, DT);
      MESSAGE("gravel, gear " << g << (tc ? " with TC" : "") << ": " << r.car.speedMs() << " m/s after 6 s");
      CHECK(r.car.speedMs() > (g == 3 ? 1.5f : 4.f));
    }
  }
}

TEST_CASE("ackermann_turns_the_inner_wheel_more") {
  const float L = 2.6f, y = 0.775f, d = 0.3f;
  CHECK(ackermannSteer(d, y, L, 0.f) == doctest::Approx(d));
  CHECK(ackermannSteer(d, -y, L, 0.f) == doctest::Approx(d));
  const float in = ackermannSteer(d, y, L, 1.f), out = ackermannSteer(d, -y, L, 1.f);
  CHECK(in > d);
  CHECK(out < d);
  // full Ackermann: both wheels' axes meet one point on the rear axle's line
  CHECK(L / std::tan(in) + y == doctest::Approx(L / std::tan(out) - y));
  // steering right mirrors it: the right wheel is now the inner one
  CHECK(ackermannSteer(-d, -y, L, 1.f) == doctest::Approx(-in));
}

namespace {
// powering out of a tight left turn in a V8 with no aids: the inner rear's
// spin over the outer's (rad/s), averaged over the last second
float innerSpin(DiffSpec diff) {
  es::EngineSpec e = es::test::i4();
  e.cylinders = 8; e.bank = {0, 1, 0, 1, 0, 1, 0, 1}; e.crankPinDeg = {0, 0, 90, 90, 270, 270, 180, 180};
  e.firingOrder = {1, 5, 4, 8, 6, 3, 7, 2}; e.bore = 0.102f; e.stroke = 0.088f; e.layout = es::Layout::V; e.bankAngleDeg = 90;
  Track t = Track::flat();
  RaceCarSpec s;
  s.diffR = diff;
  RaceCar car(s, e, es::test::hatch(), t);
  car.reset({0, 0, 0}, 0);
  car.setVelocity({8, 0, 0});
  RaceInput in; in.gear = 1; in.throttle = 0.7f; in.steer = 0.5f;
  in.tractionControl = false; in.stability = false;
  float sum = 0; int n = 0;
  for (int i = 0; i < 2000; ++i) {
    car.step(in, DT);
    if (i >= 1000) { sum += car.wheel(2).omega - car.wheel(3).omega; ++n; }
  }
  return sum / n;
}
}  // namespace

TEST_CASE("limited_slip_differential_holds_the_inner_wheel") {
  const float open = innerSpin({}), lsd = innerSpin({100.f, 0.35f, 0.35f});
  MESSAGE("powering out of a tight turn, inner rear over outer: open " << open << " rad/s, LSD " << lsd << " rad/s");
  CHECK(open > 2.f);
  CHECK(std::fabs(lsd) < 0.5f * open);
}

TEST_CASE("wet_tarmac_holds_less_and_slicks_least") {
  // the most lateral g on a 60 m circle as the speed creeps up (the car runs
  // wide past its limit, so this is the limit): dry, wet on
  // treaded tyres, wet on slicks (the treaded car's spec with slicks fitted)
  auto limit = [](float wet, bool slick) {
    RaceCarSpec spec = raceSpecFor("i4_na");
    spec.slicks = slick;
    Rig r(SurfaceType::Tarmac, -1.f, spec);
    r.car.setWetness(wet);
    const float R = 60.f;
    RaceInput in; in.gear = 3; in.stability = false;
    r.car.setVelocity({10.f, 0, 0});
    float best = 0;
    for (int i = 0; i < 20000; ++i) {
      const float target = 10.f + i * 1e-3f * 1.0f;
      const float sp = r.car.speedMs();
      in.throttle = std::fmin(std::fmax((target - sp) * 0.4f, 0.f), 1.f);
      const float yawRate = r.car.angVel().z;
      const float ff = std::atan(spec.wheelbase / R) / (spec.maxSteerDeg * float(M_PI) / 180.f);
      in.steer = std::fmin(std::fmax(ff + 1.5f * (sp / R - yawRate), -1.f), 1.f);
      r.car.step(in, DT);
      if (i > 2000) best = std::fmax(best, sp * yawRate / 9.81f);
    }
    return best;
  };
  const float dry = limit(0.f, false), wet = limit(1.f, false), slick = limit(1.f, true), damp = limit(0.4f, false);
  MESSAGE("60 m circle: dry " << dry << " g, damp " << damp << ", wet " << wet << ", wet on slicks " << slick);
  // wet asphalt: 0.5-0.7 against 0.8-0.9 dry (Wong, table 1.3)
  CHECK(wet / dry > 0.50f);
  CHECK(wet / dry < 0.80f);
  CHECK(damp < dry);
  CHECK(damp > wet);
  CHECK(slick < wet);
}

TEST_CASE("brake_rotors_heat_cool_and_fade") {
  Rig r(SurfaceType::Tarmac);
  const float t0 = r.car.wheel(0).brakeTempC;
  // repeated 45 m/s -> 10 m/s stops heat front rotors strongly
  RaceInput in; in.gear = 0;
  for (int stop = 0; stop < 3; ++stop) {
    r.car.setVelocity({45.f, 0, 0});
    in.brake = 1.f;
    for (int i = 0; i < 3000; ++i) r.car.step(in, DT);
  }
  const float tHot = r.car.wheel(0).brakeTempC;
  const float tRear = r.car.wheel(2).brakeTempC;
  MESSAGE("brake temps after 3 stops: F=" << tHot << " C, R=" << tRear << " C (start " << t0 << " C)");
  CHECK(tHot > t0 + 150.f);
  CHECK(tHot > tRear);  // front-biased braking heats front rotors more
  // cruise at 40 m/s off the brakes: airflow cools rotors
  in.brake = 0.f;
  r.car.setVelocity({40.f, 0, 0});
  for (int i = 0; i < 10000; ++i) r.car.step(in, DT);
  const float tCool = r.car.wheel(0).brakeTempC;
  MESSAGE("after 10 s cruise: F=" << tCool << " C");
  CHECK(tCool < tHot - 8.f);
  // fade check: measure stopping distance cold vs overheated
  auto stopDist = [&](int preheatStops) {
    Rig q(SurfaceType::Tarmac);
    RaceInput bi; bi.gear = 0; bi.brake = 1.f;
    for (int k = 0; k < preheatStops; ++k) {
      q.car.setVelocity({60.f, 0, 0});
      for (int i = 0; i < 3500; ++i) q.car.step(bi, DT);
    }
    q.car.setVelocity({30.f, 0, 0});
    float x0 = q.car.pos().x;
    for (int i = 0; i < 6000 && q.car.speedMs() > 0.5f; ++i) q.car.step(bi, DT);
    return std::make_pair(q.car.pos().x - x0, q.car.wheel(0).brakeTempC);
  };
  const auto cold = stopDist(0), overheated = stopDist(8);
  MESSAGE("30 m/s stop: cold " << cold.first << " m (" << cold.second << " C), hot " << overheated.first << " m (" << overheated.second << " C)");
  CHECK(overheated.second > r.car.spec().brakeFadeC);
  CHECK(overheated.first > cold.first * 1.05f);
}

TEST_CASE("aligning_torque_peaks_before_peak_slip") {
  const TyreParams tp;
  const float ap = peakSlipAngle(tp);
  const TyreForce fMid = tyreForce(tp, 20.f, -20.f * std::tan(0.55f * ap), 20.f / tp.radius, tp.fz0, 1.f);
  const TyreForce fPeak = tyreForce(tp, 20.f, -20.f * std::tan(ap), 20.f / tp.radius, tp.fz0, 1.f);
  const TyreForce fPast = tyreForce(tp, 20.f, -20.f * std::tan(2.2f * ap), 20.f / tp.radius, tp.fz0, 1.f);
  MESSAGE("mz at 0.55*ap=" << fMid.mz << ", ap=" << fPeak.mz << ", 2.2*ap=" << fPast.mz);
  CHECK(fMid.fy > 0.f);
  CHECK(fMid.mz > 0.f);
  CHECK(fPeak.mz > 0.f);
  CHECK(fPast.mz < fMid.mz);  // steering lightens past breakaway
}

TEST_CASE("slipstream_reduces_drag_at_speed") {
  auto accelSpeed = [](float dragK) {
    Rig r(SurfaceType::Tarmac);
    r.car.setVelocity({50.f, 0, 0});
    r.car.setSlipstream(dragK, 0.85f);
    RaceInput in; in.gear = 0; in.brake = 0.f;
    for (int i = 0; i < 3000; ++i) r.car.step(in, DT);
    return r.car.speedMs();
  };
  const float clean = accelSpeed(1.f), draft = accelSpeed(0.75f);
  MESSAGE("coast from 50 m/s after 3 s: clean=" << clean << ", draft=" << draft);
  CHECK(draft > clean + 0.3f);
}

TEST_CASE("digressive_dampers_and_heave_spring_keep_formula_static_ride") {
  RaceCarSpec s = raceSpecFor("formula_v10");
  CHECK(s.heaveF > 0.f);
  CHECK(s.heaveR > 0.f);
  Rig r(SurfaceType::Tarmac, -1.f, s);
  const float z0 = r.car.pos().z;
  RaceInput in; in.gear = 0; in.brake = 0.f;
  for (int i = 0; i < 2000; ++i) r.car.step(in, DT);
  const float dz = std::fabs(r.car.pos().z - z0);
  MESSAGE("formula static heave settle dz=" << dz << " m");
  CHECK(dz < 0.005f);
}

TEST_CASE("progressive_bump_stop_engages_before_hard_limit") {
  RaceCarSpec s = raceSpecFor("flat4_turbo_unequal");
  Rig r(SurfaceType::Tarmac, -1.f, s);
  const float mc = s.mass * s.frontWeight * 0.5f;
  const float wn = 2.f * 3.14159265f * s.rideFreqF;
  const float kF = mc * wn * wn;
  const float c0F = mc * 9.81f / kF;
  const float cMax = c0F + s.travel;
  const float bumpSpan = std::max(0.22f * s.travel, 0.008f);
  // Drop the car 0.14 m so the suspension compresses cleanly into the soft bump zone
  // without spiking through the roof or exploding.
  r.car.setVelocity({0.f, 0.f, -2.5f});
  RaceInput in; in.gear = 0; in.brake = 0.f;
  float peakC = 0.f, peakLoad = 0.f, linearAtPeak = 0.f;
  for (int i = 0; i < 1500; ++i) {
    r.car.step(in, DT);
    const float c = r.car.wheel(0).compression;
    if (c > peakC) {
      peakC = c;
      peakLoad = r.car.wheel(0).load;
      linearAtPeak = kF * c;
    }
  }
  MESSAGE("drop peak comp=" << peakC << " m (soft start=" << (cMax - bumpSpan) << ", cMax=" << cMax
          << "), load=" << peakLoad << " N vs linear=" << linearAtPeak << " N");
  CHECK(peakC > cMax - bumpSpan);
  CHECK(peakLoad > linearAtPeak * 1.05f);
  CHECK(std::isfinite(r.car.pos().z));
  CHECK(r.car.rot().toMat3().col(2).z > 0.99f);
}

TEST_CASE("power_law_sinkage_drag_grows_with_speed_on_gravel") {
  auto coastDecel = [](SurfaceType surf, float v0) {
    RaceCarSpec s = raceSpecFor("i4_na");
    s.cdA = 0.f;  // isolate rolling + sinkage drag from aero
    s.clA = 0.f;
    Rig r(surf, -1.f, s);
    r.car.setVelocity({v0, 0.f, 0.f});
    RaceInput in; in.gear = 0; in.brake = 0.f;
    for (int i = 0; i < 200; ++i) r.car.step(in, DT);
    return (v0 - r.car.speedMs()) / 0.2f;
  };
  const float gr10 = coastDecel(SurfaceType::Gravel, 10.f);
  const float gr30 = coastDecel(SurfaceType::Gravel, 30.f);
  const float tar10 = coastDecel(SurfaceType::Tarmac, 10.f);
  const float tar30 = coastDecel(SurfaceType::Tarmac, 30.f);
  MESSAGE("coast decel (no aero): gravel 10 m/s=" << gr10 << ", 30 m/s=" << gr30
          << "; tarmac 10 m/s=" << tar10 << ", 30 m/s=" << tar30);
  CHECK(gr30 > gr10 * 1.8f);
  CHECK(std::fabs(tar30 - tar10) < 0.1f);
}

// A trap's glued edge: slippery, but the car does not dig in, and no stones come away on the tyres
TEST_CASE("glued_gravel_grips_between_the_kerb_and_the_loose_bed_and_does_not_dig_in") {
  auto run = [](SurfaceType surf, float brake) {
    RaceCarSpec s = raceSpecFor("i4_na");
    s.cdA = 0.f; s.clA = 0.f;
    Rig r(surf, -1.f, s);
    r.car.setVelocity({30.f, 0.f, 0.f});
    RaceInput in; in.gear = 0; in.brake = brake;
    for (int i = 0; i < 700; ++i) r.car.step(in, DT);
    return std::pair<float, float>{(30.f - r.car.speedMs()) / 0.7f, r.car.wheel(0).tyreDirt};
  };
  const auto kerb = run(SurfaceType::Kerb, 1.f), glued = run(SurfaceType::Bonded, 1.f);
  const auto roll = run(SurfaceType::Bonded, 0.f), loose = run(SurfaceType::Gravel, 0.f), road = run(SurfaceType::Tarmac, 0.f);
  MESSAGE("braking: kerb " << kerb.first << ", glued " << glued.first << " m/s2; coasting: tarmac " << road.first << ", glued " << roll.first << ", loose " << loose.first);
  CHECK(glued.first < kerb.first);
  CHECK(roll.first > road.first);
  CHECK(roll.first < 0.4f * loose.first);
  CHECK(roll.second == 0.f);
  CHECK(loose.second > 0.5f);
}

TEST_CASE("viscous_and_lockable_centre_diff_transfers_torque_between_axles") {
  auto axleSpinDiff = [](DiffSpec diffC, bool lock) {
    RaceCarSpec s = raceSpecFor("flat4_turbo_unequal");
    s.diffC = diffC;
    s.diffLockable = true;
    Rig r(SurfaceType::Tarmac, -1.f, s);
    r.car.setVelocity({5.f, 0.f, 0.f});
    r.car.setWheelGrip(0, 0.1f);
    r.car.setWheelGrip(1, 0.1f);
    RaceInput in; in.gear = 1; in.throttle = 1.f; in.tractionControl = false; in.diffLock = lock;
    float maxDelta = 0.f;
    for (int i = 0; i < 1000; ++i) {
      r.car.step(in, DT);
      const float wF = 0.5f * (r.car.wheel(0).omega + r.car.wheel(1).omega);
      const float wR = 0.5f * (r.car.wheel(2).omega + r.car.wheel(3).omega);
      maxDelta = std::fmax(maxDelta, std::fabs(wF - wR));
    }
    return maxDelta;
  };
  const float openD = axleSpinDiff({}, false);
  const float viscD = axleSpinDiff({25.f, 0.25f, 0.15f, 18.f}, false);
  const float lockD = axleSpinDiff({25.f, 0.25f, 0.15f, 18.f}, true);
  MESSAGE("front-rear axle spin gap (front grip 0.1): open=" << openD
          << ", viscous=" << viscD << ", locked=" << lockD << " rad/s");
  CHECK(viscD < openD * 0.6f);
  CHECK(lockD < viscD * 0.2f);
}

TEST_CASE("anti_dive_and_anti_squat_reduce_pitch_under_braking_and_launch") {
  auto brakePitch = [](float antiDive) {
    RaceCarSpec s = raceSpecFor("i4_na");
    s.antiDive = antiDive;
    Rig r(SurfaceType::Tarmac, -1.f, s);
    r.car.setVelocity({30.f, 0.f, 0.f});
    const float x0 = r.car.pos().x;
    RaceInput in; in.gear = 0; in.brake = 1.f;
    float maxDive = 0.f;
    for (int i = 0; i < 3500 && r.car.speedMs() > 0.2f; ++i) {
      r.car.step(in, DT);
      // nose down: forward axis +X tilts to negative Z -> -R.col(0).z > 0
      const float dive = std::asin(std::clamp(-r.car.rot().toMat3().col(0).z, -1.f, 1.f));
      maxDive = std::fmax(maxDive, dive);
    }
    return std::make_pair(maxDive, r.car.pos().x - x0);
  };
  auto launchSquat = [](float antiSquat) {
    RaceCarSpec s = raceSpecFor("v8_crossplane");
    s.antiSquat = antiSquat;
    Rig r(SurfaceType::Tarmac, -1.f, s);
    RaceInput in; in.gear = 1; in.throttle = 1.f; in.tractionControl = true;
    float maxSquat = 0.f;
    for (int i = 0; i < 1200; ++i) {
      r.car.step(in, DT);
      // nose up: forward axis +X tilts to positive Z -> R.col(0).z > 0
      const float squat = std::asin(std::clamp(r.car.rot().toMat3().col(0).z, -1.f, 1.f));
      maxSquat = std::fmax(maxSquat, squat);
    }
    return maxSquat;
  };
  const auto b0 = brakePitch(0.f), b1 = brakePitch(0.45f);
  const float q0 = launchSquat(0.f), q1 = launchSquat(0.35f);
  MESSAGE("brake nose dive: antiDive 0=" << b0.first * 57.2958f << " deg (" << b0.second
          << " m), 0.45=" << b1.first * 57.2958f << " deg (" << b1.second << " m)");
  MESSAGE("launch rear squat: antiSquat 0=" << q0 * 57.2958f << " deg, 0.35=" << q1 * 57.2958f << " deg");
  CHECK(b1.first < b0.first * 0.90f);
  CHECK(std::fabs(b1.second - b0.second) < b0.second * 0.03f);
  CHECK(q1 < q0 * 0.90f);
}

TEST_CASE("a_locked_slide_heats_the_tread_and_rolling_cools_it") {
  Rig r(SurfaceType::Tarmac, -1.f, raceSpecFor("formula_v10"));
  r.car.setVelocity({40.f, 0.f, 0.f});
  RaceInput in; in.gear = 0;
  for (int i = 0; i < 500; ++i) r.car.step(in, DT);
  const float rolling = r.car.wheel(0).heat.treadC;
  in.brake = 1.f; in.abs = false;
  for (int i = 0; i < 1500 && r.car.speedMs() > 5.f; ++i) r.car.step(in, DT);
  const float slid = r.car.wheel(0).heat.treadC;
  in.brake = 0.f; in.gear = 4; in.throttle = 0.35f;
  for (int i = 0; i < 4000; ++i) r.car.step(in, DT);
  const float after = r.car.wheel(0).heat.treadC;
  MESSAGE("tread: rolling " << rolling << " C, after a locked stop " << slid << ", 4 s later " << after);
  CHECK(slid > rolling + 15.f);
  CHECK(after < slid - 3.f);
}

// The momentum in a wake is the drag of the car that made it (wakeDeficit)
TEST_CASE("a_tow_fades_with_distance_and_a_bigger_car_gives_more") {
  auto saving = [](float cdA, float gap, float aside) { const float d = 1.f - wakeDeficit(cdA, false, gap, aside); return 1.f - d * d; };
  MESSAGE("drag saved behind a road car (CdA 0.7) at 3, 10, 20, 50 m: " << saving(0.7f, 3, 0) << ", " << saving(0.7f, 10, 0) << ", "
          << saving(0.7f, 20, 0) << ", " << saving(0.7f, 50, 0) << "; behind a truck's 1.2 at 10 m " << saving(1.2f, 10, 0));
  CHECK(saving(0.7f, 3, 0) > 0.2f); CHECK(saving(0.7f, 3, 0) < 0.4f);
  CHECK(saving(0.7f, 20, 0) < 0.8f * saving(0.7f, 3, 0));
  CHECK(saving(0.7f, 50, 0) < 0.10f);
  CHECK(saving(1.2f, 10, 0) > 1.3f * saving(0.7f, 10, 0));
  CHECK(saving(0.7f, 10, 3) < 0.05f);  // out of line
}

TEST_CASE("off_track_tread_dirt_picks_up_on_gravel_and_cleans_on_tarmac") {
  Rig gRig(SurfaceType::Gravel);
  gRig.car.setVelocity({12.f, 0.f, 0.f});
  RaceInput in; in.gear = 2; in.throttle = 0.5f;
  for (int i = 0; i < 1500; ++i) gRig.car.step(in, DT);
  const float dirty = gRig.car.wheel(0).tyreDirt;
  MESSAGE("tread dirt after gravel run: " << dirty);
  CHECK(dirty > 0.5f);

  // Verify clean tarmac does not accumulate tread dirt
  Rig tRig(SurfaceType::Tarmac);
  tRig.car.setVelocity({20.f, 0.f, 0.f});
  for (int i = 0; i < 1000; ++i) tRig.car.step(in, DT);
  CHECK(tRig.car.wheel(0).tyreDirt == 0.f);
}

TEST_CASE("bushing_compliance_deflects_rear_toe_and_camber_smoothly") {
  auto rearToeAt = [](float latToeDegPerKN) {
    RaceCarSpec s = raceSpecFor("i4_na");
    s.rearLatToeDegPerKN = latToeDegPerKN;
    s.rearLongToeDegPerKN = 0.f;
    Rig r(SurfaceType::Tarmac, -1.f, s);
    r.car.setVelocity({25.f, 0.f, 0.f});
    RaceInput in; in.gear = 4; in.throttle = 0.35f; in.steer = 0.35f;
    for (int i = 0; i < 1000; ++i) r.car.step(in, DT);
    return r.car.wheel(3).steerAngle;  // outside rear in a left turn
  };
  const float stiff = rearToeAt(0.f);
  const float comp = rearToeAt(0.05f);
  MESSAGE("outside rear toe in left turn: stiff=" << stiff * 57.2958f
          << " deg, compliant=" << comp * 57.2958f << " deg");
  CHECK(stiff == doctest::Approx(0.f).epsilon(1e-6f));
  CHECK(comp > 0.0005f);
}

TEST_CASE("dirty_air_reduces_front_downforce_more_than_rear") {
  auto balanceAt = [](float dragK, float dfF, float dfR) {
    RaceCarSpec s = raceSpecFor("formula_v10");
    Rig r(SurfaceType::Tarmac, -1.f, s);
    r.car.setVelocity({60.f, 0.f, 0.f});
    r.car.setSlipstream(dragK, dfF, dfR);
    RaceInput in; in.gear = 0; in.brake = 0.f;
    for (int i = 0; i < 600; ++i) r.car.step(in, DT);
    const float fLoad = r.car.wheel(0).load + r.car.wheel(1).load;
    const float rLoad = r.car.wheel(2).load + r.car.wheel(3).load;
    return rLoad / std::max(fLoad, 1.f);
  };
  const float cleanRatio = balanceAt(1.f, 1.f, 1.f);
  const float wakeRatio = balanceAt(0.78f, 0.72f, 0.84f);
  MESSAGE("formula rear/front load ratio at 60 m/s: clean=" << cleanRatio
          << ", dirty air=" << wakeRatio);
  CHECK(wakeRatio > cleanRatio * 1.03f);
}

// Going forwards, steering left must turn the car left on every surface, sliding or not (the
// owner's report, 2026-12-21: in the gravel trap it went right)
TEST_CASE("steering_left_turns_left_on_every_surface") {
  for (const char* name : {"i4_na", "v6_60", "flat4_turbo_unequal"})
    for (SurfaceType st : {SurfaceType::Tarmac, SurfaceType::Grass, SurfaceType::Gravel, SurfaceType::Dirt})
      for (float side : {0.f, -6.f}) {
        auto yawFor = [&](float key) {
          Rig r(st, -1.f, raceSpecFor(name));
          r.car.setVelocity({20.f, side, 0.f});
          RaceInput in; in.gear = 3; in.throttle = 0.4f;
          float y = 0;
          for (int i = 0; i < 1500; ++i) { in.steer = r.car.steerFor(key); r.car.step(in, DT); y += r.car.angVel().z * DT; }
          return y * 57.3f;
        };
        const float left = yawFor(1.f), none = yawFor(0.f), right = yawFor(-1.f);
        CAPTURE(name); CAPTURE(int(st)); CAPTURE(side); CAPTURE(left); CAPTURE(none); CAPTURE(right);
        CHECK(left > none + 5.f);
        CHECK(right < none - 5.f);
      }
}

namespace {
const char* const kEveryCar[] = {"i4_na", "i6_pushrod", "v6_60", "i6", "v8_crossplane", "v12", "v8_flatplane",
                                 "flat4_turbo_unequal", "v8_crossplane_tube_headers", "vtwin", "formula_v10"};
}

// Rolled over, a car lies on the ground (review, 2026-12-21: only the wheels touched it, and it fell through)
TEST_CASE("an_overturned_car_lies_on_the_ground") {
  for (const char* name : kEveryCar)
    for (float push : {0.8f, 1.2f}) {
      Rig r(SurfaceType::Tarmac, -1.f, raceSpecFor(name));
      r.car.setVelocity({10.f, 0, 0});
      const RaceCarSpec& s = r.car.spec();
      RaceInput in; in.gear = 0;
      float low = 1e9f, energy0 = 0, least = 1;
      // (some, their wheels broken, slide for long: up to 14 s at these shoves; how long hangs on the smallest things in the tumble)
      for (int i = 0; i < 12000 || (i < 20000 && len(r.car.vel()) >= 0.5f); ++i) {
        // a hard shove at the roof for a third of a second
        in.brake = i < 300 ? 0.f : 1.f;  // (some land on their wheels, and would roll on)
        if (i < 300) r.car.addExternalForce({0, push * 3.f * s.mass * 9.81f, 0}, r.car.pos() + V3{0, 0, 0.7f});
        r.car.step(in, DT);
        low = std::fmin(low, r.car.pos().z);
        least = std::fmin(least, r.car.rot().rotate({0, 0, 1}).z);
        if (i == 300) energy0 = len(r.car.vel());
      }
      CAPTURE(name); CAPTURE(push); CAPTURE(low); CAPTURE(least); CAPTURE(energy0);
      CHECK(finiteCar(r.car));
      CHECK(low > 0.12f);                   // never through the ground
      CHECK(r.car.pos().z < 3.f);           // nor thrown off it
      CHECK(len(r.car.vel()) < 0.5f);       // and it comes to rest
    }
}

// 100 km/h to rest. Road tests: family cars 36-42 m, sports cars 32-37 m, full-size pickups 40-46 m
TEST_CASE("every_car_stops_as_its_kind_does") {
  auto stop = [](const char* name, SurfaceType st, bool abs) {
    RaceCarSpec s = raceSpecFor(name);
    s.absFitted = abs;
    Rig r(st, -1.f, s);
    r.car.setVelocity({27.78f, 0, 0});
    RaceInput in; in.gear = 0; in.brake = 1;
    const float x0 = r.car.pos().x;
    for (int i = 0; i < 15000 && r.car.speedMs() > 0.3f; ++i) r.car.step(in, DT);
    return r.car.pos().x - x0;
  };
  for (const char* name : kEveryCar) {
    if (std::string(name) == "formula_v10") continue;  // (its own test: downforce)
    const float d = stop(name, SurfaceType::Tarmac, true);
    const float gA = stop(name, SurfaceType::Dirt, true), gL = stop(name, SurfaceType::Dirt, false);
    MESSAGE(std::string(name) << ": tarmac " << d << " m; gravel road " << gA << " m, wheels locked " << gL << " m");
    const bool truck = std::string(name) == "v8_crossplane_tube_headers";
    CHECK(d > 31.f);
    // (the short 4x4: 44.5 m by MotorWeek's 136 ft from 60 mph on road tyres, 57 m by a brake maker's test of standard brakes)
    const bool trail = std::string(name) == "i6_pushrod";
    CHECK(d < (trail ? 50.f : truck ? 46.f : 42.f));
    // ABS lengthens a stop on gravel, by 27% at most (NHTSA, SAE 1999-01-1287)
    CHECK(gA > gL);
    CHECK(gA < 1.27f * gL);
  }
}

// Traction control must not leave a car rolling back down a hill it can climb
TEST_CASE("traction_control_starts_on_a_hill") {
  for (const char* name : {"i4_na", "v8_crossplane", "v8_crossplane_tube_headers", "flat4_turbo_unequal"})
    for (float grade : {0.3f, 0.4f}) {
      // (its own engine: the rig's small four cannot pull the truck up)
      std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + name + ".json");
      std::stringstream text; text << f.rdbuf();
      const auto cfg = es::parseConfig(text.str(), nullptr);
      REQUIRE(cfg);
      const Track flat = Track::flat(SurfaceType::Tarmac);
      struct { RaceCar car; } r{RaceCar(raceSpecFor(name), cfg->engine, cfg->car, flat, cfg->turbo)};
      r.car.reset({0, 0, 0}, 0);
      const float th = std::atan(grade), W = r.car.spec().mass * 9.81f;
      RaceInput in; in.gear = 1; in.throttle = 1; in.tractionControl = true;
      float back = 0;
      for (int i = 0; i < 6000; ++i) {
        in.brake = i < 300 ? 1.f : 0.f;
        r.car.addExternalForce({-W * std::sin(th), 0, W * (1.f - std::cos(th))}, r.car.pos());
        r.car.step(in, DT);
        back = std::fmin(back, r.car.pos().x);
      }
      CAPTURE(name); CAPTURE(grade); CAPTURE(back);
      CHECK(back > -0.5f);
      CHECK(r.car.speedMs() > 2.f);
    }
}

// Owner, 2026-12-21: is the travel so long that the wheels keep the ground when they should not?
// A wheel has mass: thrown off the ground it takes time to drop, and it hops at 10-16 Hz on a road car
TEST_CASE("wheels_have_mass_and_travel_is_a_real_cars") {
  for (const char* name : kEveryCar) {
    CAPTURE(name);
    for (Setup su : {Setup::Stock, Setup::Rally}) {
      const RaceCarSpec s = withSetup(raceSpecFor(name), su);
      Rig r(SurfaceType::Tarmac, -1.f, s);
      for (int i = 0; i < 1500; ++i) r.car.step(RaceInput{}, DT);
      const float rest = r.car.wheel(0).compression;
      float load = 0;
      for (int i = 0; i < 4; ++i) load += r.car.wheel(i).load;
      CHECK(load == doctest::Approx(s.mass * 9.81f).epsilon(0.02));
      CHECK(s.travel + rest < (s.mass > 2000.f || s.springBase > 0.f ? 0.32f : 0.28f));  // (the pickup has a truck's, the short 4x4 an off-roader's: a prior)
      if (s.openWheels) continue;
      const float wn = 2.f * 3.14159f * s.rideFreqF, corner = 0.5f * s.mass * s.frontWeight;
      const float hop = std::sqrt((s.tyreSpring + corner * wn * wn) / (s.unsprung * s.mass)) / 6.28318f;
      CAPTURE(hop);
      CHECK(hop > (s.springBase > 0.f ? 8.f : 9.f)); CHECK(hop < 16.f);  // (a beam axle and its 31-inch tyres are heavy)
      r.car.lift(1.f);
      for (int i = 0; i < 5; ++i) r.car.step(RaceInput{}, DT);
      CHECK(r.car.wheel(0).load == 0.f);
      CHECK(r.car.wheel(0).compression > 0.5f * rest);  // (it was at full droop at once)
      for (int i = 0; i < 350; ++i) r.car.step(RaceInput{}, DT);
      CHECK(r.car.wheel(0).compression < 0.4f * rest);
    }
  }
}
