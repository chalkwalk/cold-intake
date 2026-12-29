// The daylight on the buildings' corners (race/sim/SceneryLight.h): right where it can be worked out by hand, and the stored file made for the models there are.
#include "Scenery.h"
#include "SceneryLight.h"
#include <cmath>
#include <doctest/doctest.h>

using namespace race;

namespace {
// a level square of side 2 h at height z, facing up or down, of one colour
std::vector<float> slab(float h, float z, float up, float grey) {
  std::vector<float> v;
  const float x[6] = {-h, h, h, -h, h, -h}, y[6] = {-h, -h, h, -h, h, h};
  for (int i = 0; i < 6; ++i) { const int k = up > 0.f ? i : 5 - i; v.insert(v.end(), {x[k], y[k], z, 0.f, 0.f, up, grey, grey, grey, 0.f, 0.8f, 0.f}); }
  return v;
}
}  // namespace

TEST_CASE("a corner sees as much of the sky and the ground as geometry says") {
  const std::vector<float> top = slab(1.f, 3.f, 1.f, 0.5f), under = slab(1.f, 2.9f, -1.f, 0.5f);
  const SceneryLight l({&top, &under});
  DayShare s = l.at({0, 0, 5.f}, {0, 0, 1}, 400);
  CHECK(s.sky == doctest::Approx(1.f));
  s = l.at({9.f, 0, 1.f}, {1, 0, 0}, 400);  // a wall with nothing before it: half and half
  CHECK(s.sky == doctest::Approx(0.5f).epsilon(0.03));
  CHECK(s.ground == doctest::Approx(0.5f).epsilon(0.03));
  s = l.at({0, 0, 2.88f}, {0, 0, -1}, 400);  // a ceiling sees only the ground
  CHECK(s.sky == 0.f);
  CHECK(s.ground == doctest::Approx(1.f));
  // level ground under the square: a square of half side a at height h fills F = 4 / (2 pi) * 2 a/sqrt(a2+h2) atan(a/sqrt(a2+h2)) of what it sees
  const float a = 1.f, h = 2.9f, r = a / std::sqrt(a * a + h * h), full = 4.f / 6.2831853f * 2.f * r * std::atan(r);
  s = l.at({0, 0, 0.001f}, {0, 0, 1}, 2000);
  CHECK(1.f - s.sky == doctest::Approx(full).epsilon(0.06));
  CHECK(s.ground + s.own == doctest::Approx(0.5f * full).epsilon(0.06));  // (its underside, half grey and seeing only ground, passes on half)
}

TEST_CASE("the stored light is the buildings' own, and a stand's back rows get less than its front") {
  std::map<std::string, CarPart> parts;
  std::string err;
  const std::string dir = std::string(ES_SOURCE_DIR) + "/race/assets";
  REQUIRE_MESSAGE(loadScenery(dir, parts, &err), err);
  const auto kept = readBuildings(dir + "/buildings.light", parts);
  REQUIRE_MESSAGE(!kept.empty(), "run es-race-laps --light");
  const auto now = lightBuildings(parts, {"marshal"});
  for (const auto& [name, d] : now) {
    const auto& k = kept.at(name);
    REQUIRE(k.size() == d.size());
    float off = 0.f;
    for (size_t i = 0; i < d.size(); ++i) off = std::max(off, std::fabs(d[i].sky - k[i].sky) + std::fabs(d[i].ground - k[i].ground));
    CHECK(off < 0.01f);
  }
  const auto rows = standRows(parts, kept);
  CHECK(rows[9].sky < 0.5f * rows[1].sky);
  for (const DayShare& r : rows) { CHECK(r.sky > 0.01f); CHECK(r.sky + r.ground + r.own < 1.01f); }
  const auto sit = sitterRows(parts);
  for (size_t r = 0; r < 10; ++r) {
    CHECK(sit[r].sky == doctest::Approx(kSitters[r].sky).epsilon(0.02));
    CHECK(sit[r].ground == doctest::Approx(kSitters[r].ground).epsilon(0.02));
    CHECK(std::fabs(sit[r].own - kSitters[r].own) < 0.02f);
  }
  // a changed model does not take it
  parts["marshal"].verts[0] += 0.1f;
  CHECK(readBuildings(dir + "/buildings.light", parts).empty());
}
