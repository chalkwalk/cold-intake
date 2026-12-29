#pragma once
// Oil on the track: patches where a car has dropped its oil, either fresh or
// covered with cement dust by the marshals. No GL here.
//
// Grip: engine oil on an asphalt road with good texture left a peak friction
// of 0.41 at the lowest in full-scale skid tests (Lambourn & Viner, TRL
// PPR073, "Friction tests on contaminated road surfaces", 2006), against
// roughly 0.8 for the clean road: half the grip (kOilGrip). Cement dust soaks
// most of it up; what it gives back is a prior (kDustedGrip).
#include "vehicle/Math.h"
#include "Track.h"
#include <cstdint>
#include <vector>

namespace race {

struct OilPatch {
  V3 c;              // centre, on the road
  V3 along;          // unit, along the track (patches are long smears)
  float length = 6;  // m, along
  float width = 1.5; // m, across
  bool dusted = false;
};

constexpr float kOilGrip = 0.5f;
constexpr float kDustedGrip = 0.8f;

// `count` patches round the lap, on the racing side of the road, seeded
std::vector<OilPatch> placeOil(const Track&, int count, bool dusted, uint32_t seed = 7u);
// how much of the oil covers point p (0 none .. 1 full film), with soft edges
float oilCover(const OilPatch&, V3 p);
// the share of the surface's grip left at p
float oilGrip(const std::vector<OilPatch>&, V3 p);

// A raced-on track (TrackRubber.h has the grid it is kept in): the oil, rubber dust and dirt a race leaves on the road,
// least on the racing line (where the tyres sweep it off) and more away from
// it, up to a low cover (kGrimeMax of a full film) from 4 m off the line on.
// Wet, the oil floats up through the water and the loss doubles. Both the
// cover and the doubling are priors (set by eye: no source for the amount).
constexpr float kGrimeMax = 0.08f;
float grimeCover(float metresOffLine);

}  // namespace race
