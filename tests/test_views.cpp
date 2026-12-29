#include <doctest/doctest.h>
#include "CarModel.h"
#include "CarStyle.h"
#include <cmath>
#include <map>
#include <string>

using namespace race;

namespace {
// how far from `o` along `d` the car's own bodywork is (Moeller-Trumbore); 1e9: nothing there
float toBody(const std::map<std::string, CarPart>& parts, V3 o, V3 d) {
  float best = 1e9f;
  for (const auto& [name, p] : parts) {
    for (size_t i = 0; i + 35 < p.verts.size(); i += 36) {
      auto at = [&](size_t k) { return V3{p.verts[i + 12 * k], p.verts[i + 12 * k + 1], p.verts[i + 12 * k + 2]}; };
      const V3 a = at(0), e1 = at(1) - a, e2 = at(2) - a, q = cross(d, e2);
      const float det = dot(e1, q);
      if (std::fabs(det) < 1e-9f) continue;
      const V3 s = o - a, r = cross(s, e1);
      const float u = dot(s, q) / det, v = dot(d, r) / det, t = dot(e2, r) / det;
      if (u >= 0.f && v >= 0.f && u + v <= 1.f && t > 0.f) best = std::min(best, t);
    }
  }
  return best;
}
}  // namespace

TEST_CASE("the_view_over_the_bonnet_is_clear_of_every_car") {
  for (const char* n : {"i4_na", "v6_60", "i6", "ev_dual_motor", "flat4_turbo_unequal", "v8_crossplane", "v8_crossplane_tube_headers", "v12", "v8_flatplane", "single", "i6_pushrod", "formula_v10"}) {
    CAPTURE(n);
    const CarStyle st = carStyleFor(n);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + st.model, parts, &err), err);
    // ahead, and behind: nothing of the car in the middle of the picture
    CHECK(toBody(parts, st.bonnetEye, {1, 0, 0}) > 10.f);
    CHECK(toBody(parts, st.bootEye, {-1, 0, 0}) > 10.f);
    // over the metal, not in it or far above it
    const float over = toBody(parts, st.bonnetEye, {0, 0, -1});
    CHECK(over > 0.05f);
    CHECK(over < 0.45f);
    // out of doors: no roof or glass overhead
    CHECK(toBody(parts, st.bonnetEye, {0, 0, 1}) > 10.f);
  }
}
