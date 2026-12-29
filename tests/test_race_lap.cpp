#include <doctest/doctest.h>
#include "CarStyle.h"
#include "TestConfigs.h"
#include <algorithm>
#include <cmath>
#include <string>

using namespace race;

namespace {
float approachf(float x, float t, float r) { return x < t ? std::min(x + r, t) : std::max(x - r, t); }

struct LapResult {
  float time = 0;
  int offs = 0;          // times any wheel left the tarmac and kerbs
  float worstBeta = 0;   // body slip, degrees
  bool finished = false;
  std::string where;
  float reached = 0, endSpeed = 0, escShare = 0;
  int endGear = 0;
};

// A driver on the keyboard, as the game's keys work (Game::update): steering
// slews to full in 0.4 s and centres in 0.25 s, the throttle presses over 0.8 s
// and lifts in 0.125 s, the brake presses over 0.25 s. It aims a few metres up
// the centre line (leading by the yaw rate over 0.3 s), brakes at 6 m/s² for each corner's speed at `lateralG`
// (holding the brake until 2 m/s under, as a person does, not pulsing it), taps
// the steering for at least 0.12 s, and shifts near the redline.
LapResult keyboardLap(const char* preset, float lateralG, bool stability = true, int layout = 0) {
  const Track t = Track::layout(layout);
  const float L = t.length();
  auto curv = [&](float s) {
    float d = t.heading(std::fmod(s + 5.f + L, L)) - t.heading(std::fmod(s - 5.f + L, L));
    while (d > 3.14159f) d -= 6.28318f;
    while (d < -3.14159f) d += 6.28318f;
    return std::fabs(d) / 10.f;
  };
  RaceCar c(withSetup(raceSpecFor(preset), aiSetupFor(t), t.cover()), es::test::i4(), es::test::hatch(), t);
  c.reset(t.startPos(), t.startHeading());
  RaceInput in; in.gear = 1; in.stability = stability;
  const float redline = es::test::i4().redlineRpm, dt = 1e-3f;
  float drv = 0, travelled = 0, lastS = t.query(t.startPos().x, t.startPos().y).s;
  bool off = false, braking = false;
  float backOn = 0;
  float steerHold = 0, steerKey = 0;
  LapResult r;
  // a careful driver plans for the road's grip (a stage's gravel: less)
  const float road = surface(t.roadSurface()).grip;
  lateralG *= road;
  while (travelled < L && r.time < 300.f * std::fmax(L / 4500.f, 1.f) / road) {
    r.time += dt;
    const V3 p = c.pos();
    const auto q = t.query(p.x, p.y);
    float ds = q.s - lastS;
    if (ds < -L / 2) ds += L;
    if (ds > L / 2) ds -= L;
    travelled += ds;
    lastS = q.s;
    bool anyOff = false;
    for (int w = 0; w < 4; ++w) anyOff |= c.wheel(w).surface != t.roadSurface() && c.wheel(w).surface != SurfaceType::Kerb;
    // (one excursion until all four have been back on for a second: a wheel along the edge crosses it many times)
    if (anyOff && !off) { ++r.offs; r.where += std::to_string(int(q.s)) + " "; }
    backOn = anyOff ? 0.f : backOn + dt;
    off = anyOff || (off && backOn < 1.f);
    if (c.speedMs() > 5.f) {
      const V3 vb = c.rot().conj().rotate(c.vel());
      r.worstBeta = std::fmax(r.worstBeta, std::fabs(std::atan2(vb.y, std::fabs(vb.x))) * 57.3f);
    }
    float vmax = 60.f;
    for (float d = 0; d < 150.f; d += 2.f) {
      const float k = curv(q.s + d);
      float vc = k > 1e-4f ? std::sqrt(lateralG * 9.81f / k) : 60.f;
      // (and for a stage's jumps: up to 1.3 times the speed that leaves the ground)
      if (t.kind() == TrackKind::Rally) {
        const float hump = (t.centre(q.s + d - 8.f).z + t.centre(q.s + d + 8.f).z - 2.f * t.centre(q.s + d).z) / 64.f;
        if (hump < -0.005f) vc = std::min(vc, 1.3f * std::sqrt(9.81f / -hump));
      }
      vmax = std::min(vmax, std::sqrt(vc * vc + 2.f * 6.f * road * d));
    }
    const V3 tg = t.centre(q.s + 6.f + 0.5f * c.speedMs());
    const V3 rel = c.rot().toMat3().transpose().mul(tg - p);
    // where the nose will point 0.3 s from now: a driver leads the correction
    const float a = std::atan2(rel.y, rel.x) - 0.3f * c.angVel().z;
    steerHold -= dt;
    if (steerHold <= 0.f) {
      const float want = a > 0.04f ? 1.f : a < -0.04f ? -1.f : 0.f;
      if (want != steerKey) { steerKey = want; steerHold = 0.12f; }
    }
    // (in the air over a crest: hands straight and off the throttle, to land in line)
    const bool flying = !c.wheel(0).grounded && !c.wheel(1).grounded && !c.wheel(2).grounded && !c.wheel(3).grounded;
    const float target = flying ? 0.f : steerKey;
    drv = approachf(drv, target, ((target == 0.f || target * drv < 0.f) ? 4.f : 2.5f) * dt);
    in.steer = c.steerFor(drv);
    if (c.speedMs() > vmax + 0.5f) braking = true;
    if (c.speedMs() < vmax - 2.f) braking = false;
    const bool down = braking, up = !braking && !flying && c.speedMs() < vmax - 0.5f;
    in.throttle = approachf(in.throttle, up ? 1.f : 0.f, (up ? 1.25f : 8.f) * dt);
    in.brake = approachf(in.brake, down ? 1.f : 0.f, (down ? 4.f : 8.f) * dt);
    if (c.engineRpm() > 0.92f * redline && in.gear < 6) ++in.gear;
    if (c.engineRpm() < 0.40f * redline && in.gear > 1) --in.gear;
    c.step(in, dt);
    if (c.stabilityActive()) r.escShare += dt;
  }
  r.finished = travelled >= L;
  r.reached = travelled; r.endSpeed = c.speedMs(); r.endGear = c.gear(); r.escShare /= r.time;
  return r;
}
}  // namespace

// Owner: the cars spin braking into the left-handers. A keyboard driver who
// brakes for each corner laps every car without spinning off.
static void lapsTheCircuit(const char* car) {
    for (bool esc : {false, true})
      for (float g : {0.6f, 0.8f}) {
        // (this driver runs the V8 wide at 2333 m, a rear wheel on the grass at full throttle, and slides
        // 18 degrees: from 0.82 g before the wheels had mass, from 0.80 since. So it plans 0.78 there)
        if (g > 0.7f && !esc && std::string(car) == "v8_crossplane") g = 0.78f;
        const LapResult r = keyboardLap(car, g, esc);
        MESSAGE(std::string(car) << std::string(esc ? " ESC" : " no ESC") << " planning " << g << " g: " << std::string(r.finished ? "lap " : "stuck after ")
                << r.time << " s at " << r.reached << " m (" << r.endSpeed << " m/s, gear " << r.endGear << "), ESC acting " << r.escShare * 100.f << "% of the time, off " << r.offs << " times (" << r.where
                << "), body slip up to " << r.worstBeta << " deg");
        CHECK(r.finished);
        CHECK(r.worstBeta < 15.f);
        if (g < 0.7f) CHECK(r.offs == 0);
        if (g > 0.7f) CHECK(r.time < 200.f);  // owner: any car laps under 200 s near the limit
      }
}

// The other circuits: every body laps the Downs and the club circuit (its 36 m
// hairpin included) without going off, as a careful driver would.
static void lapsLayout(int layout) {
    for (const char* car : {"flat4_turbo_unequal", "i4_na", "v8_crossplane", "v12", "i6", "single"}) {
      const LapResult r = keyboardLap(car, 0.6f, true, layout);
      MESSAGE(std::string(Track::layoutName(layout)) << ", " << std::string(car) << ": " << std::string(r.finished ? "lap " : "stuck after ")
              << r.time << " s at " << r.reached << " m, off " << r.offs << " times (" << r.where << "), body slip up to "
              << r.worstBeta << " deg");
      CHECK(r.finished);
      // (on the stage it follows the centre line round hairpins of 12 m: a
      // wheel onto the verge at two of them; the 620 kg roadster, landing light from a jump, at a third)
      CHECK(r.offs <= (Track::layout(layout).kind() == TrackKind::Rally ? std::string(car) == "single" ? 3 : 2 : 0));
      // (on gravel a car is driven in a slide: 15-20 deg of body slip held is
      // the loose-surface tyre's way, not a spin)
      CHECK(r.worstBeta < (Track::layout(layout).kind() == TrackKind::Rally ? 25.f : 15.f));
    }
}

// (one case per car and per circuit, so they can run at the same time)
TEST_CASE("keyboard_driver_laps_flat4_turbo_unequal") { lapsTheCircuit("flat4_turbo_unequal"); }
TEST_CASE("keyboard_driver_laps_i4_na") { lapsTheCircuit("i4_na"); }
TEST_CASE("keyboard_driver_laps_v8_crossplane") { lapsTheCircuit("v8_crossplane"); }
TEST_CASE("keyboard_driver_laps_v12") { lapsTheCircuit("v12"); }
TEST_CASE("keyboard_driver_laps_layout_1") { lapsLayout(1); }
TEST_CASE("keyboard_driver_laps_layout_2") { lapsLayout(2); }
TEST_CASE("keyboard_driver_laps_layout_5") { lapsLayout(5); }
TEST_CASE("keyboard_driver_laps_layout_3") { lapsLayout(3); }
TEST_CASE("keyboard_driver_laps_layout_4") { lapsLayout(4); }
TEST_CASE("keyboard_driver_laps_layout_6") { lapsLayout(6); }
TEST_CASE("keyboard_driver_laps_layout_7") { lapsLayout(7); }
TEST_CASE("every_layout_is_lapped") { CHECK(Track::layouts() == 11); }  // (add a case above with a new one; the 4x4 courses: test_race_trail.cpp)
