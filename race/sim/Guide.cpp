#include "Guide.h"
#include <algorithm>
#include <cmath>

namespace race {

Guide::Guide(const Track& t, const RaceCar& car) : track_(t), line_(driverLine(t, car.spec(), plan())), driver_(t, line_, car, plan()) {}

void Guide::setGrip(float g) {
  if (std::fabs(g - grip_) < 0.02f) return;
  grip_ = g;
  driver_.setGrip(g);
}

float Guide::steer(const RaceCar& car) const {
  const V3 p = car.pos();
  const float v = std::max(car.speedMs(), 0.f);
  if (v < 2.f) return 0.f;
  const TrackHit h = track_.query(p.x, p.y);
  const float ahead = 5.f + 0.55f * v;  // (m: as far as the computer drivers look, about)
  // to the line, but no more than 3 m across to it: from further off, along the road and gently in
  const float s = h.s + ahead, off = h.lateral - line_.lateral(h.s), keep = off - std::clamp(off, -3.f, 3.f);
  const float a = track_.heading(s);
  const V3 aim = driver_.linePoint(s) + V3{-std::sin(a), std::cos(a), 0.f} * keep;
  const M3 R = car.rot().toMat3();
  const V3 to = aim - p;
  // along the way the car goes, not its nose
  const V3 way = norm(V3{car.vel().x, car.vel().y, 0.f});
  if (dot(way, R.col(0)) < 0.5f) return 0.f;  // (backwards, or sideways: theirs to sort out)
  const float x = to.x * way.x + to.y * way.y, y = way.x * to.y - way.y * to.x;
  const float bend = 2.f * y / std::max(x * x + y * y, 1.f);  // pure pursuit
  // the bend that all of the steering would give (RaceCar::steerFor)
  const float lock = car.spec().maxSteerDeg * 0.01745329f * steerLimit(v) / car.spec().wheelbase, fast = 0.85f * car.gripAccel(v, grip_) / (v * v);
  const float most = v < 8.f ? lock : std::max(fast, 0.2f * lock);
  return std::clamp(bend / most, -1.f, 1.f);
}

float Guide::helped(float player, float guide) {
  return std::clamp(player + (1.f - 0.75f * std::min(std::fabs(player), 1.f)) * guide, -1.f, 1.f);
}

float Guide::urgency(float v, float planned) { return std::clamp((v / std::max(planned, 1.f) - 0.98f) / 0.10f, 0.f, 1.f); }

std::vector<float> Guide::paint(const RaceCar& car) const {
  std::vector<float> out;
  constexpr float kFrom = 6.f, kEach = 4.f, kLong = 2.2f, kHalf = 0.16f;  // m
  const V3 p = car.pos();
  const float v = std::max(car.speedMs(), 0.f), here = track_.query(p.x, p.y).s, L = track_.length();
  const float reach = std::clamp(5.f * v, 60.f, 220.f), end = track_.finish() > 0.f ? L : 1e9f;
  // (they lie still on the road: the car goes over them)
  for (float s = std::ceil((here + kFrom) / kEach) * kEach; s < here + reach && s + kLong < end; s += kEach) {
    const float k = urgency(v, speedAt(s));
    const V3 go{0.10f, 0.80f, 0.25f}, lift{0.95f, 0.66f, 0.05f}, brake{0.90f, 0.08f, 0.05f};
    const V3 col = k < 0.5f ? go + (lift - go) * (2.f * k) : lift + (brake - lift) * (2.f * k - 1.f);
    const float seen = 0.75f * std::clamp((s - here - kFrom) / 6.f, 0.f, 1.f) * std::clamp((here + reach - s) / (0.4f * reach), 0.f, 1.f);
    V3 at[2][2];
    for (int i = 0; i < 2; ++i) {
      const float u = s + float(i) * kLong, a = track_.heading(u);
      const V3 mid = driver_.linePoint(u), side{-std::sin(a), std::cos(a), 0.f};
      for (int j = 0; j < 2; ++j) {
        at[i][j] = mid + side * (j ? kHalf : -kHalf);
        at[i][j].z = track_.query(at[i][j].x, at[i][j].y).height + 0.015f;
      }
    }
    for (const V3& q : {at[0][0], at[1][0], at[1][1], at[0][0], at[1][1], at[0][1]}) out.insert(out.end(), {q.x, q.y, q.z, col.x, col.y, col.z, seen});
  }
  return out;
}

}  // namespace race
