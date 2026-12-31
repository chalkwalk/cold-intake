#include "DialFace.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace race {
namespace {

struct P { float x, y; };
using Line = std::vector<P>;
struct Letter { std::vector<Line> lines; float width; };

Line arc(float cx, float cy, float rx, float ry, float from, float to, Line l = {}) {
  const int n = std::max(3, int(std::fabs(to - from) / 24.f));
  for (int i = 0; i <= n; ++i) {
    const float a = (from + (to - from) * float(i) / float(n)) * 0.0174533f;
    l.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
  }
  return l;
}
Line then(Line l, P p) { l.push_back(p); return l; }

// a plain sans, drawn as strokes: figures one unit high
Letter letter(char c) {
  switch (c) {
    case '0': return {{then(arc(0.29f, 0.29f, 0.29f, 0.29f, 180.f, 360.f, arc(0.29f, 0.71f, 0.29f, 0.29f, 0.f, 180.f)), {0.58f, 0.71f})}, 0.58f};
    case '1': return {{{{0.06f, 0.80f}, {0.32f, 1.f}, {0.32f, 0.f}}}, 0.40f};
    case '2': return {{then(then(arc(0.29f, 0.71f, 0.28f, 0.29f, 170.f, -32.f), {0.f, 0.f}), {0.58f, 0.f})}, 0.58f};
    case '3': return {{arc(0.27f, 0.755f, 0.25f, 0.245f, 155.f, -90.f), arc(0.27f, 0.265f, 0.30f, 0.265f, 90.f, -155.f)}, 0.58f};
    case '4': return {{{{0.44f, 0.f}, {0.44f, 1.f}, {0.f, 0.28f}, {0.62f, 0.28f}}}, 0.62f};
    case '5': return {{arc(0.27f, 0.32f, 0.31f, 0.32f, 130.f, -150.f, {{0.54f, 1.f}, {0.10f, 1.f}, {0.05f, 0.54f}})}, 0.58f};
    case '6': return {{arc(0.29f, 0.31f, 0.29f, 0.31f, 0.f, 360.f), {{0.f, 0.33f}, {0.05f, 0.62f}, {0.19f, 0.86f}, {0.42f, 1.f}}}, 0.58f};
    case '7': return {{{{0.f, 1.f}, {0.56f, 1.f}, {0.18f, 0.f}}}, 0.56f};
    case '8': return {{arc(0.29f, 0.765f, 0.24f, 0.235f, 0.f, 360.f), arc(0.29f, 0.265f, 0.29f, 0.265f, 0.f, 360.f)}, 0.58f};
    case '9': return {{arc(0.29f, 0.69f, 0.29f, 0.31f, 0.f, 360.f), {{0.58f, 0.67f}, {0.53f, 0.38f}, {0.39f, 0.14f}, {0.16f, 0.f}}}, 0.58f};
    case '/': return {{{{0.f, -0.1f}, {0.36f, 1.05f}}}, 0.36f};
    case '-': return {{{{0.04f, 0.45f}, {0.40f, 0.45f}}}, 0.44f};
    case 'm': return {{{{0.f, 0.f}, {0.f, 0.68f}}, then(arc(0.19f, 0.49f, 0.19f, 0.19f, 180.f, 0.f), {0.38f, 0.f}),
                       then(arc(0.57f, 0.49f, 0.19f, 0.19f, 180.f, 0.f), {0.76f, 0.f})}, 0.76f};
    case 'p': return {{{{0.f, -0.3f}, {0.f, 0.68f}}, arc(0.26f, 0.34f, 0.26f, 0.34f, 0.f, 360.f)}, 0.52f};
    case 'h': return {{{{0.f, 0.f}, {0.f, 1.f}}, then(arc(0.25f, 0.43f, 0.25f, 0.25f, 180.f, 0.f), {0.50f, 0.f})}, 0.50f};
    case 'k': return {{{{0.f, 0.f}, {0.f, 1.f}}, {{0.42f, 0.68f}, {0.f, 0.26f}}, {{0.15f, 0.41f}, {0.46f, 0.f}}}, 0.46f};
    case 'W': return {{{{0.f, 1.f}, {0.20f, 0.f}, {0.40f, 0.80f}, {0.60f, 0.f}, {0.80f, 1.f}}}, 0.80f};
    case 'N': return {{{{0.f, 0.f}, {0.f, 1.f}, {0.56f, 0.f}, {0.56f, 1.f}}}, 0.56f};
    case 'R': return {{arc(0.26f, 0.74f, 0.27f, 0.26f, 90.f, -90.f, {{0.f, 0.f}, {0.f, 1.f}}), {{0.26f, 0.48f}, {0.f, 0.48f}}, {{0.26f, 0.48f}, {0.54f, 0.f}}}, 0.54f};
    case 'E': return {{{{0.52f, 0.f}, {0.f, 0.f}, {0.f, 1.f}, {0.52f, 1.f}}, {{0.f, 0.52f}, {0.44f, 0.52f}}}, 0.52f};
    case 'T': return {{{{0.f, 1.f}, {0.60f, 1.f}}, {{0.30f, 1.f}, {0.30f, 0.f}}}, 0.60f};
    case 'S': return {{arc(0.28f, 0.265f, 0.28f, 0.265f, 90.f, -160.f, arc(0.28f, 0.755f, 0.26f, 0.245f, 20.f, 270.f))}, 0.56f};
    case '.': return {{{{0.03f, 0.05f}, {0.05f, 0.05f}}}, 0.08f};
    case '%': return {{arc(0.13f, 0.84f, 0.12f, 0.15f, 0.f, 360.f), arc(0.55f, 0.16f, 0.12f, 0.15f, 0.f, 360.f), {{0.10f, 0.f}, {0.58f, 1.f}}}, 0.68f};
    case 'x': return {{{{0.f, 0.f}, {0.44f, 0.62f}}, {{0.f, 0.62f}, {0.44f, 0.f}}}, 0.44f};
  }
  return {{}, 0.3f};
}

struct Ink {
  std::vector<float>& v;
  V3 at;
  bool red;
  void corner(P p) const {
    // (x to the driver's right is -y)
    const float c[3] = {red ? 0.90f : 0.86f, red ? 0.05f : 0.86f, red ? 0.03f : 0.80f};
    v.insert(v.end(), {at.x + 0.0023f, at.y - p.x, at.z + p.y, -1.f, 0.f, 0.f, c[0], c[1], c[2], 0.f, 0.5f, float(kMatGaugeMark)});
  }
  void stroke(P a, P b, float w) const {
    const float l = std::hypot(b.x - a.x, b.y - a.y);
    if (l < 1e-7f) return;
    const P d{(b.x - a.x) / l * 0.5f * w, (b.y - a.y) / l * 0.5f * w}, n{-d.y, d.x};
    // (each a quarter of its width longer at both ends, to close the joints)
    const P e{a.x - 0.5f * d.x, a.y - 0.5f * d.y}, f{b.x + 0.5f * d.x, b.y + 0.5f * d.y};
    const P q[4] = {{e.x - n.x, e.y - n.y}, {f.x - n.x, f.y - n.y}, {f.x + n.x, f.y + n.y}, {e.x + n.x, e.y + n.y}};
    for (int i : {0, 1, 2, 0, 2, 3}) corner(q[i]);
  }
  void text(const char* s, P mid, float h) const {
    constexpr float gap = 0.20f;
    float w = -gap;
    for (const char* c = s; *c; ++c) w += letter(*c).width + gap;
    float x = mid.x - 0.5f * w * h;
    for (const char* c = s; *c; ++c) {
      const Letter g = letter(*c);
      for (const Line& l : g.lines)
        for (size_t i = 1; i < l.size(); ++i)
          stroke({x + l[i - 1].x * h, mid.y + (l[i - 1].y - 0.5f) * h}, {x + l[i].x * h, mid.y + (l[i].y - 0.5f) * h}, 0.135f * h);
      x += (g.width + gap) * h;
    }
  }
};

}  // namespace

void dialFace(const DialScale& s, float redFrom, const char* unit, V3 at, float r, std::vector<float>& verts) {
  const Ink ink{verts, at, false}, red{verts, at, true};
  auto on = [&](float value, float out) {
    const float a = dialAngle(s, value) * 0.0174533f;
    return P{std::sin(a) * out * r, std::cos(a) * out * r};
  };
  // (figures a seventh of a radius high, or as small as lets the widest stand clear of its neighbours)
  const float widest = std::max(std::fabs(s.hi), std::fabs(s.lo)) >= 100.f ? 2.2f : 1.4f;
  const float apart = 2.f * 0.62f * std::sin(0.5f * 0.0174533f * 250.f * s.step / (s.hi - s.lo)), high = std::min(0.14f, 0.80f * apart / widest);
  const int n = int(std::lround((s.hi - s.lo) / s.minor)), each = std::max(1, int(std::lround(s.step / s.minor)));
  for (int i = 0; i <= n; ++i) {
    const float v = s.lo + float(i) * s.minor;
    const bool big = i % each == 0;
    (v >= redFrom - 1e-3f ? red : ink).stroke(on(v, big ? 0.80f : 0.87f), on(v, 0.95f), (big ? 0.038f : 0.022f) * r);
    if (!big) continue;
    char b[12];
    std::snprintf(b, sizeof b, "%d", int(std::lround(v)));
    ink.text(b, on(v, 0.62f), high * r);
  }
  // the red zone, an arc along the ticks' outer ends
  if (redFrom < s.hi)
    for (int i = 0; i < 12; ++i)
      red.stroke(on(redFrom + (s.hi - redFrom) * float(i) / 12.f, 0.93f), on(redFrom + (s.hi - redFrom) * float(i + 1) / 12.f, 0.93f), 0.04f * r);
  ink.text(unit, {0.f, -0.45f * r}, 0.10f * r);
}

void wheelScreen(int gear, float speed, float rpm, float redline, std::vector<float>& verts, const char* unit) {
  constexpr float W = kScreenHalfWide, H = kScreenHalfHigh;
  // the panel, dark but for what it shows, a rim of the model's own left round it
  const float w = W - 0.0015f, h = H - 0.0015f;
  const P q[4] = {{-w, -h}, {w, -h}, {w, h}, {-w, h}};
  for (int i : {0, 1, 2, 0, 2, 3})
    verts.insert(verts.end(), {kScreenMid.x - 0.0005f, kScreenMid.y - q[i].x, kScreenMid.z + q[i].y, -1.f, 0.f, 0.f, 0.006f, 0.008f, 0.010f, 0.f, 0.25f, float(kMatPlain)});
  const V3 at{kScreenMid.x - 0.0012f - 0.0023f, kScreenMid.y, kScreenMid.z};
  const Ink ink{verts, at, false}, red{verts, at, true};
  const float share = std::clamp(rpm / std::max(1.08f * redline, 1.f), 0.f, 1.f);
  constexpr int kBars = 24;
  for (int i = 0; i < kBars; ++i) {
    const float u = (float(i) + 0.5f) / float(kBars);
    if (u > share) break;
    const float x = (2.f * u - 1.f) * (w - 0.003f);
    (u * 1.08f > 0.94f ? red : ink).stroke({x, 0.0115f}, {x, 0.0150f}, 0.0026f);
  }
  // the seven lamps over the screen (the model's own, lit): those whose turn has not come are covered with their dark lens. They
  // come on from the driver's left between 84 and 99 % of the redline (priors)
  static const float lampY[7] = {0.0540f, 0.0405f, 0.0135f, 0.f, -0.0135f, -0.0405f, -0.0540f};
  static const V3 lens[3] = {{0.004f, 0.035f, 0.006f}, {0.040f, 0.030f, 0.003f}, {0.040f, 0.004f, 0.003f}};
  for (int k = 0; k < kShiftLamps; ++k) {
    if (rpm >= redline * (0.84f + 0.025f * float(k))) continue;
    const V3 c = lens[k < 2 ? 0 : k < 5 ? 1 : 2];
    for (int i : {0, 1, 2, 0, 2, 3}) {
      const float y = i == 0 || i == 3 ? 0.0033f : -0.0033f, z = i < 2 ? -0.0033f : 0.0033f;
      verts.insert(verts.end(), {kScreenMid.x - 0.0005f, lampY[k] + y, 0.0525f + z, -1.f, 0.f, 0.f, 0.5f * c.x, 0.5f * c.y, 0.5f * c.z, 0.f, 0.55f, float(kMatPlain)});
    }
  }
  char b[16];
  std::snprintf(b, sizeof b, "%d", gear);
  ink.text(gear < 0 ? "R" : gear == 0 ? "N" : b, {0.f, -0.0045f}, 0.0200f);
  std::snprintf(b, sizeof b, "%d", int(std::lround(std::clamp(speed, 0.f, 999.f))));
  ink.text(b, {-0.0310f, -0.0010f}, 0.0105f);
  ink.text(unit, {-0.0310f, -0.0128f}, 0.0040f);
  std::snprintf(b, sizeof b, "%.1f", double(std::clamp(rpm / 1000.f, 0.f, 99.f)));
  ink.text(b, {0.0310f, -0.0010f}, 0.0105f);
  ink.text("x1000", {0.0310f, -0.0128f}, 0.0040f);
}

namespace {
constexpr V3 kMapAt{0.5672f, 0.075f, 0.965f}, kChargeAt{0.5672f, -0.120f, 0.965f};  // (Ink stands 2.3 mm behind its `at`)
constexpr float kMapWide = 0.172f, kMapHigh = 0.084f;
}

V3 CircuitMap::on(V3 p) const {
  const float dx = (p.x - mid.x) * scale, dy = (p.y - mid.y) * scale;
  return {kMapAt.x + 0.0023f, kMapAt.y - (turned ? -dy : dx), kMapAt.z + (turned ? dx : dy)};
}

CircuitMap circuitMap(const std::vector<V3>& places, bool closed, std::vector<float>& verts) {
  CircuitMap m;
  if (places.size() < 2) return m;
  V3 lo = places[0], hi = places[0];
  for (const V3& p : places) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), 0}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), 0}; }
  const float w = std::max(hi.x - lo.x, 1.f), h = std::max(hi.y - lo.y, 1.f);
  const float asIs = std::min(kMapWide / w, kMapHigh / h), over = std::min(kMapWide / h, kMapHigh / w);
  m.turned = over > asIs;
  m.scale = std::max(asIs, over);
  m.mid = (lo + hi) * 0.5f;
  // (dark glass over the slots the model's own lines stood in, which let the dash behind show)
  for (const auto& [y, z] : {std::pair<float, float>{0.180f, 0.912f}, {-0.205f, 0.912f}, {-0.205f, 1.018f}, {0.180f, 0.912f}, {-0.205f, 1.018f}, {0.180f, 1.018f}})
    verts.insert(verts.end(), {0.5702f, y, z, -1.f, 0.f, 0.f, 0.005f, 0.005f, 0.006f, 0.f, 0.20f, float(kMatPlain)});
  const Ink ink{verts, kMapAt, false};
  const auto flat = [&](V3 p) { const V3 q = m.on(p); return P{kMapAt.y - q.y, q.z - kMapAt.z}; };
  for (size_t i = 1; i < places.size() + (closed ? 1 : 0); ++i) ink.stroke(flat(places[i - 1]), flat(places[i % places.size()]), 0.0020f);
  // the line it starts from
  const P a = flat(places[0]), b = flat(places[1]);
  const float l = std::max(std::hypot(b.x - a.x, b.y - a.y), 1e-6f), nx = -(b.y - a.y) / l * 0.0045f, ny = (b.x - a.x) / l * 0.0045f;
  ink.stroke({a.x - nx, a.y - ny}, {a.x + nx, a.y + ny}, 0.0016f);
  return m;
}

void circuitDot(std::vector<float>& verts) {
  const Ink red{verts, {-0.0023f - 0.0004f, 0.f, 0.f}, true};
  for (int i = 0; i < 12; ++i) {
    const float a = 0.5235988f * float(i), b = a + 0.5235988f;
    for (P p : {P{0.f, 0.f}, P{0.0034f * std::cos(a), 0.0034f * std::sin(a)}, P{0.0034f * std::cos(b), 0.0034f * std::sin(b)}}) red.corner(p);
  }
}

void batteryFace(float charge, std::vector<float>& verts) {
  charge = std::clamp(charge, 0.f, 1.f);
  const Ink ink{verts, kChargeAt, false}, red{verts, kChargeAt, true};
  constexpr float w = 0.034f, lo = -0.030f, hi = 0.000f, t = 0.0018f;
  for (const auto& [a, b] : {std::pair<P, P>{{-w, lo}, {w, lo}}, {{w, lo}, {w, hi}}, {{w, hi}, {-w, hi}}, {{-w, hi}, {-w, lo}}}) ink.stroke(a, b, t);
  ink.stroke({w + 0.003f, lo + 0.010f}, {w + 0.003f, hi - 0.010f}, 0.004f);
  const float in = 0.003f, full = 2.f * (w - in);
  if (charge > 0.005f) {  // (red below a fifth, where it starts to give less: Battery.h)
    const float y = 0.5f * (lo + hi), high = hi - lo - 2.f * in, x1 = -w + in + full * charge;
    const P q[4] = {{-w + in, y - 0.5f * high}, {x1, y - 0.5f * high}, {x1, y + 0.5f * high}, {-w + in, y + 0.5f * high}};
    for (int i : {0, 1, 2, 0, 2, 3}) (charge < 0.2f ? red : ink).corner(q[i]);
  }
  char b[12];
  std::snprintf(b, sizeof b, "%d%%", int(std::lround(100.f * charge)));
  ink.text(b, {0.f, 0.022f}, 0.021f);
}

void clearScreen(CarPart& m) {
  std::vector<float> kept;
  for (size_t t = 0; t + 36 <= m.verts.size(); t += 36) {
    bool on = true;
    for (size_t i = t; i < t + 36; i += 12)
      on = on && int(std::lround(m.verts[i + 11])) == int(kMatGaugeMark) && std::fabs(m.verts[i] - 0.571f) < 0.008f && m.verts[i + 1] > -0.215f && m.verts[i + 1] < 0.20f && m.verts[i + 2] > 0.90f && m.verts[i + 2] < 1.03f;
    if (!on) kept.insert(kept.end(), m.verts.begin() + long(t), m.verts.begin() + long(t + 36));
  }
  m.verts.swap(kept);
}

void clearDials(CarPart& m, const V3 at[2], const float radius[2]) {
  std::vector<float> kept;
  for (size_t t = 0; t + 36 <= m.verts.size(); t += 36) {
    bool on = false;
    for (int k = 0; k < 2; ++k) {
      bool all = true;
      for (size_t i = t; i < t + 36; i += 12)
        all = all && std::fabs(m.verts[i] - at[k].x) < 0.012f && std::hypot(m.verts[i + 1] - at[k].y, m.verts[i + 2] - at[k].z) < radius[k];
      on = on || all;
    }
    if (!on) kept.insert(kept.end(), m.verts.begin() + long(t), m.verts.begin() + long(t + 36));
  }
  m.verts.swap(kept);
}

std::vector<LetterStroke> letterStrokes(const std::string& s) {
  std::vector<LetterStroke> out;
  constexpr float gap = 0.24f;
  float w = -gap;
  for (char c : s) w += letter(c).width + gap;
  float x = -0.5f * w;
  for (char c : s) {
    const Letter l = letter(c);
    for (const Line& line : l.lines)
      for (size_t i = 0; i + 1 < line.size(); ++i) out.push_back({x + line[i].x, line[i].y - 0.5f, x + line[i + 1].x, line[i + 1].y - 0.5f});
    x += l.width + gap;
  }
  return out;
}

}  // namespace race
