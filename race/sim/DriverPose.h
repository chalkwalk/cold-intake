#pragma once
// The person at the wheel (DESIGN 16.57): where their arms are, from the car's own eye point and steering wheel. The parts are
// race/assets/make_driver.py's (driver.glb), whose frames and lengths these are. All in the car's model frame. No GL here.
#include "Handwheel.h"
#include "vehicle/Math.h"
#include <algorithm>
#include <cmath>

namespace race {

constexpr float kWheelTilt = 0.35f;  // rad: the steering wheel's
constexpr float kUpperArm = 0.186f * 1.75f, kForearm = 0.146f * 1.75f;  // Drillis and Contini's shares of a 1.75 m person's height
constexpr float kGripUp = 0.31f;    // rad above level that the rim is held (just over the spokes: a quarter to three)
constexpr float kGripUpFormula = -0.12f;  // and an open-wheeler's short upright grips, the thumbs at their tops
constexpr float kGripMost = 1.75f;  // rad the hands go round with the wheel; past it the rim is fed through them (a prior)
constexpr V3 kShoulder{-0.045f, 0.190f, -0.240f};  // the left one, from the eye
constexpr V3 kWrist{-0.0756f, -0.0140f, -0.0768f};  // the left one, from the rim where it is held: x ahead, y out, z along the rim (make_driver.py prints it)

constexpr V3 kHandWay{0.6784f, 0.4701f, 0.5646f};  // the left hand's length, wrist to knuckles, on the rim where it is held (make_driver.py: _U)
constexpr float kRollMost = 0.60f;  // rad the hand rolls round the rim to spare the wrist (a prior)
// half way between holds (Handwheel.h) a hand is so far off the wheel, and so far up from the straight way across, m: going over the other
// arm, and coming back under it (the ways that keep the arms clearest of each other over all the cars, of a grid of them)
struct HandWay { float off, up; };
constexpr HandWay kReach{0.22f, 0.08f}, kBack{0.10f, -0.16f};
constexpr float kLiftMost = 0.90f;  // rad the elbow swings out and up when its hand is at the wheel's top (a prior)

struct ArmPose {
  V3 shoulder, elbow, wrist, way;  // way: the hand's length, wrist to knuckles
  float grip = 0;  // rad: the hand's place on the rim, turned about the wheel's own axis from level
  float roll = 0;  // rad: turned about the rim itself where it is held
  float bent = 0;  // rad: the wrist, off straight
  V3 held;         // m: the hand, from the wheel's middle, in the wheel's own frame (x ahead, y left, z up)
};

// side: 1 left, -1 right; hub, tilt (rad, its top away from the driver): the steering wheel's; held: ArmPose's;
// grip: ArmPose's (the wheel turned so far, rad, as Mat4's x rotation, takes a hand that holds it along); roll: the hand's
// swing: rad the elbow is out and up from hanging (left out, by the hand's height alone)
inline ArmPose armPoseHeld(int side, V3 eye, V3 hub, float tilt, V3 held, float grip, float roll, float swing = -10.f) {
  const float s = float(side);
  ArmPose a;
  a.grip = grip;
  a.held = held;
  a.roll = roll;
  const float c = std::cos(a.grip), n = std::sin(a.grip), cr = std::cos(roll), nr = std::sin(roll);
  // from the rim where it is held (the left hand's; mirrored for the right) to the car
  auto turn = [&](V3 q) { return V3{cr * q.x - nr * s * q.y, nr * q.x + cr * s * q.y, q.z}; };
  auto lean = [&](V3 w) { return V3{std::cos(tilt) * w.x + std::sin(tilt) * w.z, w.y, -std::sin(tilt) * w.x + std::cos(tilt) * w.z}; };
  auto round = [&](V3 q) { return lean({q.x, c * q.y - n * q.z, n * q.y + c * q.z}); };
  a.wrist = hub + lean(held) + round(turn(kWrist));
  const V3 way = a.way = round(turn(kHandWay));
  a.shoulder = eye + V3{kShoulder.x, s * kShoulder.y, kShoulder.z};
  V3 d = a.wrist - a.shoulder;
  float l = len(d);
  // out of comfortable reach the shoulder comes forward (the arm never quite straight), too near it goes back
  const float most = 0.985f * (kUpperArm + kForearm), least = 0.16f;
  if (l > most || l < least) {
    a.shoulder = a.wrist - d * (std::clamp(l, least, most) / std::max(l, 1e-4f));
    d = a.wrist - a.shoulder;
    l = len(d);
  }
  const V3 u = d * (1.f / l);
  const float along = (kUpperArm * kUpperArm - kForearm * kForearm + l * l) / (2.f * l);
  const float out = std::sqrt(std::max(kUpperArm * kUpperArm - along * along, 0.f));
  V3 hang = V3{0.f, 0.05f * s, -1.f};  // elbows hang: forearms nearly side by side (the owner's marks, 2026-12-27)
  hang = norm(hang - u * dot(hang, u));
  // and lift only as the hand comes up to the wheel's top
  const float high = std::clamp((s * n - 0.45f) / 0.55f, 0.f, 1.f), lift = swing > -9.f ? swing : kLiftMost * high * high * (3.f - 2.f * high);
  const V3 aside = cross(u, hang) * s;  // (outwards, for an arm held ahead)
  a.elbow = a.shoulder + u * along + (hang * std::cos(lift) + aside * std::sin(lift)) * out;
  a.bent = std::acos(std::clamp(dot(norm(a.wrist - a.elbow), way), -1.f, 1.f));
  return a;
}

// the hand rolled round the rim as far as spares the wrist, for a little effort of its own. Rolled one way and the other may do as well: it
// is the mean of every roll, the better counting for far more, so that it goes over from one to the other and does not snap
inline ArmPose armPoseAt(int side, V3 eye, V3 hub, float tilt, V3 held, float grip, float swing = -10.f) {
  constexpr int kTries = 12;
  constexpr float kKeen = 12.f;  // (a prior)
  float cost[kTries + 1], least = 1e9f, sum = 0.f, all = 0.f;
  auto at = [&](int k) { return kRollMost * (2.f * float(k) / float(kTries) - 1.f); };
  for (int k = 0; k <= kTries; ++k) {
    const float roll = at(k), b = armPoseHeld(side, eye, hub, tilt, held, grip, roll, swing).bent;
    least = std::min(least, cost[k] = b * b + 0.35f * roll * roll);
  }
  for (int k = 0; k <= kTries; ++k) {
    const float w = std::exp(kKeen * (least - cost[k]));
    sum += w * at(k);
    all += w;
  }
  return armPoseHeld(side, eye, hub, tilt, held, grip, sum / all, swing);
}

// (one arm by itself, near straight ahead. turned: as above; up: where the rim is held, rad above level)
inline ArmPose armPose(int side, V3 eye, V3 hub, float tilt, float rim, float turned, float up = kGripUp, float swing = -10.f) {
  const float grip = float(side) * up + turned;
  return armPoseAt(side, eye, hub, tilt, V3{0.f, std::cos(grip), std::sin(grip)} * (float(side) * rim), grip, swing);
}

}  // namespace race
