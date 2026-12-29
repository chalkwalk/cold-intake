#pragma once
// The light the ground throws back up at a car: from the surface beside it on each of its four sides, by whether the sun
// gets there (past the trees and houses, Standing.h, and past the car itself). The sky's own light (Render.cpp) already
// holds a mean ground in full sun; the shader puts the difference right. No GL here.
#include <array>
#include <vector>
#include "vehicle/Math.h"
#include "vehicle/Surface.h"

namespace race {

class Track;
struct Standing;

struct GroundLight {
  // each side's light, as the shader's radiances: ahead, behind, left, right
  std::array<V3, 4> side{};
  // the surfaces' mean colours, from their scans (assets/textures/wa_*.png); dry
  static V3 albedo(SurfaceType, bool stage, float verge, bool street = false);
  // the share of the sun that reaches p (0 .. 1): what stands in the way, and a car's box (centre, forward, half length and width, height)
  static float sunned(const Standing* stands, V3 p, V3 sun, V3 car, V3 fwd, float hx, float hy, float high);
  // sunLit: what level ground of albedo 1 sends back in full sun; skyLit: under the sky alone
  static GroundLight at(const Track&, const Standing*, V3 car, V3 fwd, float hx, float hy, float high, V3 sun, float sunLit, float skyLit, float wet);
};

// The same for what stands still: the ground's colour, height and share of sun over the whole place, for the shaders to look up
// beside a wall or a tree. Square, as Standing's map is, and over the same ground.
struct GroundMap {
  int n = 0;
  float x0 = 0, y0 = 0, side = 1;
  std::vector<V3> colour;           // n x n, dry
  std::vector<float> height, sun;   // m in the world; 0 .. 1
  // how much of the sky's light level ground gets past what stands round it (1: all), there and kUp metres above; and the
  // colour of what hides the rest, by its share
  static constexpr float kUp = 8.f;
  std::vector<float> sky, skyUp;
  std::vector<V3> round;
  std::vector<float> roundSun;  // how much of the sun on level ground that same thing's sides send here, before their colour
  GroundMap(const Track&, int n, float x0, float y0, float side);
  float openRound(float x, float y) const;  // sky, the mean within some 15 m, without steps
  void open(const Standing&);  // works out sky, skyUp and round
  // the sun on what stands round each place, by which of its sides it shines on: round's mix of colours and roundSun. After light()
  void bounce(V3 sun);
  void light(const Standing*, V3 sun, int from = 0, int to = 1 << 30);  // again when the sun has moved: these rows of it
  // what a place sees of the things round it: which way (of twelve), how much of its light they take, and their colour
  struct Seen { V3 colour; float share; float gap; unsigned char way; };
  std::vector<Seen> seen;
  std::vector<unsigned> seenFrom;  // n x n + 1: where each place's begin
  V3 at(int i, int j) const { return {x0 + (float(i) + 0.5f) * side / float(n), y0 + (float(j) + 0.5f) * side / float(n), height[size_t(j) * size_t(n) + size_t(i)]}; }
};

}  // namespace race
