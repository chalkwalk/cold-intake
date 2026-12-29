#include "DriftDriver.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
float wrap(float a) { return std::remainder(a, 6.2831853f); }
float toward(float x, float y, float d) { return x < y ? std::min(x + d, y) : std::max(x - d, y); }
DriverSkill skillOf(const DriftStyle& d) { DriverSkill k; k.confidence = d.use; k.braking = 0.75f; return k; }
}  // namespace

DriftDriver::DriftDriver(const Track& t, const RaceCar& car, DriftStyle d)
    : track_(t), style_(d), line_(t, driverLineMargin(car.spec(), surface(t.roadSurface()).loose) + d.room, 2.f), grip_(t, line_, car, skillOf(d)) {
  // the line's bend, over 16 m (a car's length either way of what it can feel)
  const int n = int(line_.length() / RacingLine::kStep);
  std::vector<V3> p;
  for (int i = 0; i < n; ++i) p.push_back(grip_.linePoint(float(i) * RacingLine::kStep));
  for (int i = 0; i < n; ++i) {
    const V3 a = p[size_t((i + n - 4) % n)], b = p[size_t(i)], c = p[size_t((i + 4) % n)];
    const float h1 = std::atan2(b.y - a.y, b.x - a.x), h2 = std::atan2(c.y - b.y, c.x - b.x);
    bend_.push_back(wrap(h2 - h1) / std::max(0.5f * (len(b - a) + len(c - b)), 1.f));
  }
}

float DriftDriver::bend(float s) const {
  const int n = int(bend_.size());
  int i = int(std::floor(s / RacingLine::kStep)) % n;
  if (i < 0) i += n;
  return bend_[size_t(i)];
}

RaceInput DriftDriver::drive(const RaceCar& car, float dt) {
  RaceInput in = grip_.drive(car, dt);
  const M3 R = car.rot().toMat3();
  const V3 v = car.vel(), at = car.pos();
  const float speed = std::hypot(v.x, v.y), nose = std::atan2(R.col(0).y, R.col(0).x), way = speed > 2.f ? std::atan2(v.y, v.x) : nose;
  angle_ = wrap(nose - way);
  const float s = track_.query(at.x, at.y).s;

  // how fast the way it goes is turning
  const float turned = wrap(way - way_) / dt;
  way_ = way;
  turning_ += (std::clamp(turned, -2.f, 2.f) - turning_) * std::min(dt / 0.08f, 1.f);

  // the angle the road ahead asks for: the most of what is coming, up to `early` on
  float k = 0;
  for (float t = 0.f; t <= 1.f; t += 0.25f) { const float b = bend(s + speed * style_.early * t); if (std::fabs(b) > std::fabs(k)) k = b; }
  const float share = std::clamp((std::fabs(k) - 0.25f * style_.tight) / (0.75f * style_.tight), 0.f, 1.f);
  const float ask = speed > 7.f ? std::copysign(style_.angle * share, k) : 0.f;
  want_ = toward(want_, ask, 2.2f * dt);

  if (!sliding_ && speed > 7.f && (std::fabs(want_) > 0.2f || std::fabs(angle_) > 0.14f)) { sliding_ = true; calm_ = 0; tug_ = 0; tugWait_ = 0; steer_ = 0; thr_ = in.throttle; brake_ = in.brake; }
  if (!sliding_) { hand_ = toward(hand_, 0.f, 10.f * dt); in.handbrake = hand_; thr_ = toward(thr_, 1.f, 0.6f * dt); in.throttle = std::min(in.throttle, thr_); return in; }

  // how fast the car must turn its way to come to the line some way on
  const float ahead = std::max(0.75f * speed, 8.f);
  const V3 to = grip_.linePoint(s + ahead) - at;
  const float turn = 2.f * speed * std::sin(wrap(std::atan2(to.y, to.x) - way)) / std::max(std::hypot(to.x, to.y), 4.f);
  const float side = std::fabs(want_) > 0.05f ? (want_ > 0.f ? 1.f : -1.f) : angle_ >= 0.f ? 1.f : -1.f, r = car.angVel().z;
  {
    calm_ = std::fabs(want_) < 0.08f && std::fabs(angle_) < 0.10f && std::fabs(r - turn) < 0.25f && std::fabs(turn) < 0.25f ? calm_ + dt : 0.f;
    if (calm_ > 0.15f || speed < 4.f) { sliding_ = false; return in; }
  }
  // (the nose further in when the car runs wide of it, less when it cuts in)
  const float level = std::clamp(std::fabs(want_) / 0.3f, 0.f, 1.f);
  const float lack = std::clamp(side * (turn - turning_), -0.6f, 0.6f);
  const float target = want_ + side * level * std::clamp(style_.path * lack, -0.25f, 0.3f);
  const float miss = target - angle_ - style_.damp * (r - turn);
  // (the slide fading: more and more as anyone steers, for the line)
  const float most = car.gripAccel(speed, believed_) / std::max(speed, 5.f);
  const float line = (1.f - level) * std::clamp(turn / most, -1.f, 1.f);
  steer_ = toward(steer_, std::clamp(style_.gain * miss + line, -1.f, 1.f), 8.f * dt);  // (hands: lock to lock in a quarter of a second)

  // speed: what the bend can be slid at
  const float go = grip_.targetSpeed(s + 0.35f * speed) * (1.f + (style_.slow - 1.f) * level), late = speed - go;
  const float over = side * angle_ - std::fabs(target);  // (past the angle: off it)
  float thr = style_.hold + style_.speed * -late - style_.over * std::max(over, 0.f) - style_.wide * std::max(lack, 0.f) + 0.8f * std::clamp(-over, 0.f, 0.3f) * level;
  // (the bend over: the wheels must stop spinning for the car to go straight again)
  if (std::fabs(want_) < 0.12f) thr = std::min(thr, 0.25f + 2.5f * std::max(0.12f - std::fabs(angle_), 0.f));
  float brk = std::clamp(0.10f * (late - 1.5f), 0.f, 0.6f);
  // the handbrake: when turning in alone does not bring the tail round
  tugWait_ -= dt;
  const bool shy = std::fabs(target) > 0.25f && side * angle_ < 0.35f * std::fabs(target) && speed > 9.f;
  if (tug_ <= 0.f && shy && tugWait_ <= 0.f) tug_ = 0.45f;
  if (tug_ > 0.f) {
    tug_ -= dt;
    if (side * angle_ > 0.55f * std::fabs(target)) tug_ = 0.f;
    if (tug_ <= 0.f) { tug_ = 0.f; tugWait_ = 0.7f; }
    thr = std::min(thr, 0.3f);
  }
  hand_ = toward(hand_, tug_ > 0.f ? 1.f : 0.f, (tug_ > 0.f ? 6.f : 10.f) * dt);
  thr_ = toward(thr_, std::clamp(thr, 0.f, 1.f), 6.f * dt);
  brake_ = toward(brake_, thr > 0.35f ? 0.f : brk, 6.f * dt);

  // the gear that lets the wheels run half as fast again as the road
  const float turnW = std::max(speed, 6.f) * 1.5f / car.spec().tyre.radius * 9.549f;
  int g = std::max(car.gear(), 1);
  auto rpm = [&](int q) { return turnW * std::fabs(car.gearRatio(q)); };
  while (car.gearRatio(g + 1) != car.gearRatio(g) && g < 4 && rpm(g) > 0.95f * car.redlineRpm()) ++g;
  while (g > 1 && rpm(g - 1) < 0.80f * car.redlineRpm()) --g;

  in = RaceInput{};
  in.steer = car.steerFor(steer_);
  in.throttle = car.pedalFor(thr_);
  in.brake = brake_;
  in.handbrake = hand_;
  in.gear = g;
  return in;
}

}  // namespace race
