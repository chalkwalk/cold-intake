#include "LoadTimes.h"
#include "OldMarks.h"
#include "Game.h"
#include "Scenery.h"
#include "Handwheel.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace race {
namespace {
constexpr float kDt = 1e-3f;
constexpr float kLongFrame = 0.05f;  // s: the longest one update steps through; catchUp divides what is longer
float clampf(float x, float a, float b) { return std::min(std::max(x, a), b); }
float approach(float x, float target, float step) { return x + clampf(target - x, -step, step); }
}  // namespace

Game::Game(const es::CarConfig& cfg, std::string name, int trackIndex, Setup setup, float pressureAdjF, float pressureAdjR)
    : track_(Track::layout(trackIndex)), cfg_(cfg), name_(std::move(name)), style_(carStyleFor(name_)), lap_(track_.length(), 3, track_.finish()), water_(track_), line_(track_), rubber_(track_, line_) {
  setup_ = setup;
  track_.setObstacles(obstaclesFor(trackIndex));
  loaded("game: circuit, line, water");
  people_ = People(track_, trackIndex);
  loaded("game: people");
  trackIndex_ = trackIndex;
  RaceCarSpec spec = withSetup(raceSpecFor(name_), setup, track_.cover());
  spec.pressureAdjF = pressureAdjF;
  spec.pressureAdjR = pressureAdjR;
  car_ = std::make_unique<RaceCar>(spec, cfg.engine, cfg.car, track_, cfg.turbo);
  ruts_.coarse = !track_.trail();
  car_->setRuts(ruts());
  if (spec.drift && (track_.kind() == TrackKind::Circuit || track_.kind() == TrackKind::Street)) zones_ = std::make_unique<DriftZones>(track_);
  if (zones_) cones_.stand(zones_->cones(), {});
  car_->setManifoldVolume(cfg.intake.plenumVolume);
  car_->reset(track_.startPos(), track_.startHeading());
  // on a dry dirt stage it has come here by the same roads: dust on it from the start, and soil its wheels threw (priors; at 0.30
  // and 0.16 it stood spotless over caked wheels). None at a circuit, where so
  // little as would be right cannot be seen and costs 0.3 ms a frame.
  if (track_.trail() || (track_.kind() == TrackKind::Rally && track_.cover() == Cover::Gravel)) {
    CarDirt d;
    d.dust = 0.50f;
    for (float& x : d.soil) x = 0.35f;
    car_->setDirt(d);
  }
  lastS_ = track_.query(track_.startPos().x, track_.startPos().y).s;
  in_.gear = 0;
  gearWanted_ = 0;
  loaded("game: car");
  if (!std::getenv("ES_NO_OLD_MARKS"))  // (a check aid)
    layOldMarks(track_, line_, 7u + uint32_t(trackIndex), [&](const MarkPoint& m) {
      skids_.update(SkidMarks::kOldPens + m.wheel, m.on, m.at, m.side, m.up, m.soil ? 0.28f : 0.22f, m.dark, m.soil);
      rollTurf(SkidMarks::kOldPens + m.wheel, m.on && m.soil, m.at, 0.13f, 0.8f);
    });
}

void Game::rollTurf(int pen, bool on, V3 at, float half, float hard) {
  Rolled& r = rolled_[pen];
  if (!on) { r.on = false; return; }
  const float d = r.on ? std::hypot(at.x - r.at.x, at.y - r.at.y) : 0.f;
  if (r.on && d < 0.1f) return;
  if (r.on && d < 3.f) turf_.roll(r.at, at, half, hard);  // (further is a jump: a car put back on the track)
  r = {at, true};
}

void Game::setWeather(int state) {
  if (state == weather_) return;
  weather_ = state;
  // a choice made now starts its weather at once: the rain from a dry
  // track, the steady rain's depth, or a wet track drying
  const bool wet = state >= 2 && !cold();
  water_.reset(!wet ? 0 : state == 2 ? 1 : 2, kRainMmH);
  soak_ = wet ? 1.f : 0.f;
  if (wet) glass_.soak(40.f);
  theirGlass_.clear();
}

float Game::groundWetness() const {
  return std::min(water_.mean() / water_.params().textureMm, 1.f);
}

es::RainOnCar Game::rainOnCar() const {
  const bool screen = len(facing_) > 0.f;
  return {raining() ? kRainMmH : 0.f, screen ? WetGlass::kFall * WetGlass::catching(facing_, std::max(car_->airSpeed(), 0.f)) : 0.f, screen ? glass_.sweepRate() : 0.f, leaves_, track_.kind() == TrackKind::Street ? 1.f : 0.f};
}

void Game::setOil(int mode) {
  if (mode == oilMode_) return;
  oilMode_ = mode;
  rubber_.reset(mode >= 1 ? 1 : 0);
  // four patches a lap (a car that has blown its engine leaves a trail)
  oil_ = mode < 2 ? std::vector<OilPatch>{} : placeOil(track_, 4, mode == 3);
  for (int i = 0; i < 4; ++i) car_->setWheelGrip(i, 1.f);
}

void Game::roadUnder(RaceCar& c, float dt) {
  c.setAirAndRoad(airAndRoad_);
  c.setRain(raining() ? kRainMmH : 0.f);
  c.setSoak(soak_);
  for (int i = 0; i < 4; ++i) {
    const WheelState& w = c.wheel(i);
    const TrackHit q = track_.query(w.contact.x, w.contact.y);
    const bool road = w.surface == SurfaceType::Tarmac || w.surface == SurfaceType::Kerb || w.surface == SurfaceType::Painted;
    c.setWheelWetness(i, road ? water_.wetness(q.s, q.lateral) : groundWetness());
    const float laid = road ? rubber_.grip(q.s, q.lateral, c.wheelWetness(i)) : 1.f;
    c.setWheelGrip(i, road && !oil_.empty() ? std::min(oilGrip(oil_, w.contact), laid) : laid);
    if (dt <= 0.f || !road || !w.grounded) continue;
    const float v = std::fabs(c.speedMs());
    water_.tyre(q.s, q.lateral, v, dt);
    rubber_.tyre(q.s, q.lateral, v, std::hypot(w.f.fx, w.f.fy) / std::max(1.1f * w.load, 1.f), dt);
    rubber_.drop(q.s, q.lateral, v, w.tyreDirt, dt);
  }
}

// the cloud behind every car on a loose road (those near enough to matter)
void Game::raiseDust(float dt) {
  auto raise = [&](const RaceCar& c, int id) {
    float share = 0.f;
    for (int i = 0; i < 4; ++i)
      if (c.wheel(i).grounded) share += 0.25f * DustPlume::loose(c.wheel(i).surface, c.wheelWetness(i), c.wheel(i).f.slipSpeed);
    if (share <= 0.01f) return;
    const RaceCarSpec& s = c.spec();
    V3 fwd = c.rot().toMat3().col(0);
    fwd.z = 0.f;
    if (len(fwd) < 1e-3f) return;
    fwd = norm(fwd);
    V3 tail = (c.wheel(2).contact + c.wheel(3).contact) * 0.5f - fwd * 0.5f;
    dust_.raise(id, tail, fwd, c.vel(), s.boxSize.y, s.boxSize.z, s.mass, share, dt);
  };
  raise(*car_, 0);
  for (size_t i = 0; i < field_.racers().size(); ++i)
    if (len(field_.racers()[i].car->pos() - followed().pos()) < 300.f) raise(*field_.racers()[i].car, 1 + int(i));
  // and what the others' tyres throw, those near enough for it to be seen
  for (const Racer& r : field_.racers()) {
    if (len(r.car->pos() - followed().pos()) > 90.f) continue;
    for (int i = 0; i < 4; ++i) {
      const WheelState& w = r.car->wheel(i);
      V3 fwd = r.car->rot().toMat3().col(0);
      fwd.z = 0.f;
      if (w.grounded && len(fwd) > 1e-3f) debris_.emit(w.surface, w.contact, norm(fwd), r.car->vel(), w.f.slipSpeed, w.load / 3500.f, dt, r.car->wheelWetness(i));
    }
  }
  // and the smoke off any tyre sliding on the road
  auto smoke = [&](const RaceCar& c, int id) {
    for (int i = 0; i < 4; ++i) {
      const WheelState& w = c.wheel(i);
      if (w.grounded && (sealed(w.surface) || w.surface == SurfaceType::Rock)) dust_.smoke(id, i, w.contact, c.vel(), std::hypot(w.f.fx, w.f.fy) * w.f.slipSpeed, c.wheelWetness(i), dt);
    }
  };
  smoke(*car_, 0);
  for (size_t i = 0; i < field_.racers().size(); ++i)
    if (len(field_.racers()[i].car->pos() - followed().pos()) < 300.f) smoke(*field_.racers()[i].car, 1 + int(i));
  // and the steam out of a burst radiator, and the oil smoke of a broken engine: from under the bonnet's front, or a mid-engined car's engine cover (an electric
  // car's coolant never boils)
  auto steam = [&](const RaceCar& c, int id) {
    float& broken = smoking_[size_t(id)];
    broken = c.damage().power() > 0.f || c.electric() ? -1.f : std::max(broken, 0.f) + dt;
    const float t = c.blow().steam;
    if (t < 0.f && broken < 0.f) return;
    if (len(c.pos() - followed().pos()) > 300.f) return;
    const RaceCarSpec& s = c.spec();
    const bool mid = s.openWheels || s.frontWeight < 0.47f;
    const float road = 0.25f * (c.wheel(0).contact.z + c.wheel(1).contact.z + c.wheel(2).contact.z + c.wheel(3).contact.z);
    V3 at = c.pos() + c.rot().toMat3().col(0) * (mid ? -0.28f * s.boxSize.x : 0.34f * s.boxSize.x);
    at.z = road + (mid ? 0.75f : 0.62f) * s.boxSize.z;
    dust_.steam(id, at, c.vel(), road, t, dt);
    dust_.oil(id, at, c.vel(), road, broken, dt);
  };
  steam(*car_, 0);
  for (size_t i = 0; i < field_.racers().size() && i + 1 < smoking_.size(); ++i) steam(*field_.racers()[i].car, 1 + int(i));
  dust_.step(dt);
}

// the middle of a board on its way, near enough to hear it from
V3 Game::boardAt(const FallenBoard& b) const {
  const Obstacle& o = track_.obstacles()[size_t(b.index)];
  const float u = std::clamp(b.age / b.flight(), 0.f, 1.f);
  const V3 p = V3{o.x, o.y, 0.f} + b.along * (u * (b.reach() + 1.2f));
  return {p.x, p.y, track_.query(p.x, p.y).height + 1.5f * (1.f - u)};
}

bool Game::softAt(V3 p) const {
  const TrackHit q = track_.query(p.x, p.y);
  return surface(q.type).loose > 0.f || q.type == SurfaceType::Grass;
}

std::vector<Game::Sliding> Game::sliding(V3 ear) const {
  std::vector<Sliding> all;
  for (size_t i = 0; i < parts_.all().size(); ++i)
    if (const Part& q = parts_.all()[i]; q.slide > 0.3f) all.push_back({{q.p, q.size, q.slide, q.soft}, int(i)});
  for (size_t i = 0; i < knocked_.size(); ++i)
    if (const FallenBoard& b = knocked_[i]; b.slides() > 0.3f) {
      const V3 at = boardAt(b);
      all.push_back({{at, {b.kHigh, b.kWide, b.kThick}, b.slides(), softAt(at), true}, 1000 + int(i)});
    }
  auto loud = [&](const Sliding& s) { return s.plate.size.x * s.plate.size.y * s.plate.speed / std::max(dot(s.plate.at - ear, s.plate.at - ear), 1.f); };
  std::sort(all.begin(), all.end(), [&](const Sliding& a, const Sliding& b) { return loud(a) > loud(b); });
  return all;
}

constexpr float kTyreWide = 0.24f;  // m, near enough for what it runs over

// the windows a blow has just broken, as crumbs. Where each stands goes by the body's box (read off the models: the glass
// lies between 0.7 and 0.95 of a car's height); near enough for what lies on the road
void Game::breakGlass(RaceCar& c) {
  const RaceCarSpec& s = c.spec();
  const M3 R = c.rot().toMat3();
  const float mid = 0.5f * (c.hardpoint(0).x + c.hardpoint(2).x), wb = s.wheelbase, z = 0.82f * s.boxSize.z + s.modelZ();
  Pane p;
  while (c.takeGlass(p)) {
    if (len(c.pos() - followed().pos()) > 200.f) continue;
    const bool rear = p == Pane::Rear, front = p == Pane::FrontLeft || p == Pane::FrontRight;
    const float left = p == Pane::FrontLeft || p == Pane::BackLeft ? 1.f : -1.f;
    const V3 at = rear ? V3{mid - 0.48f * wb, 0.f, z} : V3{mid + (front ? 0.06f : -0.27f) * wb, left * 0.42f * s.boxSize.y, z};
    const V3 along = rear ? V3{0.f, 0.55f, 0.f} : V3{(front ? 0.17f : 0.11f) * wb, 0.f, 0.f}, out = rear ? V3{-1, 0, 0} : V3{0, left, 0};
    crumbs_.shed(c.pos() + R.mul(at), R.mul(along), R.mul({0.f, 0.f, 0.13f * s.boxSize.z}), R.mul(out), c.vel(), [this](float x, float y) { return track_.query(x, y).height; });
  }
}

void Game::shiftUp() {
  if (car_->electric() && gearWanted_ == 1) { setRegen(regen_ - 1); return; }
  if (gearWanted_ < 1 || car_->gearRatio(gearWanted_ + 1) > 0.f) ++gearWanted_;
}
void Game::reverse() { gearWanted_ = gearWanted_ < 0 ? 1 : -1; }
void Game::shiftItself(float dt) {
  if (gearWanted_ == 0 && in_.throttle > 0.05f && !start_.holding()) gearWanted_ = 1;
  if (gearWanted_ >= 1) gearWanted_ = autoGears_.step(*car_, gearWanted_, dt);
}
// (below neutral is reverse; the gearbox refuses it while rolling forwards. An electric car's selector wants a foot on the brake, as real ones do: without
// it these change the regeneration, standing still too, or there was no way back from coasting there)
void Game::shiftDown() {
  const bool moving = std::fabs(car_->speedMs()) > 1.f, braked = in_.brake > 0.1f;
  if (car_->electric() && gearWanted_ >= 0 && ((gearWanted_ == 1 && moving) || (!braked && regen_ < kOnePedal))) { setRegen(regen_ + 1); return; }
  gearWanted_ = std::max(gearWanted_ - 1, -1);
}

void Game::winch() {
  note(RaceTape::Act::Winch);
  if (!car_ || car_->spec().winchN <= 0.f) return;
  if (car_->hooked()) { car_->unhook(); return; }
  V3 at;
  if (car_->anchorAhead(track_, at)) car_->hook(at); else noTree_ = 3.f;
}

void Game::standBoards() {
  track_.setObstacles(obstaclesFor(trackIndex_));
  knocked_.clear();
  parts_.clear();
  strewn_.clear();
  crumbs_.clear();
  ruts_.clear();
  wake_.clear();
  cones_.reset();
}

void Game::resetToTrack() {
  note(RaceTape::Act::Reset);
  const V3 p = car_->pos();
  placeAt(track_.query(p.x, p.y).s);
}

void Game::standingStart(uint32_t seed) {
  tape_.reset();
  field_.clear();
  standBoards();
  car_->repair();  // (a fresh start from the grid; R, back onto the track, keeps the damage)
  placeAt(0.2f);  // the car's centre just over the line: the lap starts on the lights, not the line
  if (stageTimer_) { lap_ = *stageTimer_; stageTimer_.reset(); lap_.abandon(); }  // (after a race on it)
  start_.begin(seed);
  drift_.reset();
  if (zones_) zones_->reset();
}

void Game::raceTimer() {
  if (!lap_.stage()) return;
  stageTimer_ = std::make_unique<LapTimer>(lap_);
  lap_ = LapTimer(track_.length());
}

void Game::startRace(int n, int level, int laps, uint32_t seed, int playerPaint, int wanted) {
  newTape([=](Game& g) { g.startRace(n, level, laps, seed, playerPaint, wanted); });
  // the back of the grid (ES_GRID: another place on it, a check aid)
  const bool mixed = level >= kFieldLevels;
  const MixedGrid grid = MixedGrid(std::clamp(level - kFieldLevels, 0, 2));
  if (mixed) n = int(mixedLevels(grid).size());
  const char* place = std::getenv("ES_GRID");
  const int slot = place ? std::clamp(std::atoi(place), 0, n) : wanted >= 0 ? std::min(wanted, n) : n;
  if (mixed) field_.setup(mixedLevels(grid), cfg_, name_, seed, slot, playerPaint, setup_);
  else field_.setup(n, FieldLevel(std::clamp(level, 0, kFieldLevels - 1)), cfg_, name_, seed, slot, playerPaint, setup_);
  for (const Racer& r : field_.racers()) r.car->setRuts(&ruts_);
  mixed_ = mixed;
  field_.giveNumbers(seed, number_);
  car_->repair();  // (a race starts with a sound car)
  standBoards();
  V3 p; float h;
  Field::gridSlot(track_, slot, p, h);
  start_.cancel();
  car_->reset(p, h);
  gearWanted_ = 0;
  raceTimer();
  lap_.abandon();
  skids_.clearTracks();
  lastS_ = track_.query(p.x, p.y).s;
  playerS_ = lastS_;
  playerProg_ = lastS_ - track_.length();
  raceLaps_ = laps;
  raceClock_ = 0;
  playerFinish_ = -1;
  playerRelease_ = 0;
  handicap_ = false;
  chaseInit_ = false;
  head_.reset();
  back_.reset();
  daze_.reset();
  blows_ = car_->blow().count;
  bagged_ = false;
  start_.begin(seed);
  drift_.reset();
  if (zones_) zones_->reset();
}

void Game::startHandicap(const std::vector<Entrant>& others, const Entrant& player, int level, int laps, uint32_t seed,
                         int playerPaint) {
  newTape([=](Game& g) { g.startHandicap(others, player, level, laps, seed, playerPaint); });
  V3 p; float h;
  const float release = field_.setupHandicap(others, player, FieldLevel(std::clamp(level, 0, kFieldLevels - 1)), seed, playerPaint, p, h);
  waitToGo(p, h, release, laps, seed);
}

void Game::startTrailRace(const std::vector<Field::TrailEntrant>& others, uint32_t seed, int playerPaint) {
  newTape([=](Game& g) { g.startTrailRace(others, seed, playerPaint); });
  V3 p; float h;
  const float release = field_.setupTrail(others, seed, playerPaint, p, h);
  waitToGo(p, h, release, 1, seed);
}

void Game::waitToGo(V3 p, float h, float release, int laps, uint32_t seed) {
  for (const Racer& r : field_.racers()) r.car->setRuts(&ruts_);
  field_.giveNumbers(seed, number_);
  car_->repair();
  standBoards();
  start_.cancel();
  car_->reset(p, h);
  gearWanted_ = 0;
  raceTimer();
  lap_.abandon();
  skids_.clearTracks();
  lastS_ = track_.query(p.x, p.y).s;
  playerS_ = lastS_;
  playerProg_ = lastS_ - track_.length();
  raceLaps_ = laps;
  raceClock_ = 0;
  playerFinish_ = -1;
  playerRelease_ = release;
  handicap_ = true;
  mixed_ = false;
  chaseInit_ = false;
  head_.reset();
  back_.reset();
  daze_.reset();
  blows_ = car_->blow().count;
  bagged_ = false;
  start_.begin(seed);
  drift_.reset();
  if (zones_) zones_->reset();
}

int Game::playerLap() const {
  return std::clamp(int(std::floor(playerProg_ / track_.length())) + 1, 1, std::max(raceLaps_, 1));
}

void Game::placeAt(float s) {
  start_.cancel();
  driverSteer_ = 0.f; fine_ = {};  // (put down with the wheel straight and the feet off)
  ++placed_;
  car_->reset(track_.centre(s), track_.heading(s));
  if (zones_) zones_->reset();
  gearWanted_ = 0;
  lap_.abandon();
  lastS_ = s;
  playerS_ = s;
  chaseInit_ = false;
  head_.reset();
  back_.reset();
  daze_.reset();
  blows_ = car_->blow().count;
  bagged_ = false;
  skids_.clearTracks();
}

void Game::throwOff(float turn, float speed) {
  const float h = track_.heading(playerS_) + turn;
  car_->reset(track_.centre(playerS_), h);
  car_->setVelocity(V3{std::cos(h), std::sin(h), 0.f} * speed);
}

void Game::newTape(std::function<void(Game&)> start) {
  if (playing_) return;
  tape_ = std::make_shared<RaceTape>();
  tape_->number = number_;
  if (hiredBy_) tape_->begin.push_back(hiredBy_);
  tape_->begin.push_back(std::move(start));
}

bool Game::taping() const {
  return tape_ && !playing_ && tape_->seconds < RaceTape::kLongest && (playerFinish_ < 0.f || raceClock_ < playerFinish_ + RaceTape::kAfter);
}

void Game::play(std::shared_ptr<const RaceTape> tape) {
  playing_ = true;
  tape_ = std::const_pointer_cast<RaceTape>(tape);  // (never written to while playing)
  at_ = didAt_ = 0;
  watched_ = owed_ = 0.f;
  number_ = tape_->number;
  for (const auto& f : tape_->begin) f(*this);
}

void Game::watch(float dt, float most) {
  const auto began = std::chrono::steady_clock::now();
  owed_ += dt;
  // (a frame is due once half of it is: at the rate it was driven at, one for each picture, whatever the clock's jitter)
  while (!watchedAll() && owed_ >= 0.5f * tape_->moments[at_].dt) {
    const RaceTape::Moment& m = tape_->moments[at_];
    for (; didAt_ < tape_->did.size() && tape_->did[didAt_].before <= at_; ++didAt_) {
      const RaceTape::Did& d = tape_->did[didAt_];
      if (d.act == RaceTape::Act::Reset) resetToTrack();
      else if (d.act == RaceTape::Act::Winch) winch();
      else addAir(d.by);
    }
    setWeather(m.weather);
    setOil(m.oil);
    setDamage(m.damage);
    setHelp(m.line, m.steerHelp);
    airAndRoad_ = m.air;
    gearWanted_ = m.gear; regen_ = m.regen;
    tc_ = m.traction; esc_ = m.stability; diffLock_ = m.diffLock; low_ = m.low;
    update(m.keys, m.dt, m.aheadPa);
    ++at_;
    owed_ -= m.dt;
    watched_ += m.dt;
    if (std::chrono::duration<float>(std::chrono::steady_clock::now() - began).count() > most) { owed_ = std::min(owed_, 0.f); break; }
  }
}

void Game::follow(int racer) {
  follow_ = racer >= 0 && racer < int(field_.racers().size()) ? racer : -1;
  if (follow_ >= 0 && cam_ != CameraMode::Trackside) cam_ = CameraMode::Chase;
  chaseInit_ = false;
  back_.reset();
  if (cam_ == CameraMode::Trackside) { tv_.reset(); tv_.step(trackIndex_, followed().pos(), followed().vel(), 0.f); }
}

float Game::catchUp(const DriverKeys& k, float dt, float aheadPa, bool shifts, float most) {
  const auto began = std::chrono::steady_clock::now();
  const float due = std::min(dt, kMakeUp);
  const int frames = due > kLongFrame ? int(std::ceil(due * 60.f)) : 1;
  if (most < 0.f) most = 0.5f * dt;
  int done = 0;
  while (done < frames) {
    if (shifts) shiftItself(due / float(frames));
    update(k, due / float(frames), aheadPa);
    ++done;
    if (std::chrono::duration<float>(std::chrono::steady_clock::now() - began).count() > most) break;
  }
  const float held = dt - due * float(done) / float(frames);
  if (held > 0.f) lap_.hold(held);
  return std::max(held, 0.f);
}

void Game::update(const DriverKeys& k, float dt, float aheadPa) {
  dt = std::min(dt, kLongFrame);  // (the clocks go by what the cars are stepped by)
  if (taping()) {
    tape_->moments.push_back({k, dt, aheadPa, airAndRoad_, int8_t(gearWanted_), int8_t(regen_), int8_t(weather_), int8_t(oilMode_),
                              tc_, esc_, diffLock_, low_, showLine_, steerHelp_, damageOn_});
    tape_->seconds += dt;
  }
  // steering: the driver's input sets the front tyres' slip angle from where
  // the front axle is travelling (RaceCar::steerFor): counter-steer in a slide
  // stays in reach, and with no input the wheels self-align into the slide.
  // Keys slew the input to full over 0.4 s; the pad sets it directly.
  if (k.padActive) {
    driverSteer_ = k.padSteer;
    in_.throttle = k.padThrottle;
    in_.brake = k.padBrake;
  } else if (k.fine) {
    // keys set the pedals' depths and the steering's position (FineKeys.h)
    FineTargets to = fineTargets(k.fineKeys);
    if (car_->electric()) to.throttle = quarters(to.throttle);  // (its pedal asks for a speed: 40, 80, 120 and 160 mph)
    fine_.step(to, dt);
    driverSteer_ = k.mouse ? k.mouseSteer : -fine_.steer;  // (here + steers left)
    in_.throttle = fine_.throttle;
    in_.brake = fine_.brake;
  } else {
    const float target = (k.left ? 1.f : 0.f) - (k.right ? 1.f : 0.f);
    const float rate = (target == 0.f || target * driverSteer_ < 0.f) ? 4.f : 2.5f;
    if (k.mouse && target == 0.f) driverSteer_ = k.mouseSteer;
    else driverSteer_ = approach(driverSteer_, target, rate * dt);
    // a key presses the pedal over ~0.8 s (throttle) or ~0.25 s (brake) and
    // lifts it quickly, so a tap gives part throttle and power comes in progressively
    in_.throttle = approach(in_.throttle, k.up ? 1.f : 0.f, (k.up ? 1.25f : 8.f) * dt);
    in_.brake = approach(in_.brake, k.down ? 1.f : 0.f, (k.down ? 4.f : 8.f) * dt);
  }
  if (guide_) {
    float wet = 0;
    for (int i = 0; i < 4; ++i) wet += 0.25f * car_->wheelWetness(i);
    guide_->setGrip(wetGrip(track_.roadSurface(), std::round(wet * 10.f) / 10.f, 30.f, car_->spec().slicks));
  }
  in_.steer = car_->steerFor(guide_ && steerHelp_ && !start_.holding() ? Guide::helped(driverSteer_, guide_->steer(*car_)) : driverSteer_);
  // the start: held on the brakes under the lights (the driver may rev), then
  // timed from the moment they go out
  if (start_.holding()) in_.brake = 1.f;
  if (start_.update(dt, in_.throttle, car_->speedMs())) {
    lap_.startStanding();
    if (!k.down && k.padBrake <= 0.f) in_.brake = 0.f;  // off the brakes at once
  }
  in_.handbrake = approach(in_.handbrake, k.handbrake ? 1.f : 0.f, (k.handbrake ? 4.f : 10.f) * dt);
  in_.tractionControl = tc_;
  in_.stability = esc_;
  in_.diffLock = diffLock();
  in_.low = low_;
  in_.reel = car_->hooked();
  noTree_ = std::max(noTree_ - dt, 0.f);
  noReverse_ = car_->gear() < 0 ? 0.f : std::max(noReverse_ - dt, 0.f);
  in_.regen = regen_;
  // the gearbox may refuse a downshift; keep asking for what the driver chose
  in_.gear = gearWanted_;
  // the gearbox works its own clutch; the pedal opens it besides: a foot down in a tenth of a second, and off it as quickly (priors: a kick's)
  clutchPedal_ = approach(clutchPedal_, k.clutch ? 1.f : 0.f, 10.f * dt);
  in_.clutch = 1.f - clutchPedal_;

  accum_ += dt;
  int n = 0;
  // the water on the road: each tyre's share, then the weather's change
  roadUnder(*car_, dt);
  rubber_.step(dt, raining() ? kRainMmH : 0.f);
  if (raining() && (leavesIn_ -= dt) < 0.f) { leavesIn_ = 0.25f; leaves_ = leafiness(trackIndex_, car_->pos()); }
  water_.step(dt, raining() ? kRainMmH : 0.f);
  glass_.step(dt, ontoGlass(), car_->airSpeed(), len(facing_) > 0.f ? facing_ : V3{0, 0, 1});
  // the rivals' glass and wipers (their screens' slope: a common one). On the grid no two are in step
  constexpr V3 kSlope{0.5f, 0.f, 0.866f};
  const auto& rivals = field_.racers();
  if (theirGlass_.size() != rivals.size()) {
    theirGlass_.assign(rivals.size(), {});
    for (size_t i = 0; i < rivals.size(); ++i) {
      if (weather_ >= 2 && !cold()) theirGlass_[i].soak(40.f);
      for (size_t k = 0; k < 17 * (i + 1); ++k) theirGlass_[i].step(1.f / 60.f, ontoGlass(), 0.f, kSlope);
    }
  }
  for (size_t i = 0; i < rivals.size(); ++i) theirGlass_[i].step(dt, ontoGlass(), rivals[i].car->airSpeed(), kSlope);
  // rain softens a stage's ground over minutes; it firms up far slower (both priors)
  soak_ += ((raining() ? 1.f : 0.f) - soak_) * (1.f - std::exp(-dt / (raining() ? 240.f : 1800.f)));
  if (field_.active()) {
    // the field's road: the same water and grime under their tyres
    float wsum = 0;
    field_.applySurface([&](RaceCar& c) {
      roadUnder(c, dt);
      for (int i = 0; i < 4; ++i) wsum += c.wheelWetness(i);
    }, wetGrip(track_.roadSurface(), fieldWet_, 30.f, car_->spec().slicks) * (track_.kind() == TrackKind::Rally ? 1.f - 0.06f * std::round(soak_ * 5.f) / 5.f : 1.f));  // (the ruts' mud)
    // (the grip they believe the road has: the wet grip at 30 m/s for the water
    // under them, as of the last frame, in steps so the plan is not redrawn often)
    fieldWet_ = std::round(wsum / float(4 * field_.racers().size()) * 20.f) / 20.f;
  }
  // a handicap: the player waits for their release on the brakes
  if (handicap_ && field_.active() && (start_.holding() || raceClock_ < playerRelease_) && playerRelease_ > 0.f) {
    in_.brake = 1.f;
    in_.throttle = 0.f;
  }
  const V3 eye = seat();
  const HeadRoom room = headRoom(style_.eye, style_.steeringWheel, car_->spec().openWheels);
  while (accum_ >= kDt) {
    if (!oil_.empty()) roadUnder(*car_, 0.f);  // (a patch is crossed in a few steps)
    if (field_.active()) field_.step(kDt, start_.holding(), *car_, aheadPa);
    else { car_->setSlipstream(1.f, 1.f); car_->setSideAir(0.f); }
    if (replay_) {
      if (!replay_->over()) in_ = replay_->drive(*car_, kDt);
      gearWanted_ = in_.gear;
      aheadPa = hiredBoost_.step(cfg_.turbo, car_->boostThrottle(), car_->engineRpm(), car_->redlineRpm(), kDt);
    } else if (hired_) {
      chauffeurDrives(kDt);
      in_.steer = turned(car_->steerAsked(), in_.steer, handsRate(car_->spec(), car_->speedMs()) * kDt);
      aheadPa = hiredBoost_.step(cfg_.turbo, car_->boostThrottle(), car_->engineRpm(), car_->redlineRpm(), kDt);
    }
    car_->step(in_, kDt, aheadPa);
    {
      const M3 R = car_->rot().toMat3();
      bagTime_ = car_->damage().airbag() ? std::max(bagTime_, 0.f) + kDt : -1.f;
      if (const es::Blow& b = car_->blow(); b.count != blows_ || (b.bag && !bagged_)) {
        daze_.blow(b.speed * b.soft, b.bag && !bagged_);
        blows_ = b.count;
        bagged_ = b.bag;
      }
      daze_.step(kDt);
      head_.step(car_->vel() + cross(car_->angVel(), R.mul(eye)), R, room, kDt, bagTime_);
    }
    // boards knocked down: out of the way for everyone, and thrown on
    auto knock = [&](RaceCar& c) {
      const int k = c.takeKnocked();
      if (k < 0) return;
      knocked_.push_back(FallenBoard::struck(track_, k, c.vel()));
      const FallenBoard& b = knocked_.back();
      parts_.strikes({boardAt(b), {b.kHigh, b.kWide, b.kThick}, b.leaves(), false, true});  // off its post
      track_.knockDown(k);
    };
    knock(*car_);
    for (const Racer& r : field_.racers()) knock(*r.car);
    for (FallenBoard& b : knocked_) {
      const bool up = b.age < b.flight();
      b.age += kDt;
      if (!up || b.age < b.flight()) continue;
      const V3 at = boardAt(b);
      parts_.strikes({at, {b.kHigh, b.kWide, b.kThick}, b.slaps(), softAt(at), true});
    }
    accum_ -= kDt;
    ++n;
  }
  // pieces of the cars: off with each blow, about the track, and under whoever comes next
  {
    auto body = [&](RaceCar& c, int index) {
      const M3 R = c.rot().toMat3();
      Loose l;
      while (c.takeLoose(l)) parts_.shed(c.pos() + R.mul(l.at), R.mul(l.out), c.vel(), l.crush, l.wing, index, l.mirror);
      breakGlass(c);
      if (const int cut = parts_.all().empty() ? -1 : parts_.hit(c.pos(), R.col(0), R.col(1), 0.5f * c.spec().boxSize.x, 0.5f * c.spec().boxSize.y, c.vel(), c.spec().trackF, kTyreWide); cut >= 0) c.puncture(cut);
      if (!parts_.all().empty() && parts_.knock().speed > 0.f) { const Parts::Knock& k = parts_.knock(); c.struckBy(k.at, k.speed, k.kilos, k.wide); }
    };
    body(*car_, -1);
    for (size_t i = 0; i < field_.racers().size(); ++i) body(*field_.racers()[i].car, int(i));
    const float h = float(n) * kDt;
    const int steps = std::max(int(std::ceil(h / 0.005f)), 1);  // (5 ms: a tumbling plate's own time)
    for (int i = 0; i < steps && n > 0 && !parts_.all().empty(); ++i)
      parts_.step(h / float(steps), [this](float x, float y, float& z, V3& nrm) {
        const TrackHit q = track_.query(x, y);
        z = q.height;
        nrm = q.normal;
        return surface(q.type).loose > 0.f || q.type == SurfaceType::Grass;
      });
  }
  if (!cones_.all().empty() && n > 0) {
    const auto heard = [&](const Cones::Struck& s) { parts_.strikes({s.at, {0.45f, 0.30f, 0.003f}, s.speed, softAt(s.at)}); };  // (a thin plastic sheet, bent round: a prior)
    const M3 R = car_->rot().toMat3();
    const V3 b = car_->spec().boxSize;
    cones_.hit(car_->pos() + R.col(2) * 0.10f, R, {0.5f * b.x, 0.5f * b.y, 0.5f * b.z}, car_->vel(), car_->angVel(), heard);
    cones_.step(float(n) * kDt, [this](float x, float y) {
      const TrackHit q = track_.query(x, y);
      return Cones::Under{q.height, q.normal, q.inward, std::fabs(q.lateral) - track_.barrier(q.lateral)};
    }, heard);
  }
  // the people beside the track, by where the cars are now: as drawn, nobody is ever under one
  seen_.clear();
  seen_.push_back(seenFrom(*car_));
  for (const Racer& r : field_.racers()) seen_.push_back(seenFrom(*r.car));
  people_.step(track_, seen_, dt);
  if (gearWanted_ < 0 && car_->gear() >= 0 && n > 0) noReverse_ = 2.f;
  gearWanted_ = car_->gear();  // a refused downshift snaps back to the gear held

  // skid marks: rubber where a tyre slides past its grip peak on tarmac or
  // kerb (within it the patch grips and lays no rubber), dirt tracks on grass
  // and gravel
  {
    // (and the rivals' the same: they share the road)
    auto mark = [&](const RaceCar& c, int pen, int i, float tanPeak, float ratioPeak, const M3& R) {
      const WheelState& w = c.wheel(i);
      const bool dirt = w.surface == SurfaceType::Grass || w.surface == SurfaceType::Gravel || w.surface == SurfaceType::Wall ||
                        w.surface == SurfaceType::Dirt || w.surface == SurfaceType::Snow || w.surface == SurfaceType::DeepSnow ||
                        w.surface == SurfaceType::Sand || w.surface == SurfaceType::Mud;
      const float load = std::min(w.load / 3500.f, 1.3f);
      const float k = dirt ? std::min((w.surface == SurfaceType::Grass ? 0.05f : 0.18f) + 0.14f * w.f.slipSpeed, 0.95f)  // (turf rolled over lies down, PressedTurf; slid over it is torn to the soil)
                                * load * (std::fabs(c.speedMs()) > 1.f ? 1.f : 0.f)
                           : clampf((w.f.slipSpeed - 2.f) / 6.f, 0.f, 1.f) * load *
                                 clampf(std::max(std::fabs(w.f.slipRatio) / ratioPeak, std::fabs(std::tan(w.f.slipAngle)) / tanPeak) - 1.1f, 0.f, 1.f);
      skids_.update(pen + i, w.grounded && k > 0.03f, w.contact + V3{0, 0, Ruts::soft(w.surface) ? std::max(ruts_.depth(w.contact.x, w.contact.y), 0.f) : 0.f}, R.col(1), R.col(2), dirt ? 0.28f : 0.22f, std::min(k, 1.f), dirt);
      if (w.surface == SurfaceType::Gravel) stones_[pen + i] = true;
      else if (w.surface == SurfaceType::Grass) stones_[pen + i] = false;
      if (w.grounded && sealed(w.surface)) {
        V3 way = c.vel();
        way.z = 0.f;
        const float v = len(way);
        if (v > 0.5f) {
          way = way * (1.f / v);
          strewn_.roll(w.contact, way, c.vel(), 0.11f, debris_);
          strewn_.shed(w.contact, way, w.tyreDirt, stones_[pen + i], v * dt);
        }
      }
      // (a car's weight lays grass down whether the wheel slides or not; a lightly loaded one less so: a prior)
      rollTurf(pen + i, w.grounded && (w.surface == SurfaceType::Grass || (track_.kind() == TrackKind::Rally && dirt)), w.contact, 0.13f, clampf(0.4f + 0.6f * load, 0.f, 1.f));
    };
    int pen = SkidMarks::kRivalPens;
    for (const Racer& r : field_.racers()) {
      const float tp = std::tan(peakSlipAngle(r.car->spec().tyre)), rp = peakSlipRatio(r.car->spec().tyre);
      const M3 Rr = r.car->rot().toMat3();
      for (int i = 0; i < 4; ++i) mark(*r.car, pen, i, tp, rp, Rr);
      pen += 4;
    }
    const float tanPeak = std::tan(peakSlipAngle(car_->spec().tyre)), ratioPeak = peakSlipRatio(car_->spec().tyre);
    const M3 R = car_->rot().toMat3();
    for (int i = 0; i < 4; ++i) {
      const WheelState& w = car_->wheel(i);
      mark(*car_, 0, i, tanPeak, ratioPeak, R);
      // grass, soil and stones thrown up off the track
      if (w.grounded) {
        const float c = std::cos(w.steerAngle), sn = std::sin(w.steerAngle);
        V3 fwd = R.col(0) * c + R.col(1) * sn;
        fwd.z = 0.f;
        if (len(fwd) > 1e-3f) {
          debris_.emit(w.surface, w.contact, norm(fwd), car_->vel(), w.f.slipSpeed, w.load / 3500.f, dt, car_->wheelWetness(i));
          if (i < 2 && w.water > 0.05f) debris_.part(w.contact + V3{0, 0, w.water} + R.col(1) * (i == 0 ? 0.12f : -0.12f) + norm(fwd) * 0.3f, norm(V3{R.col(1).x, R.col(1).y, 0.f}) * (i == 0 ? 1.f : -1.f), car_->vel(), w.water, dt);
          if (w.water > 0.03f) debris_.spray(w.contact + V3{0, 0, w.water}, norm(fwd), car_->vel(), std::min(6.f * w.water, 1.5f), dt);  // (a ford's, thrown from its surface)
          else if (sealed(w.surface)) debris_.spray(w.contact, norm(fwd), car_->vel(), std::min(car_->wheelWetness(i), 1.5f), dt);
          else if (w.surface == SurfaceType::Dirt) debris_.spray(w.contact, norm(fwd), car_->vel(), 0.4f * std::min(car_->wheelWetness(i), 1.f), dt);
        }
      }
    }
    CarHull hull{car_->pos(), R, {}, {}};
    bodyBox(car_->spec(), hull.lo, hull.hi);
    debris_.step(dt, [this](float x, float y) { return track_.query(x, y).height; }, &hull, [this](const DebrisParticle& q) {
      // (on the road it stays; in grass or gravel it is lost)
      if (q.kind == DebrisKind::Grass || !sealed(track_.query(q.p.x, q.p.y).type)) return false;
      strewn_.lay({q.p, q.size, q.seed, q.kind});
      return true;
    });
    sparks_.rub(car_->takeRub(), dt);
    for (const Racer& r : field_.racers()) {
      const Rub b = r.car->takeRub();
      if (len(r.car->pos() - followed().pos()) < 200.f) sparks_.rub(b, dt);
    }
    wake_.step(track_, *car_, std::min(dt, 0.05f));
    crumbs_.step(std::min(dt, 0.05f), [this](float x, float y) { return track_.query(x, y).height; });
    sparks_.step(dt, [this](float x, float y) { return track_.query(x, y).height; });
    raiseDust(dt);
  }

  // lap timing: the line is at s = 0; a lap counts when s wraps forwards
  const V3 p = car_->pos();
  const TrackHit h = track_.query(p.x, p.y);
  const float L = track_.length();
  float ds = h.s - lastS_;
  if (ds < -0.5f * L) ds += L;
  if (ds > 0.5f * L) ds -= L;
  distance_ += std::fabs(ds);
  // on the track: a wheel on the tarmac or a kerb (the track-limits rule)
  bool onTrack = false;
  for (int i = 0; i < 4; ++i) {
    const SurfaceType t = car_->wheel(i).surface;
    onTrack = onTrack || t == SurfaceType::Tarmac || t == SurfaceType::Kerb || t == SurfaceType::Dirt || t == SurfaceType::Snow || t == SurfaceType::Sand || t == SurfaceType::Mud || t == SurfaceType::Rock;
  }
  lap_.update(h.s, dt, pose(), onTrack);
  if (car_->spec().drift && !start_.holding()) {
    // (a blow: more speed lost in a frame than any brake takes off)
    const M3 R = car_->rot().toMat3();
    drift_.update(dot(car_->vel(), R.col(0)), dot(car_->vel(), R.col(1)), onTrack, len(car_->vel() - lastVel_) > 1.5f + 25.f * dt, dt);
    sinceZone_ += dt;
    if (zones_ && zones_->update(*car_, drift_.on())) {
      drift_.zone(zones_->share(), zones_->zones()[size_t(zones_->last())].clip);
      sinceZone_ = 0.f;
    }
  }
  lastVel_ = car_->vel();
  lastS_ = h.s;
  // the driver looks into the road ahead while going along it; in a slide, along the way the car goes rather than its nose
  {
    const V3 v{car_->vel().x, car_->vel().y, 0.f}, f = car_->rot().toMat3().col(0);
    const float speed = len(v), road = track_.heading(h.s);
    float want = 0.f;
    if (speed > 3.f) {
      const float along = (v.x * std::cos(road) + v.y * std::sin(road)) / speed;
      const float slip = std::remainder(std::atan2(v.y, v.x) - std::atan2(f.y, f.x), 6.2831853f);
      const float k = clampf((speed - 3.f) / 7.f, 0.f, 1.f) * clampf((along - 0.7f) / 0.2f, 0.f, 1.f);
      const float over = std::copysign(std::max(std::fabs(slip) - 0.10f, 0.f), slip);  // (a tyre's own slip angle is no slide)
      if (std::fabs(slip) < 1.6f) want = Head::kShare * k * (Head::into(track_, h.s, speed, car_->gripAccel(speed, 1.f)) + over);
    }
    head_.look(want, dt);
  }
  // the race: the clock from the lights going out, everyone's progress
  if (field_.active()) {
    if (!start_.holding()) raceClock_ += dt;
    field_.track(raceClock_, raceLaps_);
    playerProg_ += Field::advance(track_, car_->pos(), playerS_);
    if (field_.timed()) { if (playerFinish_ < 0.f) playerFinish_ = field_.finishTimed(playerProg_, raceClock_); }
    else if (playerFinish_ < 0.f && playerProg_ >= float(raceLaps_) * track_.length()) playerFinish_ = raceClock_;
  }

  if (cam_ == CameraMode::Trackside) tv_.step(trackIndex_, followed().pos(), followed().vel(), dt);

  // (of whichever car the cameras are on)
  const RaceCar& seen = followed();
  // chase camera: follows heading tightly with bounded speed/accel elasticity
  const M3 R = seen.rot().toMat3();
  const V3 f = R.col(0);
  const V3 flat = norm(V3{f.x, f.y, 0});
  const V3 vh{seen.vel().x, seen.vel().y, 0.f};
  const float spd = len(vh);
  back_.step(seen.gear(), dot(seen.vel(), f), dt);
  const V3 way = vh * ((back_.on() ? -1.f : 1.f) / std::max(spd, 0.1f));  // (backing: the way its nose trails)
  const V3 wantFwd = spd > 5.f ? norm(flat * 0.65f + way * 0.35f) : flat;
  if (!chaseInit_) {
    chaseFwd_ = flat;
    chaseZ_ = seen.pos().z;
    chasePull_ = 0.f;
    chasePrevSpeed_ = spd;
    chaseInit_ = true;
  }
  chaseFwd_ = norm(chaseFwd_ + (wantFwd - chaseFwd_) * (1.f - std::exp(-dt * 8.5f)));
  chaseZ_ += (seen.pos().z - chaseZ_) * (1.f - std::exp(-dt * 12.f));
  const float accel = dt > 1e-4f ? (spd - chasePrevSpeed_) / dt : 0.f;
  chasePrevSpeed_ = spd;
  const float wantPull = clampf(spd / 12.f, 0.f, 7.0f) + clampf(accel * 0.03f, -0.35f, 0.45f);
  chasePull_ += (wantPull - chasePull_) * (1.f - std::exp(-dt * 5.f));
}

// the circuit's layout, hashed (FNV-1a over centre-line points every 50 m), so a
// record set on another layout is not raced against
uint32_t Game::trackId() const {
  uint32_t h = 2166136261u;
  for (float s = 0; s < track_.length(); s += 50.f) {
    const V3 p = track_.centre(s);
    for (int v : {int(std::lround(p.x * 10.f)), int(std::lround(p.y * 10.f))}) {
      h ^= uint32_t(v);
      h *= 16777619u;
    }
  }
  return h;
}

CarPose Game::pose() const {
  CarPose p;
  p.pos = car_->pos();
  p.rot = car_->rot();
  p.steer = car_->wheel(0).steerAngle;
  p.spinF = car_->wheel(0).spinAngle;
  p.spinR = car_->wheel(2).spinAngle;
  p.wheel = in_.steer; p.throttle = in_.throttle; p.brake = in_.brake; p.handbrake = in_.handbrake; p.gear = in_.gear; p.low = in_.low; p.locked = in_.diffLock;
  return p;
}

V3 Game::onCar(V3 model) const {
  // (model frame: origin on the ground mid-wheelbase)
  return model + V3{0.5f * (car_->hardpoint(0).x + car_->hardpoint(2).x), 0.f, car_->spec().modelZ()};
}
V3 Game::seat() const { return onCar(style_.eye); }

void Game::setCamera(CameraMode m) {
  if (m == CameraMode::Trackside && cam_ != m) { tv_.reset(); tv_.step(trackIndex_, followed().pos(), followed().vel(), 0.f); }
  cam_ = m;
}

Camera Game::camera() const {
  Camera c;
  const RaceCar& seen = followed();
  const M3 R = car_->rot().toMat3();
  if (cam_ == CameraMode::Chase || cam_ == CameraMode::Follow) {
    const bool follow = cam_ == CameraMode::Follow;
    const float dist = follow ? 4.6f + 0.6f * chasePull_ : 6.0f + chasePull_;
    // reversing, it has swung round to the front, and looks back over the car
    const float behind = lookBack_ ? 1.f : back_.share();
    // looking where the driver looks (Head::into): it swings out round the car by some of that angle, and turns its own view by the
    // rest, so that the car stays in the picture and the bend comes into the middle of it (the share: a prior)
    const float look = follow ? head_.yaw() * (1.f - behind) : 0.f, round = 0.6f * look, turn = look - round;
    const float a = 3.1415927f * behind + round, ca = std::cos(a), sa = std::sin(a);
    const V3 along{chaseFwd_.x * ca - chaseFwd_.y * sa, chaseFwd_.x * sa + chaseFwd_.y * ca, chaseFwd_.z};
    c.eye = V3{seen.pos().x, seen.pos().y, chaseZ_} - along * dist + V3{0, 0, (follow ? 1.85f : 2.15f) + 0.08f * chasePull_};
    if (behind > 0.f) c.eye.z = std::max(c.eye.z, track_.query(c.eye.x, c.eye.y).height + 1.2f);  // (backing down a climb, the hill is there)
    c.at = seen.pos() + V3{0, 0, 0.78f} + along * 0.6f;
    if (follow) {
      const V3 d = c.at - c.eye;
      const float ct = std::cos(turn), st = std::sin(turn);
      c.at = c.eye + V3{d.x * ct - d.y * st, d.x * st + d.y * ct, d.z};
    }
    c.fovYDeg = 59.f + clampf((len(seen.vel()) - 15.f) * 0.06f, 0.f, 3.f);
    c.nearPlane = 0.35f;
  } else if (cam_ == CameraMode::Bonnet || (cam_ == CameraMode::Cockpit && lookBack_ && car_->spec().openWheels)) {
    // fixed to the car (a racing driver is belted in too tight to turn round: their look back is from here too)
    const bool behind = lookBack_ || back_.on();
    c.eye = car_->pos() + R.mul(onCar(behind ? style_.bootEye : style_.bonnetEye));
    c.at = c.eye + R.mul(V3{behind ? -10.f : 10.f, 0.f, -0.6f});
    c.up = R.mul(V3{0, 0, 1});
    c.fovYDeg = 60;
    c.nearPlane = 0.12f;
  } else if (cam_ == CameraMode::Trackside) {
    // a television camera (Television.h). A long lens: the car (and ~2 m round it) fills a fixed share of the frame, so the
    // background is drawn in, as in race photographs
    c.at = seen.pos() + V3{0, 0, 0.5f};
    c.eye = tv_.eye();
    const float d = std::max(len(c.at - c.eye), 1.f);
    c.fovYDeg = clampf(2.f * std::atan(4.f / d) * 57.29578f, 3.f, 55.f);
  } else {
    // the driver's eye, moved with the head (Head.h)
    // (an open racing car's driver is belted in too tight to turn round, and has nothing to see past: the mirrors)
    const float round = car_->spec().openWheels ? 0.f : lookBack_ ? 1.f : back_.share(), side = seat().y >= 0.f ? 1.f : -1.f;
    V3 eye = seat() + head_.offset() * headScale_;
    eye.y -= side * round * std::min(LookBack::kLean, std::fabs(seat().y));
    const float yaw = head_.yaw() * headScale_ * (1.f - round) - side * LookBack::kYaw * round, down = 0.035f + head_.pitch() * headScale_, roll = head_.roll() * headScale_;
    const V3 fwd{std::cos(yaw) * std::cos(down), std::sin(yaw) * std::cos(down), -std::sin(down)};
    c.eye = car_->pos() + R.mul(eye);
    c.at = c.eye + R.mul(fwd * 10.f);
    c.up = R.mul(Quat::axisAngle(fwd, roll).rotate(V3{0, 0, 1}));
    c.fovYDeg = 60;
    c.nearPlane = car_->spec().openWheels ? 0.10f : 0.16f;  // (their own arms come up close as they turn the wheel)
  }
  return c;
}

void Game::chauffeur(float wreckAt, float turn, float tug, float late, const DriverSkill& skill) {
  hiredBy_ = [=](Game& g) { g.chauffeur(wreckAt, turn, tug, late, skill); };
  hiredLine_ = std::make_unique<RacingLine>(driverLine(track_, car_->spec(), skill));
  hired_ = std::make_unique<Driver>(track_, *hiredLine_, *car_, skill);
  hiredTrail_ = track_.trail() ? std::make_unique<TrailDriver>(track_) : nullptr;
  hiredDrift_ = car_->spec().drift ? std::make_unique<DriftDriver>(track_, *car_) : nullptr;
  wreckAt_ = wreckAt;
  wreckTurn_ = turn;
  wreckTug_ = tug;
  wreckLate_ = late;
  wrecking_ = 0;
  hiredGrip_ = 1.f;
}

void Game::setHelp(bool line, bool steering) {
  const bool can = !track_.trail();
  showLine_ = can && line;
  steerHelp_ = can && steering;
  if (!showLine_ && !steerHelp_) guide_.reset();
  else if (!guide_) guide_ = std::make_unique<Guide>(track_, *car_);
}

void Game::replay(const GhostLap& lap) {
  setDamage(false);
  replay_ = std::make_unique<Replay>(lap);
  replay_->begin(*car_);
  const V3 p = car_->pos();
  lastS_ = track_.query(p.x, p.y).s;
  lastVel_ = car_->vel();
  lap_.abandon();
  chaseInit_ = false;
}

void Game::chauffeurDrives(float dt) {
  // the grip they believe a wet road has, as the field's drivers (above)
  float wet = 0;
  for (int i = 0; i < 4; ++i) wet += 0.25f * car_->wheelWetness(i);
  const float g = wetGrip(track_.roadSurface(), std::round(wet * 20.f) / 20.f, 30.f, car_->spec().slicks);
  if (std::fabs(g - hiredGrip_) > 0.004f) {
    hired_->setGrip(hiredGrip_ = g);
    if (hiredDrift_) hiredDrift_->setGrip(g);
  }
  const M3 R = car_->rot().toMat3();
  const float yaw = std::atan2(R.col(0).y, R.col(0).x);
  if (wrecking_ == 0 && wreckAt_ >= 0.f && (lap_.stage() || distance_ > track_.length()) && lastS_ >= wreckAt_ && lastS_ < wreckAt_ + 30.f) {
    wrecking_ = 1;
    wreckYaw_ = yaw + wreckTurn_;
    wreckT_ = 0.f;
  }
  if (wrecking_ == 1 && car_->damage().power() <= 0.f) wrecking_ = 2;
  const RaceInput was = in_;
  if (hiredTrail_) {
    if (start_.holding() || (field_.timed() && raceClock_ < playerRelease_)) hiredWait_ = 0.25f;
    if (hiredWait_ > 0.f) {  // (waiting is not being stuck)
      hiredWait_ -= dt;
      in_ = RaceInput{};
      in_.brake = 1.f;
      driverSteer_ = 0.f;
      gearWanted_ = 0;
      return;
    }
    // the winch when three runs have failed; let go a car's length or three past where they stuck, or after a minute and a half
    if (hiredTrail_->wantsWinch() && !car_->hooked()) {
      winch();
      hookedAt_ = lastS_;
      hookedFor_ = 0.f;
      if (!car_->hooked()) hiredTrail_->winched();  // (no tree: they try again)
    } else if (car_->hooked() && ((hookedFor_ += dt) > 90.f || lastS_ > hookedAt_ + 14.f || len(car_->ropeTo() - car_->ropeFrom()) < 7.f)) {
      car_->unhook();
      hiredTrail_->winched();
    }
    if (field_.timed()) hiredTrail_->setOthers(field_.around(field_.racers().size()));
    in_ = hiredTrail_->drive(*car_, dt);
    in_.reel = car_->hooked();
    low_ = in_.low;
    diffLock_ = in_.diffLock;
    driverSteer_ = 0.f;
    gearWanted_ = in_.gear;
    return;
  }
  in_ = hiredDrift_ ? hiredDrift_->drive(*car_, dt) : hired_->drive(*car_, dt);
  in_.tractionControl = tc_;
  in_.stability = esc_;
  if (wrecking_ == 1) {
    wreckT_ += dt;
    const float left = std::remainder(wreckYaw_ - (wreckT_ < wreckLate_ ? wreckTurn_ : 0.f) - yaw, 6.2831853f);
    in_.handbrake = wreckTug_ >= 0.f && wreckT_ > wreckLate_ + wreckTug_ ? 1.f : 0.f;
    in_.throttle = in_.handbrake > 0.f ? 0.f : 1.f; in_.brake = 0.f; in_.gear = car_->gear();
    // (the drift setup's steering catches a slide by itself: here the driver holds it on)
    in_.steer = car_->spec().drift && wreckT_ >= wreckLate_ ? std::clamp(0.6f * left, -0.3f, 0.3f) : car_->steerFor(std::clamp(3.f * left, -1.f, 1.f));
  } else if (wrecking_ == 2) {
    in_ = was;
    in_.throttle = 0.f; in_.brake = 0.4f; in_.handbrake = 0.f; in_.steer *= 0.999f; in_.gear = car_->gear();
  }
  // on the grid: the wheel straight, the foot on the brake, and off it a person's quarter of a second after the lights
  if (start_.holding()) hiredWait_ = 0.25f;
  if (hiredWait_ > 0.f) { in_.brake = 1.f; in_.throttle = 0.f; in_.steer = 0.f; hiredWait_ -= dt; }
  driverSteer_ = 0.f;
  gearWanted_ = in_.gear;
}

void Game::autodrive(DriverKeys& k) const {
  const V3 p = car_->pos();
  const float s = track_.query(p.x, p.y).s;
  const V3 target = track_.centre(s + 14.f);
  const M3 R = car_->rot().toMat3();
  const V3 rel = R.transpose().mul(target - p);
  const float a = std::atan2(rel.y, rel.x);
  k.padActive = true;
  k.padSteer = clampf(a * 2.5f, -1.f, 1.f);
  k.padThrottle = car_->speedMs() < 25.f ? 0.6f : 0.f;
  k.padBrake = 0;
}

}  // namespace race
