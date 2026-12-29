#include "SkyTable.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace race {
namespace {

constexpr double kPi = 3.14159265358979;
constexpr int kN = 16;  // 400, 420 .. 700 nm
using Spec = std::array<double, kN>;
constexpr double kGround = 6360.0, kTop = 6460.0;  // km
constexpr double kAirH = 8.0, kHazeH = 1.2;        // km over which each thins by e
constexpr double kHazeG = 0.76, kHazeWhite = 0.92;  // how far forward haze scatters, and the share it does not swallow (priors, for clean country air)
constexpr double kAlbedo = 0.2;                     // of the country round about
constexpr double kSolarKlux = 128.0;                // as Daylight.cpp
// sunlight outside the air, W/m2/nm (the standard air-mass-zero spectrum, rounded), and ozone's cross-section, 1e-25 m2 (Chappuis band, rounded)
constexpr double kSun[kN] = {1.60, 1.70, 1.85, 2.05, 2.05, 1.93, 1.86, 1.87, 1.83, 1.83, 1.77, 1.70, 1.61, 1.54, 1.47, 1.40};
constexpr double kOzone[kN] = {0.0, 0.01, 0.1, 0.35, 0.7, 1.2, 1.8, 2.9, 3.9, 4.6, 5.1, 3.9, 2.9, 2.1, 1.4, 0.87};
constexpr double kOzoneColumn = 8.07e22;  // 300 Dobson units

double wave(int i) { return 0.40 + 0.02 * i; }  // um

// CIE 1931 observer (Wyman, Sloan and Shirley 2013, their fit of several lobes)
void observer(double nm, double& x, double& y, double& z) {
  auto g = [&](double m, double a, double b) { const double t = (nm - m) / (nm < m ? a : b); return std::exp(-0.5 * t * t); };
  x = 1.056 * g(599.8, 37.9, 31.0) + 0.362 * g(442.0, 16.0, 26.7) - 0.065 * g(501.1, 20.4, 26.2);
  y = 0.821 * g(568.8, 46.9, 40.5) + 0.286 * g(530.9, 16.3, 31.1);
  z = 1.217 * g(437.0, 11.8, 36.0) + 0.681 * g(459.0, 26.0, 13.8);
}

struct Air {
  Spec air, haze, ozone;  // scattering at the ground, scattering and swallowing, and swallowing in the layer's middle (1/km)
  Air() {
    for (int i = 0; i < kN; ++i) {
      const double um = wave(i);
      air[size_t(i)] = 0.098 * std::pow(0.55 / um, 4.08) / kAirH;  // Bucholtz 1995: 0.098 straight up at 550 nm
      haze[size_t(i)] = 0.100 * std::pow(0.55 / um, 1.3) / kHazeH;  // (as Daylight.cpp)
      ozone[size_t(i)] = kOzone[i] * 1e-25 * kOzoneColumn / 15.0;  // a layer 30 km deep, thinning evenly from 25 km up
    }
  }
};
const Air& air() { static const Air a; return a; }

struct Thick { double a, h, o; };
Thick thick(double km) { return {std::exp(-km / kAirH), std::exp(-km / kHazeH), std::max(0.0, 1.0 - std::fabs(km - 25.0) / 15.0)}; }
double lost(int i, const Thick& t) { return air().air[size_t(i)] * t.a + air().haze[size_t(i)] * t.h + air().ozone[size_t(i)] * t.o; }

// from radius r along a line whose upward cosine there is mu: how far to a shell (< 0: never)
double reach(double r, double mu, double shell) {
  const double d = r * r * (mu * mu - 1.0) + shell * shell;
  if (d < 0.0) return -1.0;
  return shell > r ? -r * mu + std::sqrt(d) : (mu < 0.0 ? -r * mu - std::sqrt(d) : -1.0);
}

// what is left of light that has come in through the air to radius r
Spec left(double r, double mu) {
  Spec out{};
  if (reach(r, mu, kGround) > 0.0) return out;
  const double way = reach(r, mu, kTop);
  Thick sum{0, 0, 0};
  constexpr int kSteps = 24;
  for (int k = 0; k < kSteps; ++k) {
    const double u0 = double(k) / kSteps, u1 = double(k + 1) / kSteps, t = 0.5 * (u0 * u0 + u1 * u1) * way, ds = (u1 * u1 - u0 * u0) * way;
    const Thick h = thick(std::sqrt(r * r + t * t + 2.0 * r * mu * t) - kGround);
    sum.a += h.a * ds; sum.h += h.h * ds; sum.o += h.o * ds;
  }
  for (int i = 0; i < kN; ++i) out[size_t(i)] = std::exp(-lost(i, sum));
  return out;
}

struct Table {
  double sinEl;
  static constexpr int kHeights = 40;
  std::array<Spec, kHeights> sun, many;  // by height: the sun's light left there, and light already scattered (per steradian, for a sun of 1)
  static double km(int j) { const double u = double(j) / (kHeights - 1); return 99.0 * u * u; }
  static void between(const std::array<Spec, kHeights>& a, double h, Spec& out) {
    const double u = std::sqrt(std::clamp(h / 99.0, 0.0, 1.0)) * (kHeights - 1);
    const int j = std::min(int(u), kHeights - 2);
    for (size_t i = 0; i < size_t(kN); ++i) out[i] = a[size_t(j)][i] * (1.0 - (u - j)) + a[size_t(j) + 1][i] * (u - j);
  }

  // along a line of sight: once-scattered light (the phases given), the rest if asked, and what gets through
  void look(double r, double mu, double phaseAir, double phaseHaze, bool more, Spec& got, Spec& through, Spec* again = nullptr) const {
    const double down = reach(r, mu, kGround), way = down > 0.0 ? down : reach(r, mu, kTop);
    got.fill(0.0); through.fill(1.0);
    if (again) again->fill(0.0);
    constexpr int kSteps = 32;
    for (int k = 0; k < kSteps; ++k) {
      const double u0 = double(k) / kSteps, u1 = double(k + 1) / kSteps, t = 0.5 * (u0 * u0 + u1 * u1) * way, ds = (u1 * u1 - u0 * u0) * way;
      const double h = std::sqrt(r * r + t * t + 2.0 * r * mu * t) - kGround;
      const Thick th = thick(std::max(h, 0.0));
      Spec s, m;
      between(sun, h, s);
      if (more) between(many, h, m);
      for (size_t i = 0; i < size_t(kN); ++i) {
        const double sa = air().air[i] * th.a, sh = kHazeWhite * air().haze[i] * th.h, all = std::max(lost(int(i), th), 1e-12);
        const double step = std::exp(-all * ds), share = through[i] * (1.0 - step) / all;
        got[i] += share * (s[i] * (sa * phaseAir + sh * phaseHaze) + (more ? m[i] * (sa + sh) : 0.0));
        if (again) (*again)[i] += share * (sa + sh);
        through[i] *= step;
      }
    }
    if (down > 0.0)  // the ground, lit by the sun
      for (size_t i = 0; i < size_t(kN); ++i) got[i] += through[i] * kAlbedo / kPi * sun[0][i] * std::max(sinEl, 0.0);
  }

  explicit Table(double sinElevation) : sinEl(sinElevation) {
    for (int j = 0; j < kHeights; ++j) sun[size_t(j)] = left(kGround + km(j) + 1e-3, sinEl);
    // light scattered twice and more, taken as coming evenly from all sides (Hillaire 2020): each order the same share of the last
    for (int j = 0; j < kHeights; ++j) {
      Spec second{}, share{};
      constexpr int kDirs = 24;
      for (int k = 0; k < kDirs; ++k) {
        const double mu = -1.0 + 2.0 * (k + 0.5) / kDirs;
        Spec got, through, again;
        look(kGround + km(j) + 1e-3, mu, 0.25 / kPi, 0.25 / kPi, false, got, through, &again);
        for (size_t i = 0; i < size_t(kN); ++i) { second[i] += got[i] / kDirs; share[i] += again[i] / kDirs; }
      }
      for (size_t i = 0; i < size_t(kN); ++i) many[size_t(j)][i] = second[i] / (1.0 - share[i]);
    }
  }
};

V3 colour(const Spec& s) {  // linear sRGB; a green of 1 for a kilolux (or kcd/m2) of white
  double X = 0, Y = 0, Z = 0, all = 0;
  for (int i = 0; i < kN; ++i) {
    double x, y, z;
    observer(1000.0 * wave(i), x, y, z);
    X += kSun[i] * s[size_t(i)] * x; Y += kSun[i] * s[size_t(i)] * y; Z += kSun[i] * s[size_t(i)] * z;
    all += kSun[i] * y;
  }
  const double k = kSolarKlux / all;
  X *= k; Y *= k; Z *= k;
  return {float(3.2406 * X - 1.5372 * Y - 0.4986 * Z), float(-0.9689 * X + 1.8758 * Y + 0.0415 * Z), float(0.0557 * X - 0.2040 * Y + 1.0570 * Z)};
}

}  // namespace

SkyTable skyTable(float sunElevationDeg) {
  const double el = double(sunElevationDeg) * kPi / 180.0, se = std::sin(el), ce = std::cos(el);
  const Table t(se);
  SkyTable out;
  out.at.resize(size_t(SkyTable::kAcross) * SkyTable::kUp);
  // the game's white: the sun's own light at its default hour (57 degrees up)
  static const V3 noon = [] { const V3 c = colour(left(kGround + 1e-3, std::sin(57.0 * kPi / 180.0))); return c * (1.f / (0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z)); }();
  for (int j = 0; j < SkyTable::kUp; ++j) {
    const double u = (j + 0.5) / SkyTable::kUp, mu = u * u, c = std::sqrt(1.0 - mu * mu);
    for (int k = 0; k < SkyTable::kAcross; ++k) {
      const double az = kPi * (k + 0.5) / SkyTable::kAcross, cg = mu * se + c * ce * std::cos(az);
      const double pa = 3.0 / (16.0 * kPi) * (1.0 + cg * cg), g2 = kHazeG * kHazeG;
      const double ph = 3.0 / (8.0 * kPi) * (1.0 - g2) * (1.0 + cg * cg) / ((2.0 + g2) * std::pow(1.0 + g2 - 2.0 * kHazeG * cg, 1.5));
      Spec got, through;
      t.look(kGround + 0.05, std::max(mu, 1e-3), pa, ph, true, got, through);
      V3 v = colour(got);
      v = {std::max(v.x, 0.f) / noon.x, std::max(v.y, 0.f) / noon.y, std::max(v.z, 0.f) / noon.z};
      out.at[size_t(j) * SkyTable::kAcross + size_t(k)] = v;
      // (dmu = 2 u du, both halves round)
      out.level = out.level + v * float(mu * 2.0 * u / SkyTable::kUp * 2.0 * kPi / SkyTable::kAcross);
    }
  }
  return out;
}

V3 SkyTable::look(V3 d, V3 sun) const {
  const float u = std::sqrt(std::clamp(d.z, 0.f, 1.f)) * kUp - 0.5f;
  const float l = std::hypot(d.x, d.y) * std::hypot(sun.x, sun.y);
  const float a = std::acos(std::clamp(l > 1e-6f ? (d.x * sun.x + d.y * sun.y) / l : 1.f, -1.f, 1.f)) / float(kPi) * kAcross - 0.5f;
  const int j = std::clamp(int(std::floor(u)), 0, kUp - 2), k = std::clamp(int(std::floor(a)), 0, kAcross - 2);
  const float fu = std::clamp(u - float(j), 0.f, 1.f), fa = std::clamp(a - float(k), 0.f, 1.f);
  auto v = [&](int jj, int kk) { return at[size_t(jj) * kAcross + size_t(kk)]; };
  return (v(j, k) * (1 - fa) + v(j, k + 1) * fa) * (1 - fu) + (v(j + 1, k) * (1 - fa) + v(j + 1, k + 1) * fa) * fu;
}

}  // namespace race
