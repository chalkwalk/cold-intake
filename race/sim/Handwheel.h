#pragma once
// The steering wheel: how far it turns for the front wheels' angle, how fast a person turns it, and where their hands are on it. No GL here.
#include "vehicle/RaceCar.h"
#include <algorithm>
#include <cmath>

namespace race {

constexpr float kDeg = 0.01745329f;

// rad of it for a rad of the front wheels: a road car's 14; a single-seater's, held without letting go, a third of a turn each way (180 degrees
// is Monaco's, with the front wheels at 21; the usual lock is 14, which the same gearing makes 120: DESIGN 17.13); and a drifting car's, whose wheels go twice as far for the same turn and a quarter of the wheel (both priors)
constexpr float kGripsLock = 120.f * kDeg;
inline float handwheelRatio(const RaceCarSpec& s) {
  if (s.openWheels) return kGripsLock / kDeg / s.maxSteerDeg;
  return s.maxSteerDeg > 45.f ? 450.f / s.maxSteerDeg : 14.f;
}
inline float handwheelLock(const RaceCarSpec& s) { return handwheelRatio(s) * s.maxSteerDeg * kDeg; }
// where it stands, rad, + to the left (what a bent arm adds to one wheel is not the rack's)
inline float handwheelTurn(const RaceCar& c) { return handwheelRatio(c.spec()) * c.rackAngle(); }

// How fast a driver turns it: test drivers held 963 degrees a second for a second, and touched 1,819 (NHTSA's rollover tests). At a walk
// nobody hurries so, and it is half the first (a prior); by 15 m/s they may do all of the second, as a slide wants caught (at 1,000 a
// second two of the cars lost the forest stage's bends; tarmac asks for less than 500). In shares of full lock a second
constexpr float kHandsSlow = 500.f * kDeg, kHandsFast = 1819.f * kDeg;
inline float turned(float from, float to, float by) { return from + std::clamp(to - from, -by, by); }
inline float handsRate(const RaceCarSpec& s, float speed) {
  return (kHandsSlow + (kHandsFast - kHandsSlow) * std::clamp(speed / 15.f, 0.f, 1.f)) / handwheelLock(s);
}

// Hand over hand. Turning left, the right hand pushes its side of the wheel up and over the top, and the left lets go, reaches over that arm
// and takes the wheel just beyond the top; the right, at eleven o'clock by then, lets go at once (held on to, its arm is wrung round under
// the other), goes back to its own side, and takes it again as the left comes down to its own. So each time round. Unwinding is the same
// backwards, so all of it goes by where the wheel stands. Angles from the top of the wheel, rad, + to the driver's left.
struct Hand {
  float at = 0;     // on the rim
  float free = 0;   // 0 held .. 1 half way across .. 0 held again
  float y = 0, z = 1;  // where that is, in radii from the wheel's middle, left and up: on the rim, or straight across between holds
  bool reach = false;  // free, it goes over the other arm to the far side (or, not so, back under it to its own)
};
struct HandPair { Hand left, right; };
// home: how far from the top each hand rests; hurry: 0 .. 1, how briskly it is turned (a hand does not wait in the air: slowly turned, or
// held there, it is at one hold or the other for most of the way)
inline HandPair handsOn(float turn, float home, float hurry = 1.f) {
  const float w = std::fabs(turn);
  auto on = [](float at) { return Hand{at, 0.f, std::sin(at), std::cos(at)}; };
  constexpr float kLate = 0.45f, kSoon = 0.05f;  // (over the other arm only once that is far enough round to be crossed; back again at once)
  auto ease = [](float p) { return p * p * (3.f - 2.f * p); };
  // a hand that starts at `at`, lets go with the wheel at `off` and has it again, at `to` on the rim, `goes` later, for `holds`; and so on, once in kRound
  constexpr float kRound = 199.f * kDeg, kLast = 400.f * kDeg;  // (nobody changes hands for the last of the lock, 476 at the most: the rim slides through the one that would)
  auto hand = [&](float at, float off, float goes, float to, float holds, bool reach) {
    if (w <= off) return on(at + w);
    float from = at + off, back = off + goes;
    while (w > back + holds) { off = back + holds; back += kRound; from = to + holds; }
    if (w >= back) return on(to + w - back);
    if (off > kLast) return on(from);
    const float q = (w - off) / (back - off), p = q + (ease(std::clamp((q - (reach ? kLate : kSoon)) / 0.5f, 0.f, 1.f)) - q) * (1.f - hurry), s = ease(p);
    const Hand a = on(from), b = on(to);
    return Hand{from + (to - from) * s, std::sin(3.14159265f * p), a.y + (b.y - a.y) * s, a.z + (b.z - a.z) * s, reach};
  };
  // for a turn to the left: `up` is the right hand's place, `down` the left's; to the right, mirrored. One always has it, and they are
  // never nearer than a hand's breadth on the rim (the arms' clearest of a search over the cars; the ends of each hold by its own side, priors)
  const Hand up = hand(-home, home + 31.f * kDeg, 93.f * kDeg, -75.f * kDeg, 106.f * kDeg, false),
             down = hand(home, home - 30.f * kDeg, 52.f * kDeg, -19.f * kDeg, 114.f * kDeg, true);
  if (turn >= 0.f) return {down, up};
  return {{-up.at, up.free, -up.y, up.z, up.reach}, {-down.at, down.free, -down.y, down.z, down.reach}};
}

}  // namespace race
