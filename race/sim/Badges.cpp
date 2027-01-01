#include "Badges.h"
#include "BrandMark.h"
#include "DialFace.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace race {
namespace {

// a car seen from straight ahead (facing 1) or behind (-1): of each 5 mm square, the nearest triangle
struct Face {
  static constexpr float kCell = 0.005f, kY = -1.1f, kZ = 0.2f;
  static constexpr int kW = 440, kH = 260;
  struct Tri { V3 a, n; const std::string* part; bool paint; std::array<float, 5> look; };  // (look: colour, metalness, roughness)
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
        tris.push_back({a, norm(n) * (area * f > 0.f ? 1.f : -1.f), &name, int(v[11] + 0.5f) == kMatPaint, {v[6], v[7], v[8], v[9], v[10]}});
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

// how deep inside the shapes' outline a place is (m; outside: below 0), the lines where two of them meet left out
class Depth {
 public:
  explicit Depth(const Shapes& s) : shapes(s) {
    constexpr float kStep = 0.001f;
    for (size_t k = 0; k < s.size(); ++k)
      for (size_t i = 0; i < s[k].size(); ++i) {
        const Flat a = s[k][i], b = s[k][(i + 1) % s[k].size()];
        const float l = std::hypot(b.x - a.x, b.y - a.y);
        if (l < 1e-6f) continue;
        const int n = std::max(int(std::ceil(l / kStep)), 1);
        for (int q = 0; q < n; ++q) {
          const float u = float(q) / float(n), w = float(q + 1) / float(n), m = 0.5f * (u + w);
          // (just outside this edge, is it in another shape?)
          const Flat out{a.x + m * (b.x - a.x) + 0.0001f * (b.y - a.y) / l, a.y + m * (b.y - a.y) - 0.0001f * (b.x - a.x) / l};
          if (!inside(out, k)) edge.push_back({{a.x + u * (b.x - a.x), a.y + u * (b.y - a.y)}, {a.x + w * (b.x - a.x), a.y + w * (b.y - a.y)}});
        }
      }
  }
  float operator()(Flat p) const {
    float best = 1e9f;
    for (const auto& [a, b] : edge) {
      const float dx = b.x - a.x, dy = b.y - a.y, t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
      const float ex = a.x + t * dx - p.x, ey = a.y + t * dy - p.y;
      best = std::min(best, ex * ex + ey * ey);
    }
    return inside(p, shapes.size()) ? std::sqrt(best) : -std::sqrt(best);
  }

 private:
  bool inside(Flat p, size_t but) const {
    for (size_t k = 0; k < shapes.size(); ++k) {
      if (k == but) continue;
      bool in = true;
      for (size_t i = 0; i < shapes[k].size() && in; ++i) {
        const Flat a = shapes[k][i], b = shapes[k][(i + 1) % shapes[k].size()];
        in = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) >= 0.f;
      }
      if (in) return true;
    }
    return false;
  }
  const Shapes& shapes;
  std::vector<std::pair<Flat, Flat>> edge;
};

// A badge in relief: metal that swells from its outline to `tall` within `round` of it, and round its foot the paint again, darkened where the
// badge hides the sky from it. Solid, as such badges are, and not a picture on the panel: it has an outline, a shadow and the sky in its edges.
void lay(std::map<std::string, CarPart>& parts, const Face& f, const Shapes& s, float y, float z, float lean, float wide, float high, float round, float tall) {
  constexpr float kCell = 0.0022f, kFoot = 0.005f;
  const Face::Tri& mid = *f.hit(y, z);
  std::vector<float>& out = parts[*mid.part].verts;
  const Depth depth(s);
  const int nx = int((wide + 2.f * kFoot) / kCell) + 4, ny = int((high + 2.f * kFoot) / kCell) + 4;
  const float x0 = -0.5f * float(nx - 1) * kCell, y0 = -0.5f * float(ny - 1) * kCell;
  struct Point { float x, y, d, gx, gy; };
  std::vector<Point> grid(size_t(nx * ny));
  const auto at = [&](int i, int j) -> Point& { return grid[size_t(std::clamp(j, 0, ny - 1) * nx + std::clamp(i, 0, nx - 1))]; };
  for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
    const Flat p{x0 + float(i) * kCell, y0 + float(j) * kCell};
    at(i, j) = {p.x, p.y, depth(p), 0.f, 0.f};
  }
  for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
    at(i, j).gx = (at(i + 1, j).d - at(i - 1, j).d) / (2.f * kCell);
    at(i, j).gy = (at(i, j + 1).d - at(i, j - 1).d) / (2.f * kCell);
  }
  const auto put = [&](const Point& p, bool metal) {
    // (read from ahead of the car, its left, +y, is on the right)
    const float py = y + f.facing * p.x, pz = z + lean * p.y;
    const Face::Tri* t = f.hit(py, pz);
    if (!t) t = &mid;
    // the panel's own facets would show in the metal: their mean round here
    V3 n = t->n;
    for (const auto& [a, b] : {std::pair{-0.01f, 0.f}, {0.01f, 0.f}, {0.f, -0.01f}, {0.f, 0.01f}})
      if (const Face::Tri* o = f.hit(py + a, pz + b); o && o->part == t->part && dot(o->n, t->n) > 0.7f) n = n + o->n;
    n = norm(n);
    const V3 foot{f.x(*t, py, pz), py, pz};
    if (!metal) {
      // (how much of the sky it has left is the length of its normal: Render's buildModel)
      const float open = 0.30f + 0.70f * std::clamp(-p.d / kFoot, 0.f, 1.f);
      const V3 q = foot + t->n * 0.0004f, m = t->n * (open > 0.96f ? 1.f : open);
      out.insert(out.end(), {q.x, q.y, q.z, m.x, m.y, m.z, t->look[0], t->look[1], t->look[2], t->look[3], t->look[4], float(kMatPaint)});
      return;
    }
    const float in = 1.f - std::clamp(p.d / round, 0.f, 1.f), up = tall * std::sqrt(std::max(1.f - in * in, 0.f));
    const float steep = std::min(tall / round * in / std::sqrt(std::max(1.f - in * in, 0.01f)), 6.f);
    const V3 u = norm(V3{0.f, f.facing, 0.f} - n * (n.y * f.facing)), v = cross(n, u);
    const V3 m = norm(n - u * (steep * p.gx) - v * (steep * p.gy)), q = foot + n * (up + 0.0002f);
    // (chromium: its reflectance 0.55 to 0.56 over the visible; the roughness a prior)
    out.insert(out.end(), {q.x, q.y, q.z, m.x, m.y, m.z, 0.55f, 0.556f, 0.554f, 1.f, 0.10f, float(kMatPlain)});
  };
  // what of a triangle lies where the depth is over `least`
  const auto cut = [](const std::vector<Point>& p, float least, float sign) {
    std::vector<Point> o;
    for (size_t i = 0; i < p.size(); ++i) {
      const Point &a = p[i], &b = p[(i + 1) % p.size()];
      const float da = sign * (a.d - least), db = sign * (b.d - least);
      if (da >= 0.f) o.push_back(a);
      if ((da >= 0.f) != (db >= 0.f)) {
        const float t = da / (da - db);
        o.push_back({a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), least, a.gx + t * (b.gx - a.gx), a.gy + t * (b.gy - a.gy)});
      }
    }
    return o;
  };
  for (int j = 0; j + 1 < ny; ++j) for (int i = 0; i + 1 < nx; ++i) {
    const Point a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1);
    for (const auto& tri : {std::vector<Point>{a, b, c}, std::vector<Point>{a, c, d}})
      for (bool metal : {true, false}) {
        const auto p = metal ? cut(tri, 0.f, 1.f) : cut(cut(tri, 0.f, -1.f), -kFoot, 1.f);
        for (size_t k = 1; k + 1 < p.size(); ++k) for (size_t q : {size_t(0), k, k + 1}) put(p[q], metal);
      }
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
  // (letters are round all over; a mark's wider limbs nearly. As tall as such badges stand, 3 to 4 mm: priors)
  for (const Put& p : puts) lay(parts, *p.f, p.s, p.y, p.z, p.lean, p.wide, p.high, p.letters ? 0.085f * p.high : 0.07f * p.wide, p.letters ? 0.003f : 0.004f);
  return done;
}

}  // namespace race
