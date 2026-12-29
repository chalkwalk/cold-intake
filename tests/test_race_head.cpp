// The driver's head (race/sim/Head).
#include "Head.h"
#include "Track.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <doctest/doctest.h>

using namespace race;

namespace {
struct Swing { V3 most{0, 0, 0}, last{0, 0, 0}; float pitch = 0; };
// an acceleration (car frame, level road) held for `hold` s, then nothing
Swing push(V3 a, float hold, float total, HeadRoom room = {}) {
  Head h;
  V3 v{0, 0, 0};
  Swing s;
  for (float t = 0; t < total; t += 0.001f) {
    h.step(v, M3{}, room, 0.001f);
    if (t < hold) v += a * 0.001f;
    const V3 o = h.offset();
    s.most = {std::max(s.most.x, std::fabs(o.x)), std::max(s.most.y, std::fabs(o.y)), std::max(s.most.z, std::fabs(o.z))};
    s.pitch = std::max(s.pitch, h.pitch());
    s.last = o;
  }
  return s;
}
}  // namespace

TEST_CASE("the_head_is_thrown_against_the_push_and_comes_back") {
  Head h;
  V3 v{0, 0, 0};
  for (int i = 0; i < 1500; ++i) { h.step(v, M3{}, {}, 0.001f); v += V3{-9.81f, 0, 0} * 0.001f; }
  CHECK(h.offset().x > 0.04f);   // braking at 1 g: forward
  CHECK(h.offset().x < 0.15f);   // less than a passenger's 200 mm
  CHECK(h.pitch() == doctest::Approx(0.f));
  const Swing left = push({0, 6.f, 0}, 1.5f, 1.5f), after = push({0, 6.f, 0}, 1.f, 4.f);
  CHECK(left.last.y < -0.03f);   // turning left: to the right
  CHECK(left.most.y < 0.15f);    // less than a passenger's in a 0.6 g lane change
  CHECK(std::fabs(after.last.y) < 0.002f);
}

TEST_CASE("a_crash_throws_the_head_to_the_wheel_and_no_further") {
  // 48 km/h to rest in 0.1 s
  const Swing free = push({-133.f, 0, 0}, 0.1f, 1.f, {0.9f, 0.08f, 0.2f, 0.06f, 0.07f});
  MESSAGE("belted, nothing in the way: " << free.most.x << " m, nodding " << free.pitch * 57.3f << " deg");
  CHECK(free.most.x > 0.30f);
  CHECK(free.most.x < 0.60f);
  const HeadRoom room = headRoom({-0.34f, 0.36f, 1.15f}, {0.26f, 0.36f, 0.90f}, false);
  const Swing hard = push({-300.f, 0, 0}, 0.1f, 3.f, room);
  CHECK(hard.most.x <= room.fore + 1e-4f);
  CHECK(std::fabs(hard.last.x) < 0.01f);
  // in an open racing car the pads hold it
  const HeadRoom pads = headRoom({-0.06f, 0, 0.8f}, {0.36f, 0, 0.58f}, true);
  CHECK(push({0, 35.f, 0}, 1.f, 1.f, pads).most.y < 0.031f);
}

TEST_CASE("the_head_lifts_over_a_crest_and_is_pressed_down_on_landing") {
  Head h;
  V3 v{0, 0, 0};
  auto run = [&](float a, int ms) { for (int i = 0; i < ms; ++i) { v += V3{0, 0, a} * 0.001f; h.step(v, M3{}, {}, 0.001f); } };
  run(0, 10);
  run(-9.81f, 400);  // in the air
  CHECK(h.offset().z > 0.005f);
  run(40.f, 60);
  CHECK(h.offset().z < -0.01f);
}

TEST_CASE("standing_on_a_banking_leans_the_head_down_it") {
  const M3 banked = Quat::axisAngle({1, 0, 0}, 0.4f).toMat3();  // left side up
  Head h;
  for (int i = 0; i < 3000; ++i) h.step({0, 0, 0}, banked, {}, 0.001f);
  CHECK(h.offset().y < -0.02f);
}

TEST_CASE("the_head_turns_into_the_road_ahead_smoothly") {
  // round each circuit at a steady 30 m/s: into the bends, never past 45 degrees or faster than the measured rate
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    Head h;
    float most = 0, fastest = 0, was = 0;
    for (float s = 0; s < t.length(); s += 0.5f) {
      h.look(Head::into(t, s, 30.f, 9.f), 1.f / 60.f);
      most = std::max(most, std::fabs(h.yaw()));
      fastest = std::max(fastest, std::fabs(h.yaw() - was) * 60.f);
      was = h.yaw();
    }
    MESSAGE(std::string(Track::layoutName(k)) << ": to " << most * 57.3f << " deg, at up to " << fastest * 57.3f << " deg/s");
    CHECK(most > 0.05f);
    CHECK(most <= Head::kMostYaw + 1e-3f);
    CHECK(fastest <= Head::kSlew + 1e-3f);
  }
}

TEST_CASE("the_head_leads_the_car_into_a_turn") {
  // the lag of best match between the head's angle and the car's turning, on the grand prix circuit
  const Track t = Track::layout(0);
  const float v = 25.f, dt = 1.f / 60.f;
  std::vector<float> yaw, rate;
  Head h;
  for (float s = 0; s < t.length(); s += v * dt) {
    h.look(Head::into(t, s, v, 100.f), dt);
    yaw.push_back(h.yaw());
    const float q = std::fmod(s + 4.f, t.length()), p = std::fmod(s - 4.f + t.length(), t.length());
    rate.push_back(std::remainder(t.heading(q) - t.heading(p), 6.2831853f) / 8.f * v);
  }
  float best = -1e9f; int at = 0;
  for (int lag = 0; lag < 120; ++lag) {
    float c = 0;
    for (size_t i = 0; i + 120 < yaw.size(); ++i) c += yaw[i] * rate[i + size_t(lag)];
    if (c > best) { best = c; at = lag; }
  }
  MESSAGE("leads by " << float(at) * dt << " s");
  CHECK(float(at) * dt > 0.7f);
  CHECK(float(at) * dt < 1.1f);
}

#include "Airbag.h"
#include "CarStyle.h"
#include "vehicle/Damage.h"

TEST_CASE("a_wall_that_stops_the_car_at_once_stops_the_driver_over_the_crush") {
  // 48 km/h gone in a millisecond, as the physics has it: the head still takes a tenth of a second
  auto thrown = [](bool bag) {
    Head h;
    V3 v{13.4f, 0, 0};
    const HeadRoom room = headRoom({-0.28f, 0.38f, 1.27f}, {0.32f, 0.38f, 1.f}, false);
    h.step(v, M3{}, room, 0.001f);
    float most = 0, soon = 0; int when = 0;
    for (int i = 0; i < 1500; ++i) {
      h.step({0, 0, 0}, M3{}, room, 0.001f, bag ? 0.001f * float(i) : -1.f);
      const float x = h.offset().x;
      if (x > most) { most = x; when = i; }
      if (i == 37) soon = x;
    }
    CHECK(std::fabs(h.offset().x) < 0.01f);
    CHECK(when > 55); CHECK(when < 130);
    CHECK(soon < 0.14f);  // the bag is full before the head is there
    return most;
  };
  const float without = thrown(false), with = thrown(true);
  MESSAGE("48 km/h: " << without << " m without a bag, " << with << " with one");
  CHECK(with == doctest::Approx(0.27).epsilon(0.12));  // (belted drivers with a bag: Forman et al. 2006)
  CHECK(without > with + 0.05f);
}

TEST_CASE("the_airbag_fires_only_in_a_blow_from_the_front_that_ends_the_cars_run") {
  for (const char* car : {"i6", "v8_flatplane", "ev_dual_motor", "i4", "flat4"}) {
    CHECK(!withSetup(raceSpecFor(car), Setup::Rally).airbag);
    const RaceCarSpec s = raceSpecFor(car);
    CAPTURE(car);
    CHECK(s.airbag);
    const bool ev = std::string(car) == "ev_dual_motor";
    const V3 nose{0.5f * s.boxSize.x, 0.2f, 0.f}, tail{-0.5f * s.boxSize.x, 0.2f, 0.f}, flank{0.f, 0.5f * s.boxSize.y, 0.f};
    auto hit = [&](V3 at, V3 dir, float speed, float soft = 1.f) {
      Damage d; d.setElectric(ev); d.impact(s, false, at, dir, speed, soft); return d;
    };
    for (float v = 1.f; v < 30.f; v += 0.5f) {
      const Damage d = hit(nose, {-1, 0, 0}, v);
      CHECK(d.airbag() == (d.power() <= 0.f));
      CHECK(!hit(nose, {-0.7f, 0.71f, 0}, v).airbag());
      CHECK(!hit(tail, {1, 0, 0}, v).airbag());
      CHECK(!hit(flank, {0, -1, 0}, v).airbag());
    }
    CHECK(hit(nose, {-1, 0, 0}, 13.4f).airbag());
    CHECK(!hit(nose, {-1, 0, 0}, 6.5f).airbag());
    CHECK(!hit(nose, {-1, 0, 0}, 9.f, 0.35f).airbag());  // a tyre wall
    Damage d = hit(nose, {-1, 0, 0}, 15.f);
    d.repair();
    CHECK(!d.airbag());
    CHECK(d.power() == 1.f);
  }
  for (const char* car : {"v8_crossplane", "v8_crossplane_tube_headers", "vtwin", "formula_v10", "v12"}) CHECK(!raceSpecFor(car).airbag);
}

TEST_CASE("the_airbags_cloth_opens_goes_slack_and_never_covers_the_eye") {
  CHECK(Airbag::full(0.f) == 0.f);
  CHECK(Airbag::full(Airbag::kSense + Airbag::kFill) == 1.f);
  std::vector<float> v;
  Airbag::cloth(0.005f, {-0.6f, 0, 0.25f}, v);
  CHECK(v.empty());
  auto span = [&](V3& lo, V3& hi) {
    lo = {9, 9, 9}; hi = {-9, -9, -9};
    for (size_t i = 0; i < v.size(); i += 12) {
      lo = {std::min(lo.x, v[i]), std::min(lo.y, v[i + 1]), std::min(lo.z, v[i + 2])};
      hi = {std::max(hi.x, v[i]), std::max(hi.y, v[i + 1]), std::max(hi.z, v[i + 2])};
    }
  };
  V3 lo, hi;
  Airbag::cloth(0.05f, {-0.6f, 0, 0.25f}, v);
  span(lo, hi);
  CHECK(-lo.x == doctest::Approx(Airbag::kDeep).epsilon(0.03));
  CHECK(hi.y - lo.y == doctest::Approx(2.f * Airbag::kRadius).epsilon(0.05));
  // closed, its faces outwards: the volume by the divergence theorem, some 60 litres
  double litres = 0;
  for (size_t i = 0; i + 35 < v.size(); i += 36) {
    const V3 a{v[i], v[i + 1], v[i + 2]}, b{v[i + 12], v[i + 13], v[i + 14]}, c{v[i + 24], v[i + 25], v[i + 26]};
    litres += double(dot(a, cross(b, c))) / 6. * 1000.;
  }
  MESSAGE("full: " << litres << " litres");
  CHECK(litres > 50.); CHECK(litres < 75.);
  int inward = 0;
  for (size_t i = 0; i < v.size(); i += 12) inward += dot(V3{v[i + 3], v[i + 4], v[i + 5]}, V3{v[i] + 0.5f * Airbag::kDeep, v[i + 1], v[i + 2]}) <= 0.f;
  CHECK(inward == 0);
  Airbag::cloth(3.f, {-0.6f, 0, 0.25f}, v);
  span(lo, hi);
  CHECK(-lo.x < 0.15f);
  CHECK(hi.z < 0.12f);
  // the face in it
  for (float t : {0.03f, 0.06f, 0.3f, 2.f}) {
    const V3 eye{-0.33f, 0.02f, 0.12f};
    Airbag::cloth(t, eye, v);
    float near = 9;
    for (size_t i = 0; i < v.size(); i += 12) near = std::min(near, len(V3{v[i], v[i + 1], v[i + 2]} - eye));
    CHECK(near > 0.2f);
  }
}

TEST_CASE("reversing_turns_the_view_round_and_a_forward_gear_turns_it_back") {
  LookBack b;
  auto run = [&](int gear, float v, float secs) { for (float t = 0; t < secs; t += 0.01f) b.step(gear, v, 0.01f); };
  run(-1, 0.f, 2.f);
  CHECK_FALSE(b.on());  // in reverse, standing
  run(1, -3.f, 2.f);
  CHECK_FALSE(b.on());  // rolling back in first, as after a spin
  run(-1, -2.f, 0.2f);
  run(0, -2.f, 0.1f);
  CHECK(b.share() == 0.f);  // a touch of the gear
  run(-1, -2.f, 2.f);
  CHECK(b.share() > 0.98f);
  run(-1, 0.f, 3.f);
  CHECK(b.share() > 0.98f);  // stopped, still in reverse
  run(1, -1.f, 2.f);
  CHECK(b.share() < 0.02f);
}
