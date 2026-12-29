#pragma once
// Light from the sky for matte surfaces: the sky cube map projected onto
// order-2 spherical harmonics (9 coefficients per colour), from which the
// irradiance in any direction follows (Ramamoorthi & Hanrahan 2001, "An
// efficient representation for irradiance environment maps"). No GL here.
#include "vehicle/Math.h"

namespace race {

// the direction through a cube map texel: face in GL order (+x, -x, +y, -y,
// +z, -z), u and v the face's s and t mapped to -1..1 (GL spec, cube map table)
inline V3 cubeDir(int face, float u, float v) {
  switch (face) {
    case 0: return norm(V3{1, -v, -u});
    case 1: return norm(V3{-1, -v, u});
    case 2: return norm(V3{u, 1, v});
    case 3: return norm(V3{u, -1, -v});
    case 4: return norm(V3{u, -v, 1});
    default: return norm(V3{-u, -v, -1});
  }
}
// solid angle of a texel at (u, v) on an n x n face
inline float cubeTexelSolidAngle(float u, float v, int n) {
  const float r2 = 1.f + u * u + v * v;
  return (4.f / float(n * n)) / (r2 * std::sqrt(r2));
}

struct SH9 {
  V3 c[9] = {};
  static void basis(V3 d, float* y) {
    y[0] = 0.282095f;
    y[1] = 0.488603f * d.y; y[2] = 0.488603f * d.z; y[3] = 0.488603f * d.x;
    y[4] = 1.092548f * d.x * d.y; y[5] = 1.092548f * d.y * d.z;
    y[6] = 0.315392f * (3.f * d.z * d.z - 1.f);
    y[7] = 1.092548f * d.x * d.z; y[8] = 0.546274f * (d.x * d.x - d.y * d.y);
  }
  // add radiance L arriving from direction d over solid angle w
  void add(V3 d, V3 L, float w) {
    float y[9];
    basis(d, y);
    for (int i = 0; i < 9; ++i) c[i] += L * (y[i] * w);
  }
  // coefficients scaled so that sum(k[i] * Y_i(n)) is irradiance / pi: the
  // radiance of a white matte surface facing n (what the shader evaluates)
  void ambientCoeffs(V3* k) const {
    const float a[9] = {1.f, 2.f / 3.f, 2.f / 3.f, 2.f / 3.f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f};
    for (int i = 0; i < 9; ++i) k[i] = c[i] * a[i];
  }
  V3 ambient(V3 n) const {
    V3 k[9];
    ambientCoeffs(k);
    float y[9];
    basis(n, y);
    V3 e{0, 0, 0};
    for (int i = 0; i < 9; ++i) e += k[i] * y[i];
    return e;
  }
};

}  // namespace race
