#include "Daylight.h"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace race {
namespace {
constexpr float kDeg = 3.14159265f / 180.f;
float smooth(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

// Light from the clear sky on level ground (lux) against the sun's elevation,
// interpolated in log. In daylight, the diffuse part of a clear sky (10-20 klux
// with the sun high; less as it sinks). At and after sunset the figures
// usually quoted for the whole illuminance (Bond & Henderson, "The Conquest of
// Darkness", 1963, as the US Naval Observatory gives them): ~400 lux at sunset,
// 3.4 lux at the end of civil twilight (-6°), 0.008 lux at the end of nautical
// twilight (-12°). Below, starlight and sky glow.
float skyLux(float el) {
  static const float E[][2] = {{-18.f, 0.002f}, {-12.f, 0.008f}, {-6.f, 3.4f}, {-3.f, 50.f}, {0.f, 400.f},
                               {2.f, 1500.f},   {5.f, 4500.f},   {10.f, 8000.f}, {30.f, 13000.f},
                               {57.f, 15000.f}, {90.f, 17000.f}};
  const int n = int(sizeof(E) / sizeof(E[0]));
  if (el <= E[0][0]) return E[0][1];
  for (int i = 1; i < n; ++i)
    if (el <= E[i][0]) {
      const float t = (el - E[i - 1][0]) / (E[i][0] - E[i - 1][0]);
      return std::exp(std::log(E[i - 1][1]) + t * (std::log(E[i][1]) - std::log(E[i - 1][1])));
    }
  return E[n - 1][1];
}
// a moon and the sky glow of nearby towns: the night never goes darker (a prior)
constexpr float kNightFloorLux = 0.02f;
// optical depth of the clear air at 650, 550 and 450 nm: Rayleigh scattering
// (Bucholtz 1995: 0.050, 0.098, 0.225) and a light aerosol load (0.1 at 550 nm,
// Angstrom exponent 1.3)
const V3 kTau{0.050f + 0.081f, 0.098f + 0.100f, 0.225f + 0.130f};
// the sun's light outside the air, as horizontal illuminance at zenith (lux)
constexpr float kSolarLux = 1.28e5f;
}  // namespace

void solarPosition(float hour, float latDeg, float declDeg, float& elevation, float& azimuth) {
  const float H = 15.f * (hour - 12.f) * kDeg, phi = latDeg * kDeg, d = declDeg * kDeg;
  const float sinEl = std::sin(phi) * std::sin(d) + std::cos(phi) * std::cos(d) * std::cos(H);
  elevation = std::asin(std::clamp(sinEl, -1.f, 1.f)) / kDeg;
  azimuth = std::atan2(-std::sin(H) * std::cos(d), std::cos(phi) * std::sin(d) - std::sin(phi) * std::cos(d) * std::cos(H)) / kDeg;
  if (azimuth < 0.f) azimuth += 360.f;
}

float airMass(float el) {
  el = std::max(el, -5.f);
  return 1.f / (std::sin(std::max(el, 0.f) * kDeg) + 0.50572f * std::pow(el + 6.07995f, -1.6364f));
}

// the circuits' north: the default hour's sun where it always was, (0.45, 0.3) in plan
static float northTurn() {
  float el0, az0;
  solarPosition(kDefaultHour, kLatitudeDeg, kDeclinationDeg, el0, az0);
  return std::atan2(0.45f, 0.3f) / kDeg - az0;
}

V3 skyDirection(float raDeg, float decDeg, float hour) {
  // (as solarPosition for a body whose hour angle is this)
  const float hourAngle = 15.f * (hour - 12.f) + 90.f - raDeg;
  float el, az;
  solarPosition(12.f + hourAngle / 15.f, kLatitudeDeg, decDeg, el, az);
  const float a = (az + northTurn()) * kDeg, e = el * kDeg;
  return {std::sin(a) * std::cos(e), std::cos(a) * std::cos(e), std::sin(e)};
}

V3 moonDirection(float hour) { return skyDirection(270.f, -20.f, hour); }

std::vector<Star> loadStars(const std::string& path) {
  std::vector<Star> out;
  std::ifstream f(path);
  Star s;
  while (f >> s.dir.x >> s.dir.y >> s.mag >> s.bv) out.push_back(s);
  return out;
}

Daylight daylightAt(float hour) {
  Daylight d;
  d.hour = hour;
  solarPosition(hour, kLatitudeDeg, kDeclinationDeg, d.elevation, d.azimuth);
  float el0, az0;
  solarPosition(kDefaultHour, kLatitudeDeg, kDeclinationDeg, el0, az0);
  const float az = (d.azimuth + northTurn()) * kDeg, el = d.elevation * kDeg;
  d.sunDir = {std::sin(az) * std::cos(el), std::cos(az) * std::cos(el), std::sin(el)};
  // through the air: Beer-Lambert along the air mass, against the default hour's;
  // gone as the disc sets
  const float m = airMass(d.elevation), m0 = airMass(el0);
  const float up = smooth(-0.6f, 0.4f, d.elevation);
  d.sunColour = V3{std::exp(-kTau.x * (m - m0)), std::exp(-kTau.y * (m - m0)), std::exp(-kTau.z * (m - m0))} * up;
  const float sky = std::max(skyLux(d.elevation), kNightFloorLux);
  d.skyLevel = sky / skyLux(el0);
  d.dusk = smooth(22.f, 2.f, d.elevation);
  const float sunLux = kSolarLux * std::exp(-kTau.y * m) * std::max(std::sin(el), 0.f) * up;
  d.lux = sunLux + sky;
  // a full moon square on gives 0.27 lux outside the air, a mean one's (the sun 128 klux)
  d.moonDir = moonDirection(hour);
  const float me = std::asin(d.moonDir.z) / kDeg, mm = airMass(me), over = smooth(0.f, 2.f, me) * 0.27f / kSolarLux;
  d.moonColour = V3{std::exp(-kTau.x * (mm - m0)), std::exp(-kTau.y * (mm - m0)), std::exp(-kTau.z * (mm - m0))} * over;
  return d;
}

float exposureFor(float lux) {
  // a camera's automatic exposure, held back (power 0.75) so night still looks
  // like night, and limited as a real one is (a prior)
  static const float day = daylightAt(kDefaultHour).lux;
  return std::clamp(std::pow(day / std::max(lux, 1e-3f), 0.75f), 1.f, 10000.f);
}

float overcastLift(float lux) {
  static const float day = daylightAt(kDefaultHour).lux;
  // (from the hold-back of 0.75 to nearly all of it, 0.97, by day; fading out through dusk)
  return std::pow(day / std::clamp(lux, 1.f, day), 0.22f * smooth(500.f, 8000.f, lux));
}

}  // namespace race
