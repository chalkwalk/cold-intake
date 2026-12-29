#pragma once
// Help for someone new to it: the line to take ahead of the car, painted on the road in the colour of what to do there, and a hand on the
// steering. Both are the computer drivers' own plan (Driver.h), for somebody with some way to go: less of the grip in corners, earlier on the brakes.
// The computer drivers themselves get nothing from it (GOALS A4). Not on the 4x4 courses, where there is no line and no speed to keep.
#include "Driver.h"

namespace race {

class Guide {
 public:
  // (a corner taken at 0.80 of the grip and braked for at 0.65: a professional's plan has 0.92 and 0.85. Priors)
  static DriverSkill plan() { DriverSkill k; k.confidence = 0.80f; k.braking = 0.65f; return k; }
  Guide(const Track&, const RaceCar&);
  void setGrip(float g);  // the road's now (Driver::setGrip)
  float speedAt(float s) const { return driver_.targetSpeed(s); }
  // -1..1 as the player's own steering (RaceCar::steerFor): what would bring the car along the line, from where it is
  float steer(const RaceCar&) const;
  // what the hands do with the help on: the player's steering has its way, more the harder they ask
  static float helped(float player, float guide);
  // 0 hold the throttle .. 0.5 lift .. 1 brake: going v where the plan has `planned`
  static float urgency(float v, float planned);
  // dashes on the road ahead, as triangles: x, y, z, red, green, blue, opacity
  static constexpr int kFloats = 7;
  std::vector<float> paint(const RaceCar&) const;

 private:
  const Track& track_;
  RacingLine line_;
  Driver driver_;
  float grip_ = 1.f;
};

}  // namespace race
