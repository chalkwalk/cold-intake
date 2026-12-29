#pragma once
// The driver's head: where the eye goes in the cockpit view (DESIGN §16.40).
//
// Thrown about: the head is a mass on the neck, the belts and the seat, moved by what the car does under it. Each way it
// is a spring and damper, with a stop at the end. Sources:
//  - up and down: seat to head, the peak is at 4 to 6 Hz and small, about 1.25 (published medians for seated people);
//  - fore and aft about 2 Hz, sideways about 1 Hz for people sitting passively (the same studies). Volunteers riding as
//    passengers go up to 150 mm sideways in a 0.6 g lane change (Ghaffari 2018), about 200 mm forward braking at 1.1 g;
//  - a driver sees it coming and holds the wheel: stiffer sideways than that (1.7 Hz: a prior);
//  - in a 48 km/h crash a belted head goes 0.3 to 0.6 m forward (sled tests, Forman et al. 2006), here to the wheel.
// The eyes hold their aim while the head sways, so the view turns only in a blow (how far: priors).
//
// Looking into a turn: a racing driver's head angle follows the rate at which the car will be turning 0.9 s later,
// 50 degrees for 60 degrees a second, and reaches 45 in a hairpin (Land & Tatler 2001, Current Biology 11:1215). So it is
// the road ahead that turns it, not the steering: a tap on a key moves nothing.
// No SDL or GL.
#include "vehicle/Math.h"

namespace race {

class Track;

struct HeadRoom {
  float fore = 0.42f, back = 0.08f, side = 0.20f, up = 0.06f, down = 0.07f;  // m from where the head rests
  float wheel = 0.60f;  // to the steering wheel's hub
};
// a closed car's from the eye to the wheel (0.18 m of face and arm's reach left); an open racing car's between the
// pads round the helmet, on a harness
HeadRoom headRoom(V3 eye, V3 steeringWheel, bool openWheels);

class Head {
 public:
  static constexpr float kLead = 0.9f;             // s, head before car (Land & Tatler)
  static constexpr float kPerRate = 50.f / 60.f;   // s: degrees of head for a degree a second of the car
  static constexpr float kShare = 2.f / 3.f;       // of that angle, in the game: the whole of it looked too far on a screen (the owner)
  static constexpr float kMostYaw = 0.785f;        // 45 degrees
  static constexpr float kSlew = 0.70f;            // rad/s: the fastest it turned (into the hairpin, from the paper's figure)
  void reset() { *this = Head{}; }
  // the car over dt: the velocity of the head's place in it, and its attitude
  // `bag`: seconds since the airbag fired (below 0: it has not). The physics stops a car at a wall in a few
  // milliseconds; the seat goes on with the crush (Damage::crushFor), at an even deceleration
  void step(V3 velWorld, const M3& car, const HeadRoom&, float dt, float bag = -1.f);
  // turned towards `want` (rad, + left): smoothly, and never faster than kSlew
  void look(float want, float dt);
  // the angle to look at from s along the track at this speed (m/s), the car able to corner at `grip` m/s²
  static float into(const Track&, float s, float speed, float grip);
  V3 offset() const;      // of the eye, car frame (m)
  float yaw() const { return yaw_; }
  float pitch() const;    // + down
  float roll() const;     // + to the right
 private:
  V3 at_{0, 0, 0}, vel_{0, 0, 0}, seat_{0, 0, 0};
  float most_ = 0;  // m/s², while the seat catches up with the car
  bool have_ = false;
  float yaw_ = 0, yawVel_ = 0;
};

// Going backwards: the driver looks over the shoulder and out of the back window, and the chase camera swings round to the
// front of the car. Once in reverse and rolling back, not at a touch of the gear; ahead again as soon as a gear is.
// (How long it waits, how fast it turns, and the lean are priors.)
class LookBack {
 public:
  static constexpr float kWait = 0.35f, kReturn = 0.20f;  // s in reverse and rolling, and out of it
  static constexpr float kTurnW = 5.f;                    // rad/s: round in about a second
  static constexpr float kYaw = 2.97f;                    // rad: 170 degrees, neck, back and eyes together
  static constexpr float kLean = 0.20f;                   // m towards the middle of the car, clear of the headrest
  void reset() { *this = LookBack{}; }
  void step(int gear, float forward, float dt);  // forward: m/s, + ahead
  bool on() const { return on_; }
  float share() const { return share_; }  // 0 ahead .. 1 behind
 private:
  bool on_ = false;
  float held_ = 0, share_ = 0, vel_ = 0;
};

}  // namespace race
