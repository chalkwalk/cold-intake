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
// a grip held all the way round turns in the hand: by a third of the wheel's turn, from a little thumbs-in at rest (priors, by the joints' ease)
constexpr float kGripTurns = 0.33f, kGripRest = 0.25f;
constexpr float kGripMost = 1.75f;  // rad the hands go round with the wheel; past it the rim is fed through them (a prior)
constexpr V3 kShoulder{-0.045f, 0.190f, -0.240f};  // the left one, from the eye
constexpr V3 kWrist{-0.0756f, -0.0140f, -0.0768f};  // the left one, from the rim where it is held: x ahead, y out, z along the rim (make_driver.py prints it)

constexpr V3 kHandWay{0.6784f, 0.4701f, 0.5646f};  // the left hand's length, wrist to knuckles, on the rim where it is held (make_driver.py: _U)
constexpr float kRollMost = 0.60f;  // rad the hand rolls round the rim to spare the wrist (a prior)
// half way between holds (Handwheel.h) a hand is so far off the wheel, and so far up from the straight way across, m: going over the other
// arm, and coming back under it (the ways that keep the arms clearest of each other over the cars, of a search)
struct HandWay { float off, up; };
constexpr HandWay kReach{0.07f, 0.25f}, kBack{0.04f, -0.19f};
constexpr float kLiftMost = 0.90f;  // rad the elbow swings out and up when its hand is at the wheel's top (a prior)

struct ArmPose {
  V3 shoulder, elbow, wrist, way;  // way: the hand's length, wrist to knuckles
  float grip = 0;  // rad: the hand's place on the rim, turned about the wheel's own axis from level
  float roll = 0;  // rad: turned about the rim itself where it is held
  float bent = 0;  // rad: the wrist, off straight; and what of it is back (extended) and towards the little finger
  float back = 0, little = 0;
  float over = 0;  // rad: the forearm's twist from thumb up, + the palm turned down
  float swing = 0;  // rad: the elbow, out and up from hanging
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
  a.swing = lift;
  // the joints: the hand's palm and thumb with the wrist's bend taken out, then the forearm's twist against its elbow
  const V3 fore = norm(a.wrist - a.elbow);
  a.bent = std::acos(std::clamp(dot(fore, way), -1.f, 1.f));
  const V3 thumb0 = norm(V3{0.f, 0.f, 1.f} - kHandWay * kHandWay.z), palm0 = cross(kHandWay, thumb0);  // (the left hand's, on the rim)
  const V3 axis = cross(way, fore);
  auto straight = [&](V3 q) { const float k = 1.f / std::max(1.f + dot(way, fore), 1e-3f); return q + cross(axis, q) + cross(axis, cross(axis, q)) * k; };
  const V3 palm = straight(round(turn(palm0))), thumb = straight(round(turn(thumb0)));
  const float scale = a.bent / std::max(std::sin(a.bent), 1e-3f);
  a.back = -dot(way, palm) * scale;
  a.little = -dot(way, thumb) * scale;
  const V3 in = norm(cross(a.elbow - a.shoulder, fore)) * s, up = cross(in, fore) * s;  // (the elbow's hinge, towards the body; and the way it bends)
  a.over = std::atan2(-dot(palm, up), dot(palm, in));
  return a;
}

// What a pose asks of the wrist and forearm, 0 at rest. A hand that grips is bent some 20 degrees back; the ends of the joints' ways are
// about 70 back, 80 in, 20 to the thumb, 30 to the little finger, 80 of twist either way (the usual clinical figures); the weights are priors
inline float strain(const ArmPose& a) {
  auto over = [](float x) { return x > 0.f ? x * x : 0.f; };
  const float b = a.back - 0.35f, l = a.little - 0.10f, t = a.over - 0.20f;
  return b * b + 1.5f * l * l + 0.3f * t * t + 8.f * (over(a.back - 1.05f) + over(-a.back - 1.05f)) + 20.f * (over(a.little - 0.45f) + over(-a.little - 0.30f)) + 8.f * over(std::fabs(a.over) - 1.3f);
}

// the hand rolled round the rim as far as spares the arm's joints, for a little effort of its own. Rolled one way and the other may do as
// well: it is the mean of every roll, the better counting for far more, so that it goes over from one to the other and does not snap
inline ArmPose armPoseAt(int side, V3 eye, V3 hub, float tilt, V3 held, float grip, float swing = -10.f) {
  constexpr int kTries = 12;
  constexpr float kKeen = 12.f;  // (a prior)
  float cost[kTries + 1], least = 1e9f, sum = 0.f, all = 0.f;
  auto at = [&](int k) { return kRollMost * (2.f * float(k) / float(kTries) - 1.f); };
  for (int k = 0; k <= kTries; ++k) {
    const float roll = at(k);
    least = std::min(least, cost[k] = strain(armPoseHeld(side, eye, hub, tilt, held, grip, roll, swing)) + 0.35f * roll * roll);
  }
  for (int k = 0; k <= kTries; ++k) {
    const float w = std::exp(kKeen * (least - cost[k]));
    sum += w * at(k);
    all += w;
  }
  return armPoseHeld(side, eye, hub, tilt, held, grip, sum / all, swing);
}

// (one arm by itself. turned: as above; up: where the rim is held, rad above level; slip: how far the hand has turned on it, rad)
inline ArmPose armPose(int side, V3 eye, V3 hub, float tilt, float rim, float turned, float up = kGripUp, float swing = -10.f, float slip = 0.f) {
  const float grip = float(side) * up + turned;
  return armPoseAt(side, eye, hub, tilt, V3{0.f, std::cos(grip), std::sin(grip)} * (float(side) * rim), grip + slip, swing);
}

}  // namespace race
