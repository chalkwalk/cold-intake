// What is printed on the dials in the dashboard (DESIGN §16.51)
#include <doctest/doctest.h>
#include "DialFace.h"
#include <cmath>
#include <map>
#include <string>
using namespace race;

TEST_CASE("a_dials_print_stays_on_it_and_its_red_starts_at_the_redline") {
  for (float redline : {6000.f, 8400.f, 15000.f}) {
    const DialScale s = rpmScale(redline);
    CHECK(dialAngle(s, s.lo) == doctest::Approx(-125.f));
    CHECK(dialAngle(s, s.hi) == doctest::Approx(125.f));
    std::vector<float> v;
    const V3 at{0.5f, 0.4f, 0.9f};
    dialFace(s, redline / 1000.f, "x1000", at, 0.05f, v);
    REQUIRE(v.size() % 36 == 0);
    float far = 0.f, firstRed = 1e9f;
    for (size_t i = 0; i < v.size(); i += 12) {
      const float right = at.y - v[i + 1], up = v[i + 2] - at.z;
      far = std::fmax(far, std::hypot(right, up) / 0.05f);
      if (v[i + 7] < 0.1f) firstRed = std::fmin(firstRed, std::atan2(right, up) * 57.29578f);
      CHECK(v[i + 3] == -1.f);  // (toward the driver)
    }
    CHECK(far < 1.f);
    CHECK(firstRed == doctest::Approx(dialAngle(s, redline / 1000.f)).epsilon(0.03));
  }
}

TEST_CASE("no_two_figures_on_a_dial_touch") {
  // (strokes of the figures, by the tenth of the scale they stand at: the gap between one figure's ink and the next's)
  for (float top : {45.f, 60.f, 84.f, 95.f}) {
    const DialScale s = speedScaleMph(top);
    std::vector<float> v;
    dialFace(s, 1e9f, "mph", {0, 0, 0}, 1.f, v);
    const int n = int(std::lround((s.hi - s.lo) / s.step));
    std::vector<float> lo(size_t(n + 1), 1e9f), hi(size_t(n + 1), -1e9f), down(size_t(n + 1), 1e9f), up(size_t(n + 1), -1e9f);
    for (size_t i = 0; i < v.size(); i += 12) {
      const float x = -v[i + 1], y = v[i + 2];
      size_t near = 0;
      float best = 1e9f;
      for (int k = 0; k <= n; ++k) {
        const float a = dialAngle(s, s.lo + float(k) * s.step) * 0.0174533f, d = std::hypot(x - 0.62f * std::sin(a), y - 0.62f * std::cos(a));
        if (d < best) { best = d; near = size_t(k); }
      }
      if (std::hypot(x, y) > 0.78f || best > 0.17f) continue;  // (a tick; the unit)
      lo[near] = std::fmin(lo[near], x); hi[near] = std::fmax(hi[near], x); down[near] = std::fmin(down[near], y); up[near] = std::fmax(up[near], y);
    }
    for (size_t k = 0; k + 1 < lo.size(); ++k) {
      CAPTURE(top); CAPTURE(k);
      REQUIRE(hi[k] > lo[k]);
      CHECK((hi[k] + 0.02f < lo[k + 1] || up[k] + 0.01f < down[k + 1] || up[k + 1] + 0.01f < down[k]));
    }
  }
}

TEST_CASE("the_models_own_marks_come_off_the_two_dials_only") {
  for (const char* n : {"hatch", "supercar", "truck", "roadster"}) {
    CAPTURE(n);
    std::map<std::string, CarPart> parts;
    REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_" + n + ".glb", parts));
    V3 at[2];
    float r[2];
    dialPlaces(parts["gauges"], at, r);
    CarPart& m = parts["gauge_marks"];
    const size_t before = m.verts.size();
    clearDials(m, at, r);
    CHECK(m.verts.size() < before);
    for (size_t i = 0; i + 12 <= m.verts.size(); i += 12)
      for (int k = 0; k < 2; ++k) CHECK(std::hypot(m.verts[i + 1] - at[k].y, m.verts[i + 2] - at[k].z) > 0.7f * r[k]);
    if (std::string(n) == "truck") CHECK(m.verts.size() > 0);  // (its small gauges keep theirs)
  }
}

TEST_CASE("the_wheels_screen_keeps_what_it_shows_on_it_and_apart") {
  for (int gear : {-1, 0, 1, 8})
    for (float mph : {0.f, 88.f, 208.f}) {
      CAPTURE(gear); CAPTURE(mph);
      std::vector<float> v;
      wheelScreen(gear, mph, 19400.f, 19000.f, v);
      REQUIRE(v.size() % 36 == 0);  // (past the redline: every lamp lit, none covered)
      float ends[3][2] = {{1, -1}, {1, -1}, {1, -1}};  // speed, gear, engine speed: from where to where across
      for (size_t i = 0; i < v.size(); i += 12) {
        const float x = kScreenMid.y - v[i + 1], z = v[i + 2] - kScreenMid.z;
        CHECK(std::fabs(x) < kScreenHalfWide); CHECK(std::fabs(z) < kScreenHalfHigh);
        CHECK(v[i] < kScreenMid.x);  // (proud of the model's own panel)
        if (i < 72 || z > 0.0105f) continue;  // (the panel; the bar)
        const int k = x < -0.0145f ? 0 : x > 0.0145f ? 2 : 1;
        ends[k][0] = std::fmin(ends[k][0], x); ends[k][1] = std::fmax(ends[k][1], x);
      }
      CHECK(ends[0][1] + 0.002f < ends[1][0]);
      CHECK(ends[1][1] + 0.002f < ends[2][0]);
    }
  auto reds = [](float rpm) { std::vector<float> v; wheelScreen(3, 100.f, rpm, 19000.f, v); int n = 0; for (size_t i = 72; i < v.size(); i += 12) n += v[i + 6] > 0.5f && v[i + 7] < 0.1f; return n; };
  auto dark = [](float rpm) { std::vector<float> v; wheelScreen(3, 100.f, rpm, 19000.f, v); int n = 0; for (size_t i = 0; i < v.size(); i += 12) n += v[i + 2] - kScreenMid.z > kScreenHalfHigh; return n / 6; };
  CHECK(dark(4500.f) == kShiftLamps);
  CHECK(dark(0.90f * 19000.f) == 4);
  CHECK(dark(19000.f) == 0);
  CHECK(reds(15000.f) == 0);
  CHECK(reds(19000.f) > 0);
}

TEST_CASE("the_electric_cars_screen_shows_the_whole_circuit_and_the_car_on_its_line") {
  std::vector<V3> places;
  for (int i = 0; i < 80; ++i) places.push_back({300.f + 200.f * std::cos(0.0785398f * float(i)), 900.f * std::sin(0.0785398f * float(i)), 5.f});
  std::vector<float> v;
  const CircuitMap m = circuitMap(places, true, v);
  CHECK(m.turned);  // (longer north to south than the screen is high)
  REQUIRE(v.size() % 36 == 0);
  for (size_t i = 72; i < v.size(); i += 12) {  // (after the glass)
    CHECK(std::fabs(v[i + 1] - 0.075f) < 0.100f);
    CHECK(std::fabs(v[i + 2] - 0.965f) < 0.052f);
  }
  for (const V3& p : places) {
    const V3 at = m.on(p);
    float near = 1e9f;
    for (size_t i = 72; i < v.size(); i += 12) near = std::fmin(near, std::hypot(v[i + 1] - at.y, v[i + 2] - at.z));
    CHECK(near < 0.003f);
  }
  for (float charge : {0.f, 0.1f, 0.87f, 1.f}) {
    std::vector<float> b;
    batteryFace(charge, b);
    for (size_t i = 0; i < b.size(); i += 12) { CHECK(std::fabs(b[i + 1] + 0.120f) < 0.065f); CHECK(std::fabs(b[i + 2] - 0.965f) < 0.046f); }
  }
}
