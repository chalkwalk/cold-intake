#include <doctest/doctest.h>
#include <cmath>
#include "Countryside.h"

using namespace race;

TEST_CASE("country_round_a_circuit_has_fields_hedges_and_woods_and_none_near_the_track") {
  const Track t = Track::layout(0);
  const Terrain g(t);
  const auto plants = countryPlants(t, g);
  int kinds[3] = {};
  float nearest = 1e9f;
  for (const auto& p : plants) {
    ++kinds[p.kind];
    nearest = std::fmin(nearest, std::fabs(t.query(p.p.x, p.p.y).lateral));
    CHECK(p.p.z == doctest::Approx(g.drawn(p.p.x, p.p.y)));
  }
  MESSAGE(plants.size() << " plants: " << kinds[0] << " broad, " << kinds[1] << " firs, " << kinds[2] << " shrubs; nearest " << nearest << " m");
  CHECK(nearest > kCountryFrom - 15.f);
  CHECK(kinds[0] > 500);
  CHECK(kinds[1] > 100);
  CHECK(kinds[2] > 500);
  CHECK(plants.size() < 30000);
  // shares of the ground, and a field's id the same wherever in it one asks
  int crops[5] = {}, n = 0;
  for (float x = -4000; x < 4000; x += 37)
    for (float y = -4000; y < 4000; y += 41) {
      const Field f = fieldAt(x, y);
      ++crops[int(f.crop)]; ++n;
      CHECK(f.edge >= 0.f);
      if (f.edge > 3.f) CHECK(fieldAt(x + 2.f, y).id == f.id);
    }
  CHECK(float(crops[int(Crop::Wood)]) / n == doctest::Approx(0.45).epsilon(0.2));
  CHECK(float(crops[int(Crop::Pasture)]) / n == doctest::Approx(0.30).epsilon(0.2));
}
