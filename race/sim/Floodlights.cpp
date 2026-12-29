#include "Floodlights.h"
#include <algorithm>
#include <cmath>

namespace race {

float FloodMap::at(float x, float y) const {
  if (nx < 2 || ny < 2) return 0.f;
  const float fx = (x - x0) / cell, fy = (y - y0) / cell;
  if (fx < 0 || fy < 0 || fx > nx - 1 || fy > ny - 1) return 0.f;
  const int i = std::min(int(fx), nx - 2), j = std::min(int(fy), ny - 2);
  const float u = fx - i, v = fy - j;
  auto L = [&](int a, int b) { return lux[size_t(b) * nx + a]; };
  return (L(i, j) * (1 - u) + L(i + 1, j) * u) * (1 - v) + (L(i, j + 1) * (1 - u) + L(i + 1, j + 1) * u) * v;
}

std::vector<FloodLamp> floodLamps(const Track& t, const std::vector<SceneryInstance>& scenery) {
  std::vector<FloodLamp> out;
  for (const SceneryInstance& in : scenery) {
    if (in.part != "light_pole") continue;
    // the head 18 m up, its lamps 0.5 m toward the track (local +y)
    const V3 y{-std::sin(in.yaw), std::cos(in.yaw), 0};
    const V3 lamp = in.pos + y * 0.5f + V3{0, 0, 18.f};
    // aimed at the centre line opposite
    const TrackHit q = t.query(in.pos.x, in.pos.y);
    const V3 target = V3{in.pos.x, in.pos.y, q.height} + q.inward * std::fabs(q.lateral);
    out.push_back({lamp, norm(target - lamp)});
  }
  return out;
}

float floodIlluminance(const FloodLamp& L, float k, V3 p) {
  const V3 d = L.pos - p;
  const float r2 = dot(d, d), r = std::sqrt(r2);
  const float c = -dot(d, L.aim) / r;
  if (c <= 0.f) return 0.f;
  const float th = std::acos(std::min(c, 1.f)) * 57.2958f;
  return k * std::exp(-(th / 40.f) * (th / 40.f)) / r2;
}

KeyLights keyLightsAt(const std::vector<FloodLamp>& lamps, float k, V3 p) {
  KeyLights out;
  std::vector<std::pair<float, int>> e;
  for (size_t i = 0; i < lamps.size(); ++i) {
    const V3 d = lamps[i].pos - p;
    if (d.x * d.x + d.y * d.y > 250.f * 250.f) continue;
    const float lx = floodIlluminance(lamps[i], k, p);
    if (lx > 0.f) e.push_back({lx, int(i)});
  }
  const size_t top = std::min<size_t>(5, e.size());
  std::partial_sort(e.begin(), e.begin() + top, e.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  out.n = int(std::min<size_t>(4, e.size()));
  const float cut = e.size() > 4 ? e[4].first : 0.f, third = e.size() > 2 ? e[2].first : 0.f;
  for (int j = 0; j < out.n; ++j) {
    out.lamp[j] = e[size_t(j)].second;
    out.lux[j] = e[size_t(j)].first;
    out.weight[j] = cut > 0.f ? std::clamp((out.lux[j] / cut - 1.f) / 0.5f, 0.f, 1.f) : 1.f;
    if (j < 2) out.shadow[j] = third > 0.f ? std::clamp((out.lux[j] / third - 1.f) / 0.6f, 0.f, 1.f) : 1.f;
  }
  return out;
}

FloodMap bakeFloodlights(const Track& t, const Terrain& g, const std::vector<FloodLamp>& lamps, float meanTarmacLux) {
  FloodMap m;
  if (lamps.empty()) return m;
  float xmin = 1e9f, ymin = 1e9f, xmax = -1e9f, ymax = -1e9f;
  for (float s = 0; s < t.length(); s += 5.f) {
    const V3 c = t.centre(s);
    xmin = std::min(xmin, c.x); xmax = std::max(xmax, c.x);
    ymin = std::min(ymin, c.y); ymax = std::max(ymax, c.y);
  }
  const float pad = 60.f;
  xmin -= pad; ymin -= pad; xmax += pad; ymax += pad;
  m.cell = std::max(2.f, std::max(xmax - xmin, ymax - ymin) / 1024.f);
  m.x0 = xmin; m.y0 = ymin;
  m.nx = int((xmax - xmin) / m.cell) + 1;
  m.ny = int((ymax - ymin) / m.cell) + 1;
  m.lux.assign(size_t(m.nx) * m.ny, 0.f);
  std::vector<float> h(m.lux.size());
  for (int j = 0; j < m.ny; ++j)
    for (int i = 0; i < m.nx; ++i) h[size_t(j) * m.nx + i] = g.height(m.x0 + i * m.cell, m.y0 + j * m.cell);
  // each lamp head: a floodlight beam ~40 degrees across its axis (a broad
  // sports floodlight's spread; a prior), in relative candela for now
  const float reach = 110.f;
  for (const FloodLamp& L : lamps) {
    const int i0 = std::max(0, int((L.pos.x - reach - m.x0) / m.cell)), i1 = std::min(m.nx - 1, int((L.pos.x + reach - m.x0) / m.cell));
    const int j0 = std::max(0, int((L.pos.y - reach - m.y0) / m.cell)), j1 = std::min(m.ny - 1, int((L.pos.y + reach - m.y0) / m.cell));
    for (int j = j0; j <= j1; ++j)
      for (int i = i0; i <= i1; ++i) {
        const V3 p{m.x0 + i * m.cell, m.y0 + j * m.cell, h[size_t(j) * m.nx + i]};
        const V3 d = L.pos - p;  // toward the lamp
        const float r2 = dot(d, d), r = std::sqrt(r2);
        if (r > reach || d.z <= 0.f) continue;
        const float c = -dot(d, L.aim) / r;  // the angle off the beam's axis
        if (c <= 0.f) continue;
        const float th = std::acos(std::min(c, 1.f)) * 57.2958f;
        const float I = std::exp(-(th / 40.f) * (th / 40.f));
        m.lux[size_t(j) * m.nx + i] += I * (d.z / r) / r2;
      }
  }
  // scale to the mean on the tarmac
  double sum = 0;
  int n = 0;
  for (float s = 0; s < t.length(); s += 2.f) {
    const V3 c = t.centre(s);
    for (float lat : {-4.f, 0.f, 4.f}) {
      const float hd = t.heading(s);
      const float x = c.x - std::sin(hd) * lat, y = c.y + std::cos(hd) * lat;
      sum += m.at(x, y);
      ++n;
    }
  }
  const float k = sum > 0 ? meanTarmacLux / float(sum / n) : 0.f;
  for (float& v : m.lux) v *= k;
  m.k = k;
  return m;
}

}  // namespace race
