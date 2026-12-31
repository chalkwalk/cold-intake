#pragma once
// What a race that is over says: how it went, and which drivers would be the player's match next time. No GL here.
#include "Field.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace race {

struct RaceEnd {
  int place = 1, of = 1;
  float gap = 0.f;         // s behind the car ahead; for a winner, ahead of the next (0: nobody near to say it of)
  std::string who;         // that car's driver
  bool about = false;      // (it was still on its way: the gap is worked out)
  float pace = 0.f;        // the player's race time against the reference driver's (Field::levelPace), told by the others' times; 0: not known
};

// `mine`: the player's time; `finished` below 0: out of the race
struct RaceTime { std::string name; float finished = -1.f; bool about = false; };
// one still on its way after `clock` seconds, `gone` m of `goal`: home when, at the speed it has kept up so far
inline RaceTime stillOut(const std::string& name, float clock, float gone, float goal) {
  return gone > 0.2f * goal ? RaceTime{name, std::max(clock * goal / gone, clock), true} : RaceTime{name};
}
inline RaceEnd raceEnd(float mine, const std::vector<RaceTime>& others, FieldLevel level) {
  RaceEnd e;
  e.of = int(others.size()) + 1;
  const RaceTime *ahead = nullptr, *next = nullptr;
  float sum = 0.f;
  int home = 0;
  for (const RaceTime& o : others) {
    if (o.finished < 0.f) continue;
    sum += o.finished;
    ++home;
    if (o.finished < mine) { ++e.place; if (!ahead || o.finished > ahead->finished) ahead = &o; }
    else if (!next || o.finished < next->finished) next = &o;
  }
  if (const RaceTime* o = ahead ? ahead : next) { e.gap = std::fabs(mine - o->finished); e.who = o->name; e.about = o->about; }
  if (home > 0 && 2 * home >= int(others.size())) e.pace = Field::levelPace(level) * mine * float(home) / sum;
  return e;
}

// the drivers nearest that pace (in proportion)
inline FieldLevel levelAt(float pace) {
  FieldLevel best = FieldLevel::Novice;
  for (int i = 0; i < kFieldLevels; ++i)
    if (std::fabs(std::log(pace / Field::levelPace(FieldLevel(i)))) < std::fabs(std::log(pace / Field::levelPace(best)))) best = FieldLevel(i);
  return best;
}

// "1st", "2nd", "11th"
inline std::string ordinal(int n) {
  const int t = n % 100, u = n % 10;
  return std::to_string(n) + (t >= 11 && t <= 13 ? "th" : u == 1 ? "st" : u == 2 ? "nd" : u == 3 ? "rd" : "th");
}

}  // namespace race
