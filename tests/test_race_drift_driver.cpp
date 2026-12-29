// The computer driver who slides (race/sim/DriftDriver): a lap of the harbour in the wet, between its walls.
#include "CarStyle.h"
#include "DriftDriver.h"
#include "DriftZones.h"
#include "es/PresetIO.h"
#include <cmath>
#include <fstream>
#include <future>
#include <sstream>
#include <doctest/doctest.h>

using namespace race;

namespace {
struct Lap { float line = 0, held = 0, mean = 0, wide = 0, time = 0; int blows = 0; bool round = false; };

Lap lap(float wet) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/flat4_turbo_unequal.json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  const Track t = Track::layout(3);
  RaceCar car(withSetup(raceSpecFor("flat4_turbo_unequal"), Setup::Drift), cfg->engine, cfg->car, t, cfg->turbo);
  car.reset(t.startPos(), t.startHeading());
  DriftDriver d(t, car);
  d.setGrip(wetGrip(t.roadSurface(), wet, 30.f, false));
  Lap o;
  DriftZones zones(t);
  float was = t.query(car.pos().x, car.pos().y).s, gone = 0, bends = 0, held = 0;
  const auto blows = car.blow().count;
  for (int i = 0; i < 200000 && gone < t.length(); ++i) {
    for (int w = 0; w < 4; ++w) car.setWheelWetness(w, wet);
    car.step(d.drive(car, 1e-3f), 1e-3f, 101325.f + 0.8f * cfg->turbo.wastegateBoostPa * car.throttle());
    if (i % 10) continue;
    zones.update(car, std::fabs(d.angle()) > 0.14f);
    if (zones.passed()) o.line = zones.line();
    const TrackHit h = t.query(car.pos().x, car.pos().y);
    gone += std::remainder(h.s - was, t.length());
    was = h.s;
    o.wide = std::max(o.wide, std::fabs(h.lateral));
    o.time = float(i) * 1e-3f;
    if (std::fabs(d.asked()) < 0.3f) continue;
    const float a = std::fabs(d.angle()) * 57.3f;
    ++bends;
    if (a > 15.f && a < 75.f) { ++held; o.mean += a; }
  }
  o.round = gone >= t.length();
  o.blows = int(car.blow().count - blows);
  o.mean /= std::max(held, 1.f);
  o.held = held / std::max(bends, 1.f);
  return o;
}
}  // namespace

TEST_CASE("a_drifting_driver_slides_round_the_harbour_and_touches_nothing") {
  auto a = std::async(std::launch::async, lap, 1.f), b = std::async(std::launch::async, lap, 0.8f);
  for (auto* f : {&a, &b}) {
    const Lap l = f->get();
    MESSAGE(l.time << " s, sideways in " << 100.f * l.held << "% of the bends at " << l.mean << " deg, to " << l.wide << " m off the middle, " << l.blows << " blows; the zones " << 100.f * l.line << "% filled");
    CHECK(l.round);
    CHECK(l.blows == 0);
    CHECK(l.held > 0.6f);
    CHECK(l.mean > 20.f);
  }
}
