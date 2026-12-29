#include <doctest/doctest.h>
#include "CarStyle.h"
#include "PartMesh.h"
#include "RollCage.h"
#include <cmath>
#include <string>

using namespace race;

namespace {
std::map<std::string, CarPart> partsOf(const std::string& model) {
  std::map<std::string, CarPart> parts;
  REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + (model.rfind("car_", 0) == 0 ? "/libs/cars/models/" : "/race/assets/") + model, parts));
  return parts;
}
}  // namespace

TEST_CASE("a_race_cars_cage_stays_inside_its_cabin_and_out_of_the_drivers_view") {
  for (const char* preset : {"v6_60", "i6", "v8_crossplane", "v12", "v8_flatplane", "ev_dual"}) {
    const CarStyle st = carStyleFor(preset);
    CAPTURE(st.body);
    const auto parts = partsOf(st.model);
    const CarPart cage = makeRollCage(parts, st.body);
    REQUIRE(cage.verts.size() > 36u * 200u);
    REQUIRE(cage.verts.size() % 36 == 0);
    const std::map<std::string, CarPart> glass = {{"panes", parts.at("glass")}};
    const Skin skin(parts, -9.f), panes(glass, -9.f);
    int through = 0, inSight = 0, turned = 0, uneven = 0;
    const auto& v = cage.verts;
    for (size_t i = 0; i + 35 < v.size(); i += 36) {
      const V3 a{v[i], v[i + 1], v[i + 2]}, b{v[i + 12], v[i + 13], v[i + 14]}, c{v[i + 24], v[i + 25], v[i + 26]};
      turned += dot(cross(b - a, c - a), V3{v[i + 3], v[i + 4], v[i + 5]}) < -1e-9f;
      const float roof = std::max(skin.top(a.x, a.y), panes.top(a.x, a.y));
      through += roof > 0.f && a.z > roof;
      uneven += std::fabs(a.y) > parts.at("body").maxY;
      // straight ahead: 12 degrees either side of the wheel's middle, and 10 up (the pillars themselves begin 13 to the left)
      const V3 d = a - st.eye;
      inSight += d.x > 0.2f && std::fabs(d.y) < 0.21f * d.x && std::fabs(d.z) < 0.18f * d.x;
    }
    CHECK(turned == 0);
    CHECK(through == 0);
    CHECK(uneven == 0);
    CHECK(inSight == 0);
  }
}

TEST_CASE("bodies_with_a_cage_of_their_own_or_no_cabin_get_none") {
  for (const char* preset : {"i4", "flat4", "single", "formula", "i6_pushrod", "v8_crossplane_tube_headers"}) {
    const CarStyle st = carStyleFor(preset);
    CAPTURE(st.body);
    CHECK(makeRollCage(partsOf(st.model), st.body).verts.empty());
  }
}

TEST_CASE("every_drivers_helmet_fits_under_the_roof") {
  const auto who = partsOf("driver.glb");
  const CarPart& head = who.at("driver_head");  // (about the eye)
  for (const char* preset : {"v6_60", "i6", "v8_crossplane", "v12", "v8_flatplane", "ev_dual", "i4", "flat4", "v8_crossplane_tube_headers"}) {
    const CarStyle st = carStyleFor(preset);
    CAPTURE(st.body);
    const auto parts = partsOf(st.model);
    const Skin skin(parts, -9.f);
    float least = 1e9f;
    for (float dx : {head.minX + 0.08f, 0.5f * (head.minX + head.maxX), head.maxX - 0.08f}) {
      const float roof = skin.top(st.eye.x + dx, st.eye.y);
      if (roof > st.eye.z) least = std::min(least, roof - (st.eye.z + head.maxZ));
    }
    MESSAGE(st.body << ": " << 100.f * least << " cm from the helmet's top to the roof's skin");
    CHECK(least > 0.02f);
  }
}
