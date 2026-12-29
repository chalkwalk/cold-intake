#pragma once
// The racing line: the path round the lap that bends least, within the tarmac
// (a margin from each edge). Least curvature is the classic approximation of
// the fastest path (it lets the highest cornering speeds; Braghin et al.
// 2008, "Race driver model"), short of a lap-time optimisation. Found by
// minimising the sum of the path's second differences squared, on grids from
// 32 m apart down to 2 m, each point clamped to the road. (On a speedway the
// length counts too: its turns are taken all but flat out.)
//
// Drivers short of that skill keep other lines (the owner's model, 2026-12-23):
// the middle of the road, a safety margin either side; or the middle and in to
// each corner's apex, thinking of one corner at a time and never using the
// outside of the road to set up. A driver's own line is a mix (`use`).
#include "Track.h"
#include <vector>

namespace race {

class RacingLine {
 public:
  static constexpr float kStep = 2.f;  // m between points
  // use: 0 the middle of the road, 1 the middle and each apex, 2 the racing
  // line; between them, that much of the way from one to the next
  explicit RacingLine(const Track&, float margin = 1.0f, float use = 2.f);
  // the same from an apex line (use 1) and a racing line (use 2) already found, for a field of drivers
  static RacingLine mix(const RacingLine& apex, const RacingLine& racing, float use);
  float lateral(float s) const;  // offset from the centre line, + left (m)
  const std::vector<float>& offsets() const { return lat_; }
  float length() const { return length_; }

 private:
  static std::vector<float> leastBend(const Track&, float margin, bool apexOnly);
  std::vector<float> lat_;
  float length_ = 0;
};

}  // namespace race
