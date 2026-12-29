// A stage's trees are what stops a car that leaves the road: each is struck where it is drawn, and
// the barrier behind them is out of reach (Track::treeLine, Scenery.cpp forestTrees).
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "Scenery.h"
#include "Terrain.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include "es/PresetIO.h"
#include <fstream>
#include <sstream>

using namespace race;

namespace {
es::CarConfig config() {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i4_na.json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}
struct Rig {
  es::CarConfig cfg = config();
  RaceCar car;
  explicit Rig(const Track& t) : car(raceSpecFor("i4_na"), cfg.engine, cfg.car, t, cfg.turbo) {}
};
}  // namespace

TEST_CASE("a_tree_stops_a_car_where_it_stands_and_dents_it") {
  // a lone trunk on open ground, struck square, off centre and by a corner
  for (float off : {0.f, 0.6f, 0.95f}) {
    CAPTURE(off);
    Track t = Track::flat(SurfaceType::Grass);
    t.setObstacles({{20.f, off, 0.2f, 1.f}});
    Rig r(t);
    r.car.reset({0.f, 0.f, 0.f}, 0.f);
    r.car.setVelocity({14.f, 0.f, 0.f});
    float deepest = 0.f;
    const float nose = 0.5f * r.car.spec().boxSize.x;
    for (int i = 0; i < 4000; ++i) {
      r.car.step({}, 0.001f);
      if (std::fabs(off) < 0.7f) deepest = std::max(deepest, r.car.pos().x + nose - (20.f - 0.2f));
    }
    MESSAGE("off centre " << off << " m: " << deepest << " m deep, then " << len(r.car.vel()) << " m/s, damage " << r.car.damage().severity());
    CHECK(r.car.damage().severity() > 0.f);
    if (off < 0.7f) {
      CHECK(deepest > 0.2f);
      CHECK(deepest < 0.9f);               // (Campbell: 0.67 m at 14 m/s)
      CHECK(r.car.pos().x < 20.f - nose + 0.9f);  // it did not go through
    }
  }
}

TEST_CASE("nobody_reaches_the_barrier_behind_the_trees") {
  Track t = Track::layout(4);
  t.setObstacles(obstaclesFor(4));
  Rig r(t);
  const float L = t.length();
  int stopped = 0, n = 0;
  float furthest = 0.f, sunk = 0.f;
  for (float s = 60.f; s < L; s += 307.f)
    for (float side : {-1.f, 1.f})
      for (float aim : {1.1f, 0.5f}) {  // nearly straight at the wood, and a shallow slide off
        const float h = t.heading(s);
        const V3 c = t.centre(s);
        r.car.reset(c, h + side * aim);
        r.car.setVelocity(V3{std::cos(h + side * aim), std::sin(h + side * aim), 0.f} * 22.f);
        RaceInput in;
        in.throttle = 1.f;
        in.gear = 2;
        for (int i = 0; i < 4000; ++i) {
          r.car.step(in, 0.001f);
          const TrackHit q = t.query(r.car.pos().x, r.car.pos().y);
          furthest = std::max(furthest, std::fabs(q.lateral));
          sunk = std::max(sunk, q.height - r.car.pos().z);
        }
        ++n;
        stopped += len(r.car.vel()) < 3.f;
      }
  MESSAGE(n << " cars driven off at 22 m/s, foot down: " << stopped << " held within 4 s; the furthest got " << furthest << " m from the road's middle (barrier " << t.barrier() << ")");
  CHECK(furthest < t.barrier() - 1.f);
  CHECK(sunk < 0.3f);
  CHECK(stopped > n / 2);
}

TEST_CASE("the_trees_struck_are_the_trees_drawn") {
  const Track t = Track::layout(4);
  const Terrain g(t);
  const auto& obs = obstaclesFor(4);
  int trees = 0, met = 0;
  for (const ForestTree& f : forestTrees(t, g)) {
    if (f.trunk() <= 0.f || std::fabs(t.query(f.p.x, f.p.y).lateral) > t.barrier()) continue;
    ++trees;
    for (const Obstacle& o : obs)
      if (o.x == f.p.x && o.y == f.p.y && o.r == f.trunk()) { ++met; break; }
    if (trees >= 2000) break;
  }
  CHECK(trees == 2000);
  CHECK(met == trees);
}

TEST_CASE("the_ground_among_the_trees_has_no_steps") {
  const Track t = Track::layout(4);
  float worst = 0.f, at = 0.f;
  for (float s = 10.f; s < t.length(); s += 31.f)
    for (float side : {-1.f, 1.f}) {
      const V3 c = t.centre(s);
      const float h = t.heading(s);
      float was = t.query(c.x, c.y).height;
      for (float l = 0.1f; l < 26.f; l += 0.1f) {
        const TrackHit q = t.query(c.x - std::sin(h) * side * l, c.y + std::cos(h) * side * l);
        if (std::fabs(std::fabs(q.lateral) - l) > 0.5f) break;  // (another stretch is nearer)
        if (std::fabs(q.height - was) > worst) { worst = std::fabs(q.height - was); at = s; }
        was = q.height;
      }
    }
  MESSAGE("steepest: " << worst * 10.f << " m a metre, at s " << at);
  CHECK(worst < 0.13f);
}
