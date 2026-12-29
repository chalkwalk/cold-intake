#include "RollCage.h"
#include "PartMesh.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace race {
namespace {

// the cabin's inside: how far it is from a to b before something of the car's is met (1: nothing is)
struct Cabin {
  std::vector<const float*> tris;
  explicit Cabin(const std::map<std::string, CarPart>& car) {
    static const char* const kRound[] = {"glass", "headliner", "pillar_lining", "window_ring", "body", "roof", "door_l", "door_r", "door_fl", "door_fr",
                                         "door_rl", "door_rr", "boot", "tailgate", "quarters", "pillars"};
    for (const char* n : kRound)
      if (auto it = car.find(n); it != car.end())
        for (size_t i = 0; i + 35 < it->second.verts.size(); i += 36) tris.push_back(&it->second.verts[i]);
  }
  float clear(V3 a, V3 b) const {
    float t = 1.f;
    const V3 d = b - a;
    for (const float* q : tris) {
      const V3 p{q[0], q[1], q[2]}, e = V3{q[12], q[13], q[14]} - p, f = V3{q[24], q[25], q[26]} - p, h = cross(d, f);
      const float det = dot(e, h);
      if (std::fabs(det) < 1e-9f) continue;
      const V3 s = a - p, k = cross(s, e);
      const float u = dot(s, h) / det, v = dot(d, k) / det, w = dot(f, k) / det;
      if (u >= 0.f && v >= 0.f && u + v <= 1.f && w > 0.f) t = std::min(t, w);
    }
    return t;
  }
};

// a tube through these points, its joints mitred round
void tube(CarPart& part, const std::vector<V3>& path, const Look& l) {
  constexpr int kN = 10;
  if (path.size() < 2) return;
  std::vector<std::array<V3, kN>> at, out;
  V3 side{0, 0, 0};
  for (size_t i = 0; i < path.size(); ++i) {
    const V3 in = i ? norm(path[i] - path[i - 1]) : norm(path[1] - path[0]), on = i + 1 < path.size() ? norm(path[i + 1] - path[i]) : in;
    const V3 way = norm(in + on);
    if (i == 0) side = norm(cross(way, std::fabs(way.z) < 0.8f ? V3{0, 0, 1} : V3{1, 0, 0}));
    side = norm(side - way * dot(side, way));
    const V3 up = cross(way, side);
    at.emplace_back(); out.emplace_back();
    for (int k = 0; k < kN; ++k) {
      const float a = 6.2831853f * float(k) / kN;
      out.back()[size_t(k)] = side * std::cos(a) + up * std::sin(a);
      at.back()[size_t(k)] = path[i] + out.back()[size_t(k)] * kCageTube;
    }
  }
  for (size_t i = 0; i + 1 < path.size(); ++i)
    for (size_t k = 0; k < kN; ++k) {
      const size_t m = (k + 1) % kN;
      tri(part, {at[i][k], at[i][m], at[i + 1][k]}, {out[i][k], out[i][m], out[i + 1][k]}, l);
      tri(part, {at[i + 1][k], at[i][m], at[i + 1][m]}, {out[i + 1][k], out[i][m], out[i + 1][m]}, l);
    }
}

}  // namespace

CarPart makeRollCage(const std::map<std::string, CarPart>& car, const std::string& body) {
  CarPart cage;
  static const std::set<std::string> kWith = {"coupe", "saloon", "muscle", "gt", "supercar", "fastback"};
  const auto seats = car.find("seats"), glass = car.find("glass");
  if (!kWith.count(body) || seats == car.end() || glass == car.end()) return cage;
  const Cabin in(car);
  constexpr float kFrom = 0.82f, kGap = kCageTube + 0.022f;  // m: where the measuring rays start, and how far the tubes keep off the lining
  // where a tube may run at x, in the direction `deg` above level to the left
  const auto place = [&](float x, float deg) {
    const float a = deg * 0.0174533f;
    const V3 o{x, 0.f, kFrom}, way{0.f, std::cos(a), std::sin(a)};
    const float d = 1.3f * in.clear(o, o + way * 1.3f);
    return o + way * std::max(std::min(d, 1.0f) - kGap / std::max(std::cos(0.5f * a), 0.6f), 0.1f);
  };
  const auto over = [](V3 p) { return V3{p.x, -p.y, p.z}; };
  const Look steel{{0.055f, 0.055f, 0.058f}, 0.f, 0.60f, kMatPlain};
  // the main hoop, behind the front seats (which are 0.69 m long)
  const float x = seats->second.maxX - 0.69f - 0.05f;
  std::vector<V3> half;
  const V3 low = place(x, 8.f);
  half.push_back({x, std::min(low.y, 0.66f), 0.30f});
  half.push_back({x, std::min(low.y, 0.66f), 0.74f});
  for (float d : {8.f, 20.f, 30.f, 38.f, 47.f, 58.f, 72.f}) half.push_back(place(x, d));
  std::vector<V3> hoop = half;
  for (size_t i = half.size(); i-- > 0;) hoop.push_back(over(half[i]));
  tube(cage, hoop, steel);
  const V3 top = place(x, 47.f), foot{x, half[0].y, 0.34f}, waist{x, half[1].y, 0.70f};
  tube(cage, {top, over(foot)}, steel);
  tube(cage, {waist, over(waist)}, steel);
  // forward along the roof's edge and down inside the windscreen's pillars, close along their lining: any further in they stand in the
  // driver's view
  std::vector<V3> rail{top};
  V3 head{0, 0, 0}, sill{0, 0, 0};
  const auto lining = car.find("pillar_lining");
  if (lining != car.end() && !lining->second.verts.empty()) {
    const CarPart& p = lining->second;
    float n0 = 0.f, n1 = 0.f;
    for (size_t i = 0; i + 12 <= p.verts.size(); i += 12) {
      const V3 q{p.verts[i], std::fabs(p.verts[i + 1]), p.verts[i + 2]};
      if (q.x < p.minX + 0.05f) { head = head + q; ++n0; }
      if (q.x > p.maxX - 0.05f) { sill = sill + q; ++n1; }
    }
    head = head * (1.f / n0); sill = sill * (1.f / n1);
  } else {
    // (no lining to go by: a pillar's slope, from the glass)
    const float gx = glass->second.maxX, gy = glass->second.maxY;
    sill = {gx - 0.14f, gy - 0.10f, glass->second.minZ + 0.02f};
    head = place(gx - 0.70f, 36.f) + V3{0, kGap, 0};
  }
  head = head + V3{-0.03f, -kGap, -kGap}; sill = sill + V3{-0.05f, -kGap, 0.f};
  const float up = std::atan2(head.z - kFrom, head.y) * 57.29578f;
  for (int k = 1; k < 5; ++k) {
    const float t = float(k) / 5.f;
    rail.push_back(place(x + (head.x - x) * t, 47.f + (up - 47.f) * t));
  }
  rail.push_back(head);
  rail.push_back(sill);
  if (rail.size() > 2) {
    const V3 end = rail.back();
    rail.push_back({end.x + 0.02f, end.y, 0.45f});
    std::vector<V3> right;
    for (const V3& p : rail) right.push_back(over(p));
    tube(cage, rail, steel);
    tube(cage, right, steel);
    const V3 a{x, half[1].y, 0.58f}, b{end.x + 0.02f, end.y, 0.58f};
    tube(cage, {a, b}, steel);
    tube(cage, {over(a), over(b)}, steel);
  }
  // back from the hoop's corners to the arches, crossed: as far as the cabin has room for
  for (float far = 0.80f; far > 0.25f; far -= 0.08f) {
    const V3 from = top + V3{-0.02f, -0.02f, -0.02f}, back{x - far, 0.46f, 0.66f};
    const V3 d = back - from;
    if (in.clear(from + d * 0.04f, back + V3{0, 0, 0.03f}) < 1.f || in.clear(from + d * 0.04f, V3{back.x, -back.y, back.z}) < 1.f) continue;
    tube(cage, {from, back}, steel);
    tube(cage, {over(from), over(back)}, steel);
    tube(cage, {from, over(back)}, steel);
    tube(cage, {over(from), back}, steel);
    break;
  }
  return cage;
}

}  // namespace race
