#pragma once
// Gears that change by themselves, for a player who has asked for it. The owner's rule (2026-12-28), by the tachometer's yellow (from the engine's
// peak power to its redline): up in the middle of it; down when the gear below would bring the engine to the middle of it too, but at least a tenth of the
// redline under where it changes up, and not within a second of having done so, or the two would answer each other.
#include "vehicle/RaceCar.h"
#include <algorithm>

namespace race {

class AutoGears {
 public:
  static constexpr float kUnder = 0.10f, kAfterUp = 1.f;  // of the redline; s
  static constexpr float kBetween = 0.4f;                 // s from any change to the next: a change takes 0.2, and settles
  static float yellowFrom(const RaceCar&);                // rpm, as the dial draws it
  // (never past 0.96 of the redline: with tyres slipping, the road's speed falls short of the engine's, and a single-seater, whose power climbs all the
  // way to its redline, sat on its limiter in first)
  static float upAt(const RaceCar& c) { return std::min(0.5f * (yellowFrom(c) + c.redlineRpm()), 0.96f * c.redlineRpm()); }
  static float downTo(const RaceCar& c) { return upAt(c) - kUnder * c.redlineRpm(); }  // what the gear below may bring at most
  // the gear to ask for, the car being in `gear` (1 or above)
  int step(const RaceCar&, int gear, float dt);
  void hold(float s) { wait_ = s; }  // the player has chosen one: let it be so long

 private:
  float wait_ = 0.f, sinceUp_ = 1e9f;
};

}  // namespace race
