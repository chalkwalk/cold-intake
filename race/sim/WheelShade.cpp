#include "WheelShade.h"
#include <algorithm>
#include <cmath>

namespace race {
WheelShade::WheelShade(float tyre, float rim, float half) : tyre_(tyre), rim_(rim), half_(half) {
  nr_ = int(2.f * tyre / kCell) + 1;
  ny_ = int(2.f * half / kCell) + 1;
  solid_.assign(size_t(nr_) * size_t(nr_) * size_t(ny_), 0);
}

void WheelShade::set(V3 p) {
  const int x = int((p.x + tyre_) / kCell), y = int((p.y + half_) / kCell), z = int((p.z + tyre_) / kCell);
  if (x >= 0 && x < nr_ && y >= 0 && y < ny_ && z >= 0 && z < nr_) solid_[(size_t(z) * size_t(nr_) + size_t(x)) * size_t(ny_) + size_t(y)] = 1;
}

bool WheelShade::at(V3 p) const {
  const int x = int((p.x + tyre_) / kCell), y = int((p.y + half_) / kCell), z = int((p.z + tyre_) / kCell);
  return x >= 0 && x < nr_ && y >= 0 && y < ny_ && z >= 0 && z < nr_ && solid_[(size_t(z) * size_t(nr_) + size_t(x)) * size_t(ny_) + size_t(y)] != 0;
}

void WheelShade::add(const std::vector<float>& v, size_t stride) {
  for (size_t i = 0; i + 2 * stride + 2 < v.size(); i += 3 * stride) {
    const V3 a{v[i], v[i + 1], v[i + 2]}, b{v[i + stride], v[i + stride + 1], v[i + stride + 2]}, c{v[i + 2 * stride], v[i + 2 * stride + 1], v[i + 2 * stride + 2]};
    const int n = std::clamp(int(std::ceil(std::max({len(b - a), len(c - a), len(c - b)}) / (0.6f * kCell))), 1, 256);
    for (int s = 0; s <= n; ++s)
      for (int t = 0; t <= n - s; ++t) set(a + (b - a) * (float(s) / float(n)) + (c - a) * (float(t) / float(n)));
  }
}

float WheelShade::open(V3 p, V3 n) const {
  constexpr int kRays = 48;
  if (len(n) < 1e-4f) return 1.f;
  n = norm(n);
  const V3 t = norm(cross(std::fabs(n.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0}, n)), b = cross(n, t);
  int out = 0;
  for (int k = 0; k < kRays; ++k) {
    const float z = std::sqrt((float(k) + 0.5f) / float(kRays)), r = std::sqrt(1.f - z * z), phi = float(k) * 2.39996323f;
    const V3 d = t * (r * std::cos(phi)) + b * (r * std::sin(phi)) + n * z;
    // (clear of its own surface's cells first)
    for (V3 q = p + n * (1.8f * kCell) + d * kCell;; q = q + d * kCell) {
      if (q.y > half_) { ++out; break; }
      if (q.y < -half_ || q.x * q.x + q.z * q.z > rim_ * rim_ || at(q)) break;
    }
  }
  return float(out) / float(kRays);
}
}  // namespace race
