#include <doctest/doctest.h>
#include "EnvLight.h"
#include <cmath>
#include <initializer_list>

using namespace race;

namespace {
// integrate an environment over a cube map's directions, as the renderer does
template <class F>
SH9 project(F radiance, int n = 32) {
  SH9 sh;
  for (int f = 0; f < 6; ++f)
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) {
        const float u = (i + 0.5f) / n * 2.f - 1.f, v = (j + 0.5f) / n * 2.f - 1.f;
        const V3 d = cubeDir(f, u, v);
        sh.add(d, radiance(d), cubeTexelSolidAngle(u, v, n));
      }
  return sh;
}
}  // namespace

TEST_CASE("sky_light_of_a_uniform_sky_is_its_radiance") {
  const SH9 sh = project([](V3) { return V3{1.f, 0.5f, 0.25f}; });
  for (V3 n : {V3{0, 0, 1}, V3{0, 0, -1}, V3{1, 0, 0}, norm(V3{1, -2, 0.5f})}) {
    const V3 e = sh.ambient(n);  // irradiance / pi: the radiance of a matte white surface
    CHECK(e.x == doctest::Approx(1.f).epsilon(0.01));
    CHECK(e.y == doctest::Approx(0.5f).epsilon(0.01));
    CHECK(e.z == doctest::Approx(0.25f).epsilon(0.01));
  }
  // solid angles cover the sphere
  float total = 0;
  for (int j = 0; j < 32; ++j)
    for (int i = 0; i < 32; ++i) total += cubeTexelSolidAngle((i + 0.5f) / 16.f - 1.f, (j + 0.5f) / 16.f - 1.f, 32);
  CHECK(6.f * total == doctest::Approx(4.f * 3.14159265f).epsilon(0.002));
}

TEST_CASE("sky_light_from_above_lights_upward_faces") {
  const SH9 sh = project([](V3 d) { return d.z > 0.f ? V3{1, 1, 1} : V3{0, 0, 0}; });
  // exact: up 1, sideways 0.5, down 0; order-2 SH is within ~10% of that
  CHECK(sh.ambient({0, 0, 1}).x == doctest::Approx(1.f).epsilon(0.1));
  CHECK(sh.ambient({1, 0, 0}).x == doctest::Approx(0.5f).epsilon(0.05));
  CHECK(std::fabs(sh.ambient({0, 0, -1}).x) < 0.1f);
}

TEST_CASE("cube_directions_follow_the_gl_face_order") {
  // face centres: +x, -x, +y, -y, +z, -z
  const V3 want[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  for (int f = 0; f < 6; ++f) {
    const V3 d = cubeDir(f, 0, 0);
    CHECK(dot(d, want[f]) == doctest::Approx(1.f));
  }
  // +x face: s grows toward -z, t toward -y (the GL spec's table)
  CHECK(cubeDir(0, 1, 0).z < 0.f);
  CHECK(cubeDir(0, 0, 1).y < 0.f);
}
