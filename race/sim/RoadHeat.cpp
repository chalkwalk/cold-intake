#include "RoadHeat.h"
#include "Daylight.h"
#include "vehicle/TyreHeat.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace race {
namespace {

constexpr float kPi = 3.14159265f;
constexpr int kPerHour = 10;

// coldest before dawn (4 h), warmest in the afternoon (15 h), a half cosine each way
float airAt(float hour) {
  const float h = hour < 4.f ? hour + 24.f : hour;
  const float x = h < 15.f ? (h - 4.f) / 11.f : 1.f + (h - 15.f) / 13.f;  // 0 coldest, 1 warmest, 2 coldest again
  return 15.25f - 4.75f * std::cos(kPi * x);
}

struct Day { std::array<float, 24 * kPerHour + 1> roadC; };

Day dayWith(float share) {
  constexpr float k = 1.4f, rhoC = 2.1e6f, absorbed = 0.88f, emits = 0.93f, sigma = 5.67e-8f;  // W/mK, J/m3K
  constexpr float wind = 14.f;  // W/m2K: a light breeze
  constexpr int n = 20;
  constexpr float dz = 0.02f, dt = 60.f;  // to 0.4 m down, below which a day is hardly felt
  std::array<float, n> T;
  T.fill(24.f);
  Day d{};
  for (int day = 0; day < 12; ++day)
    for (int m = 0; m < 24 * 60; ++m) {
      const float hour = float(m) / 60.f, air = airAt(hour);
      if (m % (60 / kPerHour) == 0) d.roadC[size_t(m / (60 / kPerHour))] = T[0];
      float up = 0, az = 0;
      solarPosition(hour, kLatitudeDeg, kDeclinationDeg, up, az);
      const float sun = share * std::max(910.f * std::sin(up * kPi / 180.f) - 30.f, 0.f);
      const float Ts = T[0] + 273.15f, Ta = air + 273.15f;
      const float sky = 0.80f + 0.20f * (1.f - share);  // (a clear sky glows as 0.8 of a black one at the air's temperature, a cloud's foot as nearly all)
      const float in = absorbed * sun + emits * sigma * (sky * Ta * Ta * Ta * Ta - Ts * Ts * Ts * Ts) + wind * (air - T[0]);
      std::array<float, n> next = T;
      next[0] += dt / (rhoC * 0.5f * dz) * (in - k * (T[0] - T[1]) / dz);
      for (int i = 1; i + 1 < n; ++i) next[size_t(i)] += dt * k / (rhoC * dz * dz) * (T[size_t(i - 1)] - 2.f * T[size_t(i)] + T[size_t(i + 1)]);
      next[n - 1] = next[n - 2];
      T = next;
    }
  d.roadC.back() = d.roadC[0];
  return d;
}

float at(const Day& d, float hour) {
  const float x = (hour - 24.f * std::floor(hour / 24.f)) * kPerHour;
  const size_t i = std::min(size_t(x), d.roadC.size() - 2);
  return d.roadC[i] + (x - float(i)) * (d.roadC[i + 1] - d.roadC[i]);
}

struct Found { float share; Day day; };
const Found& found() {
  static const Found f = [] {
    float lo = 0.f, hi = 1.f;
    for (int i = 0; i < 12; ++i) {
      const float mid = 0.5f * (lo + hi);
      (at(dayWith(mid), kDefaultHour) < kRoadC ? lo : hi) = mid;
    }
    return Found{0.5f * (lo + hi), dayWith(0.5f * (lo + hi))};
  }();
  return f;
}

}  // namespace

float sunShare() { return found().share; }

AirAndRoad summerDay(float hour) {
  hour -= 24.f * std::floor(hour / 24.f);
  // (at the default hour exactly what the tyres were set up at)
  return {airAt(hour) - airAt(kDefaultHour) + kAirC, at(found().day, hour) - at(found().day, kDefaultHour) + kRoadC};
}

}  // namespace race
