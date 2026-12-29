#pragma once
// The line a drifter is asked to take, as judges mark it on the road: at each bend a clip on the inside, to pass with the front
// bumper as close as can be, and a zone along the outside, to fill with the tail.
//
// Counted as Formula DRIFT's judging rules of 2026 (V1.3) have it: a zone scores by the share of it that the car's wheelbase has
// passed over while sliding, less the share filled of the no-go strip beyond its outer edge; the line is the mean of the zones.
// Where the zones lie, their sizes and how a clip falls off with distance are this game's (priors): the rules leave them to the
// judges of each course.
#include "Track.h"
#include <vector>

namespace race {

class RaceCar;

struct DriftZone {
  float s0 = 0, s1 = 0;  // along the road (m); s1 may pass the end of the lap
  float side = 1;        // the edge it lies along: + left
  bool clip = false;     // the inside's
};

class DriftZones {
 public:
  static constexpr float kWide = 2.5f;    // a zone, across the road (m)
  static constexpr float kNoGo = 1.0f;    // the strip beyond the tarmac's edge
  static constexpr float kNear = 0.5f, kFar = 2.5f;  // a clip passed within this scores in full, beyond that nothing
  static constexpr float kAlong = 0.5f, kAcross = 0.25f;  // the squares it is filled by

  explicit DriftZones(const Track&);
  const std::vector<DriftZone>& zones() const { return zones_; }

  // each frame: the car, and whether it is in a slide. True when a zone has just been left behind (last(), share())
  bool update(const RaceCar&, bool sliding);
  void reset();
  int last() const { return last_; }
  float share() const { return share_; }       // of the last zone, 0..1
  float score(int zone) const { return score_[size_t(zone)]; }  // this lap's; below 0: not come to yet
  float line() const;                          // the mean of the zones passed this lap, 0..1
  float lastLap() const { return lastLap_; }   // below 0: none whole yet
  int passed() const { return passed_; }

  // the zones painted on the road: triangles, each corner (position, opacity, 2 as the paint's mark, kind: -1 a clip, 1 a zone)
  std::vector<float> paint() const;

  // where a cone marks one: beside each clip, and at both ends of a zone behind the no-go strip; on the ground, inside the walls
  std::vector<V3> cones() const;

 private:
  float along(int zone, float s) const;  // m past the zone's start, within half a lap either way
  const Track& track_;
  std::vector<DriftZone> zones_;
  std::vector<float> score_;
  std::vector<unsigned char> full_, over_;  // the squares of the zone the car is at
  int at_ = -1, last_ = -1, passed_ = 0;
  float share_ = 0, near_ = 1e9f, lastLap_ = -1.f;
};

}  // namespace race
