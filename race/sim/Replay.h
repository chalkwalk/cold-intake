#pragma once
// A lap driven again as it was: the car's own physics on the driver's recorded inputs, held to the recorded path by a light spring. So everything
// that comes of the driving (the engine, the tyres' noise, the springs, brake lights, dust) is the simulation's, and only the path is the
// recording's. A lap kept before inputs were recorded has its pedals and gears worked out from how it moved.
#include "LapTimer.h"
#include "vehicle/RaceCar.h"

namespace race {

class Replay {
 public:
  static constexpr float kRunUp = 1.f;  // s driven before the recording begins, for the gears and springs to settle
  explicit Replay(const GhostLap&);
  // on the recorded path, up to speed: the car at the start of the recording (it is stepped kRunUp s here)
  void begin(RaceCar&, float aheadPa = 101325.f);
  // before each step of the car: the inputs for it, and the spring's push on the car
  RaceInput drive(RaceCar&, float dt);
  float time() const { return t_; }
  float duration() const { return lap_.duration(); }
  bool over() const { return t_ >= lap_.duration(); }

 private:
  struct Going { CarPose at; V3 v, w; };  // where it was, its velocity and its turning
  Going going(float t) const;
  float gaining(float t) const;  // of its speed, for a lap without inputs (m/s2)
  GhostLap lap_;
  float t_ = 0.f;
  int gear_ = 1;
};

}  // namespace race
