#include <doctest/doctest.h>
#include "Badges.h"
#include "CarName.h"
#include "CarStyle.h"
#include <cmath>
using namespace race;

TEST_CASE("every_car_carries_its_makers_mark_and_its_models_name") {
  for (const CarName& c : kCarNames) {
    CAPTURE(std::string(c.stem));
    std::map<std::string, CarPart> parts, before;
    REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + carStyleFor(c.stem).model, parts));
    before = parts;
    const std::vector<Badge> b = addBadges(parts, c.make, c.badge);
    int marks = 0, names = 0, noses = 0;
    for (const Badge& q : b) {
      MESSAGE(std::string(c.stem) << (q.letters ? " name" : " mark") << " on " << q.part << " at " << q.x << " " << q.y << " " << q.z << ", " << q.wide << " x " << q.high);
      (q.letters ? names : marks)++;
      if (q.x > 0.f) ++noses;
      CHECK(q.part != "number_board");  // (not there without race paint)
      // on the panel's own mesh, a badge's thickness over it
      const auto& now = parts[q.part].verts;
      REQUIRE(now.size() > before[q.part].verts.size());
      for (size_t i = before[q.part].verts.size(); i < now.size(); i += 12) {
        CHECK(std::isfinite(now[i]));
        CHECK(std::fabs(now[i]) > 0.8f);
      }
    }
    CHECK(noses == 1);
    CHECK(marks == (c.badge[0] ? 2 : 1));
    CHECK(names == (c.badge[0] ? 1 : 0));
  }
}
