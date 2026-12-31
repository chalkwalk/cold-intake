#pragma once
// A computer driver: drives a RaceCar through the same inputs a person gives
// it (steering through RaceCar::steerFor, throttle, brake, gear), with nothing
// the person lacks (GOALS A4): it reads the road ahead, its own speed and how
// its car is moving, and feels a wheel lock or spin.
//
// The plan: the racing line (RacingLine) and a speed profile along it. Each
// point's cornering speed is where the line's curvature asks for the share of
// the tyres' grip the driver uses (RaceCar::gripAccel, downforce included);
// a backward pass then limits each point to what braking within the grip left
// over from cornering (the friction circle) can reach before the next one.
// This is the quasi-steady-state lap of the literature (e.g. Brayshaw and
// Harrison 2005; Siegler et al. 2000), short of a lap-time optimisation.
//
// The control: pure pursuit on the line (the point a lookahead ahead, which
// grows with speed), its curvature asked of the steering as a share of what
// full input gives; throttle and brake from the speed error against the
// profile a moment ahead; the brake eased while a front wheel locks (a person
// does the same when the car has no ABS); gears near the redline and down
// when the gear below keeps the engine under 78% of it and the rear is not
// locking.
//
// Skill and personality (G11; the owner's list, 2026-12-19): how reliably the
// driver reads the limit of grip (an error in the grip they believe each corner
// has, drawn afresh each lap), how close to what they believe they dare go
// (confidence), how well they judge the braking point (a scatter in the
// braking grip each corner), how exactly they hold the line, how much room
// they leave a car alongside, how readily they try a pass (aggression), and
// how hard they cover the inside when someone is close behind (defence).
// Every value is a prior, set so the reference driver laps cleanly and the
// field races; none gives the computer anything a person lacks.
#include "FineKeys.h"
#include "vehicle/RaceCar.h"
#include "RacingLine.h"
#include "Track.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace race {

struct DriverSkill {
  float line = 2.f;          // 0 keeps to the middle of the road .. 1 the middle, and in to each apex .. 2 the racing line
  float confidence = 0.92f;  // share of the grip they believe there is that corners ask for
  float limitRead = 0.f;     // spread of their error in the grip a corner has (0.1: ±10%)
  float braking = 0.85f;     // share of the grip used for braking
  float brakeJudge = 0.f;    // spread of the braking point (0.1: ±10% in braking grip)
  float wander = 0.f;        // 0 exact .. 1 a slow wander of ±0.6 m off the line
  float passRoom = 1.0f;     // the gap kept to a car alongside (m)
  float aggression = 0.5f;   // 0 waits behind .. 1 dives for any gap
  // racecraft (Racecraft.cpp): how far ahead they think a move through (s), how far out they may be about
  // what it gains (m), and how much of what the air does they reckon with (0 nothing .. 1 all)
  float foresight = 7.f, misjudge = 1.f, airSense = 1.f;
  float defence = 0.3f;      // 0 holds the line .. 1 covers the inside hard
  // drive through the player's fine keys (FineKeys.h: seven levels each for the
  // throttle, brake and steering, and their pedal and hand speeds), as a person
  // at the keyboard must, instead of exact analogue inputs (but it may choose
  // anew every step, far faster than fingers: not a measure of a person's lap)
  bool keys = false;
  // the share of braking points they miss, with nobody near: HEART (Williams 1986), an industrial method for human error, has 0.0004 for a
  // practised task by the well trained, up to eleven times that where time is short (Driver::missedPoint). For racing itself no figures were found
  float slips = 0.f;
  float reaction = 0.25f;    // s from an unexpected knock to doing anything about it
  float tapping = 1.f;       // on the keys: 0 holds the nearest level .. 1 taps between levels as needed
  uint32_t seed = 1;
};

// a car the driver can see: along the track from them (+ ahead), its offset
// from the centre line (+ left) and its speed
// (lapping: it is about to put a lap on them, as blue flags show)
// (and, where known: how it gathers speed, m/s2, what car it is and its engine's peak power, W; else as their own)
struct SeenCar { float ds = 0, lateral = 0, speed = 0, accel = 0; const RaceCarSpec* spec = nullptr; float power = 0; bool lapping = false; };

// how far from the tarmac's edge a driver's racing line keeps the car's centre:
// half its widest track, half a tyre, and 0.4 m to spare; on a loose road
// (Surface.h) up to 0.5 m more, as the car wanders more about its line there
inline float driverLineMargin(const RaceCarSpec& s, float loose = 0.f) {
  return 0.5f * std::max(s.trackF, s.trackR) + 0.5f * 0.3f + 0.4f + 0.5f * loose;
}

// the line this driver keeps in this car
inline RacingLine driverLine(const Track& t, const RaceCarSpec& s, const DriverSkill& k = {}) {
  return RacingLine(t, driverLineMargin(s, surface(t.roadSurface()).loose), k.line);
}

class Driver {
 public:
  Driver(const Track&, const RacingLine&, const RaceCar&, DriverSkill = {});
  // the grip of the road against dry (wet or oily track): rebuilds the profile
  void setGrip(float g);
  // the share of its tyres' nominal friction a car can corner on, 1 for one that reaches 0.93 of it or more
  static float ownGrip(const RaceCarSpec&);
  // the inputs for this step; the car's gear is asked for in in.gear
  RaceInput drive(const RaceCar&, float dt);
  float targetSpeed(float s) const;  // the profile's speed at s on the centre line (m/s)
  V3 linePoint(float s) const;       // the racing line's point at s
  const DriverSkill& skill() const { return skill_; }
  // the cars they can see this step (a window mostly ahead, a little behind)
  void setTraffic(const std::vector<SeenCar>& cars) { seen_ = cars; }
  // how the race stands: their place among n cars, and the share of the distance they have done. Whoever is not
  // leading takes more risk as the end nears, the more the further back (the owner, 2026-12-23)
  void setStanding(int place, int n, float share);
  int slipped() const { return slipped_; }  // braking points missed so far
  bool reacting() const { return frozen_ > 0.f; }  // knocked, and not yet doing anything about it
  float urgency() const { return urgency_; }  // 0 .. 1
  struct Move { float offset = 0, gapT = 0.5f, wait = 0, room = 1.f; bool closeUp = false; };
  const Move& move() const { return move_; }
  float offset() const { return offset_; }  // their move off the racing line now (m)
  // starting in the pit lane: hold this lateral offset (from the centre line)
  // until s = sEnd, then move onto the line over the next 150 m
  void setJoin(float lateral, float sEnd, float sLimit) { joinLat_ = lateral; joinEnd_ = sEnd; joinLimit_ = sLimit; joining_ = true; }

 private:
  const Track& track_;
  const RacingLine& line_;
  DriverSkill skill_;
  float lockAt_ = -0.12f, roadLoose_ = 0.f;  // the slip ratio they ease the brake at
  float grip_ = 1.f, road_ = 1.f;  // (road_: the road surface's grip against tarmac)
  std::vector<V3> pts_;        // the line, every RacingLine::kStep along the centre
  std::vector<float> v_;       // profile speed at each point
  float mu0_ = 0, muLift_ = 0;
  bool jumps_ = false;  // the car is built to land (RaceCarSpec::stopSpeed)
  float ownGrip_ = 1;   // what of the tyres' nominal friction this car can use (ownGrip)
  float loadLoss_ = 0;  // the share of grip a tyre loses for each static load added
  float late_ = 0.f;            // still to go of a braking point missed (s)
  bool toBrake_ = false;       // on the way to one
  int slipped_ = 0;
  uint32_t points_ = 0;
  void missedPoint(float s, float v, float profile);
  float errI_ = 0;             // the line error, integrated (m·s)
  float hands_ = 0.f;           // the steering they hold, as it was last asked for
  float brakeEase_ = 1.f;      // eased while a wheel locks
  float wanderT_ = 0, wanderPhase_[3] = {0, 0, 0};
  std::vector<SeenCar> seen_;
  float offset_ = 0;           // off the line, to pass, defend or make room (m)
  bool joining_ = false;
  float joinLat_ = 0, joinEnd_ = 0, joinLimit_ = 0;
  float lastS_ = -1;
  int lapCount_ = 0;
  int gear_ = 1;
  FineControls fine_;  // (skill.keys)
  float tapT_ = 0, tapB_ = 0, tapS_ = 0;
  float stuck_ = 0, recover_ = 0, recoverSteer_ = 0;
  float damageSeen_ = 1.f;  // the worst of the car's damage to grip, as last planned for  // going nowhere; backing out  // what the last key choice left over
  float shiftWait_ = 0;
  void buildProfile();
  RaceInput decide(const RaceCar&, float dt);
  // a knock no tyre could give: felt, and for their reaction time the hands and feet stay where they were
  bool knocked(const RaceCar&, float dt);
  V3 feltVel_{};
  float feltYaw_ = 0, jolt_ = 0, twist_ = 0, frozen_ = 0, alert_ = 0;
  bool felt_ = false;
  RaceInput held_;
  float bySide_ = 0;  // letting a car that laps them by: the side they keep to
  // racecraft: the move chosen, looked at afresh every third of a second
  Move move_;
  float urgency_ = 0, nerve_ = 0, think_ = 0;  // (nerve_: the urgency the plan was last drawn for)
  uint32_t thoughts_ = 0;
  std::vector<float> curv_, turn_;  // the line's curvature at each point, and the road's own (+ to the left), 1/m
  float turnAt(float s) const;
  float tightest(float s, float v, float over = 2.5f) const;  // the tightest their line gets in the next `over` s (1/m)
  float offLine(float s, float v, float offset) const;  // the share of the line's speed good this far off it
  void think(const RaceCar&, float s, float lateral, float v, float care);
};

}  // namespace race
