#include <doctest/doctest.h>
#include "Daylight.h"
#include <cmath>
#include <string>

using namespace race;

TEST_CASE("solar_position_at_52_north_in_june") {
  float el, az;
  // noon: 90 - latitude + declination, due south
  solarPosition(12.f, 52.f, 23.44f, el, az);
  CHECK(el == doctest::Approx(61.44f).epsilon(0.002));
  CHECK(az == doctest::Approx(180.f).epsilon(0.002));
  // sunrise near 03:45 solar time (day length ~16.5 h at 52 N), in the north-east
  solarPosition(3.75f, 52.f, 23.44f, el, az);
  CHECK(std::fabs(el) < 1.5f);
  CHECK(az > 40.f);
  CHECK(az < 60.f);
  // afternoon: the west side
  solarPosition(17.f, 52.f, 23.44f, el, az);
  CHECK(az > 180.f);
}

TEST_CASE("default_hour_keeps_the_old_sun") {
  const Daylight d = daylightAt(kDefaultHour);
  const V3 old = norm(V3{0.45f, 0.3f, 0.84f});
  CHECK(dot(d.sunDir, old) > 0.999f);
  CHECK(d.sunColour.y == doctest::Approx(1.f));
  CHECK(d.skyLevel == doctest::Approx(1.f));
  CHECK(exposureFor(d.lux) == doctest::Approx(1.f));
}

TEST_CASE("the_eye_makes_up_for_cloud_by_day_but_leaves_the_night_alone") {
  const float day = daylightAt(kDefaultHour).lux, cloudy = 0.2f * day;
  CHECK(overcastLift(day) == doctest::Approx(1.f));
  // what is seen of a cloudy noon: most of a clear one's brightness, not all
  const float seen = exposureFor(cloudy) * overcastLift(cloudy) * cloudy / day;
  CHECK(seen > 0.85f);
  CHECK(seen < 1.f);
  CHECK(overcastLift(100.f) == doctest::Approx(1.f));
  // darker outside is never brighter in the picture
  for (float lux = 0.5f; lux < 0.9f * day; lux *= 1.1f)
    CHECK(exposureFor(lux) * overcastLift(lux) * lux <= exposureFor(1.1f * lux) * overcastLift(1.1f * lux) * 1.1f * lux);
}

TEST_CASE("low_sun_is_dimmer_and_redder_and_night_is_dark") {
  const Daylight noon = daylightAt(12.f), evening = daylightAt(19.5f), dusk = daylightAt(20.8f), night = daylightAt(23.5f);
  CHECK(evening.elevation > 0.f);
  CHECK(evening.elevation < 12.f);
  CHECK(evening.sunColour.y < noon.sunColour.y);
  CHECK(evening.sunColour.x / evening.sunColour.z > 2.f * noon.sunColour.x / noon.sunColour.z);
  CHECK(dusk.elevation < 0.f);
  CHECK(dusk.sunColour.y == 0.f);
  CHECK(dusk.lux < 400.f);
  CHECK(night.lux < 0.1f);
  CHECK(night.dusk == doctest::Approx(1.f));
  // the exposure opens as the light fails, within a camera's range
  CHECK(exposureFor(dusk.lux) > exposureFor(evening.lux));
  CHECK(exposureFor(night.lux) <= 10000.f);
  // air mass ~38 at the horizon (Kasten & Young)
  CHECK(airMass(0.f) == doctest::Approx(38.f).epsilon(0.05));
}

TEST_CASE("the_stars_and_the_moon_stand_where_an_almanac_has_them") {
  auto up = [](V3 d) { return std::asin(d.z) * 57.29578f; };
  // the pole star keeps the latitude's height all night; Vega culminates at 90 - 52 + 38.8 degrees when the sidereal time
  // is its right ascension, 18.6 h, which at the June solstice is 0.6 h after midnight
  for (float h : {21.f, 23.f, 2.f}) CHECK(up(skyDirection(37.95f, 89.26f, h)) == doctest::Approx(52.f).epsilon(0.02));
  CHECK(up(skyDirection(279.23f, 38.78f, 24.61f)) == doctest::Approx(76.8f).epsilon(0.01));
  // the sun itself, at right ascension 6 h, is where daylightAt has it
  for (float h : {9.f, 13.5f, 20.f}) {
    const V3 a = skyDirection(90.f, 23.44f, h), b = daylightAt(h).sunDir;
    CHECK(len(a - b) < 0.01f);
    CHECK(dot(moonDirection(h), b) < -0.99f);  // (full)
  }
  const std::vector<Star> stars = loadStars(std::string(ES_SOURCE_DIR) + "/race/assets/stars.txt");
  REQUIRE(stars.size() > 3000);
  CHECK(stars[0].mag == doctest::Approx(-1.46f));  // Sirius, the brightest
}

TEST_CASE("a_full_moon_lights_the_night_and_only_the_night") {
  CHECK(len(daylightAt(13.5f).moonColour) == 0.f);
  const Daylight n = daylightAt(24.f);
  CHECK(n.moonDir.z == doctest::Approx(std::sin(18.f / 57.29578f)).epsilon(0.02));
  CHECK(n.moonColour.y > 5e-7f);  // (some 0.1 lux square on, against the sun's 100,000)
  CHECK(n.moonColour.y < 4e-6f);
  CHECK(n.moonColour.x > n.moonColour.z);  // low, it reddens
}

TEST_CASE("snow_shortens_sight_as_the_weather_services_table_has_it") {
  CHECK(race::snowSight(1.f) > 400.f); CHECK(race::snowSight(1.f) < 1207.f);  // moderate: a quarter to three quarters of a mile
  CHECK(race::snowSight(0.4f) >= 1207.f);                                      // light: more
}
