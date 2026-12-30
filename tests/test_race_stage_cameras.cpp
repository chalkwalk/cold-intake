// The trackside cameras (Television.h): where they stand, and that the picture neither flickers between them nor looks at a tree.
#include <doctest/doctest.h>
#include "Scenery.h"
#include "Television.h"
#include <algorithm>
#include <cmath>
using namespace race;

TEST_CASE("the_trackside_cameras_stand_off_the_road_and_clear_of_trees_and_buildings") {
  for (int layout = 0; layout < Track::layouts(); ++layout) {
    CAPTURE(layout);
    const LaidOut& laid = laidOut(layout);
    const Track& t = laid.track;
    const bool stage = t.kind() == TrackKind::Rally;
    CHECK(laid.tv.size() >= size_t(0.9f * t.length() / kPostGap));
    int crowded = 0, onRoad = 0, inside = 0, towers = 0, masts = 0;
    for (const TvPost& p : laid.tv) {
      const TrackHit q = t.query(p.eye.x, p.eye.y);
      onRoad += std::fabs(q.lateral) < (stage ? t.tarmacHalf() : t.barrier(q.lateral)) || p.eye.z < q.height + 2.f;
      inside += buildingBetween(laid.things, p.eye, p.eye);
      for (const V3& c : treesFor(layout)) if (std::hypot(c.x - p.eye.x, c.y - p.eye.y) < c.z) { ++crowded; break; }
      // (a long lens sees half a metre across at 3 m: no mast there)
      masts += std::any_of(laid.things.begin(), laid.things.end(), [&](const SceneryInstance& o) { return (o.part == "light_pole" || o.part == "flagpole" || o.part == "signal") && std::hypot(o.pos.x - p.eye.x, o.pos.y - p.eye.y) < 9.f; });
      if (p.tower) { ++towers; CHECK(std::fabs(t.query(p.on.pos.x, p.on.pos.y).lateral) > t.barrier(q.lateral)); }
    }
    MESSAGE(std::string(Track::layoutName(layout)) << ": " << laid.tv.size() << " cameras, " << towers << " on towers");
    CHECK(crowded == 0);
    CHECK(onRoad == 0);
    CHECK(inside == 0);
    CHECK(masts == 0);
  }
}

TEST_CASE("a_camera_tower_does_not_film_its_own_side_panels") {
  // scenery.sculta camera_tower: panels 2.2 m wide, from 6.15 to 7.15 m up, 1.1 m to the front and back of its middle; the lens is just past
  // the front one. Where the track bends round behind, a fifth of what the Grand Prix circuit's cameras were thought to see was that panel, plain grey
  for (int layout = 0; layout < Track::layouts(); ++layout) {
    CAPTURE(layout);
    const LaidOut& laid = laidOut(layout);
    int panel = 0, seen = 0;
    for (const TvPost& p : laid.tv) {
      if (!p.tower) continue;
      const float c = std::cos(p.on.yaw), s = std::sin(p.on.yaw);
      auto own = [&](V3 q) { const V3 d = q - p.on.pos; return V3{d.x * c + d.y * s, -d.x * s + d.y * c, d.z}; };
      const V3 a = own(p.eye);
      for (size_t i = 0; i < p.seen.size(); ++i) {
        if (!p.seen[i]) continue;
        ++seen;
        const V3 b = own(laid.track.centre(float(i) * kTvStep) + V3{0, 0, 0.6f});
        for (float y : {1.1f, -1.1f}) {
          if ((a.y - y) * (b.y - y) >= 0.f) continue;
          const V3 at = a + (b - a) * ((y - a.y) / (b.y - a.y));
          if (std::fabs(at.x) < 1.1f && at.z > 6.15f && at.z < 7.15f) { ++panel; break; }
        }
      }
    }
    MESSAGE(std::string(Track::layoutName(layout)) << ": " << panel << " of " << seen << " through a panel");
    CHECK(panel == 0);
  }
}

TEST_CASE("the_television_picture_is_held_and_sees_the_car") {
  // a lap of each, at a racing speed and slower; the old way cut 51 times round the harbour's 3.3 km, 17 of them within half a second
  for (int layout = 0; layout < Track::layouts(); ++layout)
    for (float v : {Track::layout(layout).trail() ? 3.f : 25.f, Track::layout(layout).trail() ? 6.f : Track::layoutKind(layout) == TrackKind::Rally ? 35.f : 50.f}) {
      const LaidOut& laid = laidOut(layout);
      const Track& t = laid.track;
      TvDirector d;
      constexpr float kDt = 1.f / 30.f;
      int was = -1, cuts = 0, blind = 0, frames = 0, worst = 0, run = 0;
      float held = 0.f, shortest = 1e9f;
      for (float s = 5.f; s < t.length() - 5.f; s += v * kDt) {
        const float h = t.heading(s);
        const V3 car = t.centre(s) + V3{0, 0, 0.5f};
        d.step(layout, car, V3{std::cos(h), std::sin(h), 0} * v, kDt);
        if (d.post() != was) { if (was >= 0) { ++cuts; shortest = std::min(shortest, held); } was = d.post(); held = 0.f; }
        held += kDt;
        ++frames;
        const bool sees = frames % 3 != 0 || tvClear(t, laid.ground, laid.things, treesFor(layout), d.eye(), car + V3{0, 0, 0.5f});
        blind += !sees;
        run = frames % 3 != 0 ? run : sees ? 0 : run + 3;
        worst = std::max(worst, run);
      }
      const float hidden = 3.f * float(blind) / float(frames);
      MESSAGE(std::string(Track::layoutName(layout)) << " at " << v << " m/s: " << cuts << " cuts, the shortest shot " << shortest << " s; hidden " << 100.f * hidden << " %, at most " << float(worst) * kDt << " s on end");
      CHECK(shortest >= TvDirector::kHold - 0.01f);
      CHECK(hidden < 0.10f);
    }
}
