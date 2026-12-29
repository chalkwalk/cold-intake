// The dust plumes behind the cars (race/sim/DustPlume).
#include "DustPlume.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>

using namespace race;

namespace {
// a car driving along +x for `s` seconds; its tail ends at x = v s
DustPlume drive(float v, float s, SurfaceType on = SurfaceType::Dirt, float wet = 0.f, float mass = 1300.f, float dt = 1.f / 60.f) {
  DustPlume d;
  const int n = int(std::lround(s / dt));
  for (int i = 1; i <= n; ++i) {
    d.raise(0, {v * dt * float(i), 0, 0}, {1, 0, 0}, {v, 0, 0}, 1.8f, 1.4f, mass, DustPlume::loose(on, wet), dt);
    d.step(dt);
  }
  return d;
}
float mean(const DustPlume& d) {
  float t = 0;
  for (const DustPuff& q : d.puffs()) t += q.thick;
  return t / float(d.puffs().size());
}
}  // namespace

TEST_CASE("dust_rises_from_a_dry_loose_road_only") {
  CHECK(drive(25.f, 2.f).puffs().size() > 40);
  CHECK(drive(25.f, 2.f, SurfaceType::Tarmac).puffs().empty());
  CHECK(drive(25.f, 2.f, SurfaceType::Dirt, 0.6f).puffs().empty());
}

TEST_CASE("a_faster_or_heavier_car_raises_thicker_dust_in_proportion") {
  CHECK(mean(drive(24.f, 3.f)) == doctest::Approx(2.f * mean(drive(12.f, 6.f))).epsilon(0.08));
  CHECK(mean(drive(12.f, 6.f, SurfaceType::Dirt, 0.f, 2600.f)) == doctest::Approx(2.f * mean(drive(12.f, 6.f))).epsilon(0.08));
}

TEST_CASE("a_plume_hangs_behind_the_car_wide_and_tall") {
  const DustPlume d = drive(25.f, 8.f);
  float back = 1e9f, front = -1e9f, wide = 0.f, tall = 0.f;
  for (const DustPuff& q : d.puffs()) {
    if (DustPlume::alpha(q) < 0.02f) continue;
    back = std::min(back, q.p.x); front = std::max(front, q.p.x);
    wide = std::max(wide, std::fabs(q.p.y) + 0.5f * q.size); tall = std::max(tall, q.p.z + 0.5f * q.size);
  }
  CHECK(front < 200.f + 1.f);        // none ahead of the car's tail
  CHECK(front - back > 60.f);
  CHECK(wide > 1.8f);
  CHECK(tall > 1.4f);
  CHECK(tall < 8.f);
}

TEST_CASE("the_plume_is_the_same_whatever_the_frame_rate_and_goes_in_the_end") {
  const float a = float(drive(25.f, 3.f, SurfaceType::Dirt, 0.f, 1300.f, 1.f / 30.f).puffs().size());
  const float b = float(drive(25.f, 3.f, SurfaceType::Dirt, 0.f, 1300.f, 1.f / 120.f).puffs().size());
  CHECK(a == doctest::Approx(b).epsilon(0.03));
  DustPlume d = drive(25.f, 3.f);
  for (int i = 0; i < 600; ++i) d.step(1.f / 60.f);
  CHECK(d.puffs().empty());
}

TEST_CASE("a_burst_radiator_steams_hard_at_first_and_then_less_and_stops") {
  DustPlume d;
  auto run = [&](float from, float to) {
    float thick = 0.f;
    size_t most = 0;
    for (float t = from; t < to; t += 1.f / 60.f) {
      d.steam(0, {0, 0, 0.9f}, {0, 0, 0}, 0.f, t, 1.f / 60.f);
      d.step(1.f / 60.f);
      thick = 0.f;
      for (const DustPuff& q : d.puffs()) { CHECK(q.steam); thick += DustPlume::alpha(q); }
      most = std::max(most, d.puffs().size());
    }
    CHECK(most < 120);
    return thick;
  };
  const float atFirst = run(0.f, 1.5f), later = run(1.5f, 30.f), last = run(30.f, 80.f), after = run(80.f, 100.f);
  CHECK(atFirst > 1.5f * later);
  CHECK(later > 2.f * last);
  CHECK(last > 0.f);
  CHECK(after == 0.f);
}

TEST_CASE("oil_smoke_comes_after_a_while_rises_and_goes") {
  CHECK(DustPlume::oiling(1.f) == 0.f);
  CHECK(DustPlume::oiling(12.f) > 10.f);
  CHECK(DustPlume::oiling(120.f) < 0.3f * DustPlume::oiling(12.f));
  CHECK(DustPlume::oiling(200.f) == 0.f);
  DustPlume d;
  size_t most = 0;
  float top = 0.f;
  for (float t = 0.f; t < 20.f; t += 1.f / 60.f) {
    d.oil(0, {0, 0, 0.9f}, {0, 0, 0}, 0.f, t, 1.f / 60.f);
    d.step(1.f / 60.f);
    most = std::max(most, d.puffs().size());
    for (const DustPuff& q : d.puffs()) { CHECK(q.oil); top = std::max(top, q.p.z); }
  }
  CHECK(most > 20);
  CHECK(most < 120);
  CHECK(top > 4.f);
}
