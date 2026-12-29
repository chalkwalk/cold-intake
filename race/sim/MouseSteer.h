#pragma once
// A mouse as the steering wheel: where it has been moved to is where the steering is held, as a hand holds a wheel. It doesn't come back by itself: with
// the steering in the middle the tyres already straighten themselves (RaceCar::steerFor). A share of the window's width, so that a big screen and a small one
// ask the same of the hand; softer about the middle, where a car at speed is steered. How far, and how soft: priors, to be set by driving.
#include <algorithm>
#include <cmath>

namespace race {

class MouseSteer {
 public:
  static constexpr float kReach = 0.22f;  // of the window's width, from the middle to full lock
  static constexpr float kSoft = 0.45f;   // of the steering goes with the cube of the way, the rest straight
  void moved(float px, float width) { at_ = std::clamp(at_ + px / std::max(kReach * width, 1.f), -1.f, 1.f); }
  void centre() { at_ = 0.f; }
  float at() const { return at_; }                                             // -1 left .. 1 right, the hand's
  float steer() const { return at_ * (1.f - kSoft + kSoft * at_ * at_); }      // the same, the steering's

 private:
  float at_ = 0.f;
};

}  // namespace race
