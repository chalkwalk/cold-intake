// The times to beat (race/sim/Medals).
#include "../race/sim/Medals.h"
#include "../race/sim/Track.h"
#include "es/PresetIO.h"
#include <doctest/doctest.h>
#include <fstream>
#include <map>
#include <sstream>

using namespace race;

namespace {
const std::string kFile = ES_SOURCE_DIR "/race/assets/times_to_beat.txt";
es::CarConfig cfg(const std::string& stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  return *es::parseConfig(s.str(), &err);
}
}  // namespace

TEST_CASE("a_medal_is_earned_by_the_time_it_asks_for") {
  const TimesToBeat t{100.f};
  CHECK(t.earned(0.f) == Medal::None);
  CHECK(t.earned(130.f) == Medal::None);
  CHECK(t.earned(t.of(Medal::Bronze)) == Medal::Bronze);
  CHECK(t.earned(t.of(Medal::Silver) + 0.01f) == Medal::Bronze);
  CHECK(t.earned(t.of(Medal::Silver)) == Medal::Silver);
  CHECK(t.earned(100.f) == Medal::Gold);
  CHECK(t.next(0.f) == Medal::Bronze);
  CHECK(t.next(110.f) == Medal::Gold);
  CHECK(t.next(99.f) == Medal::None);
  const TimesToBeat none;
  CHECK(none.earned(50.f) == Medal::None);
  CHECK(none.next(50.f) == Medal::None);
}

TEST_CASE("every_car_has_a_time_to_beat_wherever_it_races") {
  const char* cars[] = {"ev_dual_motor", "flat4_turbo_unequal", "formula_v10", "i4_na", "i6", "i6_pushrod", "single", "v12", "v6_60", "v8_crossplane", "v8_crossplane_tube_headers", "v8_flatplane", "vtwin"};
  for (int k = 0; k < Track::layouts(); ++k)
    if (Track::layoutRaced(k))
      for (const char* c : cars) { INFO(k << " " << c); CHECK(timesToBeat(kFile, k, c).gold > 25.f); }
}

TEST_CASE("the_times_to_beat_shipped_are_today's") {  // (es-race-laps --beat, after changing the driver, the physics or a preset)
  for (const auto& [k, car] : {std::pair{2, "i4_na"}, std::pair{5, "v8_crossplane"}, std::pair{6, "v6_60"}}) {
    INFO(k << " " << car);
    CHECK(timeToBeat(Track::layout(k), cfg(car), car) == doctest::Approx(timesToBeat(kFile, k, car).gold).epsilon(0.004));
  }
}
