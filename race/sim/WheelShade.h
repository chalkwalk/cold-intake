#pragma once
// How much daylight reaches each place on a road wheel: its spokes, barrel, hub and disc cast on a fine grid, and rays from each corner out
// past them. The frame is the model's: the wheel's centre at the origin, its axle along y, its face to +y. DESIGN §16.63.
#include <vector>
#include "vehicle/Math.h"

namespace race {
class WheelShade {
 public:
  // the tyre's radius, the rim's, half the tyre's width (m)
  WheelShade(float tyre, float rim, float half);
  // a part's triangles: corners `stride` floats apart, each beginning with its place
  void add(const std::vector<float>& corners, size_t stride);
  // the share of the light round a wheel that reaches a surface at p facing n (0 to 1). What passes the face is open; what goes in toward
  // the arch, or into the tyre, is not
  float open(V3 p, V3 n) const;

 private:
  static constexpr float kCell = 0.005f;
  float tyre_, rim_, half_;
  int nr_, ny_;
  std::vector<unsigned char> solid_;
  void set(V3 p);
  bool at(V3 p) const;
};
// what a surface sends on of what it does not see open, seen again by itself, over and over: for a mean reflectance `gives`
inline float manyBounces(float open, float gives) { return open / (1.f - gives * (1.f - open)); }
}  // namespace race
