// A computer that falls behind: the car goes on as it would have gone, and its clocks never run while it stands still (Game::catchUp).
#include "Game.h"
#include "es/PresetIO.h"
#include <chrono>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace race;

namespace {
es::CarConfig cfg(const std::string& stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  return *es::parseConfig(s.str(), &err);
}
constexpr float kAir = 101325.f;
constexpr float kFrame = 1.f / 60.f;

DriverKeys flatOut(const Game& g) {
  DriverKeys k;
  g.autodrive(k);
  k.padThrottle = 1.f;
  return k;
}
// off the line and up to speed, at 60 pictures a second
void getGoing(Game& g, float seconds) {
  for (float t = 0.f; t < seconds; t += kFrame) g.catchUp(flatOut(g), kFrame, kAir, true, 1e9f);
}
}  // namespace

TEST_CASE("catch_up_a_lag_at_speed_costs_no_time_and_no_ground") {  // (the owner's lap of 2027-01-01: pictures of up to 1.2 s on a straight, 4.8 s lost)
  const es::CarConfig c = cfg("vtwin");
  Game smooth(c, "vtwin", 0), lagged(c, "vtwin", 0);
  for (Game* g : {&smooth, &lagged}) { g->standingStart(3u); getGoing(*g, 14.f); }
  REQUIRE(len(smooth.car().pos() - lagged.car().pos()) == 0.f);
  REQUIRE(smooth.lap().timing());
  REQUIRE(smooth.car().speedMs() > 20.f);
  const V3 from = smooth.car().pos();
  const float clock = smooth.lap().lapTime();
  const DriverKeys k = flatOut(smooth);  // (the same controls held by both)
  float held = 0.f;
  for (int i = 0; i < 90; ++i) smooth.catchUp(k, kFrame, kAir, true, 1e9f);
  for (const float dt : {1.2f, 0.3f}) held += lagged.catchUp(k, dt, kAir, true, 1e9f);
  CHECK(held == 0.f);
  CHECK(lagged.lap().lapTime() - clock == doctest::Approx(1.5f).epsilon(0.001));
  CHECK(len(smooth.car().pos() - from) > 30.f);
  CHECK(len(smooth.car().pos() - lagged.car().pos()) < 0.5f);
  CHECK(lagged.car().speedMs() == doctest::Approx(smooth.car().speedMs()).epsilon(0.01));
}

TEST_CASE("catch_up_time_not_made_up_passes_for_no_clock") {
  const es::CarConfig c = cfg("vtwin");
  Game g(c, "vtwin", 0);
  g.standingStart(3u);
  getGoing(g, 14.f);
  auto goes = [&](float dt, float most, float driven) {
    const V3 from = g.car().pos();
    const float clock = g.lap().lapTime(), v = g.car().speedMs();
    const float held = g.catchUp(flatOut(g), dt, kAir, true, most);
    INFO("a picture of ", dt, " s");
    CHECK(held == doctest::Approx(dt - driven).epsilon(0.001));
    CHECK(g.lap().lapTime() - clock == doctest::Approx(driven).epsilon(0.001));
    CHECK(len(g.car().pos() - from) == doctest::Approx(v * driven).epsilon(0.25));
  };
  goes(5.f, 1e9f, Game::kMakeUp);   // asleep: two seconds of it
  goes(0.5f, 0.f, 0.5f / 30.f);     // no time for the work: one frame of it
}

TEST_CASE("catch_up_in_a_race_moves_everyone_and_the_race_clock_alike") {
  const es::CarConfig c = cfg("v8_crossplane");
  Game g(c, "v8_crossplane", 0);
  g.startRace(7, kFieldLevels, 3, 99u, 1);
  getGoing(g, 14.f);
  const float clock = g.raceClock(), v = g.field().racers()[0].car->speedMs();
  const V3 from = g.field().racers()[0].car->pos();
  REQUIRE(v > 15.f);
  const auto began = std::chrono::steady_clock::now();
  g.catchUp(flatOut(g), 1.f, kAir, true, 1e9f);
  MESSAGE("a second of a race of eight is worked out in ", std::chrono::duration<float>(std::chrono::steady_clock::now() - began).count(), " s");
  CHECK(g.raceClock() - clock == doctest::Approx(1.f).epsilon(0.001));
  CHECK(len(g.field().racers()[0].car->pos() - from) > 0.6f * v);
}

TEST_CASE("catch_up_held_time_is_told_of_the_lap_it_was_in_and_no_other") {
  for (const float held : {0.5f, 0.05f}) {  // (a moment of it is nothing)
    LapTimer lt(300.f);
    float s = 290.f;
    auto drive = [&](float seconds, float speed) { for (int i = 0; i < int(seconds * 100.f); ++i) { s = std::fmod(s + 0.01f * speed, 300.f); lt.update(s, 0.01f, CarPose{}); } };
    drive(15.f, 10.f);
    lt.hold(held);
    drive(17.f, 10.f);
    REQUIRE(lt.laps() == 1);
    CHECK(lt.lastLap() == doctest::Approx(30.f).epsilon(0.01));  // (the clock stood still)
    CHECK(lt.ghost().day.help == (held > LapTimer::kHeldLong ? LapDay::kHeld : 0));
    drive(30.f, 12.f);  // a quicker one, with none
    REQUIRE(lt.laps() == 2);
    CHECK(lt.bestLap() < 26.f);
    CHECK(lt.ghost().day.help == 0);
  }
}
