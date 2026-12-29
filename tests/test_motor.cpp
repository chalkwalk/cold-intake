#include <doctest/doctest.h>
#include "CarStyle.h"
#include "Field.h"
#include "vehicle/RaceCar.h"
#include "es/EngineCore.h"
#include "es/PresetIO.h"
#include "es/Synth.h"
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <sstream>
#include <vector>

using namespace race;

namespace {
es::CarConfig ev() {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/ev_dual_motor.json");
  std::stringstream s; s << f.rdbuf();
  std::string err;
  auto c = es::parseConfig(s.str(), &err);
  REQUIRE_MESSAGE(c, err);
  return *c;
}

struct EvRig {
  es::CarConfig cfg = ev();
  Track track = Track::flat(SurfaceType::Tarmac);
  RaceCar car{raceSpecFor("ev_dual_motor"), cfg.engine, cfg.car, track};
  EvRig() { car.reset({0, 0, 0}, 0); }
};

// the motor layer alone at a steady speed and torque, 1 s after 0.5 s of settling
std::vector<float> motorSound(float rpm, float load) {
  es::Synth s(48000.f);
  s.requestConfig(std::make_shared<es::CarConfig>(ev()));
  s.pollConfig();
  es::LayerControl solo; solo.solo = true;
  s.setLayer(5, solo);
  s.setListener(es::ListenerPos::EngineBay);
  s.setMasterGain(1.f);
  es::Controls c; c.forced = true; c.forcedRpm = rpm; c.forcedLoad = load;
  s.setControls(c);
  std::vector<float> L(480), R(480), out;
  for (int b = 0; b < 250; ++b) {
    s.process(L.data(), R.data(), 480);
    if (b >= 150) out.insert(out.end(), L.begin(), L.end());
  }
  return out;
}
float level(const std::vector<float>& x, float hz) {  // amplitude of one frequency
  double re = 0, im = 0;
  for (size_t i = 0; i < x.size(); ++i) {
    const double w = 0.5 - 0.5 * std::cos(6.283185307 * double(i) / double(x.size()));
    re += w * x[i] * std::cos(6.283185307 * hz * double(i) / 48000.0);
    im += w * x[i] * std::sin(6.283185307 * hz * double(i) / 48000.0);
  }
  return float(4.0 * std::hypot(re, im) / double(x.size()));
}
}  // namespace

// Published for such a car: 0-100 km/h in 3.2-3.4 s, 257 km/h; the owner's figures: 0-100 mph 7.1 s, 0-150 mph ~18.5 s
TEST_CASE("the_electric_car_accelerates_as_published") {
  EvRig r;
  RaceInput in; in.gear = 1; in.throttle = 1;
  float t100 = 0, t200 = 0, top = 0, mph100 = 0, mph150 = 0;
  for (int i = 0; i < 45000; ++i) {
    r.car.step(in, 1e-3f);
    const float v = r.car.speedMs();
    if (!t100 && v > 27.78f) t100 = i * 1e-3f;
    if (!t200 && v > 55.56f) t200 = i * 1e-3f;
    if (!mph100 && v > 44.70f) mph100 = i * 1e-3f;
    if (!mph150 && v > 67.06f) mph150 = i * 1e-3f;
    top = std::fmax(top, v);
  }
  MESSAGE("0-100 " << t100 << " s, 0-200 " << t200 << " s, 0-100 mph " << mph100 << " s, 0-150 mph " << mph150 << " s, top " << top * 3.6f << " km/h, battery " << 100 * r.car.battery().soc() << "% " << r.car.battery().tempC() << " C");
  CHECK(t100 > 2.9f); CHECK(t100 < 3.6f);
  CHECK(mph100 > 6.5f); CHECK(mph100 < 7.5f);
  CHECK(mph150 > 17.5f); CHECK(mph150 < 19.5f);
  CHECK(top * 3.6f > 245.f); CHECK(top * 3.6f < 265.f);
  CHECK(r.car.battery().soc() < 0.9f);
  CHECK(r.car.battery().tempC() > 25.f);
}

// The speed limiter: power fades from 157 mph and is gone at 162 (the owner's understanding of the car)
TEST_CASE("the_electric_cars_limiter_fades_power_out") {
  const es::CarConfig c = ev();
  auto torque = [&](float mph) {
    es::EngineCore core(c.engine);
    const float rpm = mph * 0.44704f / 0.35f * 9.5493f * c.car.gearRatios[0] * c.car.finalDrive;
    float t = 0;
    for (int i = 0; i < 500; ++i) t = core.step(1e-3f, rpm, 1.f, 101325.f, true).indicatedNm;
    return t;
  };
  const float at155 = torque(155.f), at157 = torque(157.f), mid = torque(159.5f), at162 = torque(162.1f);
  CHECK(at157 > 0.95f * at155);
  CHECK(mid == doctest::Approx(0.5f * at157).epsilon(0.08));
  CHECK(at162 < 1.f);
}

TEST_CASE("the_motors_brake_the_car_and_charge_the_battery") {
  EvRig r;
  r.car.setVelocity({40, 0, 0});
  RaceInput in; in.gear = 1;
  const float s0 = r.car.battery().soc();
  for (int i = 0; i < 2000; ++i) r.car.step(in, 1e-3f);
  const float lift = (40.f - r.car.speedMs()) / 2.f;
  MESSAGE("lift-off " << lift << " m/s2, motor torque " << r.car.motorTorqueNm());
  CHECK(lift > 0.8f); CHECK(lift < 3.f);
  CHECK(r.car.motorTorqueNm() < -50.f);
  CHECK(r.car.battery().soc() > s0);
  // a gentle stop: mostly the motors', the discs stay cool
  in.brake = 0.2f;
  while (r.car.speedMs() > 5.f) r.car.step(in, 1e-3f);
  CHECK(r.car.wheel(0).brakeTempC < 60.f);
  for (int i = 0; i < 4000; ++i) r.car.step(in, 1e-3f);
  CHECK(std::fabs(r.car.speedMs()) < 0.1f);
}

TEST_CASE("lifting_off_brakes_by_the_level_chosen") {
  // deceleration beyond coasting, g, a moment after lifting off at a speed
  auto lift = [](int level, float v, float soc = 0.6f) {
    EvRig r; const_cast<Battery&>(r.car.battery()).charge(soc);
    r.car.setVelocity({v, 0, 0});
    RaceInput in; in.gear = 1; in.regen = level;
    for (int i = 0; i < 300; ++i) r.car.step(in, 1e-3f);
    const float a = r.car.speedMs();
    for (int i = 0; i < 200; ++i) r.car.step(in, 1e-3f);
    return (a - r.car.speedMs()) / 0.2f / 9.81f;
  };
  const float coast = lift(0, 20.f);
  CHECK(coast < 0.03f);
  float last = coast;
  for (int level = 1; level <= kOnePedal; ++level) {
    const float g = lift(level, 20.f);
    MESSAGE("level " << level << ": " << g << " g");
    if (level == kOnePedal) CHECK(g == doctest::Approx(last).epsilon(0.05));  // (as strong as 3: it only goes on to a stop)
    else CHECK(g > last + 0.02f);
    last = g;
  }
  CHECK(last - coast == doctest::Approx(0.20f).epsilon(0.1));  // (the owner's; 0.25 in a track setup)
  {
    EvRig t; const_cast<Battery&>(t.car.battery()).charge(0.6f);
    RaceCar car{withSetup(raceSpecFor("ev_dual_motor"), Setup::Track), t.cfg.engine, t.cfg.car, t.track};
    car.reset({0, 0, 0}, 0); car.setVelocity({20, 0, 0});
    RaceInput in; in.gear = 1; in.regen = 3;
    for (int i = 0; i < 300; ++i) car.step(in, 1e-3f);
    const float a = car.speedMs();
    for (int i = 0; i < 200; ++i) car.step(in, 1e-3f);
    CHECK((a - car.speedMs()) / 0.2f / 9.81f - coast == doctest::Approx(0.25f).epsilon(0.1));
  }
  CHECK(lift(kOnePedal, 20.f, 1.f) == doctest::Approx(coast).epsilon(0.1));  // a full battery takes nothing, as the manual warns
}

// The pedal asks for a speed (the owner): it drives or brakes by the difference between that and the car's
TEST_CASE("the_electric_cars_pedal_asks_for_a_speed") {
  auto pull = [](int level, float v, float pedal) {  // m/s2, half a second on
    EvRig r; const_cast<Battery&>(r.car.battery()).charge(0.6f);
    r.car.setVelocity({v, 0, 0});
    RaceInput in; in.gear = 1; in.regen = level; in.throttle = pedal;
    for (int i = 0; i < 300; ++i) r.car.step(in, 1e-3f);
    const float a = r.car.speedMs();
    for (int i = 0; i < 100; ++i) r.car.step(in, 1e-3f);
    return (r.car.speedMs() - a) / 0.1f;
  };
  // the same pedal drives a slow car and brakes a fast one
  CHECK(pull(3, 10.f, 0.25f) > 0.5f);
  CHECK(pull(3, 45.f, 0.25f) < pull(0, 45.f, 0.25f) - 0.5f);
  // let up further it brakes harder, and no more than the level allows; every level alike before that. (At 36 m/s a half is where it is)
  const float free = pull(0, 36.f, 0.f), a = pull(3, 36.f, 0.42f) - free, b = pull(3, 36.f, 0.25f) - free, c = pull(3, 36.f, 0.f) - free;
  CAPTURE(free); CAPTURE(a); CAPTURE(b); CAPTURE(c);
  CHECK(a < -0.2f); CHECK(b < a - 0.3f); CHECK(c < b - 0.3f);
  CHECK(pull(1, 36.f, 0.25f) == doctest::Approx(pull(1, 36.f, 0.f)).epsilon(0.03));
  CHECK(pull(2, 36.f, 0.42f) == doctest::Approx(a + free).epsilon(0.03));
  // coasting: nothing, however far it is let up
  CHECK(pull(0, 36.f, 0.25f) == doctest::Approx(free).epsilon(0.03));
  // held at a quarter, a half and three quarters it settles near 40, 80 and 120 mph, from above and from below: a little under, as the air has to be paid for
  for (int q = 1; q <= 3; ++q)
    for (float from : {5.f, 65.f}) {
      EvRig r; r.car.setVelocity({from, 0, 0});
      RaceInput in; in.gear = 1; in.regen = 3; in.throttle = 0.25f * float(q);
      for (int i = 0; i < 60000; ++i) r.car.step(in, 1e-3f);
      const float mph = r.car.speedMs() / 0.44704f;
      MESSAGE(q << " quarters of the pedal: " << mph << " mph");
      CHECK(mph > 40.f * float(q) - 9.f); CHECK(mph < 40.f * float(q) + 2.f);
    }
}

TEST_CASE("the_first_level_slows_it_as_a_petrol_car_and_the_third_lets_it_roll") {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i6.json");
  std::stringstream s; s << f.rdbuf();
  const auto six = es::parseConfig(s.str(), nullptr);
  REQUIRE(six);
  const Track flat = Track::flat(SurfaceType::Tarmac);
  auto slows = [](RaceCar& car, int gear, int level) {  // g, over a second from 20 m/s
    car.reset({0, 0, 0}, 0); car.setVelocity({20, 0, 0});
    RaceInput in; in.gear = gear; in.regen = level;
    for (int i = 0; i < 1500; ++i) car.step(in, 1e-3f);
    const float a = car.speedMs();
    for (int i = 0; i < 1000; ++i) car.step(in, 1e-3f);
    return (a - car.speedMs()) / 9.81f;
  };
  RaceCar petrol{raceSpecFor("i6"), six->engine, six->car, flat};
  EvRig r;
  const float third = slows(petrol, 3, 0), second = slows(petrol, 2, 0), one = slows(r.car, 1, 1);
  MESSAGE("petrol: " << third << " g in third, " << second << " in second; level 1: " << one);
  CHECK(one > third); CHECK(one < 1.15f * second);
  // level 3: down to some 10 mph, then on at a creep
  r.car.reset({0, 0, 0}, 0); r.car.setVelocity({20, 0, 0});
  RaceInput in; in.gear = 1; in.regen = 3;
  float t = 0, at5 = 0;
  for (; t < 40.f; t += 1e-3f) { r.car.step(in, 1e-3f); if (at5 == 0.f && r.car.speedMs() < 5.5f) at5 = t; }
  MESSAGE("12 mph after " << at5 << " s, " << r.car.speedMs() << " m/s after 40");
  CHECK(at5 > 0.f); CHECK(at5 < 9.f);
  CHECK(r.car.speedMs() > 1.f);
}

TEST_CASE("coasting_the_brake_pedal_still_charges_the_battery_first") {
  EvRig r; const_cast<Battery&>(r.car.battery()).charge(0.6f);
  r.car.setVelocity({25, 0, 0});
  RaceInput in; in.gear = 1; in.regen = 0; in.brake = 0.2f;
  float most = 0;
  const float cool = r.car.wheel(0).brakeTempC;
  for (int i = 0; i < 1500; ++i) { r.car.step(in, 1e-3f); most = std::fmin(most, r.car.battery().powerW()); }
  CHECK(most < -50e3f);
  CHECK(r.car.wheel(0).brakeTempC < cool + 2.f);
}

TEST_CASE("one_pedal_stops_the_car_and_holds_it") {
  for (float down : {0.f, 0.08f}) {  // on the level, and down a hill (the car pushed on by a share of its weight)
    EvRig r;
    r.car.setVelocity({15, 0, 0});
    RaceInput in; in.gear = 1; in.regen = kOnePedal;
    auto push = [&] { r.car.addExternalForce({down * 2200.f * 9.81f, 0, 0}, r.car.pos()); };
    float t = 0;
    for (; t < 15.f && std::fabs(r.car.speedMs()) > 0.02f; t += 1e-3f) {
      r.car.step(in, 1e-3f);
      push();
    }
    CAPTURE(down);
    MESSAGE("stopped after " << t << " s");
    CHECK(t < 12.f);
    const V3 at = r.car.pos();
    for (int i = 0; i < 5000; ++i) {
      r.car.step(in, 1e-3f);
      push();
    }
    CHECK(len(r.car.pos() - at) < 0.25f);
    CHECK(r.car.brakeLight());
    in.throttle = 0.5f;  // and lets it go
    for (int i = 0; i < 1000; ++i) r.car.step(in, 1e-3f);
    CHECK(r.car.speedMs() > 2.f);
    CHECK_FALSE(r.car.brakeLight());
  }
  // the other levels let it roll
  EvRig r; r.car.setVelocity({4, 0, 0});
  RaceInput in; in.gear = 1; in.regen = 3;
  for (int i = 0; i < 5000; ++i) r.car.step(in, 1e-3f);
  CHECK(r.car.speedMs() > 0.1f);
  CHECK_FALSE(r.car.brakeLight());
}

TEST_CASE("the_motors_brake_within_the_batterys_limit_and_on_through_abs") {
  EvRig r; const_cast<Battery&>(r.car.battery()).charge(0.6f);
  r.car.setVelocity({65, 0, 0});
  RaceInput in; in.gear = 1; in.regen = kOnePedal; in.brake = 0.2f;
  float most = 0;
  for (int i = 0; i < 3000; ++i) { r.car.step(in, 1e-3f); if (i > 700) most = std::fmin(most, r.car.battery().powerW()); }  // (once in gear)
  CHECK(most > -1.1f * r.car.battery().spec().regenW);
  CHECK(most < -0.7f * r.car.battery().spec().regenW);
  // a full stop from 30 m/s, ABS at work: still 0.35 g of it theirs
  r.car.reset({0, 0, 0}, 0); r.car.setVelocity({30, 0, 0});
  in.brake = 1.f;
  float kw = 0, v = 0; int abs = 0;
  for (int i = 0; i < 600; ++i) { r.car.step(in, 1e-3f); if (i >= 300) { kw -= r.car.battery().powerW() / 300e3f; v += r.car.speedMs() / 300.f; abs += r.car.absActive(); } }
  const float g = kw * 1000.f / 0.93f / (2200.f * 9.81f * v);
  MESSAGE("under ABS the motors do " << g << " g, ABS in " << abs << " of 300 steps");
  CHECK(abs > 100); CHECK(g > 0.25f); CHECK(g < 0.42f);
}

TEST_CASE("the_electric_car_reverses_and_has_one_gear") {
  EvRig r;
  RaceInput in; in.gear = 3; in.throttle = 0.3f;
  for (int i = 0; i < 500; ++i) r.car.step(in, 1e-3f);
  CHECK(r.car.gear() == 1);
  CHECK(r.car.speedMs() > 0.5f);
  in.throttle = 0; in.brake = 1;
  for (int i = 0; i < 3000; ++i) r.car.step(in, 1e-3f);
  in.gear = -1; in.brake = 0; in.throttle = 0.3f;
  for (int i = 0; i < 2000; ++i) r.car.step(in, 1e-3f);
  CHECK(r.car.speedMs() < -1.f);
}

TEST_CASE("battery_limits_follow_charge_and_heat") {
  Battery b;
  CHECK(b.driveLimit() == doctest::Approx(1.f));
  b.charge(1.f); CHECK(b.regenLimit() == doctest::Approx(0.f));
  b.charge(0.05f); CHECK(b.driveLimit() < 0.7f);
  b.charge(0.f); CHECK(b.driveLimit() == 0.f);
  b.charge(0.5f, 65.f); CHECK(b.driveLimit() == doctest::Approx(0.4f));
  // energy: 100 kW for a tenth of an hour is 10 kWh and the losses
  b.charge(0.9f);
  for (int i = 0; i < 360; ++i) b.step(100e3f, 1.f);
  const float used = (0.9f - b.soc()) * 80.f;
  CHECK(used > 10.f); CHECK(used < 12.f);
}

// The computer driver laps it, and the battery and brakes see it through
TEST_CASE("the_computer_driver_laps_the_electric_car") {
  const Track t = Track::layout(0);
  const ReferenceLap r = referenceLap(t, ev(), "ev_dual_motor"), h = referenceLap(t, [] {
    std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i4_na.json");
    std::stringstream s; s << f.rdbuf();
    return *es::parseConfig(s.str(), nullptr);
  }(), "i4_na");
  MESSAGE("electric car: standing " << r.standing << " s, flying " << r.flying << " s; hatch " << h.flying << " s");
  CHECK(r.flying > 0.f);
  CHECK(r.flying < h.flying);
}

// The sound's lines sit where the motor's poles, the inverter and the gears put them, and move with speed
TEST_CASE("motor_sound_follows_its_geometry") {
  const es::MotorSpec m = ev().engine.motor;
  for (float rpm : {4500.f, 9000.f}) {
    const auto x = motorSound(rpm, 1.f);
    const float f = rpm / 60.f;
    const float between = level(x, f * 26.3f) + 1e-7f;
    CAPTURE(rpm);
    CHECK(level(x, f * 8) > 10.f * between);    // two a pole pair
    CHECK(level(x, f * 24) > 10.f * between);
    CHECK(level(x, f * 48) > 10.f * between);   // the slots
    CHECK(level(x, f * m.z1) > 10.f * between); // the first gear mesh
    CHECK(level(x, 2 * m.pwmRearHz) + level(x, m.pwmRearHz + 3 * 4 * f) > 5.f * between);  // the inverter
  }
  // louder under load than coasting, silent at rest
  auto rms = [](const std::vector<float>& x) { double s = 0; for (float v : x) s += v * v; return std::sqrt(s / double(x.size())); };
  const double full = rms(motorSound(9000.f, 1.f)), coast = rms(motorSound(9000.f, 0.f)), rest = rms(motorSound(0.f, 0.f));
  MESSAGE("rms " << full << " full load, " << coast << " coasting, " << rest << " at rest");
  CHECK(full > 2.0 * coast);
  CHECK(coast > 1e-4);
  CHECK(rest < 1e-3 * full);
}

// --- damage (Damage.h, DESIGN §17): what an electric car has to break ---

namespace {
void strike(RaceCar& c, V3 at, V3 dir, float speed, float soft = 1.f) { c.impact(c.pos() + at, dir, speed, soft); }
void drive(RaceCar& c, float seconds, float throttle, float brake = 0.f) {
  RaceInput in; in.gear = 1; in.throttle = throttle; in.brake = brake;
  for (int i = 0; i < int(seconds * 1000); ++i) c.step(in, 1e-3f);
}
}  // namespace

TEST_CASE("a_crash_that_fires_the_airbags_cuts_the_high_voltage") {
  const V3 box = raceSpecFor("ev_dual_motor").boxSize;
  struct Blow { const char* what; V3 at, dir; };
  for (const Blow& b : {Blow{"nose", {0.5f * box.x, 0, 0}, {-1, 0, 0}}, Blow{"tail", {-0.5f * box.x, 0, 0}, {1, 0, 0}}, Blow{"side", {0, 0.5f * box.y, 0}, {0, -1, 0}}}) {
    CAPTURE(b.what);
    EvRig mild, hard;
    strike(mild.car, b.at, b.dir, 6.5f);
    strike(hard.car, b.at, b.dir, 8.f);
    CHECK(!mild.car.damage().cutOff());
    CHECK(mild.car.damage().power() > 0.f);
    CHECK(hard.car.damage().cutOff());
    CHECK(hard.car.damage().power() <= 0.f);
  }
  // it rolls on without drive, neither using nor making current, and its friction brakes stop it
  EvRig r;
  drive(r.car, 4.f, 1.f);
  strike(r.car, {0.5f * box.x, 0, 0}, {-1, 0, 0}, 9.f);
  drive(r.car, 0.2f, 0.f);
  const float v0 = r.car.speedMs(), soc = r.car.battery().soc();
  drive(r.car, 2.f, 1.f);
  const float v1 = r.car.speedMs();
  drive(r.car, 4.f, 0.f, 0.8f);
  MESSAGE("cut off at " << v0 * 3.6f << " km/h; 2 s of full pedal later " << v1 * 3.6f << "; after 4 s of braking " << r.car.speedMs() * 3.6f);
  CHECK(v1 < v0);
  CHECK(v1 > 0.8f * v0);
  CHECK(std::fabs(r.car.speedMs()) < 0.5f);
  CHECK(r.car.battery().soc() == soc);
  r.car.repair();
  CHECK(r.car.damage().power() == 1.f);
  strike(r.car, {-0.5f * box.x, 0, 0}, {1, 0, 0}, 9.f);
  CHECK(r.car.damage().cutOff());  // (still an electric car once repaired)
}

TEST_CASE("a_broken_corner_leaves_the_other_axles_motor") {
  const RaceCarSpec s = raceSpecFor("ev_dual_motor");
  const float rear = -s.wheelbase * s.frontWeight, front = s.wheelbase * (1.f - s.frontWeight);
  EvRig whole, noRear, noFront;
  strike(noRear.car, {rear, 0.5f * s.boxSize.y, 0}, {0, -1, 0}, 6.5f);
  strike(noFront.car, {front, 0.5f * s.boxSize.y, 0}, {0, -1, 0}, 6.5f);
  REQUIRE(noRear.car.damage().broken(2));
  REQUIRE(noFront.car.damage().broken(0));
  CHECK(!noRear.car.damage().cutOff());
  CHECK(noRear.car.damage().axleDrives(0));
  CHECK(!noRear.car.damage().axleDrives(1));
  CHECK(!noFront.car.damage().axleDrives(0));
  CHECK(noFront.car.damage().axleDrives(1));
  float v[3];
  int k = 0;
  for (EvRig* r : {&whole, &noRear, &noFront}) { drive(r->car, 4.f, 1.f); v[k++] = r->car.speedMs() * 3.6f; }
  MESSAGE("4 s of full pedal: whole " << v[0] << " km/h, rear motor out " << v[1] << ", front motor out " << v[2]);
  CHECK(v[1] > 15.f);
  CHECK(v[2] > 15.f);
  CHECK(v[1] < 0.75f * v[0]);
  CHECK(v[2] < 0.85f * v[0]);
}

TEST_CASE("without_coolant_an_electric_car_goes_on_until_its_motors_are_hot") {
  const V3 box = raceSpecFor("ev_dual_motor").boxSize;
  EvRig r, whole;
  strike(r.car, {0.5f * box.x, 0, 0}, {-1, 0, 0}, 6.f);
  CHECK(r.car.damage().coolantLost());
  CHECK(!r.car.damage().cutOff());
  drive(r.car, 4.f, 1.f);
  drive(whole.car, 4.f, 1.f);
  CHECK(r.car.speedMs() > 0.93f * whole.car.speedMs());  // (nothing to feel at first)
  // hard laps: ~200 kW on average. And full power for ever with the loop whole
  DriveUnits dry, wet;
  float t = 0;
  while (dry.limit() >= 1.f && t < 3600.f) { dry.step(14e3f, 0.01f, false); wet.step(28e3f, 0.01f, true); t += 0.01f; }
  MESSAGE("without coolant, power starts to fall after " << t / 60.f << " min of hard driving");
  CHECK(t > 90.f);
  CHECK(t < 600.f);
  for (int i = 0; i < 360000; ++i) wet.step(28e3f, 0.01f, true);
  CHECK(wet.limit() == 1.f);
}

TEST_CASE("the_battery_in_the_floor_is_hurt_from_below_and_guarded_at_the_sides") {
  const V3 box = raceSpecFor("ev_dual_motor").boxSize;
  EvRig bump, scrape, slam, side;
  const V3 floor{0, 0.3f, -0.3f}, up{0, 0, 1};
  strike(bump.car, floor, up, 2.5f, 0.6f);
  strike(scrape.car, floor, up, 5.f, 0.6f);
  strike(slam.car, floor, up, 8.f, 0.6f);
  CHECK(bump.car.damage().pack() == 1.f);
  CHECK(scrape.car.damage().pack() < 1.f);
  CHECK(!scrape.car.damage().cutOff());
  CHECK(slam.car.damage().cutOff());
  // a pole at 32 km/h: 206 and 235 mm in NHTSA's tests of two such cars
  strike(side.car, {0, 0.5f * box.y, 0}, {0, -1, 0}, 32.3f / 3.6f);
  REQUIRE(side.car.damage().dentCount() == 1);
  CHECK(side.car.damage().dents()[0].depth == doctest::Approx(0.22f).epsilon(0.07));
  CHECK(side.car.damage().pack() == 1.f);
}

// The rear inverter switches at 10 kHz, the front at 8: the dead motor's falls silent, the other's goes on
TEST_CASE("a_motor_that_is_out_falls_silent") {
  auto sound = [](bool rearOn, bool rearTurns) {
    es::Synth s(48000.f);
    s.requestConfig(std::make_shared<es::CarConfig>(ev()));
    s.pollConfig();
    es::LayerControl solo; solo.solo = true;
    s.setLayer(5, solo);
    s.setListener(es::ListenerPos::EngineBay);
    s.setMasterGain(1.f);
    es::Controls c; c.external = true; c.externalRpm = 3000.f; c.externalTorqueNm = 200.f; c.externalSpeedMs = 15.f;
    for (auto& t : c.tyres) t.rollSpeed = 15.f;
    c.motorOn[1] = rearOn; c.motorTurns[1] = rearTurns;
    s.setControls(c);
    std::vector<float> L(480), R(480), out;
    for (int b = 0; b < 500; ++b) {
      s.process(L.data(), R.data(), 480);
      if (b >= 400) out.insert(out.end(), L.begin(), L.end());
    }
    return out;
  };
  const auto both = sound(true, true), one = sound(false, false);
  const float side = 3.f * 200.f;  // three electrical orders at 3000 rpm and 4 pole pairs
  MESSAGE("inverters, both motors: front " << level(both, 8000.f - side) << ", rear " << level(both, 10000.f - side)
          << "; rear out: front " << level(one, 8000.f - side) << ", rear " << level(one, 10000.f - side));
  CHECK(level(both, 10000.f - side) > 1e-6f);
  CHECK(level(one, 10000.f - side) < 0.02f * level(both, 10000.f - side));
  CHECK(level(one, 8000.f - side) > 0.5f * level(both, 8000.f - side));
}
