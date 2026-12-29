#pragma once
// The person at the wheel (DESIGN 16.57): where their arms are, from the car's own eye point and steering wheel. The parts are
// race/assets/make_driver.py's (driver.glb), whose frames and lengths these are. All in the car's model frame. No GL here.
#include "Handwheel.h"
#include "vehicle/Math.h"
#include <algorithm>
#include <cmath>

namespace race {

constexpr float kUpperArm = 0.186f * 1.75f, kForearm = 0.146f * 1.75f;  // Drillis and Contini's shares of a 1.75 m person's height
constexpr float kGripUp = 0.31f;    // rad above level that the rim is held (just over the spokes: a quarter to three)
constexpr float kGripUpFormula = -0.12f;  // and an open-wheeler's short upright grips, the thumbs at their tops
constexpr float kGripMost = 1.75f;  // rad the hands go round with the wheel; past it the rim is fed through them (a prior)
constexpr V3 kShoulder{-0.045f, 0.190f, -0.240f};  // the left one, from the eye
constexpr V3 kWrist{-0.0756f, -0.0140f, -0.0768f};  // the left one, from the rim where it is held: x ahead, y out, z along the rim (make_driver.py prints it)

constexpr V3 kHandWay{0.6784f, 0.4701f, 0.5646f};  // the left hand's length, wrist to knuckles, on the rim where it is held (make_driver.py: _U)
constexpr float kRollMost = 0.60f;  // rad the hand rolls round the rim to spare the wrist (a prior)
constexpr float kHandOff = 0.10f, kHandIn = 0.30f;  // half way across the wheel (Handwheel.h) a hand is so far off it, m, and so much of its radius nearer the middle (priors)
constexpr float kLiftMost = 0.90f;  // rad the elbow swings out and up when its hand is at the wheel's top (a prior)

struct ArmPose {
  V3 shoulder, elbow, wrist;
  float grip = 0;  // rad: the hand's place on the rim, turned about the wheel's own axis from level
  float roll = 0;  // rad: turned about the rim itself where it is held
  float bent = 0;  // rad: the wrist, off straight
  float off = 0, rim = 0;  // m: the hand off the wheel towards the driver, and from its middle
};

// side: 1 left, -1 right; hub, tilt (rad, its top away from the driver) and rim (radius to the rim's middle): the steering wheel's;
// grip: ArmPose's (the wheel turned so far, rad, as Mat4's x rotation, takes a hand that holds it along); roll: the hand's
// free: 0 on the rim .. 1 half way across
inline ArmPose armPoseHeld(int side, V3 eye, V3 hub, float tilt, float rim, float grip, float roll, float free) {
  const float s = float(side);
  ArmPose a;
  a.grip = grip;
  a.off = kHandOff * free;
  a.rim = rim * (1.f - kHandIn * free);
  a.roll = roll;
  const float c = std::cos(a.grip), n = std::sin(a.grip), cr = std::cos(roll), nr = std::sin(roll);
  // from the rim where it is held (the left hand's; mirrored for the right) to the car
  auto turn = [&](V3 q) { return V3{cr * q.x - nr * s * q.y, nr * q.x + cr * s * q.y, q.z}; };
  auto round = [&](V3 q) {
    const V3 w{q.x, c * q.y - n * q.z, n * q.y + c * q.z};
    return V3{std::cos(tilt) * w.x + std::sin(tilt) * w.z, w.y, -std::sin(tilt) * w.x + std::cos(tilt) * w.z};
  };
  a.wrist = hub + round(turn(kWrist) + V3{-a.off, s * a.rim, 0.f});
  const V3 way = round(turn(kHandWay));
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
  const float high = std::clamp((s * n - 0.45f) / 0.55f, 0.f, 1.f), lift = kLiftMost * high * high * (3.f - 2.f * high);
  V3 aside = cross(u, hang);
  if (aside.y * s < 0.f) aside = aside * -1.f;
  a.elbow = a.shoulder + u * along + (hang * std::cos(lift) + aside * std::sin(lift)) * out;
  a.bent = std::acos(std::clamp(dot(norm(a.wrist - a.elbow), way), -1.f, 1.f));
  return a;
}

// the hand rolled round the rim as far as spares the wrist, for a little effort of its own
inline ArmPose armPoseAt(int side, V3 eye, V3 hub, float tilt, float rim, float grip, float free = 0.f) {
  constexpr int kTries = 12;
  float cost[kTries + 1];
  int best = 0;
  auto at = [&](float k) { return kRollMost * (2.f * k / float(kTries) - 1.f); };
  for (int k = 0; k <= kTries; ++k) {
    const float roll = at(float(k)), b = armPoseHeld(side, eye, hub, tilt, rim, grip, roll, free).bent;
    cost[k] = b * b + 0.35f * roll * roll;
    if (cost[k] < cost[best]) best = k;
  }
  float k = float(best);
  if (best > 0 && best < kTries) {
    const float a = cost[best - 1], b = cost[best], c = cost[best + 1];
    k += std::clamp(0.5f * (a - c) / std::max(a - 2.f * b + c, 1e-6f), -0.5f, 0.5f);
  }
  return armPoseHeld(side, eye, hub, tilt, rim, grip, at(k), free);
}

// both hands kept where they took it, as a single-seater's are. turned: as above; up: where the rim is held, rad above level
inline ArmPose armPose(int side, V3 eye, V3 hub, float tilt, float rim, float turned, float up = kGripUp) {
  return armPoseAt(side, eye, hub, tilt, rim, float(side) * up + std::clamp(turned, -kGripMost, kGripMost));
}

// hand over hand; turn: the wheel's, rad, + left; hurry: 0 .. 1, how briskly it is turned (held still half way across, a hand rests on the rim)
inline ArmPose armPoseOver(int side, V3 eye, V3 hub, float tilt, float rim, float turn, float hurry) {
  const HandPair h = handsOn(turn, 1.5707963f - kGripUp);
  const Hand& q = side > 0 ? h.left : h.right;
  return armPoseAt(side, eye, hub, tilt, rim, side > 0 ? 1.5707963f - q.at : -1.5707963f - q.at, q.free * (0.3f + 0.7f * hurry));
}

}  // namespace race
