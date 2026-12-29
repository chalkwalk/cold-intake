// Gears that change by themselves (race/sim/AutoGears).
#include "../race/sim/AutoGears.h"
#include "../race/sim/CarStyle.h"
#include "../race/sim/Field.h"
#include "../race/sim/Guide.h"
#include "es/PresetIO.h"
#include <cmath>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace race;

namespace {
const char* const kCars[] = {"flat4_turbo_unequal", "formula_v10", "i4_na", "i6", "i6_pushrod", "single", "v12", "v6_60", "v8_crossplane", "v8_crossplane_tube_headers", "v8_flatplane", "vtwin"};
es::CarConfig cfg(const std::string& stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  return *es::parseConfig(s.str(), &err);
}
struct Drove { float gone = 0; int ups = 0, downs = 0, answered = 0; float soonest = 1e9f; };  // answered: changed back, up or down, the foot down all the while
// helped round a lap as test_race_guide's
Drove drive(const Track& t, const std::string& stem, float seconds, bool flatOut) {
  const es::CarConfig c = cfg(stem);
  RaceCar car(raceSpecFor(stem), c.engine, c.car, t, c.turbo);
  V3 p; float h;
  Field::gridSlot(t, 0, p, h);
  car.reset(p, h);
  const Guide g(t, car);
  AutoGears box;
  BoostLag boost;
  Drove d;
  float last = t.query(p.x, p.y).s, foot = 0.f, brake = 0.f, clock = 0.f, lastUp = -9.f;
  int sameFoot = 0;
  RaceInput in;
  for (; clock < seconds; clock += 1e-3f) {
    const float s = t.query(car.pos().x, car.pos().y).s, k = flatOut ? 0.f : Guide::urgency(car.speedMs(), g.speedAt(s + 8.f + 0.2f * car.speedMs()));
    foot += std::clamp((k < 0.25f ? 1.f : 0.f) - foot, -8e-3f, 1.25e-3f);
    brake += std::clamp((k > 0.75f ? 1.f : 0.f) - brake, -8e-3f, 4e-3f);
    in.throttle = foot; in.brake = brake;
    in.steer = car.steerFor(Guide::helped(0.f, g.steer(car)));
    const int was = std::max(car.gear(), 1);
    in.gear = box.step(car, was, 1e-3f);
    if (foot < 0.9f) sameFoot = 0;
    if (in.gear != was) {
      const int way = in.gear > was ? 1 : -1;
      if (sameFoot == -way) ++d.answered;
      sameFoot = way;
      if (way > 0) { ++d.ups; lastUp = clock; } else { ++d.downs; d.soonest = std::min(d.soonest, clock - lastUp); }
    }
    car.step(in, 1e-3f, boost.step(c.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), 1e-3f));
    d.gone += Field::advance(t, car.pos(), last);
  }
  return d;
}
}  // namespace

TEST_CASE("they_change_up_in_the_middle_of_the_yellow_and_the_limiter_never_holds_them") {
  for (const char* stem : kCars) {
    INFO(std::string(stem));
    const es::CarConfig c = cfg(stem);
    const Track t = Track::layout(5);
    RaceCar car(raceSpecFor(stem), c.engine, c.car, t, c.turbo);
    const float red = car.redlineRpm(), mid = 0.5f * (AutoGears::yellowFrom(car) + red);
    CHECK(AutoGears::upAt(car) == doctest::Approx(std::min(mid, 0.96f * red)));
    CHECK(AutoGears::downTo(car) <= AutoGears::upAt(car) - 0.099f * red);
    const Drove d = drive(t, stem, 15.f, true);
    CHECK(d.ups >= 2);
    CHECK(d.downs == 0);  // (flat out on a speedway)
  }
}

TEST_CASE("the_gears_do_not_answer_each_other") {
  for (const char* stem : {"i4_na", "v6_60", "v12", "formula_v10", "single"}) {
    INFO(std::string(stem));
    const Drove d = drive(Track::layout(2), stem, 60.f, false);
    CHECK(d.ups >= 3);
    CHECK(d.downs >= 2);
    CHECK(d.soonest >= AutoGears::kAfterUp);
    CHECK(d.answered == 0);
  }
}
