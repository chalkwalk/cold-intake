#pragma once
// A computer driver who slides the corners (the drift setup), for films: DESIGN §18, "A driver for it".
//
// On the straights they are a Driver like any other, on a line that leaves room for the tail. Into a bend they ask for an angle
// between the nose and the way the car goes, from how the line bends a moment ahead: a tug of the handbrake if turning in does not
// bring it, the throttle to hold the speed the bend can be slid at, and the steering for the angle, which is also what the player's
// steering does in a slide (RaceCar::steerFor and its centring): the same inputs a person has (GOALS A4).
// Every figure in DriftStyle is a prior, found by trying many in the physics on one circuit.
#include "Driver.h"
#include <memory>

namespace race {

struct DriftStyle {
  float angle = 0.537f;     // rad asked for in a bend that is as tight as `tight` or tighter
  float tight = 0.0176f;    // 1/m
  float early = 1.58f;      // s ahead of the bend
  float use = 0.623f;       // confidence in the grip: how fast they go in
  float slow = 1.095f;      // the slide's speed against the grip driver's
  float gain = 6.24f;       // steering for a rad of angle missing
  float damp = 0.259f;      // s: of the car's turning, against the line's
  float hold = 0.592f;      // throttle that holds the slide
  float speed = 0.104f;     // throttle for a m/s missing
  float path = 0.432f;       // rad of angle for a rad/s the car turns too little to keep its line
  float over = 1.168f;       // throttle off for a rad past the angle
  float wide = 0.748f;       // and for a rad/s the car turns too little: tyres that spin less hold it in
  float room = 1.21f;       // m more to the road's edge than a grip driver leaves
};

class DriftDriver {
 public:
  DriftDriver(const Track&, const RaceCar&, DriftStyle = {});
  void setGrip(float g) { grip_.setGrip(believed_ = g); }
  RaceInput drive(const RaceCar&, float dt);
  bool sliding() const { return sliding_; }
  float asked() const { return want_; }   // the angle asked for, + the nose to the left of the way it goes
  float angle() const { return angle_; }  // and had

 private:
  float bend(float s) const;  // the line's curvature (1/m, + left)
  const Track& track_;
  DriftStyle style_;
  RacingLine line_;
  Driver grip_;
  std::vector<float> bend_;
  bool sliding_ = false;
  float believed_ = 1.f, way_ = 0, turning_ = 0;
  float want_ = 0, angle_ = 0, tug_ = 0, tugWait_ = 0, calm_ = 0, thr_ = 0, brake_ = 0, hand_ = 0, steer_ = 0;
};

}  // namespace race
