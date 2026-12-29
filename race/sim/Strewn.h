#pragma once
// Stones, clods and torn turf lying on the sealed ground: what cars have thrown there or dropped from their treads. They
// stay until a wheel goes over them, which flings them on, or a fresh start. No GL here.
#include <cstdint>
#include <vector>
#include "Debris.h"

namespace race {

class Strewn {
 public:
  static constexpr int kCapacity = 3000;
  explicit Strewn(uint32_t seed = 4177u) : rng_(seed) { all_.reserve(kCapacity); }
  struct Piece { V3 p; float size, seed; DebrisKind kind; };
  void lay(const Piece&);
  // a wheel, `dirt` (0..1, WheelState::tyreDirt) of it caked from gravel or from turf, rolled so far over sealed ground
  void shed(V3 contact, V3 fwd, float dirt, bool gravel, float rolled);
  // a wheel over them at `vel`, its tread so far to each side: those under it are flung, into `out`
  void roll(V3 contact, V3 fwd, V3 vel, float half, Debris& out);
  void clear() { all_.clear(); next_ = 0; }
  const std::vector<Piece>& all() const { return all_; }

 private:
  float rnd();
  std::vector<Piece> all_;
  uint32_t rng_;
  size_t next_ = 0;
  float owed_ = 0;
};

}  // namespace race
