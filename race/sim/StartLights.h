#pragma once
// The standing start: five red lights, one a second (the first at 1 s), going
// out 0.2-3 s after the fifth. While they show the car is held on its brakes;
// from lights out it measures the driver's reaction and the car's 0-60 mph.
// No SDL or GL.
#include <cstdint>

namespace race {

enum class StartPhase { None, Lights, Go, Done };

class StartLights {
 public:
  // the car is on the line: start the sequence (seed picks the hold)
  void begin(uint32_t seed);
  void cancel() { *this = {}; }
  // each frame, with the driver's throttle (0-1) and the car's speed (m/s);
  // true on the frame the lights go out
  bool update(float dt, float throttle, float speed);
  StartPhase phase() const { return phase_; }
  bool holding() const { return phase_ == StartPhase::Lights; }
  int lights() const { return lights_; }  // red lights showing (0-5)
  float outAt() const { return outAt_; }  // seconds from the start of the sequence
  float sinceGo() const { return phase_ == StartPhase::Go || phase_ == StartPhase::Done ? t_ : 0.f; }
  float reaction() const { return reaction_; }        // lights out to throttle down; 0 if it already was; -1 not yet
  float zeroToSixty() const { return zeroToSixty_; }  // lights out to 26.82 m/s; -1 not yet

 private:
  StartPhase phase_ = StartPhase::None;
  int lights_ = 0;
  float t_ = 0, outAt_ = 0, reaction_ = -1, zeroToSixty_ = -1;
};

}  // namespace race
