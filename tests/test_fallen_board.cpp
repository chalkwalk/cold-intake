#include <doctest/doctest.h>
#include "FallenBoard.h"

using namespace race;

TEST_CASE("a_struck_board_lands_flat_ahead_of_where_it_stood") {
  const V3 face{1, 0, 0}, top{0.04f, 0.6f, 2.5f}, foot{0, 0, 0}, front{-1, 0, 0};
  for (float dir : {1.f, -1.f})
    for (float drop : {0.f, -0.5f, 0.2f}) {
      FallenBoard b;
      b.index = 0; b.along = {dir, 0, 0}; b.speed = 20.f; b.drop = drop;
      CHECK(len(b.move(top, face) - top) < 0.05f);  // where it stood, to begin with
      float last = 0, lowest = 1e9f;
      for (int i = 0; i < 400; ++i) {
        b.age = 0.005f * float(i);
        const V3 f = b.move(foot, face), t = b.move(top, face);
        CHECK(std::fabs(len(t - f) - len(top)) < 1e-3f);  // all in one piece
        CHECK(std::fabs(f.x) >= last - 1e-4f);
        CHECK(std::fabs(f.x) - last < 0.1f);              // no jumps
        last = std::fabs(f.x);
        lowest = std::min(lowest, std::min(f.z, t.z));
      }
      CHECK(b.still());
      CHECK(b.slides() == 0.f);
      CHECK(b.slaps() > 3.f); CHECK(b.slaps() < 12.f);
      { FallenBoard m = b; m.age = 0.5f * b.flight(); CHECK(m.slides() == 0.f); m.age = b.flight() + 0.01f; CHECK(m.slides() > 0.9f * b.leaves()); }
      const V3 f = b.move(foot, face), t = b.move(top, face);
      CHECK(std::fabs(f.z - drop) < 0.1f); CHECK(std::fabs(t.z - drop) < 0.15f);
      CHECK(f.x * dir == doctest::Approx(b.reach()).epsilon(0.01));
      CHECK(t.x * dir > f.x * dir + 2.4f);                // its top the way it was knocked
      CHECK(lowest > std::min(drop, 0.f) - 0.1f);
      CHECK(b.move(front, face, true).z * dir > 0.99f);   // struck from the front it lies face up
    }
}

#include "Scenery.h"
TEST_CASE("braking_boards_stand_on_the_ground_and_lie_on_it") {
  for (int li : {0, 3}) {
    Track t = Track::layout(li);
    t.setObstacles(obstaclesFor(li));
    const Terrain g(t);
    int i = 0, boards = 0;
    for (const auto& in : placeScenery(t, g)) {
      if (!strikable(t, in)) continue;
      if (in.part.rfind("board", 0) == 0) {
        ++boards;
        CHECK(std::fabs(in.pos.z - t.query(in.pos.x, in.pos.y).height) < 0.02f);
        FallenBoard b = FallenBoard::struck(t, i, V3{std::cos(in.yaw), std::sin(in.yaw), 0.f} * 25.f);
        b.age = 9.f;
        const V3 p = in.pos + b.move({0, 0, 1.7f}, {std::cos(in.yaw), std::sin(in.yaw), 0.f});
        CHECK(std::fabs(p.z - t.query(p.x, p.y).height) < 0.2f);
      }
      ++i;
    }
    if (li == 0) CHECK(boards >= 9);
  }
}
