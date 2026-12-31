// What a race says of the cars round the player, and the braking points its drivers miss
#include <doctest/doctest.h>
#include "CarStyle.h"
#include "Field.h"
#include "es/PresetIO.h"
#include <cmath>
#include <fstream>
#include <sstream>
using namespace race;

namespace {
es::CarConfig i6() {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i6.json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}
}

TEST_CASE("a_car_beside_the_players_is_told_by_its_side_and_one_standing_ahead_by_its_distance") {
  const Track t = Track::layout(1);
  const es::CarConfig cfg = i6();
  Field f(t);
  f.setup(1, FieldLevel::Club, cfg, "i6", 3u, 1, 0);
  RaceCar me(raceSpecFor("i6"), cfg.engine, cfg.car, t);
  const V3 at = f.racers()[0].car->pos();
  const float h = t.heading(t.query(at.x, at.y).s);
  const V3 ahead{std::cos(h), std::sin(h), 0}, left{-std::sin(h), std::cos(h), 0};
  const auto put = [&](float on, float over) { me.reset(at + ahead * on + left * over, h); return f.beside(me); };
  CHECK(put(1.f, -2.5f) == 1);  // (the player to the right of it: it is on their left)
  CHECK(put(1.f, 2.5f) == 2);
  CHECK(put(12.f, 2.5f) == 0);
  CHECK(put(-9.f, 0.f) == 0);
  CHECK(put(0.f, 7.f) == 0);
  const float gone = f.racers()[0].progress;
  CHECK(f.stoppedAhead(gone - 100.f, 250.f) == doctest::Approx(100.f).epsilon(0.02));
  CHECK(f.stoppedAhead(gone + 100.f, 250.f) < 0.f);
  CHECK(f.stoppedAhead(gone - 400.f, 250.f) < 0.f);
}

TEST_CASE("a_missed_braking_point_runs_the_car_wide_and_is_got_away_with") {
  const Track t = Track::layout(1);
  const es::CarConfig cfg = i6();
  const RaceCarSpec spec = raceSpecFor("i6");
  float wide[2] = {0, 0};  // the furthest outside their line within 5 s of a miss, over the same stretches in both laps
  std::vector<float> where;
  int missed[2] = {0, 0};
  for (int k = 1; k >= 0; --k) {
    DriverSkill skill = personality(FieldLevel::Club, 5u);
    skill.slips = float(k);  // (every one of them, in the second)
    const RacingLine line = driverLine(t, spec, skill);
    RaceCar car(spec, cfg.engine, cfg.car, t);
    V3 p; float h;
    Field::gridSlot(t, 0, p, h);
    car.reset(p, h);
    Driver d(t, line, car, skill);
    BoostLag boost;
    float s = t.query(p.x, p.y).s, gone = s - t.length();
    for (float now = 0.f; now < 240.f && gone < t.length(); now += 1e-3f) {
      const RaceInput in = d.drive(car, 1e-3f);
      car.step(in, 1e-3f, boost.step(cfg.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), 1e-3f));
      gone += Field::advance(t, car.pos(), s);
      if (k == 1 && int(where.size()) < d.slipped()) where.push_back(s);
      for (float w : where)
        if (s > w && s < w + 200.f) wide[k] = std::max(wide[k], std::fabs(t.query(car.pos().x, car.pos().y).lateral - line.lateral(s)));
    }
    missed[k] = d.slipped();
    CHECK(gone >= t.length());
    CHECK(car.damage().power() > 0.f);
  }
  CHECK(missed[0] == 0);
  CHECK(missed[1] >= 3);
  CHECK(wide[1] > wide[0] + 0.5f);
  CHECK(wide[1] < 4.f);
}
