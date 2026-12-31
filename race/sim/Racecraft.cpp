// Racecraft: what to do about the cars around. Every third of a second a driver imagines the next seconds of a
// handful of moves (keep the line, close up in the tow, hang back, go by on either side now or a little later,
// tight beside a car or with room, cover the one behind), each with the same simple picture of every car near:
// its power against its drag, the tow and the side draft (Air.h), and the speed each turn is good for. Then they
// take the one that leaves them best off for the risk. Nothing here knows what kind of track it is on, nor the
// names of any tactics: a slingshot, a side draft or a lane are only moves that come out ahead (GOALS A4: they
// use what a driver sees, and the car's own limits hold).
//
// Experience is how far ahead they think, how well they judge what a move gains, and what they know of the air
// (DriverSkill). The weights are priors, in metres of road.
#include "vehicle/Air.h"
#include "Driver.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace race {

namespace {
constexpr float kStep = 0.2f, kRho = 1.2f, kG = 9.81f;
constexpr int kNear = 5;  // cars they keep in mind
struct Body {
  float s = 0, v = 0, off = 0;                       // from my own place now; off the racing line
  float power = 0, mass = 1, cdA = 0, frontal = 0, length = 4.5f, width = 1.8f;
  float hold = 0;                                    // m/s2 less than its car could: it is lifting
  bool open = false;
};
}  // namespace

void Driver::setStanding(int place, int n, float share) {
  const float back = n > 1 ? float(place - 1) / float(n - 1) : 0.f;
  const float t = std::clamp(share, 0.f, 1.f);
  urgency_ = place <= 1 ? 0.f : t * t * (0.5f + 0.5f * back);
}

float Driver::turnAt(float s) const {
  const float L = line_.length(), u = std::fmod(s, L);
  return turn_[size_t(int((u < 0 ? u + L : u) / RacingLine::kStep)) % turn_.size()];
}

float Driver::tightest(float s, float v, float over) const {
  float k = 0.f;
  const int n = int(curv_.size());
  for (float t = 0.f; t <= over; t += 0.25f) {
    const float u = std::fmod(s + t * v, line_.length());
    k = std::max(k, curv_[size_t(int((u < 0 ? u + line_.length() : u) / RacingLine::kStep) % n)]);
  }
  return k;
}

float Driver::offLine(float s, float v, float offset) const {
  // off the line a corner is tighter, and changing lanes in it takes grip too; on a straight, or in a speedway's
  // wide turns, it costs little or nothing. (2.5 times the geometry's own loss, up to 2.5% a metre: priors)
  if (std::fabs(offset) < 0.05f) return 1.f;
  return 1.f - std::min(2.5f * tightest(s, v), 0.025f) * std::min(std::fabs(offset), 6.f);
}

void Driver::think(const RaceCar& car, float s0, float lateral, float v0, float care) {
  const float edge = track_.tarmacHalf() - 1.2f;
  const float line0 = line_.lateral(s0);
  // those near, the nearest first
  std::array<SeenCar, kNear> near;
  int n = 0;
  for (const SeenCar& c : seen_) {
    if (c.ds > 120.f || c.ds < -45.f) continue;
    int at = n < kNear ? n++ : (std::fabs(c.ds) < std::fabs(near[kNear - 1].ds) ? kNear - 1 : -1);
    if (at < 0) continue;
    for (; at > 0 && std::fabs(near[size_t(at - 1)].ds) > std::fabs(c.ds); --at) near[size_t(at)] = near[size_t(at - 1)];
    near[size_t(at)] = c;
  }
  // the time gaps they follow at, s: as a rule, and tucked in for a tow or a pass. Bare wheels keep to these as they
  // are (Driver.cpp), so there they show the driver's nature, and close up as the race runs out; with bodywork the
  // stopping distance sets most of it. (priors: 0.19 s tucked in for a middling single-seater's driver, 0.26 for the most timid, 0.14 for a bold one)
  const bool bareSelf = car.spec().openWheels;
  const float usualGap = (bareSelf ? 0.21f : 0.5f) * care;
  const float tuck = bareSelf ? 0.1f * care * (1.f - 0.5f * urgency_) : 0.08f;
  if (n == 0) { move_ = Move{0.f, usualGap, 0.f, skill_.passRoom, false}; return; }

  auto body = [&](const RaceCarSpec& sp, float power) {
    Body b;
    b.power = 0.95f * sp.driveEff * power;  // (a little lost between gears: a prior)
    b.mass = sp.mass; b.cdA = sp.cdA; b.open = sp.openWheels;
    b.frontal = 0.85f * sp.boxSize.y * sp.boxSize.z; b.length = lengthOver(sp); b.width = widthOver(sp);
    return b;
  };
  const float bTrust = skill_.braking * grip_ * road_ * mu0_;
  auto pull = [&](const Body& b, float drag) {
    return std::min(b.power / std::max(b.mass * b.v, 1.f), 0.6f * mu0_) - (0.5f * kRho * drag * b.v * b.v / b.mass) - 0.013f * kG;
  };
  std::array<Body, kNear + 1> start;
  start[0] = body(car.spec(), car.peakPowerW());
  start[0].v = v0;
  start[0].off = lateral - line0;
  for (int i = 0; i < n; ++i) {
    const SeenCar& c = near[size_t(i)];
    Body b = body(c.spec ? *c.spec : car.spec(), c.spec ? c.power : car.peakPowerW());
    b.s = c.ds; b.v = std::max(c.speed, 1.f); b.off = c.lateral - line_.lateral(s0 + c.ds);
    // lifting, or slower through here than I would be: they go on as they are doing
    if (c.spec && b.v < 0.99f * targetSpeed(s0 + c.ds)) b.hold = std::clamp(pull(b, b.cdA) - c.accel, 0.f, 6.f);
    start[size_t(i + 1)] = b;
  }
  // how much a risk weighs with them: their nature, and less as the race runs out on them
  const float wary = care * std::max(1.4f - 0.7f * skill_.aggression - 0.7f * urgency_, 0.3f);
  const float over = std::clamp(skill_.foresight, 1.f, 9.f);

  auto worth = [&](const Move& m) {
    std::array<Body, kNear + 1> b = start;
    float cost = 0.f;
    bool hit = false;
    for (float t = 0.f; t < over; t += kStep) {
      std::array<float, kNear + 1> acc;
      for (int i = 0; i <= n; ++i) {
        Body& me = b[size_t(i)];
        float lost = 0.f, side = 0.f, cap = 1e9f;
        for (int j = 0; j <= n; ++j) {
          if (j == i) continue;
          const Body& o = b[size_t(j)];
          const float ds = o.s - me.s, aside = std::fabs(o.off - me.off);
          const float len = 0.5f * (me.length + o.length);
          if (ds > len && ds < 80.f && aside < 4.f) lost += wakeDeficit(o.cdA, o.open, ds - len, aside);
          if (std::fabs(ds) < 2.f * len && aside > 1.f && aside < 5.f)
            side += me.frontal * sideAir(-ds / len, (aside - 0.5f * (me.width + o.width)) / me.width);
          // whoever is behind in the same lane holds back from the one ahead
          if (ds > 0.5f * len && aside < 0.5f * (me.width + o.width)) {
            const float keep = i == 0 ? std::max(len + 1.5f, m.gapT * me.v) : len + 2.f;
            cap = std::min(cap, o.v + std::copysign(std::sqrt(2.f * bTrust * std::fabs(ds - keep)), ds - keep));
          }
        }
        const float q = (1.f - skill_.airSense * std::min(lost, 0.25f));
        const float at = s0 + me.s;
        float top = targetSpeed(at) * (i == 0 ? offLine(at, me.v, me.off) : 1.f);
        top = std::min(top, std::max(cap, 0.f));
        const float a = pull(me, std::max(me.cdA * q * q + skill_.airSense * side, 0.f)) - me.hold;
        acc[size_t(i)] = std::clamp((top - me.v) / kStep, -1.2f * bTrust, a);
      }
      for (int i = 0; i <= n; ++i) {
        Body& me = b[size_t(i)];
        me.v = std::max(me.v + acc[size_t(i)] * kStep, 1.f);
        // (the way round is longer on the outside of a turn, shorter on the inside)
        const float at = s0 + me.s;
        const float turn = turnAt(at);
        me.s += me.v * kStep / std::max(1.f - turn * (line_.lateral(at) + me.off), 0.5f);
      }
      // across to where the move goes, as the road allows
      Body& me = b[0];
      const float l = line_.lateral(s0 + me.s);
      const float to = std::clamp(t < m.wait ? start[0].off : m.offset, std::min(-edge - l, 0.f), std::max(edge - l, 0.f));
      me.off += std::clamp(to - me.off, -1.5f * kStep, 1.5f * kStep);
      for (int j = 1; j <= n; ++j) {
        const Body& o = b[size_t(j)];
        const float ds = std::fabs(o.s - me.s), len = 0.5f * (me.length + o.length);
        const float gap = std::fabs(o.off - me.off) - 0.5f * (me.width + o.width);
        if (ds < len + 0.3f && gap < 0.1f) { if (t > 0.3f) hit = true; }
        // beside a car: the closer the worse, and worse again through a corner
        else if (ds < len + 1.f && gap < 1.5f)
          cost += kStep * (1.5f - gap) * (1.f + 2.f * std::min(me.v * me.v * std::fabs(turnAt(s0 + me.s)) / kG, 2.f));
        // on a bumper: a worry, more where they may brake
        else if (gap < 0.f && o.s > me.s && ds - len < 0.35f * me.v)
          cost += kStep * 0.4f * (1.f - (ds - len) / (0.35f * me.v)) * (targetSpeed(s0 + me.s + 1.5f * me.v) < me.v ? 3.f : 1.f);
      }
    }
    // where it leaves me, the speed I carry on with, and against whom
    constexpr float kCarry = 2.f, kPlace = 9.f;
    // (with the end near, a place still to be won is worth more than road gained: up to 2.5 times)
    const float chase = kPlace * (1.f + 1.5f * urgency_);
    const float mine = b[0].s + kCarry * b[0].v;
    float score = mine;
    for (int j = 1; j <= n; ++j) {
      const float theirs = b[size_t(j)].s + kCarry * b[size_t(j)].v;
      score -= 0.4f * theirs / float(n);
      score += (near[size_t(j - 1)].ds > 0.f ? chase : kPlace) * std::tanh((mine - theirs) / 6.f);
    }
    return score - wary * (cost + (hit ? 45.f : 0.f));
  };

  // the moves worth a thought
  std::array<Move, 24> moves;
  int count = 0;
  auto add = [&](float offset, float gapT, float wait, float room, bool closeUp) {
    if (count < int(moves.size())) moves[size_t(count++)] = {offset, gapT, wait, room, closeUp};
  };
  const float room = skill_.passRoom + 0.5f * std::max(care - 1.f, 0.f);
  add(0.f, usualGap, 0.f, room, false);
  add(0.f, tuck, 0.f, room, true);                   // close up in the tow
  add(0.f, 1.6f * usualGap, 0.f, room, false);       // hang back, for a run at them
  add(start[0].off, usualGap, 0.f, room, false);     // stay in this lane
  int beside = 0;
  for (int i = 0; i < n && beside < 2; ++i) {
    const Body& o = start[size_t(i + 1)];
    if (o.s < -6.f || o.s > 70.f) continue;
    ++beside;
    const float half = 0.5f * (start[0].width + o.width), at = line_.lateral(s0 + o.s) + o.off;
    for (float dir : {1.f, -1.f})
      for (float r : {0.35f, room}) {
        if (std::fabs(at + dir * (half + r)) > edge) continue;  // no road there
        add(o.off + dir * (half + r), tuck, 0.f, r, true);
        if (o.s > 6.f && r == room) add(o.off + dir * (half + r), tuck, 1.6f, r, true);
      }
  }
  for (int i = 0; i < n; ++i) {
    const Body& o = start[size_t(i + 1)];
    if (near[size_t(i)].lapping || o.s > -5.f || o.s < -1.f * v0 || std::fabs(o.off - start[0].off) > 5.f) continue;
    add(o.off, usualGap, 0.f, room, false);          // cover the one behind
    break;
  }
  ++thoughts_;
  Move best = move_;
  float bestWorth = -1e9f;
  for (int i = 0; i < count; ++i) {
    const Move& m = moves[size_t(i)];
    // what they get wrong about each move: the same for a second or so, and never the same for two drivers
    uint32_t x = skill_.seed * 747796405u + (thoughts_ / 4u) * 2891336453u + uint32_t(i) * 277803737u;
    x ^= x >> 16; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
    float w = worth(m) + skill_.misjudge * (float(x & 0xffffff) / float(0xffffff) * 2.f - 1.f);
    if (std::fabs(m.offset - move_.offset) < 0.6f) w += 2.f;  // they do not change their mind for nothing
    if (i == count - 1 && m.offset != 0.f && m.gapT == usualGap) w -= 5.f * (1.f - skill_.defence);
    if (w > bestWorth) { bestWorth = w; best = m; }
  }
  move_ = best;
}

}  // namespace race
