// The person at the wheel (race/sim/DriverPose.h): arms of the right length, hands on the rim, in every car.
#include "CarModel.h"
#include "CarStyle.h"
#include "DriverPose.h"
#include <doctest/doctest.h>
#include <map>
#include <string>

using namespace race;

TEST_CASE("the driver's hands hold the rim of every car's wheel, on arms of a person's lengths") {
  for (const char* car : {"i4_na", "i6", "v8_crossplane", "v8_flatplane", "v12", "flat4_turbo_unequal", "ev_dual_motor", "vtwin", "formula_v10"}) {
    const CarStyle st = carStyleFor(car);
    for (float turned = -7.f; turned <= 7.f; turned += 0.35f)
      for (int side : {1, -1}) {
        INFO(std::string(car) << " turned " << turned << " side " << side);
        const ArmPose a = armPose(side, st.eye, st.steeringWheel, 0.35f, 0.18f, turned);
        CHECK(len(a.elbow - a.shoulder) == doctest::Approx(kUpperArm).epsilon(0.002));
        CHECK(len(a.wrist - a.elbow) == doctest::Approx(kForearm).epsilon(0.002));
        // the wrist is a hand's length from the rim, on the driver's side of it
        const V3 held{std::sin(0.35f) * std::sin(a.grip) * side * 0.18f, std::cos(a.grip) * side * 0.18f, std::cos(0.35f) * std::sin(a.grip) * side * 0.18f};
        const V3 off = a.wrist - st.steeringWheel - held;
        CHECK(len(off) == doctest::Approx(len(kWrist)).epsilon(0.01));
        CHECK(dot(off, V3{std::cos(0.35f), 0.f, -std::sin(0.35f)}) < -0.05f);
        CHECK(std::fabs(a.grip) <= kGripMost + kGripUp + 1e-4f);
      }
    // straight ahead: the two sides mirror each other, elbows hanging, and the shoulders near where they rest
    const ArmPose l = armPose(1, st.eye, st.steeringWheel, 0.35f, 0.18f, 0.f), r = armPose(-1, st.eye, st.steeringWheel, 0.35f, 0.18f, 0.f);
    CHECK(l.elbow.z == doctest::Approx(r.elbow.z));
    CHECK(l.elbow.y - st.eye.y == doctest::Approx(st.eye.y - r.elbow.y));
    CHECK(l.elbow.z < 0.5f * (l.shoulder.z + l.wrist.z));  // (hangs under the line between them)
    CHECK(len(l.shoulder - (st.eye + kShoulder)) < 0.12f);
  }
}

TEST_CASE("the driver's wrists are near straight and their elbows hang, lifting only for a hand at the wheel's top") {
  for (const char* car : {"i4_na", "i6", "v6_60", "v8_crossplane", "v8_flatplane", "v12", "flat4_turbo_unequal", "ev_dual_motor", "vtwin", "i6_pushrod"}) {
    const CarStyle st = carStyleFor(car);
    float was = 0.f;
    for (float turned = -0.6f; turned <= 1.3f; turned += 0.02f) {  // (the left hand goes from low on the rim to its top)
      INFO(std::string(car) << " turned " << turned);
      const ArmPose a = armPose(1, st.eye, st.steeringWheel, 0.35f, 0.18f, turned);
      CHECK(a.bent < (std::string(car) == "v8_flatplane" ? 0.80f : 0.58f));  // (its wheel stands above their shoulders)
      const float below = a.shoulder.z - a.elbow.z;
      if (turned < 0.1f) CHECK(below > 0.08f);                 // hangs
      if (turned > -0.59f) CHECK(std::fabs(below - was) < 0.03f);  // (and never jumps)
      was = below;
      const ArmPose b = armPose(-1, st.eye, st.steeringWheel, 0.35f, 0.18f, -turned);
      CHECK(b.elbow.z == doctest::Approx(a.elbow.z));
      CHECK(b.roll == doctest::Approx(-a.roll).epsilon(0.02));
    }
    CHECK(was < 0.06f);  // up, with the hand
  }
}

TEST_CASE("the driver's model has every part, no longer or shorter than the pose takes it for") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR) + "/race/assets/driver.glb", parts, &err), err);
  for (const char* n : {"driver_head", "driver_body", "driver_upper", "driver_fore", "driver_hand_l", "driver_hand_r"}) {
    INFO(n);
    CHECK(parts.count(n) == 1);
  }
  CHECK(-parts["driver_upper"].minZ > kUpperArm);
  CHECK(-parts["driver_upper"].minZ < kUpperArm + 0.08f);
  CHECK(-parts["driver_fore"].minZ > kForearm);
  CHECK(-parts["driver_fore"].minZ < kForearm + 0.06f);
  CHECK(parts["driver_hand_l"].maxY == doctest::Approx(-parts["driver_hand_r"].minY));
}
