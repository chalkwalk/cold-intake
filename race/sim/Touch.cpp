#include "Touch.h"
#include <algorithm>
#include <cmath>

namespace race {

void Touch::layOut(float W, float H, bool shifts, bool crawls, bool dark, bool regens) {
  // held upright there is no room for the menu's buttons between the thumbs: they lie above the pedals
  const bool tall = W < 0.8f * H;
  u_ = std::clamp(std::min(W / (tall ? 460.f : 844.f), H / 390.f), 0.7f, 1.8f);
  const float u = u_, edge = 14.f * u, w = 84.f * u, h = 190.f * u, foot = H - edge;
  throttleAt_ = {W - edge - w, foot - h, W - edge, foot};
  brakeAt_ = {throttleAt_.x0 - edge - w, foot - h, throttleAt_.x0 - edge, foot};
  pedalArea_ = {brakeAt_.x0 - 0.5f * edge, foot - h - (tall ? 0.f : 40.f * u), W, H};
  keys_.clear();
  // the hand's column, beside the pedals
  const float cw = 64.f * u, cx = brakeAt_.x0 - edge - cw;
  const auto column = [&](TouchButton b, float bottom, float tall) { keys_.push_back({b, {cx, bottom - tall, cx + cw, bottom}}); return bottom - tall - 8.f * u; };
  float y = column(TouchButton::Handbrake, foot, 58.f * u);
  y = column(regens ? TouchButton::RegenLess : TouchButton::ShiftDown, y, 58.f * u);
  y = column(regens ? TouchButton::RegenMore : TouchButton::ShiftUp, y, 58.f * u);
  // the rest, seldom wanted, left of it
  const float bw = 54.f * u, bh = 38.f * u, gap = 8.f * u;
  middleRight_ = tall ? W - edge : cx - edge;
  const auto row = [&](const std::vector<TouchButton>& all, float bottom) {
    float x = middleRight_ - float(all.size()) * (bw + gap) + gap;
    for (TouchButton k : all) { keys_.push_back({k, {x, bottom - bh, x + bw, bottom}}); x += bw + gap; }
    return bottom - bh - gap;
  };
  middleTop_ = row({TouchButton::Menu, TouchButton::Start, TouchButton::Reset, TouchButton::Camera}, tall ? y : foot);
  std::vector<TouchButton> own;  // what only this car, or this hour, has
  if (crawls) own = {TouchButton::Low, TouchButton::DiffLock, TouchButton::Winch};
  if (!shifts) own.insert(own.begin(), TouchButton::Reverse);
  if (dark) own.push_back(TouchButton::Lamps);
  own.push_back(TouchButton::LookBack);  // (held, so nearest the thumb)
  for (size_t i = 0; i < own.size(); i += 4)  // (four fit beside the steering)
    middleTop_ = row({own.begin() + long(i), own.begin() + long(std::min(i + 4, own.size()))}, middleTop_);
  steerArea_ = {0.f, 0.22f * H, tall ? cx - 0.5f * edge : middleRight_ - 4.f * bw - 3.f * gap - 0.5f * edge, H};
  work();
}

void Touch::down(int64_t id, float x, float y) {
  up(id);
  for (const TouchKey& k : keys_)
    if (k.at.has(x, y)) {
      fingers_.push_back({id, Job::Key, x, y, k.what});
      pressed_.push_back(k.what);
      return;
    }
  if (pedalArea_.has(x, y)) fingers_.push_back({id, Job::Pedals, x, y, {}});
  else if (steerArea_.has(x, y) && !steering_) {
    fingers_.push_back({id, Job::Steer, x, y, {}});
    steering_ = true;
    midX_ = x;
    midY_ = y;
  }
  work();
}

void Touch::move(int64_t id, float x, float y) {
  for (Finger& f : fingers_)
    if (f.id == id) { f.x = x; f.y = y; }
  work();
}

void Touch::up(int64_t id) {
  fingers_.erase(std::remove_if(fingers_.begin(), fingers_.end(), [&](const Finger& f) { return f.id == id; }), fingers_.end());
  work();
}

void Touch::letGo() {
  fingers_.clear();
  pressed_.clear();
  work();
}

void Touch::work() {
  steer_ = throttle_ = brake_ = 0.f;
  steering_ = false;
  for (const Finger& f : fingers_) {
    if (f.job == Job::Steer) {
      steering_ = true;
      // (moved past full, straight ahead comes along behind it: turning back answers at once)
      midX_ = std::clamp(midX_, f.x - travel(), f.x + travel());
      steer_ = std::clamp((f.x - midX_) / travel(), -1.f, 1.f);
    } else if (f.job == Job::Pedals) {
      // (a thumb slid across goes from one pedal to the other; its last tenth of height is full, its lowest none)
      const TouchRect& p = f.x < 0.5f * (brakeAt_.x1 + throttleAt_.x0) ? brakeAt_ : throttleAt_;
      const float h = p.y1 - p.y0, on = std::clamp((p.y1 - 0.08f * h - f.y) / (0.82f * h), 0.f, 1.f);
      float& pedal = &p == &brakeAt_ ? brake_ : throttle_;
      pedal = std::max(pedal, on);
    }
  }
}

bool Touch::held(TouchButton b) const {
  return std::any_of(fingers_.begin(), fingers_.end(), [&](const Finger& f) { return f.job == Job::Key && f.key == b; });
}

std::vector<TouchButton> Touch::pressed() {
  std::vector<TouchButton> p;
  p.swap(pressed_);
  return p;
}

}  // namespace race
