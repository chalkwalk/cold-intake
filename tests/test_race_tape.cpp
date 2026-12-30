// A race watched again (RaceTape.h) is the race that was driven, to the last bit.
#include "Game.h"
#include "es/PresetIO.h"
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace race;

namespace {
es::CarConfig cfg(const std::string& stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  return *es::parseConfig(s.str(), &err);
}

// all there is of a race at a moment, near enough: where each car is, how it moves, and what has become of it
std::vector<float> state(const Game& g) {
  std::vector<float> out{g.raceClock(), g.playerProgress(), float(g.parts().all().size()), float(g.knocked().size()), g.water().mean()};
  auto car = [&](const RaceCar& c) {
    const Quat q = c.rot();
    for (float v : {c.pos().x, c.pos().y, c.pos().z, q.w, q.x, q.y, q.z, c.vel().x, c.vel().y, c.vel().z, c.engineRpm(), c.damage().power(), float(c.blow().count), float(c.gear())}) out.push_back(v);
  };
  car(g.car());
  for (const Racer& r : g.field().racers()) car(*r.car);
  for (const Part& p : g.parts().all()) for (float v : {p.p.x, p.p.y, p.p.z}) out.push_back(v);
  return out;
}

// frames of no even length, a driver who runs into people, and is put back on the road, and touches everything there is to touch
std::vector<std::vector<float>> drive(Game& g, int frames, bool rain) {
  std::vector<std::vector<float>> all;
  for (int i = 0; i < frames; ++i) {
    const float dt = i % 97 == 50 ? 0.09f : i % 3 == 0 ? 0.0181f : 0.0163f;
    DriverKeys k;
    g.autodrive(k);
    k.padThrottle = 1.f;
    if (const Racer& r = g.field().racers().back(); i < 1150) {  // (straight at whoever is ahead)
      const V3 to = g.car().rot().toMat3().transpose().mul(r.car->pos() - g.car().pos());
      if (to.x > 0.f) k.padSteer = std::clamp(2.f * std::atan2(to.y, to.x), -1.f, 1.f);
    }
    if (i % 200 > 185) { k.padActive = false; k.up = true; k.left = i % 400 > 200; k.right = !k.left; k.clutch = i % 7 == 0; }
    if (i > 1650) { k.padActive = true; k.padSteer = 0.8f; }  // (and off, into whatever stands there)
    if (i == 1200) g.resetToTrack();
    if (i == 1210) g.toggleTraction();
    if (i == 5) g.addAir(-2);
    g.setWeather(rain ? 1 : 0);
    g.setHour(9.f);
    g.setOil(2);
    g.setDamage(true);
    g.setHelp(true, i > 300 && i < 500);
    g.shiftItself(dt);
    g.update(k, dt, 101325.f + 40.f * float(i % 500));
    all.push_back(state(g));
  }
  return all;
}
}  // namespace

TEST_CASE("a race watched again is the race driven, whoever is watched and at whatever rate") {
  const es::CarConfig c = cfg("v8_crossplane");
  Game g(c, "v8_crossplane", 2, Setup::Stock, 0.1f, -0.1f);
  g.setNumber(23);
  g.startRace(4, kFieldLevels, 3, 99u, 1);
  const auto was = drive(g, 2100, true);
  const auto tape = g.tape();
  REQUIRE(tape);
  REQUIRE(tape->moments.size() == was.size());
  CHECK(g.car().blow().count > 0);  // (they did hit each other)
  for (const int who : {-1, 1}) {
    Game again(c, "v8_crossplane", 2, Setup::Stock, 0.1f, -0.1f);
    again.setCamera(CameraMode::Trackside);
    again.play(tape);
    again.follow(who);
    size_t seen = 0;
    bool same = true;
    float t = 0.f;
    while (!again.watchedAll() && same) {
      const float before = again.watched();
      again.watch(who < 0 ? 0.0167f : 0.05f);
      t += who < 0 ? 0.0167f : 0.05f;
      if (again.watched() == before) continue;
      float upTo = 0.f;
      while (seen < was.size() && upTo < again.watched() - before - 1e-4f) upTo += tape->moments[seen++].dt;
      same = state(again) == was[seen - 1];
      if (seen == 600) again.setCamera(CameraMode::Chase);
    }
    INFO("followed ", who, ", frame ", seen, " of ", was.size());
    CHECK(same);
    CHECK(seen == was.size());
    CHECK(std::fabs(t - tape->seconds) < 0.2f);  // (at the speed it was driven)
    CHECK(again.tape()->moments.size() == was.size());
    CHECK(again.following() == who);
  }
}

TEST_CASE("a race on a 4x4 course, sent off one by one, is watched again the same") {
  const es::CarConfig c = cfg("i6_pushrod");
  Game g(c, "i6_pushrod", 8);
  g.startTrailRace({{"i6_pushrod", c, Setup::Rally}, {"i6_pushrod", c, Setup::Rally}}, 5u, 0);
  const auto was = drive(g, 3100, false);
  Game again(c, "i6_pushrod", 8);
  again.play(g.tape());
  again.follow(0);
  while (!again.watchedAll()) again.watch(1.f / 30.f);
  CHECK(state(again) == was.back());
}

TEST_CASE("the tape is of a race: none of a lap alone, and it ends when the player has been home a while") {
  const es::CarConfig c = cfg("i4_na");
  Game g(c, "i4_na", 2);
  g.standingStart(3u);
  g.update({}, 0.016f, 101325.f);
  CHECK(!g.tape());
  g.startRace(3, 0, 1, 4u, 0);
  g.update({}, 0.016f, 101325.f);
  REQUIRE(g.tape());
  CHECK(g.tape()->moments.size() == 1);
  g.standingStart(3u);
  CHECK(!g.tape());
}
