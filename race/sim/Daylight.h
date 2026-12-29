#pragma once
// The light of a chosen hour: where the sun is, how much of it gets through the
// air and in what colour, how bright the sky is, and the exposure a camera (or
// an eye) adapted to the scene would use. For a temperate summer day: 52°N at
// the June solstice, local solar time; the circuits' north turned so that the
// default hour puts the sun where it always was.
#include "vehicle/RaceCar.h"  // V3
#include <string>
#include <vector>

namespace race {

struct Daylight {
  float hour = 13.5f;
  float elevation = 0, azimuth = 0;  // degrees; azimuth from north through east
  V3 sunDir{0, 0, 1};                // towards the sun, world frame (z up)
  V3 sunColour{1, 1, 1};             // the sun's light against the default hour's
  float skyLevel = 1;                // the sky's brightness against the default hour's
  float dusk = 0;                    // 0 high sun .. 1 sunset and twilight: warm horizon, deep zenith
  float lux = 0;                     // natural light on level ground, lux (sun + sky)
  V3 moonDir{0, 0, -1};              // towards the moon
  V3 moonColour{0, 0, 0};            // its light in sunColour's unit, as measured (some millionths; nothing below the horizon)
};

constexpr float kDefaultHour = 13.5f;
constexpr float kLatitudeDeg = 52.f, kDeclinationDeg = 23.44f;

// solar elevation and azimuth (degrees) at local solar time `hour`
void solarPosition(float hour, float latDeg, float declDeg, float& elevation, float& azimuth);
// where a star stands over the circuits at local solar time `hour` on the same night (the June solstice, when the sun is
// at right ascension 6 h): right ascension and declination in degrees, J2000
V3 skyDirection(float raDeg, float decDeg, float hour);
// the moon: full, so opposite the sun (at the solstice right ascension 18 h, and 3.4 degrees off the sun's own path: it strays
// up to 5): up from dusk to dawn, and low, 18 degrees at midnight
V3 moonDirection(float hour);
struct Star { V3 dir; float mag, bv; };  // (dir: at right ascension and declination in degrees until placed: x, y)
std::vector<Star> loadStars(const std::string& path);
// relative air mass along the sun's path (Kasten & Young 1989)
float airMass(float elevationDeg);
// the light at `hour`
Daylight daylightAt(float hour);
// the exposure for a scene lit by `lux` on the ground (natural plus artificial):
// 1 by day, rising as the light falls
float exposureFor(float lux);
// what cloud by day adds to it (1: nothing)
float overcastLift(float lux);
// how far one sees through falling snow (m): `amount` 1 is moderate snow by the weather services' table (down to half a mile;
// light snow is three quarters and more: here 2 km at 0.4)
inline float snowSight(float amount) { return amount >= 1.f ? 800.f : 800.f / (amount > 0.05f ? amount : 0.05f); }

}  // namespace race
