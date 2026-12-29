#include "Replay.h"
#include <algorithm>
#include <cmath>

namespace race {

namespace {
// the turn from a to b, as an axis times its angle (rad)
V3 turnBetween(const Quat& a, const Quat& b) {
  Quat q = b.mul(a.conj());
  if (q.w < 0.f) q = {-q.w, -q.x, -q.y, -q.z};
  const V3 v{q.x, q.y, q.z};
  const float s = len(v);
  return s < 1e-6f ? v * 2.f : v * (2.f * std::atan2(s, q.w) / s);
}
constexpr float kSpring = 12.f;  // rad/s: the pull's natural frequency, critically damped. A path's error dies away in a quarter of a second (a prior)
}  // namespace

Replay::Replay(const GhostLap& lap) : lap_(lap) {
  if (lap.empty() || lap.poses().front().gear != CarPose::kUnknown) return;
  // an old recording took its poses a frame late or less, unevenly (at 50 m/s half a metre): smoothed by a parabola over nine of them (Savitzky-Golay), twice
  static constexpr float kFit[5] = {59.f / 231.f, 54.f / 231.f, 39.f / 231.f, 14.f / 231.f, -21.f / 231.f};
  for (int pass = 0; pass < 2; ++pass) {
    const std::vector<CarPose> was = lap_.poses();
    lap_.clear();
    for (size_t i = 0; i < was.size(); ++i) {
      CarPose p = was[i];
      if (i >= 4 && i + 4 < was.size()) {
        p.pos = p.pos * kFit[0];
        for (size_t k = 1; k <= 4; ++k) p.pos = p.pos + (was[i - k].pos + was[i + k].pos) * kFit[k];
      }
      lap_.add(p);
    }
  }
}

float Replay::gaining(float t) const {
  constexpr float d = 0.15f;
  return (len(going(t + d).v) - len(going(t - d).v)) / (2.f * d);
}

Replay::Going Replay::going(float t) const {
  // over two samples each way, so that the recording's own steps are smoothed
  constexpr float h = 1.f / GhostLap::kRate;
  const float end = lap_.duration(), u = std::clamp(t, h, std::max(end - h, h));
  Going g;
  g.at = lap_.at(t);
  const CarPose a = lap_.at(u - h), b = lap_.at(u + h);
  g.v = (b.pos - a.pos) * (0.5f / h);
  g.w = turnBetween(a.rot, b.rot) * (0.5f / h);
  if (t < 0.f) {  // before it: straight on at the speed it began with
    g.at.pos = g.at.pos + g.v * t;
    g.w = {0, 0, 0};
  }
  return g;
}

void Replay::begin(RaceCar& car, float aheadPa) {
  t_ = -kRunUp;
  const Going g = going(t_);
  const V3 f = g.at.rot.rotate({1, 0, 0});
  car.reset(g.at.pos, std::atan2(f.y, f.x));
  car.setVelocity(g.v);
  constexpr float dt = 1e-3f;
  while (t_ < -0.5f * dt) car.step(drive(car, dt), dt, aheadPa);
  t_ = 0.f;
}

RaceInput Replay::drive(RaceCar& car, float dt) {
  t_ += dt;
  const Going g = going(t_);
  const RaceCarSpec& s = car.spec();
  RaceInput in;
  in.clutch = 1.f;
  const float v = dot(g.v, g.at.rot.rotate({1, 0, 0}));
  if (g.at.gear != CarPose::kUnknown) {
    in.steer = g.at.wheel; in.throttle = g.at.throttle; in.brake = g.at.brake; in.handbrake = g.at.handbrake;
    in.low = g.at.low; in.diffLock = g.at.locked;
    gear_ = g.at.gear;
  } else {
    // the force that moved it so, with the air's and the tyres' drag: by the engine, or by the brakes
    const float need = s.mass * (gaining(t_) + 0.15f) + 0.6f * s.cdA * v * v, most = car.peakPowerW() / std::max(std::fabs(v), 8.f);
    in.throttle = std::clamp(need / most, 0.f, 1.f);
    in.brake = std::clamp(-need / (s.mass * 10.f) - 0.05f, 0.f, 1.f);
    in.steer = std::clamp(g.at.steer / (s.maxSteerDeg * 0.01745329f), -1.f, 1.f);
    const auto rpm = [&](int gear) { return std::fabs(v) / s.tyre.radius * car.gearRatio(gear) * 9.549297f; };
    gear_ = std::max(gear_, 1);
    while (car.gearRatio(gear_ + 1) > 0.f && rpm(gear_) > 0.93f * car.redlineRpm()) ++gear_;
    while (gear_ > 1 && rpm(gear_ - 1) < 0.80f * car.redlineRpm()) --gear_;
  }
  if (t_ < 0.f && std::fabs(v) < 2.f) { in.throttle = 0.f; in.brake = 1.f; }  // (from rest: held until it begins)
  in.gear = gear_;
  // the spring, for the car's middle and for its turning
  const V3 off = g.at.pos - car.pos();
  car.addExternalForce((off * (kSpring * kSpring) + (g.v - car.vel()) * (2.f * kSpring)) * s.mass, car.pos());
  const M3 R = car.rot().toMat3();
  const V3 b = s.boxSize;
  const V3 want = R.transpose().mul(turnBetween(car.rot(), g.at.rot) * (kSpring * kSpring) + (g.w - car.angVel()) * (2.f * kSpring));
  // (a box's inertia: near enough for a spring)
  const float k = s.mass / 12.f;
  const V3 torque = R.mul(V3{want.x * k * (b.y * b.y + b.z * b.z), want.y * k * (b.x * b.x + b.z * b.z), want.z * k * (b.x * b.x + b.y * b.y)});
  const float size = len(torque);
  if (size > 1e-3f) {  // (as a pair of forces, a metre each side)
    const V3 way = torque * (1.f / size), arm = norm(cross(way, std::fabs(way.z) < 0.7f ? V3{0, 0, 1} : V3{1, 0, 0})), f = cross(torque, arm) * 0.5f;
    car.addExternalForce(f, car.pos() + arm);
    car.addExternalForce(f * -1.f, car.pos() - arm);
  }
  return in;
}

}  // namespace race
