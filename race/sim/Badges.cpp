#include "Badges.h"
#include "BrandMark.h"
#include "DialFace.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace race {
namespace {

// a car seen from straight ahead (facing 1) or behind (-1): of each 5 mm square, the nearest triangle
struct Face {
  static constexpr float kCell = 0.005f, kY = -1.1f, kZ = 0.2f;
  static constexpr int kW = 440, kH = 260;
  struct Tri { V3 a, n; const std::string* part; bool paint; };
  std::vector<Tri> tris;
  std::vector<int> at;
  std::vector<float> depth;
  float facing;

  Face(const std::map<std::string, CarPart>& parts, float f) : at(size_t(kW * kH), -1), depth(size_t(kW * kH), -1e9f), facing(f) {
    for (const auto& [name, p] : parts)
      for (size_t i = 0; i + 36 <= p.verts.size(); i += 36) {
        const float* v = &p.verts[i];
        const V3 a{v[0], v[1], v[2]}, b{v[12], v[13], v[14]}, c{v[24], v[25], v[26]};
        if (std::max({a.x * f, b.x * f, c.x * f}) < 0.8f) continue;  // (nothing of the car's middle)
        const V3 n = cross(b - a, c - a);
        const float area = n.x;  // (twice the triangle's, seen from here)
        if (std::fabs(area) < 1e-10f) continue;
        const int id = int(tris.size());
        tris.push_back({a, norm(n) * (area * f > 0.f ? 1.f : -1.f), &name, int(v[11] + 0.5f) == kMatPaint});
        const int y0 = std::max(int((std::min({a.y, b.y, c.y}) - kY) / kCell), 0), y1 = std::min(int((std::max({a.y, b.y, c.y}) - kY) / kCell), kW - 1);
        const int z0 = std::max(int((std::min({a.z, b.z, c.z}) - kZ) / kCell), 0), z1 = std::min(int((std::max({a.z, b.z, c.z}) - kZ) / kCell), kH - 1);
        for (int j = z0; j <= z1; ++j)
          for (int k = y0; k <= y1; ++k) {
            const float y = kY + (float(k) + 0.5f) * kCell, z = kZ + (float(j) + 0.5f) * kCell;
            const float u = ((y - a.y) * (c.z - a.z) - (z - a.z) * (c.y - a.y)) / area, w = ((b.y - a.y) * (z - a.z) - (b.z - a.z) * (y - a.y)) / area;
            if (u < 0.f || w < 0.f || u + w > 1.f) continue;
            const float d = (a.x + u * (b.x - a.x) + w * (c.x - a.x)) * f;
            const size_t s = size_t(j * kW + k);
            if (d > depth[s]) { depth[s] = d; at[s] = id; }
          }
      }
  }
  const Tri* hit(float y, float z) const {
    const int k = int((y - kY) / kCell), j = int((z - kZ) / kCell);
    if (y < kY || z < kZ || k >= kW || j >= kH) return nullptr;
    const int t = at[size_t(j * kW + k)];
    return t < 0 ? nullptr : &tris[size_t(t)];
  }
  float x(const Tri& t, float y, float z) const { return t.a.x - (t.n.y * (y - t.a.y) + t.n.z * (z - t.a.z)) / t.n.x; }
  // one painted panel, without a step or a sharp bend, all over a place this wide and high?
  bool clear(float y, float z, float wide, float high) const {
    const Tri* mid = hit(y, z);
    if (!mid || !mid->paint || mid->n.x * facing < (facing > 0.f ? 0.30f : 0.70f)) return false;  // (a bonnet's edge will do; a tail's is read from behind)
    for (float b = -0.5f * high; b <= 0.5f * high + 1e-4f; b += kCell)
      for (float a = -0.5f * wide; a <= 0.5f * wide + 1e-4f; a += kCell) {
        const Tri* t = hit(y + a, z + b);
        if (!t || !t->paint || t->part != mid->part || dot(t->n, mid->n) < 0.93f) return false;
        const Tri* next = hit(y + a + kCell, z + b);
        if (next && std::fabs(x(*next, y + a, z + b) - x(*t, y + a, z + b)) > 0.003f) return false;
      }
    return true;
  }
};

struct Flat { float x, y; };  // on a badge, from its middle (m): across as it is read, and up
using Shapes = std::vector<std::vector<Flat>>;

Shapes markShapes(const std::string& make, float size) {
  Shapes out;
  const BrandMark* m = brandMark(make);
  if (!m) return out;
  const char* c = m->shapes;
  out.emplace_back();
  while (*c) {
    char* end;
    const float x = std::strtof(c, &end), y = std::strtof(end + 1, &end);
    out.back().push_back({0.5f * size * x, 0.5f * size * y});
    c = end;
    if (*c == ';') { out.emplace_back(); ++c; }
    while (*c == ' ') ++c;
  }
  return out;
}

Shapes letterShapes(const std::string& text, float high) {
  Shapes out;
  const float half = 0.085f * high;
  for (const LetterStroke& s : letterStrokes(text)) {
    const float ax = s.ax * high, ay = s.ay * high, bx = s.bx * high, by = s.by * high, l = std::max(std::hypot(bx - ax, by - ay), 1e-6f);
    const float ux = (bx - ax) / l * half, uy = (by - ay) / l * half, k = 0.5f;  // (each a little longer at both ends, to close the joints)
    out.push_back({{ax - k * ux + uy, ay - k * uy - ux}, {bx + k * ux + uy, by + k * uy - ux}, {bx + k * ux - uy, by + k * uy + ux}, {ax - k * ux - uy, ay - k * uy + ux}});
  }
  return out;
}

// where such a badge can stand, nearest to (y, z); false: nowhere within reach
bool place(const Face& f, const Shapes& s, float reachY, float reachZ, float& y, float& z, float& flat, float& wide, float& high) {
  wide = high = 0.f;
  for (const auto& p : s) for (const Flat& q : p) { wide = std::max(wide, 2.f * std::fabs(q.x)); high = std::max(high, 2.f * std::fabs(q.y)); }
  const float y0 = y, z0 = z;
  float best = 1e9f;
  for (float dz = -reachZ; dz <= reachZ + 1e-4f; dz += 0.01f)
    for (float dy = -reachY; dy <= reachY + 1e-4f; dy += 0.02f) {
      const Face::Tri* t = f.hit(y0 + dy, z0 + dz);
      if (!t) continue;
      const float cost = std::fabs(dy) + std::fabs(dz) + (f.facing < 0.f && t->part->rfind("bumper", 0) == 0 ? 0.25f : 0.f);  // (sooner on a boot)
      if (cost >= best) continue;
      const float lean = std::sqrt(std::max(1.f - t->n.z * t->n.z, 0.01f));  // (on a leaning panel its height covers less from here)
      if (!f.clear(y0 + dy, z0 + dz, wide + 0.02f, high * lean + 0.015f)) continue;
      best = cost; y = y0 + dy; z = z0 + dz; flat = lean;
    }
  return best < 1e8f;
}

void lay(std::map<std::string, CarPart>& parts, const Face& f, const Shapes& s, float y, float z, float lean) {
  constexpr float kOff = 0.0025f;  // (as thick as such badges are; less flickers at a distance)
  std::vector<float>& out = parts[*f.hit(y, z)->part].verts;
  std::vector<float> flat;
  for (const auto& p : s)
    for (size_t i = 1; i + 1 < p.size(); ++i)
      for (size_t k : {size_t(0), i, i + 1}) flat.insert(flat.end(), {p[k].x, p[k].y, 0.f});
  splitLongEdges(flat, 0.012f, 3);  // (a long flat piece would dip under a rounded panel)
  for (size_t i = 0; i + 3 <= flat.size(); i += 3) {
    // (read from ahead of the car, its left, +y, is on the right)
    const float py = y + f.facing * flat[i], pz = z + lean * flat[i + 1];
    const Face::Tri& t = *f.hit(py, pz);
    const V3 at = V3{f.x(t, py, pz), py, pz} + t.n * kOff;
    // (chrome: its reflectance a little under polished chromium's 0.55 to 0.7, weathered; a prior)
    out.insert(out.end(), {at.x, at.y, at.z, t.n.x, t.n.y, t.n.z, 0.60f, 0.61f, 0.62f, 1.f, 0.16f, float(kMatPlain)});
  }
}

}  // namespace

std::vector<Badge> addBadges(std::map<std::string, CarPart>& parts, const std::string& make, const std::string& model) {
  std::vector<Badge> done;
  struct Put { const Face* f; Shapes s; float y, z, lean, wide, high; bool letters; };
  std::vector<Put> puts;
  const Face ahead(parts, 1.f), behind(parts, -1.f);
  const auto plateTop = [&](const char* name, float otherwise) {
    const auto p = parts.find(name);
    return p == parts.end() ? otherwise : p->second.maxZ;
  };
  const auto want = [&](const Face& f, Shapes s, float y, float z, float ry, float rz, bool letters) {
    float lean = 1.f, wide = 0.f, high = 0.f;
    if (s.empty() || !place(f, s, ry, rz, y, z, lean, wide, high)) return false;
    puts.push_back({&f, std::move(s), y, z, lean, wide, high, letters});
    return true;
  };
  // the mark in the middle, over the number plate (sizes and places: priors, by the usual ones)
  // (stripes or a grille there, or no room over the plate: to one side)
  const auto mark = [&](const Face& f, float level) {
    for (float size : {0.085f, 0.065f, 0.05f}) if (want(f, markShapes(make, size), 0.f, level, 0.f, 0.36f, false)) {
      if (f.facing > 0.f || puts.back().z > level - 0.12f) return true;
      puts.pop_back();  // (below the plate, among the exhausts)
      break;
    }
    for (float size : {0.085f, 0.065f, 0.05f}) if (want(f, markShapes(make, size), 0.42f, level, 0.26f, 0.36f, false)) return true;
    return false;
  };
  mark(ahead, plateTop("plate_front", 0.60f) + 0.10f);
  float level = plateTop("plate_rear", 0.65f) + 0.10f;
  if (mark(behind, level)) level = puts.back().z;
  // and the model's name to its right, read from behind
  for (float high : {0.042f, 0.034f, 0.026f}) if (want(behind, letterShapes(model, high), -0.42f, level, 0.24f, 0.22f, true)) break;
  for (const Put& p : puts) {
    const Face::Tri& t = *p.f->hit(p.y, p.z);
    done.push_back({*t.part, p.f->x(t, p.y, p.z), p.y, p.z, p.wide, p.high, p.letters});
  }
  for (const Put& p : puts) lay(parts, *p.f, p.s, p.y, p.z, p.lean);
  return done;
}

}  // namespace race
