#pragma once
// Water on the track: how deep it lies across the road, cell by cell (2 m
// along, 0.5 m across the tarmac and kerbs), filling while it rains, running
// off the camber, drying, and swept off the line by the tyres. No GL here.
//
// Depth W is the water per unit area (mm), the texture's hollows included:
// the road's texture holds up to its mean texture depth T before a film
// stands above it.
// - Raining at I, a cell fills at I up to the depth the road holds in steady
//   rain: T plus the film above the texture, from Gallaway et al.'s
//   pavement water-depth equation (FHWA, 1979):
//     d = 3.38e-3 T^0.11 L^0.43 I^0.59 S^-0.42 - T   (inches, feet, in/h)
//   with L the drainage path (the distance from the crown, which grows the
//   film toward the edges) and S the cross-fall.
// - Water above the steady depth runs off in about a minute (prior); what
//   the texture holds only evaporates, ~0.3 mm/h (a prior near a summer
//   day's open-water evaporation of 5-7 mm/day).
// - Each tyre that rolls over a cell squeezes out the film above the texture
//   and a share of what is in it (prior), so a drier line forms where the car
//   drives.
#include "Track.h"
#include <vector>

namespace race {

struct WaterParams {
  float textureMm = 0.8f;   // mean texture depth: 0.5-1.5 mm on asphalt (prior within)
  float crossFall = 0.025f; // the camber, 2.5% (road practice)
  float evapMmH = 0.3f;     // evaporation (prior)
  float runoffS = 60.f;     // time for excess water to run off (prior)
  float tyreShare = 0.08f;  // share of the texture's water a tyre's pass removes (prior)
};

// the steady water film above the texture (mm) in rain of I mm/h, drainage
// path L (m); Gallaway's equation, 0 while the texture holds it all
float gallawayFilmMm(float textureMm, float pathM, float rainMmH, float crossFall);

class TrackWater {
 public:
  static constexpr float kCell = 2.f, kBand = 0.5f;
  float halfWidth() const { return kHalf; }  // the road and its kerbs, each side (the track's)
  explicit TrackWater(const Track&, WaterParams = {});
  // start from: all dry (0), each cell at its steady depth in `rainMmH` (1),
  // or the texture full and no film (2)
  void reset(int state, float rainMmH);
  void step(float dt, float rainMmH);
  // a tyre at (s, lateral) moving at `speed` m/s over the road for dt
  void tyre(float s, float lateral, float speed, float dt);
  float depth(float s, float lateral) const;  // mm, bilinear
  // grip's wetness at a point: 0 dry .. 1 the texture full, above 1 a film
  float wetness(float s, float lateral) const { return depth(s, lateral) / p_.textureMm; }
  float mean() const { return mean_; }  // mean depth (mm), as of the last change
  int along() const { return ns_; }
  int across() const { return nl_; }
  const std::vector<float>& cells() const { return w_; }  // ns x nl, row per s
  const WaterParams& params() const { return p_; }

 private:
  float steady(int band, float rainMmH) const;
  WaterParams p_;
  float length_ = 0;
  int ns_ = 0, nl_ = 0;
  std::vector<float> w_;
  float kHalf = 7.2f;
  float mean_ = 0;
  void updateMean();
};

}  // namespace race
