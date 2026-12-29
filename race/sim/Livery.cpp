#include "Livery.h"
#include "Textures.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace race {
namespace {

float lum(V3 c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }
float eye(V3 c) { return std::cbrt(std::max(lum(c), 0.f)); }  // about how light it looks

uint32_t mix(uint32_t h) {
  h ^= h >> 16; h *= 0x45d9f3bu; h ^= h >> 16; h *= 0x45d9f3bu; h ^= h >> 16;
  return h;
}

struct Rect { float x0, y0, x1, y1; };  // in the sheet, pixels

// the ink's extent inside a cell
Rect inkIn(const GlyphSheet& g, int x, int y, int w, int h) {
  int x0 = x + w, x1 = x, y0 = y + h, y1 = y;
  for (int j = y; j < y + h; ++j)
    for (int i = x; i < x + w; ++i)
      if (g.ink[size_t(j) * size_t(g.size) + size_t(i)] > 100) {
        x0 = std::min(x0, i); x1 = std::max(x1, i + 1); y0 = std::min(y0, j); y1 = std::max(y1, j + 1);
      }
  return {float(x0), float(y0), float(x1), float(y1)};
}

// the mean ink over a box of the sheet
float inkAt(const GlyphSheet& g, float x, float y, float dx, float dy) {
  const int x0 = int(std::floor(x - 0.5f * dx)), x1 = std::max(x0 + 1, int(std::ceil(x + 0.5f * dx)));
  const int y0 = int(std::floor(y - 0.5f * dy)), y1 = std::max(y0 + 1, int(std::ceil(y + 0.5f * dy)));
  float s = 0.f;
  for (int j = y0; j < y1; ++j)
    for (int i = x0; i < x1; ++i)
      if (i >= 0 && j >= 0 && i < g.size && j < g.size) s += g.ink[size_t(j) * size_t(g.size) + size_t(i)];
  return s / (255.f * float((x1 - x0) * (y1 - y0)));
}

// One strip of the picture as a sheet of metres: a along it to the viewer's right, b up it.
struct Canvas {
  std::vector<float>& px;  // linear, premultiplied RGBA, size x size
  int size, x0, y0, w, h;  // the strip in pixels
  float a0, b1;            // the metres at its left and top
  float perA, perB;        // pixels a metre

  void over(int x, int y, V3 c, float alpha) {
    if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h || alpha <= 0.f) return;
    float* p = px.data() + 4 * (size_t(y) * size_t(size) + size_t(x));
    p[0] = c.x * alpha + p[0] * (1.f - alpha);
    p[1] = c.y * alpha + p[1] * (1.f - alpha);
    p[2] = c.z * alpha + p[2] * (1.f - alpha);
    p[3] = alpha + p[3] * (1.f - alpha);
  }
};

// Where writing goes on the car: its strip, its middle, and which way its right and up run in the strip's pixels.
struct Spot {
  Canvas* c;
  float px, py;            // the middle, pixels
  float rx, ry, ux, uy;    // pixels for a metre to the reader's right, and up
};

template <class F> void fill(const Spot& s, float halfW, float halfH, F&& shade) {
  const float ex = std::fabs(s.rx) * halfW + std::fabs(s.ux) * halfH, ey = std::fabs(s.ry) * halfW + std::fabs(s.uy) * halfH;
  const float det = s.rx * s.uy - s.ux * s.ry;
  for (int y = int(s.py - ey) - 1; y <= int(s.py + ey) + 1; ++y)
    for (int x = int(s.px - ex) - 1; x <= int(s.px + ex) + 1; ++x) {
      const float dx = float(x) + 0.5f - s.px, dy = float(y) + 0.5f - s.py;
      shade(x, y, (dx * s.uy - dy * s.ux) / det, (s.rx * dy - s.ry * dx) / det);
    }
}
float pixel(const Spot& s) { return 1.f / std::max(std::hypot(s.rx, s.ry), std::hypot(s.ux, s.uy)); }

void plate(const Spot& s, float halfW, float halfH, bool round, V3 colour, V3 edge) {
  const float px = pixel(s), r = round ? std::min(halfW, halfH) : 0.05f;
  fill(s, halfW, halfH, [&](int x, int y, float a, float b) {
    const float qx = std::max(std::fabs(a) - (halfW - r), 0.f), qy = std::max(std::fabs(b) - (halfH - r), 0.f);
    const float in = r - std::hypot(qx, qy);  // metres inside the edge
    s.c->over(x, y, edge, std::clamp(in / px + 0.5f, 0.f, 1.f));
    s.c->over(x, y, colour, std::clamp((in - 0.012f) / px + 0.5f, 0.f, 1.f));
  });
}

// a piece of the sheet, `tall` metres high with its middle `along` metres to the right of the spot's
void stamp(const Spot& s, const GlyphSheet& g, Rect r, float along, float tall, V3 colour) {
  const float per = (r.y1 - r.y0) / tall, halfW = 0.5f * (r.x1 - r.x0) / per, step = pixel(s) * per;
  Spot at = s;
  at.px += s.rx * along; at.py += s.ry * along;
  fill(at, halfW, 0.5f * tall, [&](int x, int y, float a, float b) {
    if (std::fabs(a) > halfW + 0.01f || std::fabs(b) > 0.5f * tall + 0.01f) return;
    const float u = 0.5f * (r.x0 + r.x1) + a * per, v = 0.5f * (r.y0 + r.y1) - b * per;
    if (u < r.x0 - 2.f || u > r.x1 + 2.f || v < r.y0 - 2.f || v > r.y1 + 2.f) return;
    at.c->over(x, y, colour, inkAt(g, u, v, step, step));
  });
}

void number(const Spot& s, const GlyphSheet& g, int n, float tall, float most, V3 colour) {
  const std::string t = std::to_string(n);
  std::vector<Rect> r;
  float wide = 0.f;
  for (char c : t) {
    r.push_back(inkIn(g, (c - '0') * 200, 0, 200, 288));
    wide += (r.back().x1 - r.back().x0) / 272.f;
  }
  const float gap = 0.06f;
  wide += gap * float(t.size() - 1);
  tall = std::min(tall, most / wide);
  float at = -0.5f * wide * tall;
  for (const Rect& q : r) {
    const float w = (q.x1 - q.x0) / 272.f * tall;
    stamp(s, g, q, at + 0.5f * w, tall, colour);
    at += w + gap * tall;
  }
}

// where the tail's number goes, to the right of the registration plate and clear of lamps, bumpers and a spare wheel: its middle
// (y, z), and how tall its plate is
struct TailSpot { const char* body; float y, z, tall; };
constexpr TailSpot kTails[] = {{"supercar", -0.70f, 0.46f, 0.19f}, {"hatch", -0.60f, 0.50f, 0.19f}, {"truck", -0.53f, 0.93f, 0.24f},
                               {"trail", -0.62f, 0.757f, 0.12f},    {"roadster", -0.30f, 0.61f, 0.17f}, {"formula", 0.f, 0.64f, 0.15f}, {"rally", -0.44f, 0.475f, 0.18f}, {"muscle", -0.62f, 0.640f, 0.10f}};

void sponsor(const Spot& s, const GlyphSheet& g, int which, float tall, float most, V3 colour) {
  const Rect r = inkIn(g, (which % 2) * 1024, 320 + (which / 2) * 140, 1024, 140);
  if (r.x1 <= r.x0) return;
  tall = std::min(tall, most * (r.y1 - r.y0) / (r.x1 - r.x0));
  stamp(s, g, r, 0.f, tall, colour);
}

// a small sticker, a name on its own colours (always the same ones for it), put on by hand: up to a degree and a half out of true
void sticker(Spot s, const GlyphSheet& g, int which, float tall, float most, uint32_t seed) {
  static const V3 kWhite{0.80f, 0.80f, 0.78f}, kBlack{0.015f, 0.015f, 0.017f}, kRed{0.55f, 0.02f, 0.02f}, kYellow{0.85f, 0.58f, 0.03f}, kBlue{0.02f, 0.07f, 0.34f};
  static const V3 kOf[6][2] = {{kWhite, kBlack}, {kYellow, kBlack}, {kRed, kWhite}, {kBlue, kWhite}, {kBlack, kWhite}, {kWhite, kRed}};
  which = ((which % kSponsors) + kSponsors) % kSponsors;
  const Rect r = inkIn(g, (which % 2) * 1024, 320 + (which / 2) * 140, 1024, 140);
  if (r.x1 <= r.x0) return;
  const float shape = (r.x1 - r.x0) / (r.y1 - r.y0);
  const float word = std::min(0.62f * tall, 0.90f * most / shape), a = 0.026f * (float(mix(seed) % 1000u) / 500.f - 1.f);
  const float rx = s.rx + a * s.ux, ry = s.ry + a * s.uy;
  s.ux -= a * s.rx; s.uy -= a * s.ry; s.rx = rx; s.ry = ry;
  const V3 *c = kOf[which % 6];
  const float halfW = 0.5f * word * shape + 0.012f, halfH = 0.5f * word + 0.010f, px = pixel(s);
  fill(s, halfW, halfH, [&](int x, int y, float u, float v) {
    s.c->over(x, y, c[0], std::clamp(std::min(halfW - std::fabs(u), halfH - std::fabs(v)) / px + 0.5f, 0.f, 1.f));
  });
  stamp(s, g, r, 0.f, word, c[1]);
}

// Stickers put wherever there is room in a rectangle of a strip (metres from `at`'s middle: a to the reader's right, b up), the large ones
// first, none over anything already there, and none where `off` says. How many and how big: priors, after photographs of club racing.
template <class Off> void cover(const Spot& at, const GlyphSheet& g, float halfA, float halfB, uint32_t seed, Off&& off) {
  struct Size { float tall, most; int tries; };
  static const Size kSizes[] = {{0.150f, 0.62f, 60}, {0.105f, 0.44f, 120}, {0.075f, 0.30f, 260}, {0.055f, 0.22f, 420}};
  std::mt19937 rng(seed);
  auto unit = [&]() { return float(rng() % 4096u) / 4095.f; };
  const Canvas& c = *at.c;
  int used[kSponsors] = {};
  for (const Size& z : kSizes)
    for (int k = 0; k < z.tries; ++k) {
      const float a = (2.f * unit() - 1.f) * halfA, b = (2.f * unit() - 1.f) * halfB;
      const int which = int(rng() % uint32_t(kSponsors));
      if (used[which] >= 2) continue;
      const Rect r = inkIn(g, (which % 2) * 1024, 320 + (which / 2) * 140, 1024, 140);
      if (r.x1 <= r.x0) continue;
      const float shape = (r.x1 - r.x0) / (r.y1 - r.y0), word = std::min(0.62f * z.tall, 0.90f * z.most / shape);
      const float hw = 0.5f * word * shape + 0.012f, hh = 0.5f * word + 0.010f;
      if (std::fabs(a) + hw > halfA || std::fabs(b) + hh > halfB) continue;
      Spot s = at;
      s.px += s.rx * a + s.ux * b; s.py += s.ry * a + s.uy * b;
      bool free = true;
      for (int i = -6; i <= 6 && free; ++i)
        for (int j = -3; j <= 3 && free; ++j) {
          const float u = (hw + 0.016f) * float(i) / 6.f, v = (hh + 0.014f) * float(j) / 3.f;
          const int x = int(s.px + s.rx * u + s.ux * v), y = int(s.py + s.ry * u + s.uy * v);
          free = x >= c.x0 && y >= c.y0 && x < c.x0 + c.w && y < c.y0 + c.h && c.px[4 * (size_t(y) * size_t(c.size) + size_t(x)) + 3] <= 0.f && !off(a + u, b + v);
        }
      if (!free) continue;
      sticker(s, g, which, z.tall, z.most, uint32_t(rng()));
      ++used[which];
    }
}

}  // namespace

Livery makeLivery(const CarStyle& st, int number, V3 base, bool bare, int adverts) {
  Livery l;
  if (number <= 0) return l;
  l.number = number;
  const uint32_t h = mix(uint32_t(number) * 2654435761u + 17u);
  static const V3 kColours[] = {{0.80f, 0.80f, 0.78f}, {0.02f, 0.02f, 0.022f}, {0.60f, 0.03f, 0.03f}, {0.88f, 0.62f, 0.03f},
                                {0.03f, 0.09f, 0.42f}, {0.85f, 0.28f, 0.02f}, {0.02f, 0.30f, 0.13f}, {0.20f, 0.52f, 0.80f}};
  // the bands stand out from the paint, and from each other
  auto pick = [&](uint32_t from, V3 a, V3 b) {
    V3 best = kColours[0];
    float most = -1.f;
    for (uint32_t k = 0; k < 8; ++k) {
      const V3 c = kColours[(from + k) % 8];
      const float d = std::min(std::fabs(eye(c) - eye(a)) + 0.5f * len(c - a), std::fabs(eye(c) - eye(b)) + 0.5f * len(c - b));
      if (d > 0.45f) return c;
      if (d > most) most = d, best = c;
    }
    return best;
  };
  l.second = pick(h & 7u, base, base);
  l.third = pick((h >> 3) & 7u, base, l.second);
  auto band = [&](int i, V3 n, float d, float w, V3 c) { l.bands[i] = {n, d, w, c}; };
  const float half = 0.5f * st.wheelbase;
  switch ((h >> 6) % 6) {
    case 0:  // twin stripes from nose to tail
      band(0, {0, 1, 0}, -0.07f, 0.20f, l.second);
      break;
    case 1:  // the lower flanks, rising to the tail, under a thin line
      band(0, {-0.12f, 0, -1}, 0.50f, 9.f, l.second);
      band(1, {-0.12f, 0, -1}, 0.555f, 0.035f, l.third);
      break;
    case 2:  // the tail, cut on a slant
      band(0, {-1, 0, 0.55f}, -0.42f * half - 0.45f, 9.f, l.second);
      band(1, {-1, 0, 0.55f}, -0.42f * half - 0.30f, 0.09f, l.third);
      break;
    case 3:  // the nose, cut on a slant
      band(0, {1, 0, 0.55f}, -0.62f * half - 0.45f, 9.f, l.second);
      band(1, {1, 0, 0.55f}, -0.62f * half - 0.30f, 0.09f, l.third);
      break;
    case 4:  // one broad stripe with an edging
      band(0, {0, 1, 0}, 0.01f, 0.27f, l.second);
      band(1, {0, 1, 0}, -0.31f, 0.045f, l.second);
      break;
    default:  // arrowheads over the bonnet, running down the flanks
      // (15 cm further forward on the muscle car, clear of its long bonnet's windscreen: the owner, 2026-12-22)
      band(0, {1, 0.9f, 0}, -0.80f * half - (st.body == "muscle" ? 0.15f : 0.f), 0.20f, l.second);
      band(1, {1, 0.9f, 0}, l.bands[0].d - 0.28f, 0.09f, l.third);
      l.belowGlass = true;
      break;
  }
  if (bare) {
    l.bare = true;
    l.belowGlass = false;
    for (Livery::Band& b : l.bands) b = {};
  }
  l.round = st.body == "roadster" || st.body == "muscle" || st.body == "gt";
  l.plate = (h >> 9) % 4 == 0 ? V3{0.88f, 0.66f, 0.05f} : V3{0.82f, 0.82f, 0.80f};
  l.ink = {0.012f, 0.012f, 0.014f};
  if (eye(base) > 0.62f) l.word = l.ink;
  const uint32_t many = (h >> 17) % 10;  // (three in ten with few, four with some, three covered: a prior)
  l.adverts = adverts >= 0 ? std::min(adverts, 2) : many < 3 ? 0 : many < 7 ? 1 : 2;
  for (int k = 0; k < 4; ++k) l.sponsors[k] = int(((h >> 11) + uint32_t(k) * 5u) % uint32_t(kSponsors));
  return l;
}

std::vector<int> raceNumbers(int n, uint32_t seed, int taken) {
  std::vector<int> all;
  for (int i = 2; i <= 99; ++i) if (i != taken) all.push_back(i);
  std::mt19937 rng(seed * 31u + 7u);
  for (size_t i = all.size(); i > 1; --i) std::swap(all[i - 1], all[rng() % i]);
  all.resize(size_t(std::clamp(n, 0, int(all.size()))));
  return all;
}

bool loadGlyphSheet(const std::string& dir, GlyphSheet& out) {
  TextureArray t;
  if (!loadTextureArray(dir, {"livery"}, t)) return false;
  out.size = t.size;
  out.ink.resize(size_t(t.size) * size_t(t.size));
  for (size_t i = 0; i < out.ink.size(); ++i) out.ink[i] = t.rgba[4 * i];
  return true;
}

LiveryPicture paintLivery(const Livery& l, const CarStyle& st, const LiveryPanels& p, const GlyphSheet& g, int size) {
  LiveryPicture out;
  out.size = size;
  out.rgba.assign(size_t(size) * size_t(size) * 4, 0);
  if (l.number <= 0 || g.size < 2048) return out;
  std::vector<float> px(size_t(size) * size_t(size) * 4, 0.f);
  const int q = size / 4;
  const float along = float(size) / kLiveryLong, up = float(q) / kLiveryTall, wide = float(q) / kLiveryWide;
  Canvas left{px, size, 0, 0, size, q, 0, 0, along, up}, right = left, top = left, ends = left;
  right.y0 = q; top.y0 = 2 * q; ends.y0 = 3 * q;
  // spots, by where they are on the car
  auto side = [&](bool isLeft, float x, float z) {
    Canvas& c = isLeft ? left : right;
    // from the left the nose points to the reader's left
    return Spot{&c, (0.5f + (isLeft ? -x : x) / kLiveryLong) * float(size), float(c.y0) + (kLiveryFoot + kLiveryTall - z) * up, along, 0.f, 0.f, -up};
  };
  // from above: forward is right, the car's left up. Read from behind the car, or from in front of it
  auto above = [&](float x, float y, bool fromBehind) {
    const float s = fromBehind ? 1.f : -1.f;
    return Spot{&top, (0.5f + x / kLiveryLong) * float(size), float(top.y0) + (0.5f - y / kLiveryWide) * float(q), 0.f, s * wide, s * along, 0.f};
  };
  // from behind, the car's right is the reader's
  auto rear = [&](float y, float z) {
    const float per = 0.5f * float(size) / kLiveryWide;
    return Spot{&ends, (0.75f - 0.5f * y / kLiveryWide) * float(size), float(ends.y0) + (kLiveryFoot + kLiveryTall - z) * up, per, 0.f, 0.f, -up};
  };
  // from in front, the car's left is the reader's right (the ends' other half)
  auto front = [&](float y, float z, float rise) {
    const float per = 0.5f * float(size) / kLiveryWide;
    return Spot{&ends, (0.25f + 0.5f * y / kLiveryWide) * float(size), float(ends.y0) + (kLiveryFoot + kLiveryTall - z) * up, per, 0.f, 0.f, -up * rise};
  };
  const V3 edge = l.ink;
  if (st.body == "formula") {
    const V3 word = l.ink;
    for (bool isLeft : {true, false}) {
      const Spot cover = side(isLeft, -0.86f, 0.66f);
      number(cover, g, l.number, 0.17f, 0.34f, l.plate);
      if (l.bare) continue;
      sponsor(side(isLeft, -0.28f, 0.40f), g, l.sponsors[0], 0.11f, 0.95f, l.plate);
      sponsor(side(isLeft, -2.16f, 0.88f), g, l.sponsors[1], 0.07f, 0.42f, l.plate);
    }
    const TailSpot& t = kTails[5];
    plate(rear(t.y, t.z), 0.095f, 0.5f * t.tall, false, l.plate, edge);
    number(rear(t.y, t.z), g, l.number, 0.72f * t.tall, 0.16f, l.ink);
    plate(above(1.72f, 0.f, false), 0.085f, 0.10f, false, l.plate, edge);
    number(above(1.72f, 0.f, false), g, l.number, 0.15f, 0.13f, word);
  } else {
    const float half = 0.5f * st.wheelbase;
    const float doorX = p.door.any() ? 0.5f * (p.door.lo.x + p.door.hi.x) : 0.f;
    const float doorW = p.door.any() ? p.door.hi.x - p.door.lo.x : 1.f;
    const float z0 = p.door.any() ? p.door.lo.z : 0.24f, z1 = p.door.any() ? p.door.hi.z : 0.9f;
    // (the hatch's number stands clear above the black strip moulded along its doors, 0.47 to 0.52 m up)
    const float strip = st.body == "hatch" ? 0.535f : 0.f;
    const float tall = std::min({0.42f, 0.60f * (z1 - z0), strip > 0.f ? z1 - 0.025f - strip : 1.f});
    const float mid = std::max(z0 + 0.56f * (z1 - z0), strip + 0.5f * tall);
    const float plateW = l.round ? tall : std::min(1.15f * tall, 0.80f * doorW);
    for (bool isLeft : {true, false}) {
      const Spot s = side(isLeft, doorX, mid);
      plate(s, 0.5f * plateW, 0.5f * tall, l.round, l.plate, edge);
      number(s, g, l.number, 0.70f * tall, 0.80f * plateW, l.ink);
      if (l.bare) continue;
      // a strip along the foot of the door
      const Spot foot = side(isLeft, doorX, z0 + (st.body == "saloon" ? 0.150f : 0.085f));  // (the saloon's bright strip runs lower)
      plate(foot, 0.44f * doorW, 0.048f, false, l.ink, l.ink);
      sponsor(foot, g, l.sponsors[0], 0.058f, 0.80f * doorW, l.plate);
      // between the door and the rear wheel, where there is room
      const float a = -half + 0.44f, b = (p.door.any() ? p.door.lo.x : -0.5f) - 0.07f;
      if (b - a > 0.30f && st.body != "supercar" && l.adverts > 0) {  // (its air intake is there)
        const Spot w = side(isLeft, 0.5f * (a + b), mid);
        plate(w, 0.5f * (b - a), 0.075f, false, l.plate, edge);
        sponsor(w, g, l.sponsors[1], 0.09f, 0.88f * (b - a), l.ink);
      }
    }
    // the small ones that events and suppliers have cars carry: a stack behind each front wheel, two on each end of the rear bumper
    // and one before the front wheel (where, how many and how big: priors, after photographs of club racing)
    if (!l.bare) {
      const uint32_t h = mix(uint32_t(l.number) * 7919u + 3u);
      const float f0 = (p.door.any() ? p.door.hi.x : 0.45f) + 0.03f, f1 = half - 0.40f;
      const bool open_ = st.body == "trail";  // (its wings stand apart from its sides)
      for (int s = 0; s < 2 && !open_; ++s) {
        const bool isLeft = s == 0;
        const float w = std::min(f1 - f0, 0.26f);
        if (w > 0.12f)
          for (int k = 0; k < 4; ++k)
            if (l.adverts > 0 || k == 1) sticker(side(isLeft, f0 + 0.5f * w, z0 + 0.10f + 0.066f * float(k)), g, int(h % 16u) + 3 * k + 1, 0.056f, w, h + uint32_t(8 * s + k));
        for (int k = 0; k < 2 && l.adverts > 0; ++k)
          sticker(side(isLeft, -half - 0.56f, z0 + 0.16f + 0.070f * float(k)), g, int(h % 16u) + 5 * k + 2, 0.060f, 0.24f, h + uint32_t(8 * s + k + 40));
        sticker(side(isLeft, half + 0.52f, z0 + 0.14f), g, int(h % 16u) + 11, 0.060f, 0.22f, h + uint32_t(s) + 60u);
      }
      // more of them over the wheels and before the rear one; a supplier's name, large, on the paint over the rear wheel (likewise)
      const float over = z1 - 0.115f;
      for (int s = 0; s < 2 && !open_ && l.adverts > 0; ++s) {
        const bool isLeft = s == 0;
        if (st.body != "gt") {  // (its arches reach too high)
          sticker(side(isLeft, half + 0.13f, over - 0.055f), g, int(h % 16u) + 6, 0.055f, 0.20f, h + uint32_t(s) + 80u);
          sticker(side(isLeft, half - 0.12f, over - 0.050f), g, int(h % 16u) + 13, 0.055f, 0.20f, h + uint32_t(s) + 82u);
        }
        sponsor(side(isLeft, -half - 0.02f, over), g, l.sponsors[3], 0.085f, 0.52f, l.word);
        const float a = -half + 0.44f, b = (p.door.any() ? p.door.lo.x : -0.5f) - 0.07f;
        if (b - a > 0.30f && st.body != "supercar")
          for (int k = 0; k < 3; ++k) sticker(side(isLeft, 0.5f * (a + b), z0 + 0.09f + 0.066f * float(k)), g, int(h % 16u) + 3 * k + 4, 0.056f, 0.9f * (b - a), h + uint32_t(8 * s + k) + 90u);
      }
      // the name across the windscreen's strip
      if (p.stripZ > 0.f) sponsor(front(0.f, p.stripZ, p.stripRise), g, l.sponsors[1], 0.080f, 1.5f * p.stripWide, eye(l.second) > 0.45f ? V3{0.015f, 0.015f, 0.017f} : V3{0.80f, 0.80f, 0.78f});
      // at the tail: under the left lamp, and beside the registration plate
      if (p.lamp.any()) {
        const float y = 0.5f * (p.lamp.lo.y + p.lamp.hi.y), z = p.lamp.lo.z;
        sticker(rear(std::min(y, 0.66f), z - 0.050f), g, l.sponsors[3], 0.062f, 0.34f, h + 70u);
        if (st.body != "saloon")  // (its bumper begins there)
          sticker(rear(std::min(y, 0.66f) - 0.02f, z - 0.130f), g, int(h % 16u) + 9, 0.050f, 0.24f, h + 71u);
      }
    }
    // the bonnet: a name read from in front
    const float b0 = p.bonnet.any() ? p.bonnet.lo.x : 0.5f * half + 0.25f, b1 = p.bonnet.any() ? p.bonnet.hi.x : half + 0.55f;
    const float bw = std::min(1.0f, p.bonnet.any() ? 1.3f * p.bonnet.hi.y : 1.0f);
    const Spot hood = above(b0 + 0.76f * (b1 - b0), 0.f, false);  // (ahead of the vents and scoops)
    if (!l.bare) {
      plate(hood, 0.5f * bw, 0.085f, false, l.plate, edge);
      sponsor(hood, g, l.sponsors[2], 0.115f, 0.9f * bw, l.ink);
    }
    // the roof: the number, read from behind (the chase view's, and a helicopter's)
    if (st.closed && p.glass.any() && !p.roofGlass) {
      const float x = 0.5f * (p.glass.lo.x + p.glass.hi.x) - 0.08f;
      plate(above(x, 0.f, true), 0.30f, 0.26f, l.round, l.plate, edge);
      number(above(x, 0.f, true), g, l.number, 0.36f, l.round ? 0.38f : 0.48f, l.ink);
    }
    // covered in them: whatever room is left on the flanks, clear of the wheels and the tail's and nose's ends, and on the bonnet's fore part
    if (l.adverts == 2 && !l.bare && st.body != "trail") {
      const uint32_t h = mix(uint32_t(l.number) * 6151u + 11u);
      const float lo = z0 + 0.03f, hi = z1 - 0.055f, long_ = half + 0.62f;
      for (bool isLeft : {true, false})
        cover(side(isLeft, 0.f, 0.5f * (lo + hi)), g, long_, 0.5f * (hi - lo), h + (isLeft ? 1u : 2u), [&](float a, float b) {
          const float x = isLeft ? -a : a, z = 0.5f * (lo + hi) + b;
          for (float w : {half, -half}) if (std::hypot(x - w, z - 0.33f) < 0.43f) return true;
          if (p.door.any() && (std::fabs(x - p.door.lo.x) < 0.03f || std::fabs(x - p.door.hi.x) < 0.03f)) return true;  // (the door's gaps)
          if (x > half - 0.50f && z > hi - 0.075f) return true;  // (the wing turns over into the bonnet)
          if (p.door.any() && x > p.door.lo.x && x < p.door.lo.x + 0.32f && z > z1 - 0.21f) return true;  // (its handle)
          if (st.body == "hatch" && z > 0.45f && z < 0.54f) return true;  // (its moulded strip)
          return st.body == "supercar" && x < (p.door.any() ? p.door.lo.x : -0.3f) + 0.05f && x > -half + 0.30f;  // (its air intake)
        });
      const float m = 0.17f * (b1 - b0);  // (ahead of the vents and scoops)
      cover(above(b1 - m - 0.06f, 0.f, false), g, 0.62f * bw, m, h + 3u, [](float, float) { return false; });
    }
    // the tail: the number again, on a plate of its own (on the paint itself a yellow one was lost on a yellow car)
    TailSpot t{"", -0.62f, 0.60f, 0.19f};
    for (const TailSpot& k : kTails) if (st.body == k.body) t = k;
    const Spot tail = rear(t.y, t.z);
    plate(tail, 0.66f * t.tall, 0.5f * t.tall, false, l.plate, edge);
    number(tail, g, l.number, 0.72f * t.tall, 1.16f * t.tall, l.ink);
  }
  // to sRGB, still multiplied by alpha (so its mips blend rightly)
  for (size_t i = 0; i < px.size(); i += 4) {
    if (px[i + 3] <= 0.f) continue;
    for (int k = 0; k < 3; ++k) {
      const float c = std::clamp(px[i + size_t(k)], 0.f, 1.f);
      out.rgba[i + size_t(k)] = uint8_t(std::lround(255.f * (c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.f / 2.4f) - 0.055f)));
    }
    out.rgba[i + 3] = uint8_t(std::lround(255.f * std::clamp(px[i + 3], 0.f, 1.f)));
  }
  return out;
}

}  // namespace race
