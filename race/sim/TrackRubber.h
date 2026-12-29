#pragma once
// The rubber on the road: laid where tyres work, and the crumbs and dust off the line, in the same cells as
// TrackWater. No GL here.
//
// Measured: D. Woodward, P. Millar & C. Waddell, "Evolution of grip at the Singapore F1 Grand Prix" (EPFW 2019; a
// GripTester on 0.25 mm of water, the whole circuit). The median, read off their plot: 0.79 before the event, 0.70
// after practice, 0.685 after qualifying, 0.665 after the race; so a rubbered road has up to 16% less grip in
// the wet (kRubberWet), most of it lost by the end of practice. One spell of rain gave back about a third. The same
// authors call the gain in the dry anecdotal; it has no measurement we found.
// Priors: the dry gain (kRubberDry: the best sector time fell 3.2% from first practice to qualifying in Korea in 2011
// (Catapult), which is at most ~6% of grip, with drivers and tyres improving too); how many passes lay it;
// what the loose stuff costs (Oil.h) and how fast tyres sweep it and rain washes both.
//
// Soil and stones carried back onto the road by wheels that were off it. What a full cover takes from the grip:
// R. Lambourn & H. Viner, "Friction tests on contaminated road surfaces" (TRL PPR073), two cars on treaded tyres
// skidding on asphalt, read off their figures 4.1, 4.11 and 4.15 and table 4.1: coarse sand 0.55 against 0.78 clean and dry
// (kSoilDry), wet clay 0.47 against 0.62 clean and wet (kSoilWet). How thickly a tyre lays it: a prior.
#include "RacingLine.h"
#include "Track.h"
#include <vector>

namespace race {

constexpr float kRubberDry = 0.04f, kRubberWet = 0.16f;
// practice is some 1200 laps by all cars together, and leaves two thirds of what the weekend does
constexpr float kRubberPasses = 1100.f;
constexpr float kSoilDry = 0.30f, kSoilWet = 0.25f;
constexpr float kSoilLaid = 0.5f;  // the cover a caked tyre leaves in one pass over a cell

class TrackRubber {
 public:
  static constexpr float kCell = 2.f, kBand = 0.5f;
  explicit TrackRubber(const Track&, const RacingLine&);
  // 0 green: a fifth of a race weekend's rubber, left from before, and swept clean; 1 raced on
  void reset(int state);
  // a tyre at (s, lateral) moving at `speed` m/s for dt, using `work` (0..1) of its grip
  void tyre(float s, float lateral, float speed, float work, float dt);
  // the same tyre, `dirt` (0..1, WheelState::tyreDirt) of it caked, dropping that as it rolls
  void drop(float s, float lateral, float speed, float dirt, float dt);
  void step(float dt, float rainMmH);
  float rubber(float s, float lateral) const { return at(0, s, lateral); }  // 0..1, a race weekend's worth
  float loose(float s, float lateral) const { return at(1, s, lateral); }   // 0..1
  float soil(float s, float lateral) const { return at(2, s, lateral); }    // 0..1, how much of the road it covers
  // what they do to a tyre's grip there; wetness as TrackWater's
  float grip(float s, float lateral, float wetness) const;
  bool on() const { return on_; }  // (a gravel stage has none)
  int along() const { return ns_; }
  int across() const { return nl_; }
  float halfWidth() const { return half_; }
  // three bytes a cell, rubber, loose and soil, a row per s
  const std::vector<unsigned char>& bytes() const { return bytes_; }
  // changes when the picture should be drawn again (once a second at most; four times while soil falls)
  int version() const { return version_; }

 private:
  float at(int which, float s, float lateral) const;
  void picture();
  std::vector<float> f_[3], line_, work_;
  std::vector<unsigned char> bytes_;
  float length_, half_, since_ = 0;
  int ns_, nl_, version_ = 0, throw_ = 0;
  float shown_ = 0;
  bool on_, changed_ = false, dropped_ = false;
};

}  // namespace race
