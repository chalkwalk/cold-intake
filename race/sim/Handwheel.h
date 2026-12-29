#pragma once
// The steering wheel: how far it turns for the front wheels' angle, how fast a person turns it, and where their hands are on it. No GL here.
#include "vehicle/RaceCar.h"
#include <algorithm>
#include <cmath>

namespace race {

constexpr float kDeg = 0.01745329f;

// rad of it for a rad of the front wheels: a road car's 14; what is made to be held without letting go, half a turn each way at the most
// (a single-seater); and a drifting car's, whose wheels go twice as far for the same turn and a quarter of the wheel (both priors)
inline float handwheelRatio(const RaceCarSpec& s) {
  if (s.openWheels) return 180.f / s.maxSteerDeg;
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
// past the top on the far side by the time the first is 90 degrees past; and so on. Unwinding is the same backwards, so all of it goes by
// where the wheel stands. Angles from the top of the wheel, rad, + to the driver's left.
struct Hand {
  float at = 0;     // on the rim
  float free = 0;   // 0 held .. 1 half way across .. 0 held again
};
struct HandPair { Hand left, right; };
inline HandPair handsOn(float turn, float home) {  // home: how far from the top each hand rests
  constexpr float kFar = 50.f * kDeg, kAcross = 90.f * kDeg, kCrossed = 115.f * kDeg;
  const float w = std::fabs(turn);
  // for a turn to the left: `up` is the right hand's place, `down` the left's; to the right, mirrored
  Hand up{-home + w, 0.f}, down{home + w, 0.f};
  float from = home;  // the wheel's angle as the leading hand comes to the top
  Hand *lead = &up, *other = &down;
  while (w > from) {
    // the other hand, from where it let go to where it takes hold; then with the wheel to the top, when it leads
    const float left = other->at - (w - from), p = std::min((w - from) / kAcross, 1.f), s = p * p * (3.f - 2.f * p);
    other->free = p < 1.f ? std::sin(3.14159265f * p) : 0.f;
    other->at = p < 1.f ? std::min(left, home + kCrossed) + (-kFar - std::min(left, home + kCrossed)) * s : -kFar + (w - from - kAcross);
    lead->at = std::max(w - from, 0.f);
    from += kAcross + kFar;
    if (w > from) other->at = w - from;
    std::swap(lead, other);
    if (w <= from) break;
  }
  // (crossed as far as an arm goes, the rim slips through it)
  for (Hand* h : {&up, &down}) h->at = std::min(h->at, home + kCrossed);
  if (turn >= 0.f) return {down, up};
  return {{-up.at, up.free}, {-down.at, down.free}};
}

}  // namespace race
