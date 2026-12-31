#include <doctest/doctest.h>
#include "CarName.h"
#include <filesystem>
#include <set>
using namespace race;

TEST_CASE("every_car_has_a_name_of_its_own") {
  std::set<std::string> names;
  int cars = 0;
  for (const auto& e : std::filesystem::directory_iterator(std::string(ES_SOUND_DIR) + "/presets")) {
    if (e.path().extension() != ".json") continue;
    CAPTURE(e.path().stem().string());
    const CarName* n = carName(e.path().stem().string());
    REQUIRE(n);
    names.insert(n->name);
    ++cars;
  }
  CHECK(int(names.size()) == cars);
  CHECK(carName("nothing") == nullptr);
}
