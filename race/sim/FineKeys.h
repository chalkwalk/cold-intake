#pragma once
// Fine keyboard control: keys that set how far a pedal is pressed and where the
// steering is held, instead of only on or off. Each key stands for a level and
// the target is the mean of the levels of the keys held, so two adjacent keys
// give the point between them (seven levels from four keys), and letting go of
// one of a pair falls back to the other. The pedals and the steering move to
// their targets at a hand's or a foot's speed (the slews below), which also
// smooths the moment between two keys of a chord going down.
//
// Left hand: q w e r = throttle 20/45/70/100%, a s d f = brake the same.
// Right hand: m , . / = steering -1, -1/3, +1/3, +1 (left negative here; the
// steering input is a share of the tyre's peak slip, RaceCar::steerFor, so a
// held position asks the same of the tyres at any speed).
// The levels and the slews are priors, set by feel.
namespace race {

struct FineKeyState {
  bool throttle[4] = {false, false, false, false};  // q w e r
  bool brake[4] = {false, false, false, false};     // a s d f
  bool steer[4] = {false, false, false, false};     // m , . /
};

struct FineTargets {
  bool throttleHeld = false, brakeHeld = false, steerHeld = false;
  float throttle = 0, brake = 0, steer = 0;  // steer: -1 full left .. +1 full right
};

constexpr float kFinePedal[4] = {0.20f, 0.45f, 0.70f, 1.00f};
constexpr float kFineSteer[4] = {-1.f, -1.f / 3.f, 1.f / 3.f, 1.f};

FineTargets fineTargets(const FineKeyState&);
// a throttle between those levels, with the four keys at a quarter, a half, three quarters and all of it (the owner's, for the electric car)
inline float quarters(float pedal) {
  float from = 0.f;
  for (int i = 0; i < 4; ++i) {
    if (pedal <= kFinePedal[i]) return 0.25f * (float(i) + (pedal - from) / (kFinePedal[i] - from));
    from = kFinePedal[i];
  }
  return 1.f;
}

// the pedals and steering moving toward their targets
struct FineControls {
  float throttle = 0, brake = 0, steer = 0;  // steer -1 left .. +1 right
  // full scale in: throttle 0.15 s pressing, 0.3 s lifting; brake 0.25 s
  // pressing, 0.1 s lifting; steering, keys held: 0.4 s from centre to full
  // lock, 0.25 s back towards the centre (, and . together) or across it;
  // let go, it drifts back in 0.6 s (DESIGN 16.14)
  void step(const FineTargets&, float dt);
};

}  // namespace race
