#pragma once
// Small meshes made in code to fit a car's model (LampPod, SkidPlate): where its bodywork is, and triangles in CarModel.h's layout.
#include "CarModel.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace race {

// the height of the bodywork over a point (-1: none there)
struct Skin {
  std::vector<const float*> tris;  // (into the car's own parts, which must outlive this)
  Skin(std::map<std::string, CarPart>&&, float) = delete;
  explicit Skin(const std::map<std::string, CarPart>& car, float fromX) {
    static const std::set<std::string> no = {"glass", "lamp_glass", "tyre", "rim", "tyre_rear", "rim_rear", "disc", "caliper", "upright",
                                             "arm_lower", "arm_upper", "spring", "damper", "wheel_steer", "axle_front", "axle_rear", "leaf", "needle"};
    for (const auto& [name, part] : car) {
      if (no.count(name)) continue;
      const auto& v = part.verts;
      for (size_t i = 0; i + 35 < v.size(); i += 36)
        if (std::max({v[i], v[i + 12], v[i + 24]}) > fromX) tris.push_back(&v[i]);
    }
  }
  // the highest over it, and the lowest (1e9: none there)
  float top(float x, float y) const { return over(x, y, -1.f, [](float a, float b) { return std::max(a, b); }); }
  float low(float x, float y) const { return over(x, y, 1e9f, [](float a, float b) { return std::min(a, b); }); }
  template <class F> float over(float x, float y, float z, F&& pick) const {
    for (const float* t : tris) {
      const float x0 = t[0], y0 = t[1], x1 = t[12], y1 = t[13], x2 = t[24], y2 = t[25];
      const float d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
      if (std::fabs(d) < 1e-9f) continue;
      const float a = ((y1 - y2) * (x - x2) + (x2 - x1) * (y - y2)) / d, b = ((y2 - y0) * (x - x2) + (x0 - x2) * (y - y2)) / d;
      if (a < 0.f || b < 0.f || a + b > 1.f) continue;
      z = pick(z, a * t[2] + b * t[14] + (1.f - a - b) * t[26]);
    }
    return z;
  }
};

struct Look { V3 colour; float metal, rough; CarMaterial kind; };

inline void corner(CarPart& p, V3 q, V3 n, const Look& l) {
  for (float f : {q.x, q.y, q.z, n.x, n.y, n.z, l.colour.x, l.colour.y, l.colour.z, l.metal, l.rough, float(l.kind)}) p.verts.push_back(f);
  p.minX = std::min(p.minX, q.x); p.maxX = std::max(p.maxX, q.x);
  p.minY = std::min(p.minY, q.y); p.maxY = std::max(p.maxY, q.y);
  p.minZ = std::min(p.minZ, q.z); p.maxZ = std::max(p.maxZ, q.z);
}
// a triangle seen from the side its normals point to
inline void tri(CarPart& p, const V3 (&q)[3], const V3 (&n)[3], const Look& l) {
  const bool ok = dot(cross(q[1] - q[0], q[2] - q[0]), n[0] + n[1] + n[2]) >= 0.f;
  for (int k : {0, ok ? 1 : 2, ok ? 2 : 1}) corner(p, q[k], n[k], l);
}
inline void box(CarPart& p, V3 lo, V3 hi, const Look& l) {
  const float a[2][3] = {{lo.x, lo.y, lo.z}, {hi.x, hi.y, hi.z}};
  for (int ax = 0; ax < 3; ++ax)
    for (int s = 0; s < 2; ++s) {
      const int u = (ax + 1) % 3, w = (ax + 2) % 3;
      auto at = [&](int i, int j) { float c[3]; c[ax] = a[s][ax]; c[u] = a[i][u]; c[w] = a[j][w]; return V3{c[0], c[1], c[2]}; };
      float m[3] = {0, 0, 0};
      m[ax] = s ? 1.f : -1.f;
      const V3 n{m[0], m[1], m[2]};
      tri(p, {at(0, 0), at(1, 0), at(1, 1)}, {n, n, n}, l);
      tri(p, {at(0, 0), at(1, 1), at(0, 1)}, {n, n, n}, l);
    }
}

}  // namespace race
