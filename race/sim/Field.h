#pragma once
// A race: the player and a field of computer drivers (Driver) in cars of the
// same kind, painted differently, from a standing start on a grid; contact
// between every pair (Contact.h); each car's progress, and the order.
//
// Levels (G11: novice to the car's limit) draw each driver's personality from
// ranges (DriverSkill), after the owner's model (2026-12-23). A novice keeps near
// the middle of the road, an amateur goes from the middle in to each apex, a
// club driver tries for the racing line and a pro holds it. The ranges are wide
// for novices (timid or reckless, early or late on the brakes) and narrow for
// pros, who are all near the ideal. They are priors, set so that each level is
// quicker than the one below (DESIGN §16.9 has the lap times).
#include "vehicle/Air.h"
#include "CarStyle.h"
#include "Driver.h"
#include "HeardTurbo.h"
#include "vehicle/RaceCar.h"
#include "RacingLine.h"
#include "Track.h"
#include "TrailDriver.h"
#include "es/CarConfig.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace race {

enum class FieldLevel { Novice = 0, Amateur = 1, Club = 2, Pro = 3 };
constexpr int kFieldLevels = 4;
// races against drivers of every level, in grid order: one of each with the quickest on pole; one of each with the slowest
// there; and two of each but the pro, the slowest first
enum class MixedGrid { QuickFirst = 0, SlowFirst = 1, Traffic = 2 };
const std::vector<FieldLevel>& mixedLevels(MixedGrid = MixedGrid::QuickFirst);
const char* fieldLevelName(int level);
DriverSkill personality(FieldLevel, uint32_t seed);

// A turbo's boost for a car with no sound model to give it (the field): the
// wastegate's boost times the throttle, from 35% of the redline to full at
// 65%, reached through a 0.8 s lag. A prior, standing in for the TurboModel the
// player's car runs in the Synth.
struct BoostLag {
  float pa = 101325.f;
  float step(const es::TurboSpec& t, float throttle, float rpm, float redline, float dt) {
    if (!t.fitted) return pa = 101325.f;
    const float spool = std::clamp((rpm / redline - 0.35f) / 0.3f, 0.f, 1.f);
    const float want = 101325.f + t.wastegateBoostPa * spool * throttle;
    pa += (want - pa) * std::min(dt / 0.8f, 1.f);
    return pa;
  }
};

// The computer driver's reference laps for a car and circuit (DriverSkill's
// defaults, exact inputs): from rest on pole round to the line, and a flying
// lap after it. A race of n laps: standing + (n - 1) * flying.
struct ReferenceLap { float standing = -1, flying = -1; };
ReferenceLap referenceLap(const Track&, const es::CarConfig&, const std::string& preset);
// the computer driver's time round a 4x4 course (TrailDriver), from the lights to the finish, for the player to beat; below 0 where they need the
// winch, drown or roll
float trailTime(const Track&, const es::CarConfig&, const std::string& preset, Setup);

// one car of a mixed field: its preset and its reference race time
struct Entrant { std::string preset; es::CarConfig cfg; float referenceRace = 0; };

// One entrant's time against the clock, from the start line: how long each 10 m of the course had taken by its end
struct Against {
  float crossed = -1.f;       // the race's clock at the line
  std::vector<float> at;      // seconds from it, at each 10 m
  void note(float clock, float progress);
};

struct Racer {
  std::unique_ptr<RaceCar> car;
  std::unique_ptr<Driver> driver;
  std::unique_ptr<TrailDriver> trail;  // (on a 4x4 course, in place of a driver)
  Against against;
  float hookedAt = 0, hookedFor = 0, best = -1e9f, sinceBest = 0;  // (its winch; and how long since it was last further along)
  std::unique_ptr<RacingLine> line;  // (their own: DriverSkill::line, and a margin for the car's width)
  std::string preset;
  FieldLevel level = FieldLevel::Club;
  CarStyle style;
  es::TurboSpec turbo;
  BoostLag boost;
  HeardTurbo heard;  // its blow-off valve
  float releaseAt = 0;  // a handicap: seconds after the lights before it may go
  bool fromPits = false;
  std::string name;
  int paint = 0;
  int number = 0;  // on its livery (Livery.h)
  float progress = 0, lastS = 0;  // metres from the line since the start (negative on the grid)
  float reaction = 0.25f;         // lights out to moving (s)
  float finishTime = -1;
  bool retired = false;  // out of the race with damage (Damage.h)
  RaceInput in;
};

class Field {
 public:
  explicit Field(const Track& t) : track_(t) {}
  // n computer cars; the player starts in slot playerSlot (0 is pole)
  void setup(int n, FieldLevel, const es::CarConfig&, const std::string& preset, uint32_t seed, int playerSlot,
             int playerPaint, Setup players = Setup::Stock);  // (players: their setup, which aiSetupFor answers)
  // the same with a level for each car, in grid order
  void setup(const std::vector<FieldLevel>&, const es::CarConfig&, const std::string& preset, uint32_t seed,
             int playerSlot, int playerPaint, Setup players = Setup::Stock);
  void clear() { racers_.clear(); timed_ = false; }
  // damage on or off for every car in the field (the menu's choice)
  void setDamage(bool on) { damage_ = on; }
  // a handicap race: mixed cars, each released when the slowest's reference
  // race time less its own has passed (scaled by the level's pace), so at the
  // reference pace all would reach the flag together. The slowest starts on
  // the grid; the rest wait in the pit lane in the order they go, and join at
  // its end. `player` is the player's entrant; returns their release time and
  // where they wait (pos, heading).
  float setupHandicap(const std::vector<Entrant>& field, const Entrant& player, FieldLevel, uint32_t seed,
                      int playerPaint, V3& playerPos, float& playerHeading);
  // a race on a 4x4 course: sent off one by one, kTrailGap apart, the least experienced first and the player last, each timed from the line to
  // the finish. `cars`: those the computer drivers get round in, taken in turn (with the setup each needs); returns the player's release
  // time and where they wait
  struct TrailEntrant { std::string preset; es::CarConfig cfg; Setup setup = Setup::Stock; };
  static constexpr float kTrailGap = 15.f;
  float setupTrail(const std::vector<TrailEntrant>& cars, uint32_t seed, int playerPaint, V3& playerPos, float& playerHeading);
  bool timed() const { return timed_; }
  float goal(int laps) const { return timed_ ? track_.finish() : float(laps) * track_.length(); }  // (progress at the flag)
  // against the clock: seconds behind the best anyone has done to the same place (0: the best; before the line: -1)
  float behindBest(const Against&) const;
  const Against& playersTime() const { return players_; }
  std::vector<TrailDriver::Other> around(size_t i) const;  // what racer i sees of the others on a 4x4 course (i = how many racers: the player)
  float finishTimed(float playerProgress, float clock);  // the player's time if they are home, else -1; notes where they are
  static float levelPace(FieldLevel);  // race time against the reference (novice slower)
  bool active() const { return !racers_.empty(); }
  // a grid slot: two by two, 8 m apart, staggered, behind the line
  static void gridSlot(const Track&, int slot, V3& pos, float& heading);
  // per frame: each car's road (wetness and grip under each wheel), and the
  // grip they believe the road has
  void applySurface(const std::function<void(RaceCar&)>& surface, float roadGrip);
  // one physics step: the drivers drive (held on the brakes while the lights
  // show), the cars touch each other and the player's, and move
  void step(float dt, bool lightsHeld, RaceCar& player, float aheadPa);
  // whether a racer still going is more than half a lap up on this progress, and at most `behind` metres back round the lap
  bool lapping(float progress, float behind) const;
  // how far on the nearest car standing in the road is, or nearly (m along the track; -1: none within that)
  float stoppedAhead(float progress, float within) const;
  int beside(const RaceCar& player) const;  // 1: a car alongside on the left, 2: on the right, 3: both
  // progress after the step (and the player's, by the same rule)
  void track(float raceClock, int laps);
  static float advance(const Track&, V3 pos, float& lastS);
  const std::vector<Racer>& racers() const { return racers_; }
  void giveNumbers(uint32_t seed, int players);  // all different, and not the player's
  // the player's place (1 = leading) for their progress
  int place(float playerProgress) const;

 private:
  const Track& track_;
  std::vector<Racer> racers_;
  bool damage_ = true, timed_ = false;
  Against players_;
  std::vector<float> bestTo_;  // (the least time to each 10 m)
  void trailDrive(Racer&, size_t i, float dt);
  float sinceGo_ = -1, sinceLook_ = 0;
  int steps_ = 0;
  std::vector<SeenCar> where_, seen_;  // (where_: s, lateral, speed of each car, the player last)
  float playerProgress_ = -1e9f;       // the player's, by the racers' rule, for the drivers' own places
  int laps_ = 0;
};

}  // namespace race
