#include <doctest/doctest.h>
#include "Floodlights.h"
#include <algorithm>
#include <cmath>
#include <string>

using namespace race;

TEST_CASE("floodlights_light_the_whole_lap") {
  for (int layout = 0; layout < Track::layouts(); ++layout) {
    const Track t = Track::layout(layout);
    if (t.kind() == TrackKind::Rally) continue;  // (a stage is unlit: headlamps only)
    const Terrain g(t);
    const auto lamps = floodLamps(t, placeScenery(t, g));
    REQUIRE(lamps.size() > size_t(t.length() / 120.f));
    const FloodMap m = bakeFloodlights(t, g, lamps);
    // along the centre line: the mean as asked, and no stretch left dark
    // (the darkest metre no less than a fifth of the mean)
    double sum = 0;
    float lo = 1e9f, loS = 0;
    int n = 0;
    for (float s = 0; s < t.length(); s += 1.f) {
      const V3 c = t.centre(s);
      const float e = m.at(c.x, c.y);
      sum += e; ++n;
      if (e < lo) { lo = e; loS = s; }
    }
    MESSAGE(std::string(Track::layoutName(layout)) << ": " << lamps.size() << " poles, centre line mean " << sum / n << " lux, min " << lo << " at s " << loS);
    CHECK(sum / n == doctest::Approx(kFloodTarmacLux).epsilon(0.25));
    CHECK(lo > 0.2f * kFloodTarmacLux);
    // the lamps are aimed down at the track
    for (const FloodLamp& L : lamps) CHECK(L.aim.z < -0.2f);
  }
}

TEST_CASE("one_lamp_lights_a_car_by_its_mast_as_the_map_says") {
  // the map is the sum of floodIlluminance's level-ground share over the lamps
  const Track t = Track::layout(0);
  const Terrain g(t);
  const auto lamps = floodLamps(t, placeScenery(t, g));
  const FloodMap m = bakeFloodlights(t, g, lamps);
  REQUIRE(m.k > 0.f);
  const V3 c = t.centre(500.f);
  V3 p{c.x, c.y, g.height(c.x, c.y)};
  float sum = 0, best = 0;
  for (const FloodLamp& L : lamps) {
    const V3 d = L.pos - p;
    const float e = floodIlluminance(L, m.k, p);
    sum += e * d.z / len(d);
    best = std::max(best, e);
  }
  MESSAGE("at s = 500: map " << m.at(p.x, p.y) << " lux, summed " << sum << ", strongest lamp " << best << " lux normal to it");
  CHECK(sum == doctest::Approx(m.at(p.x, p.y)).epsilon(0.1));
}

TEST_CASE("key_lights_change_gently_round_the_lap") {
  // the light the keys put on the car, and the shadows' strength from each
  // lamp, measured every 0.25 m round the lap: no step bigger than a few
  // percent (a lamp switching in or out at once was a jump of ~20-60%)
  const Track t = Track::layout(0);
  const Terrain g(t);
  const auto lamps = floodLamps(t, placeScenery(t, g));
  const FloodMap m = bakeFloodlights(t, g, lamps);
  auto measure = [&](V3 p, std::vector<float>& light, std::vector<float>& shade) {
    const KeyLights kl = keyLightsAt(lamps, m.k, p);
    light.assign(lamps.size(), 0.f);
    shade.assign(lamps.size(), 0.f);
    for (int j = 0; j < kl.n; ++j) {
      light[size_t(kl.lamp[j])] = kl.weight[j] * kl.lux[j];
      if (j < 2) shade[size_t(kl.lamp[j])] = kl.weight[j] * kl.lux[j] * kl.shadow[j];
    }
  };
  std::vector<float> l0, s0, l1, s1;
  float worstL = 0, worstS = 0;
  const V3 c0 = t.centre(0.f);
  measure({c0.x, c0.y, g.height(c0.x, c0.y) + 0.3f}, l0, s0);
  for (float s = 0.25f; s < t.length(); s += 0.25f) {
    const V3 c = t.centre(s);
    measure({c.x, c.y, g.height(c.x, c.y) + 0.3f}, l1, s1);
    float tot = 0;
    for (float x : l1) tot += x;
    for (size_t i = 0; i < lamps.size(); ++i) {
      worstL = std::max(worstL, std::fabs(l1[i] - l0[i]) / std::max(tot, 1.f));
      worstS = std::max(worstS, std::fabs(s1[i] - s0[i]) / std::max(tot, 1.f));
    }
    l0 = l1; s0 = s1;
  }
  MESSAGE("largest step per 0.25 m, as a share of the keys' light: light " << worstL << ", shadow " << worstS);
  CHECK(worstL < 0.05f);
  CHECK(worstS < 0.05f);
}
