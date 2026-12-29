#include <doctest/doctest.h>
#include "CarStyle.h"
#include "es/ExhaustHeat.h"
#include "es/Fft.h"
#include "es/Network.h"
#include "es/PresetIO.h"
#include "es/layers/Combustion.h"
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace es;
static constexpr float FS = 48000.f;

// dB(A) at 1 m, averaged over 30-95% of redline
static double level(const EngineSpec& e, const ExhaustSpec& x, bool turbo, float load, float from = 0.3f, float to = 0.95f) {
  double sum = 0;
  for (int r = 0; r < 5; ++r) {
    const float rpm = e.redlineRpm * (from + (to - from) * r / 4);
    NetworkOptions o; o.turbine = turbo;
    auto net = Network::build(e, x, FS, 2, o);
    Combustion comb(e, FS, {}, x);
    const float hk = exhaustGasK(rpm, load);
    net->setGasTemperature(hk, 300.f + 0.45f * (hk - 300.f), true);
    EngineState s;
    s.rpm = rpm; s.omega = s.crankOmega = rpm / 9.5493f; s.running = true;
    s.load = s.throttle = load; s.manifoldPa = manifoldPressure(load);
    const int N = 1 << 14;
    std::vector<float> re(N), im(N, 0.f);
    for (int i = -12000; i < N; ++i) {
      s.crankDeg = std::fmod(s.crankDeg + rpm * 6.0 / FS, 720.0);
      comb.pre(s, *net); net->tick();
      float p = 0;
      for (int k = 0; k < net->radiatorCount(); ++k) p += net->radiated(k);
      if (i >= 0) re[i] = p * (0.5f - 0.5f * std::cos(2 * float(M_PI) * i / N));
    }
    fft(re.data(), im.data(), N);
    for (int k = 1; k < N / 2; ++k) {
      const double f2 = std::pow(double(k) * FS / N, 2);
      const double a = 1.2589 * 148693636.0 * f2 * f2 /
                       ((f2 + 424.36) * std::sqrt((f2 + 11599.29) * (f2 + 544496.41)) * (f2 + 148693636.0));
      sum += 2.0 * (double(re[k]) * re[k] + double(im[k]) * im[k]) / N / N / 0.375 * a * a / 4e-10 / 5;
    }
  }
  return 10 * std::log10(sum);
}

// DESIGN §18: the track setup's exhaust is louder at full load. (static test: 0.5 m from the outlet, so +6 dB on 1 m, unloaded at
// three quarters of the redline; circuits' limits run from about 98 to 105 dB(A))
TEST_CASE("the_track_setups_exhaust_is_louder") {
  using race::Setup;
  for (const char* n : {"i4_na", "i6", "v6_60", "v8_crossplane", "v12", "v8_flatplane", "flat4_turbo_unequal", "formula_v10"}) {
    std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + n + ".json");
    std::stringstream t; t << f.rdbuf();
    const CarConfig c = *parseConfig(t.str(), nullptr);
    const ExhaustSpec track = race::withSetup(c.exhaust, Setup::Track), rally = race::withSetup(c.exhaust, Setup::Rally);
    CHECK(rally.muffler == c.exhaust.muffler);
    CHECK(track.cat == c.exhaust.cat);
    const bool turbo = c.turbo.fitted;
    const double full = level(c.engine, c.exhaust, turbo, 1.f), light = level(c.engine, c.exhaust, turbo, 0.32f);
    const double fullT = level(c.engine, track, turbo, 1.f), lightT = level(c.engine, track, turbo, 0.32f);
    const double st = level(c.engine, c.exhaust, turbo, 0.32f, 0.73f, 0.77f) + 6, stT = level(c.engine, track, turbo, 0.32f, 0.73f, 0.77f) + 6;
    MESSAGE(std::string(n) << ": full " << full << " -> " << fullT << ", light " << light << " -> " << lightT
            << " dB(A) at 1 m; static test " << st << " -> " << stT);
    if (std::string(n) == "formula_v10") CHECK(c.exhaust.muffler == Muffler::None);
    if (std::string(n) == "formula_v10") CHECK(fullT == doctest::Approx(full));  // nothing to take off
    else CHECK(fullT > full + 0.5);
  }
}
