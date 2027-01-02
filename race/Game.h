#pragma once
// The race test bed's game state: the track, the car, driver input, cameras and
// the lap timer. No SDL or GL here; main.cpp feeds it input and draws it.
#include "RoadHeat.h"
#include "EchoWalls.h"
#include "Television.h"
#include "DriftScore.h"
#include "DriftZones.h"
#include "vehicle/Ruts.h"
#include "Wake.h"
#include "Cones.h"
#include "Head.h"
#include "Oil.h"
#include "TrackRubber.h"
#include "Field.h"
#include "FineKeys.h"
#include "AutoGears.h"
#include "Guide.h"
#include "Medals.h"
#include "Replay.h"
#include "RaceTape.h"
#include "RacingLine.h"
#include "TrackWater.h"
#include "CarStyle.h"
#include "LapTimer.h"
#include "PaceNotes.h"
#include "vehicle/RaceCar.h"
#include "Render.h"
#include "Debris.h"
#include "DustPlume.h"
#include "FallenBoard.h"
#include "Parts.h"
#include "People.h"
#include "Skids.h"
#include "sim/PressedTurf.h"
#include "sim/Strewn.h"
#include "StartLights.h"
#include "Daze.h"
#include "DriftDriver.h"
#include "TrailDriver.h"
#include "Track.h"
#include "WetGlass.h"
#include "GlassCrumbs.h"
#include "es/CarConfig.h"
#include <memory>
#include <string>

namespace race {

// Follow: the chase camera nearer, looking where the driver looks (in this order: the player's choice is kept by number)
enum class CameraMode { Chase, Cockpit, Bonnet, Trackside, Follow };
struct StartState {
  StartPhase phase = StartPhase::None;
  int lights = 0;            // red lights showing (0-5)
  float t = 0;               // since the first light (Lights) or since they went out
  float outAt = 0;           // when they go out, from the first light
  float reaction = -1;       // lights out to the throttle (0 if already down)
  float zeroToSixty = -1;    // lights out to 60 mph (26.82 m/s)
};

class Game {
 public:
  Game(const es::CarConfig&, std::string carName, int trackIndex = 0, Setup setup = Setup::Stock,
       float pressureAdjF = 0.f, float pressureAdjR = 0.f);  // (tyres: bar over or under the setup's, cold)
  // an electric car has no gears to shift: on the move these are its regeneration's paddles, down for more, up for less
  void shiftUp();
  void shiftDown();
  // gears that change by themselves (touch controls): by AutoGears; ahead or backwards is still the player's
  void shiftItself(float dt);
  void holdGear(float s) { autoGears_.hold(s); }  // the player has chosen one: shiftItself leaves it alone so long (a prior)
  void reverse();  // backwards, or ahead again
  void resetToTrack();
  void throwOff(float turn, float speed);  // turned from the road by `turn` rad and moving (headless checks)
  void placeAt(float s);  // on the centre line, s metres round the lap (headless checks)
  // the car on the line for a standing start (seed picks the lights' hold)
  void standingStart(uint32_t seed);
  // a race (Field.h): n computer cars of the same kind at a level, the player
  // at the back of the grid, `laps` laps from a standing start
  // level kFieldLevels and up: drivers of every level (n is then theirs), by MixedGrid
  void startRace(int n, int level, int laps, uint32_t seed, int playerPaint, int place = -1);  // place: on the grid, 0 is pole; -1 the back
  // a handicap race (Field::setupHandicap): mixed cars, each released by the
  // difference in its reference race time; the player is held until theirs
  void startHandicap(const std::vector<Entrant>& others, const Entrant& player, int level, int laps, uint32_t seed,
                     int playerPaint);
  // a race on a 4x4 course, against the clock (Field::setupTrail)
  void startTrailRace(const std::vector<Field::TrailEntrant>& others, uint32_t seed, int playerPaint);
  float playerRelease() const { return playerRelease_; }
  bool handicap() const { return handicap_; }
  bool mixed() const { return mixed_; }  // one driver of each level
  bool racing() const { return field_.active(); }
  int placed() const { return placed_; }  // how often the car was put somewhere (back on the track, at the start): what steers it begins straight again
  // on a stage in rally trim, against the clock: that is competition too, and the car wears its number and paint
  bool competing() const { return racing() || (track_.kind() == TrackKind::Rally && !track_.trail() && car_->spec().lampPod); }
  const Field& field() const { return field_; }
  void setNumber(int n) { number_ = n; }  // the player's racing number, kept off the others
  int number() const { return number_; }
  int raceLaps() const { return raceLaps_; }
  float raceClock() const { return raceClock_; }
  float playerProgress() const { return playerProg_; }
  float playerFinish() const { return playerFinish_; }
  int place() const { return field_.place(playerProg_); }
  // a car a lap ahead is close behind: a marshal would wave a blue flag
  // a yellow flag: how far on a car stands (-1: none). Not off the line, where all do
  float yellowFlag() const { return racing() && !field_.timed() && playerFinish_ < 0.f && raceClock_ > 12.f ? field_.stoppedAhead(playerProg_, 250.f) : -1.f; }
  bool blueFlag() const { return racing() && playerFinish_ < 0.f && field_.lapping(playerProg_, 60.f); }
  const DriftScore& drift() const { return drift_; }  // (counted in the drift setup: car().spec().drift)
  const DriftZones* zones() const { return zones_.get(); }  // the drifter's line; none on a stage or a speedway, or in another setup
  float sinceZone() const { return sinceZone_; }             // s since one was left behind
  // the leader's lap (1-based), and the player's
  int playerLap() const;
  const StartLights& start() const { return start_; }
  int regen() const { return regen_; }
  void setRegen(int level) { regen_ = std::clamp(level, 0, kOnePedal); }
  void toggleTraction() { tc_ = !tc_; }
  // the weather (TrackWater.h): 0 dry, 1 rain starting on a dry track,
  // 2 raining (the track at its steady depth), 3 drying after rain
  void setWeather(int state);
  void setHour(float hour) { airAndRoad_ = cold() ? winterDay() : summerDay(hour); }  // how warm the road is under the tyres
  int weather() const { return weather_; }
  // how far the rain has softened a stage's ground (Surface.h stageGround)
  float soak() const { return soak_; }
  // (on a winter stage it is too cold for rain: 1 is light snow, 2 steady snow, 3 clear again)
  bool cold() const { return track_.kind() == TrackKind::Rally && track_.cover() == Cover::Snow; }
  bool raining() const { return !cold() && (weather_ == 1 || weather_ == 2); }
  float snowing() const { return !cold() ? 0.f : weather_ == 1 ? 0.4f : weather_ == 2 ? 1.f : 0.f; }
  // the water that lands on a windscreen: rain, or flakes that melt on it (steady snow as water: a prior)
  float ontoGlass() const { return raining() ? kRainMmH : 1.5f * snowing(); }
  void dirty(const CarDirt& d) { car_->setDirt(d); }  // (checks)
  static constexpr float kRainMmH = 6.f;  // moderate rain (2-10 mm/h in the Met Office's scale)
  const TrackWater& water() const { return water_; }
  // how wet the ground off the road is: the road's mean, the texture full = 1
  float groundWetness() const;
  // the track's state (TrackRubber.h, Oil.h): 0 green, 1 raced on (rubber on the racing line, crumbs and
  // dust off it), 2 raced on and oil down, 3 that oil dusted with cement
  void setOil(int mode);
  // damage on or off, for the player's car and the field
  void setDamage(bool on) { car_->damageOn = damageOn_ = on; field_.setDamage(on); }
  // the boards knocked down so far (Track::obstacles indices), for the renderer
  const std::vector<FallenBoard>& knocked() const { return knocked_; }
  // what slides over the ground now, pieces and boards, the loudest at `ear` first
  struct Sliding { Parts::Struck plate; int id; };
  std::vector<Sliding> sliding(V3 ear) const;
  bool grimy() const { return oilMode_ >= 1; }
  const TrackRubber& rubber() const { return rubber_; }
  const RacingLine& racingLine() const { return line_; }
  const std::vector<OilPatch>& oil() const { return oil_; }
  bool traction() const { return tc_; }
  void toggleStability() { esc_ = !esc_; }
  bool stability() const { return esc_; }
  void toggleDiffLock() { if (car_ && car_->spec().diffLockable) diffLock_ = !diffLock_; }
  void toggleLowRange() { if (car_ && car_->spec().lowRange > 0.f) low_ = !low_; }
  // I: the winch's rope to the nearest stout tree ahead, wound in until it is let go (I again) or the car is there
  void winch();
  bool noTree() const { return noTree_ > 0.f; }  // none was in reach, just now
  bool noReverse() const { return noReverse_ > 0.f; }  // reverse was asked for while rolling forwards
  // 1, 2: air out of all four tyres and back in, a tenth of a bar a time, standing still
  void addAir(int tenths) { note(RaceTape::Act::Air, tenths); if (car_ && std::fabs(car_->speedMs()) < 0.5f) car_->addPressure(0.1f * float(tenths)); }
  bool diffLock() const { return diffLock_ && car_ && car_->spec().diffLockable; }
  // C: the views to drive from: behind the car, nearer and looking into the bend, the driver's seat, over the bonnet. (The trackside camera is for films and for watching.)
  void toggleCamera() {
    if (follow_ >= 0) { setCamera(cam_ == CameraMode::Trackside ? CameraMode::Chase : CameraMode::Trackside); return; }  // (the other views are the player's own)
    cam_ = cam_ == CameraMode::Chase ? CameraMode::Follow : cam_ == CameraMode::Follow ? CameraMode::Cockpit : cam_ == CameraMode::Cockpit ? CameraMode::Bonnet : CameraMode::Chase;
  }
  void setCamera(CameraMode m);
  void lookBack(bool held) { lookBack_ = held; }  // while a key is held, at once, in any of the three
  // advance by a frame of dt seconds (fixed 1 kHz substeps inside)
  void update(const DriverKeys&, float dt, float aheadPa);
  // the same for a picture that may have taken long: the time since the last one is driven in frames of the usual length, with the controls as they
  // are, so that the car goes where it would have gone. What is not made up is held: the car and every clock stand still for it (and the lap is told).
  // That is anything past kMakeUp, and the rest once the work has taken `most` seconds (below 0: half the time there was to make up, so that
  // catching up never falls further behind). `shifts`: the gearbox changes by itself. Returns the seconds held.
  float catchUp(const DriverKeys&, float dt, float aheadPa, bool shifts, float most = -1.f);
  static constexpr float kMakeUp = 2.f;  // s (a prior)
  // checks and videos: a computer driver (Driver.h) at the wheel instead of the keys. From `wreckAt` metres into the lap after the first
  // (below 0: never) they lose it: a turn of `turn` radians off the way they were going (+ left), and `tug` seconds later the handbrake (below 0: never), until they hit something
  void chauffeur(float wreckAt = -1.f, float turn = 0.f, float tug = -1.f, float late = 0.f, const DriverSkill& = {});
  // a lap driven again instead (Replay.h), from its first moment; undamaged
  void replay(const GhostLap&);
  const Replay* replaying() const { return replay_.get(); }
  // the race so far, to be watched again (RaceTape.h); none when there is no race. A new Game for the same car, setup, pressures and place plays it
  std::shared_ptr<const RaceTape> tape() const { return tape_; }
  void play(std::shared_ptr<const RaceTape>);
  bool playing() const { return playing_; }
  // instead of update: dt seconds more of it, or as much as `most` s of this machine's time allows
  void watch(float dt, float most = 1e9f);
  float watched() const { return watched_; }  // s of it gone by
  bool watchedAll() const { return !tape_ || at_ >= tape_->moments.size(); }
  // whom the cameras are on: one of the field, or (-1) the player
  void follow(int racer);
  int following() const { return follow_; }
  const RaceCar& followed() const { return follow_ >= 0 ? *field_.racers()[size_t(follow_)].car : *car_; }
  // centre-line follower for headless checks
  void autodrive(DriverKeys& k) const;

  Camera camera() const;
  // how much of the head's movement the cockpit view shows (1 all of it, 0 none)
  void setHeadMotion(float k) { headScale_ = k; }
  const Head& head() const { return head_; }
  // s since the driver's airbag fired (below 0: it has not), and the driver's eye from the steering wheel's hub
  const WetGlass& glass() const { return glass_; }
  const WetGlass* glassOf(size_t rival) const { return rival < theirGlass_.size() ? &theirGlass_[rival] : nullptr; }
  void setScreenFacing(V3 out) { facing_ = out; }  // (the car model's windscreen; {0, 0, 0}: none, and no wipers)
  // the rain on the car, for its sound
  es::RainOnCar rainOnCar() const;
  // the same of another car, from where it is heard: the two loudest, as they lie from there
  int trackIndex() const { return trackIndex_; }
  es::EchoSet echoesOf(const RaceCar& c, V3 ear, V3 fwd) const { return EchoWalls::of(trackIndex_).from(track_, c.pos(), ear, fwd, 2); }
  es::EchoSet echoes() const { return EchoWalls::of(trackIndex_).at(track_, car_->pos(), car_->rot().rotate({1, 0, 0})); }
  // the driver's eyes and ears after a blow (none with the head kept still)
  float dazedSight() const { return daze_.sight() * headScale_; }
  es::Hearing dazedHearing() const { const es::Hearing h = daze_.hearing(); return {h.dull * headScale_, h.ring * headScale_}; }
  float airbag() const { return bagTime_; }
  V3 eyeFromWheel() const { return style_.eye + head_.offset() * headScale_ - style_.steeringWheel; }
  CameraMode cameraMode() const { return cam_; }
  const RaceCar& car() const { return *car_; }
  // checks: a blow to the car (Damage.h) at a point of its own frame
  void strike(V3 atLocal, V3 dirLocal, float speed) {
    const M3 R = car_->rot().toMat3();
    car_->impact(car_->pos() + R.mul(atLocal), R.mul(dirLocal), speed);
  }
  const Track& track() const { return track_; }
  const RaceInput& input() const { return in_; }
  float driverSteer() const { return driverSteer_; }  // the driver's input, -1..1, + left
  SkidMarks& skids() { return skids_; }
  PressedTurf& turf() { return turf_; }
  const Cones& cones() const { return cones_; }
  Ruts* ruts() { return &ruts_; }
  const Wake& wake() const { return wake_; }
  const Debris& debris() const { return debris_; }
  const Strewn& strewn() const { return strewn_; }
  const Sparks& sparks() const { return sparks_; }
  const GlassCrumbs& crumbs() const { return crumbs_; }
  const DustPlume& dust() const { return dust_; }
  const Parts& parts() const { return parts_; }  // pieces of cars on the track
  const People& people() const { return people_; }  // beside it
  const std::string& carName() const { return name_; }
  const CarStyle& style() const { return style_; }
  float lapTime() const { return lap_.lapTime(); }
  float lastLap() const { return lap_.lastLap(); }
  float bestLap() const { return lap_.bestLap(); }
  const TimesToBeat& toBeat() const { return toBeat_; }  // here, in this car (Medals.h)
  void setToBeat(const TimesToBeat& t) { toBeat_ = t; }
  // a lap that is the same for everybody (Challenge.h): its name on the screen, and a friend's time to beat (s; 0: none)
  void setChallenge(const std::string& name, float beat) { challenge_ = name; friends_ = beat; }
  const std::string& challenge() const { return challenge_; }
  float friendsTime() const { return friends_; }
  bool timing() const { return lap_.timing(); }
  int laps() const { return lap_.laps(); }
  const es::CarConfig& config() const { return cfg_; }
  // help for the player (Guide.h): the line on the road, a hand on the steering. None on a 4x4 course
  void setHelp(bool line, bool steering);
  const Guide* guide() const { return showLine_ && !playing_ ? guide_.get() : nullptr; }
  void setDay(const LapDay& d) { lap_.setDay(d); }  // (kept with the best lap)
  const LapTimer& lap() const { return lap_; }
  float along() const { return lastS_; }  // metres along the track
  const CoDriver& coDriver() const { return coDriver_; }  // (empty but on a stage)
  // the best lap kept between sessions (LapTimer::saveBest), for this circuit
  bool loadBest(const std::string& path) {
    if (!lap_.loadBest(path, trackId())) return false;
    lap_.setGhostDistances([this](V3 p) { return track_.query(p.x, p.y).s; });
    return true;
  }
  bool saveBest(const std::string& path) const { return lap_.saveBest(path, trackId()); }
  uint32_t trackId() const;
  float distance() const { return distance_; }
  // the car as drawn, and the last lap's ghost at this point of the lap
  CarPose pose() const;
  bool ghostVisible() const { return lap_.timing() && !lap_.ghost().empty() && lap_.lapTime() < lap_.ghost().duration(); }
  CarPose ghostPose() const { return lap_.ghost().at(lap_.lapTime()); }

 private:
  std::shared_ptr<RaceTape> tape_;
  std::function<void(Game&)> hiredBy_;  // (chauffeur's, for the tape)
  bool playing_ = false, damageOn_ = true;
  size_t at_ = 0, didAt_ = 0;
  float watched_ = 0.f, owed_ = 0.f;
  int follow_ = -1;
  void newTape(std::function<void(Game&)> start);
  bool taping() const;
  void note(RaceTape::Act a, int by = 0) { if (taping()) tape_->did.push_back({tape_->moments.size(), a, by}); }
  // the grip and water under a car's wheels, and what its tyres do to both in dt (0: nothing)
  void roadUnder(RaceCar&, float dt);
  Track track_;
  es::CarConfig cfg_;
  Field field_{track_};
  int raceLaps_ = 0;
  float playerRelease_ = 0;
  void waitToGo(V3 at, float heading, float release, int laps, uint32_t seed);  // (a race whose cars go one by one)
  bool handicap_ = false;
  bool mixed_ = false;
  DriftScore drift_;
  std::unique_ptr<DriftZones> zones_;
  float sinceZone_ = 1e9f;
  V3 lastVel_{};  // last frame's
  float raceClock_ = 0, playerProg_ = 0, playerS_ = 0, playerFinish_ = -1, fieldWet_ = 0;
  std::unique_ptr<RaceCar> car_;
  std::string name_;
  CarStyle style_;
  RaceInput in_;
  std::vector<OilPatch> oil_;
  FineControls fine_;
  TrackWater water_;
  float leaves_ = 0.f, leavesIn_ = 0.f;  // how much of the rain round the car falls on trees; s till it is worked out again
  float soak_ = 0.f;
  RacingLine line_;
  TrackRubber rubber_;
  AirAndRoad airAndRoad_{kAirC, kRoadC};
  int weather_ = 0;
  int oilMode_ = 0;
  SkidMarks skids_;
  PressedTurf turf_;
  Ruts ruts_;
  Wake wake_;
  Cones cones_;
  struct Rolled { V3 at; bool on = false; };
  Rolled rolled_[SkidMarks::kPens];  // where each wheel last pressed the grass
  void rollTurf(int pen, bool on, V3 at, float half, float hard);
  Debris debris_;
  Strewn strewn_;
  bool stones_[SkidMarks::kPens] = {};  // each wheel's tread is caked from gravel (else from turf)
  Sparks sparks_;
  GlassCrumbs crumbs_;
  void breakGlass(RaceCar&);
  DustPlume dust_;
  std::array<float, DustPlume::kCars> smoking_{};  // s since each car's engine was broken (-1: whole)
  void raiseDust(float dt);
  Parts parts_;
  People people_;
  std::vector<CarSeen> seen_;  // the cars as the people see them
  int gearWanted_ = 1;
  AutoGears autoGears_;
  float clutchPedal_ = 0.f;  // 1: down
  int regen_ = 2;
  float accum_ = 0, driverSteer_ = 0;
  int placed_ = 0;
  Setup setup_ = Setup::Stock;  // the player's
  CameraMode cam_ = CameraMode::Chase;
  TvDirector tv_;
  bool lookBack_ = false;
  V3 chaseFwd_{1, 0, 0};
  float chaseZ_ = 0.f, chasePull_ = 0.f, chasePrevSpeed_ = 0.f;
  bool chaseInit_ = false;
  Head head_;  // the driver's, for the cockpit view
  LookBack back_;  // reversing: both views turn round
  float headScale_ = 1.f;
  float bagTime_ = -1.f;
  Daze daze_;
  uint32_t blows_ = 0;
  bool bagged_ = false;
  WetGlass glass_;
  std::vector<WetGlass> theirGlass_;  // each rival's, in the field's order
  V3 facing_{0.6f, 0, 0.8f};
  std::unique_ptr<DriftDriver> hiredDrift_;  // (in the drift setup)
  std::unique_ptr<TrailDriver> hiredTrail_;  // (on a 4x4 course)
  float hookedAt_ = 0.f, hookedFor_ = 0.f;
  TimesToBeat toBeat_;
  std::string challenge_;
  float friends_ = 0.f;
  std::unique_ptr<Replay> replay_;
  std::unique_ptr<Guide> guide_;
  bool showLine_ = false, steerHelp_ = false;
  std::unique_ptr<RacingLine> hiredLine_;  // (chauffeur)
  std::unique_ptr<Driver> hired_;
  float wreckAt_ = -1.f, wreckTurn_ = 0.f, wreckTug_ = -1.f, wreckLate_ = 0, wreckT_ = 0.f, hiredWait_ = 0.f, wreckYaw_ = 0.f, hiredGrip_ = 1.f;
  BoostLag hiredBoost_;  // (as the field's cars have it: the same whatever the sound does)
  int wrecking_ = 0;  // 1 on the way to the wall, 2 there
  void chauffeurDrives(float dt);
  V3 seat() const;
  V3 onCar(V3 model) const;  // a place in the model's frame, in the car's  // the driver's eye at rest, car frame from the centre of mass
  float lastS_ = 0, distance_ = 0;
  float noTree_ = 0.f, noReverse_ = 0.f;
  bool tc_ = true, esc_ = true, diffLock_ = false, low_ = false;
  LapTimer lap_;
  CoDriver coDriver_{track_};
  std::unique_ptr<LapTimer> stageTimer_;  // the stage's, with its records, kept through a race on its road
  void raceTimer();  // laps from here on, though the road be a stage
  StartLights start_;
  void standBoards();  // every board back up (a fresh start)
  std::vector<FallenBoard> knocked_;
  V3 boardAt(const FallenBoard&) const;
  bool softAt(V3) const;
  int trackIndex_ = 0;
  int number_ = 7;
};

// The car's chassis and drive layout for a preset (by name).

}  // namespace race
