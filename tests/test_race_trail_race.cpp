// Races on the 4x4 courses (Field::setupTrail): sent off one by one, each timed from the line to the finish; and how the drivers there
// behave in company (TrailDriver::setOthers).
#include "CarStyle.h"
#include "Field.h"
#include "vehicle/Ruts.h"
#include "TrailDriver.h"
#include "es/PresetIO.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>
using namespace race;

namespace {
int quarry() { for (int i = 0; i < Track::layouts(); ++i) if (Track::layoutCover(i) == Cover::Earth) return i; return 0; }
es::CarConfig preset(const char* name) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + name + ".json").rdbuf();
  const auto c = es::parseConfig(ss.str(), nullptr);
  REQUIRE(c);
  return *c;
}
}  // namespace

TEST_CASE("a_4x4_race_sends_them_off_one_by_one") {
  const Track t = Track::layout(quarry());
  Field f(t);
  V3 p; float h;
  const es::CarConfig cfg = preset("i6_pushrod");
  const float release = f.setupTrail({{"i6_pushrod", cfg, Setup::Rally}}, 3, 0, p, h);
  REQUIRE(f.racers().size() == 3);
  CHECK(release == doctest::Approx(3 * Field::kTrailGap));
  RaceCar me(withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), cfg.engine, cfg.car, t, cfg.turbo);
  me.reset(p, h);
  RaceInput hold;
  hold.brake = 1.f;
  float clock = 0.f, nearest = 1e9f, went[3] = {-1.f, -1.f, -1.f};
  for (int i = 0; clock < 60.f; ++i, clock += 1e-3f) {
    f.step(1e-3f, false, me, 101325.f);
    me.step(hold, 1e-3f, 101325.f);
    if (i % 16) continue;
    f.track(clock, 1);
    for (size_t k = 0; k < 3; ++k) {
      CHECK_FALSE(f.racers()[k].car->hooked());  // (waiting is not being stuck)
      if (went[k] < 0.f && f.racers()[k].car->speedMs() > 0.5f) went[k] = clock;
      for (size_t j = 0; j < k; ++j) nearest = std::min(nearest, len(f.racers()[k].car->pos() - f.racers()[j].car->pos()));
    }
  }
  for (int k = 0; k < 3; ++k) { CHECK(went[k] > Field::kTrailGap * float(k)); CHECK(went[k] < Field::kTrailGap * float(k) + 3.f); }
  CHECK(nearest > 4.5f);  // (centre to centre: never against each other)
  for (const Racer& r : f.racers()) { CHECK(r.progress > 20.f); CHECK(r.against.crossed > r.releaseAt); CHECK_FALSE(r.retired); }
  CHECK(f.place(-30.f) == 4);  // the player, still waiting
}

TEST_CASE("a_4x4_race_goes_by_time_not_by_who_is_ahead") {
  Against a, b;
  a.note(10.f, 0.f); a.note(20.f, 30.f);
  b.note(40.f, 0.f); b.note(47.f, 30.f);
  CHECK(a.at.size() == 4);
  CHECK(a.at.back() == doctest::Approx(10.f));
  CHECK(b.at.back() == doctest::Approx(7.f));
  Against waits;
  waits.note(5.f, -8.f);
  CHECK(waits.at.empty());
}

TEST_CASE("a_trail_driver_goes_round_one_that_has_stopped_and_lets_a_quicker_one_by") {
  const Track t = Track::layout(quarry());
  const es::CarConfig cfg = preset("i6_pushrod");
  const float s0 = t.finish() + 8.f;  // (the run-out: a hundred metres with nothing on them)
  auto car = [&] {
    auto c = std::make_unique<RaceCar>(withSetup(raceSpecFor("i6_pushrod"), Setup::Rally, Cover::Earth), cfg.engine, cfg.car, t, cfg.turbo);
    c->reset(t.centre(s0), t.heading(s0));
    return c;
  };
  {
    auto c = car();
    TrailDriver d(t);
    const float there = s0 + 22.f;
    float beside = 0.f, s = s0;
    for (float T = 0.f; T < 40.f && s < there + 8.f; T += 1e-3f) {
      const TrackHit q = t.query(c->pos().x, c->pos().y);
      s = q.s;
      d.setOthers({{there - s, 0.f, 0.f, true, false}});
      c->step(d.drive(*c, 1e-3f), 1e-3f);
      if (std::fabs(s - there) < 1.f) beside = std::max(beside, std::fabs(q.lateral));
    }
    CHECK(s >= there + 8.f);
    CHECK(beside > 1.3f);
  }
  {
    auto c = car();
    TrailDriver d(t);
    d.setPace(0.5f);  // (slow enough for the time to notice, in what open ground there is)
    bool over = false;
    float side = 0.f;
    for (float T = 0.f; T < 30.f; T += 1e-3f) {
      d.setOthers({{-8.f, 0.f, c->speedMs(), false, true}});
      c->step(d.drive(*c, 1e-3f), 1e-3f);
      if (d.pulledOver()) { over = true; side = std::min(side, t.query(c->pos().x, c->pos().y).lateral); }
    }
    CHECK(over);
    CHECK(side < -1.f);
  }
}
