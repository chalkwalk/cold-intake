#pragma once
// The people beside the track: where they stand, what they do, and how they keep out of the cars'
// way (DESIGN 16.11). Nobody is ever struck: a person watches each car's path and runs from one that
// leads to them, and whatever the car does, nobody's place is inside a car's outline (keepOut).
// They change nothing about the cars. No GL here.
#include "vehicle/Math.h"
#include "Track.h"
#include <cstdint>
#include <vector>

namespace race {

// what a person needs to know of a car: its middle, its motion, and its outline seen from above
struct CarSeen {
  V3 pos, vel;
  float yaw = 0, halfX = 2.2f, halfY = 0.95f;
};
class RaceCar;
// what a standing person's eyes are on for the next few seconds
enum class Gaze { Car, Road, Beside, Phone };
CarSeen seenFrom(const RaceCar&);  // (the outline of the car as it lies: on its side or roof too)

enum class Habit { Idle, Folded, Films, Waves, Flag };
enum class Seat { None, Chair, Grass };  // (a folding chair of their own, or the ground)

struct Person {
  V3 home, pos;       // on the ground
  V3 vel{0, 0, 0};
  float yaw = 0;      // facing
  float side = 1;     // the side of the track they stay on (+ left)
  float height = 1.75f;
  Habit habit = Habit::Idle;
  bool marshal = false;
  uint32_t look = 0;  // seeds their clothes
  // state
  float gait = 0;     // the stride's phase
  float alarm = 0;    // seconds since they saw a car coming at them; 0: none
  float calm = 10;    // seconds since the last such car
  float dodge = 0;    // which side of its path they chose (+1, -1)
  float raised = 0;   // arms up to film or to wave, 0..1
  float head = 0;     // the head's turn from the body
  float body = 0;     // how far from facing the road they have settled to stand
  Seat seat = Seat::None;
  float seatYaw = 0;  // the way it faces
  float down = 0;     // 1: sitting; they get up for a car that comes at them, and to walk
};

// a run of tape on canes in front of a group; a car through it leaves it on the ground
struct Tape {
  std::vector<V3> canes;
  bool down = false;
};

// a flag on a pole: the top of its hoist, the way the wind blows it, and which one it is (0..5)
// what they brought along, by their seats
struct Belonging {
  enum Kind { FoldingChair, CoolBox, Rug } kind;
  V3 pos, up;  // on the ground, and the ground's own up
  float yaw;
  int colour;  // 0..5
};

struct Flag { V3 top; float yaw; int design; };
constexpr int kFlagDesigns = 6;

// each keeps to one thing for 3 to 8 s and then picks again; a car that moves close by holds most of them (shares: priors)
Gaze gazeOf(const Person&, float time, bool carNear);

struct Crowd {
  std::vector<Person> people;
  std::vector<Tape> tapes;
  std::vector<Flag> flags;
  std::vector<Belonging> belongings;
};
// where they stand on a layout (deterministic; worked out once and kept)
const Crowd& crowdFor(int layout);

class People {
 public:
  static constexpr float kRoom = 0.55f;    // from a car's side to the middle of a person, at the least
  static constexpr float kRun = 6.f;       // m/s: a fit adult's sprint from a stand over a few metres (a prior)
  static constexpr float kAccel = 6.f;     // m/s2, likewise
  static constexpr float kReact = 0.25f;   // s, a simple reaction to something watched for (a prior: 0.2-0.3)
  People() = default;
  People(const Track&, int layout);
  People(const Track&, Crowd);
  void step(const Track&, const std::vector<CarSeen>&, float dt);
  const std::vector<Person>& all() const { return c_.people; }
  const std::vector<Tape>& tapes() const { return c_.tapes; }
  const std::vector<Flag>& flags() const { return c_.flags; }
  const std::vector<Belonging>& belongings() const { return c_.belongings; }
  int tapesDown() const { return down_; }
  // how often nobody could have run clear in time, and keepOut moved them (checks)
  int leaps() const { return leaps_; }

 private:
  Crowd c_;
  std::vector<float> facing_;          // the way each faces to look straight at the road from their place, found once
  std::vector<float> lastDir_, turn_;  // each car's direction of travel, and how fast it swings
  int leaps_ = 0, down_ = 0;
  float time_ = 0;
  bool behind_ = false;                // they stand behind the barrier (a stage's stand among the trees)
};

// a figure 1.75 m tall facing +x, feet at 0, arms at its sides: 12 floats a vertex
// (position, normal, region, limb, share of the elbow's or knee's bend, share of the hip's or
// shoulder's, occlusion, 0); near: ~4300 triangles, a third of them the head's, else ~660
enum PersonRegion { kSkin = 0, kHair, kTop, kTrousers, kShoes, kBrim, kPhone, kTapeBand, kCane, kPack, kCloth, kStick = 16, kSkirt, kUmbrella, kGear };  // (kCloth + the design, on a pole)
enum PersonLimb { kTorso = 0, kHead, kLegL, kLegR, kArmL, kArmR, kWorld };
std::vector<float> personMesh(bool near);
// the same figure in a grandstand's seat, its thighs 0.80 m up it. detail: 3 and 2 the standing figures, near and far, sat down; 1 (58 triangles), 0 some pixels tall (~30)
std::vector<float> seatedMesh(int detail);

}  // namespace race
