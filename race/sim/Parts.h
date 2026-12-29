#pragma once
// Pieces broken off the cars, left on the track: panel shards, a wing. Each is a flat
// plate, thrown from the blow, tumbling through the air, bouncing and sliding to rest
// on the ground, and knocked on by any car that drives into it. They stay until a fresh
// start. A wheel that
// goes over one may be cut: one time in fifty by a shard, one in eight by a wing's carbon (priors).
//
// How many come off a blow and how they fly are priors: no source was found.
#include "vehicle/Math.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace race {

struct Loose;

struct Part {
  V3 p, v, spin;       // m, m/s, rad/s (world)
  Quat rot;
  V3 size;             // m, along its own axes: length, width, thickness (z)
  bool painted = true; // the car's paint, else black plastic
  int car = -1;        // whose paint: -1 the player's, else the racer's index
  bool resting = false, soft = false;  // soft: the ground it last touched
  float aloft = 0;     // s since it last touched anything
  float slide = 0;     // m/s over the ground, while it touches it
};

class Parts {
 public:
  static constexpr int kCapacity = 96;
  explicit Parts(uint32_t seed = 991u) : rng_(seed) { parts_.reserve(kCapacity); }
  // the ground there; true if it is soft (grass, gravel)
  using Ground = std::function<bool(float x, float y, float& height, V3& normal)>;
  // a piece that struck the ground, or was struck by a car: to be heard
  struct Struck { V3 at, size; float speed; bool soft; bool board = false; };
  void strikes(const Struck& s) { struck_[strikes_++ % kHeard] = s; }  // (a braking board, which is none of these: FallenBoard)
  static constexpr uint32_t kHeard = 16;
  // what came off a car: `at` and `out` (away from the car) in the world, its velocity
  void shed(V3 at, V3 out, V3 carVel, float crush, bool wing, int car, bool mirror = false);
  void step(float dt, const Ground&);
  // a car's body (centre, axes, half sizes) moving at vel: parts under or in front of it are knocked on
  // under one of its front tyres (rear, going backwards), so far (track) from side to side and so wide, a sharp one may cut it:
  // the wheel cut (0 .. 3, as RaceCar's), or -1
  static constexpr float kShardCuts = 0.02f, kWingCuts = 0.125f;
  int hit(V3 centre, V3 fwd, V3 left, float hx, float hy, V3 vel, float track = 0.f, float tyre = 0.f);
  // the hardest of the pieces in the air that the last hit() struck: where, how fast it closed, its weight and the narrow side it came with
  struct Knock { V3 at; float speed = 0.f, kilos = 0.f, wide = 0.1f; };
  const Knock& knock() const { return knock_; }
  static float kilos(V3 size) { return size.x * size.y * size.z * (size.z > 0.02f ? 200.f : 1000.f); }  // (plastic; a wing's sandwich: priors)
  void clear() { parts_.clear(); next_ = 0; }
  uint32_t strikes() const { return strikes_; }  // how many so far; the last kHeard are kept
  const Struck& strike(uint32_t i) const { return struck_[i % kHeard]; }
  const std::vector<Part>& all() const { return parts_; }

 private:
  float rnd();
  void add(const Part&);
  std::vector<Part> parts_;
  uint32_t rng_;
  size_t next_ = 0;
  Struck struck_[kHeard] = {};
  uint32_t strikes_ = 0;
  Knock knock_;
  void heard(Part&, float speed, bool soft);
};

}  // namespace race
