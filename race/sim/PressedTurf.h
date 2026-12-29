#pragma once
// Grass rolled flat by wheels: how far, and which way it lies, in cells of an eighth of a metre, kept only where a wheel
// has been. The renderer lays its blades over by a square window of it round the eye. No GL here.
#include <array>
#include <unordered_map>
#include <vector>
#include "vehicle/Math.h"

namespace race {

class PressedTurf {
 public:
  static constexpr float kCell = 0.125f;
  static constexpr int kWindow = 256;  // cells a side: 32 m
  // a wheel gone from a to b over grass, its tread so far to each side, pressing so hard (0..1); grass once down stays down
  void roll(V3 a, V3 b, float half, float hard);
  // how far down it lies there (0..1), and which way
  float down(float x, float y, V3* way = nullptr) const;
  // the window round (x, y), two signed bytes a cell (the way it lies, as long as it is down), each cell at its own
  // place modulo the window; false if nothing changed since the last call for the same square
  bool window(float x, float y, std::vector<signed char>& out);
  void clear();
  bool empty() const { return tiles_.empty(); }

 private:
  static constexpr int kTile = 32;  // cells a side
  using Tile = std::array<signed char, 2 * kTile * kTile>;
  static long long key(int tx, int ty) { return (long long)tx * (1LL << 32) ^ (ty & 0xffffffffLL); }
  std::unordered_map<long long, Tile> tiles_;
  bool changed_ = true;
  int atX_ = 1 << 30, atY_ = 1 << 30;
};

}  // namespace race
