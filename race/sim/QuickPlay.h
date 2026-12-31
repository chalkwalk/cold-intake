#pragma once
// Quick play: one of the easier tracks at random, with a car that belongs on it, set up for it, in any colour and paint, on a dry day.
// Which tracks are easy, and which cars belong on them, are priors: wide ones without walls close by, and nothing with 500 kW.
#include "CarStyle.h"
#include "Track.h"
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace race {

struct QuickPlay {
  int track = 1;
  std::string car = "i4_na";  // a preset's stem
  Setup setup = Setup::Track;
  int paint = 0, number = 7, adverts = 1;
  bool livery = false;
  float hour = 13.f;
};

struct EasyTrack { int track; Setup setup; std::vector<const char*> cars; };
inline const std::vector<EasyTrack>& easyTracks() {
  static const std::vector<EasyTrack> t = {
      {1, Setup::Track, {"i4_na", "i6", "v6_60", "single", "flat4_turbo_unequal"}},  // the Downs
      {2, Setup::Track, {"i4_na", "i6", "single", "vtwin", "flat4_turbo_unequal"}},  // the club circuit
      {5, Setup::Track, {"v8_crossplane", "v6_60", "i6"}},                           // the speedway
      {8, Setup::Stock, {"i6_pushrod"}},                                             // the quarry: slow, in low gears
  };
  return t;
}

inline QuickPlay quickPlay(uint32_t seed) {
  std::mt19937 rng(seed);
  auto any = [&](int n) { return int(rng() % uint32_t(n)); };
  const EasyTrack& e = easyTracks()[size_t(any(int(easyTracks().size())))];
  QuickPlay q;
  q.track = e.track;
  q.setup = e.setup;
  q.car = e.cars[size_t(any(int(e.cars.size())))];
  q.paint = any(int(paints().size()));
  q.livery = any(2) == 1;
  q.number = 1 + any(99);
  q.adverts = any(3);
  q.hour = 10.f + 0.5f * float(any(13));  // 10:00 to 16:00
  return q;
}

// What the game shows left alone at its menu: any circuit, or a stage or a 4x4 course by itself, with a car that belongs there, at any hour of
// daylight or dusk, in any weather.
struct Show {
  QuickPlay play;
  int weather = 0;  // Game::setWeather
  int race = 0;     // Choices::race: 2, seven others; 0 alone
  int level = 1;    // theirs (Field.h)
};
inline Show showRace(uint32_t seed, int notTrack = -1) {
  static const std::vector<const char*> road = {"i4_na", "i6", "v6_60", "v8_crossplane", "v12", "v8_flatplane", "flat4_turbo_unequal", "single", "ev_dual_motor", "formula_v10"};
  std::mt19937 rng(seed);
  auto any = [&](int n) { return int(rng() % uint32_t(n)); };
  Show w;
  QuickPlay& q = w.play;
  const bool race = any(3) > 0;  // (two times in three a race; a car alone the rest)
  do q.track = any(Track::layouts()); while (q.track == notTrack || (Track::layoutKind(q.track) != TrackKind::Rally) != race);
  if (Track::layoutKind(q.track) == TrackKind::Rally) {
    const bool earth = Track::layoutCover(q.track) == Cover::Earth;
    q.car = earth ? "i6_pushrod" : "flat4_turbo_unequal";
    q.setup = earth ? Setup::Stock : Setup::Rally;
  } else {
    q.car = road[size_t(any(int(road.size())))];
    q.setup = Setup::Track;
    w.race = 2;
  }
  q.paint = any(int(paints().size()));
  q.livery = true;
  q.number = 1 + any(99);
  q.adverts = any(3);
  q.hour = 7.f + 0.5f * float(any(26));  // 7:00 to 19:30
  w.weather = any(3) == 0 ? 1 + any(3) : 0;
  w.level = 1 + any(3);
  if (q.car == "formula_v10") w.weather = 0;  // (on slicks: in the rain one in seven of them still gets hurt, ROADMAP)
  return w;
}

}  // namespace race
