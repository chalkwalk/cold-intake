#pragma once
// A driver for the 4x4 courses: alone, at a walk, as slowly as each obstacle allows and as fast as it needs (the rule off-road
// instructors teach; the speeds themselves are priors). In low range with the locks in where the car has them, on the gentler line where
// there is one. Stopped by something, they roll back and take a run at it, harder each time; after three tries they ask for the winch.
// In company (a race on one): they wait before an obstacle until whoever is on it is off, pull over in the open for someone who has
// caught them, and go round one that has stopped.
#include "vehicle/RaceCar.h"
#include "Track.h"
#include <vector>

namespace race {

class TrailDriver {
 public:
  explicit TrailDriver(const Track& t) : track_(t) {}
  RaceInput drive(const RaceCar&, float dt);
  // the speed they want at s (m/s): the obstacle's there, slowing for the next one in time
  float speedAt(float s) const;
  float lineAt(float s) const;  // metres left of the trail's middle
  int tries() const { return tries_; }        // runs taken at what stops them now
  bool wantsWinch() const { return tries_ > 3; }
  // how briskly they drive: times their speed in the open and at a crawl; what takes a run keeps it
  void setPace(float p) { pace_ = p; }
  // the others on the course: metres ahead along it (behind: negative), metres left of its middle, speed (m/s)
  struct Other { float ds, lateral, speed; bool out, asks; };  // (out: it goes no further, or has pulled over; asks: it would be let by)
  void setOthers(const std::vector<Other>& o) { others_ = o; }
  bool pulledOver() const { return yield_ > 0.f; }
  bool asks() const { return heldUp_ > 8.f; }  // (they have been held up by the one ahead for a while: the horn)
  void winched() { tries_ = 0; still_ = 0.f; best_ = -1.f; }  // (off the rope: on they go)
  bool backing() const { return back_ > 0.f; }

 private:
  const Track& track_;
  float best_ = -1.f, still_ = 0.f, back_ = 0.f, held_ = 0.f, shift_ = 0.f, from_ = 0.f, lock_ = 0.f;
  float pace_ = 1.f, aside_ = 0.f, behindFor_ = 0.f, slowFor_ = 0.f, yield_ = 0.f, round_ = 0.f;
  float heldUp_ = 0.f;
  std::vector<Other> others_;
  float amongOthers(float s, float lateral, float want, float dt);  // the speed they leave, setting aside_
  int tries_ = 0, gear_ = 1;
};

}  // namespace race
