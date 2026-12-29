#pragma once
// The dust a car raises off a loose road: a cloud as wide as the car, rolled up by its wake
// and left hanging behind it. (Debris.h has what the tyres throw: stones, soil, small puffs.)
//
// Measured on unpaved roads, the dust per kilometre grows in proportion to the vehicle's
// speed and to its weight, and the wake that carries it to the vehicle's height (Gillies et
// al., "Effect of vehicle characteristics on unpaved road dust emissions", Atmospheric
// Environment 39, 2005). Priors: how thick that is to the eye, how the cloud spreads, drifts
// and thins, and how long it is worth drawing (real dust hangs for minutes). No GL here.
#include "vehicle/Math.h"
#include "vehicle/Surface.h"
#include <array>
#include <cstdint>
#include <vector>

namespace race {

struct DustPuff {
  V3 p, v;
  float ground = 0.f;            // the road's height under it
  float age = 0, life = 1;       // s
  float size = 1, start = 1;     // across, m: now, and when raised
  float thick = 0, seed = 0;     // opacity when raised
  float rise = 0.f;              // m/s it goes on rising, being hot
  float grow = 1.5f;             // how fast it spreads, against its first size
  bool smoke = false;            // off a sliding tyre
  bool steam = false;            // out of a burst radiator
  bool oil = false;              // oil smoke, off the hot exhaust
};

class DustPlume {
 public:
  static constexpr int kCapacity = 2600;
  static constexpr int kCars = 16;
  static constexpr float kEvery = 0.85f;  // m of road a puff
  static constexpr V3 kBreeze{0.7f, 0.4f, 0.f};

  // how much dust a surface has to give (0..1), dry; wet it gives none. Turf holds its soil down until a tyre sliding at
  // `slip` m/s tears it (priors)
  static float loose(SurfaceType s, float wetness, float slip = 0.f);
  // car `id` has its tail at `tail` (on the road's surface), heading `fwd`, moving at `vel`;
  // `share` is the mean of loose() under its wheels
  void raise(int id, V3 tail, V3 fwd, V3 vel, float width, float height, float massKg, float share, float dt);
  // tyre `wheel` of car `id` sliding on a sealed road with `slideW` watts going into the slide: past kSmokeW the rubber
  // smokes, thicker with the power (how much, and how it spreads, are priors)
  static constexpr float kSmokeW = 22000.f;  // (a tyre at its cornering limit at 30 m/s loses some 15 kW)
  void smoke(int id, int wheel, V3 at, V3 vel, float slideW, float wetness, float dt);
  // steam where car `id`'s radiator has burst, `since` s ago: the coolant, some 105 C and under pressure till then, boils off a
  // hundredth or two of itself at once, and what drips on the hot exhaust goes on boiling (how much shows, how long: priors)
  static constexpr float kSteams = 90.f;  // s
  static float steaming(float since);     // puffs a second
  void steam(int id, V3 at, V3 vel, float ground, float since, float dt);
  // oil on the hot exhaust, `since` s after the blow that broke the engine: grey smoke, a few seconds coming and minutes going, as the metal
  // cools (that a collision does this: vehicle fire investigators' cases; how much, how dark, how long: priors)
  static constexpr float kOilSmokes = 180.f;  // s
  static float oiling(float since);           // puffs a second
  void oil(int id, V3 at, V3 vel, float ground, float since, float dt);
  void step(float dt);
  void clear() { pool_.clear(); next_ = 0; owed_.fill(0.f); smokeOwed_.fill(0.f); steamOwed_.fill(0.f); oilOwed_.fill(0.f); }
  const std::vector<DustPuff>& puffs() const { return pool_; }
  static float alpha(const DustPuff&);

 private:
  float rnd();
  std::vector<DustPuff> pool_;
  void add(const DustPuff&);
  std::array<float, kCars> owed_{};
  std::array<float, 4 * kCars> smokeOwed_{};
  std::array<float, kCars> steamOwed_{}, oilOwed_{};
  uint32_t rng_ = 9176u;
  size_t next_ = 0;
};

}  // namespace race
