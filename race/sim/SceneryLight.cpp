#include "SceneryLight.h"
#include "Scenery.h"
#include "Threads.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <numeric>
#include <sstream>
#include <unordered_map>

namespace race {
namespace {
constexpr size_t kV = 12;
constexpr float kFar = 1e9f;
V3 at3(const std::vector<float>& v, size_t i) { return {v[i], v[i + 1], v[i + 2]}; }
V3 least(V3 a, V3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
V3 most(V3 a, V3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
float axis(V3 a, int k) { return k == 0 ? a.x : k == 1 ? a.y : a.z; }
}  // namespace

int SceneryLight::build(std::vector<int>& order, int from, int n) {
  // (called on triangles in the order given; `order` is sorted in place)
  const int me = int(nodes_.size());
  nodes_.push_back({});
  V3 lo{kFar, kFar, kFar}, hi{-kFar, -kFar, -kFar}, mlo = lo, mhi = hi;
  for (int i = from; i < from + n; ++i) {
    const V3* t = &tri_[size_t(order[size_t(i)]) * 3];
    for (int k = 0; k < 3; ++k) { lo = least(lo, t[k]); hi = most(hi, t[k]); }
    const V3 m = (t[0] + t[1] + t[2]) * (1.f / 3.f);
    mlo = least(mlo, m); mhi = most(mhi, m);
  }
  Node node{lo, hi, from, n, 0};
  if (n > 4) {
    const V3 d = mhi - mlo;
    const int ax = d.x > d.y && d.x > d.z ? 0 : d.y > d.z ? 1 : 2;
    const int half = n / 2;
    std::nth_element(order.begin() + from, order.begin() + from + half, order.begin() + from + n, [&](int a, int b) {
      const V3 *p = &tri_[size_t(a) * 3], *q = &tri_[size_t(b) * 3];
      return axis(p[0] + p[1] + p[2], ax) < axis(q[0] + q[1] + q[2], ax);
    });
    node.n = 0;
    build(order, from, half);
    node.right = build(order, from + half, n - half);
  }
  nodes_[size_t(me)] = node;
  return me;
}

SceneryLight::Hit SceneryLight::cast(V3 o, V3 d) const {
  Hit best{kFar, -1, false};
  if (nodes_.empty()) return best;
  auto inv = [](float x) { return 1.f / (std::fabs(x) < 1e-7f ? (x < 0 ? -1e-7f : 1e-7f) : x); };
  const V3 q{inv(d.x), inv(d.y), inv(d.z)};
  int stack[64], top = 0;
  stack[top++] = 0;
  while (top > 0) {
    const int at = stack[--top];
    const Node& n = nodes_[size_t(at)];
    const float x0 = (n.lo.x - o.x) * q.x, x1 = (n.hi.x - o.x) * q.x, y0 = (n.lo.y - o.y) * q.y, y1 = (n.hi.y - o.y) * q.y, z0 = (n.lo.z - o.z) * q.z, z1 = (n.hi.z - o.z) * q.z;
    const float in = std::max({std::min(x0, x1), std::min(y0, y1), std::min(z0, z1), 0.f}), out = std::min({std::max(x0, x1), std::max(y0, y1), std::max(z0, z1), best.t});
    if (in > out) continue;
    if (n.n == 0) { stack[top++] = n.right; stack[top++] = at + 1; continue; }
    for (int i = n.from; i < n.from + n.n; ++i) {
      const V3 a = tri_[size_t(i) * 3], e1 = tri_[size_t(i) * 3 + 1] - a, e2 = tri_[size_t(i) * 3 + 2] - a;
      const V3 p = cross(d, e2);
      const float det = dot(e1, p);
      if (std::fabs(det) < 1e-9f) continue;
      const V3 s = o - a;
      const float u = dot(s, p) / det;
      if (u < 0.f || u > 1.f) continue;
      const V3 r = cross(s, e1);
      const float v = dot(d, r) / det, t = dot(e2, r) / det;
      if (v < 0.f || u + v > 1.f || t < 1e-4f || t >= best.t) continue;
      best = {t, i, det < 0.f};
    }
  }
  return best;
}

DayShare SceneryLight::at(V3 p, V3 n, int rays) const {
  n = norm(n);
  const V3 up = std::fabs(n.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0}, t = norm(cross(up, n)), b = cross(n, t);
  DayShare s;
  int inside = 0;
  for (int k = 0; k < rays; ++k) {
    const float z = std::sqrt(1.f - (float(k) + 0.5f) / float(rays)), r = std::sqrt(std::max(1.f - z * z, 0.f)), a = float(k) * 2.39996323f;
    const V3 d = t * (r * std::cos(a)) + b * (r * std::sin(a)) + n * z;
    const Hit h = cast(p, d);
    const float ground = d.z < -1e-4f ? std::max(p.z, 0.01f) / -d.z : kFar;
    if (h.tri < 0 || h.t > ground) { (d.z < 0.f ? s.ground : s.sky) += 1.f; continue; }
    if (h.back) { ++inside; continue; }
    if (direct_.empty()) continue;
    const DayShare& there = direct_[size_t(h.tri)];
    s.ground += grey_[size_t(h.tri)] * there.ground;
    s.own += grey_[size_t(h.tri)] * there.sky;
  }
  const float w = 1.f / float(rays);
  if (inside > rays * 3 / 5) return {-1.f, 0.f, 0.f};  // (within another part: nobody sees it)
  return {s.sky * w, s.ground * w, s.own * w};
}

SceneryLight::SceneryLight(const std::vector<const std::vector<float>*>& parts) {
  std::vector<float> grey;
  for (const auto* v : parts)
    for (size_t i = 0; i + 3 * kV <= v->size(); i += 3 * kV) {
      for (size_t k = 0; k < 3; ++k) tri_.push_back(at3(*v, i + k * kV));
      grey.push_back(std::clamp(0.30f * (*v)[i + 6] + 0.59f * (*v)[i + 7] + 0.11f * (*v)[i + 8], 0.f, 0.9f));
    }
  const int n = int(grey.size());
  if (n == 0) return;
  whose_.resize(size_t(n));
  std::iota(whose_.begin(), whose_.end(), 0);
  build(whose_, 0, n);
  std::vector<V3> sorted(tri_.size());
  grey_.resize(size_t(n));
  for (int i = 0; i < n; ++i) {
    const size_t w = size_t(whose_[size_t(i)]);
    for (size_t k = 0; k < 3; ++k) sorted[size_t(i) * 3 + k] = tri_[w * 3 + k];
    grey_[size_t(i)] = grey[w];
  }
  tri_ = std::move(sorted);
  auto share = [](int count, auto&& each) {
    std::atomic<int> next{0};
    auto work = [&] { for (int i; (i = next.fetch_add(64)) < count;) for (int k = i; k < std::min(i + 64, count); ++k) each(k); };
    std::vector<Worker> crew;
    for (int i = 1; i < 4; ++i) crew.emplace_back(work);
    work();
    for (Worker& w : crew) w.join();
  };
  std::vector<DayShare> first(static_cast<size_t>(n));
  share(n, [&](int i) {
    const V3 a = tri_[size_t(i) * 3], b = tri_[size_t(i) * 3 + 1], c = tri_[size_t(i) * 3 + 2], m = (a + b + c) * (1.f / 3.f), f = cross(b - a, c - a);
    if (len(f) < 1e-9f) return;
    DayShare s = at(m + norm(f) * 0.02f, f, 24);
    first[size_t(i)] = s.sky < 0.f ? DayShare{} : s;
  });
  direct_ = std::move(first);
}

std::vector<DayShare> SceneryLight::corners(const std::vector<float>& verts) const {
  // corners at one place that face one way are one, looked at from a little inside the first face met there
  struct Key { std::array<int, 6> k; bool operator==(const Key& o) const { return k == o.k; } };
  struct Mix { size_t operator()(const Key& q) const { uint64_t h = 1469598103934665603ull; for (int x : q.k) h = (h ^ uint32_t(x)) * 1099511628211ull; return size_t(h ^ (h >> 29)); } };
  std::unordered_map<Key, DayShare, Mix> known;
  std::vector<DayShare> out;
  out.reserve(verts.size() / kV);
  for (size_t i = 0; i + 3 * kV <= verts.size(); i += 3 * kV) {
    const V3 mid = (at3(verts, i) + at3(verts, i + kV) + at3(verts, i + 2 * kV)) * (1.f / 3.f);
    DayShare s[3], mean;
    int good = 0;
    for (size_t k = 0; k < 3; ++k) {
      const V3 p = at3(verts, i + k * kV), n = at3(verts, i + k * kV + 3), in = mid - p;
      auto r = [](float x, float per) { return int(std::lround(x * per)); };
      const auto [it, fresh] = known.try_emplace(Key{{r(p.x, 200), r(p.y, 200), r(p.z, 200), r(n.x, 12), r(n.y, 12), r(n.z, 12)}});
      if (fresh) {
        const V3 inward = len(in) > 1e-4f ? norm(in) * std::min(0.06f, 0.5f * len(in)) : V3{0, 0, 0};
        it->second = at(p + norm(n) * 0.02f + inward, n);
        if (it->second.sky < 0.f) it->second = at(p + norm(n) * 0.10f + inward, n);  // (under a strip of trim)
      }
      s[k] = it->second;
      if (s[k].sky >= 0.f) { mean.sky += s[k].sky; mean.ground += s[k].ground; mean.own += s[k].own; ++good; }
    }
    // (a corner hidden in another part takes after the triangle's others)
    const float w = good ? 1.f / float(good) : 0.f;
    for (const DayShare& q : s) out.push_back(q.sky >= 0.f ? q : DayShare{mean.sky * w, mean.ground * w, mean.own * w});
  }
  return out;
}

std::map<std::string, std::vector<DayShare>> lightBuildings(const std::map<std::string, CarPart>& parts, const std::vector<std::string>& buildings) {
  std::map<std::string, std::vector<DayShare>> out;
  for (const std::string& b : buildings) {
    std::vector<const std::vector<float>*> all;
    std::vector<std::pair<const std::vector<float>*, std::vector<DayShare>*>> jobs;
    for (const std::string& name : sceneryParts(b)) {
      const auto it = parts.find(name);
      if (it == parts.end() || out.count(name)) continue;
      all.push_back(&it->second.verts);
      jobs.push_back({&it->second.verts, &out[name]});
    }
    const SceneryLight lit(all);
    std::sort(jobs.begin(), jobs.end(), [](const auto& p, const auto& q) { return p.first->size() > q.first->size(); });
    std::atomic<size_t> next{0};
    auto work = [&] { for (size_t i; (i = next++) < jobs.size();) *jobs[i].second = lit.corners(*jobs[i].first); };
    std::vector<Worker> crew;
    for (int i = 1; i < 4; ++i) crew.emplace_back(work);
    work();
    for (Worker& w : crew) w.join();
  }
  return out;
}

namespace {
const std::vector<std::string> kLit = {"stand", "pits", "tower", "gantry", "truck", "marquee", "marshal"};
// a part's shape in a number, so that a file made for another is not taken for its own
uint32_t shapeOf(const std::vector<float>& v) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < v.size(); ++i)
    if (i % kV < 6) h = (h ^ uint32_t(int32_t(std::lround(v[i] * 500.f)))) * 16777619u;
  return h;
}
}  // namespace

// a line a part: its name, corners, shape; then three bytes a corner, part after part
bool saveBuildings(const std::string& file, const std::map<std::string, CarPart>& parts) {
  const auto all = lightBuildings(parts, kLit);
  std::ofstream f(file, std::ios::binary);
  for (const auto& [name, d] : all) f << name << ' ' << d.size() << ' ' << shapeOf(parts.at(name).verts) << '\n';
  f << ".\n";
  for (const auto& [name, d] : all)
    for (const DayShare& s : d)
      for (float x : {s.sky, s.ground, s.own}) f.put(char(uint8_t(std::lround(255.f * std::clamp(x, 0.f, 1.f)))));
  return bool(f);
}

std::map<std::string, std::vector<DayShare>> readBuildings(const std::string& file, const std::map<std::string, CarPart>& parts) {
  std::map<std::string, std::vector<DayShare>> out;
  std::ifstream f(file, std::ios::binary);
  std::vector<std::pair<std::string, size_t>> list;
  std::string line;
  while (std::getline(f, line) && line != ".") {
    std::istringstream in(line);
    std::string name;
    size_t n = 0;
    uint32_t shape = 0;
    if (!(in >> name >> n >> shape)) return {};
    const auto it = parts.find(name);
    if (it == parts.end() || it->second.verts.size() != n * kV || shapeOf(it->second.verts) != shape) return {};
    list.push_back({name, n});
  }
  for (const std::string& b : kLit)
    for (const std::string& name : sceneryParts(b))
      if (parts.count(name) && std::none_of(list.begin(), list.end(), [&](const auto& l) { return l.first == name; })) return {};
  for (const auto& [name, n] : list) {
    std::string bytes(n * 3, '\0');
    if (!f.read(bytes.data(), std::streamsize(bytes.size()))) return {};
    std::vector<DayShare>& d = out[name];
    d.resize(n);
    auto x = [&](size_t i) { return float(uint8_t(bytes[i])) / 255.f; };
    for (size_t i = 0; i < n; ++i) d[i] = {x(3 * i), x(3 * i + 1), x(3 * i + 2)};
  }
  return out;
}

std::map<std::string, std::vector<DayShare>> buildingsLight(const std::string& dir, const std::map<std::string, CarPart>& parts) {
  auto out = readBuildings(dir + "/buildings.light", parts);
  return out.empty() ? lightBuildings(parts, kLit) : out;
}

std::array<DayShare, 10> standRows(const std::map<std::string, CarPart>& parts, const std::map<std::string, std::vector<DayShare>>& shares) {
  std::array<DayShare, 10> row{};
  std::array<int, 10> n{};
  const auto part = parts.find("grandstand");
  const auto known = shares.find("grandstand");
  if (part != parts.end() && known != shares.end()) {
    const std::vector<float>& v = part->second.verts;
    for (size_t i = 0; i < known->second.size(); ++i) {
      const float z = v[12 * i + 2];
      const int k = int(std::lround(z / 0.9f)) - 1;
      if (v[12 * i + 5] < 0.99f || k < 0 || k > 9 || std::fabs(z - 0.9f * float(k + 1)) > 0.01f) continue;
      const DayShare& d = known->second[i];
      row[size_t(k)].sky += d.sky; row[size_t(k)].ground += d.ground; row[size_t(k)].own += d.own;
      ++n[size_t(k)];
    }
  }
  for (size_t k = 0; k < 10; ++k) {
    if (n[k] == 0) { row[k] = {1.f, 0.f, 0.f}; continue; }
    const float w = 1.f / float(n[k]);
    row[k] = {row[k].sky * w, row[k].ground * w, row[k].own * w};
  }
  return row;
}

std::array<DayShare, 10> sitterRows(const std::map<std::string, CarPart>& parts) {
  std::vector<const std::vector<float>*> all;
  for (const std::string& name : sceneryParts("stand"))
    if (const auto it = parts.find(name); it != parts.end()) all.push_back(&it->second.verts);
  const SceneryLight lit(all);
  std::array<DayShare, 10> rows{};
  for (int r = 0; r < 10; ++r)
    for (float x : {-24.f, -9.f, 3.f, 14.f, 25.f}) {  // (the seats' places: standSeats; the chest 0.4 m over the seat)
      const DayShare d = lit.at({x, 5.27f - 1.2f * float(r), 0.9f * float(r + 1) + kSeatHigh + 0.4f}, {0.f, 1.f, 0.f});
      DayShare& q = rows[size_t(r)];
      q.sky += 0.2f * d.sky; q.ground += 0.2f * d.ground; q.own += 0.2f * d.own;
    }
  return rows;
}

const std::array<DayShare, 10> kSitters = {{{0.52f, 0.21f, 0.04f}, {0.49f, 0.27f, 0.03f}, {0.46f, 0.30f, 0.03f}, {0.41f, 0.29f, 0.03f}, {0.38f, 0.29f, 0.03f},
                                            {0.32f, 0.31f, 0.02f}, {0.28f, 0.32f, 0.02f}, {0.25f, 0.32f, 0.01f}, {0.17f, 0.32f, 0.02f}, {0.14f, 0.33f, 0.01f}}};

}  // namespace race
