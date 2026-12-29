#include "Countryside.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
constexpr float kField = 210.f;

uint32_t mixed(uint32_t a, uint32_t b) {
  uint32_t h = a * 374761393u + b * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
float unit(uint32_t a, uint32_t b) { return float(mixed(a, b) & 0xffffffu) / 16777216.f; }
}  // namespace

// each field is what lies nearest one of a grid of scattered points: straight sides, no two alike
Field fieldAt(float x, float y) {
  const int cx = int(std::floor(x / kField)), cy = int(std::floor(y / kField));
  struct Site { float x, y, d; uint32_t id; } best{0, 0, 1e18f, 0}, all[25];
  int n = 0;
  for (int j = cy - 2; j <= cy + 2; ++j)
    for (int i = cx - 2; i <= cx + 2; ++i) {
      const uint32_t id = mixed(uint32_t(i) + 5003u, uint32_t(j) + 9001u);
      Site s{(float(i) + 0.15f + 0.7f * unit(id, 1)) * kField, (float(j) + 0.15f + 0.7f * unit(id, 2)) * kField, 0, id};
      s.d = (s.x - x) * (s.x - x) + (s.y - y) * (s.y - y);
      if (s.d < best.d) best = s;
      all[n++] = s;
    }
  float edge = 1e9f;
  uint32_t other = 0;
  for (const Site& s : all) {
    if (s.id == best.id) continue;
    const float e = 0.5f * (s.d - best.d) / std::max(std::hypot(s.x - best.x, s.y - best.y), 1.f);
    if (e < edge) { edge = e; other = s.id; }
  }
  const float k = unit(best.id, 3);
  const Crop crop = k < 0.45f ? Crop::Wood : k < 0.75f ? Crop::Pasture : k < 0.86f ? Crop::Hay : k < 0.96f ? Crop::Barley : Crop::Plough;
  return {crop, edge, unit(best.id ^ other, 4) < 0.8f, best.id};
}

bool firWood(const Field& f) { return f.crop == Crop::Wood && unit(f.id, 7) < 0.3f; }

V3 cropTint(const Field& f) {
  const float v = 0.88f + 0.24f * unit(f.id, 5);
  switch (f.crop) {
    case Crop::Hay: return V3{1.75f, 1.45f, 1.45f} * v;
    case Crop::Barley: return V3{3.1f, 2.05f, 2.4f} * v;
    case Crop::Plough: return V3{1.75f, 1.02f, 1.75f} * v;
    case Crop::Wood: return V3{0.62f, 0.52f, 0.70f} * v;
    default: return V3{0.95f + 0.25f * unit(f.id, 6), 1.f, 0.95f} * v;
  }
}

std::vector<CountryPlant> countryPlants(const Track& t, const Terrain& g) {
  std::vector<CountryPlant> out;
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  std::vector<V3> loop;
  for (float s = 0; s < t.length(); s += 25.f) {
    const V3 q = t.centre(s);
    loop.push_back(q);
    x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x); y1 = std::max(y1, q.y);
  }
  auto away = [&](float x, float y) {
    float d = 1e18f;
    for (const V3& q : loop) d = std::min(d, (q.x - x) * (q.x - x) + (q.y - y) * (q.y - y));
    return std::sqrt(d);
  };
  // a wood's outer rows stand close and leafy to the ground, its middle shows only its crowns
  constexpr float kStep = 9.f;
  uint32_t n = 0;
  for (float y = y0 - kCountryTo; y < y1 + kCountryTo; y += kStep)
    for (float x = x0 - kCountryTo; x < x1 + kCountryTo; x += kStep) {
      ++n;
      const float px = x + (unit(n, 11) - 0.5f) * kStep, py = y + (unit(n, 12) - 0.5f) * kStep, r = unit(n, 13);
      if (px < g.x0() + 5.f || py < g.y0() + 5.f || px > g.x0() + g.nx() * g.cell() - 5.f || py > g.y0() + g.ny() * g.cell() - 5.f) continue;
      const Field f = fieldAt(px, py);
      const bool wood = f.crop == Crop::Wood, hedge = !wood && f.hedged && f.edge < 0.5f * kStep;
      if (!wood && !hedge) continue;
      if (wood && r > (f.edge < 14.f ? 0.75f : 0.20f)) continue;
      const float d = away(px, py);
      if (d < kCountryFrom || d > kCountryTo || (hedge && d > 800.f && r > 0.18f)) continue;
      CountryPlant p{};
      p.p = {px, py, g.drawn(px, py)};
      p.yaw = 6.2831853f * unit(n, 14);
      p.v = 0.80f + 0.30f * unit(n, 15);
      p.tall = 0.88f + 0.3f * unit(n, 16);
      if (wood) {
        const bool firs = firWood(f);
        p.kind = f.edge < 5.f && r < 0.35f ? CountryPlant::Shrub : (unit(n, 17) < (firs ? 0.9f : 0.08f)) ? CountryPlant::Fir : CountryPlant::Broad;
        p.scale = p.kind == CountryPlant::Shrub ? 1.5f : 0.95f + 0.45f * unit(n, 18);
      } else {
        // (now and then an oak left standing in the hedge)
        p.kind = r < 0.12f ? CountryPlant::Broad : CountryPlant::Shrub;
        p.scale = p.kind == CountryPlant::Broad ? 0.75f + 0.35f * unit(n, 18) : 1.3f + 0.5f * unit(n, 18);
      }
      out.push_back(p);
    }
  return out;
}

}  // namespace race
