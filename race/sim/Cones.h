#pragma once
// Marker cones at the corners of a drifter's zones. Each is a small rigid body: it stands, is struck by a car's body, tumbles, and
// comes to rest upright or on its side. They stay where they fell until a fresh start.
//
// Half a metre tall and a kilo and a half with a heavy foot, their bounce and grip: priors, after common plastic marker cones.
#include "vehicle/Math.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace race {

struct Cone {
  V3 p, v, spin;  // its centre of mass (m), m/s, rad/s (world)
  Quat rot;       // z: from its foot to its tip
  bool resting = true;
  float calm = 0;
  bool fallen() const { return rot.rotate({0, 0, 1}).z < 0.7f; }
};

class Cones {
 public:
  static constexpr float kTall = 0.50f, kFoot = 0.30f, kFootThick = 0.03f, kLow = 0.105f, kTop = 0.028f;  // m: the foot's side; the body's radius at its ends
  static constexpr float kMassKg = 1.5f, kCentre = 0.14f;  // the centre of mass over the ground
  // the ground there, and how far past the face of the wall that stands there (m, below 0 before it; it goes `inward`, level)
  struct Under { float height = 0; V3 normal{0, 0, 1}, inward{0, 0, 0}; float past = -1e9f; };
  using Ground = std::function<Under(float x, float y)>;
  static constexpr float kWall = 0.85f;  // m: over this it goes over the wall
  struct Struck { V3 at; float speed; };

  void stand(const std::vector<V3>& at, const std::vector<float>& yaw);  // on the ground there
  void reset();                                                          // all of them back
  // moved on by dt; `struck` is told of blows worth hearing
  void step(float dt, const Ground&, const std::function<void(const Struck&)>& struck);
  // a car's body as a box: its centre, axes and half sizes, its velocity and how it turns
  void hit(V3 centre, const M3& axes, V3 half, V3 vel, V3 turn, const std::function<void(const Struck&)>& struck);
  const std::vector<Cone>& all() const { return cones_; }

 private:
  void push(Cone&, V3 at, V3 impulse);
  std::vector<Cone> cones_, home_;
};

}  // namespace race
