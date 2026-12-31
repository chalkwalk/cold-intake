#include "CoarseMesh.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace race;

namespace {
constexpr size_t kStride = 9;  // place, normal, colour
struct Sheet { std::vector<float> corners; std::vector<unsigned> index; };
// a square metre in steps of 5 mm, at height z, facing up or down; its half past x = 0.5 of another colour
void sheet(Sheet& s, float z, float up) {
  constexpr int n = 200;
  const unsigned base = unsigned(s.corners.size() / kStride);
  for (int y = 0; y <= n; ++y)
    for (int x = 0; x <= n; ++x)
      s.corners.insert(s.corners.end(), {float(x) / n, float(y) / n, z, 0.f, 0.f, up, x > n / 2 ? 1.f : 0.f, 0.f, 0.f});
  for (unsigned y = 0; y < n; ++y)
    for (unsigned x = 0; x < n; ++x) {
      const unsigned a = base + y * (n + 1) + x, b = a + 1, c = a + n + 1, d = c + 1;
      s.index.insert(s.index.end(), {a, b, d, a, d, c});
    }
}
double area(const CoarseMesh& m, float up) {  // of what faces that way
  double sum = 0.;
  for (size_t i = 0; i + 2 < m.index.size(); i += 3) {
    const float *a = &m.corners[m.index[i] * kStride], *b = &m.corners[m.index[i + 1] * kStride], *c = &m.corners[m.index[i + 2] * kStride];
    if (a[5] * up > 0.f) sum += 0.5 * std::fabs(double(b[0] - a[0]) * double(c[1] - a[1]) - double(b[1] - a[1]) * double(c[0] - a[0]));
  }
  return sum;
}
}  // namespace

TEST_CASE("coarse mesh: a sheet keeps its extent with far fewer triangles, and no corner moves further than the grain") {
  Sheet s;
  sheet(s, 0.f, 1.f);
  for (float cell : {0.012f, 0.03f}) {
    CAPTURE(cell);
    const CoarseMesh m = coarseMesh(s.corners, kStride, s.index, cell);
    CHECK(m.index.size() * 3 < s.index.size());
    CHECK(m.index.size() % 3 == 0);
    CHECK(m.from.size() * kStride == m.corners.size());
    CHECK(area(m, 1.f) == doctest::Approx(1.).epsilon(0.08));  // (its rim goes to the first corner in each cube)
    bool within = true, known = true;
    for (size_t i = 0; i < m.from.size(); ++i) {
      const float *c = &m.corners[i * kStride], *o = &s.corners[m.from[i] * kStride];
      for (int k = 0; k < 3; ++k) within = within && std::fabs(c[k] - o[k]) <= cell;
      within = within && c[6] == o[6];  // its own colour, unmixed
    }
    for (unsigned i : m.index) known = known && i < m.from.size();
    CHECK(within);
    CHECK(known);
  }
}

TEST_CASE("coarse mesh: the two faces of a thin panel stay two") {
  Sheet s;
  sheet(s, 0.001f, 1.f);
  sheet(s, 0.003f, -1.f);
  const CoarseMesh m = coarseMesh(s.corners, kStride, s.index, 0.012f);
  CHECK(area(m, 1.f) == doctest::Approx(1.).epsilon(0.05));
  CHECK(area(m, -1.f) == doctest::Approx(1.).epsilon(0.05));
}

TEST_CASE("coarse mesh: nothing in, nothing out") {
  const CoarseMesh m = coarseMesh({}, kStride, {}, 0.01f);
  CHECK(m.index.empty());
  CHECK(m.corners.empty());
}
