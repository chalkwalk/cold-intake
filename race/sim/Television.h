#pragma once
// The cameras beside the track, and which of them has the picture. A director holds a shot for some seconds, and cuts only to a camera
// that sees the car now and will go on seeing it; with none, the shot is held.
#include "Scenery.h"
#include "Track.h"
#include <cstdint>
#include <vector>

namespace race {

struct TvPost {
  V3 eye;
  float s = 0;                // along the track
  bool tower = false;         // a camera tower stands there (else on a building or a tripod: nothing is drawn)
  SceneryInstance on;         // that tower
  std::vector<uint8_t> seen;  // for each kTvStep of the track, whether a car on its middle is in sight and in reach
};
constexpr float kTvStep = 10.f, kTvReach = 220.f;  // m

// a layout's posts, one to each kPostGap: of the places round there, the one that sees most of the track. `trees`: treesFor's
std::vector<TvPost> placeTvPosts(const Track&, const Terrain&, const std::vector<SceneryInstance>&, const std::vector<V3>& trees);
// nothing between the two: trees, buildings, billboards, the ground
bool tvClear(const Track&, const Terrain&, const std::vector<SceneryInstance>&, const std::vector<V3>& trees, V3 eye, V3 car);

class TvDirector {
 public:
  static constexpr float kHold = 3.f;  // s: no shot is shorter (a prior; broadcasts' are mostly 3 to 8)
  void reset() { post_ = -1; }
  bool on() const { return post_ >= 0; }
  int post() const { return post_; }
  V3 eye() const { return eye_; }
  void step(int layout, V3 car, V3 vel, float dt);

 private:
  int post_ = -1, layout_ = -1;
  float held_ = 0.f, look_ = 0.f, blind_ = 0.f;
  V3 eye_{};
};

}  // namespace race
