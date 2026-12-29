#include "Medals.h"
#include "CarStyle.h"
#include "Driver.h"
#include "Field.h"
#include <fstream>
#include <sstream>

namespace race {

const char* medalName(Medal m) { return m == Medal::Gold ? "GOLD" : m == Medal::Silver ? "SILVER" : m == Medal::Bronze ? "BRONZE" : ""; }

float TimesToBeat::of(Medal m) const {
  return m == Medal::None ? 0.f : gold * Field::levelPace(m == Medal::Gold ? FieldLevel::Pro : m == Medal::Silver ? FieldLevel::Amateur : FieldLevel::Novice);
}

Medal TimesToBeat::earned(float best) const {
  if (gold <= 0.f || best <= 0.f) return Medal::None;
  for (Medal m : {Medal::Gold, Medal::Silver, Medal::Bronze}) if (best <= of(m)) return m;
  return Medal::None;
}

Medal TimesToBeat::next(float best) const {
  if (gold <= 0.f) return Medal::None;
  const Medal have = earned(best);
  return have == Medal::Gold ? Medal::None : Medal(int(have) + 1);
}

float timeToBeat(const Track& t, const es::CarConfig& cfg, const std::string& preset) {
  const Setup setup = t.kind() == TrackKind::Rally ? aiSetupFor(t) : Setup::Track;
  const RaceCarSpec spec = withSetup(raceSpecFor(preset), setup, t.cover());
  const RacingLine line = driverLine(t, spec);
  RaceCar car(spec, cfg.engine, cfg.car, t, cfg.turbo);
  car.setManifoldVolume(cfg.intake.plenumVolume);
  V3 p; float h;
  Field::gridSlot(t, 0, p, h);
  car.reset(p, h);
  Driver d(t, line, car, DriverSkill{});
  BoostLag boost;
  const float dt = 1e-3f, L = t.length(), from = t.finish() > 0.f ? 0.f : L, to = t.finish() > 0.f ? t.finish() : 2.f * L;
  float lastS = t.query(p.x, p.y).s, prog = lastS - L, began = -1.f;
  for (float clock = 0.f; clock < 900.f; clock += dt) {
    car.step(d.drive(car, dt), dt, boost.step(cfg.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), dt));
    prog += Field::advance(t, car.pos(), lastS);
    if (t.finish() > 0.f) began = 0.f;  // (a stage is timed from the lights)
    else if (began < 0.f && prog >= from) began = clock;
    if (prog >= to) return clock - began;
  }
  return 0.f;
}

TimesToBeat timesToBeat(const std::string& file, int track, const std::string& preset) {
  std::ifstream f(file);
  for (std::string line; std::getline(f, line);) {
    std::istringstream is(line);
    int k = 0;
    std::string car;
    float s = 0.f;
    if (is >> k >> car >> s && k == track && car == preset) return {s};
  }
  return {};
}

}  // namespace race
