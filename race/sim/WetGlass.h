#pragma once
// Rain on the car's glass and the wipers that clear it (DESIGN §17.7). No SDL or GL.
//
// Windscreen: the outer surface of a body's front glass, read off its model, as heights over a plane: u to the left, v up
// the slope, h outwards. Two wipers are fitted to it: spindles under its lower edge as on left-hand-drive cars (the
// driver's towards their side, the other in the middle, both blades resting towards the passenger), each blade as long
// and sweeping as far as wipes the most without leaving the glass (at most 0.65 m: a common length).
//
// WetGlass: how much rain each window has caught, how far drops have run, and where the wipers are.
//  - A window catches rain by how it meets the falling drops, 6.5 m/s down and the car's own speed ahead.
//  - The wipers turn as a crank turns them. Two speeds, as FMVSS 104 asks (at least 20 a minute and 45, 15 apart); 54 is
//    a 2018 car's slower one as measured for it (NHTSA TRTR-645448). Which one is on goes by what the screen catches, as
//    a rain sensor's does. The faster (70), when it is chosen, and three more wipes once the rain has stopped: priors.
//  - Drops run down, or with the air once it outweighs them, near 12 m/s; how fast they go: priors.
#include "vehicle/Math.h"
#include <vector>

namespace race {

struct CarPart;

struct WiperFit {
  float u = 0, v = 0;           // the spindle
  float inner = 0, reach = 0;   // the blade's ends, from it
  float rest = 0, top = 0;      // rad from pointing at the passenger (-u), up the glass
};

class Windscreen {
 public:
  Windscreen() = default;
  explicit Windscreen(const CarPart& glass);
  bool fitted() const { return !h_.empty() && wiper[0].reach > 0.f; }
  bool on(float u, float v) const;     // this point is glass
  float height(float u, float v) const;  // of its outer face over the plane (the nearest glass's, off it)
  V3 at(float u, float v, float off = 0.f) const { return org + V3{0, 1, 0} * u + up * v + out * (height(u, v) + off); }
  V3 org{}, up{}, out{};  // the model's frame: the middle of its lower edge, up its slope, outwards
  float wide = 0, tall = 0;  // half its width; its length up the slope
  WiperFit wiper[2];
  // both wipers with their arms, 12 floats a vertex as a CarPart's; swept: 0 at rest .. 1 at the top
  void blades(float swept, std::vector<float>& verts) const;

 private:
  static constexpr int kU = 96, kV = 56;
  std::vector<float> h_;  // (kNone: no glass)
  void fit();
};

class WetGlass {
 public:
  static constexpr float kFall = 6.5f;  // m/s, a 2 mm drop's
  enum Pane { Front, Side, Rear, kPanes };
  // `screen`: its slope (Windscreen::out); mmH: the rain; air: m/s past the car
  void step(float dt, float mmH, float air, V3 screen);
  void soak(float seconds);  // as if it had rained this long already
  // seconds of 6 mm/h rain on level ground that each pane has caught, and how fast it is catching it
  float caught(Pane p) const { return caught_[p]; }
  float rate(Pane p) const { return rate_[p]; }
  float ran(Pane p, bool withTheAir) const { return ran_[p][withTheAir]; }  // m drops have gone
  float drying() const { return wet_; }  // 1 wet .. 0 dried off
  float swept() const;       // 0 at rest .. 1 at the top
  float phase() const { return phase_; }     // rad, 0 at rest, pi at the top
  float turning() const { return turning_; }  // rad/s
  float idle() const { return idle_; }  // s at rest before this wipe
  float sweepRate() const;  // d swept / dt
  static float catching(V3 out, float air);  // a pane's share, against level ground's

 private:
  float caught_[kPanes] = {}, rate_[kPanes] = {}, ran_[kPanes][2] = {};
  float wet_ = 0, phase_ = 0, turning_ = 0, idle_ = 1e4f, after_ = 0;
};

}  // namespace race
