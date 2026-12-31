#include <doctest/doctest.h>
#include "CarStyle.h"
#include "DialScale.h"
#include "vehicle/RaceCar.h"
#include "es/PresetIO.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace race;

// the HUD's dials (race/Hud): every car's redline, top speed and power fit on them, with few enough
// labels to read and no needle that lives in the bottom third
TEST_CASE("every_cars_dials_fit_it") {
  int cars = 0;
  for (const auto& e : std::filesystem::directory_iterator(std::string(ES_SOUND_DIR) + "/presets")) {
    if (e.path().extension() != ".json") continue;
    std::ifstream f(e.path());
    std::stringstream s; s << f.rdbuf();
    const auto cfg = es::parseConfig(s.str(), nullptr);
    if (!cfg) continue;
    const std::string stem = e.path().stem().string();
    const Track t = Track::flat();
    const RaceCar car(raceSpecFor(stem), cfg->engine, cfg->car, t, cfg->turbo);
    const float mph = car.topSpeedMs() * 2.23694f, k = car.redlineRpm() / 1000.f;
    MESSAGE(stem << ": " << car.peakPowerW() / 1000.f << " kW, " << mph << " mph, redline " << k);
    CHECK(mph > 60.f);
    CHECK(mph < 260.f);
    const DialScale v = speedScaleMph(car.topSpeedMs()), r = rpmScale(car.redlineRpm()), p = powerScaleKw(car.peakPowerW());
    CHECK(v.hi >= mph); CHECK(v.hi < 1.5f * mph);
    CHECK(r.hi >= k + 0.39f); CHECK(r.hi < 1.5f * k + 1.f);
    CHECK(p.lo < 0.f); CHECK(p.hi > car.peakPowerW() / 1000.f);
    const DialScale w = speedScaleKmh(car.topSpeedMs());
    CHECK(w.hi >= 3.6f * car.topSpeedMs()); CHECK(w.hi < 1.5f * 3.6f * car.topSpeedMs());
    for (const DialScale& d : {v, w, r, p}) {
      const float labels = (d.hi - d.lo) / d.step;
      CHECK(std::fabs(labels - std::round(labels)) < 1e-3f);
      CHECK(labels >= 3.f); CHECK(labels <= 13.f);
    }
    ++cars;
  }
  CHECK(cars >= 10);
}
