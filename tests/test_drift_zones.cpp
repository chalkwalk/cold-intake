// The line a drifter is asked to take (race/sim/DriftZones): where its zones lie, and how one is counted.
#include "CarStyle.h"
#include "DriftScore.h"
#include "DriftZones.h"
#include "vehicle/RaceCar.h"
#include "es/PresetIO.h"
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <doctest/doctest.h>

using namespace race;

namespace {
std::unique_ptr<RaceCar> drifter(const Track& t) {
  std::stringstream ss;
  ss << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/flat4_turbo_unequal.json").rdbuf();
  const auto cfg = es::parseConfig(ss.str(), nullptr);
  return std::make_unique<RaceCar>(withSetup(raceSpecFor("flat4_turbo_unequal"), Setup::Drift), cfg->engine, cfg->car, t, cfg->turbo);
}
}  // namespace

TEST_CASE("drift_zones_lie_at_the_bends_and_leave_room") {
  for (int i = 0; i < Track::layouts(); ++i) {
    const Track t = Track::layout(i);
    if (t.kind() != TrackKind::Circuit && t.kind() != TrackKind::Street) continue;
    const DriftZones d(t);
    int clips = 0;
    for (size_t k = 0; k < d.zones().size(); ++k) {
      const DriftZone& z = d.zones()[k];
      clips += z.clip;
      CHECK(z.s1 - z.s0 >= 4.5f);
      CHECK(z.s1 - z.s0 < 31.f);
      if (k) CHECK(z.s0 >= d.zones()[k - 1].s1 + 7.9f);
      const float s = std::fmod(0.5f * (z.s0 + z.s1), t.length()), L = t.length();
      if (z.clip) {  // on the inside of the way the road turns
        const float bend = std::remainder(t.heading(std::fmod(s + 8.f, L)) - t.heading(std::fmod(s - 8.f + L, L)), 6.2831853f);
        CHECK(bend * z.side > 0.f);
      }
    }
    MESSAGE(Track::layoutName(i) << ": " << d.zones().size() << " places, " << clips << " clips");
    CHECK(clips >= 3);
    CHECK(d.paint().size() % 36 == 0);
    CHECK(!d.paint().empty());
  }
}

TEST_CASE("a_drift_zone_counts_what_the_wheels_pass_over_and_takes_off_what_runs_wide") {
  const Track streets = Track::layout(3), club = Track::layout(2);
  auto run = [&](float in, float deg, bool sliding, bool clip, const Track& t) {  // past the first of its kind, the car's middle `in` m from the edge
    auto car = drifter(t);
    DriftZones d(t);
    int which = 1;
    while (d.zones()[size_t(which)].clip != clip) ++which;
    const DriftZone z = d.zones()[size_t(which)];
    for (float x = -5.f; x < z.s1 - z.s0 + 9.f; x += 0.3f) {
      const float s = std::fmod(z.s0 + x + t.length(), t.length()), h = t.heading(s);
      // (the nose turned in, the tail out to the zone's side)
      car->reset(t.centre(s) + V3{-std::sin(h), std::cos(h), 0.f} * (z.side * (t.tarmacHalf() - in)), h - z.side * (clip ? -1.f : 1.f) * deg * 0.01745f);
      for (int k = 0; k < 3; ++k) car->step({}, 1e-3f);  // (its wheels put on the road)
      if (d.update(*car, sliding) && d.last() == which) return d.share();
    }
    return -1.f;
  };
  const float good = run(1.6f, 45.f, true, false, streets), narrow = run(1.6f, 0.f, true, false, streets), shy = run(3.8f, 45.f, true, false, streets), wide = run(0.4f, 45.f, true, false, club), open = run(1.6f, 45.f, true, false, club);
  // (on the streets the wall, 0.8 m from the tarmac, stops a tail before its wheels can run wide)
  MESSAGE("filled " << good << ", straight on " << narrow << ", shy " << shy << "; on the circuit " << open << ", wide " << wide);
  CHECK(good > 0.8f);
  CHECK(narrow < 0.8f * good);
  CHECK(shy < 0.6f * good);
  CHECK(open > 0.8f);
  CHECK(wide < open);
  CHECK(run(1.5f, 45.f, false, false, streets) == 0.f);  // (driven through, not slid)
  const float close = run(2.4f, 40.f, true, true, streets), far = run(5.5f, 40.f, true, true, streets);
  MESSAGE("a clip: close " << close << ", far off " << far);
  CHECK(close > 0.9f);
  CHECK(far < 0.2f);
}

TEST_CASE("a_drift_zone_earns_with_its_slide_and_is_lost_with_it") {
  DriftScore s;
  auto slide = [&](float deg, float sec) { for (float t = 0; t < sec; t += 0.01f) s.update(20.f * std::cos(deg * 0.01745f), 20.f * std::sin(deg * 0.01745f), true, false, 0.01f); };
  slide(30.f, 1.f);
  const float before = s.points();
  s.zone(1.f, false);
  CHECK(s.points() == doctest::Approx(before + 300.f));
  s.zone(0.5f, true);
  CHECK(s.points() == doctest::Approx(before + 375.f));
  slide(170.f, 0.05f);
  CHECK(s.last() == DriftScore::End::Spun);
  CHECK(s.total() == 0.f);
}
