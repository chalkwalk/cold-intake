#include <doctest/doctest.h>
#include "CarStyle.h"
#include "LampPod.h"
#include <cmath>
#include <string>

using namespace race;

TEST_CASE("only_a_rally_setup_carries_the_lamp_pod") {
  const RaceCarSpec s = raceSpecFor("i6");
  CHECK_FALSE(withSetup(s, Setup::Stock).lampPod);
  CHECK_FALSE(withSetup(s, Setup::Track).lampPod);
  CHECK(withSetup(s, Setup::Rally).lampPod);
  // so the computer's cars have it on a stage and nowhere else
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    CHECK(withSetup(s, aiSetupFor(t), t.cover()).lampPod == (t.kind() == TrackKind::Rally));
  }
}

TEST_CASE("each_body_carries_its_stage_lamps_on_the_bonnet_below_the_drivers_eye") {
  for (const char* preset : {"i4", "v8_crossplane_tube_headers", "v8_crossplane", "v12", "v8_flatplane", "flat4", "i6", "ev_dual", "single", "coupe"}) {
    const CarStyle st = carStyleFor(preset);
    CAPTURE(st.body);
    std::map<std::string, CarPart> parts;
    REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/" + st.model, parts));
    const LampPod pod = makeLampPod(parts, st.body);
    REQUIRE(pod.lamps.size() == 4);
    REQUIRE(pod.part.verts.size() % 36 == 0);
    const float nose = std::max(parts["body"].maxX, parts.count("bonnet") ? parts["bonnet"].maxX : -9.f);
    MESSAGE(st.body << ": lens at x " << pod.lamps[0].x << ", z " << pod.lamps[0].z << ", nose " << nose << ", eye " << st.eye.z);
    CHECK(pod.part.maxX < nose + 0.05f);                 // behind the nose
    CHECK(pod.lamps[0].x > st.eye.x + 1.2f);             // ahead of the windscreen
    CHECK(pod.part.maxZ < st.eye.z + 0.02f);             // the horizon stays clear over it
    CHECK(pod.part.maxY < parts["body"].maxY);
    CHECK(pod.lamps[0].y == doctest::Approx(-pod.lamps[3].y));
    // every face wound to be seen from the side its normals point to
    int bad = 0;
    const auto& v = pod.part.verts;
    for (size_t i = 0; i + 35 < v.size(); i += 36) {
      const V3 a{v[i], v[i + 1], v[i + 2]}, b{v[i + 12], v[i + 13], v[i + 14]}, c{v[i + 24], v[i + 25], v[i + 26]};
      if (dot(cross(b - a, c - a), V3{v[i + 3], v[i + 4], v[i + 5]}) < 0.f) ++bad;
    }
    CHECK(bad == 0);
  }
  // an open-wheeler has nowhere to put them
  std::map<std::string, CarPart> f;
  REQUIRE(loadCarModel(std::string(ES_SOURCE_DIR) + "/libs/cars/models/car_formula.glb", f));
  CHECK(makeLampPod(f, "formula").lamps.empty());
}

TEST_CASE("a_closed_car_has_a_window_net_in_the_track_setup_only") {
  for (const char* car : {"i6", "v8_crossplane", "i4_na"}) {
    CHECK(withSetup(raceSpecFor(car), Setup::Track).windowNet);
    CHECK_FALSE(withSetup(raceSpecFor(car), Setup::Stock).windowNet);
    CHECK_FALSE(withSetup(raceSpecFor(car), Setup::Rally).windowNet);
  }
  for (const char* car : {"formula_v10", "i6_pushrod"}) CHECK_FALSE(withSetup(raceSpecFor(car), Setup::Track).windowNet);  // (no side windows)
}
