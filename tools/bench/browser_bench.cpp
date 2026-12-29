// What a one-thread browser version of the game would spend on sound and physics: the same code timed natively
// and as WebAssembly under node (tools/browser-bench). Prints a mean per 256-sample block or per 60 fps frame.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>
#include "CarStyle.h"
#include "Field.h"
#include "es/Direct.h"
#include "es/PresetIO.h"
#include "es/Synth.h"

namespace {
using Clock = std::chrono::steady_clock;
std::string slurp(const std::string& p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
// the median of the timings after the first tenth, and the 99th percentile, in ms
template <class F> void timed(const char* what, int n, F&& f) {
  std::vector<double> t;
  for (int i = 0; i < n; ++i) {
    const auto a = Clock::now();
    f(i);
    if (i >= n / 10) t.push_back(std::chrono::duration<double, std::milli>(Clock::now() - a).count());
  }
  double sum = 0;
  for (double x : t) sum += x;
  std::sort(t.begin(), t.end());
  std::printf("%-46s mean %7.3f ms   99%% under %7.3f ms\n", what, sum / t.size(), t[t.size() * 99 / 100]);
}
}  // namespace

int main(int argc, char** argv) {
  const std::string root = argc > 1 ? argv[1] : ".";
  const int blocks = 2000;
  std::vector<float> l(256), r(256);
  std::printf("a block of 256 samples lasts 5.333 ms\n");
  for (const char* stem : {"i4_na", "v12"}) {
    auto cfg = es::parseConfig(slurp(root + "/libs/enginesound/presets/" + stem + ".json"), nullptr);
    if (!cfg) return 1;
    es::Synth s(48000.f);
    s.requestConfig(std::make_shared<es::CarConfig>(*cfg));
    s.pollConfig();
    es::Controls c;
    c.forced = true; c.forcedLoad = 1.f;
    timed((std::string("full engine model, ") + stem + ", a block").c_str(), blocks / 2, [&](int i) {
      c.forcedRpm = 2500.f + 3500.f * float(i) / blocks * 2.f;
      s.setControls(c);
      s.process(l.data(), r.data(), 256);
    });
    auto table = es::DirectTable::read(root + "/libs/enginesound/presets/direct/" + stem + ".esd");
    if (!table) return 1;
    es::DirectVoice v(48000.f);
    v.setTable(table.get());
    timed((std::string("cheap engine sound, ") + stem + ", a block").c_str(), blocks, [&](int i) {
      v.set(2500.f + 3500.f * float(i) / blocks, 1.f, false, true);
      v.process(l.data(), 256);
    });
  }
  {
    es::OtherCars o(48000.f);
    int k = 0;
    for (const char* stem : {"i4_na", "i6", "v12", "flat4_turbo_unequal", "v8_crossplane", "formula_v10", "v6_60"})
      o.setTable(k++, es::DirectTable::read(root + "/libs/enginesound/presets/direct/" + stem + ".esd"));
    timed("seven other cars, tyres and air path too, a block", blocks, [&](int i) {
      es::OtherCarsState s;
      for (int j = 0; j < 7; ++j) {
        s.car[j].x = 4.f; s.car[j].y = 60.f - 12.f * float(j) - 0.02f * float(i);
        s.car[j].rpm = 3000.f + 400.f * float(j); s.car[j].load = 1.f; s.car[j].speed = 40.f; s.car[j].running = s.car[j].on = true;
      }
      o.write(s);
      o.process(l.data(), r.data(), 256);
    });
  }
  {
    using namespace race;
    const Track t = Track::layout(0);
    const std::string stem = "i4_na";
    const es::CarConfig cfg = *es::parseConfig(slurp(root + "/libs/enginesound/presets/" + stem + ".json"), nullptr);
    RaceCar me(raceSpecFor(stem), cfg.engine, cfg.car, t);
    V3 p; float h;
    Field::gridSlot(t, 7, p, h);
    me.reset(p, h);
    RaceInput in; in.throttle = 0.2f; in.gear = 1;
    timed("your own car's physics, a 60 fps frame", 600, [&](int) { for (int k = 0; k < 17; ++k) me.step(in, 1e-3f); });
    me.reset(p, h);
    Field f(t);
    f.setup(7, FieldLevel(3), cfg, stem, 11u, 7, 0);
    RaceInput still; still.brake = 1; still.gear = 1;
    timed("eight cars' physics and seven drivers, a frame", 1500, [&](int i) {
      for (int k = 0; k < 17; ++k) { f.step(1e-3f, i < 60, me, 101325.f); me.step(still, 1e-3f); }
    });
  }
}
