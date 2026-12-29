#pragma once
// Points for sliding, in the drift setup: how far the car is turned from the way it is going,
// how fast it goes, and swinging from one side to the other without letting go. A slide counts
// when it is caught; spun, off the road or into something, it is lost. As the sport's judges
// weigh angle, line and speed; the figures are this game's rules, not measurements.
#include <algorithm>
#include <cmath>

namespace race {

class DriftScore {
 public:
  enum class End { None, Banked, Spun, Off, Hit };
  static constexpr float kStart = 0.21f, kHold = 0.14f, kSpun = 1.75f;  // 12, 8 and 100 degrees
  static constexpr float kFull = 1.05f;    // no more points beyond 60 degrees
  static constexpr float kSlowest = 8.f;   // m/s
  static constexpr float kGrace = 0.6f;    // s with less angle than kHold before it is over: a swing across passes through straight

  // each frame: the car's speed forward and to its left (m/s), whether it is on the road, and whether
  // it hit something
  void update(float fwd, float left, bool onRoad, bool hit, float dt) {
    since_ += dt;
    const float v = std::hypot(fwd, left), angle = v > 1.f ? std::atan2(left, fwd) : 0.f, a = std::fabs(angle);
    if (!on_) {
      if (a > kStart && a < 1.4f && v > kSlowest && onRoad && !hit) {
        on_ = true;
        points_ = straight_ = 0.f;
        swings_ = 0;
        side_ = angle > 0.f ? 1 : -1;
      }
      angle_ = 0.f;
      if (!on_) return;
    }
    angle_ = angle;
    if (hit) return over(End::Hit);
    if (a > kSpun || (v < 0.5f * kSlowest && a > kStart)) return over(End::Spun);
    if (!onRoad) return over(End::Off);
    if (a > kStart && (angle > 0.f ? 1 : -1) != side_) { side_ = -side_; ++swings_; }
    straight_ = a < kHold || v < kSlowest ? straight_ + dt : 0.f;
    if (straight_ > kGrace) return over(End::Banked);
    if (a >= kHold) points_ += 100.f * (std::min(a, kFull) / 0.52f) * (v / 20.f) * times() * dt;  // (100 a second at 30 degrees and 72 km/h)
  }
  // a zone filled or a clip passed (DriftZones): a full zone is worth 3 s of a slide at 30 degrees and 72 km/h, so that the line can
  // earn about what the angle does, as judges weigh them (40 points each); a clip half that. The slide it was done in carries it
  void zone(float share, bool clip) {
    const float worth = (clip ? 150.f : 300.f) * share;
    if (on_) points_ += worth * times();
    else if (last_ == End::Banked && since_ < 3.f) { points_ += worth; total_ += worth; best_ = std::max(best_, points_); }
  }
  void reset() { *this = DriftScore(); }

  bool on() const { return on_; }
  float points() const { return points_; }          // this slide's, or the last one's
  float angle() const { return angle_; }            // rad, + the nose to the right of the way it goes
  float times() const { return std::min(1.f + 0.5f * float(swings_), 4.f); }
  float best() const { return best_; }              // the best slide banked
  float total() const { return total_; }            // all of them
  End last() const { return last_; }                // how the last one ended
  float sinceEnd() const { return since_; }         // s ago

 private:
  void over(End e) {
    on_ = false;
    since_ = 0.f;
    last_ = points_ >= 20.f ? e : End::None;  // (a twitch is no slide)
    if (e == End::Banked) { total_ += points_; best_ = std::max(best_, points_); }
  }
  bool on_ = false;
  int side_ = 1, swings_ = 0;
  float points_ = 0, straight_ = 0, angle_ = 0, best_ = 0, total_ = 0, since_ = 1e9f;
  End last_ = End::None;
};

}  // namespace race
