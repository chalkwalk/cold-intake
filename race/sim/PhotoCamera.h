#pragma once
// The photographer's camera (photo mode): stood anywhere round the car while everything stands still. Where it stands is an angle round the car, an angle up, and
// a distance; where it looks is the car's middle, moved across the picture and up; and a lens, in millimetres on 36 x 24 film, as photographers give it.
#include "vehicle/Math.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace race {

class PhotoCamera {
 public:
  static constexpr float kNear = 1.2f, kFar = 60.f;     // m from the point looked at
  static constexpr float kWide = 18.f, kLong = 300.f;   // mm
  static constexpr float kFoot = 0.12f;                 // m: no nearer the ground
  using Ground = std::function<float(float x, float y)>;

  // from where another camera stands (eye), with its picture's height in degrees; car: its middle
  void begin(V3 car, V3 eye, float fovYDeg) {
    car_ = car;
    aim_ = {0, 0, 0};
    const V3 d = eye - car;
    const float across = std::hypot(d.x, d.y);
    round_ = std::atan2(d.y, d.x);
    up_ = std::clamp(std::atan2(d.z, across), kLow, kHigh);
    off_ = std::clamp(len(d), 3.5f, kFar);
    mm_ = std::clamp(0.5f * kHigh24 / std::tan(0.5f * fovYDeg * 0.0174532925f), kWide, kLong);
  }
  void turn(float round, float up) { round_ = std::remainder(round_ + round, 6.2831853f); up_ = std::clamp(up_ + up, kLow, kHigh); }
  void nearer(float by) { off_ = std::clamp(off_ * std::exp(-by), kNear, kFar); }  // 0.1: a tenth
  void longer(float by) { mm_ = std::clamp(mm_ * std::exp(by), kWide, kLong); }
  // the point looked at, moved across the picture and up, as a share of the picture's height
  void aim(float right, float up) {
    const float h = 2.f * off_ * std::tan(0.5f * fovYDeg() * 0.0174532925f);
    aim_ = aim_ + V3{-std::sin(round_), std::cos(round_), 0.f} * (right * h) + V3{0, 0, up * h};
    if (const float l = len(aim_); l > kStray) aim_ = aim_ * (kStray / l);
  }
  float lens() const { return mm_; }
  // the lens's opening, as photographers give it (its focal length over this): 0, everything sharp
  float stop() const { return kStops[stop_]; }
  void nextStop(int by = 1) { stop_ = (stop_ + by + kStopCount) % kStopCount; }
  // A thin lens, focused on the point looked at: what lies at distance d is spread over a disc of radius spread() * |1 - focus / d|, as a share of the
  // picture's height (f^2 / (N (s - f)) is the disc's width on the film for a point far off)
  float spread() const {
    const float s = 1000.f * off_;
    return stop() > 0.f ? 0.5f * mm_ * mm_ / (stop() * (s - mm_)) / kHigh24 : 0.f;
  }
  float distance() const { return off_; }
  // (a 16:9 picture as wide as the film: 20.25 mm high)
  float fovYDeg() const { return 2.f * std::atan(0.5f * kHigh24 / mm_) / 0.0174532925f; }
  V3 at() const { return car_ + aim_; }
  V3 eye(const Ground& ground) const {
    V3 e = at() + V3{std::cos(round_) * std::cos(up_), std::sin(round_) * std::cos(up_), std::sin(up_)} * off_;
    e.z = std::max(e.z, ground(e.x, e.y) + kFoot);
    return e;
  }

 private:
  static constexpr int kStopCount = 7;
  static constexpr float kStops[kStopCount] = {0.f, 11.f, 8.f, 5.6f, 4.f, 2.8f, 1.8f};
  int stop_ = 0;
  static constexpr float kHigh24 = 36.f * 9.f / 16.f;  // mm of film in the picture's height
  static constexpr float kLow = -0.25f, kHigh = 1.5f;  // rad up from the level
  static constexpr float kStray = 6.f;                 // m the point looked at may leave the car's middle
  V3 car_, aim_;
  float round_ = 0.f, up_ = 0.2f, off_ = 6.f, mm_ = 50.f;
};

}  // namespace race
