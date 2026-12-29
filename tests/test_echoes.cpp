// The car heard back off walls (EchoWalls.h, es/Echoes.h; DESIGN §7.5).
#include "EchoWalls.h"
#include "Scenery.h"
#include "Track.h"
#include "es/Direct.h"
#include "es/Echoes.h"
#include <chrono>
#include <cmath>
#include <doctest/doctest.h>
#include <memory>
#include <vector>

using namespace race;

namespace {
SceneryInstance house(float y) { SceneryInstance s; s.part = "block_a"; s.pos = {0, y, 0}; return s; }  // 31 by 17 m, 19.8 high
const es::Echo* find(const es::EchoSet& s, float x, float y) {
  for (int i = 0; i < s.n; ++i) if (std::hypot(s.e[i].x - x, s.e[i].y - y) < 0.05f) return &s.e[i];
  return nullptr;
}
}  // namespace

TEST_CASE("a_house_mirrors_the_car_as_far_behind_its_face") {
  const Track t = Track::flat();
  const EchoWalls one(t, {house(18.5f)});  // its face at y = 10
  const es::EchoSet s = one.at(t, {0, 0, 0.5f}, {1, 0, 0});
  REQUIRE(s.n == 1);
  CHECK(s.e[0].x == doctest::Approx(0.f).epsilon(0.01));
  CHECK(s.e[0].y == doctest::Approx(20.f));
  CHECK(s.e[0].much == doctest::Approx(EchoWalls::kGivesBack));
  CHECK(s.e[0].above < 20.f);  // (a tall one gives back all that is heard)
  // facing it, the echo is ahead; past its corner there is none
  const es::EchoSet to = one.at(t, {0, 0, 0.5f}, {0, 1, 0});
  CHECK(to.e[0].x == doctest::Approx(20.f));
  CHECK(one.at(t, {40.f, 0, 0.5f}, {1, 0, 0}).n == 0);
  // at the corner, half
  CHECK(one.at(t, {15.5f, 0, 0.5f}, {1, 0, 0}).e[0].much == doctest::Approx(0.5f * EchoWalls::kGivesBack).epsilon(0.02));
}

TEST_CASE("another_car_is_mirrored_where_the_angles_meet") {
  const Track t = Track::flat();
  const EchoWalls one(t, {house(18.5f)});  // its face at y = 10, 31 m wide
  // a car 20 m ahead on the ear's own line: its image as far ahead, 20 m to the left
  const es::EchoSet s = one.from(t, {20, 0, 0.5f}, {0, 0, 1.f}, {1, 0, 0}, 2);
  REQUIRE(s.n == 1);
  CHECK(s.e[0].x == doctest::Approx(20.f));
  CHECK(s.e[0].y == doctest::Approx(20.f));
  // both past the wall's end by their own feet, but its middle lies between them: heard in full
  const es::EchoSet across = one.from(t, {24, 0, 0.5f}, {-24, 0, 1.f}, {1, 0, 0}, 2);
  REQUIRE(across.n == 1);
  CHECK(across.e[0].much == doctest::Approx(EchoWalls::kGivesBack));
  // from behind the wall, nothing
  CHECK(one.from(t, {20, 0, 0.5f}, {0, 40, 1.f}, {1, 0, 0}, 2).n == 0);
}

TEST_CASE("other_cars_are_heard_back_off_a_wall") {
  auto table = std::make_shared<es::DirectTable>();
  table->rpm = {1000.f, 8000.f}; table->load = {0.f, 1.f};
  for (int i = 0; i < 4; ++i) { es::DirectNode n; n.order.assign(12, {1.f, 0.f}); n.gate.fill(1.f); table->node.push_back(n); }
  double got[2] = {0, 0};
  for (int with = 0; with < 2; ++with) {
    es::OtherCars o(48000.f);
    o.setTable(0, table);
    es::OtherCarsState st;
    es::OtherCar& c = st.car[0];
    c.on = c.running = true; c.rpm = 3000.f; c.load = 1.f; c.y = -30.f;
    if (with) { c.echoes.n = 1; c.echoes.e[0].id = 3; c.echoes.e[0].y = 30.f; c.echoes.e[0].z = 0.f; c.echoes.e[0].much = 1.f; }
    std::vector<float> L(256), R(256);
    for (int b = 0; b < 400; ++b) {
      o.write(st);
      o.process(L.data(), R.data(), 256);
      if (b > 200) for (float v : L) got[with] += double(v) * v;
    }
  }
  // the car is to the right, its echo as far to the left: the left ear, in the head's shadow, gets far more
  CHECK(got[1] > 1.6 * got[0]);
}

TEST_CASE("two_facing_houses_pass_the_sound_back_and_forth") {
  const Track t = Track::flat();
  const EchoWalls street(t, {house(18.5f), house(-22.5f)});  // faces at 10 and -14: 24 m apart
  const es::EchoSet s = street.at(t, {0, 0, 0.5f}, {1, 0, 0});
  const float g = EchoWalls::kGivesBack;
  // the images of a source between two mirrors, at y = 0: 20, -28, then +-48, then 20 + 48 and -28 - 48
  for (auto [y, much] : {std::pair{20.f, g}, {-28.f, g}, {48.f, g * g}, {-48.f, g * g}, {68.f, g * g * g}, {-76.f, g * g * g}}) {
    const es::Echo* e = find(s, 0.f, y);
    INFO(y);
    REQUIRE(e);
    CHECK(e->much == doctest::Approx(much));
  }
  for (int i = 0; i < s.n; ++i) for (int j = 0; j < i; ++j) CHECK(s.e[i].id != s.e[j].id);
}

TEST_CASE("an_echo_comes_as_late_and_as_faint_as_its_way_is_long") {
  es::Echoes e(48000.f);
  es::EchoSet s;
  s.n = 1;
  s.e[0].id = 5; s.e[0].y = 34.3f; s.e[0].z = 0.f; s.e[0].much = 0.8f;
  for (int i = 0; i < 100; ++i) { e.set(s, 0, 0, 0); for (int k = 0; k < 480; ++k) { float a = 0, b = 0; e.step(0.f, a, b); } }
  float at[2] = {0, 0}, sum[2] = {0, 0}, most[2] = {0, 0};
  for (int i = 0; i < 12000; ++i) {
    float o[2] = {0, 0};
    e.step(i == 0 ? 1.f : 0.f, o[0], o[1]);
    for (int k = 0; k < 2; ++k) { sum[k] += o[k]; if (std::fabs(o[k]) > most[k]) { most[k] = std::fabs(o[k]); at[k] = float(i) / 48000.f; } }
  }
  CHECK(at[0] == doctest::Approx(0.1f).epsilon(0.01));  // 34.3 m; from the left, that ear first
  CHECK(at[1] > at[0] + 3e-4f);
  CHECK(most[0] > 2.f * most[1]);
  CHECK(sum[0] == doctest::Approx(std::sqrt(0.5f) * 0.8f / 34.3f).epsilon(0.03));  // (its lows: 1 / r)
  // taken away it dies without a click, and nothing is left
  for (int i = 0; i < 100; ++i) { e.set({}, 0, 0, 0); for (int k = 0; k < 480; ++k) { float a = 0, b = 0; e.step(0.f, a, b); } }
  CHECK_FALSE(e.any());
}

TEST_CASE("the_streets_echo_and_a_wood_does_not") {
  const Track harbour = Track::layout(3);
  const EchoWalls& w = EchoWalls::of(3);
  CHECK(w.houses() > 20);
  CHECK(EchoWalls::of(4).houses() == 0);
  int tall = 0, all = 0;
  float us = 0.f;
  for (float s = 0; s < harbour.length(); s += 10.f) {
    const V3 p = harbour.centre(s);
    const float h = harbour.heading(s);
    const auto a = std::chrono::steady_clock::now();
    const es::EchoSet e = w.at(harbour, p, {std::cos(h), std::sin(h), 0});
    us += std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - a).count();
    bool t = false;
    for (int i = 0; i < e.n; ++i) { t = t || e.e[i].above < 100.f; CHECK(e.e[i].much <= EchoWalls::kGivesBack); }
    tall += t; ++all;
  }
  MESSAGE("houses " << w.houses() << "; beside " << 100 * tall / all << " % of the lap; " << us / float(all) << " us each time");
  CHECK(tall > all / 4);
}
