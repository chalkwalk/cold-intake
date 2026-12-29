#include <doctest/doctest.h>
#include "Scenery.h"
#include "Terrain.h"
#include "Track.h"
#include <cmath>
#include <string>

using namespace race;

TEST_CASE("the_ground_drawn_beyond_a_track_never_covers_the_ground_driven_on") {
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    const bool stage = t.kind() == TrackKind::Rally;  // (its strip runs into the ground, which is drawn lower than it is)
    const Terrain g(t);
    float worst = -1e9f, atS = 0.f, atLat = 0.f;
    for (float s = 0.f; s < t.length(); s += 7.f) {
      const V3 c = t.centre(s);
      const float h = t.heading(s);
      for (float side : {1.f, -1.f})
        for (float al = 0.f; al < t.barrier(side) - 0.3f; al += 0.9f) {
          const float x = c.x - std::sin(h) * al * side, y = c.y + std::cos(h) * al * side;
          const TrackHit q = t.query(x, y);
          if (std::fabs(std::fabs(q.lateral) - al) > 0.5f) continue;  // (inside a tight bend: another part of the road is nearer)
          const float over = (stage ? g.drawn(x, y) : std::max(g.height(x, y), g.drawn(x, y))) - q.height;
          if (over > worst) { worst = over; atS = s; atLat = al * side; }
        }
    }
    CAPTURE(k); CAPTURE(atS); CAPTURE(atLat);
    MESSAGE("layout " << k << ": drawn ground at most " << worst << " m over the driven, at s " << atS << ", " << atLat << " m across");
    CHECK(worst < 0.f);
  }
}

TEST_CASE("what_spans_the_road_clears_it_and_stands_on_the_ground") {
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    const Terrain g(t);
    int spans = 0;
    for (const SceneryInstance& in : placeScenery(t, g)) {
      if (!spansRoad(in.part)) continue;
      ++spans;
      CAPTURE(k); CAPTURE(in.part);
      const V3 across{std::cos(in.yaw), std::sin(in.yaw), 0.f};
      float room = 1e9f;
      for (float y = -t.tarmacHalf(); y <= t.tarmacHalf(); y += 0.5f)
        room = std::min(room, in.pos.z + 5.9f - t.query(in.pos.x + across.x * y, in.pos.y + across.y * y).height);
      CHECK(room > 5.f);
      const float leg = in.part == "gantry" ? 10.f * in.stretchX : 17.f;
      for (float side : {1.f, -1.f}) {
        const float x = in.pos.x + across.x * side * leg, y = in.pos.y + across.y * side * leg;
        const float foot = in.pos.z + (side > 0.f ? in.legLeft : in.legRight), ground = std::max(g.drawn(x, y), t.query(x, y).height);
        CHECK(foot < ground);         // in the ground, not over it
        CHECK(foot > ground - 2.f);
      }
    }
    CHECK(spans >= 3);
  }
}

TEST_CASE("a_speedways_infield_is_level_grass_all_round_and_drawn_where_it_is_driven") {
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    if (t.kind() != TrackKind::Speedway) continue;
    const Terrain g(t);
    const float in = -t.outerSide();
    for (float s = 0.f; s < t.length(); s += 11.f) {
      const V3 c = t.centre(s);
      const float h = t.heading(s);
      auto up = [&](float al) { return t.query(c.x - std::sin(h) * al * in, c.y + std::cos(h) * al * in); };
      CAPTURE(s);
      CHECK(std::fabs(up(t.tarmacHalf()).height) < 0.15f);          // the road's inner edge
      CHECK(std::fabs(up(t.runoff(in) - 1.f).height - Track::kInfield) < 0.15f);
      for (float al = t.tarmacHalf() + Track::kApron; al < t.runoff(in) - 1.f; al += 1.f)
        CHECK(std::fabs(up(al + 1.f).height - up(al).height) < 0.2f);  // (no step or bank in the grass)
      const float al = t.barrier(in) + 3.f, x = c.x - std::sin(h) * al * in, y = c.y + std::cos(h) * al * in;
      CHECK(std::fabs(g.drawn(x, y) - Track::kInfield) < 0.6f);
    }
  }
}

TEST_CASE("a_stands_seats_are_on_its_steps_and_face_the_track") {
  int stands = 0;
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    const Terrain g(t);
    for (const SceneryInstance& in : placeScenery(t, g)) {
      if (in.part != "stand") continue;
      ++stands;
      const std::vector<StandSeat> seats = standSeats(in);
      int taken = 0, wrong = 0, away = 0;
      for (const StandSeat& q : seats) {
        taken += q.taken;
        // the steps of scenery.sculta: 1.2 m deep and 0.9 high, the first from y 6.0
        const float y = -(q.pos.x - in.pos.x) * std::sin(in.yaw) + (q.pos.y - in.pos.y) * std::cos(in.yaw);
        const int step = int(std::floor((6.f - y) / 1.2f));
        wrong += std::fabs(q.pos.z - in.pos.z - 0.9f * float(step + 1)) > 0.01f;
        const V3 a = q.pos, b = q.pos + V3{std::cos(q.yaw), std::sin(q.yaw), 0.f} * 5.f;
        away += std::fabs(t.query(b.x, b.y).lateral) >= std::fabs(t.query(a.x, a.y).lateral);
      }
      CHECK(seats.size() > 900);
      CHECK(wrong == 0);
      CHECK(away == 0);
      CHECK(taken > int(seats.size()) / 2);
      CHECK(taken < int(seats.size()) * 9 / 10);
    }
  }
  CHECK(stands >= 2);
}

TEST_CASE("a_boards_picture_reads_the_right_way_from_in_front_and_stays_in_its_place_on_the_sheet") {
  std::map<std::string, CarPart> parts;
  REQUIRE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts));
  for (const char* part : {"billboard", "checkpoint", "bridge", "gantry", "hoarding"}) {
    CAPTURE(part);
    SceneryInstance in{part, {0, 0, 0}, 0.7f, 1, 1, {1, 1, 1}};
    in.sign = 1;
    const std::vector<float> v = bakeScenery({in}, parts);
    const std::string name = in.part == "checkpoint" || in.part == "bridge" || in.part == "gantry" ? in.part + "_panel" : in.part;
    const SignCell c = signCell(name, 1);
    int corners = 0, backward = 0, outside = 0;
    for (size_t i = 0; i + 36 <= v.size(); i += 36) {
      if (int(v[i + 11]) != kMatAdvert || v[i + 9] < 0.f) continue;
      const V3 n{v[i + 3], v[i + 4], v[i + 5]}, right{-n.y, n.x, 0.f};  // (as one who faces it sees it)
      for (size_t a = i; a < i + 36; a += 12) {
        const float uu = v[a + 9], vv = v[a + 10];
        ++corners;
        outside += uu < c.u - 1e-4f || uu > c.u + c.w + 1e-4f || vv < c.v - 1e-4f || vv > c.v + c.h + 1e-4f;
        for (size_t b = i; b < i + 36; b += 12) {
          const float along = (v[a] - v[b]) * right.x + (v[a + 1] - v[b + 1]) * right.y;
          backward += along * (uu - v[b + 9]) < -1e-5f || (v[a + 2] - v[b + 2]) * (vv - v[b + 10]) > 1e-5f;
        }
      }
    }
    CHECK(corners >= 6);
    CHECK(outside == 0);
    CHECK(backward == 0);
  }
}
