#pragma once
// A race kept so that it can be watched again, whole: how it was started, and for each frame what the driver did and how long the frame was.
// The physics steps by a fixed millisecond and everything drawn by chance comes from the race's seed, so a new Game given the same does the
// same: every car, every blow, every piece that comes off (tests/test_race_tape.cpp holds it to that, to the last bit). For this sitting
// only: another build of the game may step otherwise. No SDL or GL.
#include "FineKeys.h"
#include "vehicle/TyreHeat.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace race {

class Game;

struct DriverKeys {
  bool up = false, down = false, left = false, right = false, handbrake = false;
  bool clutch = false;  // the pedal down: the engine runs free, and bites when it comes up
  float padSteer = 0, padThrottle = 0, padBrake = 0;  // gamepad, used when non-zero
  bool padActive = false;
  bool mouse = false;    // the steering is where the mouse holds it (MouseSteer.h), unless a key steers
  float mouseSteer = 0;  // -1 right .. 1 left, as padSteer
  // the fine keyboard scheme (FineKeys.h): used instead of up/down/left/right
  bool fine = false;
  FineKeyState fineKeys;
};

struct RaceTape {
  // one Game::update, and what had been chosen by then
  struct Moment {
    DriverKeys keys;
    float dt, aheadPa;
    AirAndRoad air;
    int8_t gear, regen, weather, oil;
    bool traction, stability, diffLock, low, line, steerHelp, damage;
  };
  // done between two of them, once: before moment `before`
  enum class Act : uint8_t { Reset, Winch, Air };
  struct Did { size_t before; Act act; int by; };
  static constexpr float kAfter = 10.f;       // s kept once the player is home
  static constexpr float kLongest = 2400.f;   // s: a race left running is not kept for ever (about 10 MB at 60 frames a second)
  int number = 0;
  std::vector<std::function<void(Game&)>> begin;
  std::vector<Moment> moments;
  std::vector<Did> did;
  float seconds = 0.f;
};

}  // namespace race
