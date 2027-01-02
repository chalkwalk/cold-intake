#pragma once
// Lap timing for the race test bed: the lap, split times at the sector lines
// (thirds of the lap), the best lap's splits to compare against, and the best
// lap recorded as a ghost to race. No SDL or GL.
#include "vehicle/Math.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace race {

// where the car is and how its wheels turn: enough to draw it
struct CarPose {
  V3 pos;
  Quat rot;
  float steer = 0, spinF = 0, spinR = 0;
  // and what the driver was doing, for a replay (Replay.h); gear kUnknown: a lap kept before these were
  static constexpr int kUnknown = -99;
  float wheel = 0, throttle = 0, brake = 0, handbrake = 0;  // RaceInput's
  int gear = kUnknown;
  bool low = false, locked = false;  // low range, the differential's lock
};

// what a lap was driven in: the setup (CarStyle.h), the weather (Game::setWeather) and the hour. setup -1: not known
struct LapDay {
  int setup = -1, weather = 0;
  float hour = 13.f;
  int help = 0;  // kLine and the rest, added up: what the driver had help from
  static constexpr int kLine = 1, kSteering = 2, kGears = 4, kHeld = 8;  // (kHeld: the computer fell so far behind that time was held, LapTimer::hold)
};

// a share f of the way from a to b
CarPose between(const CarPose& a, const CarPose& b, float f);

// a lap's poses, sampled at kRate and replayed by lap time
class GhostLap {
 public:
  static constexpr float kRate = 30.f;
  LapDay day;
  void clear() { poses_.clear(); }
  void add(const CarPose& p) { poses_.push_back(p); }
  bool empty() const { return poses_.size() < 2; }
  float duration() const { return poses_.empty() ? 0.f : float(poses_.size() - 1) / kRate; }
  // interpolated pose at t seconds into the lap (held at the ends)
  CarPose at(float t) const;
  const std::vector<CarPose>& poses() const { return poses_; }

 private:
  std::vector<CarPose> poses_;
};

class LapTimer {
 public:
  // finish: a stage's, metres from the line. It is timed from a standing start (startStanding) to there and no
  // further, and that is what its records are; 0 for laps
  explicit LapTimer(float trackLength, int sectors = 3, float finish = 0.f);
  float run() const { return finish_ > 0.f ? finish_ : length_; }  // m, what is timed
  bool stage() const { return finish_ > 0.f; }
  bool finished() const { return finished_; }  // a stage: over the line, and not started again
  // the car was placed or reset: the lap in progress no longer counts
  void abandon();
  // the lights went out with the car on the line: a standing lap starts now.
  // It is timed like any other but never becomes the best lap, ghost or a
  // best sector (a lap from a standstill is its own event).
  void startStanding();
  bool standing() const { return timing_ && standing_; }
  bool lastLapStanding() const { return lastStanding_; }
  // after each frame: the car's distance round the lap (s, 0 at the line),
  // and whether it is on the track (a wheel on tarmac or kerb). A lap counts
  // only if every checkpoint (the sector lines and the finish) was crossed
  // on the track. One crossed off it is missed, and the clock runs on: going back
  // and crossing it on the track, either way, makes it good. A missed finish starts the
  // next lap too, and can be made good until that lap's first checkpoint.
  void update(float s, float dt, const CarPose& pose, bool onTrack = true);
  // this lap has a checkpoint missed and not made good (it will not count so)
  bool lapVoid() const { return void_; }
  bool finishMissed() const { return held_.on || lateFinish_; }
  // the last lap to reach the finish missed one (it did not count)
  bool lastLapVoid() const { return lastVoid_; }

  // the car and the clock stood still for so long, because the computer could not keep up: time to think that a lap should not have had.
  // Past kHeldLong in one lap it is kept with it (LapDay::kHeld)
  void hold(float seconds) { if (timing_) heldFor_ += seconds; }
  static constexpr float kHeldLong = 0.1f;  // s (a prior)

  bool timing() const { return timing_; }
  float lapTime() const { return lapTime_; }
  float lastLap() const { return lastLap_; }
  float bestLap() const { return bestLap_; }
  int laps() const { return laps_; }
  int sectors() const { return sectors_; }
  // lap time at each sector line passed this lap (the last entry: the lap)
  const std::vector<float>& splits() const { return splits_; }
  // the best lap's split times, for comparison (empty until a lap is done)
  const std::vector<float>& bestSplits() const { return bestSplits_; }
  // the fastest time through each sector over all laps (0 if none yet)
  const std::vector<float>& bestSectors() const { return bestSectors_; }
  // the last split passed: its index, time and delta to the best lap's
  // (valid while splitAge() is small; delta 0 when there is nothing to compare)
  int lastSplit() const { return lastSplit_; }
  float lastSplitDelta() const { return lastDelta_; }
  float splitAge() const { return splitAge_; }
  // the best lap, to race against
  const GhostLap& ghost() const { return ghost_; }
  // what the laps from now on are driven in (kept with the best)
  void setDay(const LapDay& d) { day_ = d; }
  // the best lap since this began, whatever the best of all time is (0: none yet)
  float sittingBest() const { return sittingBest_; }
  const GhostLap& sittingLap() const { return sitting_; }
  // counts changes of the best lap (to know when to save it)
  int bestVersion() const { return bestVersion_; }

  // the best lap kept between sessions: its time, splits, best sectors and
  // ghost, in a small binary file. `track` identifies the circuit (a record
  // from another layout is refused). Load before driving.
  bool saveBest(const std::string& path, uint32_t track) const;
  bool loadBest(const std::string& path, uint32_t track);
  // set the best lap directly (its time, splits and ghost; loadBest uses it)
  void setBest(float time, const std::vector<float>& splits, const GhostLap& ghost);
  // the distance round the lap of each ghost pose, for a ghost that came without
  // them (from a file): the caller's track gives a pose's distance
  void setGhostDistances(const std::function<float(V3)>& distanceOf);

  // the live delta: this lap's time minus the best lap's at the same distance
  // round the lap (negative: ahead). Only on a flying lap with a best to compare.
  bool hasLiveDelta() const;
  float liveDelta() const;

 private:
  float length_, finish_ = 0.f;
  bool finished_ = false;
  // a lap whose finish was missed, kept while it can still be made good
  struct Held { bool on = false, standing = false; float time = 0, heldFor = 0; std::vector<float> splits, recordingS; GhostLap recording; } held_;
  bool lateFinish_ = false;  // a stage's finish missed
  void begin(bool timing);
  void finish(const CarPose& pose, bool counts);
  bool void_ = false, lastVoid_ = false, standing_ = false, lastStanding_ = false;
  int sectors_;
  float lastS_ = -1, lapTime_ = 0, lastLap_ = 0, bestLap_ = 0, lastDelta_ = 0, splitAge_ = 1e9f, sampleT_ = 0, heldFor_ = 0;
  bool timing_ = false;
  int laps_ = 0, lastSplit_ = -1, bestVersion_ = 0;
  std::vector<float> splits_, bestSplits_, bestSectors_;
  GhostLap recording_, ghost_, sitting_;
  float sittingBest_ = 0.f;
  LapDay day_;
  CarPose lastPose_;  // the frame before's
  // distance round the lap at each recorded / ghost pose (non-decreasing)
  std::vector<float> recordingS_, ghostS_;
};

}  // namespace race
