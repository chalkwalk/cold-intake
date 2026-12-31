#include <cstdlib>
#include "Driver.h"
#include "Handwheel.h"
#include <algorithm>
#include <cmath>

namespace race {

namespace {
constexpr float kPi = 3.14159265f;
float wrapS(float s, float L) { s = std::fmod(s, L); return s < 0 ? s + L : s; }
// the keys whose chord comes nearest a pedal's wanted depth (none, q, q+w, w ...)
void pedalKeys(float want, bool k[4]) {
  static const float lv[8] = {0.f, 0.2f, 0.325f, 0.45f, 0.575f, 0.7f, 0.85f, 1.f};
  int best = 0;
  for (int i = 1; i < 8; ++i) if (std::fabs(lv[i] - want) < std::fabs(lv[best] - want)) best = i;
  for (int i = 0; i < 4; ++i) k[i] = false;
  if (best == 0) return;
  const int a = (best - 1) / 2;  // 1 -> q, 2 -> q+w, 3 -> w ...
  k[a] = true;
  if (best % 2 == 0) k[a + 1] = true;
}
// and the steering: -1 (m, full left) .. +1 (/); near the middle, no key
void steerKeys(float want, bool k[4]) {
  static const float lv[7] = {-1.f, -2.f / 3.f, -1.f / 3.f, 0.f, 1.f / 3.f, 2.f / 3.f, 1.f};
  for (int i = 0; i < 4; ++i) k[i] = false;
  if (std::fabs(want) < 1.f / 6.f) return;
  int best = 0;
  for (int i = 1; i < 7; ++i) if (std::fabs(lv[i] - want) < std::fabs(lv[best] - want)) best = i;
  // levels 0..6: m, m+, , ,+. (not reached here), ., .+/, /
  static const int a[7] = {0, 0, 1, 1, 2, 2, 3}, b[7] = {-1, 1, -1, 2, -1, 3, -1};
  k[a[best]] = true;
  if (b[best] >= 0) k[b[best]] = true;
}
}  // namespace

// A tyre grips less for its load the more it carries, and a turn piles the load on the outer pair: the share of the tyres' nominal
// friction the weaker axle holds in a steady turn, by the tyre's own rule (measured on the Harbour: 0.83 for the pickup, 0.84 here;
// 0.92 to 1.05 for the others). The drivers' confidence was set on cars that reach 0.93 of it, so it counts from there.
float Driver::ownGrip(const RaceCarSpec& s) {
  float least = 1.f;
  for (const bool front : {true, false}) {
    const float load = 0.5f * s.mass * 9.81f * (front ? s.frontWeight : 1.f - s.frontWeight) / s.tyre.fz0;
    float share = 1.f;
    for (int i = 0; i < 12; ++i) {
      const float moved = std::min(share * s.tyre.mu * s.cgHeight / (0.5f * s.trackF), 1.f);
      share = 1.f - s.tyre.loadSens * (load * (1.f + moved * moved) - 1.f);
    }
    least = std::min(least, share);
  }
  // and a tall narrow car on beam axles, leaning on springs set far in, tips before it slides: they stay this far inside half its track
  // over its middle's height (a prior)
  const float tips = s.springBase > 0.f ? 0.74f * 0.5f * s.trackF / s.cgHeight : 9.f;
  return std::clamp(std::min(least / 0.93f, tips / s.tyre.mu), 0.6f, 1.f);
}

// how much of their downforce they plan a corner on: on a rough loose road the wheels hop, and they trust two
// thirds of what the car has at the height it stands there (a prior)
static float wingsCounted(const Track& t) { return t.kind() == TrackKind::Rally && t.cover() != Cover::Tarmac ? 0.65f : 1.f; }

Driver::Driver(const Track& t, const RacingLine& line, const RaceCar& car, DriverSkill skill)
    : track_(t), line_(line), skill_(skill) {
  // (on gravel they count on the road's own grip and keep the fifth more that a gravel tread finds there in hand: the
  // same reserve on studs, which let go more suddenly)
  constexpr float kKept = 1.2f;
  road_ = surface(t.roadSurface()).grip * (t.roadSurface() == SurfaceType::Snow && car.spec().tyre.snowBite > 1.f ? car.spec().tyre.snowBite / kKept : 1.f);  // (a gravel stage's road grips less than tarmac)
  roadLoose_ = surface(t.roadSurface()).loose;
  lockAt_ = -0.12f * (1.f + 1.5f * surface(t.roadSurface()).loose);  // (on gravel a wheel grips to more slip: Tyre.h onSurface)
  ownGrip_ = ownGrip(car.spec());
  mu0_ = car.gripAccel(0.f) * ownGrip_;
  jumps_ = car.spec().stopSpeed >= 4.f;
  muLift_ = wingsCounted(track_) * (car.gripAccel(10.f) - car.gripAccel(0.f)) / 100.f;
  const int n = int(line.offsets().size());
  pts_.resize(size_t(n));
  for (int i = 0; i < n; ++i) {
    const float s = float(i) * RacingLine::kStep;
    const V3 c = t.centre(s);
    const float h = t.heading(s);
    const float lat = line.offsets()[size_t(i)];
    pts_[size_t(i)] = {c.x - std::sin(h) * lat, c.y + std::cos(h) * lat, 0.f};
    pts_[size_t(i)].z = t.query(pts_[size_t(i)].x, pts_[size_t(i)].y).height;
  }
  turn_.resize(size_t(n));
  for (int i = 0; i < n; ++i) {
    float dh = t.heading(float(i) * RacingLine::kStep + 6.f) - t.heading(float(i) * RacingLine::kStep - 6.f);
    while (dh > kPi) dh -= 2 * kPi;
    while (dh < -kPi) dh += 2 * kPi;
    turn_[size_t(i)] = dh / 12.f;
  }
  const TyreParams& tyre = car.spec().tyre;
  loadLoss_ = tyre.loadSens * 0.25f * car.spec().mass * 9.81f / tyre.fz0;
  uint32_t x = skill.seed * 2654435761u + 12345u;
  for (float& p : wanderPhase_) { x = x * 1664525u + 1013904223u; p = float(x >> 8) / float(1u << 24) * 2 * kPi; }
  buildProfile();
}

void Driver::setGrip(float g) {
  if (std::fabs(g - grip_) < 0.01f) return;
  grip_ = g;
  buildProfile();
}

void Driver::buildProfile() {
  const int n = int(pts_.size());
  v_.assign(size_t(n), 0.f);
  std::vector<float> kap(static_cast<size_t>(n)), seg(kap), lean(kap), hump(kap);
  for (int i = 0; i < n; ++i) {
    // curvature from the circle through the points ±3 apart (6 m each way)
    const V3 a = pts_[size_t((i + n - 3) % n)], b = pts_[size_t(i)], c = pts_[size_t((i + 3) % n)];
    const float abx = b.x - a.x, aby = b.y - a.y, bcx = c.x - b.x, bcy = c.y - b.y, acx = c.x - a.x, acy = c.y - a.y;
    const float cross = abx * bcy - aby * bcx;
    const float den = std::hypot(abx, aby) * std::hypot(bcx, bcy) * std::hypot(acx, acy);
    kap[size_t(i)] = den > 1e-6f ? 2.f * std::fabs(cross) / den : 0.f;
    // the road's slope down toward the inside of the turn, and how its height
    // curves along the line (1/m, - over a crest) across 24 m
    lean[size_t(i)] = std::atan(track_.bank(float(i) * RacingLine::kStep)) * (cross < 0.f ? -1.f : 1.f);
    const V3 p6 = pts_[size_t((i + n - 6) % n)], q6 = pts_[size_t((i + 6) % n)];
    const float half = 0.5f * std::hypot(q6.x - p6.x, q6.y - p6.y);
    hump[size_t(i)] = (p6.z + q6.z - 2.f * b.z) / std::max(half * half, 1.f);
    // (on a straight they let the car fly, taking a crest at up to 0.9 times
    // the speed that would leave the ground were the lip as smooth as this makes it, so it still flies and lands without harm: a prior, tried on every car over both jumping stages;
    // in a car not built to land, slow enough to keep its wheels on the road: the
    // 24 m smooths a jump's lip to under half its curve)
    // (not where a speedway's banking rolls in: there the turn itself holds the car down, which the cornering
    // speed below counts. Taking that rise for a crest had them brake to 57 m/s for a turn good for 90)
    if (hump[size_t(i)] < 0.f && kap[size_t(i)] < 1.f / 200.f && std::fabs(lean[size_t(i)]) < 0.12f) hump[size_t(i)] /= jumps_ ? 0.8f : 0.45f;
    const V3 d = pts_[size_t((i + 1) % n)] - pts_[size_t(i)];
    seg[size_t(i)] = std::max(std::hypot(d.x, d.y), 0.1f);
  }
  // cornering speed: v²κ = k·(mu0 + muLift·v²) on the level. On a banking of
  // angle t the slope carries part of the turn and the turn presses the car
  // into the road: v²κ(cos t - μ sin t) = μ·g·cos t + g·sin t + the wings'
  // and the road's own curve's share, the tyres' μ falling with that load
  constexpr float kG = 9.81f;
  const float vTop = 110.f;
  // the grip they believe each 60 m stretch has, and their braking there:
  // errors drawn afresh each lap (lapCount_), smooth between stretches
  auto noise = [&](int i, uint32_t salt) {
    auto h = [&](int k) {
      uint32_t x = skill_.seed * 747796405u + uint32_t(lapCount_) * 2891336453u + uint32_t(k) * 277803737u + salt;
      x ^= x >> 16; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
      return float(x & 0xffffff) / float(0xffffff) * 2.f - 1.f;
    };
    const float u = float(i) * RacingLine::kStep / 60.f;
    const int k = int(u);
    const float f = u - float(k), sm = f * f * (3 - 2 * f);
    return h(k) * (1 - sm) + h(k + 1) * sm;
  };
  // with the race running out they lean on the tyres harder and brake later, and their misjudgements cost more.
  // Never past what the best drivers use (5% and 8%: priors)
  const float dare = std::min(skill_.confidence * (1.f + 0.05f * nerve_), std::max(skill_.confidence, 0.93f));
  const float late = std::min(skill_.braking * (1.f + 0.08f * nerve_), std::max(skill_.braking, 0.87f));
  for (int i = 0; i < n; ++i) {
    const float kc = dare * grip_ * road_ * (1.f + skill_.limitRead * noise(i, 17u));
    const float st = std::sin(lean[size_t(i)]), ct = std::cos(lean[size_t(i)]), k = kap[size_t(i)];
    float v2 = vTop * vTop;
    for (int it = 0; it < 12; ++it) {
      const float more = std::max(ct + v2 * k * st / kG - 1.f, 0.f);  // the load the banking adds
      const float ke = kc * std::max(1.f - loadLoss_ * more, 0.6f);
      const float den = k * (ct - ke * mu0_ / kG * st) - ke * (muLift_ + std::min(mu0_ / kG * hump[size_t(i)], 0.f));
      const float got = den > 1e-6f ? std::min(std::max(ke * mu0_ * ct + kG * st, 0.5f) / den, vTop * vTop) : vTop * vTop;
      v2 = 0.5f * (v2 + got);
    }
    v_[size_t(i)] = std::sqrt(v2);
  }
  curv_ = kap;
  // braking: backward, twice round so the lap's end meets its start
  for (int pass = 0; pass < 2; ++pass)
    for (int j = 2 * n - 1; j >= 0; --j) {
      const int i = j % n, nx = (i + 1) % n;
      // (on a loose road a stop is less sure: they plan less of it, a prior)
      const float kb = late * grip_ * road_ * (1.f - roadLoose_) * (1.f + skill_.brakeJudge * noise(i, 91u));
      const float vn = v_[size_t(nx)];
      const float st = std::sin(lean[size_t(i)]), ct = std::cos(lean[size_t(i)]), round = vn * vn * kap[size_t(i)];
      const float a = kb * (mu0_ * std::max(ct + round * st / kG + std::min(vn * vn * hump[size_t(i)] / kG, 0.f), 0.2f) + muLift_ * vn * vn);
      const float lat = std::max(round * ct - kG * std::max(st, 0.f), 0.f);
      // what cornering leaves for braking: less than the friction ellipse's share, as a car that brakes
      // while it turns slides wide well inside it (weight off the rear, the outer front overloaded).
      // Exponent and floor are priors, set so that no pro or reference lap leaves the road (DESIGN 16.9)
      const float used = std::min(lat / a, 1.f);
      const float along = a * std::max(std::pow(1.f - std::pow(used, 1.3f), 1.f / 1.3f), 0.1f);
      v_[size_t(i)] = std::min(v_[size_t(i)], std::sqrt(vn * vn + 2.f * along * seg[size_t(i)]));
    }
}

float Driver::targetSpeed(float s) const {
  const int n = int(v_.size());
  const float u = wrapS(s, line_.length()) / RacingLine::kStep;
  const int i = int(u) % n;
  const float f = u - std::floor(u);
  return v_[size_t(i)] * (1 - f) + v_[size_t((i + 1) % n)] * f;
}

V3 Driver::linePoint(float s) const {
  const int n = int(pts_.size());
  const float u = wrapS(s, line_.length()) / RacingLine::kStep;
  const int i = int(u) % n;
  const float f = u - std::floor(u);
  const V3 a = pts_[size_t(i)], b = pts_[size_t((i + 1) % n)];
  return a + (b - a) * f;
}

bool Driver::knocked(const RaceCar& car, float dt) {
  const V3 v = car.vel();
  const float yaw = car.angVel().z;
  const V3 dv{v.x - feltVel_.x, v.y - feltVel_.y, 0.f};
  const float dw = std::fabs(yaw - feltYaw_), go = len(dv);
  const bool first = !felt_ || go > 25.f;  // (put back on the track, not struck)
  feltVel_ = v; feltYaw_ = yaw; felt_ = true;
  alert_ = std::max(alert_ - dt, 0.f);
  if (first) { jolt_ = twist_ = 0.f; return false; }
  // what is past the tyres' best, summed over about a tenth of a second (a contact lasts some 50 ms): 0.4 m/s, or
  // 0.15 rad/s of turn, is a knock (priors)
  const float fade = std::exp(-dt / 0.1f), sp = car.speedMs();
  jolt_ = jolt_ * fade + std::max(go - (1.3f * (mu0_ + muLift_ * sp * sp) + 6.f) * dt, 0.f);
  twist_ = twist_ * fade + std::max(dw - 9.f * dt, 0.f);
  return jolt_ > 0.4f || twist_ > 0.15f;
}

RaceInput Driver::drive(const RaceCar& car, float dt) {
  // (once struck they are ready for the next: no second wait within 1.5 s)
  if (knocked(car, dt) && alert_ <= 0.f) { frozen_ = skill_.reaction; alert_ = 1.5f; }
  if (frozen_ > 0.f) { frozen_ -= dt; return held_; }
  return held_ = decide(car, dt);
}

// at each place to brake for a bend: now and then, and more often with somebody on their tail, they are late on the brake. What
// comes of it is the car's and the road's
void Driver::missedPoint(float s, float v, float profile) {
  if (skill_.slips <= 0.f) return;
  if (v < profile - 3.f) { toBrake_ = true; return; }
  if (!toBrake_ || v < profile - 0.5f || v < 15.f) return;
  if (targetSpeed(s + 2.5f * v) > 0.85f * v && targetSpeed(s + 1.5f * v) > 0.85f * v) return;
  toBrake_ = false;
  float pressed = 0.f;  // 1 with a car beside them .. 0 with none within a second
  for (const SeenCar& c : seen_)
    if (c.ds < 3.f && !c.lapping) pressed = std::max(pressed, std::clamp(1.f + (c.ds + 4.f) / std::max(v, 1.f), 0.f, 1.f));
  uint32_t x = skill_.seed * 2246822519u + ++points_ * 3266489917u;
  const auto draw = [&]() { x ^= x >> 15; x *= 2654435761u; x ^= x >> 13; return float(x & 0xffffff) / float(0x1000000); };
  draw();
  // (four tenths of what a shortage of time can do at its worst; late by 0.8 to 1.4 s: priors. They arrive 2 to 5 m/s
  // too fast and run up to 2 m wide, which leaves the inside open; the grip they keep in hand gets most of the time back)
  if (draw() >= skill_.slips * (1.f + 10.f * 0.4f * pressed)) return;
  late_ = 0.8f + 0.6f * draw();
  ++slipped_;
}

RaceInput Driver::decide(const RaceCar& car, float dt) {
  RaceInput in;
  // damage that costs grip (a wing lost, a corner bent): they feel it and
  // drive to what the car has left
  {
    const Damage& d = car.damage();
    float g = std::min(d.frontAero(), d.rearAero());
    for (int i = 0; i < 4; ++i) g = std::min(g, d.wheelGrip(i));
    // and tyres that are cold, overheated or worn
    float warm = 0.f;
    for (int i = 0; i < 4; ++i) warm += 0.25f * car.wheel(i).heat.grip(car.spec().heat);
    g *= warm;
    if (std::fabs(g - damageSeen_) > 0.02f) {
      damageSeen_ = g;
      muLift_ = wingsCounted(track_) * (car.gripAccel(10.f) - car.gripAccel(0.f)) / 100.f;  // (the wings' share left)
      // a bent or broken corner: the car's grip falls toward that wheel's
      float worst = 1.f;
      for (int i = 0; i < 4; ++i) worst = std::min(worst, d.wheelGrip(i));
      mu0_ = car.gripAccel(0.f) * ownGrip_ * (0.4f + 0.6f * worst) * warm;
      buildProfile();
    }
  }
  const V3 p = car.pos();
  const TrackHit q = track_.query(p.x, p.y);
  const float v = std::max(car.speedMs(), 0.f);
  // a new lap: their misjudgements change
  if (lastS_ >= 0.f && q.s < lastS_ - 0.5f * track_.length()) { ++lapCount_; buildProfile(); }
  lastS_ = q.s;
  // the race running out on them (buildProfile), as it sinks in
  if (std::fabs(urgency_ - nerve_) > 0.24f || (urgency_ == 0.f && nerve_ > 0.f)) { nerve_ = urgency_; buildProfile(); }
  wanderT_ += dt;
  const float w = skill_.wander;
  // a slow wander off the line (m) and in the braking (a share of the profile)
  float wl = w * 0.4f * (std::sin(0.11f * wanderT_ + wanderPhase_[0]) + 0.5f * std::sin(0.37f * wanderT_ + wanderPhase_[1]));
  float wv = 1.f - w * 0.04f * (1.f + std::sin(0.07f * wanderT_ + wanderPhase_[2]));

  // traffic: follow, pass, defend, make room. They see what a driver sees:
  // the cars within 80 m ahead and 25 m behind (mirrors)
  float wantOff = 0.f, capSpeed = 1e9f;
  float follow = 1e9f;  // (bare wheels: what a car ahead leaves them to accelerate by, m/s²)
  // the road that is theirs: between the edges, and not where a car beside them is. Wherever their own line goes,
  // they leave the other a car's width, as racing asks (they swept out of a turn into whoever was there)
  float openR = -1e9f, openL = 1e9f;
  bool beside = false, behindOne = false;  // (behindOne: of those beside, somebody is ahead)
  // how much they mind contact: their nature (an aggressive driver less), and
  // the car's (an open-wheel car's exposed wheels and wings, or a light car,
  // more; a heavy one less). 1 is a typical driver in a typical car (a prior)
  const float care = (1.4f - 0.8f * skill_.aggression) * (car.spec().openWheels ? 1.5f : 1.f) *
                     std::clamp(std::sqrt(1300.f / car.spec().mass), 0.8f, 1.25f);
  think_ -= dt;
  if (think_ <= 0.f) {
    think_ = 0.3f + 0.05f * float(skill_.seed % 3u);
    think(car, q.s, q.lateral, v, care);
  }
  const float room = move_.room;  // lateral room they leave (m)
  const float gapT = move_.gapT;  // the time gap they follow at (s)
  // the speed from which they can stop behind a car `ds` ahead going at
  // `speed`, braking as hard as they trust the road to let them
  const float bTrust = skill_.braking * grip_ * road_ * mu0_;
  // (with some in hand; and they see it slowing, as brake lights show, a moment ahead)
  // (close up on a straight, but with a little more room where they are about to brake)
  const float slowest = std::min(targetSpeed(q.s + 0.8f * v), targetSpeed(q.s + 1.6f * v));
  const bool brakingSoon = slowest < 0.93f * v;
  // Bare wheels follow by the Intelligent Driver Model (Treiber, Hennecke and Helbing, Physical Review E 62, 2000), which gives an
  // acceleration, not a speed to keep under. Under a speed cap each car in a queue went between full throttle and hard braking,
  // more than the one ahead of it had, until the last ran into somebody; and at several g there is no making it up.
  // Its figures are priors, against the grip there is: how eagerly they go and how hard they plan to brake, the room at a stand.
  // The time gap is the one their move asks for (Racecraft.cpp): the plan and the following are one
  constexpr float kEager = 0.5f, kEagerMost = 12.f, kPlanned = 0.35f, kStand = 2.f;
  const bool bareSelf = car.spec().openWheels;
  const float hard = car.gripAccel(v, grip_ * road_) / 9.81f;
  const float winged = bareSelf ? std::clamp(hard - 1.6f, 0.f, 1.f) : 0.f;
  const float eager = std::min(kEagerMost, kEager * hard * 9.81f), planned = kPlanned * hard * 9.81f;
  auto followAt = [&](float ds, float speed, bool leaving) {
    const float gap = std::max(ds - lengthOver(car.spec()), 0.2f);
    const float want = kStand + std::max((leaving ? 0.5f : 1.f) * gapT * v + v * (v - speed) / (2.f * std::sqrt(eager * planned)), 0.f);
    return eager * (1.f - want * want / (gap * gap));
  };
  auto followCap = [&](float ds, float speed, float accel, bool leaving) {
    const float gap = brakingSoon && !leaving ? std::max(gapT, 0.2f) : gapT;
    const float space = ds - std::max(lengthOver(car.spec()) + 1.7f, gap * v);
    return speed + 0.3f * std::min(accel, 0.f) + (space > 0.f ? std::sqrt(1.4f * bTrust * space) : 0.5f * space);
  };
  const float myLat = q.lateral;
  const float lineHere = line_.lateral(q.s);
  const float roadEdge = track_.tarmacHalf() - 1.2f;
  if (move_.wait > 0.f) move_.wait -= dt;
  wantOff = move_.wait > 0.f ? offset_ : move_.offset;
  bool letBy = false;
  float lapper = 1e9f;
  for (const SeenCar& c : seen_) {
    if (c.lapping && c.ds > -40.f && c.ds < 4.f) { letBy = true; if (c.ds > -25.f) lapper = std::min(lapper, c.speed); }
    if (c.ds > 80.f || c.ds < -25.f) continue;
    const float side = c.lateral - myLat;  // + they are to my left
    const float wide = 0.5f * (widthOver(car.spec()) + widthOver(c.spec ? *c.spec : car.spec()));
    // (between their middles, to go by without touching. Bodywork rubs and goes on; bare wheels catch, and are given a hand's
    // breadth more: a prior)
    const bool bare = car.spec().openWheels || (c.spec && c.spec->openWheels);
    const float lane = std::max(1.9f, wide + (bare ? 0.35f : 0.05f)), clear = bare ? wide + 0.1f : 1.7f;
    // (one behind has a claim to room only once its nose is past their middle, as racing rules have it; one ahead
    // has it while any of it overlaps)
    if (c.ds < 5.5f && c.ds > -3.f && std::fabs(side) > 0.8f * wide) {
      beside = true;
      behindOne = behindOne || c.ds > 0.f;
      // touching distance, and coming together: whoever is behind lifts
      if (c.ds > 0.f && std::fabs(side) < wide + (bare ? 0.3f : 0.15f)) capSpeed = std::min(capSpeed, c.speed - 0.5f);
      if (side > 0.f) openL = std::min(openL, c.lateral - wide - 0.3f);
      else openR = std::max(openR, c.lateral + wide + 0.3f);
    }
    // (overlapped in the next lane, nose to its rear wheel, is alongside)
    if (c.ds > 2.f && !(c.ds < 5.5f && std::fabs(side) > clear)) {
      // ahead: in my path, never closer than they could stop. On the way out from behind they may still close
      // (and with bare wheels, while the lane beside may yet narrow)
      // (bare wheels look to where they are going as well as where they are: across from the line at the other car, on their
      // own offset now or on the one they mean to take)
      float across = std::fabs(side);
      if (bare) {
        const float theirs = c.lateral - line_.lateral(q.s + c.ds), mine = myLat - lineHere;
        across = std::min({across, std::fabs(theirs - mine), std::fabs(theirs - (move_.wait <= 0.f ? move_.offset : mine))});
      }
      const bool leaving = move_.wait <= 0.f && std::fabs(lineHere + move_.offset - c.lateral) > lane;
      // (the breadth more is for wheels that could lock into each other's. Going by a car with bodywork they need its width and a
      // hand's: asking for more, they pulled half out and sat there. Priors)
      const bool bothBare = bareSelf && c.spec && c.spec->openWheels;
      if (across < lane + (!bare ? 0.f : leaving && !bothBare ? -0.25f : 0.5f)) {
        if (bareSelf) follow = std::min(follow, followAt(c.ds, c.speed, leaving));
        else capSpeed = std::min(capSpeed, followCap(c.ds, c.speed, c.accel, leaving) + (leaving ? 3.f : 0.f));
      }
    } else if (c.ds > -6.f) {
      // alongside: keep passRoom between us
      const float gap = std::fabs(side) - lane;
      if (gap < room) wantOff += (side > 0 ? -1.f : 1.f) * (room - gap) * 1.5f;
    } else if (!c.lapping && std::fabs(move_.offset) < 0.5f && skill_.defence > 0.f && -c.ds / std::max(v, 5.f) < 0.8f && c.speed > v - 2.f) {
      // close behind: cover the inside of the next corner
      float curvAhead = 0.f;
      for (float d = 20.f; d <= 120.f; d += 20.f) {
        float dh = track_.heading(q.s + d + 10.f) - track_.heading(q.s + d - 10.f);
        while (dh > kPi) dh -= 2 * kPi;
        while (dh < -kPi) dh += 2 * kPi;
        curvAhead += dh;
      }
      if (std::fabs(curvAhead) > 0.15f) wantOff += (curvAhead > 0 ? 1.f : -1.f) * 2.5f * skill_.defence / care;
    }
  }
  // about to be lapped: on a straight they keep to one side, off the line, and lift a little until it is by; in a
  // corner they hold their line, for it to choose the way round (as blue flags ask; 2.5 m and 3 m/s are priors)
  if (letBy && tightest(q.s, v) < 0.004f) {
    if (bySide_ == 0.f) bySide_ = lineHere > 0.f ? -1.f : 1.f;
    wantOff = 2.5f * bySide_;
    capSpeed = std::min(capSpeed, lapper - 3.f);  // (once it is within 25 m)
  } else if (!letBy) bySide_ = 0.f;
  // a tight corner is no place to be off the line, unless someone is beside them: they file in (a prior: from a
  // turn of 150 m radius, down to 1 m off at 40 m)
  if (!beside) {
    const float k = tightest(q.s, v);
    const float most = 6.f - 5.f * std::clamp((k - 0.0067f) / 0.0113f, 0.f, 1.f);
    wantOff = std::clamp(wantOff, -most, most);
  }
  // move across at a steady rate (about 1.5 m/s, a decisive but not violent move)
  const float targetLat = std::clamp(lineHere + wantOff, -roadEdge, roadEdge) - lineHere;
  // (and settled before a corner that takes all the grip: a lane changed while turning in there leaves the nose
  // short of the apex, and nothing to win it back with. Someone beside them still moves them)
  const float busy = std::clamp(v * v * tightest(q.s, v, 1.f) / std::max(0.8f * mu0_ * grip_ * road_, 1.f), 0.f, 1.f);
  const float across = 1.5f * (beside ? 1.f : 1.f - 0.85f * busy * busy);
  offset_ += std::clamp(targetLat - offset_, -across * dt, across * dt);
  // and never more than the road has room for over the next second: where the line itself sweeps out of a
  // turn, a move to its outside comes in with the edge (it was carried on into the wall)
  for (float ahead : {0.f, 0.5f, 1.f, 1.5f, 2.f}) {
    const float l = line_.lateral(q.s + ahead * v);
    offset_ = std::clamp(offset_, std::min(-roadEdge - l, 0.f), std::max(roadEdge - l, 0.f));
  }
  wl += offset_;
  if (!seen_.empty()) { openR = std::max(openR, -roadEdge); openL = std::min(openL, roadEdge); }
  // no room left for them: whoever is behind gives way
  if (openR > openL - 0.2f && behindOne) capSpeed = std::min(capSpeed, v - 0.5f);
  if (openR > openL) openR = openL = std::clamp(0.5f * (openR + openL), -roadEdge, roadEdge);  // (between two: midway)
  // from the pit lane: along it, then onto the line after its end
  if (joining_) {
    const float L = track_.length();
    float past = q.s - joinEnd_;  // metres past the lane's end (negative before it)
    if (past > 0.5f * L) past -= L;
    if (past < -0.5f * L) past += L;
    if (past > 150.f) joining_ = false;
    else {
      const float k = past <= 0.f ? 1.f : 1.f - past / 150.f;
      wl += (joinLat_ - lineHere) * k * k * (3 - 2 * k);
      // the pit lane's limit (60 km/h, as in most series)
      if (std::remainder(q.s - joinLimit_, L) <= 0.f) wv = std::min(wv, 16.7f / std::max(targetSpeed(q.s), 1.f));
    }
  }

  // steering: pure pursuit on the line
  // (on a loose road the car answers later: a longer look and lead)
  const float loose = roadLoose_;
  const float look = (6.f + 0.3f * v) * (1.f + 0.3f * loose);
  const float sAim = q.s + look;
  V3 aim = linePoint(sAim);
  const float h = track_.heading(sAim);
  // well off the line (wide of an apex, say) they come back to it over a few of these looks, not
  // straight across: at the limit the car cannot be straightened in time, and runs off the inside.
  // 0.6 of what is past half a metre is left for later (tuned on lap times)
  const float away = q.lateral - (line_.lateral(q.s) + wl);
  float to = wl + 0.6f * std::copysign(std::max(std::fabs(away) - 0.5f, 0.f), away);
  // (only where others race with them: alone they keep to their line. Off the road, they come back as they can)
  const bool among = !joining_ && !seen_.empty() && (openL < 1e8f || openR > -1e8f) && std::fabs(q.lateral) < track_.tarmacHalf();
  const float lineAim = line_.lateral(sAim);
  if (among) {
    float lo = openR, hi = openL;
    // off their line they come up to an edge, or a car, no quicker than they can gather the car up again
    // (4 m/s2 across: a prior): not only where it is, but how fast it comes
    if (std::fabs(offset_) > 0.5f || openR > -roadEdge || openL < roadEdge) {
      const float T = look / std::max(v, 5.f);
      hi = std::min(hi, q.lateral + T * std::sqrt(8.f * std::max(openL - q.lateral, 0.f)));
      lo = std::max(lo, q.lateral - T * std::sqrt(8.f * std::max(q.lateral - openR, 0.f)));
      if (lo > hi) lo = hi = 0.5f * (openR + openL);
    }
    to = std::clamp(lineAim + to, lo, hi) - lineAim;
  }
  aim.x += -std::sin(h) * to; aim.y += std::cos(h) * to;
  aim.z = track_.query(aim.x, aim.y).height + 0.5f;  // (level with the car: on a banking height reads as sideways)
  // steer for where the car will be a moment from now (its velocity and yaw
  // rate carried on): a person leads the correction by the time their hands
  // and the steering take; it also keeps a slewed input from overshooting
  const float lead = 0.2f * (1.f + 0.5f * loose);
  const float yawAhead = car.angVel().z * lead;
  const M3 R = car.rot().toMat3();
  const V3 pAhead = p + car.vel() * lead;
  const V3 rel0 = R.transpose().mul(aim - pAhead);
  const float cy = std::cos(yawAhead), sy = std::sin(yawAhead);
  const V3 rel{cy * rel0.x + sy * rel0.y, -sy * rel0.x + cy * rel0.y, rel0.z};
  const float L2 = std::max(rel.x * rel.x + rel.y * rel.y, 1.f);
  // the arc to the aim point, plus a pull back toward the line for any error at
  // the car (pure pursuit alone lets a steady offset stand in a long curve)
  const float lineLat = among ? std::clamp(line_.lateral(q.s) + wl, openR, openL) : line_.lateral(q.s) + wl;
  const float e = lineLat - q.lateral;
  errI_ = std::clamp(errI_ + e * dt, -2.f, 2.f);
  const float kappa = 2.f * rel.y / L2 + 1.2e-3f * e + 8e-4f * errI_;
  const float kFull = 0.85f * car.cornerAccel(v, 1.f, 2.f * rel.y / L2 + 1.2e-3f * e) / std::max(v * v, 1.f);  // what full input asks (steerFor)
  float drv = kappa / std::max(kFull, 1e-4f);
  // damp the yaw: lead the correction by the yaw rate the arc does not need
  drv -= 0.08f * (car.angVel().z - kappa * v) / std::max(kFull * std::max(v, 5.f), 1e-3f);
  // at walking pace: the lock whose circle goes through where they look, and half as much again
  if (v < 8.f) drv = 1.5f * std::atan(2.f * car.spec().wheelbase * rel.y / L2) / (car.spec().maxSteerDeg * 0.01745329f * steerLimit(v));
  drv = std::clamp(drv, -1.f, 1.f);

  // speed: the profile a little ahead (the time the pedals take), less in traffic
  float vt = wv * std::min(targetSpeed(q.s + 0.25f * v), targetSpeed(q.s + 2.f));
  missedPoint(q.s, v, vt);
  if (late_ > 0.f) { late_ -= dt; vt = std::max(vt, v); }  // (not for a car ahead: that they see)
  // behind another car the front has less downforce to turn with: they feel it go light and corner slower for it,
  // as well as they know the air
  if (car.frontAir() < 0.99f && muLift_ > 0.f) {
    const float wings = muLift_ * v * v, lost = skill_.airSense * (1.f - car.frontAir()) * wings / (mu0_ + wings);
    const float turning = std::clamp(v * v * tightest(q.s, v, 1.5f) / std::max(0.5f * mu0_ * grip_ * road_, 1.f), 0.f, 1.f);
    vt *= 1.f - 0.5f * lost * turning;
  }
  vt = std::min(vt, std::max(capSpeed, 0.f));
  // off the line the corner is tighter: lose speed in proportion to the move
  vt *= offLine(q.s, v, std::fabs(offset_) > 0.05f || among ? lineLat - line_.lateral(q.s) : 0.f);
  // off their line and running out of road, faster than they can gather the car up: lift
  if (among) {
    const float hd = track_.heading(q.s), out = std::copysign(1.f, q.lateral);
    const float rate = out * (-std::sin(hd) * car.vel().x + std::cos(hd) * car.vel().y);
    const float room2 = std::max(track_.tarmacHalf() - 0.5f - std::fabs(q.lateral), 0.f);
    // and the same where the front tyres will not give the turn they ask for
    if (std::fabs(drv) >= 1.f && std::fabs(kappa) > 1.4f * std::fabs(kFull) && std::fabs(away) > 0.6f && v > 12.f) vt = std::min(vt, std::max(v - 1.1f, 0.88f * vt));
    if (out * (q.lateral - line_.lateral(q.s)) > 0.7f && rate > std::sqrt(8.f * room2)) vt = std::min(vt, v - 0.5f);
  }
  const float err = vt - v;
  float throttle = car.pedalFor(0.3f + 0.25f * err);
  // (firmly enough to keep to the plan: at half this they ran 2 m/s over it into every corner)
  // (for a car ahead, by how hard it stops: a pedal that is 1 g in a road car is 4 g in one with wings, and those behind ran into it)
  const float press = winged > 0.f && capSpeed <= vt ? 0.4f / std::max(hard / 1.6f, 1.f) : 0.4f;
  float brake = std::clamp(-press * (err + 0.5f), 0.f, 1.f);
  if (follow < 1e8f) {
    // (the pedals for that acceleration, the air's drag counted)
    const float full = car.spec().brakeTorque / (car.spec().tyre.radius * car.spec().mass);
    const float drag = 0.5f * 1.2f * car.dragArea() * v * v / car.spec().mass;
    throttle = std::min(throttle, car.pedalFor(std::clamp((follow + drag) / (eager + drag), 0.f, 1.f)));
    brake = std::max(brake, std::clamp((-follow - drag) / full, 0.f, 1.f));
  }
  if (brake > 0.f) throttle = 0.f;
  // a locking wheel: ease off, then press again
  float lock = 0.f;
  for (int i = 0; i < 4; ++i) lock = std::min(lock, car.wheel(i).f.slipRatio);  // (a locked rear spins the car)
  brakeEase_ = lock < lockAt_ ? std::max(0.4f, brakeEase_ - 6.f * dt) : std::min(1.f, brakeEase_ + 3.f * dt);
  in.brake = brake * brakeEase_;
  in.throttle = throttle;
  // after a spin, rolling backwards: stop first (the gearbox will not take a
  // forward gear while the car rolls back), then go
  if (car.speedMs() < -0.3f) { in.brake = 1.f; in.throttle = 0.f; }
  if (skill_.keys) {
    // the same keys a person has: chords to the nearest level, slewed
    // a skilled hand taps between two levels for one in between: what each
    // choice left over is carried into the next (so the slewed input averages
    // to what was wanted); skill_.tapping is how much of it they manage
    FineKeyState k;
    const float tap = skill_.tapping;
    const float wt = in.throttle + tap * tapT_, wb = in.brake + tap * tapB_, ws = -drv + tap * tapS_;
    pedalKeys(wt, k.throttle);
    pedalKeys(wb, k.brake);
    steerKeys(ws, k.steer);  // (the keys' steering is + to the right)
    const FineTargets got = fineTargets(k);
    tapT_ = std::clamp(wt - got.throttle, -0.5f, 0.5f);
    tapB_ = std::clamp(wb - got.brake, -0.5f, 0.5f);
    tapS_ = std::clamp(ws - got.steer, -0.5f, 0.5f);
    fine_.step(fineTargets(k), dt);
    in.throttle = fine_.throttle;
    in.brake = fine_.brake;
    drv = -fine_.steer;
  }
  in.steer = hands_ = turned(hands_, car.steerFor(drv), handsRate(car.spec(), car.speedMs()) * dt);
  in.tractionControl = true;
  // (stability control fights the body slip gravel needs: switched off on a stage, as rally drivers do)
  in.stability = roadLoose_ < 0.3f;

  // gears: up near the redline, down when the engine stays well under it
  shiftWait_ -= dt;
  // (the revs the road speed gives in this gear, not the engine's own: a
  // spinning wheel or a slipping clutch would read as time to change up)
  const float red = car.redlineRpm();
  const float rpm = std::max(car.speedMs(), 0.f) / car.spec().tyre.radius * car.gearRatio(std::max(car.gear(), 1)) * 9.5493f;
  gear_ = std::max(car.gear(), 1);
  if (shiftWait_ <= 0.f && car.clutchLocked()) {
    const float down = gear_ > 1 ? rpm * car.gearRatio(gear_ - 1) / car.gearRatio(gear_) : 1e9f;
    if (rpm > 0.96f * red && car.gearRatio(gear_ + 1) > 0.f) { ++gear_; shiftWait_ = 0.4f; }
    // down when the gear below keeps the engine under 78% of the redline, and
    // not while a rear wheel is locking (engine braking on top of the brakes
    // spins a light car): a driver's downshift on the brakes and out of a corner
    else if (down < 0.78f * red && std::min(car.wheel(2).f.slipRatio, car.wheel(3).f.slipRatio) > -0.08f) {
      --gear_;
      shiftWait_ = 0.3f;
    }
  }
  in.gear = gear_;

  // stuck (nose in the trees or a wall, or turned round): after 1.5 s going
  // nowhere on the throttle, back out for 2 s with the wheels turned away
  // from where they pointed, then drive on from first
  const float vs = car.speedMs();
  if (recover_ > 0.f) {
    recover_ -= dt;
    RaceInput r;
    r.gear = -1;
    r.throttle = 0.5f;
    r.steer = hands_ = turned(hands_, -car.steerFor(std::clamp(recoverSteer_, -1.f, 1.f)), handsRate(car.spec(), car.speedMs()) * dt);
    if (recover_ <= 0.f) { gear_ = 1; stuck_ = 0.f; }
    return r;
  }
  if (std::fabs(vs) < 0.7f && in.throttle > 0.4f && car.throttle() > 0.4f) stuck_ += dt;  // (the throttle the car got: not while held)
  else stuck_ = std::max(stuck_ - dt, 0.f);
  if (stuck_ > 1.5f) {
    recover_ = 2.f;
    recoverSteer_ = in.steer > 0.f ? 1.f : -1.f;
    stuck_ = 0.f;
  }
  return in;
}

}  // namespace race
