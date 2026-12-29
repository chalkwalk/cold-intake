#include <doctest/doctest.h>
#include "CarStyle.h"
#include "TestConfigs.h"
#include "es/Synth.h"
#include "es/layers/Wind.h"
#include <cmath>
#include <vector>

using namespace es;

namespace {
constexpr float FS = 48000.f;

std::vector<float> wind(float kmh, float seconds = 6.f, float area = 0.65f) {
  Wind w(FS);
  EngineState s;
  s.airSpeedMs = kmh / 3.6f;
  s.dragArea = area;
  Network none, *n = &none;  // (not used by the layer)
  std::vector<float> x;
  for (int i = 0; i < int((seconds + 1.f) * FS); ++i) {
    w.pre(s, *n);
    if (i >= int(FS)) x.push_back(w.pointOut(0));
  }
  return x;
}
double rms(const std::vector<float>& x) {
  double e = 0;
  for (float v : x) e += double(v) * v;
  return std::sqrt(e / double(x.size()));
}
// the mean frequency, by the rms of the slope over the rms
double pitch(const std::vector<float>& x) {
  double d = 0;
  for (size_t i = 1; i < x.size(); ++i) d += std::pow(double(x[i]) - x[i - 1], 2);
  return std::sqrt(d / double(x.size())) / rms(x) * FS / (2 * M_PI);
}
}  // namespace

TEST_CASE("wind_grows_with_speed_as_measured") {
  const auto a = wind(65), b = wind(130), c = wind(260);
  const double db = 20 * std::log10(rms(b) / 2e-5);
  const double up = 20 * std::log10(rms(b) / rms(a)), up2 = 20 * std::log10(rms(c) / rms(b));
  MESSAGE("130 km/h: " << db << " dB at 1 m a side; doubling the speed adds " << up << " and " << up2 << " dB; mean pitch " << pitch(a) << ", " << pitch(b) << ", " << pitch(c) << " Hz");
  CHECK(db == doctest::Approx(84.0).epsilon(0.015));
  CHECK(up == doctest::Approx(19.0).epsilon(0.06));  // U^6.3
  CHECK(up2 == doctest::Approx(19.0).epsilon(0.06));
  CHECK(pitch(b) > 1.5 * pitch(a));  // and it rises in pitch
  CHECK(rms(wind(0)) == 0.0);
}

TEST_CASE("wind_gusts") {
  const auto x = wind(130, 20.f);
  double lo = 1e9, hi = 0;
  for (size_t i = 0; i + 9600 <= x.size(); i += 9600) {
    const double r = rms({x.begin() + long(i), x.begin() + long(i + 9600)});
    lo = std::min(lo, r); hi = std::max(hi, r);
  }
  const double swing = 20 * std::log10(hi / lo);
  MESSAGE("level swings " << swing << " dB in 20 s");
  CHECK(swing > 1.5); CHECK(swing < 9.0);
}

// Sound app (N2): no air speed is reported, so none is heard; in the race it is, less in another car's wake
TEST_CASE("wind_only_from_the_race_and_less_in_a_wake") {
  auto level = [](bool external, float air) {
    auto cfg = std::make_shared<CarConfig>();
    cfg->engine = es::test::i4();
    cfg->car = es::test::hatch();
    Synth s(FS);
    s.requestConfig(cfg);
    s.pollConfig();
    LayerControl solo; solo.solo = true;
    s.setLayer(6, solo);
    Controls c;
    c.external = external; c.externalRpm = 3000; c.externalSpeedMs = 50.f; c.airSpeedMs = air; c.dragArea = 0.65f;
    s.setControls(c);
    std::vector<float> l(48000), r(48000);
    s.process(l.data(), r.data(), 48000);
    s.process(l.data(), r.data(), 48000);
    return rms(l);
  };
  const double open = level(true, 50.f), wake = level(true, 42.f);
  CHECK(open > 1e-3);
  CHECK(wake < 0.7 * open);
  CHECK(level(false, 50.f) < 1e-6);
}

TEST_CASE("a_car_in_a_wake_meets_slower_air") {
  using namespace race;
  const Track t = Track::flat();
  RaceCar car(raceSpecFor("i4_na"), es::test::i4(), es::test::hatch(), t);
  car.reset({0, 0, 0}, 0);
  car.setVelocity({50.f, 0, 0});
  CHECK(car.airSpeed() == doctest::Approx(50.f));
  car.setSlipstream(0.64f, 1.f, 1.f);
  CHECK(car.airSpeed() == doctest::Approx(40.f));
}
