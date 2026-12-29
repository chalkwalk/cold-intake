// The computer's driver on the 4x4 courses (TrailDriver, DESIGN §16.46), and its times, the ones to beat.
#include <doctest/doctest.h>
#include "CarStyle.h"
#include "Field.h"
#include "vehicle/RaceCar.h"
#include "vehicle/Ruts.h"
#include "Track.h"
#include "TrailDriver.h"
#include "es/PresetIO.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>
using namespace race;

namespace {
std::vector<int> trailLayouts() {
  std::vector<int> v;
  for (int i = 0; i < Track::layouts(); ++i) if (Track::layoutCover(i) == Cover::Earth) v.push_back(i);
  return v;
}
RaceCar carOf(const char* preset, const RaceCarSpec& sp, const Track& t) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + preset + ".json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  REQUIRE(cfg);
  return RaceCar(sp, cfg->engine, cfg->car, t, cfg->turbo);
}
}  // namespace

namespace {
// how far the computer's driver gets (Ruts of its own), and how often it had to back off for another run
struct Went { float s; int backed; float leastUp; bool winch; };
Went hired(int course, const char* preset, Setup setup, float s0, float s1, float most) {
  const Track t = Track::layout(course);
  RaceCar car = carOf(preset, withSetup(raceSpecFor(preset), setup, Cover::Earth), t);
  Ruts ruts;
  car.setRuts(&ruts);
  car.reset(t.centre(s0), t.heading(s0));
  TrailDriver d(t);
  Went w{s0, 0, 1.f, false};
  bool was = false;
  for (float T = 0.f; T < most && w.s < s1 && !w.winch; T += 1e-3f) {
    car.step(d.drive(car, 1e-3f), 1e-3f);
    w.s = t.query(car.pos().x, car.pos().y).s;
    w.leastUp = std::min(w.leastUp, car.rot().toMat3().col(2).z);
    if (d.backing() && !was) ++w.backed;
    was = d.backing();
    w.winch = d.wantsWinch();
  }
  return w;
}
}  // namespace

TEST_CASE("the_trail_driver_takes_the_4x4_round_the_quarry") {
  const Went a = hired(trailLayouts()[0], "i6_pushrod", Setup::Rally, 40.f, 900.f, 400.f);
  CHECK(a.s >= 900.f);
  CHECK(a.leastUp > 0.7f);
}
TEST_CASE("the_trail_driver_takes_the_pickup_over_the_ridge") {
  const Went a = hired(trailLayouts()[1], "v8_crossplane_tube_headers", Setup::Rally, 40.f, 1000.f, 420.f);
  CHECK(a.s >= 1000.f);
  CHECK(a.leastUp > 0.7f);
}
TEST_CASE("the_trail_driver_wades_and_ploughs_the_moor") {
  const Went a = hired(trailLayouts()[2], "i6_pushrod", Setup::Rally, 440.f, 1140.f, 400.f);  // (a ford, a bog, sand between)
  CHECK(a.s >= 1140.f);
}
TEST_CASE("the_trail_driver_backs_off_three_times_then_asks_for_the_winch") {
  // the pickup as it is sold, at a climb it cannot make
  const Went a = hired(trailLayouts()[2], "v8_crossplane_tube_headers", Setup::Stock, 1755.f, 1900.f, 110.f);
  CHECK(a.winch);
  CHECK(a.backed == 3);
  CHECK(a.leastUp > 0.8f);
}

// (race/assets/trail_times.txt, the times to beat: when this fails, run es-race-laps --trails)
TEST_CASE("the_trail_times_shipped_are_todays") {
  std::ifstream f(ES_SOURCE_DIR "/race/assets/trail_times.txt");
  REQUIRE(f.good());
  int all = 0, own = 0;
  for (std::string line; std::getline(f, line);) {
    std::istringstream is(line);
    int k, setup; std::string car; float then;
    if (!(is >> k >> car >> setup >> then)) continue;
    ++all;
    if (car == "i6_pushrod") ++own;
    if (k != trailLayouts()[0] || car != "i6_pushrod" || setup != int(Setup::Stock)) continue;
    std::stringstream ss;
    ss << std::ifstream(std::string(ES_SOUND_DIR "/presets/") + car + ".json").rdbuf();
    std::string err;
    const auto cfg = es::parseConfig(ss.str(), &err);
    REQUIRE(cfg);
    CHECK(trailTime(Track::layout(k), *cfg, car, Setup::Stock) == doctest::Approx(then).epsilon(0.02));
  }
  CHECK(own == 6);  // the short 4x4 gets round all three, as sold and off road
  CHECK(all >= 8);  // and the pickup, off road, two
}
