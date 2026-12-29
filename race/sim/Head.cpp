#include "Head.h"
#include "Airbag.h"
#include "vehicle/Damage.h"
#include "Track.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kTau = 6.2831853f;
constexpr float kFore = 2.0f * kTau, kSide = 1.7f * kTau, kUp = 4.5f * kTau;  // rad/s
constexpr float kForeDamp = 0.5f, kSideDamp = 0.5f, kUpDamp = 0.7f;  // (0.7: a peak of about 1.25; the others priors)
constexpr float kBelt = 0.12f;      // m of sway before the belt has the chest (a prior)
constexpr float kBeltHold = 2500.f;  // 1/(m s²): the belt pulls with the square of the way past that, for about 0.4 m at 48 km/h
constexpr float kBagHold = 700.f, kBagSlow = 45.f;  // 1/s², 1/s: the bag against the head, for 0.27 m at 48 km/h (Forman et al. 2006)
constexpr float kEven = 160.f;      // m/s²: what the seat follows as it comes; more is a blow, and spread over its crush
constexpr float kHips = 0.70f;      // m from the hips to the eye: the head dips as the body swings forward
constexpr float kTurnW = 6.f;       // rad/s: how the head settles on where it looks (its lag, 2/kTurnW, is made up in into())
float wrap(float a) { return std::remainder(a, kTau); }

// one way: a spring to rest, a belt past kBelt, a stop at either end
void sway(float& x, float& v, float a, float w, float damp, float lo, float hi, float dt) {
  float f = -a - w * w * x - 2.f * damp * w * v;
  if (std::fabs(x) > kBelt) { const float o = std::fabs(x) - kBelt; f -= std::copysign(kBeltHold * o * o, x); }
  v += f * dt;
  x += v * dt;
  if (x > hi) { x = hi; v = std::min(v, 0.f) - 0.15f * std::max(v, 0.f); }
  if (x < lo) { x = lo; v = std::max(v, 0.f) - 0.15f * std::min(v, 0.f); }
}
}  // namespace

HeadRoom headRoom(V3 eye, V3 wheel, bool openWheels) {
  HeadRoom r;
  r.wheel = wheel.x - eye.x;
  r.fore = std::clamp(wheel.x - eye.x - 0.18f, 0.10f, 0.50f);
  if (openWheels) { r.fore = std::min(r.fore, 0.20f); r.side = 0.03f; r.back = 0.02f; r.up = 0.04f; r.down = 0.04f; }
  return r;
}

void Head::step(V3 v, const M3& car, const HeadRoom& room, float dt, float bag) {
  if (!have_) { seat_ = v; have_ = true; return; }
  if (!finite(v)) return;
  V3 push = v - seat_;
  const float behind = len(push);
  if (behind > kEven * dt) {
    most_ = std::max(most_, std::max(kEven, 0.5f * behind * behind / std::max(Damage::crushFor(behind), 0.05f)));
    push = push * std::min(1.f, most_ * dt / behind);
  } else most_ = 0.f;
  seat_ += push;
  const M3 T = car.transpose();
  // what the seat pushes with, beyond holding the head up on the level: a slope or a banking leans on it too
  V3 a = T.mul(push / dt + V3{0, 0, 9.81f}) - V3{0, 0, 9.81f};
  // the bag: firm until the head has pressed the gas out of it
  const float firm = Airbag::full(bag) * (1.f - Airbag::slack(bag));
  const float into = at_.x - (room.wheel - Airbag::kDeep * Airbag::full(bag) - Airbag::kFace);
  if (firm > 0.f && into > 0.f) a.x += firm * std::max(kBagHold * into + kBagSlow * vel_.x, 0.f);
  sway(at_.x, vel_.x, a.x, kFore, kForeDamp, -room.back, room.fore, dt);
  sway(at_.y, vel_.y, a.y, kSide, kSideDamp, -room.side, room.side, dt);
  sway(at_.z, vel_.z, a.z, kUp, kUpDamp, -room.down, room.up, dt);
}

void Head::look(float want, float dt) {
  want = std::clamp(want, -kMostYaw, kMostYaw);
  for (float left = dt; left > 0.f; left -= 0.005f) {
    const float h = std::min(left, 0.005f);
    yawVel_ += (kTurnW * kTurnW * (want - yaw_) - 2.f * kTurnW * yawVel_) * h;
    yawVel_ = std::clamp(yawVel_, -kSlew, kSlew);
    yaw_ += yawVel_ * h;
  }
}

float Head::into(const Track& t, float s, float speed, float grip) {
  if (speed < 1.f) return 0.f;
  const float L = t.length();
  const float at = s + speed * (kLead + 2.f / kTurnW), half = std::max(0.25f * speed, 4.f);
  auto heading = [&](float q) { q = std::fmod(q, L); return t.heading(q < 0.f ? q + L : q); };
  const float bend = wrap(heading(at + half) - heading(at - half)) / (2.f * half);
  // (by then slowed to what the bend can be taken at)
  const float rate = std::min(speed * std::fabs(bend), std::sqrt(std::max(grip, 0.f) * std::fabs(bend)));
  return std::copysign(std::min(kPerRate * rate, kMostYaw), bend);
}

void LookBack::step(int gear, float forward, float dt) {
  const bool other = on_ ? gear >= 0 : gear < 0 && forward < -0.3f;
  held_ = other ? held_ + dt : 0.f;
  if (held_ > (on_ ? kReturn : kWait)) { on_ = !on_; held_ = 0.f; }
  for (float left = dt; left > 0.f; left -= 0.005f) {
    const float h = std::min(left, 0.005f);
    vel_ += (kTurnW * kTurnW * ((on_ ? 1.f : 0.f) - share_) - 2.f * kTurnW * vel_) * h;
    share_ = std::clamp(share_ + vel_ * h, 0.f, 1.f);
  }
}

V3 Head::offset() const {
  const float f = std::max(at_.x, 0.f);
  return {at_.x, at_.y, at_.z - 0.5f * f * f / kHips};
}
float Head::pitch() const { return 1.5f * std::max(at_.x - kBelt, 0.f); }
float Head::roll() const { return -1.5f * std::copysign(std::max(std::fabs(at_.y) - kBelt, 0.f), at_.y); }

}  // namespace race
