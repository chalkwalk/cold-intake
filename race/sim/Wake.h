#pragma once
// The surface of a ford or a bog round the player's car: a window of 16 m, 25 cm cells, of the linear shallow-water wave equation
// (h_tt = g D lap h, D the depth), pushed by what the car's body and wheels displace as they move into each cell. So the wave at its nose,
// the hollow behind it, the ripples running to the banks and the wake's V come out of the car's own motion. Liquid mud is the same
// with the waves damped out: it is only heaped and slumps back. For the eye alone: the forces on the car are RaceCar's. No GL here.
// Priors: the share of the displaced volume that shows (0.42), the damping, the foam.
#include <vector>

namespace race {

class Track;
class RaceCar;

class Wake {
 public:
  static constexpr int kN = 64;  // cells a side
  static constexpr float kCell = 0.25f;
  void step(const Track&, const RaceCar&, float dt);
  void clear() { pool_ = -1; }
  int pool() const { return pool_; }  // which of Track::trailParts the car is at; -1 none
  bool mud() const { return mud_; }
  float level() const { return level_; }
  int x0() const { return x0_; }      // the window's corner, in whole metres
  int y0() const { return y0_; }
  // over the still level: the wave at a cell; under the car, below its floor (it keeps the water out)
  float height(int i, int j) const { const int k = j * kN + i; return h_[size_t(k)] < cut_[size_t(k)] ? h_[size_t(k)] : cut_[size_t(k)]; }
  float foam(int i, int j) const { return foam_[size_t(j * kN + i)]; }
  float highest() const;

 private:
  void move(const Track&, int x0, int y0);
  int pool_ = -1, x0_ = 0, y0_ = 0;
  float level_ = 0.f, left_ = 0.f;
  bool mud_ = false;
  std::vector<float> h_, v_, depth_, sunk_, cut_, foam_, tmp_;
};

}  // namespace race
