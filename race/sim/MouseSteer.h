#pragma once
// A mouse as the steering wheel: where it has been moved to is where the steering is held, as a hand holds a wheel. It comes back by
// itself only if asked to (`centring`), as a car's own does while it rolls. A share of the window's width, so that a big screen and a small one
// ask the same of the hand; softer about the middle, where a car at speed is steered. How far, how soft and how quickly back: priors, to be set by driving.
#include <algorithm>
#include <cmath>

namespace race {

class MouseSteer {
 public:
  static constexpr float kReach = 0.22f;  // of the window's width, from the middle to full lock
  static constexpr float kReaches[3] = {0.14f, kReach, 0.32f};  // short, medium, long
  static constexpr float kBack[3] = {0.f, 0.6f, 1.5f};          // off, light, firm: the share of the way back it goes in a second, at speed
  static constexpr float kRolling = 10.f;                       // m/s: from here on all of it; none standing
  static constexpr float kSoft = 0.45f;   // of the steering goes with the cube of the way, the rest straight
  void moved(float px, float width) { at_ = std::clamp(at_ + px / std::max(kReaches[reach] * width, 1.f), -1.f, 1.f); }
  void settle(float dt, float speedMs) { at_ *= std::exp(-kBack[centring] * std::clamp(std::fabs(speedMs) / kRolling, 0.f, 1.f) * dt); }
  void centre() { at_ = 0.f; }
  float at() const { return at_; }                                             // -1 left .. 1 right, the hand's
  float steer() const { return at_ * (1.f - kSoft + kSoft * at_ * at_); }      // the same, the steering's

  int reach = 1, centring = 0;  // (the menu's)

 private:
  float at_ = 0.f;
};

}  // namespace race
