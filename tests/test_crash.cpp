#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include "TestConfigs.h"
#include "es/Synth.h"
#include "es/layers/Crash.h"

using namespace es;
namespace {
constexpr float FS = 48000.f;
// one blow, and the half second after it; each a fresh draw of the same car's
std::vector<float> blow(Crash& c, Network& net, uint32_t count, float speed, float soft = 1.f, float scrape = 0.f, float sec = 0.5f, bool inside = false) {
  EngineState s;
  s.blow = {count, speed, soft, scrape};
  std::vector<float> y(size_t(sec * FS));
  for (float& v : y) { c.pre(s, net); v = inside ? c.cabin() : c.pointOut(0); }
  return y;
}
float peakDb(const std::vector<float>& y) {
  float m = 1e-12f;
  for (float v : y) m = std::max(m, std::fabs(v));
  return 20.f * std::log10(m / 20e-6f);
}
// a plain DFT of the first third of a second, every seventh line
template <class F> void spectrum(const std::vector<float>& y, F&& each) {
  const std::vector<float> p(y.begin(), y.begin() + 16384);
  for (int h = 1; h < 8192; h += 7) {
    double re = 0, im = 0, cr = 1, ci = 0;
    const double w = 2 * M_PI * h / 16384, sr = std::cos(w), si = -std::sin(w);
    for (float v : p) { re += v * cr; im += v * ci; const double t = cr * sr - ci * si; ci = cr * si + ci * sr; cr = t; }
    each(float(h) * FS / 16384.f, re * re + im * im);
  }
}
struct Bench {
  EngineSpec e = test::v12();
  std::unique_ptr<Network> net = Network::build(e, test::exhaustV12(), FS, 1);
  Crash c{FS};
  Bench() { EngineState s; c.pre(s, *net); }
  float meanPeak(float speed, float soft = 1.f) {
    std::vector<float> p;
    for (uint32_t k = 1; k <= 40; ++k) p.push_back(peakDb(blow(c, *net, ++n, speed, soft, 0.f, 0.5f, true)));
    std::sort(p.begin(), p.end());
    return p[20];
  }
  uint32_t n = 0;
};
}  // namespace

TEST_CASE("crash_a_30_mph_blow_peaks_as_measured_and_grows_with_speed") {
  Bench b;
  const float at30 = b.meanPeak(Crash::kAtSpeed);
  MESSAGE("30 mph " << at30 << " dB peak, 5 m/s " << b.meanPeak(5.f) << ", 1 m/s " << b.meanPeak(1.f));
  CHECK(at30 == doctest::Approx(Crash::kPeakDb).epsilon(0.01));  // (within 1.5 dB)
  CHECK(at30 - b.meanPeak(0.5f * Crash::kAtSpeed) == doctest::Approx(6.f).epsilon(0.35));
  CHECK(at30 - b.meanPeak(Crash::kAtSpeed, 0.35f) == doctest::Approx(9.1f).epsilon(0.25));  // a tyre wall
  CHECK(Crash::seconds(13.4f) == doctest::Approx(0.095f).epsilon(0.05));
}

TEST_CASE("crash_energy_lies_in_the_bands_crash_tests_had") {
  Bench b;
  double e[3] = {};
  for (uint32_t k = 0; k < 30; ++k) {
    const auto y = blow(b.c, *b.net, ++b.n, 13.4f);
    spectrum(y, [&](float hz, double p) { e[hz < 500 ? 0 : hz < 2000 ? 1 : 2] += p; });
  }
  const double all = e[0] + e[1] + e[2];
  MESSAGE("shares " << e[0] / all << " " << e[1] / all << " " << e[2] / all);
  CHECK(e[0] / all == doctest::Approx(0.51).epsilon(0.2));
  CHECK(e[1] / all == doctest::Approx(0.30).epsilon(0.25));
  CHECK(e[2] / all == doctest::Approx(0.19).epsilon(0.3));
}

// The owner heard the clicks alone as "crackles", the thud and the bending missing. Inside a car crashed on test (IIHS, on board) nine tenths
// of the first tenth's energy lies below 500 Hz; the peaks of ten tests stand 12 to 15 dB over the mean, the highs' kurtosis 5 to 7
TEST_CASE("crash_is_a_thud_and_bending_metal_more_than_crackles") {
  Bench b;
  double low = 0, all = 0, crest = 0, kurt = 0;
  const int N = 24;
  for (int k = 0; k < N; ++k) {
    const auto y = blow(b.c, *b.net, ++b.n, 13.4f, 1.f, 0.f, 0.5f, true);
    // (above 2 kHz, two poles)
    auto highs = [](std::vector<float> v) {
      const float a = 1.f - std::exp(-2.f * float(M_PI) * 2000.f / FS);
      for (int t = 0; t < 2; ++t) { float z = 0; for (float& x : v) { z += a * (x - z); x -= z; } }
      return v;
    };
    auto power = [](const std::vector<float>& v) { double e = 0; for (float x : v) e += double(x) * x; return e / double(v.size()); };
    spectrum(y, [&](float hz, double p) { all += p; if (hz < 500.f) low += p; });
    float most = 0; for (float x : y) most = std::max(most, std::fabs(x));
    crest += 10. * std::log10(double(most) * most / power(y)) / N;
    const auto h = highs(y); double q = 0; for (float x : h) q += double(x) * x * x * x;
    kurt += q / double(h.size()) / (power(h) * power(h)) / N;
  }
  MESSAGE("below 500 Hz " << low / all << " of it, crest " << crest << " dB, the highs' kurtosis " << kurt);
  CHECK(low / all > 0.7);  // (the clicks alone: 0.4)
  CHECK(crest < 17.);  // (over half a second, falling)
  CHECK(kurt < 14.);
}

TEST_CASE("crash_goes_on_as_a_recorded_one_does_and_a_knock_does_not") {
  // rms over a stretch of many blows, dB re the first tenth of a second
  auto fall = [](float speed, float from, float to) {
    Bench b;
    double first = 0, there = 0;
    for (int k = 0; k < 12; ++k) {
      const auto y = blow(b.c, *b.net, ++b.n, speed, 1.f, 0.f, 6.f);
      for (size_t i = 0; i < size_t(0.1f * FS); ++i) first += double(y[i]) * y[i] / (0.1 * FS);
      for (size_t i = size_t(from * FS); i < size_t(to * FS); ++i) there += double(y[i]) * y[i] / ((to - from) * FS);
    }
    return 10. * std::log10(there / first);
  };
  const double soon = fall(13.4f, 0.1f, 0.5f), later = fall(13.4f, 0.9f, 1.5f), last = fall(13.4f, 3.5f, 4.5f), knock = fall(2.f, 0.4f, 0.8f);
  MESSAGE("30 mph, re its first tenth: " << soon << " dB to 0.5 s, " << later << " at 0.9 to 1.5 s, " << last << " at 4 s; 2 m/s at 0.6 s " << knock);
  CHECK(soon == doctest::Approx(-7.).epsilon(0.4));   // (ten crash tests at the laboratory, 40 mph: -7 from 0.1 to 0.5 s, -17 around a second)
  CHECK(later == doctest::Approx(-19.).epsilon(0.3));
  CHECK(last < -25.);
  CHECK(knock < -20.);
}

TEST_CASE("crash_silent_without_a_blow_and_once_it_is_over") {
  Bench b;
  for (float v : blow(b.c, *b.net, 0, 20.f)) CHECK(v == 0.f);  // (no new blow)
  blow(b.c, *b.net, ++b.n, 10.f);
  blow(b.c, *b.net, b.n, 10.f, 1.f, 0.f, 6.f);  // (the last pieces settle over some seconds)
  for (float v : blow(b.c, *b.net, b.n, 10.f)) CHECK(v == 0.f);
  const auto s = blow(b.c, *b.net, b.n, 10.f, 1.f, 20.f);  // along a wall
  blow(b.c, *b.net, ++b.n, 13.4f);
  b.n = 0;
  for (float v : blow(b.c, *b.net, b.n, 0.f)) CHECK(v == 0.f);  // a new race: the last one's crash does not ring on in it
  MESSAGE("scraping at 20 m/s: " << peakDb(s) << " dB peak");
  CHECK(peakDb(s) > 100.f);
  CHECK(peakDb(s) < 135.f);
  CHECK(std::string(Synth::layerName(9)) == "crash");
}

TEST_CASE("crash_the_airbags_bang_is_heard_inside_once") {
  Bench b;
  EngineState s;
  auto run = [&](float sec, double hz) {  // the cabin's peak in dB, and the share of its energy below hz
    std::vector<float> y(size_t(sec * FS));
    for (float& v : y) { b.c.pre(s, *b.net); v = b.c.cabin(); CHECK(b.c.pointOut(0) == 0.f); }
    double low = 0, all = 1e-12;
    spectrum(y, [&](float f, double p) { all += p; if (f < hz) low += p; });
    return std::make_pair(peakDb(y), low / all);
  };
  CHECK(run(0.4f, 500).first < 0.f);
  s.blow.bag = true;
  const auto bang = run(0.4f, 200);
  MESSAGE("the bag alone: " << bang.first << " dB peak above 40 Hz, " << bang.second << " of it below 200 Hz");
  CHECK(bang.first > 145.f);
  CHECK(bang.first < 165.f);
  run(1.f, 200);
  CHECK(run(0.4f, 200).first < 0.f);  // (it stays fired, and silent)
  // an engine fitted afterwards does not fire it again
  Crash late{FS};
  double most = 0;
  for (int i = 0; i < 9600; ++i) { late.pre(s, *b.net); most = std::max(most, double(std::fabs(late.cabin()))); }
  CHECK(most == 0.);
}

#include "CarStyle.h"
#include "vehicle/RaceCar.h"

TEST_CASE("crash_a_car_into_the_wall_is_heard_over_its_engine_and_the_output_stays_whole") {
  using namespace race;
  const Track t = Track::layout(0);
  auto cfg = test::config(test::i4(), test::exhaustI4());
  RaceCar car(raceSpecFor("i4_na"), cfg->engine, cfg->car, t);
  const V3 c = t.centre(900.f);
  const float h = t.heading(900.f) + 0.35f;
  car.reset(c, h);
  car.setVelocity(V3{std::cos(h), std::sin(h), 0} * 30.f);
  Synth s(FS);
  s.requestConfig(cfg);
  s.pollConfig();
  RaceInput in;
  in.gear = 3;
  in.throttle = 0.5f;
  std::vector<float> l(256), r(256);
  double before = 0, hit = 0, after = 0;
  int nb = 0, sinceHit = -1, na = 0;
  float most = 0;
  for (int b = 0; b < 1100; ++b) {
    for (int k = 0; k < 5; ++k) car.step(in, 1.0667e-3f);
    Controls k;
    k.external = true;
    k.externalRpm = car.engineRpm();
    k.externalSpeedMs = car.speedMs();
    k.throttle = 0.5f;
    k.gear = 3;
    k.blow = car.blow();
    s.setListener(ListenerPos::Cabin);
    s.setControls(k);
    s.process(l.data(), r.data(), 256);
    double e = 0;
    for (int i = 0; i < 256; ++i) { e += l[size_t(i)] * l[size_t(i)]; most = std::max(most, std::fabs(l[size_t(i)])); CHECK(std::isfinite(r[size_t(i)])); }
    if (car.blow().count && sinceHit < 0) sinceHit = 0;
    if (sinceHit < 0 && b > 60) { before += e; ++nb; }
    if (sinceHit >= 0) { if (sinceHit < 20) hit = std::max(hit, e); else if (sinceHit > 380) { after += e; ++na; } ++sinceHit; }
  }
  REQUIRE(sinceHit > 390);
  before /= nb;
  after /= na;
  MESSAGE(car.blow().count << " blows, the last at " << car.blow().speed << " m/s; the loudest block " << 10 * std::log10(hit / before) << " dB over the engine; later "
                           << 10 * std::log10(after / before) << " dB; peak " << most);
  // (45 dB over it at the ear; the engine already plays near full scale, so the limiter turns that down under the blow)
  CHECK(hit > 4. * before);  // (6 dB: it was 3 when it was held to its sharpest click)
  CHECK(most <= 1.f);
}

TEST_CASE("crash_a_window_breaks_in_the_band_and_time_its_makers_of_alarms_measured_then_tinkles") {
  Bench b;
  EngineState s;
  s.blow.panes = 1;
  std::vector<float> y(size_t(2.f * FS));
  for (float& v : y) { b.c.pre(s, *b.net); v = b.c.pointOut(0); }
  auto energy = [&](float from, float to) { double e = 0; for (size_t i = size_t(from * FS); i < size_t(to * FS); ++i) e += double(y[i]) * y[i]; return e; };
  const double all = energy(0.f, 2.f), burst = energy(0.f, 0.17f), falling = energy(0.17f, 1.2f);
  // 35 J of strain, a thousandth of it heard: 35 mJ into the half space, and a little more as it falls
  CHECK(burst / FS / 415. * 6.2832 == doctest::Approx(0.035).epsilon(0.35));
  CHECK(energy(0.f, 0.125f) > 0.95 * burst);
  CHECK(falling > 0.02 * all);
  CHECK(falling < 0.3 * all);
  CHECK(energy(0.25f, 0.5f) > energy(0.17f, 0.25f));  // (the crumbs land after they have fallen)
  CHECK(energy(1.9f, 2.f) == 0.);
  double in = 0, sum = 0;
  spectrum(y, [&](float f, double p) { sum += p; if (f > 3000.f && f < 7500.f) in += p; });
  MESSAGE("a window: " << peakDb(y) << " dB peak at 1 m, " << 100 * in / sum << " % of it from 3 to 7.5 kHz");
  CHECK(in > 0.6 * sum);
  // a windscreen's crack is less, and leaves nothing to fall; a layer made afterwards replays neither
  s.blow.cracks = 1;
  for (float& v : y) { b.c.pre(s, *b.net); v = b.c.pointOut(0); }
  CHECK(energy(0.f, 0.2f) < 0.8 * burst);
  CHECK(energy(0.f, 0.2f) > 0.05 * burst);
  CHECK(energy(0.4f, 1.f) == 0.);
  Crash late{FS};
  for (int i = 0; i < 9600; ++i) { late.pre(s, *b.net); CHECK(late.pointOut(0) == 0.f); }
}

TEST_CASE("crash_a_burst_radiator_hisses_hard_then_spits_and_an_unbroken_one_is_silent") {
  Bench b;
  EngineState s;
  auto rms = [&](float from, float sec, bool inside = false) {
    s.blow.steam = from;
    double e = 0;
    const int n = int(sec * FS);
    for (int i = 0; i < n; ++i) { b.c.pre(s, *b.net); const float v = inside ? b.c.cabin() : b.c.pointOut(0); e += double(v) * v; s.blow.steam += 1.f / FS; }
    return 20 * std::log10(std::sqrt(e / n) / 20e-6 + 1e-9);
  };
  const double first = rms(0.02f, 0.1f), second = rms(1.2f, 0.1f), spits = rms(20.f, 1.f), last = rms(80.f, 1.f), in = rms(0.02f, 0.1f, true);
  MESSAGE("steam: " << first << " dB at first at 1 m, " << second << " after 1.2 s, " << spits << " after 20 s, " << last << " after 80 s; in the cabin " << in << " at first");
  CHECK(first == doctest::Approx(101.).epsilon(0.03));
  CHECK(first - second == doctest::Approx(17.4).epsilon(0.15));
  CHECK(spits > 50.);
  CHECK(spits < 65.);
  CHECK(last < spits - 8.);
  CHECK(in < first - 20.);
  s.blow.steam = -1.f;
  for (int i = 0; i < 4800; ++i) b.c.pre(s, *b.net);
  CHECK(b.c.pointOut(0) == 0.f);
}
