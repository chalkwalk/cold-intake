#pragma once
// Debris thrown up by the tyres off the track: grass clippings and soil on
// grass, stones and dust on gravel. A fixed pool of particles, each flung from
// a tyre's contact patch, falling under gravity and air drag, and coming to
// rest on the ground (stones bounce once or twice) before fading. No GL here.
//
// How much is thrown and how fast are priors (no source; set by eye): the
// rate grows with the tyre's speed over the ground and much more with its
// slip, as a spinning or sliding tyre digs in; particles leave the trailing
// edge of the patch at up to the slip speed, backwards and upwards.
#include "vehicle/Math.h"
#include "vehicle/Surface.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace race {

enum class DebrisKind : uint8_t { Grass, Soil, Stone, Dust, Spray, Turf, Snow, Mud, Water, Powder };  // (Turf: a torn-out clump; Mud: a wet clod; Water: a sheet of it breaking into drops; Powder: snow as a fine cloud)

// a car's body as a box in its own frame, for what it throws to strike
struct CarHull { V3 pos; M3 rot; V3 lo, hi; };

struct DebrisParticle {
  V3 p, v;
  float age = 0, life = 0, size = 0, seed = 0;
  float turn = 0;  // how far it has tumbled, radians
  DebrisKind kind = DebrisKind::Soil;
  bool resting = false;
};

class Debris {
 public:
  static constexpr int kCapacity = 5000;
  explicit Debris(uint32_t seed = 12345u) : rng_(seed) { pool_.reserve(kCapacity); }

  // a tyre on `surface` at its contact patch `p`, heading `fwd` (unit, along
  // the ground), the car's velocity there `vel`, its slip speed (m/s) and load
  // share (load / nominal). Emits for dt seconds.
  void emit(SurfaceType surface, V3 p, V3 fwd, V3 vel, float slipSpeed, float loadShare, float dt, float wetness = 0.f);
  // spray off a wet road: the water the tread lifts and throws off behind the
  // tyre as a mist, growing with the speed (prior, set by eye: no source for
  // the amount). wetness 0..1 as RaceCar::setWetness.
  void spray(V3 p, V3 fwd, V3 vel, float wetness, float dt);
  // water a wading wheel and the body over it part and throw to the side: from p, on the water's surface, toward `out` (unit, level),
  // the car going through it at v (m/s) with `depth` m of it round the wheel
  void part(V3 p, V3 out, V3 vel, float depth, float dt);
  // advance every particle; groundZ gives the ground's height under (x, y); what flies into `car` comes back out of the
  // nearest side of it; `keep` is asked of each solid piece as it comes to rest, and takes it away if true
  void step(float dt, const std::function<float(float, float)>& groundZ, const CarHull* car = nullptr, const std::function<bool(const DebrisParticle&)>& keep = {});
  // one that lay on the ground (Strewn), struck
  void fling(DebrisKind k, V3 p, V3 v, float size) { spawn(k, p, v, 6.f, size); }

  const std::vector<DebrisParticle>& particles() const { return pool_; }
  int count() const { return int(pool_.size()); }
  // opacity of a particle now: fades in its last 30% of life
  static float alpha(const DebrisParticle&);

 private:
  float rnd();  // 0..1
  void spawn(DebrisKind, V3 p, V3 v, float life, float size);
  std::vector<DebrisParticle> pool_;
  float carry_[4] = {0, 0, 0, 0};  // fractional particles owed (grass, gravel, spray, parted water)
  uint32_t rng_;
  int next_ = 0;  // oldest slot to overwrite when full
};

}  // namespace race
