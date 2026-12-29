#include "WetGlass.h"
#include "CarModel.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kPi = 3.14159265f, kNone = -9.f;
constexpr float kLongest = 0.65f, kClear = 0.02f;  // m
constexpr float kSlow = 54.f / 60.f, kFast = 70.f / 60.f;  // wipes there and back a second
}  // namespace

Windscreen::Windscreen(const CarPart& glass) {
  const auto& v = glass.verts;
  struct Tri { V3 p[3]; };
  std::vector<Tri> tris;
  for (size_t i = 0; i + 35 < v.size(); i += 36) {
    Tri t;
    for (int k = 0; k < 3; ++k) t.p[k] = {v[i + 12 * size_t(k)], v[i + 12 * size_t(k) + 1], v[i + 12 * size_t(k) + 2]};
    V3 n = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
    const float l = len(n);
    if (l < 1e-9f) continue;
    n = n * (1.f / l);
    // facing ahead and up: not a side window's, nor the inner face of any
    if (n.x > 0.25f && n.z > 0.1f && std::fabs(n.y) < 0.7f) tris.push_back(t);
  }
  if (tris.empty()) return;
  // its middle: the lowest and highest glass within 10 cm of the centre line, ahead of the rest
  float ahead = -1e9f;
  for (const Tri& t : tris) for (const V3& p : t.p) ahead = std::max(ahead, p.x);
  V3 lo{0, 0, 1e9f}, hi{0, 0, -1e9f};
  for (const Tri& t : tris) {
    const float y0 = std::min({t.p[0].y, t.p[1].y, t.p[2].y}), y1 = std::max({t.p[0].y, t.p[1].y, t.p[2].y});
    if (y0 > 0.1f || y1 < -0.1f) continue;
    for (const V3& p : t.p) {
      if (p.x < ahead - 1.1f || std::fabs(p.y) > 0.5f) continue;
      if (p.z < lo.z) lo = p;
      if (p.z > hi.z) hi = p;
    }
  }
  if (hi.z - lo.z < 0.1f) return;
  org = {lo.x, 0.f, lo.z};
  up = norm(V3{hi.x - lo.x, 0.f, hi.z - lo.z});
  out = {up.z, 0.f, -up.x};
  tall = len(V3{hi.x - lo.x, 0.f, hi.z - lo.z});
  auto flat = [&](V3 p) { const V3 d = p - org; return V3{d.y, dot(d, up), dot(d, out)}; };
  auto near = [&](const Tri& t) { return std::all_of(t.p, t.p + 3, [&](const V3& p) { const V3 q = flat(p); return q.y > -0.25f && q.y < tall + 0.1f && std::fabs(q.z) < 0.3f; }); };
  for (const Tri& t : tris)
    if (near(t)) for (const V3& p : t.p) wide = std::max(wide, std::fabs(p.y));
  h_.assign(size_t(kU * kV), kNone);
  const float du = 2.f * wide / kU, dv = (tall + 0.06f) / kV;
  for (const Tri& t : tris) {
    if (!near(t)) continue;
    const V3 a = flat(t.p[0]), b = flat(t.p[1]), c = flat(t.p[2]);
    const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::fabs(area) < 1e-9f) continue;
    const int i0 = std::max(0, int((std::min({a.x, b.x, c.x}) + wide) / du) - 1), i1 = std::min(kU - 1, int((std::max({a.x, b.x, c.x}) + wide) / du) + 1);
    const int j0 = std::max(0, int(std::min({a.y, b.y, c.y}) / dv) - 1), j1 = std::min(kV - 1, int(std::max({a.y, b.y, c.y}) / dv) + 1);
    for (int j = j0; j <= j1; ++j)
      for (int i = i0; i <= i1; ++i) {
        const float x = (float(i) + 0.5f) * du - wide, y = (float(j) + 0.5f) * dv;
        const float wb = ((x - a.x) * (c.y - a.y) - (c.x - a.x) * (y - a.y)) / area, wc = ((b.x - a.x) * (y - a.y) - (x - a.x) * (b.y - a.y)) / area;
        if (wb < -1e-3f || wc < -1e-3f || wb + wc > 1.001f) continue;
        float& h = h_[size_t(j * kU + i)];
        h = std::max(h, a.z + wb * (b.z - a.z) + wc * (c.z - a.z));
      }
  }
  fit();
}

bool Windscreen::on(float u, float v) const {
  if (h_.empty()) return false;
  const int i = int(std::floor((u + wide) / (2.f * wide) * kU)), j = int(std::floor(v / (tall + 0.06f) * kV));
  return i >= 0 && i < kU && j >= 0 && j < kV && h_[size_t(j * kU + i)] > kNone;
}

float Windscreen::height(float u, float v) const {
  if (h_.empty()) return 0.f;
  const float x = std::clamp((u + wide) / (2.f * wide) * kU - 0.5f, 0.f, kU - 1.001f), y = std::clamp(v / (tall + 0.06f) * kV - 0.5f, 0.f, kV - 1.001f);
  const int i = int(x), j = int(y);
  auto value = [&](int a, int b) {
    // off the glass: the nearest in this column, else towards the middle
    for (int in = a; in != kU / 2; in += in < kU / 2 ? 1 : -1)
      for (int k = 0; k < kV; ++k) {
        if (b + k < kV && h_[size_t((b + k) * kU + in)] > kNone) return h_[size_t((b + k) * kU + in)];
        if (b - k >= 0 && h_[size_t((b - k) * kU + in)] > kNone) return h_[size_t((b - k) * kU + in)];
      }
    return 0.f;
  };
  const float fx = x - float(i), fy = y - float(j);
  return (value(i, j) * (1.f - fx) + value(i + 1, j) * fx) * (1.f - fy) + (value(i, j + 1) * (1.f - fx) + value(i + 1, j + 1) * fx) * fy;
}

void Windscreen::fit() {
  const float at[2] = {0.72f * wide, 0.02f * wide};
  for (int k = 0; k < 2; ++k) {
    WiperFit w;
    w.u = at[k];
    float edge = 0.f;
    while (edge < tall && !on(w.u, edge)) edge += 0.005f;
    w.v = edge - 0.03f;
    // how far the glass goes each way from the spindle, every degree
    constexpr int kWays = 120;
    float far[kWays];
    for (int a = 0; a < kWays; ++a) {
      const float t = float(a) * kPi / 180.f;
      far[a] = 0.f;
      for (float r = 0.06f; r < 0.9f; r += 0.005f) {
        if (on(w.u - r * std::cos(t), w.v + r * std::sin(t))) far[a] = r;
        else if (far[a] > 0.f || r > 0.2f) break;  // (too low to lie on it)
      }
      far[a] -= kClear;
    }
    float best = 0.f;
    for (int a = 2; a < 32; ++a) {
      float r = kLongest;
      for (int b = a; b < kWays; ++b) {
        r = std::min(r, far[b]);
        const float score = r * r * float(b - a);
        if (r > 0.25f && score > best) { best = score; w.reach = r; w.rest = float(a) * kPi / 180.f; w.top = float(b) * kPi / 180.f; }
      }
    }
    w.inner = 0.28f * w.reach;
    wiper[k] = w;
  }
}

void Windscreen::blades(float swept, std::vector<float>& o) const {
  o.clear();
  if (!fitted()) return;
  // a strip of square section through these points: `flat` across the glass, `thick` off it
  auto bar = [&](const std::vector<V3>& p, float flat, float thick, float shade, float kind) {
    std::vector<V3> c(p.size() * 4);
    for (size_t i = 0; i < p.size(); ++i) {
      const V3 along = norm(p[std::min(i + 1, p.size() - 1)] - p[i > 0 ? i - 1 : 0]), side = norm(cross(out, along)), off = cross(along, side);
      const V3 s = side * (0.5f * flat), f = off * (0.5f * thick);
      c[4 * i] = p[i] - s - f; c[4 * i + 1] = p[i] + s - f; c[4 * i + 2] = p[i] + s + f; c[4 * i + 3] = p[i] - s + f;
    }
    auto put = [&](V3 q, V3 n) { for (float x : {q.x, q.y, q.z, n.x, n.y, n.z, shade, shade, shade, 0.f, 0.45f, kind}) o.push_back(x); };
    auto quad = [&](V3 a, V3 b, V3 d, V3 e) {
      const V3 n = norm(cross(b - a, e - a));
      put(a, n); put(b, n); put(d, n); put(a, n); put(d, n); put(e, n);
    };
    for (size_t i = 0; i + 1 < p.size(); ++i)
      for (size_t k = 0; k < 4; ++k) quad(c[4 * i + k], c[4 * i + 4 + k], c[4 * i + 4 + (k + 1) % 4], c[4 * i + (k + 1) % 4]);
    const size_t e = 4 * (p.size() - 1);
    quad(c[0], c[1], c[2], c[3]);
    quad(c[e + 3], c[e + 2], c[e + 1], c[e]);
  };
  for (const WiperFit& w : wiper) {
    if (w.reach <= 0.f) continue;
    const float t = w.rest + (w.top - w.rest) * swept;
    auto on = [&](float r, float off) { return at(w.u - r * std::cos(t), w.v + r * std::sin(t), off); };
    std::vector<V3> rubber, spine, arm;
    for (int i = 0; i <= 14; ++i) {
      const float r = w.inner + (w.reach - w.inner) * float(i) / 14.f;
      rubber.push_back(on(r, 0.004f));
      spine.push_back(on(r, 0.013f));
    }
    const float mid = 0.5f * (w.inner + w.reach);
    for (int i = 0; i <= 8; ++i) {
      const float x = float(i) / 8.f;
      arm.push_back(on(mid * x, 0.022f + 0.022f * std::sin(kPi * x)));
    }
    bar(rubber, 0.005f, 0.009f, 0.012f, float(kMatRubber));
    bar(spine, 0.014f, 0.009f, 0.018f, float(kMatPlain));
    bar(arm, 0.013f, 0.008f, 0.018f, float(kMatPlain));
  }
}

float WetGlass::catching(V3 n, float air) { return std::max(n.z * kFall + n.x * air, 0.f) / kFall; }

void WetGlass::soak(float s) {
  for (float& c : caught_) c += s;
  wet_ = 1.f;
}

float WetGlass::swept() const { return 0.5f - 0.5f * std::cos(phase_); }
float WetGlass::sweepRate() const { return 0.5f * std::sin(phase_) * turning_; }

void WetGlass::step(float dt, float mmH, float air, V3 screen) {
  air = std::max(air, 0.f);
  const float rain = mmH / 6.f;
  // the side windows stand upright: a breath of wind and the air's own turning bring them a tenth or so; the rear one
  // lies in the roof's lee as the car goes (both priors)
  rate_[Front] = rain * catching(screen, air);
  rate_[Side] = rain * 0.12f;
  rate_[Rear] = rain * std::max(0.8f - 0.05f * air, 0.08f);
  for (int p = 0; p < kPanes; ++p) caught_[p] += rate_[p] * dt;
  wet_ = rain > 0.f ? std::min(1.f, wet_ + dt) : std::max(0.f, wet_ - dt / 240.f * (1.f + air / 10.f));
  const float push = std::clamp((air - 9.f) / 6.f, 0.f, 1.f);
  for (int p = 0; p < kPanes; ++p) {
    ran_[p][0] += dt * 0.05f * (1.f - push);
    ran_[p][1] += dt * 0.015f * std::max(air - 9.f, 0.f);
  }
  if (rain > 0.f) after_ = 3.f;
  const float want = 2.f * kPi * (rate_[Front] > 2.f ? kFast : kSlow);
  if (phase_ == 0.f && after_ <= 0.f) { idle_ += dt; turning_ = 0.f; return; }
  // (a change of speed waits for the blades to be back at rest)
  if (phase_ == 0.f || turning_ == 0.f) turning_ = want;
  phase_ += turning_ * dt;
  if (phase_ >= 2.f * kPi) {
    idle_ = 0.f;
    if (rain <= 0.f) after_ -= 1.f;
    if (after_ <= 0.f) phase_ = 0.f;
    else { phase_ -= 2.f * kPi; turning_ = want; }
  }
}

}  // namespace race
