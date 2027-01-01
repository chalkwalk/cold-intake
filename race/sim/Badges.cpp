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
    for (const auto& [name, p] : parts) {
      if (name == "number_board") continue;  // (only there in race paint)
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
  }
  const Tri* hit(float y, float z) const {
    const int k = int((y - kY) / kCell), j = int((z - kZ) / kCell);
    if (y < kY || z < kZ || k >= kW || j >= kH) return nullptr;
    const int t = at[size_t(j * kW + k)];
    return t < 0 ? nullptr : &tris[size_t(t)];
  }
  float x(const Tri& t, float y, float z) const { return t.a.x - (t.n.y * (y - t.a.y) + t.n.z * (z - t.a.z)) / t.n.x; }
  // one painted panel, without a step or a sharp bend, all over a place this wide and high?
  bool clear(float y, float z, float wide, float high, float least) const {
    const Tri* mid = hit(y, z);
    const float bend = least < 0.2f ? 0.75f : 0.93f;  // (a single-seater's nose is narrow and round)
    if (!mid || !mid->paint || mid->n.x * facing < least) return false;
    for (float b = -0.5f * high; b <= 0.5f * high + 1e-4f; b += kCell)
      for (float a = -0.5f * wide; a <= 0.5f * wide + 1e-4f; a += kCell) {
        const Tri* t = hit(y + a, z + b);
        if (!t || !t->paint || t->part != mid->part || dot(t->n, mid->n) < bend) return false;
        const Tri* next = hit(y + a + kCell, z + b);
        if (next && std::fabs(x(*next, y + a, z + b) - x(*t, y + a, z + b)) * std::fabs(t->n.x) > 0.003f) return false;
      }
    if (facing > 0.f) return true;
    // nor, at the tail, anything beside it that stands so far out (a spare wheel) that it hides it from 30 degrees to the side
    const float here = x(*mid, y, z) * facing;
    for (float b = -0.5f * high; b <= 0.5f * high + 1e-4f; b += 2.f * kCell)
      for (float a = 0.5f * wide; a < 0.5f * wide + 0.25f; a += 2.f * kCell)
        for (float side : {-1.f, 1.f}) {
          const Tri* t = hit(y + side * a, z + b);
          if (t && x(*t, y + side * a, z + b) * facing - here > 0.02f + (a - 0.5f * wide) * 1.7f) return false;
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
bool place(const Face& f, const Shapes& s, float reachY, float reachZ, float least, float& y, float& z, float& flat, float& wide, float& high) {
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
      if (!f.clear(y0 + dy, z0 + dz, wide + 0.02f, high * lean + 0.015f, least)) continue;
      best = cost; y = y0 + dy; z = z0 + dz; flat = lean;
    }
  return best < 1e8f;
}

// a border this wide round each shape: a strip along every edge
Shapes border(const Shapes& s, float e) {
  Shapes out;
  for (const auto& p : s)
    for (size_t i = 0; i < p.size(); ++i) {
      const Flat a = p[i], b = p[(i + 1) % p.size()];
      const float l = std::max(std::hypot(b.x - a.x, b.y - a.y), 1e-6f), ux = (b.x - a.x) / l * e, uy = (b.y - a.y) / l * e;
      out.push_back({{a.x - ux + uy, a.y - uy - ux}, {b.x + ux + uy, b.y + uy - ux}, {b.x + ux, b.y + uy}, {a.x - ux, a.y - uy}});
    }
  return out;
}

struct Finish { float off, colour, metallic, rough; };  // (off: how far it stands out, m)

void lay(std::map<std::string, CarPart>& parts, const Face& f, const Shapes& s, float y, float z, float lean, const Finish& finish) {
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
    const V3 at = V3{f.x(t, py, pz), py, pz} + t.n * finish.off;
    out.insert(out.end(), {at.x, at.y, at.z, t.n.x, t.n.y, t.n.z, finish.colour, finish.colour, finish.colour, finish.metallic, finish.rough, float(kMatPlain)});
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
  const auto want = [&](const Face& f, Shapes s, float y, float z, float ry, float rz, bool letters, float least) {
    float lean = 1.f, wide = 0.f, high = 0.f;
    if (s.empty() || !place(f, s, ry, rz, least, y, z, lean, wide, high)) return false;
    puts.push_back({&f, std::move(s), y, z, lean, wide, high, letters});
    return true;
  };
  // the mark in the middle, over the number plate (sizes and places: priors, by the usual ones)
  // (stripes or a grille there, or no room over the plate: to one side)
  const auto mark = [&](const Face& f, float level, float least) {
    for (float size : {0.085f, 0.065f, 0.05f}) if (want(f, markShapes(make, size), 0.f, level, 0.f, 0.46f, false, least)) {
      if (f.facing > 0.f || puts.back().z > level - 0.12f) return true;
      puts.pop_back();  // (below the plate, among the exhausts)
      break;
    }
    for (float size : {0.085f, 0.065f, 0.05f}) if (want(f, markShapes(make, size), 0.42f, level, 0.26f, 0.36f, false, least)) return true;
    return false;
  };
  // (a bonnet's edge will do, or the top of a single-seater's nose; a tail's is read from behind)
  const float nose = plateTop("plate_front", 0.45f) + 0.10f;
  if (!mark(ahead, nose, 0.30f)) mark(ahead, nose, 0.15f);
  float level = plateTop("plate_rear", 0.65f) + 0.10f;
  if (mark(behind, level, 0.70f)) level = puts.back().z;
  // and the model's name to its right, read from behind
  for (float high : {0.042f, 0.034f, 0.026f}) if (want(behind, letterShapes(model, high), -0.42f, level, 0.24f, 0.22f, true, 0.70f)) break;
  for (const Put& p : puts) {
    const Face::Tri& t = *p.f->hit(p.y, p.z);
    done.push_back({*t.part, p.f->x(t, p.y, p.z), p.y, p.z, p.wide, p.high, p.letters});
  }
  // satin silver, with a black edge: bare chrome was as dark as the road it mirrored, and was lost on dark paint (the figures: priors)
  for (const Put& p : puts) {
    const Finish silver{0.f, 0.78f, 0.25f, 0.38f}, black{0.f, 0.015f, 0.f, 0.5f};
    const bool pale = p.f->hit(p.y, p.z)->part->rfind("livery_white", 0) == 0;  // (silver is lost on white: the other way round)
    Finish under = pale ? silver : black, over = pale ? black : silver;
    under.off = 0.0022f; over.off = 0.0042f;
    lay(parts, *p.f, border(p.s, p.letters ? 0.0022f : 0.0028f), p.y, p.z, p.lean, under);
    lay(parts, *p.f, p.s, p.y, p.z, p.lean, over);
  }
  return done;
}

}  // namespace race
