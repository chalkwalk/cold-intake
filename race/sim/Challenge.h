#pragma once
// A lap that is the same for everybody: a place, a car in its setup, an hour and the weather. Today's is worked out from the date, by every copy of the
// game alike, so it needs no server; or one is written into a link, with the time to beat, for a friend to open in their browser.
#include "CarStyle.h"
#include "Track.h"
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

namespace race {

struct Challenge {
  int track = 1;
  std::string car = "i4_na";  // a preset's stem
  int setup = 0;              // Setup
  float hour = 13.f;
  int weather = 0;            // Game::setWeather
  float beat = 0.f;           // s, a friend's time; 0: none
  bool today = false;
  bool same(const Challenge& o) const { return track == o.track && car == o.car && setup == o.setup && std::fabs(hour - o.hour) < 0.005f && weather == o.weather; }
};

// what a link carries: "2.i6.1.1550.0", and ".8342" after it for a time to beat of 83.42 s
inline std::string challengeText(const Challenge& c, bool time = true) {
  char b[128];
  std::snprintf(b, sizeof b, "%d.%s.%d.%d.%d", c.track, c.car.c_str(), c.setup, int(std::lround(c.hour * 100.f)), c.weather);
  std::string s = b;
  if (time && c.beat > 0.f) s += "." + std::to_string(int(std::ceil(c.beat * 100.f - 0.01f)));  // (never a shade quicker than was driven)
  return s;
}

// nothing for one that is damaged or asks for what there is not; whether the car exists is the caller's to look up
inline std::optional<Challenge> challengeFrom(const std::string& text) {
  std::vector<std::string> part(1);
  if (text.size() > 80) return {};
  for (char ch : text) {
    if (ch == '.') part.emplace_back();
    else if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_') part.back() += ch;
    else return {};
  }
  if (part.size() != 5 && part.size() != 6) return {};
  std::array<int, 6> n{};
  for (size_t i = 0; i < part.size(); ++i) {
    if (part[i].empty()) return {};
    if (i == 1) continue;
    if (part[i].size() > 6) return {};
    for (char ch : part[i]) { if (ch < '0' || ch > '9') return {}; n[i] = 10 * n[i] + (ch - '0'); }
  }
  Challenge c;
  c.track = n[0]; c.car = part[1]; c.setup = n[2]; c.hour = float(n[3]) / 100.f; c.weather = n[4]; c.beat = float(n[5]) / 100.f;
  if (c.track >= Track::layouts() || c.setup > int(Setup::Drift) || c.hour >= 24.f || c.weather > 3) return {};
  if (!setupFits(raceSpecFor(c.car), Setup(c.setup))) return {};
  return c;
}

// The challenge of a day (days since 1 January 1970). Each circuit and stage comes once in every eight days, never two days running; the 4x4 courses don't:
// one try takes ten minutes. Which cars belong where, and one day in four wet, are priors. (The generator and the drawing are written out here: a library's
// own differ from one system to another, and then so would the day's challenge.)
inline Challenge challengeOf(int64_t day) {
  constexpr int kPlaces = 8;  // (the first eight tracks)
  uint64_t state = 0;
  auto next = [&]() {  // splitmix64
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  };
  auto any = [&](int n) { return int(next() % uint64_t(n)); };
  auto order = [&](int64_t round) {
    state = uint64_t(round) * 2 + 1;
    std::array<int, kPlaces> p{};
    for (int i = 0; i < kPlaces; ++i) p[size_t(i)] = i;
    for (int i = kPlaces - 1; i > 0; --i) std::swap(p[size_t(i)], p[size_t(any(i + 1))]);
    return p;
  };
  const int64_t round = day / kPlaces;
  auto now = order(round);
  if (now[0] == order(round - 1)[kPlaces - 1]) std::swap(now[0], now[1]);  // (the last place is never moved, so yesterday's is as it was)
  Challenge c;
  c.today = true;
  c.track = now[size_t(day % kPlaces)];
  state = uint64_t(day) * 2;
  static const std::array<const char*, 10> road = {"i4_na", "i6", "v6_60", "v8_crossplane", "v12", "v8_flatplane", "flat4_turbo_unequal", "single", "ev_dual_motor", "formula_v10"};
  if (Track::layoutKind(c.track) == TrackKind::Rally) { c.car = "flat4_turbo_unequal"; c.setup = int(Setup::Rally); }
  else { c.car = road[size_t(any(int(road.size())))]; c.setup = int(Setup::Track); }
  c.hour = 8.f + 0.5f * float(any(23));  // 8:00 to 19:00
  c.weather = any(4) == 0 && c.car != "formula_v10" ? 2 : 0;
  return c;
}

inline int64_t dayNumber(int year, int month, int day) {  // of the Gregorian calendar (H. Hinnant, days_from_civil)
  year -= month <= 2;
  const int64_t era = year / 400;
  const int yoe = int(year - era * 400), doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

}  // namespace race
