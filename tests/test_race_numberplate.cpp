// Each car's own registration (NumberPlate.h)
#include <doctest/doctest.h>
#include "NumberPlate.h"
#include <cmath>
#include <set>
using namespace race;

TEST_CASE("registrations_have_the_british_form_and_differ") {
  std::set<std::string> seen;
  for (uint32_t k = 0; k < 100; ++k) {
    const std::string s = registration(k);
    REQUIRE(s.size() == 8);
    CHECK(s[4] == ' ');
    const std::string age = s.substr(2, 2);
    CHECK((age == "17" || age == "14" || age == "71" || age == "74"));
    CHECK(s == registration(k));
    seen.insert(s);
  }
  CHECK(seen.size() == 100);
}

TEST_CASE("a_registration_lies_where_the_models_own_did") {
  CarPart own;
  // two corners of characters at each end: 0.35 m by 66 mm, the front's middle 0.5 m up and the back's 0.7
  for (float x : {2.2f, -2.1f})
    for (float side : {-1.f, 1.f}) own.verts.insert(own.verts.end(), {x, side * 0.18f, (x > 0 ? 0.5f : 0.7f) + side * 0.033f, x > 0 ? 1.f : -1.f, 0, 0, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, -3.f});
  const PlateText t = plateText(own);
  REQUIRE(t.at.size() == 2);
  const std::vector<float> v = plateStrokes(t, "LL17 HLM");
  REQUIRE(v.size() % 36 == 0);
  float left[2] = {-1e9f, -1e9f};  // of the first letter's upright, by which side of the car it is on
  for (size_t i = 0; i < v.size(); i += 12) {
    const bool front = v[i] > 0.f;
    CHECK(std::fabs(v[i + 1]) < 0.20f);
    CHECK(std::fabs(v[i + 2] - (front ? 0.5f : 0.7f)) < 0.036f);  // (a slanting stroke's corner stands 2 mm past)
    CHECK(v[i + 11] == -3.f);
    if (i < 12 || (left[1] < -1e8f && !front)) left[front ? 0 : 1] = v[i + 1];
    // drawn to be seen from outside
    if (i % 36 == 0) {
      const float ay = v[i + 13] - v[i + 1], az = v[i + 14] - v[i + 2], by = v[i + 25] - v[i + 1], bz = v[i + 26] - v[i + 2];
      CHECK((ay * bz - az * by) * v[i + 3] > 0.f);
    }
  }
  CHECK(left[0] < 0.f);  // (from ahead, the text starts on the car's right)
  CHECK(left[1] > 0.f);
}
