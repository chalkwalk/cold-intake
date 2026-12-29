#pragma once
// What the car's own sound comes back off: the faces of the buildings and stands beside the road, and a street's or a speedway's
// concrete walls. Each is a mirror (the image source of room acoustics): the car heard again from behind the face, as far beyond it
// as the car is before it, if the point it mirrors at lies on the face; and between two that face each other, again and again.
#include <string>
#include <vector>
#include "vehicle/Math.h"
#include "es/Echoes.h"

namespace race {

class Track;
struct SceneryInstance;

class EchoWalls {
 public:
  EchoWalls() = default;
  EchoWalls(const Track&, const std::vector<SceneryInstance>&);
  static const EchoWalls& of(int layout);  // a circuit's own scenery; worked out once and kept (a stage has none)
  // as the car stands: its place and its way ahead; in its own frame, the loudest first
  es::EchoSet at(const Track& t, V3 car, V3 fwd) const { return from(t, car, car, fwd, es::EchoSet::kMost); }
  // another car heard from elsewhere: its images as they lie from the ear, at most so many
  es::EchoSet from(const Track&, V3 car, V3 ear, V3 fwd, int most) const;
  size_t houses() const { return box_.size(); }
  static float high(const std::string& part);  // m; 0: gives back nothing to speak of

  static constexpr float kGivesBack = 0.85f;   // pressure, each time: a tenth of the energy taken in and a fifth scattered (priors)
  static constexpr float kFar = 70.f;          // m to a face, at most

 private:
  struct Box { V3 at, ax, ay; float hx, hy, high; };
  std::vector<Box> box_;
};

}  // namespace race
