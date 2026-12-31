#include "Track.h"
#include "Terrain.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <map>
#include <cstdint>
#include <vector>

namespace race {
namespace {

constexpr float kPi = 3.14159265f;

struct P2 { float x, y; };

// Control points of the original circuit, before scaling to kLength. Counter-
// clockwise: a long start/finish straight into a hairpin, a sweeping middle
// sector, a fast arc, a chicane, and a long curving run back.
const P2 kPts[] = {{0, 0},     {350, 0},   {700, 0},   {780, 30},  {790, 110}, {730, 140}, {550, 160},
                   {400, 220}, {330, 330}, {380, 450}, {550, 520}, {750, 560}, {900, 650}, {950, 800},
                   {850, 900}, {700, 890}, {550, 870}, {400, 850}, {200, 780}, {50, 650},
                   {-100, 500}, {-180, 300}, {-150, 120}, {-80, 20}};
constexpr float kLength = 4500.f;
// the Downs: fast and open, sweepers and two sets of esses (3.7 km)
const P2 kDowns[] = {{0, 0},    {350, 0},   {700, 0},   {900, 40},  {980, 170}, {930, 300}, {820, 370},
                     {770, 480}, {820, 600}, {790, 720}, {660, 770}, {480, 740}, {300, 760}, {120, 780},
                     {-40, 720}, {-130, 600}, {-100, 470}, {-180, 360}, {-230, 200}, {-160, 50}};
// the club circuit: short and tight, an infield hairpin (2.4 km)
const P2 kClub[] = {{0, 0},    {250, 0},   {420, 10},  {470, 70},  {430, 130}, {330, 140}, {260, 190},
                    {290, 260}, {380, 300}, {400, 380}, {330, 430}, {200, 420}, {120, 360}, {40, 380},
                    {-40, 330}, {-70, 230}, {-40, 150}, {-80, 70},  {-60, 15}};
// the Harbour streets: city blocks, right-angle corners between walls (3.3 km).
// Each corner of the outline becomes two control points 35 m either side of
// it, so the spline turns it at about a 25 m radius, as a street corner is.
const P2 kHarbourCorners[] = {{0, 0},     {700, 0},   {700, 260}, {480, 260}, {480, 450}, {760, 450},
                              {760, 650}, {120, 650}, {120, 420}, {-80, 300}, {-80, 60}};
std::vector<P2> roundCorners(const P2* c, int n, float r) {
  std::vector<P2> out;
  for (int i = 0; i < n; ++i) {
    const P2 p = c[(i + n - 1) % n], q = c[i], nx = c[(i + 1) % n];
    const float a = std::hypot(q.x - p.x, q.y - p.y), b = std::hypot(nx.x - q.x, nx.y - q.y);
    out.push_back({q.x - (q.x - p.x) / a * r, q.y - (q.y - p.y) / a * r});
    out.push_back({q.x + (nx.x - q.x) / b * r, q.y + (nx.y - q.y) / b * r});
  }
  // start mid-way along the first straight, so the line is on a straight
  std::rotate(out.begin(), out.begin() + 1, out.end());
  return out;
}
const std::vector<P2>& harbour() { static const std::vector<P2> v = roundCorners(kHarbourCorners, 11, 35.f); return v; }

// the Forest stage: a gravel road through woods on a hillside, two hairpins
// and a run of tight bends (6 km)
const P2 kForest[] = {{0, 0},     {220, 0},   {400, 30},  {520, 120}, {560, 250}, {500, 330}, {380, 330},
                      {330, 400}, {390, 480}, {520, 470}, {640, 420}, {760, 440}, {860, 470}, {905, 500},
                      {895, 535}, {850, 540}, {770, 540}, {800, 600}, {820, 640}, {760, 700}, {640, 720},
                      {560, 800}, {600, 920}, {720, 980}, {860, 940}, {940, 1040}, {880, 1160}, {720, 1190},
                      {560, 1120}, {430, 1150}, {300, 1240}, {160, 1200}, {120, 1080}, {200, 980}, {180, 880},
                      {60, 820},  {-80, 880}, {-150, 930}, {-195, 935}, {-210, 900}, {-180, 860}, {-200, 830},
                      {-220, 700}, {-120, 620}, {-160, 500}, {-280, 440}, {-300, 300}, {-200, 220}, {-160, 100},
                      {-90, 20}};

// the Pass: a narrow tarmac road over a wooded hill, five hairpins stacked up its side and faster bends down the other (5.2 km)
const P2 kPass[] = {{0, 0}, {180, 0}, {330, -25}, {450, 20}, {600, 10}, {690, 60}, {670, 109}, {580, 130},
                    {490, 139}, {466, 163}, {490, 187}, {580, 196}, {670, 217}, {694, 241}, {670, 265}, {580, 286},
                    {490, 295}, {466, 319}, {490, 343}, {580, 352}, {670, 373}, {694, 397}, {670, 421}, {580, 442},
                    {490, 451}, {466, 475}, {430, 560}, {400, 640}, {300, 660}, {230, 730}, {120, 720}, {60, 640},
                    {-40, 650}, {-110, 730}, {-230, 720}, {-290, 630}, {-250, 540}, {-320, 460}, {-300, 370}, {-190, 340},
                    {-150, 260}, {-230, 190}, {-220, 80}, {-130, 10}};
// the Winter stage: a ploughed forest road, fast and flowing, hardly a corner under 45 m (5.6 km)
const P2 kWinter[] = {{0, 0}, {220, 0}, {420, 40}, {600, 20}, {780, 90}, {900, 40}, {1060, 90}, {1100, 230},
                    {1010, 340}, {1060, 470}, {980, 600}, {820, 620}, {700, 540}, {560, 560}, {480, 680}, {520, 800},
                    {430, 900}, {280, 880}, {200, 770}, {60, 740}, {-40, 830}, {-190, 840}, {-280, 730}, {-230, 600},
                    {-300, 480}, {-240, 350}, {-120, 330}, {-90, 220}, {-190, 130}, {-150, 20}};

// the Quarry: a 4x4 course, a trail round an old working in the woods (1.8 km)
const P2 kQuarry[] = {{0, 0}, {120, 0}, {240, 10}, {340, 40}, {400, 110}, {400, 190}, {350, 255}, {270, 275}, {190, 250},
                      {110, 235}, {40, 265}, {-30, 300}, {-110, 290}, {-150, 225}, {-130, 150}, {-160, 80}, {-120, 20}, {-60, 0}};

// the Ridge: a longer 4x4 course, on a wooded hillside (2.2 km)
const P2 kRidge[] = {{0, 0}, {130, 0}, {260, -15}, {370, 20}, {440, 100}, {420, 190}, {330, 220}, {240, 190}, {150, 170}, {90, 230}, {120, 320},
                     {210, 370}, {200, 460}, {110, 510}, {0, 490}, {-60, 410}, {-40, 310}, {-90, 220}, {-170, 170}, {-200, 80}, {-150, 10}, {-70, 0}};

// The 4x4 courses' obstacles. Climbs of 25, 33, 50 and 58 %: gradients vehicles are proved on (MVEE's test hills at Chertsey); a side
// slope of 36 % (US light trucks are asked for 40). The step is a pickup's, not the 0.53 m asked of a military truck.
// The rest of the sizes are priors, set so that a pickup with low range and lockers gets round and a road car does not
// the Moor: the longest, over open hills, its trail wide enough for a choice of lines (3.4 km)
const P2 kMoor[] = {{0, 0}, {150, 0}, {300, -20}, {450, 10}, {560, 90}, {600, 210}, {550, 320}, {440, 350}, {340, 300}, {240, 320}, {200, 420}, {270, 520},
                    {390, 560}, {420, 670}, {330, 750}, {200, 740}, {90, 690}, {-20, 730}, {-140, 720}, {-210, 620}, {-180, 500}, {-90, 420}, {-80, 310}, {-170, 230},
                    {-270, 160}, {-250, 50}, {-130, 0}};

using P = TrailPart;
const std::vector<TrailPart> kQuarryParts = {
    {P::Whoops, 60, 100, 0.22f},   {P::Twister, 125, 175, 0.24f}, {P::Climb, 200, 281, 5.f, 0.25f}, {P::Rocks, 310, 345, 0.20f},
    {P::Gullies, 370, 400, 0.35f}, {P::SideSlope, 425, 480, 0.36f}, {P::Step, 510, 520, 0.28f},     {P::Sand, 545, 600, 0.12f},
    {P::Climb, 625, 699, 6.f, 0.33f}, {P::Mud, 730, 785, 0.20f},   {P::Ford, 815, 855, 0.95f},      {P::Twister, 885, 940, 0.32f},
    {P::Climb, 965, 1024, 7.f, 0.50f}, {P::Rocks, 1055, 1100, 0.27f}, {P::Step, 1130, 1141, 0.34f}, {P::SideSlope, 1170, 1230, -0.36f},
    {P::Whoops, 1260, 1310, 0.30f}, {P::Gullies, 1340, 1380, 0.42f}, {P::Sand, 1410, 1480, 0.16f},  {P::Ford, 1520, 1565, 1.05f}};
const std::vector<TrailPart> kRidgeParts = {
    {P::Rocks, 60, 95, 0.22f},     {P::Climb, 125, 200, 6.f, 0.33f}, {P::SideSlope, 230, 300, -0.36f}, {P::Gullies, 330, 375, 0.40f},
    {P::Step, 405, 416, 0.30f},    {P::Twister, 445, 505, 0.28f},  {P::Climb, 535, 628, 7.5f, 0.33f}, {P::Mud, 670, 740, 0.22f},
    {P::Ford, 770, 815, 1.0f},     {P::Climb, 845, 907, 7.5f, 0.50f}, {P::Rocks, 945, 1000, 0.27f},   {P::Whoops, 1030, 1085, 0.30f},
    {P::Sand, 1115, 1200, 0.16f},  {P::Step, 1230, 1241, 0.34f},   {P::SideSlope, 1270, 1340, 0.36f}, {P::Climb, 1370, 1424, 7.5f, 0.58f},
    {P::Twister, 1465, 1530, 0.32f}, {P::Ford, 1560, 1605, 1.05f}, {P::Gullies, 1635, 1685, 0.42f},  {P::Rocks, 1715, 1765, 0.27f},
    {P::Climb, 1795, 1876, 5.f, 0.25f}, {P::Mud, 1905, 1960, 0.20f}, {P::Whoops, 1990, 2035, 0.26f}};
// easy: the gentler line's side. The bogs' and the deeper fords' sizes are priors: to the hubs, and to the door sills
const std::vector<TrailPart> kMoorParts = {
    {P::Twister, 60, 125, 0.30f},     {P::Bog, 155, 200, 0.52f, 0.f, 1.f},   {P::Climb, 230, 332, 9.f, 0.40f},  {P::Rocks, 365, 430, 0.36f, 0.f, -1.f},
    {P::Ford, 465, 525, 1.10f},       {P::Gullies, 560, 620, 0.48f, 0.f, 1.f}, {P::Climb, 650, 725, 9.f, 0.55f},  {P::Step, 760, 772, 0.42f, 0.f, 1.f},
    {P::SideSlope, 805, 885, 0.34f},  {P::Bog, 920, 985, 0.62f, 0.f, -1.f},  {P::Sand, 1020, 1120, 0.18f},      {P::Climb, 1150, 1277, 9.f, 0.33f},
    {P::Rocks, 1310, 1380, 0.30f},    {P::Ford, 1415, 1490, 1.28f},          {P::Whoops, 1525, 1590, 0.32f},    {P::Step, 1625, 1637, 0.36f},
    {P::Twister, 1670, 1750, 0.36f},  {P::Climb, 1785, 1855, 9.f, 0.60f},    {P::Mud, 1890, 1980, 0.22f},       {P::Bog, 2015, 2075, 0.56f, 0.f, 1.f},
    {P::SideSlope, 2110, 2200, -0.34f}, {P::Gullies, 2235, 2300, 0.45f, 0.f, -1.f}, {P::Rocks, 2335, 2410, 0.40f, 0.f, 1.f}, {P::Climb, 2445, 2540, 9.f, 0.45f},
    {P::Ford, 2580, 2660, 1.20f},     {P::Sand, 2695, 2790, 0.18f},          {P::Step, 2825, 2837, 0.45f, 0.f, -1.f}, {P::Bog, 2875, 2940, 0.70f, 0.f, 1.f},
    {P::Climb, 2975, 3077, 9.f, 0.40f}, {P::Whoops, 3110, 3170, 0.30f}};

// The Lakeshore speedway: a 4 km tri-oval of this game's own drawing, to the
// scale of the largest superspeedways (published: 4.02 km, 31 degrees in the
// turns, 18 in the tri-oval, 3 on the back straight, 12 m wide). Left turns
// only: a kinked front stretch, two 166-degree turns, a back straight. Drawn
// from its curvature, with spirals over which the banking is rolled in; s = 0
// is the middle of the tri-oval.
struct Speedway {
  static constexpr float kHalf = 2000.f;               // half the lap (m)
  static constexpr float kKink = 0.244f, kKinkR = 450.f, kKinkRamp = 80.f;
  static constexpr float kTurnR = 290.f, kTurnRamp = 120.f;
  float a[5];  // where the kink's arc ends, its ramp ends, the turn begins, ends, and half the lap
  std::vector<P2> pts;
  static float ramp(float x) { return std::min(std::max(x, 0.f), 1.f); }
  // shares of the kink's and the turn's full curvature at d from the middle of the tri-oval
  void shares(float d, float& kink, float& turn) const {
    kink = 1.f - ramp((d - a[0]) / kKinkRamp);
    turn = std::min(ramp((d - a[2]) / kTurnRamp), ramp((a[3] - d) / kTurnRamp));
  }
  float curvature(float d) const {
    float k, t;
    shares(d, k, t);
    return k / kKinkR + t / kTurnR;
  }
  float bank(float s) const {  // tangent
    const float d = s < kHalf ? s : 2 * kHalf - s;
    float k, t;
    shares(d, k, t);
    k = k * k * (3 - 2 * k); t = t * t * (3 - 2 * t);
    const float deg = 3.f + 15.f * k + 28.f * t;
    return std::tan(deg * kPi / 180.f);
  }
  Speedway() {
    a[0] = kKink * kKinkR - 0.5f * kKinkRamp;
    a[1] = a[0] + kKinkRamp;
    const float turn = (kPi - kKink) * kTurnR + kTurnRamp;
    // the straight before the turn, long enough that the back straight's
    // middle comes level with the tri-oval's
    float lo = 0.f, hi = kHalf - a[1] - turn;
    std::vector<P2> half;
    for (int it = 0; it < 40; ++it) {
      const float m = 0.5f * (lo + hi);
      a[2] = a[1] + m; a[3] = a[2] + turn; a[4] = kHalf;
      half.clear();
      double x = 0, y = 0, h = 0;
      for (int i = 0; i < int(kHalf) * 2; ++i) {
        if (i % 40 == 0) half.push_back({float(x), float(y)});
        h += 0.5 * curvature(0.5f * (float(i) + 0.5f));
        x += 0.5 * std::cos(h); y += 0.5 * std::sin(h);
      }
      half.push_back({float(x), float(y)});
      (x > 0 ? hi : lo) = m;
    }
    pts = half;  // the other half is its mirror image
    for (size_t i = half.size() - 2; i > 0; --i) pts.push_back({-half[i].x, half[i].y});
  }
};
const Speedway& speedway() { static const Speedway s; return s; }

// bank: the most a corner is banked (tangent), crown: the fall either side of
// the middle on the straights. Circuit rules: a cross-fall of 1.5-3 % on
// straights for drainage, corners banked up to 10 %, no adverse camber (FIA
// Appendix O, 7.5). A street keeps most of its crown through its corners.
// Which circuit has how much is this game's own. rough: the roughness of the
// surface as ISO 8608 grades it, Gd(n0) in m³ at n0 = 0.1 cycles/m: class A
// (very good) is centred on 16e-6, B on 64e-6, C on 256e-6, D on 1024e-6.
// Priors: race tarmac the smooth end of A, a street between A and B, a graded
// gravel road the smooth side of C.
struct Layout { const char* name; const P2* pts; int n; float length; TrackKind kind; float bank, crown, rough; Cover cover = Cover::Tarmac; const std::vector<TrailPart>* parts = nullptr; float hill = 1.f, wide = 0.f, roll = 0.f; };
const Layout* layouts() {
  static const Layout k[] = {
      {"Grand Prix circuit", kPts, int(sizeof(kPts) / sizeof(kPts[0])), kLength, TrackKind::Circuit, 0.05f, 0.02f, 8e-6f},
      {"Downs circuit", kDowns, int(sizeof(kDowns) / sizeof(kDowns[0])), 3700.f, TrackKind::Circuit, 0.09f, 0.02f, 12e-6f},
      {"Club circuit", kClub, int(sizeof(kClub) / sizeof(kClub[0])), 2400.f, TrackKind::Circuit, 0.04f, 0.02f, 16e-6f},
      {"Harbour streets", harbour().data(), int(harbour().size()), 3300.f, TrackKind::Street, 0.015f, 0.025f, 32e-6f},
      {"Forest stage", kForest, int(sizeof(kForest) / sizeof(kForest[0])), 6000.f, TrackKind::Rally, 0.06f, 0.035f, 160e-6f, Cover::Gravel},
      {"Lakeshore speedway", speedway().pts.data(), int(speedway().pts.size()), 2 * Speedway::kHalf, TrackKind::Speedway, 0.f, 0.f, 8e-6f},
      // (a country road's tarmac, the middle of B; packed snow fills the road's own holes, B to C: priors)
      {"Pass stage", kPass, int(sizeof(kPass) / sizeof(kPass[0])), 5200.f, TrackKind::Rally, 0.05f, 0.025f, 64e-6f, Cover::Tarmac},
      {"Winter stage", kWinter, int(sizeof(kWinter) / sizeof(kWinter[0])), 5600.f, TrackKind::Rally, 0.04f, 0.02f, 100e-6f, Cover::Snow},
      {"Quarry 4x4 course", kQuarry, int(sizeof(kQuarry) / sizeof(kQuarry[0])), 1800.f, TrackKind::Rally, 0.f, 0.02f, 256e-6f, Cover::Earth, &kQuarryParts},
      {"Ridge 4x4 course", kRidge, int(sizeof(kRidge) / sizeof(kRidge[0])), 2200.f, TrackKind::Rally, 0.f, 0.02f, 256e-6f, Cover::Earth, &kRidgeParts, 1.6f},
      {"Moor 4x4 course", kMoor, int(sizeof(kMoor) / sizeof(kMoor[0])), 3400.f, TrackKind::Rally, 0.f, 0.02f, 256e-6f, Cover::Earth, &kMoorParts, 2.f, 4.5f, 5.f},
  };
  return k;
}
constexpr int kNumLayouts = 11;

P2 lerp2(P2 a, P2 b, float ta, float tb, float t) {
  const float u = (t - ta) / (tb - ta);
  return {a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u};
}

// centripetal Catmull-Rom between p1 and p2, n points
void catmull(P2 p0, P2 p1, P2 p2, P2 p3, int n, std::vector<P2>& out) {
  auto tj = [](float ti, P2 a, P2 b) { return ti + std::pow(std::hypot(b.x - a.x, b.y - a.y), 0.5f); };
  const float t0 = 0, t1 = tj(t0, p0, p1), t2 = tj(t1, p1, p2), t3 = tj(t2, p2, p3);
  for (int k = 0; k < n; ++k) {
    const float t = t1 + (t2 - t1) * k / n;
    const P2 a1 = lerp2(p0, p1, t0, t1, t), a2 = lerp2(p1, p2, t1, t2, t), a3 = lerp2(p2, p3, t2, t3, t);
    const P2 b1 = lerp2(a1, a2, t0, t2, t), b2 = lerp2(a2, a3, t1, t3, t);
    out.push_back(lerp2(b1, b2, t1, t2, t));
  }
}

float smooth01(float x) { x = std::min(std::max(x, 0.f), 1.f); return x * x * (3 - 2 * x); }

// small-scale unevenness of a surface at a point (m); ridged kerbs run across the track
// smooth patches a unit across, 0..1
float patch(float x, float y) {
  const float fx = std::floor(x), fy = std::floor(y), u = smooth01(x - fx), v = smooth01(y - fy);
  auto at = [&](int i, int j) {
    uint32_t h = uint32_t(int(fx) + i) * 374761393u + uint32_t(int(fy) + j) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / float(0x1000000);
  };
  return (at(0, 0) * (1 - u) + at(1, 0) * u) * (1 - v) + (at(0, 1) * (1 - u) + at(1, 1) * u) * v;
}

constexpr float kBankTop = 9.f;        // past a stage's cut bank, from the centre line
constexpr float kObstacleCell = 10.f;

float bump(SurfaceType t, float s, float x, float y) {
  const Surface& f = surface(t);
  if (f.bumpAmp <= 0) return 0;
  const float k = 2 * kPi / f.bumpPitch;
  if (t == SurfaceType::Kerb) return f.bumpAmp * (0.5f + 0.5f * std::sin(k * s));
  return f.bumpAmp * 0.5f * (std::sin(k * x) * std::sin(k * 1.13f * y + 1.3f) + 1.f);
}

}  // namespace

float Track::elevation(float s) const {
  if (kind_ == TrackKind::Speedway) return 0.f;
  const float u = 2 * kPi * s / length_;
  if (trail()) {
    auto hills = [&](float at) { const float a = 2 * kPi * at / length_; return hill_ * (5.f * std::sin(a) + 1.5f * std::sin(3 * a + 1.f)) + roll_ * (std::sin(7 * a + 2.f) + 0.35f * std::sin(12 * a + 0.5f)); };
    float z = hills(s);
    if (roll_ > 0.f)  // (liquid gathers where the trail is level)
      for (const TrailPart& p : parts_)
        if (p.pool()) {
          const float mid = 0.5f * (p.s0 + p.s1), off = std::fabs(s - mid) - 0.5f * (p.s1 - p.s0) - 3.f;
          if (off < 24.f) z += (hills(mid) - z) * (1.f - smooth01(off / 24.f));
        }
    return z;
  }  // (its obstacles are its hills)
  if (kind_ == TrackKind::Rally)  // a hillside: ±30 m, with crests and dips
    return 20.f * std::sin(u) + 7.f * std::sin(3 * u + 1.f) + 2.5f * std::sin(11 * u + 2.f) + 1.2f * std::sin(23 * u + 0.5f);
  return 6.f * std::sin(u) + 2.f * std::sin(3 * u + 1.f);  // ±8 m
}

// The road falls across by its bank and either side of its crown (rounded over
// the middle metre or two, as a paver leaves it); past its edges the slope
// eases to the verge's.
float Track::section(const Sample& c, float lat, float& slope) const {
  const float bank = c.bank, crown = c.crown;
  constexpr float w = 1.5f;
  const float side = lat < 0.f ? -1.f : 1.f, al = std::fabs(lat);
  const bool oval = kind_ == TrackKind::Speedway, out = oval && side * outer_ > 0.f;
  const float edge = oval ? (out ? barrierOut_ + 0.5f : half_) : kind_ == TrackKind::Circuit ? half_ + kKerbWidth : half_;
  const float r = std::min(al, edge), q = std::sqrt(r * r + w * w);
  float z = -bank * side * r - crown * (q - w), m = -bank * side - crown * r / q;  // m: slope outward
  if (al > edge) {
    // the verge: level in the end (metres it takes: priors). A speedway's
    // apron turns out of the banking at once; its embankment falls 1 in 2 to
    // the ground
    const float to = !oval ? 0.f : out ? -0.5f : -0.03f, ease = !oval ? 8.f : out ? 0.6f : 0.8f;
    const float d = al - edge, k = std::exp(-d / ease);
    z += to * d + (m - to) * ease * (1.f - k);
    m = to + (m - to) * k;
    if (out) {
      const float ground = -std::fabs(bank) * half_ - 0.1f;
      if (z < ground) { z = ground; m = 0.f; }
    }
    if (oval && !out) {
      // past the apron the infield evens out to one level all round (it fell away at the apron's 3 % for ever)
      const float from = half_ + kApron, w2 = runoff_ - 2.f - from, x = std::clamp((al - from) / w2, 0.f, 1.f);
      const float even = x * x * (3 - 2 * x);
      const float level = kInfield - std::fabs(bank) * half_;  // (the centre line stands that much over the inner edge)
      m = m * (1.f - even) + (level - z) * 6.f * x * (1.f - x) / w2;
      z += (level - z) * even;
    }
    // a stage's ditch: a shoulder, a side slope of about 1 in 3 down (guides
    // ask for 1 in 4 or flatter; a forest road's is steeper), a rounded bottom
    // and the cut bank up to the trees
    const float dt = kind_ == TrackKind::Rally ? c.ditch[lat > 0.f] : 0.f;
    if (dt > 0.f) {
      auto ramp = [&](float from, float w, float h) {
        const float x = std::clamp((d - from) / w, 0.f, 1.f);
        z += dt * h * x * x * (3 - 2 * x);
        m += dt * h * 6.f * x * (1.f - x) / w;
      };
      ramp(0.4f, 1.6f, -kDitchDepth);
      ramp(2.2f, 1.9f, kDitchDepth + 0.35f);
    }
    // a snow road's banks: up over a metre from its edge, then the untouched snow, a little lower
    const float hp = cover_ == Cover::Snow ? c.heap[lat > 0.f] : 0.f;
    if (hp > 0.f) {
      auto ramp = [&](float from, float w, float h) {
        const float x = std::clamp((d - from) / w, 0.f, 1.f);
        z += hp * h * x * x * (3 - 2 * x);
        m += hp * h * 6.f * x * (1.f - x) / w;
      };
      ramp(0.35f, 1.0f, kSnowbank);
      ramp(1.6f, 1.8f, -0.4f * kSnowbank);
    }
  }
  slope = m * side;
  return z;
}

float Track::roadEdge(float s, float side) const {
  if (flat_ || kind_ != TrackKind::Rally) return half_;
  const int m = int(c_.size());
  s = std::fmod(std::fmod(s, length_) + length_, length_);
  const float f = s / length_ * float(m);
  const int i = int(f) % m, k = side > 0.f;
  const float u = f - std::floor(f);
  return half_ + c_[size_t(i)].edge[k] * (1.f - u) + c_[size_t((i + 1) % m)].edge[k] * u;
}

float Track::rutShare(float s) const {
  if (flat_) return 0.f;
  const int m = int(c_.size());
  s = std::fmod(std::fmod(s, length_) + length_, length_);
  return c_[size_t(int(s / length_ * m) % m)].rut / 0.045f;
}

float Track::ditch(float s, float side) const {
  if (flat_) return 0.f;
  const int m = int(c_.size());
  s = std::fmod(std::fmod(s, length_) + length_, length_);
  return c_[size_t(int(s / length_ * m) % m)].ditch[side > 0.f];
}

float Track::snowbank(float s, float side) const {
  if (flat_ || cover_ != Cover::Snow) return 0.f;
  const int m = int(c_.size());
  s = std::fmod(std::fmod(s, length_) + length_, length_);
  return c_[size_t(int(s / length_ * m) % m)].heap[side > 0.f];
}

float Track::dragged(float s, float side) const {
  if (flat_) return 0.f;
  const int m = int(c_.size());
  s = std::fmod(std::fmod(s, length_) + length_, length_);
  return c_[size_t(int(s / length_ * m) % m)].drag[side > 0.f];
}

// Random roughness with ISO 8608's spectrum (displacement power falling as the
// square of the wavenumber): white noise through a first-order filter, the
// usual way to make one, bridged over a tyre's 0.25 m of contact; waves over
// 20 m are the elevation's. Two profiles, half alike, 1.6 m apart
float Track::roughness(float s, float lat) const {
  if (rough_[0].empty()) return 0.f;
  const float f = s / kRoughStep;
  const int n = int(rough_[0].size()), i = int(f), i0 = ((i % n) + n) % n, i1 = (i0 + 1) % n;
  const float u = f - std::floor(f), w = std::clamp(0.5f + lat / 1.6f, 0.f, 1.f);
  const float a = rough_[0][size_t(i0)] * (1 - u) + rough_[0][size_t(i1)] * u, b = rough_[1][size_t(i0)] * (1 - u) + rough_[1][size_t(i1)] * u;
  return a * (1 - w) + b * w;
}

// Two wheel ruts, where the picture shows them (Render.cpp's gravel road), and
// washboard across the road where cars brake: 0.75 m from ridge to ridge
float Track::ruts(const Sample& c, float s, float lat) const {
  float z = 0.f;
  if (c.rut > 0.f && std::fabs(lat) < 1.7f)
    for (int k = 1; k <= 2; ++k) {
      const float x = (lat - ((float(k) - 1.5f) * 1.75f + 0.25f * std::sin(s / 37.f + float(k)))) / 0.24f;
      if (std::fabs(x) < 2.5f) z -= c.rut * std::exp(-x * x);
    }
  if (c.board > 0.f && std::fabs(lat) < half_) z += c.board * std::sin(2 * kPi * s / 0.75f);
  return z;
}

float Track::bank(float s) const {
  if (flat_) return 0.f;
  const int m = int(c_.size());
  s = std::fmod(s, length_);
  if (s < 0) s += length_;
  return c_[size_t(int(s / length_ * m) % m)].bank;
}

Track Track::original() { return layout(0); }
int Track::layouts() { return kNumLayouts; }
Cover Track::layoutCover(int i) { return race::layouts()[std::clamp(i, 0, kNumLayouts - 1)].cover; }
TrackKind Track::layoutKind(int i) { return race::layouts()[std::clamp(i, 0, kNumLayouts - 1)].kind; }
const char* Track::layoutName(int i) { return race::layouts()[std::clamp(i, 0, kNumLayouts - 1)].name; }

Track Track::layout(int index) {
  static std::mutex m;
  static std::map<int, Track> kept;  // (only ever copied from)
  std::lock_guard<std::mutex> l(m);
  index = std::clamp(index, 0, kNumLayouts - 1);
  const auto it = kept.find(index);
  return it != kept.end() ? it->second : kept.emplace(index, made(index)).first->second;
}

Track Track::made(int index) {
  Track t;
  const Layout& lay = race::layouts()[std::clamp(index, 0, kNumLayouts - 1)];
  t.kind_ = lay.kind;
  t.cover_ = lay.cover;
  if (lay.parts) t.parts_ = *lay.parts;
  t.hill_ = lay.hill;
  t.roll_ = lay.roll;
  if (lay.kind == TrackKind::Street) {
    // an 11 m road, a gutter, and the wall (concrete blocks) 0.8 m from the road
    t.half_ = 5.5f;
    t.runoff_ = t.half_ + 0.8f;
    t.barrier_ = t.runoff_;
  } else if (lay.kind == TrackKind::Rally) {
    // a 7.5 m gravel road, a grass verge, and the trees 3 m beyond it (treeLine), which are what stops
    // a car. The barrier is only where the ground ends, behind a thicket no car gets through
    // (Scenery.cpp forestTrees)
    t.half_ = lay.wide > 0.f ? lay.wide : lay.cover == Cover::Earth ? 3.f : lay.cover == Cover::Tarmac ? 3.2f : lay.cover == Cover::Snow ? 3.5f : 3.75f;  // (a hill road's 6.4 m; what the plough leaves)
    t.runoff_ = t.half_ + 1.5f;
    t.barrier_ = 26.f;
  }
  t.runoffOut_ = t.runoff_;
  t.barrierOut_ = t.barrier_;
  if (lay.kind == TrackKind::Speedway) {
    // the wall 0.9 m beyond the racing surface, then the embankment's foot
    t.outer_ = -1.f;  // (it runs counter-clockwise)
    t.barrierOut_ = t.half_ + 0.9f;
    t.runoffOut_ = t.half_ + 18.f;
  }
  const P2* pts = lay.pts;
  const float kLength = lay.length;
  const int n = lay.n;
  std::vector<P2> raw;
  for (int i = 0; i < n; ++i)
    catmull(pts[(i + n - 1) % n], pts[i], pts[(i + 1) % n], pts[(i + 2) % n], 400, raw);
  double L = 0;  // (double: a hundred thousand short steps lose metres in single precision)
  for (size_t i = 0; i < raw.size(); ++i) {
    const P2 a = raw[i], b = raw[(i + 1) % raw.size()];
    L += std::hypot(b.x - a.x, b.y - a.y);
  }
  const float sc = float(kLength / L);
  for (auto& p : raw) { p.x *= sc; p.y *= sc; }

  // resample every metre
  t.length_ = kLength;
  const int m = int(kLength);
  t.c_.resize(m);
  size_t j = 0;
  double acc = 0;  // distance at raw[j]
  for (int i = 0; i < m; ++i) {
    const float s = float(i) * kLength / m;
    while (true) {
      const P2 a = raw[j % raw.size()], b = raw[(j + 1) % raw.size()];
      const float d = std::hypot(b.x - a.x, b.y - a.y);
      if (acc + d >= s || j > 2 * raw.size()) {
        const float u = d > 0 ? float((s - acc) / d) : 0;
        t.c_[i].p = {a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u, 0};
        break;
      }
      acc += d;
      ++j;
    }
    t.c_[i].s = s;
  }
  for (int i = 0; i < m; ++i) {
    Sample& c = t.c_[i];
    c.p.z = t.elevation(c.s);
    const V3 a = t.c_[(i + m - 1) % m].p, b = t.c_[(i + 1) % m].p;
    const float dx = b.x - a.x, dy = b.y - a.y, d = std::hypot(dx, dy);
    c.tx = dx / d; c.ty = dy / d;
  }
  // curvature (+ = turning left) from the heading change over ±10 m
  for (int i = 0; i < m; ++i) {
    const Sample &a = t.c_[(i + m - 10) % m], &b = t.c_[(i + 10) % m];
    float dh = std::atan2(b.ty, b.tx) - std::atan2(a.ty, a.tx);
    while (dh > kPi) dh -= 2 * kPi;
    while (dh < -kPi) dh += 2 * kPi;
    t.c_[i].curv = dh / 20.f;
  }
  // a stage's crests, dips, ditches, ruts and washboard (all this game's own;
  // sizes are priors)
  if (t.kind_ == TrackKind::Rally) {
    auto curvOver = [&](int i, int back, int on) {
      float k = 0;
      for (int j = -back; j <= on; j += 5) k = std::max(k, std::fabs(t.c_[size_t((i + j + 2 * m) % m)].curv));
      return k;
    };
    // jumps: on the straightest stretches, each at least 500 m on from the last.
    // Over a crest curved more than g/v² a car leaves the ground: 1.0 m in 14 m
    // each way does it from 19 m/s, 0.6 m from 24 m/s
    static const float kRise[] = {0.75f, 1.0f, 0.6f, 0.9f, 0.7f};
    for (int i = 250; !t.trail() && i < m - 300 && t.jumps_.size() < 5; i += 5)
      if (curvOver(i, 60, 70) < 1.f / 90.f) {
        t.jumps_.push_back({float(i), kRise[t.jumps_.size()] * (t.cover_ == Cover::Tarmac ? 0.6f : 1.f), t.cover_ == Cover::Tarmac ? 26.f : 14.f});  // (paved over, a crest is eased: 0.6 m in 26 m each way throws a car only from 47 m/s)
        i += 500;
      }
    for (const Jump& j : t.jumps_)
      for (int k = -30; k <= 50; ++k) {
        Sample& c = t.c_[size_t((int(j.s) + k + m) % m)];
        const float x = float(k) / j.half;
        if (std::fabs(x) < 1.f) c.p.z += 0.5f * j.rise * (1.f + std::cos(kPi * x));
        // and the hollow the landings have dug after it
        const float y = (float(k) - 30.f) / 12.f;
        if (t.cover_ != Cover::Tarmac && std::fabs(y) < 1.f) c.p.z -= 0.12f * (1.f + std::cos(kPi * y));
      }
    auto h01 = [](uint32_t a) { a ^= a >> 16; a *= 2246822519u; a ^= a >> 13; a *= 3266489917u; a ^= a >> 16; return float(a & 0xffffff) / float(0x1000000); };
    auto along = [&](int i, float len, uint32_t salt) {  // smooth noise, 0..1, round the lap
      const int n = int(float(m) / len);
      const float f = float(i) / float(m) * float(n);
      const int k = int(f);
      const float u = smooth01(f - float(k));
      return h01(uint32_t(k % n) * 7919u + salt) * (1 - u) + h01(uint32_t((k + 1) % n) * 7919u + salt) * u;
    };
    for (int i = 0; i < m; ++i) {
      Sample& c = t.c_[size_t(i)];
      const float start = std::min(1.f, std::fabs(float(i < m / 2 ? i : i - m)) / 100.f);  // (none at the start line)
      for (int side = 0; side < 2; ++side) c.ditch[side] = start * smooth01((along(i, 90.f, 101u + uint32_t(side)) - 0.42f) / 0.16f);
      // the road's edge: nobody built one. Worn wider where cars run wide or cut the inside of a
      // bend, grown over elsewhere, held in by a ditch (all priors)
      for (int side = 0; side < 2; ++side) {
        const float in = (side == 1) == (c.curv > 0.f) ? smooth01((std::fabs(c.curv) - 1.f / 120.f) * 60.f) : 0.f;
        const float e = 1.0f * (along(i, 38.f, 401u + uint32_t(side)) - 0.35f) + 0.5f * (along(i, 9.f, 431u + uint32_t(side)) - 0.5f) + 0.7f * in;
        c.edge[side] = std::clamp(e, -0.4f, 1.3f - 0.9f * c.ditch[side]);
      }
      c.rut = start * 0.045f * smooth01((along(i, 70.f, 311u) - 0.25f) / 0.5f);
      // washboard over the 45 m before a tight bend
      const float before = curvOver(i, 0, 5), next = curvOver(i + 25, 0, 25);
      c.board = start * (before < 1.f / 60.f && next > 1.f / 35.f ? 0.010f : 0.f);
      if (t.trail()) {
        c.board = 0.f;
        c.rut *= 0.6f;
        c.ditch[0] = c.ditch[1] = 0.f;
      } else if (t.cover_ == Cover::Tarmac) {
        // paved: no ruts, no washboard, an edge that only frays; cars cut the inside of its bends and drag the verge on to it
        c.rut = c.board = 0.f;
        for (int side = 0; side < 2; ++side) {
          c.edge[side] = 0.16f * (along(i, 9.f, 431u + uint32_t(side)) - 0.5f);
          const float in = (side == 1) == (c.curv > 0.f) ? smooth01((std::fabs(c.curv) - 1.f / 140.f) * 110.f) : 0.f;
          c.drag[side] = start * in * (0.35f + 0.65f * along(i, 23.f, 521u + uint32_t(side)));
        }
      } else if (t.cover_ == Cover::Snow) {
        // ploughed: a straight edge, a bank along it, no ditch to be seen
        c.board = 0.f;
        c.rut *= 0.4f;
        for (int side = 0; side < 2; ++side) {
          c.ditch[side] = 0.f;
          c.edge[side] = 0.5f * (along(i, 31.f, 401u + uint32_t(side)) - 0.5f);
          c.heap[side] = start * (0.55f + 0.45f * along(i, 27.f, 541u + uint32_t(side)));
        }
      }
    }
    for (int pass = 0; pass < 2; ++pass)  // eased in over a few metres
      for (int i = 0; i < m; ++i) {
        Sample& c = t.c_[size_t(i)];
        c.board = 0.5f * c.board + 0.25f * (t.c_[size_t((i + m - 1) % m)].board + t.c_[size_t((i + 1) % m)].board);
      }
  }
  // the surface's roughness
  if (lay.rough > 0.f) {
    const int n = int(kLength / kRoughStep);
    uint32_t x = 2463534242u + uint32_t(index) * 7919u;
    auto white = [&]() {  // unit variance, near enough normal
      float sum = 0;
      for (int k = 0; k < 6; ++k) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; sum += float(x >> 8) / float(1u << 24); }
      return (sum - 3.f) * 1.41421f;
    };
    const float step = 2 * kPi * 0.1f * std::sqrt(0.5f * lay.rough * kRoughStep), keep = 1.f - 2 * kPi * 0.05f * kRoughStep;
    float z[2] = {0, 0};
    std::vector<float> raw[2];
    for (auto& v : raw) v.resize(size_t(n));
    for (int i = -400; i < n; ++i) {
      const float both = white();
      for (int k = 0; k < 2; ++k) {
        z[k] = z[k] * keep + step * (0.7071f * both + 0.7071f * white());
        if (i >= 0) raw[k][size_t(i)] = z[k];
      }
    }
    const int join = int(20.f / kRoughStep);  // the lap's end meets its start
    for (int k = 0; k < 2; ++k) {
      for (int i = 0; i < join; ++i) {
        const float u = float(i) / float(join);
        raw[k][size_t(n - join + i)] = raw[k][size_t(n - join + i)] * (1 - u) + raw[k][0] * u;
      }
      t.rough_[k].resize(size_t(n));
      for (int i = 0; i < n; ++i) t.rough_[k][size_t(i)] = (raw[k][size_t((i + n - 1) % n)] + raw[k][size_t(i)] + raw[k][size_t((i + 1) % n)]) / 3.f;
    }
  }
  // the banking: in proportion to the curvature up to the layout's most, at
  // 150 m radius, rolled in and out over about 50 m; what crown is left
  // where the road does not already fall across
  if (t.kind_ == TrackKind::Speedway) {
    for (Sample& c : t.c_) {
      c.bank = speedway().bank(c.s);
      c.p.z += c.bank * t.half_;  // (pivoted on its lower edge)
    }
  } else {
    std::vector<float> e(static_cast<size_t>(m)), f(e);
    for (int i = 0; i < m; ++i) e[size_t(i)] = lay.bank * std::clamp(t.c_[i].curv * 150.f, -1.f, 1.f);
    for (int pass = 0; pass < 2; ++pass) {
      for (int i = 0; i < m; ++i) {
        float sum = 0;
        for (int k = -12; k <= 12; ++k) sum += e[size_t((i + k + m) % m)];
        f[size_t(i)] = sum / 25.f;
      }
      std::swap(e, f);
    }
    for (int i = 0; i < m; ++i) {
      t.c_[i].bank = e[size_t(i)];
      t.c_[i].crown = std::max(lay.crown - std::fabs(e[size_t(i)]), 0.f);
    }
  }
  // kerbs on the inside of corners tighter than 250 m (and outside under 120 m),
  // gravel on the outside under 120 m; each spread ±15 m along the track
  std::vector<float> rmin(m);
  for (int i = 0; i < m; ++i) {
    float best = 1e9f;
    for (int k = -15; k <= 15; ++k) best = std::min(best, 1.f / std::max(std::fabs(t.c_[(i + k + m) % m].curv), 1e-6f));
    rmin[i] = best;
  }
  for (int i = 0; i < m; ++i) {
    Sample& c = t.c_[i];
    const bool circuit = t.kind_ == TrackKind::Circuit;
    c.kerbIn = circuit && rmin[i] < 250.f;
    c.kerbOut = c.gravel = circuit && rmin[i] < 120.f;
  }
  // each trap's bed comes up to its full unevenness over 8 m from its ends
  constexpr int kEase = 8;
  auto trapped = [&](int i, int k) { const Sample& c = t.c_[size_t((i + m) % m)]; return c.gravel && (c.curv > 0) != (k == 1); };
  for (int i = 0; i < m; ++i)
    for (int k = 0; k < 2; ++k) {
      int d = 0;
      while (d < kEase && trapped(i - d, k) && trapped(i + d, k)) ++d;
      t.c_[size_t(i)].trap[k] = smooth01(float(d) / kEase);
      while (float(d) < kTrapRound && trapped(i - d, k) && trapped(i + d, k)) ++d;
      t.c_[size_t(i)].trapEnd[k] = float(d);
    }

  t.step_ = 0.f;
  for (size_t i = 0; i < t.c_.size(); ++i) {
    const V3 a = t.c_[i].p, b = t.c_[(i + 1) % t.c_.size()].p;
    t.step_ = std::max(t.step_, std::hypot(b.x - a.x, b.y - a.y));
  }
  t.step_ = t.step_ * 1.001f + 1e-4f;  // (never short by rounding)
  t.at_.clear();
  for (const Sample& c : t.c_) t.at_.push_back({c.p.x, c.p.y});
  // nearest-sample grid
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (const auto& c : t.c_) { x0 = std::min(x0, c.p.x); y0 = std::min(y0, c.p.y); x1 = std::max(x1, c.p.x); y1 = std::max(y1, c.p.y); }
  const float pad = 60.f;
  t.gx0_ = x0 - pad; t.gy0_ = y0 - pad;
  t.gw_ = int((x1 - x0 + 2 * pad) / t.cell_) + 1;
  t.gh_ = int((y1 - y0 + 2 * pad) / t.cell_) + 1;
  t.grid_.assign(size_t(t.gw_) * t.gh_, 0);
  for (int gy = 0; gy < t.gh_; ++gy)
    for (int gx = 0; gx < t.gw_; ++gx) {
      const float cx = t.gx0_ + (gx + 0.5f) * t.cell_, cy = t.gy0_ + (gy + 0.5f) * t.cell_;
      int best = 0;
      float bd = 1e30f;
      for (int i = 0; i < m; i += 2) {
        const float d = (t.c_[i].p.x - cx) * (t.c_[i].p.x - cx) + (t.c_[i].p.y - cy) * (t.c_[i].p.y - cy);
        if (d < bd) { bd = d; best = i; }
      }
      t.grid_[size_t(gy) * t.gw_ + gx] = best;
    }
  // the pit lane, on the infield side (the loop's winding: counter-clockwise, left)
  if (t.kind_ == TrackKind::Circuit || t.kind_ == TrackKind::Speedway) {
    double area = 0;
    for (int i = 0; i < m; i += 10) {
      const V3 a = t.c_[i].p, b = t.c_[(i + 10) % m].p;
      area += double(a.x) * b.y - double(b.x) * a.y;
    }
    t.pit_.exists = true;
    t.pit_.side = area > 0 ? 1.f : -1.f;
    t.pit_.inner = t.half_ + kKerbWidth + 3.f;
    t.pit_.outer = t.pit_.inner + 6.f;
    t.pit_.from = kLength - 330.f;
    t.pit_.limit = 40.f;
    t.pit_.to = index == 0 ? 160.f : index == 1 ? 190.f : t.pit_.limit;
    t.pit_.paved = std::max(t.runoff_, t.pit_.outer);
  }
  if (t.kind_ == TrackKind::Rally) {
    // (the same for every copy of the layout; worked out from the cross-section alone)
    static std::mutex mu;
    static std::map<int, std::shared_ptr<const Terrain>> floors;
    std::lock_guard<std::mutex> l(mu);
    std::shared_ptr<const Terrain>& f = floors[index];
    if (!f) f = std::make_shared<const Terrain>(t);
    t.floor_ = f;
  }
  t.buildStrips();
  return t;
}

float Track::trapEnd(float s, float lat) const {
  if (flat_ || kind_ != TrackKind::Circuit) return 0.f;
  const int m = int(c_.size());
  const float f = std::fmod(std::fmod(s, length_) + length_, length_) / length_ * float(m);
  const int i = int(f) % m, k = lat > 0.f;
  const float u = f - std::floor(f);
  return c_[size_t(i)].trapEnd[k] * (1.f - u) + c_[size_t((i + 1) % m)].trapEnd[k] * u;
}

float Track::trapFrom(float end) const {
  const float q = 1.f - std::clamp(end / kTrapRound, 0.f, 1.f);
  return half_ + (runoff_ - kTrapFoot - half_) * (1.f - std::sqrt(1.f - q * q));
}

bool Track::inPitLane(float s, float lat) const {
  if (!pit_.exists) return false;
  // (metres past its start; the shader's pitDepth has the same outline)
  const float l = lat * pit_.side, len = std::fmod(pit_.to - pit_.from + length_, length_);
  float x = std::fmod(s - pit_.from + 2.f * length_, length_);
  if (x > 0.5f * (length_ + len)) x -= length_;
  const float out = std::max(-x, x - len);  // how far out along a taper
  if (out < 0.f) return l >= pit_.inner && l <= pit_.outer + (pit_.paved - pit_.outer) * std::min(-out / 20.f, 1.f);
  if (out < kPitTaper) return l >= pit_.inner - (pit_.inner - half_) * std::min(out / 30.f, 1.f) && l <= pit_.outer - (pit_.outer - half_) * out / kPitTaper;
  return false;
}

Track Track::flat(SurfaceType type, float kerbAtX, float water) {
  Track t;
  t.flatWater_ = water;
  t.flat_ = true;
  t.flatType_ = type;
  t.kerbAtX_ = kerbAtX;
  t.length_ = 1e6f;
  return t;
}

int Track::nearest(float x, float y) const {
  const int m = int(at_.size());
  int gx = std::min(std::max(int((x - gx0_) / cell_), 0), gw_ - 1);
  int gy = std::min(std::max(int((y - gy0_) / cell_), 0), gh_ - 1);
  const int start = grid_[size_t(gy) * gw_ + gx];
  int best = start;
  float bd = 1e30f;
  // the nearest is no farther than the start: a sample much farther than that has none nearer within
  // (the difference / the longest gap) of it, so those are stepped over. The answer is the full scan's
  const float far = std::hypot(at_[start][0] - x, at_[start][1] - y) + 0.01f, far2 = far * far;
  for (int k = -40; k <= 40; ++k) {
    int i = start + k;
    if (i < 0) i += m; else if (i >= m) i -= m;
    const float dx = at_[i][0] - x, dy = at_[i][1] - y, d = dx * dx + dy * dy;
    if (d < bd) { bd = d; best = i; }
    if (d > far2) k += int((std::sqrt(d) - far) / step_);
  }
  return best;
}

namespace {
// an obstacle's height over the trail at (s, lat); half: the trail's half width
float shapeOf(const TrailPart& p, float s, float lat, float half) {
  const float al = std::fabs(lat), in = s - p.s0, on = p.s1 - s;
  auto ends = [&](float w) { return smooth01(in / w) * smooth01(on / w); };
  const float beside = smooth01((half + 3.5f - al) / 3.f);
  const float hard = p.easy == 0.f ? 1.f : 1.f - 0.6f * smooth01((p.easy * lat + 0.3f) / 1.6f);  // (the gentler line: 0.4 of the size, a prior)
  switch (p.kind) {
    case TrailPart::Whoops: return beside * ends(4.f) * p.size * std::sin(2 * kPi * in / 6.f);
    case TrailPart::Twister: return beside * ends(4.f) * p.size * std::sin(2 * kPi * in / 6.4f) * std::tanh(lat / 0.5f);  // (a hump under one wheel, a hollow under the other)
    case TrailPart::Climb: {
      const float up = 1.5f * p.size / p.grade;  // (a smooth rise is half as steep again at its middle)
      return p.size * smooth01(in / up) * smooth01(on / (1.5f * up)) * smooth01((half + 15.f - al) / 14.f);
    }
    case TrailPart::Rocks: {
      float z = 0.f;
      const float cell = 1.25f, fx = std::floor(s / cell), fy = std::floor(lat / cell);
      for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j) {
          auto h = [&](float k) { const float v = std::sin((fx + float(i)) * 127.1f + (fy + float(j)) * 311.7f + k * 74.7f) * 43758.547f; return v - std::floor(v); };
          const float r = 0.32f + 0.26f * h(1.f), x = (s / cell - fx - float(i) - 0.2f - 0.6f * h(2.f)) * cell, y = (lat / cell - fy - float(j) - 0.2f - 0.6f * h(3.f)) * cell;
          const float d2 = (x * x + y * y) / (r * r);
          if (h(4.f) < 0.72f && d2 < 1.f) z = std::max(z, p.size * (0.45f + 0.55f * h(5.f)) * std::sqrt(1.f - d2 * d2));
        }
      return z * hard * beside * ends(2.f);
    }
    case TrailPart::Gullies: {
      float z = 0.f;
      int k = 0;
      for (float at = 6.f; at < p.s1 - p.s0 - 3.f; at += 9.f, ++k) {
        const float d = ((in - at) + (k % 2 ? 0.8f : -0.8f) * lat) * 0.78f / 0.5f;
        z -= p.size * std::exp(-d * d);
      }
      return z * hard * beside;
    }
    case TrailPart::SideSlope: {
      const float k = ends(14.f) * p.size;  // (level again a few metres out)
      return k * std::copysign(std::min(al, half) + 3.f * (1.f - std::exp(-std::max(al - half, 0.f) / 3.f)), lat) * smooth01((half + 15.f - al) / 11.f);
    }
    case TrailPart::Step: return hard * beside * p.size * std::clamp(in / 0.22f, 0.f, 1.f) * smooth01(on / 5.f);
    case TrailPart::Sand: return beside * ends(5.f) * p.size * std::sin(2 * kPi * in / 8.f + 0.4f * lat);
    case TrailPart::Mud: {
      float z = 0.f;
      for (float c : {-0.86f, 0.86f}) { const float x = (lat - c) / 0.36f; z -= p.size * std::exp(-x * x); }
      return z * ends(5.f);
    }
    case TrailPart::Bog: {
      // (its bottom wallowed out by those before, in holes a few metres long and two ruts)
      const float a = 0.6f + 0.4f * std::sin(0.8f * lat + p.s0), b = 0.6f + 0.4f * std::sin(0.7f * lat + p.s1);
      const float holes = 0.80f + 0.14f * std::sin(0.9f * s + 0.5f * lat) + 0.06f * std::sin(2.3f * s - 1.1f * lat);
      return -p.size * (1.f - 0.55f * (1.f - hard)) * holes * smooth01((in - a) / 5.f) * smooth01((on - b) / 5.f) * smooth01((half + 4.f + 0.6f * std::sin(0.6f * s) - al) / 3.4f);
    }
    case TrailPart::Ford: {
      // (its shores wander, by up to 1.6 m)
      const float a = 0.8f + 0.5f * std::sin(0.75f * lat + p.s0) + 0.3f * std::sin(1.9f * lat + 2.f), b = 0.8f + 0.5f * std::sin(0.67f * lat + p.s1) + 0.3f * std::sin(2.1f * lat + 1.f);
      const float c = 0.5f * std::sin(0.55f * s) + 0.3f * std::sin(1.4f * s + 1.f);
      return -p.size * smooth01((in - a) / 9.5f) * smooth01((on - b) / 9.5f) * smooth01((half + 5.2f + c - al) / 4.2f);
    }
  }
  return 0.f;
}
constexpr float kFordDry = 0.40f;  // the banks stand this far over a ford's water
constexpr float kBogDry = 0.08f;   // and over a bog's mud
float dry(const TrailPart& p) { return p.kind == TrailPart::Bog ? kBogDry : kFordDry; }
}  // namespace

float Track::along(float s) const {
  const int m = int(c_.size());
  const float f = s / length_ * float(m), u = f - std::floor(f);
  const int i = int(f) % m;
  return c_[size_t(i)].p.z + (c_[size_t((i + 1) % m)].p.z - c_[size_t(i)].p.z) * u;
}
float Track::fordLevel(const TrailPart& p) const { return std::min(along(p.s0), along(p.s1)) - dry(p); }
float Track::shaped(const TrailPart& p, float s, float lat) const {
  const float z = shapeOf(p, s, lat, half_);
  // (a ford's bed lies level, whatever the trail does: its water does)
  return p.pool() ? z * (p.size + along(s) - fordLevel(p) - dry(p)) / p.size : z;
}

TrackHit Track::query(float x, float y) const {
  TrackHit h = ground(x, y);
  if (!trail()) return h;
  for (const TrailPart& p : trailParts()) {
    if (h.s <= p.s0 || h.s >= p.s1) continue;
    const float e = 0.04f, z = shaped(p, h.s, h.lateral);
    const float ds = (shaped(p, h.s + e, h.lateral) - shaped(p, h.s - e, h.lateral)) / (2 * e);
    const float dl = (shaped(p, h.s, h.lateral + e) - shaped(p, h.s, h.lateral - e)) / (2 * e);
    const Sample& c = c_[size_t(h.s / length_ * float(c_.size())) % c_.size()];
    const V3 n = h.normal * (1.f / std::max(h.normal.z, 0.2f));
    h.height += z;
    h.normal = norm(V3{n.x - ds * c.tx + dl * c.ty, n.y - ds * c.ty - dl * c.tx, 1.f});
    if (p.kind == TrailPart::Ford && std::fabs(h.lateral) < half_ + 6.f) h.water = std::max(fordLevel(p) - h.height, 0.f);
    if (p.kind == TrailPart::Bog && std::fabs(h.lateral) < half_ + 6.f && (h.bog = std::max(fordLevel(p) - h.height, 0.f)) > 0.02f) { h.type = SurfaceType::Mud; h.stage = false; }
    if (std::fabs(h.lateral) < half_ + 3.f) {
      const float in = std::min(h.s - p.s0, p.s1 - h.s);
      const SurfaceType was = h.type;
      const bool on = std::fabs(h.lateral) < half_ + 0.8f;
      if (p.kind == TrailPart::Sand && on && in > 2.f) h.type = SurfaceType::Sand;
      if (p.kind == TrailPart::Mud && on && in > 2.f) h.type = SurfaceType::Mud;
      if (p.kind == TrailPart::Rocks && z > 0.03f) h.type = SurfaceType::Rock;
      if (p.kind == TrailPart::Step && h.s - p.s0 < 1.2f) h.type = SurfaceType::Rock;
      if (h.type != was) h.stage = false;  // (its own surface, not the trail's)
    }
  }
  return h;
}

TrackHit Track::ground(float x, float y) const {
  TrackHit h = section(x, y);
  // beyond a stage's banks its ground runs into the forest floor, uneven with roots and hollows (a
  // prior: 12 cm from the highest to the lowest, a few metres apart)
  if (!floor_ || std::fabs(h.lateral) <= kBankTop) return h;
  auto ground = [&](const TrackHit& q, float px, float py) {
    const float k = smooth01((std::fabs(q.lateral) - kBankTop) / 12.f);  // (the floor's grid is coarse: up to 4 m under a crest)
    return q.height + (floor_->height(px, py) + 0.12f * (patch(px / 2.7f, py / 2.7f) - 0.5f) - q.height) * k;
  };
  const float e = 0.25f, z = ground(h, x, y);
  h.normal = norm(V3{(z - ground(section(x + e, y), x + e, y)) / e, (z - ground(section(x, y + e), x, y + e)) / e, 1.f});
  h.height = z;
  return h;
}

void Track::setObstacles(std::vector<Obstacle> o) {
  obstacles_ = std::move(o);
  obstacleCells_.clear();
  for (size_t i = 0; i < obstacles_.size(); ++i) {
    const Obstacle& b = obstacles_[i];
    const float r = kObstacleReach;
    for (int gx = int(std::floor((b.x - r) / kObstacleCell)); gx <= int(std::floor((b.x + r) / kObstacleCell)); ++gx)
      for (int gy = int(std::floor((b.y - r) / kObstacleCell)); gy <= int(std::floor((b.y + r) / kObstacleCell)); ++gy)
        obstacleCells_[(long long)gx * (1LL << 32) ^ (gy & 0xffffffffLL)].push_back(int(i));
  }
}

const std::vector<int>& Track::obstaclesNear(float x, float y) const {
  static const std::vector<int> none;
  if (obstacles_.empty()) return none;
  const int gx = int(std::floor(x / kObstacleCell)), gy = int(std::floor(y / kObstacleCell));
  const auto it = obstacleCells_.find((long long)gx * (1LL << 32) ^ (gy & 0xffffffffLL));
  return it == obstacleCells_.end() ? none : it->second;
}

TrackHit Track::section(float x, float y) const {
  TrackHit h;
  if (flat_) {
    h.water = flatWater_;
    h.s = x; h.lateral = y;
    h.type = flatType_;
    h.inward = {0, y > 0 ? -1.f : 1.f, 0};
    if (kerbAtX_ >= 0 && x >= kerbAtX_ && x < kerbAtX_ + kKerbWidth) {
      h.type = SurfaceType::Kerb;
      // a raised strip with ramped edges
      const float u = std::min(x - kerbAtX_, kerbAtX_ + kKerbWidth - x);
      h.height = kKerbHeight * smooth01(u / 0.15f) + bump(SurfaceType::Kerb, x, x, y);
    } else {
      h.height = bump(h.type, x, x, y);
    }
    return h;
  }
  const int m = int(c_.size());
  const int i = nearest(x, y);
  // project onto the segment either side of the nearest sample
  float s = c_[i].s, lat = 0;
  {
    const Sample& c = c_[i];
    const float dx = x - c.p.x, dy = y - c.p.y;
    const float along = dx * c.tx + dy * c.ty;
    lat = -dx * c.ty + dy * c.tx;
    s = c.s + along;
    if (s < 0) s += length_;
    if (s >= length_) s -= length_;
  }
  h.s = s;
  h.lateral = lat;
  const float fi = s / length_ * m;
  const int i0 = int(fi) % m, i1 = (i0 + 1) % m;
  const float u = fi - std::floor(fi);
  const Sample &a = c_[i0], &b = c_[i1];
  const float zc = a.p.z + (b.p.z - a.p.z) * u;
  const float ds = length_ / m;
  float acrossA, acrossB;
  const float xa = section(a, lat, acrossA), xb = section(b, lat, acrossB);
  const float cross = xa + (xb - xa) * u, across = acrossA + (acrossB - acrossA) * u;
  // (a metre along the centre line is less on the inside of a bend)
  const float slope = (b.p.z - a.p.z + xb - xa) / (ds * std::max(1.f - a.curv * lat, 0.3f));
  const float tx = a.tx, ty = a.ty;
  h.inward = lat > 0 ? V3{ty, -tx, 0} : V3{-ty, tx, 0};

  // which side is the inside of the corner (curv > 0: turning left, inside is +lat)
  const float curv = a.curv;
  const bool insideSide = (curv > 0) == (lat > 0);
  const float al = std::fabs(lat);
  float rise = 0, bumps = -1.f;
  const float trapAt = a.gravel ? trapFrom(a.trapEnd[lat > 0.f] * (1.f - u) + b.trapEnd[lat > 0.f] * u) : 0.f;  // (where a trap's stones begin)
  if (kind_ == TrackKind::Rally) {
    // road and verge run into each other over a metre or so, in patches
    const int k = lat > 0.f;
    const float edge = half_ + a.edge[k] + (b.edge[k] - a.edge[k]) * u;
    h.stage = true;
    h.verge = smooth01(al + 0.5f * (patch(x / 0.9f, y / 0.9f) - 0.5f) - edge + 0.5f);
    // loosened stone is thrown to the edge, water runs there, and both to the ditch's bottom; a
    // little of each lies in the ruts
    const float g = (al - edge - 0.25f) / 0.6f, d = (al - half_ - 2.1f) / 0.9f;
    h.soft = std::max((0.55f + 0.45f * a.ditch[k]) * std::exp(-g * g), a.ditch[k] * std::exp(-d * d));
    for (int r = 1; r <= 2; ++r) {
      const float q = (lat - ((float(r) - 1.5f) * 1.75f + 0.25f * std::sin(s / 37.f + float(r)))) / 0.4f;
      h.soft = std::max(h.soft, 0.35f * a.rut / 0.045f * std::exp(-q * q));
    }
    if (cover_ == Cover::Tarmac) {
      // a paved road has an edge; what is loose on it lies where the inside of a bend is cut, thinning out over
      // its first metre and a half
      h.verge = smooth01((al + 0.25f * (patch(x / 0.5f, y / 0.5f) - 0.5f) - edge) / 0.25f + 0.5f);
      const float in = (edge - al) / 0.9f;
      h.soft = in > 0.f ? a.drag[k] * std::exp(-in * in) * (0.5f + 0.5f * patch(x / 0.8f, y / 0.8f)) : h.soft * h.verge;
    } else if (cover_ == Cover::Snow) {
      h.soft = 0.f;
    }
    const SurfaceType road = roadSurface(), off = vergeSurface();
    h.type = h.verge < 0.5f ? road : al <= runoff_ || off == SurfaceType::DeepSnow ? off : SurfaceType::Wall;
    bumps = 0.3f * bump(road, s, x, y) * (1.f - h.verge) + bump(off, s, x, y) * h.verge;
  } else if (al <= half_) {
    h.type = roadSurface();
  } else if (al <= half_ + kKerbWidth && (insideSide ? a.kerbIn : a.kerbOut)) {
    h.type = SurfaceType::Kerb;
    const float e = std::min(al - half_, half_ + kKerbWidth - al);
    rise = kKerbHeight * smooth01(e / 0.15f);
  } else if (kind_ == TrackKind::Speedway && al <= (lat * outer_ > 0.f ? barrierOut_ : half_ + kApron)) {
    h.type = SurfaceType::Tarmac;  // (out to the wall; the apron)
  } else if (al <= runoff_ && lat * outer_ <= 0.f && inPitLane(s, lat) && !(a.gravel && !insideSide && al > std::max(pit_.outer, trapAt))) {  // (the bays give way to a trap)
    h.type = SurfaceType::Tarmac;
  } else if (al <= runoff_ && lat * outer_ <= 0.f) {
    h.type = kind_ == TrackKind::Street ? SurfaceType::Tarmac  // the gutter
             : insideSide && a.kerbIn && al <= half_ + kBonded ? SurfaceType::Painted
             : (!insideSide && a.gravel && al >= trapAt) ? (al <= half_ + kBonded ? SurfaceType::Bonded : SurfaceType::Gravel) : SurfaceType::Grass;
  } else {
    h.type = SurfaceType::Wall;
    h.tyres = !insideSide && a.gravel;
  }
  // (a stage's own ruts and roughness take most of the place of the plain bumps)
  h.height = zc + cross + rise + (bumps >= 0.f ? bumps : bump(h.type, s, x, y)) + roughness(s, lat);
  if (kind_ == TrackKind::Rally) h.height += ruts(a, s, lat);
  h.normal = norm(V3{-slope * tx + across * ty, -slope * ty - across * tx, 1.f});
  if (h.type == SurfaceType::Gravel) {
    // the bed lies unevenly deep: swells some 9 m and 4 m across, up to 11 cm from the mean (a prior), level
    // where it meets the glued strip and the ground beyond
    const float k = (a.trap[lat > 0.f] * (1.f - u) + b.trap[lat > 0.f] * u) * smooth01((al - std::max(half_ + kBonded, trapAt)) / 2.f) * smooth01((runoff_ - al) / 2.f);
    if (k > 0.f) {
      auto bed = [&](float px, float py) { return 0.18f * (patch(px / 9.f, py / 9.f) - 0.5f) + 0.05f * (patch(px / 3.7f + 5.f, py / 3.7f) - 0.5f); };
      const float z = bed(x, y), e = 0.25f;
      h.height += k * z;
      h.normal = norm(h.normal - V3{k * (bed(x + e, y) - z) / e, k * (bed(x, y + e) - z) / e, 0.f});
    }
  }
  return h;
}

V3 Track::centre(float s) const {
  if (flat_) return {s, 0, 0};
  const int m = int(c_.size());
  s = std::fmod(s, length_);
  if (s < 0) s += length_;
  const float fi = s / length_ * m;
  const int i0 = int(fi) % m, i1 = (i0 + 1) % m;
  const float u = fi - std::floor(fi);
  V3 p = c_[i0].p + (c_[i1].p - c_[i0].p) * u;
  if (trail())
    for (const TrailPart& q : trailParts())
      if (s > q.s0 && s < q.s1) p.z += shaped(q, s, 0.f);
  return p;
}

float Track::heading(float s) const {
  if (flat_) return 0;
  const int m = int(c_.size());
  s = std::fmod(s, length_);
  if (s < 0) s += length_;
  const int i = int(s / length_ * m) % m;
  return std::atan2(c_[i].ty, c_[i].tx);
}

V3 Track::startPos() const { return centre(flat_ ? 0.f : length_ - 60.f); }
float Track::startHeading() const { return heading(flat_ ? 0.f : length_ - 60.f); }

void Track::buildStrips() {
  // lateral edges, right (−) to left (+)
  const float pi = pit_.inner, po = pit_.outer;
  // (more of them where the section bends: the crown, and the verges' easing)
  const float k = half_ + kKerbWidth;
  std::vector<float> edges;
  auto both = [&](std::initializer_list<float> v) { for (float x : v) { edges.push_back(x); edges.push_back(-x); } };
  edges.push_back(0.f);
  both({1.5f, 3.f, half_});
  if (kind_ == TrackKind::Circuit) both({k, half_ + kBonded, pi, 0.5f * (pi + po), po, 0.5f * (po + runoff_), runoff_});
  else if (kind_ == TrackKind::Speedway) {
    for (float x : {barrierOut_, barrierOut_ + 0.5f, barrierOut_ + 1.3f, barrierOut_ + 4.f, barrierOut_ + 8.f, barrierOut_ + 12.f, barrierOut_ + 16.f, barrierOut_ + 20.f}) edges.push_back(outer_ * x);
    for (float x : {half_ + 0.4f, half_ + 1.f, half_ + 2.f, pi, half_ + kApron, po, runoff_}) edges.push_back(-outer_ * x);
  } else if (kind_ == TrackKind::Rally) both({half_ + 0.4f, half_ + 0.9f, half_ + 1.4f, half_ + 2.f, half_ + 2.6f, half_ + 3.2f, half_ + 4.1f, kBankTop, 10.f, 11.f, 12.5f, 14.5f, 17.f, 20.f, 23.f, barrier_, barrier_ + 3.f});
  else both({runoff_});
  if (kind_ == TrackKind::Speedway) edges.push_back(-outer_ * 0.5f * (po + runoff_));
  if (trail()) for (float x = 0.25f; x < half_ + 3.6f; x += 0.25f) both({x});  // (its rocks and ruts)
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  const int ne = int(edges.size());
  strips_.assign(size_t(ne - 1), {});
  strips_.front().wall = -1;
  strips_.back().wall = 1;
  if (kind_ == TrackKind::Speedway)
    for (int e = 0; e + 1 < ne; ++e) {
      if (outer_ < 0.f && edges[size_t(e)] == -barrierOut_) { strips_.front().wall = 0; strips_[size_t(e)].wall = -1; }
      if (outer_ > 0.f && edges[size_t(e + 1)] == barrierOut_) { strips_.back().wall = 0; strips_[size_t(e)].wall = 1; }
    }
  auto stepAt = [&](float s) {
    if (trail())
      for (const TrailPart& p : trailParts())
        if (s >= p.s0 - 2.1f && s < p.s1) return p.kind == TrailPart::Climb || p.kind == TrailPart::SideSlope ? 1.f : p.kind == TrailPart::Rocks || p.kind == TrailPart::Step ? 0.2f : 0.5f;
    return 2.f;
  };
  // (the last row at the lap's very end, where the first is: stopped short of it, a stretch was missing across the road)
  for (float s = 0, next = 0; s >= 0.f; s = s >= length_ ? -1.f : next > length_ - 0.05f ? length_ : next) {
    next = s + stepAt(s);
    const V3 c = centre(s);
    const float hd = heading(s);
    const V3 left{-std::sin(hd), std::cos(hd), 0};
    // on the inside of a tight corner the run-off is cut back to 0.9 of the
    // radius, so the mesh doesn't fold over itself
    const float cv = c_[size_t(s / length_ * c_.size()) % c_.size()].curv;
    const float inLimit = kind_ != TrackKind::Speedway && std::fabs(cv) > 1e-6f ? 0.9f / std::fabs(cv) : 1e9f;
    for (int e = 0; e + 1 < ne; ++e) {
      Strip& st = strips_[e];
      for (float off : {edges[e], edges[e + 1]}) {
        const bool inside = (off > 0) == (cv > 0);
        const float o = inside ? std::copysign(std::min(std::fabs(off), std::max(inLimit, half_ + kKerbWidth)), off) : off;
        const V3 p = c + left * o;
        TrackHit h = query(p.x, p.y);
        if (kind_ == TrackKind::Rally) {
          // the mesh is the road's top: tyres sink into its ruts. Its outer edge
          // goes down under the forest floor
          h.height -= ruts(c_[size_t(h.s / length_ * c_.size()) % c_.size()], h.s, h.lateral);
          if (std::fabs(off) > barrier_ + 2.f) h.height -= 1.2f;
        }
        st.pos.push_back({p.x, p.y, h.height});
        st.nrm.push_back(h.normal);
        st.lat.push_back(o);
        st.s.push_back(s);
      }
      const V3 mid = (st.pos[st.pos.size() - 2] + st.pos.back()) * 0.5f;
      st.type.push_back(query(mid.x, mid.y).type);
    }
  }
}

}  // namespace race
