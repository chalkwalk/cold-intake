#include "TrailDriver.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kOpen = 6.f;  // between obstacles, m/s (prior)
// what each obstacle is taken at, m/s: rocks, steps and gullies at a crawl, one wheel after another; water slower than its own bow wave;
// sand, mud and climbs with way on (priors)
float paceOver(const TrailPart& p) {
  switch (p.kind) {
    case TrailPart::Whoops: return 3.f;
    case TrailPart::Twister: return 2.f;
    case TrailPart::Climb: return p.grade > 0.45f ? 4.f + 10.f * (p.grade - 0.45f) : 4.f;  // (the steepest ask for more than the tyres hold: a run at it)
    case TrailPart::Rocks: return 1.6f;
    case TrailPart::Gullies: return 1.8f;
    case TrailPart::SideSlope: return 2.5f;
    case TrailPart::Step: return 1.5f;
    case TrailPart::Sand: return 5.f;
    case TrailPart::Mud: return 4.5f;
    case TrailPart::Ford: return 2.f;
    case TrailPart::Bog: return 3.5f;
  }
  return 2.5f;
}
bool takesARun(const TrailPart& p) { return p.kind == TrailPart::Climb || p.kind == TrailPart::Sand || p.kind == TrailPart::Mud || p.kind == TrailPart::Bog; }
constexpr float kAside = 1.75f;  // half a trail for each: metres off its middle to let another by, or to go round it
}  // namespace

// The manners of a one-lane trail (as clubs ask of their drivers; the distances and times are priors)
float TrailDriver::amongOthers(float s, float lateral, float want, float dt) {
  const TrailPart* on = nullptr;    // the obstacle under them, and the next
  const TrailPart* next = nullptr;
  for (const TrailPart& p : track_.trailParts()) {
    if (s > p.s0 - 4.f && s < p.s1 + 4.f) on = &p;
    if (!next && p.s0 - 4.f >= s) next = &p;
  }
  const Other* lead = nullptr;
  const Other* tail = nullptr;   // one who asks to come by
  bool behind = false;           // anyone at all
  for (const Other& o : others_) {
    if (o.ds > 0.f && o.ds < 40.f && (!lead || o.ds < lead->ds)) lead = &o;
    behind = behind || (o.ds <= 0.f && o.ds > -60.f && !o.out);
    if (o.ds <= 0.f && o.ds > -60.f && o.asks && !o.out && (!tail || o.ds > tail->ds)) tail = &o;
  }
  // someone held up behind asks to come by: over to the right and stop, clear of the obstacles, until they have. (They hang back from each
  // obstacle until it is clear, so they are seldom close)
  behindFor_ = tail || behindFor_ < 0.f ? std::min(behindFor_ + dt, 20.f) : std::max(behindFor_ - 0.3f * dt, 0.f);
  const bool open = !on && (!next || next->s0 - s > 18.f);
  if (yield_ <= 0.f && behindFor_ > 5.f && tail && open && round_ <= 0.f && tries_ == 0) yield_ = 45.f;
  if (yield_ > 0.f) {
    yield_ -= dt;
    if (!behind) yield_ = std::min(yield_, 1.f);  // (by; they may have an obstacle to cross first)
    if (yield_ <= 0.f) behindFor_ = -30.f;  // (not again at once, if they did not go)
    aside_ = -kAside;
    return std::fabs(lateral + kAside) < 0.6f ? 0.f : std::min(want, 1.5f);
  }
  if (!lead) { slowFor_ = 0.f; round_ = std::max(round_ - dt, 0.f); if (round_ <= 0.f) aside_ = 0.f; return want; }
  // one that has stopped, or crawls in the open, is gone round on the side with the more room
  const bool crawls = lead->out || (lead->speed < 0.4f * want && lead->ds < 14.f && open);
  slowFor_ = crawls ? slowFor_ + dt : 0.f;
  if (slowFor_ > (lead->out ? 0.f : 3.f) && lead->ds < 20.f && (round_ <= 0.f || lead->ds > 8.f)) aside_ = lead->lateral > 0.5f ? -kAside : kAside;  // (they pull over to the right)
  if (slowFor_ > (lead->out ? 0.f : 3.f) && lead->ds < 20.f) round_ = 3.f;
  if (round_ > 0.f) {
    round_ -= dt;
    // (close by it, at a walk; held back while still behind it on its own side)
    const bool clear = std::fabs(lead->lateral - lateral) > 1.9f;
    return lead->ds < 7.f && !clear ? 0.8f : std::min(want, 2.5f);
  }
  aside_ = 0.f;
  // one at a time over an obstacle: held short of it while the one ahead is on it
  if (next && next->s0 - s < 30.f)
    if (const float at = s + lead->ds; at > next->s0 - 4.f && at < next->s1 + 5.f) {
      const float gap = next->s0 - 9.f - s;
      want = std::min(want, gap > 0.f ? std::sqrt(1.6f * gap) : 0.f);
    }
  const float gap = lead->ds - 7.f;  // (centre to centre)
  return std::min(want, gap > 0.f ? std::sqrt(1.6f * gap + std::max(lead->speed, 0.f) * std::max(lead->speed, 0.f)) : 0.f);
}

float TrailDriver::speedAt(float s) const {
  // (the bends: 0.25 g across, on earth)
  float v = kOpen * pace_;
  const float turn = std::fabs(std::remainder(track_.heading(s + 8.f) - track_.heading(s), 6.2831853f)) / 8.f;
  if (turn > 1e-3f) v = std::min(v, std::sqrt(2.45f / turn));
  for (const TrailPart& p : track_.trailParts()) {
    if (s > p.s1 + 2.f) continue;  // (until the rear axle is over)
    const float gap = p.s0 - 3.f - s, over = takesARun(p) ? paceOver(p) * std::max(pace_, 1.f) : paceOver(p) * pace_;
    if (gap > 40.f) break;
    v = std::min(v, gap > 0.f ? std::sqrt(over * over + 2.f * 0.8f * gap) : over);
  }
  return v;
}

float TrailDriver::lineAt(float s) const {
  for (const TrailPart& p : track_.trailParts())
    if (p.easy != 0.f && s > p.s0 - 16.f && s < p.s1 + 3.f) return 2.f * p.easy * std::clamp((s - p.s0 + 16.f) / 10.f, 0.f, 1.f);
  return 0.f;
}

RaceInput TrailDriver::drive(const RaceCar& car, float dt) {
  const V3 p = car.pos();
  const TrackHit here = track_.query(p.x, p.y);
  const float s = here.s, v = car.speedMs();
  const M3 R = car.rot().toMat3();
  if (best_ < 0.f || s < best_ - 60.f || s > best_ + 60.f) { best_ = s; still_ = 0.f; tries_ = 0; }  // (put somewhere else)
  RaceInput in;
  in.low = car.spec().lowRange > 0.f;
  in.stability = false;
  if (car.hooked()) {  // the rope does it, the wheels help a little
    in.gear = gear_ = 1;
    in.throttle = v < 0.6f ? 0.25f : 0.f;
    const float h = track_.heading(s + 5.f);
    const V3 rel = R.transpose().mul(track_.centre(s + 5.f) + V3{-std::sin(h), std::cos(h), 0.f} * lineAt(s) - p);
    in.steer = std::clamp(2.f * std::atan2(rel.y, rel.x), -1.f, 1.f);  // (along the trail, though the rope pulls to a side)
    in.diffLock = true;
    still_ = 0.f;
    best_ = s;
    return in;
  }
  if (back_ > 0.f) {
    // back down the way they came, straight, for a run-up
    back_ -= dt;
    held_ = 0.f;
    in.gear = -1;
    in.throttle = std::clamp(0.4f * (1.5f + v), 0.f, 0.6f);
    in.brake = std::clamp(-0.6f * (1.8f + v), 0.f, 1.f);
    if (v > 0.3f) { in.throttle = 0.f; in.brake = 1.f; }  // (stopped first)
    in.diffLock = true;
    // (going backwards, the tail follows where the nose points away from: nose to the side they have strayed to)
    const float way = track_.heading(s) + std::clamp(0.12f * (here.lateral - lineAt(s)), -0.4f, 0.4f);
    in.steer = std::clamp(-1.5f * std::remainder(way - std::atan2(R.col(0).y, R.col(0).x), 6.2831853f), -0.7f, 0.7f);
    if (back_ <= 0.f || s < from_ - 16.f) { back_ = 0.f; still_ = 0.f; gear_ = 1; best_ = s; }
    return in;
  }
  float want = speedAt(s) * (1.f + 0.35f * float(std::min(tries_, 3)));
  float held = want;
  if (!others_.empty()) {
    held = std::min(want, amongOthers(s, here.lateral, want, dt));
    heldUp_ = std::clamp(heldUp_ + (held < 0.8f * want && yield_ <= 0.f ? dt : -0.2f * dt), 0.f, 12.f);
    want = held;
  }
  // (waiting for another is not being stopped by the ground)
  if (s > best_ + 0.05f) { best_ = s; still_ = 0.f; } else if (held > 0.5f) still_ += dt;
  if (tries_ > 0 && s > from_ + 12.f) tries_ = 0;  // (past it)
  if (still_ > 3.f && tries_ <= 3) {
    ++tries_;
    from_ = tries_ > 1 ? std::max(from_, s) : s;
    if (tries_ <= 3) back_ = 12.f;
    still_ = 0.f;
  }
  const float ahead = 5.f + std::max(v, 0.f), h = track_.heading(s + ahead);
  const V3 to = track_.centre(s + ahead) + V3{-std::sin(h), std::cos(h), 0.f} * (aside_ != 0.f ? aside_ : lineAt(s + ahead)) - p;
  const V3 rel = R.transpose().mul(to);
  in.steer = std::clamp(2.f * std::atan2(rel.y, rel.x), -1.f, 1.f);
  // the locks in for as long as a wheel spins or an obstacle is near, out in the open, where they fight the steering
  bool near = tries_ > 0;
  for (const TrailPart& q : track_.trailParts()) near = near || (s > q.s0 - 8.f && s < q.s1 + 3.f);
  lock_ = near ? 1.f : std::max(lock_ - dt, 0.f);
  in.diffLock = lock_ > 0.f && car.spec().diffLockable;
  in.tractionControl = !in.diffLock;
  // the gear: up past 3,600 rpm, down under 1,500 (priors)
  shift_ -= dt;
  const float rpm = car.engineRpm();
  // (not on a climb, where a change loses the way on, nor for wheels that spin)
  float spin = 0.f;
  for (int i = 0; i < 4; ++i) if (car.wheel(i).grounded) spin = std::max(spin, car.wheel(i).f.slipSpeed);
  bool climbs = R.col(0).z > 0.18f;
  for (const TrailPart& q : track_.trailParts()) climbs = climbs || (q.kind == TrailPart::Climb && s > q.s0 - 12.f && s < q.s0 + 0.5f * (q.s1 - q.s0));  // (a lower gear before its foot)
  if (shift_ <= 0.f && v > 0.5f) {
    const int most = in.low ? 4 : 2;
    if (rpm > 3600.f && gear_ < most && !climbs && spin < 1.5f) { ++gear_; shift_ = 1.2f; } else if (rpm < (climbs ? 2700.f : 1500.f) && gear_ > 1) { --gear_; shift_ = 0.8f; }
  }
  if (v < 0.5f) gear_ = 1;
  in.gear = gear_;
  const float e = want - v;
  held_ = std::clamp(held_ + 0.35f * e * dt, 0.f, 0.9f);
  in.brake = std::clamp(-0.5f * (e + 0.5f), 0.f, 1.f);
  in.throttle = in.brake > 0.f ? 0.f : std::clamp(held_ + 0.35f * e, 0.f, 1.f);
  // a spinning wheel digs and polishes: ease off until it bites, but for mud, which only a turning tread throws off
  if (car.wheel(2).bog < 0.05f && car.wheel(2).mud < 0.5f) in.throttle *= std::clamp(1.f - (spin - 0.6f) / 1.8f, 0.05f, 1.f);
  if (v < -0.3f || (want <= 0.f && v < 0.6f)) { in.brake = 1.f; in.throttle = 0.f; held_ = 0.f; }  // (rolling back: held)
  return in;
}

}  // namespace race
