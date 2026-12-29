// What a hard blow does to eyes and ears (race/sim/Daze, Synth::hurt).
#include "Daze.h"
#include "TestConfigs.h"
#include "es/Synth.h"
#include <cmath>
#include <vector>
#include <doctest/doctest.h>

using race::Daze;

TEST_CASE("a_hard_blow_dulls_the_ears_and_the_ringing_outlasts_it") {
  Daze soft, hard;
  soft.blow(4.f, false);
  hard.blow(12.f, true);
  float sightGone = -1, dullGone = -1, ringGone = -1, atOnce = 0, dullest = 0;
  for (int i = 1; i < 45000; ++i) {
    soft.step(1e-3f);
    hard.step(1e-3f);
    const float t = float(i) * 1e-3f;
    if (i == 100) atOnce = hard.hearing().dull;
    dullest = std::max(dullest, hard.hearing().dull);
    if (hard.sight() > 0.1f) sightGone = t;
    if (hard.hearing().dull > 0.1f) dullGone = t;
    if (hard.hearing().ring > 0.1f) ringGone = t;
  }
  MESSAGE("a tenth left: sight " << sightGone << " s, dullness " << dullGone << " s, ringing " << ringGone << " s");
  CHECK(soft.sight() == 0.f);
  CHECK(soft.hearing().ring == 0.f);
  CHECK(atOnce == 0.f);  // (the crash is heard)
  CHECK(dullest > 0.7f);
  CHECK(sightGone < dullGone);
  CHECK(ringGone > dullGone + 2.f);
  CHECK(ringGone < 15.f);
  CHECK(hard.hearing().ring == 0.f);
}

TEST_CASE("dulled_ears_lose_the_treble_and_ring_faintly") {
  constexpr float FS = 48000.f;
  auto heard = [](es::Hearing h) {
    es::Synth s(FS);
    s.requestConfig(es::test::config(es::test::i4(), es::test::exhaustI4()));
    s.pollConfig();
    es::Controls c;
    c.forced = true; c.forcedRpm = 3000; c.forcedLoad = 0.7f; c.hearing = h;
    s.setControls(c);
    std::vector<float> L(256), R(256), x;
    for (int b = 0; b < int(2.f * FS / 256); ++b) {
      s.process(L.data(), R.data(), 256);
      if (b > int(FS / 256)) x.insert(x.end(), L.begin(), L.end());
    }
    return x;
  };
  auto tone = [&](const std::vector<float>& x, float f) {  // the amplitude at f
    double a = 0, b = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double p = 6.283185307 * double(f) * double(i) / double(FS); a += x[i] * std::cos(p); b += x[i] * std::sin(p); }
    return 2. * std::hypot(a, b) / double(x.size());
  };
  auto treble = [](const std::vector<float>& x) { double e = 0; for (size_t i = 1; i < x.size(); ++i) e += double(x[i] - x[i - 1]) * double(x[i] - x[i - 1]); return std::sqrt(e / double(x.size())); };
  auto level = [](const std::vector<float>& x) { double e = 0; for (float v : x) e += double(v) * v; return std::sqrt(e / double(x.size())); };
  const auto clear = heard({}), dull = heard({1.f, 0.f}), rings = heard({1.f, 1.f});
  CHECK(level(dull) < 0.3 * level(clear));
  CHECK(level(dull) > 0.02 * level(clear));
  CHECK(treble(dull) / level(dull) < 0.5 * treble(clear) / level(clear));
  CHECK(tone(rings, 5150.f) == doctest::Approx(0.016).epsilon(0.1));
}
