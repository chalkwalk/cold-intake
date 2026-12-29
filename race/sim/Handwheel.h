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

// Hand over hand. Both hold it till the hand going up reaches the top; then the other lets go, reaches across, and has it again 50 degrees
// past the top on the far side by the time the first is 90 degrees past; then the first lets go in its turn (held any longer, its arm is
// wrung round under the other), and has it again by the time the second is 90 past; and so on. Unwinding is the same backwards, so all of
// it goes by where the wheel stands. Angles from the top of the wheel, rad, + to the driver's left.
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
  constexpr float kFar = 50.f * kDeg, kPast = 90.f * kDeg, kGoes = 98.f * kDeg;  // (the last, where one lets go: a prior, a little after the other has it)
  const float w = std::fabs(turn), each = kPast + kFar;
  auto on = [](float at) { return Hand{at, 0.f, std::sin(at), std::cos(at)}; };
  constexpr float kLate = 0.45f, kSoon = 0.05f;  // (over the other arm only once that is far enough round to be crossed; back again at once)
  auto ease = [](float p) { return p * p * (3.f - 2.f * p); };
  // a hand that starts at `at`, lets go at `off` and has it again at `back`; then every second hold after that
  auto hand = [&](float at, float off, float back, bool reach) {
    if (w <= off) return on(at + w);
    float from = at + off;
    while (w > back + kFar + kGoes) { off = back + kFar + kGoes; back += 2.f * each; from = kGoes; }
    if (w >= back) return on(w - back - kFar);
    const float q = (w - off) / (back - off), p = q + (ease(std::clamp((q - (reach ? kLate : kSoon)) / 0.5f, 0.f, 1.f)) - q) * (1.f - hurry), s = ease(p);
    const Hand a = on(from), b = on(-kFar);
    return Hand{from + (-kFar - from) * s, std::sin(3.14159265f * p), a.y + (b.y - a.y) * s, a.z + (b.z - a.z) * s, reach};
  };
  // for a turn to the left: `up` is the right hand's place, `down` the left's; to the right, mirrored
  const Hand up = hand(-home, home + kGoes, home + kPast + each, false), down = hand(home, home, home + kPast, true);
  if (turn >= 0.f) return {down, up};
  return {{-up.at, up.free, -up.y, up.z, up.reach}, {-down.at, down.free, -down.y, down.z, down.reach}};
}

}  // namespace race
