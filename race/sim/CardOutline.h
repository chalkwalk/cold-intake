#pragma once
// The shape a picture with holes is drawn on. A tree's picture is a third leaves; on a whole square each pixel of the rest is looked up
// only to be thrown away, and a wood is many trees deep. So the square's empty corners are cut off. No GL here.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace race {

using CardCorner = std::array<float, 2>;  // across and down the picture, 0 to 1

inline float cardArea(const std::vector<CardCorner>& p) {
  float a = 0.f;
  for (size_t i = 0; i < p.size(); ++i) { const auto &q = p[i], &r = p[(i + 1) % p.size()]; a += q[0] * r[1] - r[0] * q[1]; }
  return 0.5f * std::fabs(a);
}

// The pictures of whole trees and shrubs, by their place in foliageAtlasLayers(): the plants' vertex shader turns some of them left for right
inline bool cardFlips(int layer) { return layer > 4 && layer < 15 && layer != 9 && layer != 11; }

// A convex outline inside the unit square, of at most 4 + `cuts` corners, round everything in the picture (RGBA8, size x size) whose
// alpha is over `least`, with `margin` to spare (the smaller copies of a picture spread its edges). `eitherWay`: round its mirror image too
inline std::vector<CardCorner> cardOutline(const uint8_t* rgba, int size, bool eitherWay = false, int cuts = 4, uint8_t least = 12, float margin = 0.015f) {
  std::vector<CardCorner> shape{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  std::vector<CardCorner> edge;  // each row's first and last
  for (int y = 0; y < size; ++y) {
    int lo = size, hi = -1;
    for (int x = 0; x < size; ++x)
      if (rgba[4 * (size_t(y) * size_t(size) + size_t(x)) + 3] > least) { if (lo > x) lo = x; hi = x; }
    if (hi < 0) continue;
    if (eitherWay) { lo = std::min(lo, size - 1 - hi); hi = size - 1 - lo; }
    for (int d = 0; d < 2; ++d) {
      edge.push_back({float(lo) / float(size), float(y + d) / float(size)});
      edge.push_back({float(hi + 1) / float(size), float(y + d) / float(size)});
    }
  }
  if (edge.empty()) return shape;
  constexpr int kWays = 96;
  std::array<float, kWays> reach;
  auto way = [](int k) { const float a = 6.2831853f * float(k) / float(kWays); return CardCorner{std::cos(a), std::sin(a)}; };
  for (int k = 0; k < kWays; ++k) {
    const CardCorner n = way(k);
    reach[size_t(k)] = -9.f;
    for (const CardCorner& e : edge) reach[size_t(k)] = std::fmax(reach[size_t(k)], n[0] * e[0] + n[1] * e[1] + margin);
  }
  // the cut that takes most away, then the next
  for (int c = 0; c < cuts; ++c) {
    std::vector<CardCorner> best = shape;
    for (int k = 0; k < kWays; ++k) {
      const CardCorner n = way(k);
      std::vector<CardCorner> left;
      for (size_t i = 0; i < shape.size(); ++i) {
        const CardCorner &p = shape[i], &q = shape[(i + 1) % shape.size()];
        const float a = n[0] * p[0] + n[1] * p[1] - reach[size_t(k)], b = n[0] * q[0] + n[1] * q[1] - reach[size_t(k)];
        if (a <= 0.f) left.push_back(p);
        if ((a < 0.f && b > 0.f) || (a > 0.f && b < 0.f)) { const float t = a / (a - b); left.push_back({p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])}); }
      }
      if (left.size() >= 3 && cardArea(left) < cardArea(best)) best = left;
    }
    shape = best;
  }
  return shape;
}

}  // namespace race
