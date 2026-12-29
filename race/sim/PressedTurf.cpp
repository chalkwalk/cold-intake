#include "PressedTurf.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
}  // namespace

void PressedTurf::roll(V3 a, V3 b, float half, float hard) {
  const float dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy);
  if (l < 1e-4f || hard <= 0.f) return;
  const float ux = dx / l, uy = dy / l, m = half + kCell;
  const int x0 = int(std::floor((std::min(a.x, b.x) - m) / kCell)), x1 = int(std::floor((std::max(a.x, b.x) + m) / kCell));
  const int y0 = int(std::floor((std::min(a.y, b.y) - m) / kCell)), y1 = int(std::floor((std::max(a.y, b.y) + m) / kCell));
  for (int iy = y0; iy <= y1; ++iy)
    for (int ix = x0; ix <= x1; ++ix) {
      const float px = (float(ix) + 0.5f) * kCell - a.x, py = (float(iy) + 0.5f) * kCell - a.y;
      const float along = px * ux + py * uy, off = std::fabs(px * uy - py * ux);
      if (along < -0.5f * kCell || along > l + 0.5f * kCell) continue;
      // (how much of the cell the tread covers)
      const float k = std::min(hard, 1.f) * std::clamp((half - off) / kCell + 0.5f, 0.f, 1.f);
      if (k <= 0.f) continue;
      const int tx = floorDiv(ix, kTile), ty = floorDiv(iy, kTile);
      Tile& t = tiles_.try_emplace(key(tx, ty), Tile{}).first->second;
      signed char* c = &t[size_t(2 * ((iy - ty * kTile) * kTile + ix - tx * kTile))];
      const float was = std::hypot(float(c[0]), float(c[1])) / 127.f;
      // (the last wheel turns the blades its way; they stay as far down as the hardest pressed them)
      const float now = std::max(was, k) * 127.f, mix = k / std::max(k + was * 0.5f, 1e-3f);
      float wx = ux * mix + (was > 0.f ? float(c[0]) / (was * 127.f) : 0.f) * (1.f - mix), wy = uy * mix + (was > 0.f ? float(c[1]) / (was * 127.f) : 0.f) * (1.f - mix);
      const float wl = std::hypot(wx, wy);
      if (wl < 0.05f) { wx = ux; wy = uy; } else { wx /= wl; wy /= wl; }
      const signed char nx = (signed char)std::lround(wx * now), ny = (signed char)std::lround(wy * now);
      if (nx != c[0] || ny != c[1]) { c[0] = nx; c[1] = ny; changed_ = true; }
    }
}

float PressedTurf::down(float x, float y, V3* way) const {
  const int ix = int(std::floor(x / kCell)), iy = int(std::floor(y / kCell)), tx = floorDiv(ix, kTile), ty = floorDiv(iy, kTile);
  const auto it = tiles_.find(key(tx, ty));
  if (it == tiles_.end()) return 0.f;
  const signed char* c = &it->second[size_t(2 * ((iy - ty * kTile) * kTile + ix - tx * kTile))];
  const float d = std::hypot(float(c[0]), float(c[1]));
  if (way && d > 0.f) *way = {float(c[0]) / d, float(c[1]) / d, 0.f};
  return d / 127.f;
}

bool PressedTurf::window(float x, float y, std::vector<signed char>& out) {
  // (whole tiles, so that it moves only now and then)
  const int n = kWindow / kTile, tx = int(std::lround(x / (kCell * kTile))) - n / 2, ty = int(std::lround(y / (kCell * kTile))) - n / 2;
  if (!changed_ && tx == atX_ && ty == atY_) return false;
  changed_ = false; atX_ = tx; atY_ = ty;
  out.assign(size_t(2 * kWindow * kWindow), 0);
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      const auto it = tiles_.find(key(tx + i, ty + j));
      if (it == tiles_.end()) continue;
      const int ox = ((tx + i) % n + n) % n * kTile, oy = ((ty + j) % n + n) % n * kTile;
      for (int r = 0; r < kTile; ++r)
        std::copy_n(&it->second[size_t(2 * r * kTile)], 2 * kTile, &out[size_t(2 * ((oy + r) * kWindow + ox))]);
    }
  return true;
}

void PressedTurf::clear() {
  tiles_.clear();
  changed_ = true;
}

}  // namespace race
