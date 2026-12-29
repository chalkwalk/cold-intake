#include <doctest/doctest.h>
#include "Standing.h"

using namespace race;

TEST_CASE("standing_trees_and_walls_are_met_at_their_height_and_place") {
  Standing s(256, -128, -128, 256, [](float, float) { return 2.f; }, {0.1f, 0.1f, 0.1f});
  s.crown({50, 0, 2}, 4, 12, {0, 1, 0});
  // a wall 6 m high across y = 40, x -20..20 (two triangles)
  auto corner = [](float x, float z) { return std::vector<float>{x, 40, z, 0, 0, 1, 1, 0, 0, 0, 0, 0}; };
  std::vector<float> v;
  for (auto [x, z] : {std::pair{-20.f, 2.f}, {20.f, 2.f}, {20.f, 8.f}, {-20.f, 2.f}, {20.f, 8.f}, {-20.f, 8.f}}) { const auto c = corner(x, z); v.insert(v.end(), c.begin(), c.end()); }
  s.mesh(v);
  CHECK(s.top(50, 0) == doctest::Approx(14));
  CHECK(s.top(0, 40) == doctest::Approx(8).epsilon(0.1));
  CHECK(s.top(0, 0) == 2.f);
  const V3 p{0, 0, 2.01f};
  CHECK(s.meets(p, 1, 0, 0.1f, 100) == doctest::Approx(46.5).epsilon(0.04));  // the near side of the crown
  CHECK(s.meets(p, 1, 0, 0.4f, 100) < 0.f);                                    // over it: 12 m at 50 is 0.24
  CHECK(s.meets(p, 0, 1, 0.1f, 100) == doctest::Approx(40).epsilon(0.04));
  CHECK(s.meets(p, -1, 0, 0.05f, 100) < 0.f);
  const auto half = Standing::halved(s.rgbz, 256);
  float most = 0;
  for (size_t i = 3; i < half.size(); i += 4) most = std::max(most, half[i]);
  CHECK(half.size() == 128 * 128 * 4);
  CHECK(most == doctest::Approx(14));
}
