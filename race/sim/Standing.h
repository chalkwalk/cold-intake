#pragma once
// What stands round a track, from above: the height of the tallest thing at each place and its
// colour. A wet road's mirror image of the trees and buildings is looked up in it (Render.cpp
// `standing`), as nothing of the picture itself is at hand while the road is drawn.
#include <functional>
#include <vector>
#include "vehicle/Math.h"

namespace race {

struct Standing {
  int n = 0;
  float x0 = 0, y0 = 0, cell = 1;  // (x0, y0): the corner; square
  std::vector<float> rgbz;         // n x n x 4: colour, and the top's height in the world

  Standing(int n, float x0, float y0, float side, const std::function<float(float, float)>& ground, V3 groundColour);
  // a round crown: radius r, its top at z in the middle and lower toward the edge by a third of its height h
  void crown(V3 foot, float r, float h, V3 colour);
  // triangles, 12 floats a corner: position, normal, colour, ...
  void mesh(const std::vector<float>& v);
  // the first thing a ray from p rising by `slope` meets within `far`: its distance, or -1 (as the shader looks, in fine steps)
  float meets(V3 p, float dx, float dy, float slope, float far) const;
  float top(float x, float y) const;
  // the map at half the size: of each four the tallest, so that a long step over it misses nothing
  static std::vector<float> halved(const std::vector<float>& rgbz, int n);

 private:
  void raise(int i, int j, float z, V3 c);
};

}  // namespace race
