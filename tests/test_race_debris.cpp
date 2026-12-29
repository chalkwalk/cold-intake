#include <doctest/doctest.h>
#include "Debris.h"

using namespace race;

namespace {
const auto flat = [](float, float) { return 0.f; };
// a tyre rolling at 20 m/s along +x, sliding 3 m/s, for a second
Debris run(SurfaceType s, float slip = 3.f) {
  Debris d;
  for (int i = 0; i < 60; ++i) {
    d.emit(s, {0, 0, 0}, {1, 0, 0}, {20, 0, 0}, slip, 1.f, 1.f / 60.f);
    d.step(1.f / 60.f, flat);
  }
  return d;
}
}  // namespace

TEST_CASE("debris_only_off_the_tarmac") {
  CHECK(run(SurfaceType::Tarmac).count() == 0);
  CHECK(run(SurfaceType::Kerb).count() == 0);
  CHECK(run(SurfaceType::Grass).count() > 20);
  CHECK(run(SurfaceType::Gravel).count() > 20);
}

TEST_CASE("debris_more_when_the_tyre_slides") {
  CHECK(run(SurfaceType::Grass, 6.f).count() > 2 * run(SurfaceType::Grass, 0.f).count());
}

TEST_CASE("debris_falls_and_comes_to_rest_then_goes") {
  Debris d = run(SurfaceType::Grass);
  for (int i = 0; i < 120; ++i) d.step(1.f / 60.f, flat);  // two seconds on
  int resting = 0;
  for (const auto& q : d.particles()) {
    CHECK(q.p.z >= 0.f);
    if (q.resting) ++resting;
  }
  CHECK(resting > 0);
  for (int i = 0; i < 300; ++i) d.step(1.f / 60.f, flat);  // every life is under 3 s
  CHECK(d.count() == 0);
}

TEST_CASE("debris_pool_is_bounded") {
  Debris d;
  for (int i = 0; i < 600; ++i) d.emit(SurfaceType::Gravel, {0, 0, 0}, {1, 0, 0}, {40, 0, 0}, 20.f, 1.5f, 1.f / 60.f);
  CHECK(d.count() == Debris::kCapacity);
}

TEST_CASE("debris_never_flies_through_the_car") {
  // a front tyre tearing at the grass, the car over it at 25 m/s; and the same with no body in the way
  int inside[2] = {0, 0}, seen = 0;
  for (int solid = 0; solid < 2; ++solid) {
    Debris d;
    CarHull car{{0, 0, 0.5f}, M3{}, {-2.2f, -0.9f, -0.35f}, {2.2f, 0.9f, 0.9f}};
    for (int i = 0; i < 120; ++i) {
      car.pos.x += 25.f / 60.f;
      d.emit(SurfaceType::Grass, {car.pos.x + 1.3f, 0.75f, 0.f}, {1, 0, 0}, {25, 0, 0}, 8.f, 1.f, 1.f / 60.f);
      d.step(1.f / 60.f, flat, solid ? &car : nullptr);
      for (const auto& q : d.particles()) {
        if (q.resting) continue;
        const V3 b = q.p - car.pos;
        ++seen;
        inside[solid] += b.x > car.lo.x + 0.01f && b.x < car.hi.x - 0.01f && b.y > car.lo.y + 0.01f && b.y < car.hi.y - 0.01f && b.z > car.lo.z + 0.01f && b.z < car.hi.z - 0.01f;
      }
    }
  }
  CHECK(seen > 1000);
  CHECK(inside[0] > 100);
  CHECK(inside[1] == 0);
}
