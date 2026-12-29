#pragma once
// The marks other days' cars have left on the road: where they locked a wheel into a corner, spun the driven
// pair out of it, ran on straight across the grass, or went round. Laid once, when the track is set up, by
// the same pen as the cars' own (Skids.h), so they look alike and wear away as new ones are laid. No GL here.
//
// Where they lie follows from the racing line: a corner gets as many as it asks speed to be lost, from its
// braking zone on. A spin is a car sliding to rest at 0.9 g while it turns, its tyres marking wherever they
// point more than 8 degrees off the way they go. How many, how dark and how long are priors, after
// photographs of circuits.
#include "RacingLine.h"
#include "Track.h"
#include <cstdint>
#include <functional>

namespace race {

struct MarkPoint {
  int wheel;       // 0..3, as RaceCar's: front left, front right, rear left, rear right
  bool on;         // false: the tyre leaves no mark here (lift the pen)
  V3 at, side, up; // on the ground; the car's left and the ground's normal
  float dark;      // 0..1
  bool soil;       // on grass or gravel
};
// none on a stage: its loose road keeps no rubber
void layOldMarks(const Track&, const RacingLine&, uint32_t seed, const std::function<void(const MarkPoint&)>& pen);

}  // namespace race
