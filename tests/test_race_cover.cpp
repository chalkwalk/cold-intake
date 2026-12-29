// What a stage's road is made of (Track::cover): gravel, tarmac or snow; and what a car wears for it.
#include <doctest/doctest.h>
#include "CarStyle.h"
#include "DustPlume.h"
#include "Track.h"
#include <algorithm>
#include <cmath>

using namespace race;

namespace {
int layoutOf(Cover c) {
  for (int i = 0; i < Track::layouts(); ++i)
    if (Track::layoutKind(i) == TrackKind::Rally && Track::layoutCover(i) == c) return i;
  return -1;
}
TrackHit at(const Track& t, float s, float lat) {
  const V3 c = t.centre(s);
  const float h = t.heading(s);
  return t.query(c.x - std::sin(h) * lat, c.y + std::cos(h) * lat);
}
}  // namespace

TEST_CASE("each_cover_has_a_stage_with_its_own_road_and_verge") {
  for (Cover c : {Cover::Gravel, Cover::Tarmac, Cover::Snow}) REQUIRE(layoutOf(c) >= 0);
  const Track pass = Track::layout(layoutOf(Cover::Tarmac)), winter = Track::layout(layoutOf(Cover::Snow));
  CHECK(pass.roadSurface() == SurfaceType::Tarmac);
  CHECK(winter.roadSurface() == SurfaceType::Snow);
  for (float s = 40.f; s < 5000.f; s += 61.f) {
    CHECK(at(pass, s, 0.f).type == SurfaceType::Tarmac);
    CHECK(at(winter, s, 0.f).type == SurfaceType::Snow);
    for (float side : {-1.f, 1.f}) {
      CHECK(at(pass, s, side * 4.4f).type == SurfaceType::Grass);
      CHECK(at(winter, s, side * 5.2f).type == SurfaceType::DeepSnow);
      CHECK(pass.rutShare(s) == 0.f);
      CHECK(winter.ditch(s, side) == 0.f);
    }
  }
  // a circuit's cover is tarmac, and stays what it was
  CHECK(Track::layout(0).cover() == Cover::Tarmac);
  CHECK(Track::layout(0).dragged(500.f, 1.f) == 0.f);
}

TEST_CASE("a_tarmac_stages_bends_are_dirty_on_the_inside_only") {
  const Track t = Track::layout(layoutOf(Cover::Tarmac));
  int dirty = 0;
  float most = 0.f;
  for (float s = 120.f; s < t.length() - 120.f; s += 3.f) {
    const float turn = std::remainder(t.heading(s + 5.f) - t.heading(s - 5.f), 6.2831853f);
    const float in = turn > 0.f ? 1.f : -1.f;
    CHECK(t.dragged(s, -in) == 0.f);
    if (std::fabs(turn) < 10.f / 200.f) CHECK(t.dragged(s, in) == 0.f);
    if (t.dragged(s, in) > 0.3f) ++dirty;
    most = std::max(most, at(t, s, in * 3.0f).soft);
    CHECK(at(t, s, 0.f).soft < 0.02f);  // the middle of the road is swept clean
  }
  CHECK(dirty > 40);
  CHECK(most > 0.4f);
  const Surface clean = stageGround(0.f, 0.f, 0.f, SurfaceType::Tarmac), stones = stageGround(0.f, 0.8f, 0.f, SurfaceType::Tarmac);
  CHECK(clean.grip == surface(SurfaceType::Tarmac).grip);
  CHECK(stones.grip < 0.8f);
  CHECK(stones.grip > surface(SurfaceType::Dirt).grip);
}

TEST_CASE("a_snow_road_runs_between_banks") {
  const Track t = Track::layout(layoutOf(Cover::Snow));
  float least = 9.f, most = 0.f;
  for (float s = 300.f; s < t.length() - 300.f; s += 13.f)
    for (float side : {-1.f, 1.f}) {
      const float h = at(t, s, side * 5.05f).height - at(t, s, side * 3.1f).height;
      least = std::min(least, h); most = std::max(most, h);
      CHECK(t.snowbank(s, side) > 0.5f);
    }
  MESSAGE("a bank's top stands " << least << " to " << most << " m over the road's edge");
  CHECK(least > 0.08f);
  CHECK(most < 0.8f);
}

TEST_CASE("cars_are_shod_for_the_stage") {
  const RaceCarSpec stock = raceSpecFor("flat4_turbo_unequal");
  auto grip = [](const RaceCarSpec& s, SurfaceType on) {
    return s.tyre.mu * surface(on).grip * treadGrip(s.tyre, surface(on).loose) * (on == SurfaceType::Snow ? s.tyre.snowBite : 1.f);
  };
  // on studs a rally car has about the grip on snow that it has on gravel (Pirelli); on a road car's winter tyres far less
  const RaceCarSpec gravel = withSetup(stock, Setup::Rally, Cover::Gravel), studs = withSetup(stock, Setup::Rally, Cover::Snow), winter = withSetup(stock, Setup::Stock, Cover::Snow);
  CHECK(grip(studs, SurfaceType::Snow) / studs.tyre.mu == doctest::Approx(1.02f * grip(gravel, SurfaceType::Dirt) / gravel.tyre.mu));
  CHECK(grip(winter, SurfaceType::Snow) < 0.62f * grip(studs, SurfaceType::Snow));
  // on tarmac: stiffer than on gravel, no gravel tread, and more grip there
  const RaceCarSpec tarmac = withSetup(stock, Setup::Rally, Cover::Tarmac);
  CHECK(tarmac.rideFreqF > gravel.rideFreqF);
  CHECK(tarmac.cgHeight < gravel.cgHeight);
  CHECK(grip(tarmac, SurfaceType::Tarmac) > 1.05f * grip(gravel, SurfaceType::Tarmac));
  // nobody runs slicks on snow
  CHECK(raceSpecFor("formula_v10").slicks);
  CHECK_FALSE(withSetup(raceSpecFor("formula_v10"), Setup::Stock, Cover::Snow).slicks);
}

TEST_CASE("snow_smokes_in_a_cars_wake") {
  CHECK(DustPlume::loose(SurfaceType::Snow, 0.f, 1.f) > 0.3f);
  CHECK(DustPlume::loose(SurfaceType::DeepSnow, 0.f, 1.f) > DustPlume::loose(SurfaceType::Snow, 0.f, 1.f));
}
