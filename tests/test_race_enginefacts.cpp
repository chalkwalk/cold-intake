#include <doctest/doctest.h>
#include "../race/sim/EngineFacts.h"
#include "es/PresetIO.h"
#include <fstream>
#include <sstream>

using namespace race;

namespace {
es::CarConfig of(const char* stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  const auto c = es::parseConfig(s.str(), &err);
  REQUIRE(c);
  return *c;
}
bool says(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
}

TEST_CASE("what_makes_the_sound_is_read_off_the_crank") {
  // a cross-plane V8 fires evenly, but not on each side; a flat-plane one does on both
  const std::string cross = engineFacts(of("v8_crossplane")), flat = engineFacts(of("v8_flatplane"));
  CHECK(says(cross, "V8"));
  CHECK(says(cross, "every 90\u00b0"));
  CHECK(says(cross, "unevenly on each side: 90 to 270\u00b0"));
  CHECK(says(flat, "every 90\u00b0"));
  CHECK(says(flat, "evenly on each side too"));
  // a 45 degree V-twin on one crank pin: 315 and 405
  CHECK(says(engineFacts(of("vtwin")), "V-twin"));
  CHECK(says(engineFacts(of("vtwin")), "unevenly, 315 to 405\u00b0"));
  CHECK(says(engineFacts(of("i6")), "straight-6: fires every 120\u00b0"));
  CHECK(says(engineFacts(of("single")), "once in two turns"));
  CHECK(says(engineFacts(of("flat4_turbo_unequal")), "flat-4 with a turbo"));
  CHECK(says(engineFacts(of("ev_dual_motor")), "No cylinders"));
}
