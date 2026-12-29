#include <doctest/doctest.h>
#include "../race/sim/Strewn.h"
#include <cmath>

using namespace race;

TEST_CASE("a_wheel_out_of_the_gravel_drops_stones_which_the_next_flings_on") {
  Strewn s;
  Debris d;
  float dirt = 1.f;
  for (float x = 0.f; x < 80.f; x += 0.5f) {
    s.shed({x, 0.f, 0.f}, {1, 0, 0}, dirt, true, 0.5f);
    dirt = std::max(0.f, dirt - 0.5f / 60.f);
  }
  const size_t n = s.all().size();
  CHECK(n > 30);
  CHECK(n < 80);
  size_t first = 0;
  for (const auto& p : s.all()) { CHECK(p.kind == DebrisKind::Stone); CHECK(std::fabs(p.p.y) < 0.3f); first += p.p.x < 20.f; }
  CHECK(first > n / 2);  // most in the first metres
  // the next car's wheel, on the same line
  for (float x = 0.f; x < 80.f; x += 0.5f) s.roll({x, 0.f, 0.f}, {1, 0, 0}, {30, 0, 0}, 0.11f, d);
  CHECK(s.all().size() < n);
  CHECK(d.count() == int(n - s.all().size()));
  // they come down, and those on sealed ground are taken up to lie there again
  int kept = 0;
  for (int i = 0; i < 240; ++i) d.step(1.f / 60.f, [](float, float) { return 0.f; }, nullptr, [&](const DebrisParticle& q) { s.lay({q.p, q.size, q.seed, q.kind}); ++kept; return true; });
  CHECK(kept > 0);
  CHECK(d.count() == 0);
  CHECK(s.all().size() == n);
}

TEST_CASE("the_oldest_stones_go_when_there_is_no_room") {
  Strewn s;
  for (int i = 0; i < Strewn::kCapacity + 50; ++i) s.lay({{float(i), 0, 0}, 0.02f, 0.5f, DebrisKind::Stone});
  CHECK(int(s.all().size()) == Strewn::kCapacity);
  CHECK(s.all()[0].p.x == doctest::Approx(float(Strewn::kCapacity)));
}
