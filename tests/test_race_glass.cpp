// The cars' glass broken (race/sim/Damage, GlassCrumbs, labelPanes).
#include <doctest/doctest.h>
#include <cmath>
#include <set>
#include "CarModel.h"
#include "CarStyle.h"
#include "vehicle/Damage.h"
#include "GlassCrumbs.h"
#include "vehicle/RaceCar.h"
using namespace race;

namespace {
int bit(Pane p) { return 1 << int(p); }
int after(const RaceCarSpec& s, V3 at, V3 dir, float speed) {
  Damage d;
  d.impact(s, s.openWheels, at, dir, speed);
  return d.goneMask();
}
}  // namespace

TEST_CASE("glass_a_struck_door_loses_its_window_and_no_other") {
  const RaceCarSpec s = raceSpecFor("i4_na");
  const float y = 0.5f * s.boxSize.y;
  CHECK(after(s, {0.3f, y, 0}, {0, -1, 0}, 3.5f) == 0);  // a scrape along another car
  CHECK(after(s, {0.5f, y, 0}, {0, -1, 0}, 5.f) == bit(Pane::FrontLeft));
  CHECK(after(s, {0.5f, -y, 0}, {0, 1, 0}, 5.f) == bit(Pane::FrontRight));
  CHECK((after(s, {-0.9f, y, 0}, {0, -1, 0}, 5.f) & bit(Pane::BackLeft)) != 0);
  CHECK((after(s, {-0.9f, y, 0}, {0, -1, 0}, 5.f) & bit(Pane::BackRight)) == 0);
  Damage d;
  d.impact(s, false, {0.5f, y, 0}, {0, -1, 0}, 5.f);
  Pane p;
  REQUIRE(d.takeGlass(p));
  CHECK(p == Pane::FrontLeft);
  CHECK_FALSE(d.takeGlass(p));
  d.impact(s, false, {0.5f, y, 0}, {0, -1, 0}, 6.f);
  CHECK_FALSE(d.takeGlass(p));  // (it is gone already)
  CHECK(d.panesOut() == 1);
  d.repair();
  CHECK(d.goneMask() == 0);
}

TEST_CASE("glass_a_windscreen_cracks_and_stays_and_a_roll_takes_the_windows") {
  const RaceCarSpec s = raceSpecFor("i6");
  const float x = 0.5f * s.boxSize.x;
  Damage d;
  d.impact(s, false, {x, 0.4f, 0}, {-1, 0, 0}, 6.f);
  CHECK(d.cracks() == 0);
  d.impact(s, false, {x, 0.4f, 0}, {-1, 0, 0}, 9.f);
  CHECK(d.cracks() == 1);
  CHECK(d.crack()[0].much > 0.3f);
  CHECK(d.crack()[0].u > 0.f);
  CHECK(d.crack()[1].much == 0.f);
  const float before = d.crack()[0].much;
  d.impact(s, false, {x, 0.4f, 0}, {-1, 0, 0}, 13.4f);
  CHECK(d.crack()[0].much > before);
  CHECK_FALSE(d.gone(Pane::Screen));
  Damage roll;
  roll.impact(s, false, {0, 0.6f, 0.9f}, {0, 0, -1}, 5.f);
  CHECK(roll.crack()[1].much > 0.f);
  CHECK(roll.gone(Pane::FrontLeft));
  CHECK_FALSE(roll.gone(Pane::FrontRight));
  roll.impact(s, false, {0, 0.6f, 0.9f}, {0, 0, -1}, 8.f);
  CHECK(roll.panesOut() == 5);
  // nothing to break: a single-seater; a roadster has but its windscreen
  const RaceCarSpec f = raceSpecFor("formula_v10"), r = raceSpecFor("vtwin");
  CHECK(after(f, {0, 0.7f, 0}, {0, -1, 0}, 12.f) == 0);
  CHECK(after(r, {0, 0.7f, 0}, {0, -1, 0}, 12.f) == 0);
  CHECK_FALSE(f.screen);
  CHECK(r.screen);
}

TEST_CASE("glass_every_cars_panes_are_told_apart") {
  for (const char* body : {"coupe", "fastback", "gt", "hatch", "muscle", "rally", "roadster", "saloon", "supercar", "truck", "trail"}) {
    CAPTURE(body);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_" + body + ".glb", parts, &err));
    REQUIRE(parts.count("glass"));
    CarPart& g = parts["glass"];
    labelPanes(g);
    std::set<int> seen;
    double x[7] = {}, y[7] = {}, n[7] = {};
    for (size_t i = 0; i + 11 < g.verts.size(); i += 12) {
      const int k = int(std::lround(g.verts[i + 9]));
      REQUIRE(k >= 1);
      REQUIRE(k <= kPanes);
      seen.insert(k);
      x[k] += g.verts[i]; y[k] += g.verts[i + 1]; n[k] += 1;
    }
    if (std::string(body) == "roadster" || std::string(body) == "trail") { CHECK(seen == std::set<int>{1}); continue; }
    CHECK(seen.size() == size_t(kPanes));
    auto at = [&](Pane p, const double* v) { return v[1 + int(p)] / n[1 + int(p)]; };
    CHECK(std::fabs(at(Pane::Screen, y)) < 0.1);
    CHECK(at(Pane::Screen, x) > at(Pane::FrontLeft, x));
    CHECK(at(Pane::FrontLeft, x) > at(Pane::BackLeft, x));
    CHECK(at(Pane::Rear, x) < at(Pane::FrontLeft, x));
    CHECK(at(Pane::FrontLeft, y) > 0.5);
    CHECK(at(Pane::BackRight, y) < -0.5);
  }
}

TEST_CASE("glass_crumbs_fall_to_the_road_and_lie_there") {
  GlassCrumbs g;
  const GlassCrumbs::GroundZ slope = [](float x, float) { return 0.05f * x; };
  g.shed({0, 0.9f, 1.1f}, {0.5f, 0, 0}, {0, 0, 0.18f}, {0, 1, 0}, {15.f, 0, 0}, slope);
  const size_t many = g.all().size();
  CHECK(many > 300);
  for (int i = 0; i < 60 * 6; ++i) g.step(1.f / 60.f, slope);
  CHECK(g.all().size() == many);
  CHECK_FALSE(g.moving());
  float x = 0.f, y = 0.f;
  for (const GlassCrumb& c : g.all()) {
    CHECK(c.p.z == doctest::Approx(0.05f * c.p.x + 0.004f).epsilon(0.01));
    x += c.p.x / float(many); y += c.p.y / float(many);
  }
  CHECK(x > 4.f);   // carried on with the car
  CHECK(x < 30.f);
  CHECK(y > 0.9f);  // out of its side
  for (int i = 0; i < 20; ++i) g.shed({0, 0.9f, 1.1f}, {0.5f, 0, 0}, {0, 0, 0.18f}, {0, 1, 0}, {15.f, 0, 0}, slope);
  CHECK(int(g.all().size()) == GlassCrumbs::kCapacity);
}
