#pragma once
// The clear sky by day: sunlight scattered by the air and a little haze, and dimmed by ozone, worked out at 16 wavelengths
// and seen as colours; light scattered more than once is in it. One table for a height of the sun (DESIGN 16.57).
#include <vector>
#include "vehicle/Math.h"

namespace race {

struct SkyTable {
  static constexpr int kAcross = 48, kUp = 64;  // round from the sun's bearing (0 .. pi), and up (the sine of the height is the square of the place)
  std::vector<V3> at;   // kUp rows of kAcross: kcd/m2 in linear sRGB, by a white in which the noon sun is white, as the game has it
  V3 level{0, 0, 0};    // what it throws on level ground (klux, same colours)
  V3 look(V3 dir, V3 sun) const;
};

SkyTable skyTable(float sunElevationDeg);

}  // namespace race
