#include "Standing.h"
#include <algorithm>
#include <cmath>

namespace race {

Standing::Standing(int n_, float x, float y, float side, const std::function<float(float, float)>& ground, V3 g)
    : n(n_), x0(x), y0(y), cell(side / float(n_)), rgbz(size_t(n_) * size_t(n_) * 4) {
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      float* t = &rgbz[(size_t(j) * size_t(n) + size_t(i)) * 4];
      t[0] = g.x; t[1] = g.y; t[2] = g.z;
      t[3] = ground(x0 + (float(i) + 0.5f) * cell, y0 + (float(j) + 0.5f) * cell);
    }
}

void Standing::raise(int i, int j, float z, V3 c) {
  if (i < 0 || j < 0 || i >= n || j >= n) return;
  float* t = &rgbz[(size_t(j) * size_t(n) + size_t(i)) * 4];
  if (z <= t[3]) return;
  t[0] = c.x; t[1] = c.y; t[2] = c.z; t[3] = z;
}

void Standing::crown(V3 p, float r, float h, V3 c) {
  const int i0 = int(std::floor((p.x - r - x0) / cell)), i1 = int(std::floor((p.x + r - x0) / cell));
  const int j0 = int(std::floor((p.y - r - y0) / cell)), j1 = int(std::floor((p.y + r - y0) / cell));
  for (int j = j0; j <= j1; ++j)
    for (int i = i0; i <= i1; ++i) {
      const float dx = x0 + (float(i) + 0.5f) * cell - p.x, dy = y0 + (float(j) + 0.5f) * cell - p.y, q = (dx * dx + dy * dy) / (r * r);
      if (q < 1.f) raise(i, j, p.z + h * (1.f - q / 3.f), c);
    }
  raise(int(std::floor((p.x - x0) / cell)), int(std::floor((p.y - y0) / cell)), p.z + h, c);
}

void Standing::mesh(const std::vector<float>& v) {
  for (size_t k = 0; k + 36 <= v.size(); k += 36) {
    const V3 a{v[k], v[k + 1], v[k + 2]}, b{v[k + 12], v[k + 13], v[k + 14]}, c{v[k + 24], v[k + 25], v[k + 26]};
    const V3 col{v[k + 6], v[k + 7], v[k + 8]};
    const float longest = std::max({std::hypot(b.x - a.x, b.y - a.y), std::hypot(c.x - a.x, c.y - a.y), std::hypot(c.x - b.x, c.y - b.y)});
    const int m = std::clamp(int(std::ceil(1.5f * longest / cell)), 1, 200);
    for (int i = 0; i <= m; ++i)
      for (int j = 0; i + j <= m; ++j) {
        const float u = float(i) / float(m), w = float(j) / float(m);
        const V3 p = a * (1.f - u - w) + b * u + c * w;
        raise(int(std::floor((p.x - x0) / cell)), int(std::floor((p.y - y0) / cell)), p.z, col);
      }
  }
}

std::vector<float> Standing::halved(const std::vector<float>& m, int n) {
  const int h = n / 2;
  std::vector<float> out(size_t(h) * size_t(h) * 4);
  for (int j = 0; j < h; ++j)
    for (int i = 0; i < h; ++i) {
      const float* best = nullptr;
      for (int k = 0; k < 4; ++k) {
        const float* t = &m[(size_t(2 * j + k / 2) * size_t(n) + size_t(2 * i + k % 2)) * 4];
        if (!best || t[3] > best[3]) best = t;
      }
      std::copy(best, best + 4, &out[(size_t(j) * size_t(h) + size_t(i)) * 4]);
    }
  return out;
}

float Standing::top(float x, float y) const {
  const int i = std::clamp(int(std::floor((x - x0) / cell)), 0, n - 1), j = std::clamp(int(std::floor((y - y0) / cell)), 0, n - 1);
  return rgbz[(size_t(j) * size_t(n) + size_t(i)) * 4 + 3];
}

float Standing::meets(V3 p, float dx, float dy, float slope, float far) const {
  for (float t = cell; t < far; t += 0.5f * cell)
    if (top(p.x + dx * t, p.y + dy * t) > p.z + slope * t) return t;
  return -1.f;
}

}  // namespace race
