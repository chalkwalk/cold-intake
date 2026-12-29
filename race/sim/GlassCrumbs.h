#pragma once
// What a toughened window leaves: crumbs of glass, thrown out as it goes, falling, skipping once or twice and lying on the
// road until a fresh start. They do nothing to anybody. No GL here.
//
// Priors (no figures found): 7 mm across, one drawn for every three or so that fall, how they are thrown.
#include "vehicle/Math.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace race {

struct GlassCrumb {
  V3 p, v;
  float ground = 0;  // the road's height, last it was asked for
  float seed = 0;    // 0..1: how it catches the light
  bool resting = false;
};

class GlassCrumbs {
 public:
  static constexpr int kCapacity = 16000;
  static constexpr float kPerM2 = 6000.f;
  using GroundZ = std::function<float(float, float)>;
  explicit GlassCrumbs(uint32_t seed = 7717u) : rng_(seed) { pool_.reserve(kCapacity); }
  // a pane round `middle`, reaching `along` and `up` each way (half its sides); `out`: away from the car (unit); all world
  void shed(V3 middle, V3 along, V3 up, V3 out, V3 carVel, const GroundZ&);
  void step(float dt, const GroundZ&);
  const std::vector<GlassCrumb>& all() const { return pool_; }
  bool moving() const { return moving_; }
  void clear() { pool_.clear(); next_ = 0; moving_ = false; }

 private:
  float rnd();
  std::vector<GlassCrumb> pool_;
  uint32_t rng_;
  size_t next_ = 0;
  bool moving_ = false;
};

}  // namespace race
