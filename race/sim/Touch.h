#pragma once
// Driving with the thumbs, on a telephone or a tablet (DESIGN 16.55). The left thumb steers: where it comes down is
// straight ahead, and how far it is moved sideways is how far the driver steers. The right thumb works the pedals: how high up a pedal
// it rests is how far down that is pressed. Buttons lie between. Lengths are in the window's points (some 160 to the inch on
// a telephone), so the travel is a thumb's own on any screen. No SDL here: main hands the fingers over, the HUD draws what this holds.
// The sizes and the travel are priors, set by a thumb's reach.
#include <cstdint>
#include <vector>

namespace race {

struct TouchRect {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

enum class TouchButton { Handbrake, ShiftUp, ShiftDown, Reverse, Menu, Camera, LookBack, Reset, Start, Low, DiffLock, Winch, Lamps, RegenLess, RegenMore };
struct TouchKey { TouchButton what; TouchRect at; };

class Touch {
 public:
  // where all lies in a window of this size, wide or tall; shifts: the gears are the player's alone (if not they change by themselves,
  // + and - beside the pedals overrule them, and reverse has a button); crawls: a car with a low range, a lock and a winch;
  // dark: its headlamps are lit; regens: an electric car whose gears are not the player's (+ and - are its regeneration's)
  void layOut(float width, float height, bool shifts, bool crawls, bool dark = false, bool regens = false);
  void down(int64_t finger, float x, float y);
  void move(int64_t finger, float x, float y);
  void up(int64_t finger);
  void letGo();  // all fingers off (into the menu, or the page left)

  float steer() const { return steer_; }  // -1 full left .. +1 full right
  float throttle() const { return throttle_; }
  float brake() const { return brake_; }
  bool handbrake() const { return held(TouchButton::Handbrake); }
  bool lookBack() const { return held(TouchButton::LookBack); }
  bool held(TouchButton) const;
  std::vector<TouchButton> pressed();  // since last asked

  float unit() const { return u_; }  // the layout's scale
  bool steering() const { return steering_; }
  float steerX() const { return midX_; }  // where the thumb's straight ahead is
  float steerY() const { return midY_; }
  float travel() const { return 62.f * u_; }  // from there to full
  const TouchRect& steerArea() const { return steerArea_; }
  const TouchRect& throttlePedal() const { return throttleAt_; }
  const TouchRect& brakePedal() const { return brakeAt_; }
  const std::vector<TouchKey>& keys() const { return keys_; }
  float middleTop() const { return middleTop_; }      // the buttons between the thumbs reach up to here,
  float middleRight() const { return middleRight_; }  // and right to here

 private:
  enum class Job { Steer, Pedals, Key };
  struct Finger { int64_t id; Job job; float x, y; TouchButton key; };
  void work();
  std::vector<Finger> fingers_;
  std::vector<TouchKey> keys_;
  std::vector<TouchButton> pressed_;
  TouchRect steerArea_, pedalArea_, throttleAt_, brakeAt_;
  float u_ = 1, midX_ = 0, midY_ = 0, steer_ = 0, throttle_ = 0, brake_ = 0, middleTop_ = 0, middleRight_ = 0;
  bool steering_ = false;
};

}  // namespace race
