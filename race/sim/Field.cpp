#include "Field.h"
#include "Handwheel.h"
#include "Livery.h"
#include "CarStyle.h"
#include "vehicle/Contact.h"
#include "vehicle/Ruts.h"
#include "TrailDriver.h"
#include <algorithm>
#include <cmath>
#include <future>

namespace race {
namespace {
// lines are worked out side by side where there are threads; a one-thread browser build does each when it is asked for
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
constexpr auto kApart = std::launch::deferred;
#else
constexpr auto kApart = std::launch::async;
#endif
}  // namespace


namespace {
float rnd(uint32_t& x) {
  x = x * 1664525u + 1013904223u;
  return float(x >> 8) / float(1u << 24);
}
float between(uint32_t& x, float a, float b) { return a + (b - a) * rnd(x); }
const char* const kNames[] = {"Aldous", "Brannigan", "Corvel", "Dunmore", "Ellery", "Fairlie", "Garamond",
                              "Hollis", "Ingram", "Jessop", "Kestrel", "Lomax", "Marlowe", "Nyberg"};
}  // namespace

const char* fieldLevelName(int level) {
  static const char* const k[kFieldLevels] = {"novice", "amateur", "club", "pro"};
  return k[std::clamp(level, 0, kFieldLevels - 1)];
}

DriverSkill personality(FieldLevel level, uint32_t seed) {
  uint32_t x = seed * 2654435761u + 7u;
  rnd(x);
  DriverSkill s;
  s.seed = seed;
  s.keys = true;  // the field drives through the keys, as the player does
  switch (level) {
    case FieldLevel::Novice:
      s.slips = 0.007f;  // (each level's a prior, between HEART's 0.0004 and the least it gives a quick routine task, 0.007)
      s.line = between(x, 0.0f, 0.7f); s.confidence = between(x, 0.56f, 0.76f);
      s.limitRead = between(x, 0.10f, 0.22f); s.braking = between(x, 0.40f, 0.65f);
      s.brakeJudge = between(x, 0.15f, 0.30f); s.wander = between(x, 0.7f, 1.4f);
      s.passRoom = between(x, 1.0f, 2.6f); s.aggression = between(x, 0.0f, 0.8f);
      s.defence = between(x, 0.0f, 0.5f);
      break;
    case FieldLevel::Amateur:
      s.slips = 0.003f;
      s.line = between(x, 0.7f, 1.3f); s.confidence = between(x, 0.70f, 0.82f);
      s.limitRead = between(x, 0.07f, 0.14f); s.braking = between(x, 0.55f, 0.70f);
      s.brakeJudge = between(x, 0.09f, 0.18f); s.wander = between(x, 0.5f, 0.9f);
      s.passRoom = between(x, 1.0f, 2.0f); s.aggression = between(x, 0.1f, 0.75f);
      s.defence = between(x, 0.1f, 0.5f);
      break;
    case FieldLevel::Club:
      s.slips = 0.001f;
      s.line = between(x, 1.4f, 1.85f); s.confidence = between(x, 0.81f, 0.88f);
      s.limitRead = between(x, 0.04f, 0.07f); s.braking = between(x, 0.70f, 0.79f);
      s.brakeJudge = between(x, 0.05f, 0.09f); s.wander = between(x, 0.3f, 0.5f);
      s.passRoom = between(x, 0.8f, 1.3f); s.aggression = between(x, 0.3f, 0.7f);
      s.defence = between(x, 0.25f, 0.55f);
      break;
    case FieldLevel::Pro:
      s.slips = 0.0004f;
      s.line = between(x, 1.95f, 2.0f); s.confidence = between(x, 0.91f, 0.94f);
      s.limitRead = between(x, 0.01f, 0.025f); s.braking = between(x, 0.84f, 0.88f);
      s.brakeJudge = between(x, 0.015f, 0.035f); s.wander = between(x, 0.0f, 0.1f);
      s.passRoom = between(x, 0.6f, 0.85f); s.aggression = between(x, 0.5f, 0.7f);
      s.defence = between(x, 0.45f, 0.65f);
      break;
  }
  // how far ahead they think a pass through, how well they judge it, and what they know of the air (priors)
  static constexpr float kAhead[4][2] = {{1.0f, 2.0f}, {2.0f, 3.5f}, {3.5f, 5.5f}, {6.0f, 8.0f}};
  static constexpr float kMisjudge[4] = {8.f, 5.f, 2.5f, 1.f}, kAir[4] = {0.2f, 0.5f, 0.85f, 1.f};
  s.foresight = between(x, kAhead[int(level)][0], kAhead[int(level)][1]);
  s.misjudge = kMisjudge[int(level)];
  s.airSense = kAir[int(level)];
  // (their quickest and slowest hands after a knock, s: priors, a little under the start lights' for being felt, not seen)
  static constexpr float kReact[4][2] = {{0.30f, 0.40f}, {0.25f, 0.33f}, {0.20f, 0.27f}, {0.17f, 0.22f}};
  s.reaction = between(x, kReact[int(level)][0], kReact[int(level)][1]);
  return s;
}

void Field::gridSlot(const Track& t, int slot, V3& pos, float& heading) {
  const float s = t.length() - 10.f - 8.f * float(slot);
  const float lat = (slot % 2 == 0) ? 2.5f : -2.5f;
  const float h = t.heading(s);
  const V3 c = t.centre(s);
  pos = {c.x - std::sin(h) * lat, c.y + std::cos(h) * lat, c.z};
  heading = h;
}

bool Field::lapping(float progress, float behind) const {
  const float L = track_.length();
  for (const Racer& r : racers_) {
    if (r.finishTime >= 0.f || r.progress - progress < 0.5f * L) continue;
    const float back = std::fmod(progress - r.progress, L);  // (theirs is the greater: from -L to 0)
    if (back + L < behind) return true;
  }
  return false;
}

float Field::stoppedAhead(float progress, float within) const {
  const float L = track_.length();
  float nearest = -1.f;
  for (const Racer& r : racers_) {
    if (std::fabs(r.car->speedMs()) > 5.f) continue;
    const float ahead = std::fmod(std::fmod(r.progress - progress, L) + L, L);
    if (ahead > 8.f && ahead < within && (nearest < 0.f || ahead < nearest)) nearest = ahead;
  }
  return nearest;
}

int Field::beside(const RaceCar& player) const {
  int sides = 0;
  const M3 R = player.rot().toMat3().transpose();
  for (const Racer& r : racers_) {
    const V3 d = R.mul(r.car->pos() - player.pos());
    // (its nose level with the player's rear wheels or further on, its tail not past their nose: 1.3 and 4.5 m of car, and a second lane's width)
    if (d.x > -5.5f && d.x < 3.5f && std::fabs(d.y) > 1.f && std::fabs(d.y) < 4.5f && std::fabs(d.z) < 2.f) sides |= d.y > 0.f ? 1 : 2;
  }
  return sides;
}

void Field::giveNumbers(uint32_t seed, int players) {
  const std::vector<int> n = raceNumbers(int(racers_.size()), seed, players);
  for (size_t i = 0; i < racers_.size() && i < n.size(); ++i) racers_[i].number = n[i];
}

const std::vector<FieldLevel>& mixedLevels(MixedGrid grid) {
  using L = FieldLevel;
  static const std::vector<L> k[3] = {{L::Pro, L::Club, L::Amateur, L::Novice},
                                      {L::Novice, L::Amateur, L::Club, L::Pro},
                                      {L::Novice, L::Novice, L::Amateur, L::Amateur, L::Club, L::Club, L::Pro}};
  return k[int(grid)];
}

namespace {
// lights out to moving (s): the less practised, the later and the less alike (priors)
float offTheLights(FieldLevel l, uint32_t x) {
  switch (l) {
    case FieldLevel::Novice: return between(x, 0.30f, 0.70f);
    case FieldLevel::Amateur: return between(x, 0.25f, 0.48f);
    case FieldLevel::Club: return between(x, 0.20f, 0.34f);
    default: return between(x, 0.18f, 0.25f);
  }
}
}  // namespace

void Field::setup(int n, FieldLevel level, const es::CarConfig& cfg, const std::string& preset, uint32_t seed,
                  int playerSlot, int playerPaint, Setup players) {
  setup(std::vector<FieldLevel>(size_t(std::max(n, 0)), level), cfg, preset, seed, playerSlot, playerPaint, players);
}

void Field::setup(const std::vector<FieldLevel>& levels, const es::CarConfig& cfg, const std::string& preset, uint32_t seed,
                  int playerSlot, int playerPaint, Setup players) {
  racers_.clear();
  timed_ = false;
  sinceGo_ = -1;
  const RaceCarSpec spec = withSetup(raceSpecFor(preset), aiSetupFor(track_, players), track_.cover());
  // each driver's own line, mixed from the two found once for the car
  const DriverSkill apexSkill = [] { DriverSkill k; k.line = 1.f; return k; }();
  auto apexLine = std::async(kApart, [&] { return driverLine(track_, spec, apexSkill); });
  const RacingLine racing = driverLine(track_, spec), apex = apexLine.get();
  const int n = int(levels.size()), nPaints = int(paints().size());
  int slot = 0, paint = 1;
  for (int i = 0; i < n; ++i, ++slot) {
    if (slot == playerSlot) ++slot;
    Racer r;
    r.car = std::make_unique<RaceCar>(spec, cfg.engine, cfg.car, track_, cfg.turbo);
    r.car->setManifoldVolume(cfg.intake.plenumVolume);
    r.level = levels[size_t(i)];
    r.preset = preset;
    r.style = carStyleFor(preset);
    r.turbo = cfg.turbo;
    r.heard.fit(cfg.turbo, cfg.engine);
    V3 p; float h;
    gridSlot(track_, slot, p, h);
    r.car->reset(p, h);
    const DriverSkill skill = personality(r.level, seed * 31u + uint32_t(i) + 1u);
    r.line = std::make_unique<RacingLine>(RacingLine::mix(apex, racing, skill.line));
    r.driver = std::make_unique<Driver>(track_, *r.line, *r.car, skill);
    r.name = kNames[(seed + uint32_t(i) * 5u) % (sizeof(kNames) / sizeof(kNames[0]))];
    if (paint == playerPaint) ++paint;
    r.paint = 1 + (paint - 1) % std::max(nPaints - 1, 1);
    ++paint;
    uint32_t x = seed * 97u + uint32_t(i);
    r.reaction = offTheLights(r.level, x);
    r.lastS = track_.query(p.x, p.y).s;
    r.progress = r.lastS - track_.length();
    racers_.push_back(std::move(r));
  }
}

float Field::levelPace(FieldLevel l) {
  // (measured 2026-12-23: flying laps against the pros', six drivers a level, six cars on three
  // circuits: 1.19-1.29, 1.08-1.13, 1.02-1.05, 1.00; pros lap as the reference driver does)
  return l == FieldLevel::Novice ? 1.24f : l == FieldLevel::Amateur ? 1.105f : l == FieldLevel::Club ? 1.035f : 1.f;
}

ReferenceLap referenceLap(const Track& t, const es::CarConfig& cfg, const std::string& preset) {
  const RaceCarSpec spec = withSetup(raceSpecFor(preset), aiSetupFor(t), t.cover());
  const RacingLine line = driverLine(t, spec);
  RaceCar car(spec, cfg.engine, cfg.car, t, cfg.turbo);
  car.setManifoldVolume(cfg.intake.plenumVolume);
  V3 p; float h;
  Field::gridSlot(t, 0, p, h);
  car.reset(p, h);
  Driver d(t, line, car, DriverSkill{});
  BoostLag boost;
  float lastS = t.query(p.x, p.y).s, prog = lastS - t.length(), clock = 0;
  const float dt = 1e-3f, L = t.length();
  ReferenceLap r;
  while (clock < 900.f) {
    const RaceInput in = d.drive(car, dt);
    car.step(in, dt, boost.step(cfg.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), dt));
    clock += dt;
    prog += Field::advance(t, car.pos(), lastS);
    if (r.standing < 0.f && prog >= L) r.standing = clock;
    if (r.standing > 0.f && prog >= 2.f * L) { r.flying = clock - r.standing; break; }
  }
  return r;
}

void Against::note(float clock, float progress) {
  if (progress < 0.f) return;
  if (crossed < 0.f) crossed = clock;
  while (float(at.size()) * 10.f <= progress) at.push_back(clock - crossed);
}

float Field::behindBest(const Against& a) const {
  if (a.at.empty()) return -1.f;
  const size_t k = std::min(a.at.size(), bestTo_.size()) - 1;
  return bestTo_.empty() ? 0.f : a.at[k] - bestTo_[k];
}

float Field::finishTimed(float progress, float clock) {
  players_.note(clock, progress);
  return progress >= goal(1) ? clock - players_.crossed : -1.f;
}

float Field::setupTrail(const std::vector<TrailEntrant>& cars, uint32_t seed, int playerPaint, V3& playerPos, float& playerHeading) {
  racers_.clear();
  sinceGo_ = -1;
  steps_ = 0;
  timed_ = true;
  players_ = {};
  bestTo_.clear();
  // a queue behind the line, the first at it
  auto place = [&](int k, V3& p, float& h) {
    const float s = k == 0 ? track_.length() - 1.f : track_.length() - 1.f - 9.f * float(k);
    p = track_.centre(s);
    h = track_.heading(s);
  };
  static constexpr FieldLevel kOrder[] = {FieldLevel::Novice, FieldLevel::Amateur, FieldLevel::Pro};
  const int nPaints = int(paints().size());
  int paint = 1;
  int k = 0;
  if (!cars.empty())
    for (FieldLevel level : kOrder) {
      const TrailEntrant& e = cars[(seed + size_t(k)) % cars.size()];
      Racer r;
      r.level = level;
      r.preset = e.preset;
      r.style = carStyleFor(e.preset);
      r.turbo = e.cfg.turbo;
    r.heard.fit(e.cfg.turbo, e.cfg.engine);
      r.car = std::make_unique<RaceCar>(withSetup(raceSpecFor(e.preset), e.setup, track_.cover()), e.cfg.engine, e.cfg.car, track_, e.cfg.turbo);
      r.car->setManifoldVolume(e.cfg.intake.plenumVolume);
      V3 p; float h;
      place(k, p, h);
      r.car->reset(p, h);
      r.trail = std::make_unique<TrailDriver>(track_);
      uint32_t x = seed * 97u + uint32_t(k);
      // (their speeds against the reference driver's: priors)
      static constexpr float kPace[4] = {0.78f, 0.88f, 0.98f, 1.08f};
      r.trail->setPace(kPace[int(level)] + between(x, -0.03f, 0.03f));
      r.name = kNames[(seed + uint32_t(k) * 5u) % (sizeof(kNames) / sizeof(kNames[0]))];
      if (paint == playerPaint) ++paint;
      r.paint = 1 + (paint - 1) % std::max(nPaints - 1, 1);
      ++paint;
      r.reaction = offTheLights(level, x);
      r.releaseAt = kTrailGap * float(k);
      r.lastS = track_.query(p.x, p.y).s;
      r.progress = r.lastS - track_.length();
      racers_.push_back(std::move(r));
      ++k;
    }
  place(k, playerPos, playerHeading);
  return kTrailGap * float(k);
}

std::vector<TrailDriver::Other> Field::around(size_t i) const {
  std::vector<TrailDriver::Other> out;
  if (i >= where_.size()) return out;
  // one as quick by the clock so far may ask to come by, not one who has just given way, which costs some 35 s (or two would let each
  // other by for ever). The waits at the obstacles keep even a far quicker one from gaining much
  auto time = [&](size_t j) { return behindBest(j < racers_.size() ? racers_[j].against : players_); };
  const float mine = time(i);
  auto asQuick = [&](size_t j) { const float t = time(j); return t >= 0.f && t < mine + 10.f; };
  for (size_t j = 0; j < where_.size(); ++j) {
    if (j == i) continue;
    const float ds = std::remainder(where_[j].ds - where_[i].ds, track_.length());
    const Racer* r = j < racers_.size() ? &racers_[j] : nullptr;
    out.push_back({ds, where_[j].lateral, where_[j].speed, r && (r->retired || r->trail->pulledOver()), ds < 0.f && asQuick(j) && (r ? r->trail->asks() : ds > -30.f)});  // (the player asks by keeping close)
  }
  return out;
}

void Field::trailDrive(Racer& r, size_t i, float dt) {
  const float L = track_.length(), end = track_.finish();
  r.trail->setOthers(around(i));
  RaceCar& car = *r.car;
  if (r.trail->wantsWinch() && !car.hooked()) {
    V3 at;
    if (car.anchorAhead(track_, at)) { car.hook(at); r.hookedAt = where_[i].ds; r.hookedFor = 0.f; }
    else r.trail->winched();  // (no tree: they try again)
  } else if (car.hooked() && ((r.hookedFor += dt) > 90.f || where_[i].ds > r.hookedAt + 14.f || len(car.ropeTo() - car.ropeFrom()) < 7.f)) {
    car.unhook();
    r.trail->winched();
  }
  r.in = r.trail->drive(car, dt);
  r.in.reel = car.hooked();
  // home: along the run-out, the first the furthest, and stop there
  if (r.finishTime >= 0.f || (r.progress > end && r.progress < L)) {
    int before = 0;
    for (const Racer& o : racers_) before += o.finishTime >= 0.f && &o != &r && o.progress > r.progress ? 1 : 0;
    if (r.progress > end + 90.f - 12.f * float(before)) { r.in.throttle = 0.f; r.in.brake = 1.f; }
  }
}

float trailTime(const Track& t, const es::CarConfig& cfg, const std::string& preset, Setup setup) {
  RaceCar car(withSetup(raceSpecFor(preset), setup, t.cover()), cfg.engine, cfg.car, t, cfg.turbo);
  car.setManifoldVolume(cfg.intake.plenumVolume);
  Ruts ruts;
  car.setRuts(&ruts);
  car.reset(t.centre(0.2f), t.heading(0.2f));
  TrailDriver d(t);
  BoostLag boost;
  const float dt = 1e-3f;
  for (float clock = 0.f; clock < 1800.f; clock += dt) {
    car.step(d.drive(car, dt), dt, boost.step(cfg.turbo, car.boostThrottle(), car.engineRpm(), car.redlineRpm(), dt));
    if (d.wantsWinch() || car.rot().toMat3().col(2).z < 0.2f) return -1.f;
    const float s = t.query(car.pos().x, car.pos().y).s;
    if (s >= t.finish() && s < t.finish() + 60.f) return clock;
  }
  return -1.f;
}

float Field::setupHandicap(const std::vector<Entrant>& field, const Entrant& player, FieldLevel level, uint32_t seed,
                           int playerPaint, V3& playerPos, float& playerHeading) {
  racers_.clear();
  timed_ = false;
  sinceGo_ = -1;
  steps_ = 0;
  float slowest = player.referenceRace;
  for (const Entrant& e : field) slowest = std::max(slowest, e.referenceRace);
  const float pace = levelPace(level);
  // everyone in the order they go: the slowest first
  struct Slot { int who; float release; };  // who: -1 the player
  std::vector<Slot> order;
  order.push_back({-1, (slowest - player.referenceRace) * pace});
  for (size_t i = 0; i < field.size(); ++i) order.push_back({int(i), (slowest - field[i].referenceRace) * pace});
  std::stable_sort(order.begin(), order.end(), [](const Slot& a, const Slot& b) { return a.release < b.release; });
  const int nPaints = int(paints().size());
  int paint = 1;
  float playerRelease = 0;
  // each driver's line in their own car, found side by side
  std::vector<std::future<RacingLine>> lines(order.size());
  for (size_t k = 0; k < order.size(); ++k)
    if (order[k].who >= 0)
      lines[k] = std::async(kApart, [this, level, seed, k, preset = field[size_t(order[k].who)].preset] {
        return driverLine(track_, withSetup(raceSpecFor(preset), aiSetupFor(track_), track_.cover()), personality(level, seed * 31u + uint32_t(k) + 1u));
      });
  for (size_t k = 0; k < order.size(); ++k) {
    // the first on pole; the rest in the pit lane, 12 m apart, the next to go
    // nearest its exit
    V3 p; float h;
    const bool pits = k > 0 && track_.pitLane().exists;
    if (pits) {
      const Track::PitLane& pl = track_.pitLane();
      const float s = std::fmod(track_.length() - 40.f - 12.f * float(k - 1) + track_.length(), track_.length());
      const float lat = pl.side * 0.5f * (pl.inner + pl.outer);
      const float hd = track_.heading(s);
      const V3 c = track_.centre(s);
      p = {c.x - std::sin(hd) * lat, c.y + std::cos(hd) * lat, c.z};
      h = hd;
    } else {
      gridSlot(track_, int(k), p, h);
    }
    if (order[k].who < 0) {
      playerPos = p; playerHeading = h; playerRelease = order[k].release;
      continue;
    }
    const Entrant& e = field[size_t(order[k].who)];
    Racer r;
    r.level = level;
    r.preset = e.preset;
    r.style = carStyleFor(e.preset);
    r.turbo = e.cfg.turbo;
    r.heard.fit(e.cfg.turbo, e.cfg.engine);
    const RaceCarSpec spec = withSetup(raceSpecFor(e.preset), aiSetupFor(track_), track_.cover());
    r.car = std::make_unique<RaceCar>(spec, e.cfg.engine, e.cfg.car, track_, e.cfg.turbo);
    r.car->setManifoldVolume(e.cfg.intake.plenumVolume);
    r.car->reset(p, h);
    const DriverSkill skill = personality(level, seed * 31u + uint32_t(k) + 1u);
    r.line = std::make_unique<RacingLine>(lines[k].get());
    r.driver = std::make_unique<Driver>(track_, *r.line, *r.car, skill);
    r.name = kNames[(seed + uint32_t(k) * 5u) % (sizeof(kNames) / sizeof(kNames[0]))];
    if (paint == playerPaint) ++paint;
    r.paint = 1 + (paint - 1) % std::max(nPaints - 1, 1);
    ++paint;
    uint32_t x = seed * 97u + uint32_t(k);
    r.reaction = offTheLights(r.level, x);
    r.releaseAt = order[k].release;
    r.fromPits = pits;
    if (pits) r.driver->setJoin(0.5f * (track_.pitLane().inner + track_.pitLane().outer) * track_.pitLane().side, track_.pitLane().to, track_.pitLane().limit);
    r.lastS = track_.query(p.x, p.y).s;
    r.progress = r.lastS - track_.length();
    racers_.push_back(std::move(r));
  }
  return playerRelease;
}

void Field::applySurface(const std::function<void(RaceCar&)>& surface, float roadGrip) {
  for (Racer& r : racers_) {
    surface(*r.car);
    if (r.driver) r.driver->setGrip(roadGrip);
  }
}

void Field::step(float dt, bool held, RaceCar& player, float aheadPa) {
  for (Racer& r : racers_) r.car->damageOn = damage_;
  if (!held && sinceGo_ < 0.f) sinceGo_ = 0.f;
  if (sinceGo_ >= 0.f) sinceGo_ += dt;
  // what each driver can see: the others and the player, along the track.
  // Each decides every kDecide steps (5 ms, staggered round the field), far
  // quicker than a person reacts, and holds its inputs between
  const float L = track_.length();
  constexpr int kDecide = 5;
  ++steps_;
  sinceLook_ += dt;
  // a car as the others see it; its gathering or losing speed, over about a third of a second
  auto look = [&](SeenCar& c, const RaceCar& car, const TrackHit& h) {
    const float v = car.speedMs();
    c.accel += ((v - c.speed) / std::max(sinceLook_, 1e-3f) - c.accel) * std::min(sinceLook_ / 0.3f, 1.f);
    c.ds = h.s; c.lateral = h.lateral; c.speed = v;
    c.spec = &car.spec(); c.power = car.peakPowerW();
  };
  if (steps_ % kDecide == 0 || where_.size() != racers_.size() + 1) {
    // where everyone is, once for all of them (as each decides in a step of their own, it was at every step)
    where_.resize(racers_.size() + 1);
    for (size_t i = 0; i < racers_.size(); ++i) {
      const TrackHit h = track_.query(racers_[i].car->pos().x, racers_[i].car->pos().y);
      look(where_[i], *racers_[i].car, h);
    }
    {
      const TrackHit h = track_.query(player.pos().x, player.pos().y);
      if (playerProgress_ < -1e8f) playerProgress_ = h.s > 0.5f * L ? h.s - L : h.s;
      else {
        const float d = h.s - where_.back().ds;
        playerProgress_ += d < -0.5f * L ? d + L : d > 0.5f * L ? d - L : d;
      }
      look(where_.back(), player, h);
    }
    sinceLook_ = 0.f;
  }
  std::vector<SeenCar>& seen = seen_;
  for (size_t i = 0; i < racers_.size(); ++i) {
    Racer& r = racers_[i];
    if (r.trail) {
      if ((steps_ + int(i)) % kDecide == 0 && !held && sinceGo_ >= r.reaction + r.releaseAt) trailDrive(r, i, dt * kDecide);  // (waiting is not being stuck)
    } else if ((steps_ + int(i)) % kDecide == 0) {
      seen.clear();
      for (size_t j = 0; j < where_.size(); ++j) {
        if (j == i) continue;
        float ds = where_[j].ds - where_[i].ds;
        if (ds > 0.5f * L) ds -= L;
        if (ds < -0.5f * L) ds += L;
        seen.push_back(where_[j]);
        seen.back().ds = ds;
        const float theirs = j < racers_.size() ? racers_[j].progress : playerProgress_;
        seen.back().lapping = laps_ > 0 && ds < 4.f && theirs - r.progress > 0.5f * L;
      }
      r.driver->setTraffic(seen);
      if (laps_ > 0) {
        int place = playerProgress_ > r.progress ? 2 : 1;
        for (const Racer& o : racers_) place += o.progress > r.progress ? 1 : 0;
        r.driver->setStanding(place, int(racers_.size()) + 1, r.progress / (float(laps_) * L));
      }
      r.in = r.driver->drive(*r.car, dt * kDecide);
    }
    if (held || sinceGo_ < r.reaction + r.releaseAt) { r.in.brake = 1.f; r.in.throttle = held ? 0.3f : 0.f; r.in.gear = 1; }
    // out of the race: the engine stopped, or two corners broken
    if (!r.retired) {
      const Damage& d = r.car->damage();
      int broken = 0;
      for (int w = 0; w < 4; ++w) broken += d.broken(w) ? 1 : 0;
      r.retired = d.power() <= 0.f || broken >= 2;
      if (r.trail && r.finishTime < 0.f && sinceGo_ > r.releaseAt) {
        // (over on its side, or no further along in five minutes)
        if (r.progress > r.best + 1.f) { r.best = r.progress; r.sinceBest = 0.f; } else r.sinceBest += dt;
        r.retired = r.retired || r.car->rot().toMat3().col(2).z < 0.2f || r.sinceBest > 300.f;
      }
    }
    if (r.retired) { r.in = RaceInput{}; r.in.brake = 1.f; }
    if (held) r.in.steer = 0.f;  // (on the grid the wheels are straight)
  }
  // contacts: every pair, the player included
  for (size_t i = 0; i < racers_.size(); ++i) {
    carContact(*racers_[i].car, player);
    for (size_t j = i + 1; j < racers_.size(); ++j) carContact(*racers_[i].car, *racers_[j].car);
  }
  // the slipstream: every car in the wakes of those ahead (`wakeDeficit`)
  const size_t nAll = racers_.size() + 1;
  auto carAt = [&](size_t idx) -> RaceCar& { return idx < racers_.size() ? *racers_[idx].car : player; };
  for (size_t i = 0; i < nAll; ++i) {
    RaceCar& me = carAt(i);
    float lost = 0.f, side = 0.f;
    if (len(me.vel()) > 5.f) {
      const V3 fwd = me.rot().rotate({1, 0, 0});
      for (size_t j = 0; j < nAll; ++j) {
        const RaceCar& lead = carAt(j);
        if (j == i || len(lead.vel()) < 5.f || dot(fwd, lead.rot().rotate({1, 0, 0})) < 0.9f) continue;
        const V3 d = lead.pos() - me.pos();
        const float along = dot(d, fwd);
        const float aside = len(d - fwd * along);
        // (beside: not where one is squarely behind the other, which is a tow)
        if (std::fabs(along) < 10.f)
          side += me.frontal() * std::clamp(aside / 1.f - 0.5f, 0.f, 1.f) *
                  sideAir(-along / (0.5f * (me.spec().boxSize.x + lead.spec().boxSize.x)),
                          (aside - 0.5f * (widthOver(me.spec()) + widthOver(lead.spec()))) / widthOver(me.spec()));
        if (along < 3.f || along > 120.f) continue;
        lost += wakeDeficit(lead.spec().cdA, lead.spec().openWheels, along - 4.5f, aside);
      }
    }
    // the air's push goes as its speed squared. The front wing or splitter works close to the ground, in the
    // thick of the wake, and loses more of its downforce than that; the rear less (priors)
    const float q = (1.f - std::min(lost, 0.25f)) * (1.f - std::min(lost, 0.25f));
    me.setSideAir(side);
    me.setSlipstream(q, 1.f - 1.2f * (1.f - q), 1.f - 0.7f * (1.f - q));
  }
  for (Racer& r : racers_) {
    RaceInput in = r.in;
    in.steer = turned(r.car->steerAsked(), in.steer, handsRate(r.car->spec(), r.car->speedMs()) * dt);  // (no faster than hands do)
    r.car->step(in, dt, r.turbo.fitted ? r.boost.step(r.turbo, r.car->boostThrottle(), r.car->engineRpm(), r.car->redlineRpm(), dt) : 101325.f);
    r.heard.step(*r.car, dt);
  }
  (void)aheadPa;
}

float Field::advance(const Track& t, V3 pos, float& lastS) {
  const float L = t.length();
  const float s = t.query(pos.x, pos.y).s;
  float ds = s - lastS;
  if (ds < -0.5f * L) ds += L;
  if (ds > 0.5f * L) ds -= L;
  lastS = s;
  return ds;
}

void Field::track(float clock, int laps) {
  laps_ = laps;
  if (timed_) {
    for (Racer& r : racers_) {
      r.progress += advance(track_, r.car->pos(), r.lastS);
      if (r.finishTime >= 0.f) continue;
      r.against.note(clock, r.progress);
      if (r.progress >= goal(1)) r.finishTime = clock - r.against.crossed;
    }
    auto best = [&](const Against& a) {
      for (size_t k = 0; k < a.at.size(); ++k) if (k == bestTo_.size()) bestTo_.push_back(a.at[k]); else bestTo_[k] = std::min(bestTo_[k], a.at[k]);
    };
    for (const Racer& r : racers_) best(r.against);
    best(players_);
    return;
  }
  for (Racer& r : racers_) {
    r.progress += advance(track_, r.car->pos(), r.lastS);
    if (r.finishTime < 0.f && r.progress >= float(laps) * track_.length()) r.finishTime = clock;
  }
}

int Field::place(float playerProgress) const {
  int p = 1;
  if (timed_) {
    const float mine = behindBest(players_);
    for (const Racer& r : racers_) p += !r.retired && (mine < 0.f || behindBest(r.against) < mine) ? 1 : 0;
    return p;
  }
  for (const Racer& r : racers_) p += r.progress > playerProgress ? 1 : 0;
  return p;
}

}  // namespace race
