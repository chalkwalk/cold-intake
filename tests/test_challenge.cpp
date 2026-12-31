#include <doctest/doctest.h>
#include "Challenge.h"
#include <filesystem>
#include <set>

using namespace race;

TEST_CASE("the_days_challenge_is_fair_and_varied") {
  CHECK(dayNumber(1970, 1, 1) == 0);
  CHECK(dayNumber(2000, 3, 1) == 11017);
  CHECK(dayNumber(2026, 12, 30) == 20817);
  std::set<std::string> cars;
  int wet = 0, last = -1;
  const int64_t from = 8 * 2600;
  for (int64_t round = 0; round < 50; ++round) {
    std::set<int> places;
    for (int64_t k = 0; k < 8; ++k) {
      const Challenge c = challengeOf(from + 8 * round + k);
      CAPTURE(round); CAPTURE(k); CAPTURE(c.car);
      CHECK(c.track != last);
      last = c.track;
      places.insert(c.track); cars.insert(c.car); wet += c.weather == 2;
      CHECK(std::filesystem::exists(std::string(ES_SOUND_DIR) + "/presets/" + c.car + ".json"));
      CHECK(setupFits(raceSpecFor(c.car), Setup(c.setup)));
      CHECK(Track::layoutCover(c.track) != Cover::Earth);
      const auto back = challengeFrom(challengeText(c));
      REQUIRE(back);
      CHECK(back->same(c));
    }
    CHECK(places.size() == 8);
  }
  CHECK(cars.size() == 10);
  CHECK(wet > 40); CHECK(wet < 140);
}

TEST_CASE("the_days_challenge_is_the_same_in_every_copy") {
  // (one written down: should it change, copies of the game already out would drive another lap that day)
  CHECK(challengeText(challengeOf(dayNumber(2027, 1, 1))) == "0.i4_na.1.1700.0");
}

TEST_CASE("a_challenge_survives_its_link_and_a_damaged_one_is_refused") {
  Challenge c;
  c.track = 2; c.car = "i6"; c.setup = 1; c.hour = 15.5f; c.beat = 83.417f;
  CHECK(challengeText(c) == "2.i6.1.1550.0.8342");
  const auto back = challengeFrom(challengeText(c));
  REQUIRE(back);
  CHECK(back->same(c));
  CHECK(back->beat == doctest::Approx(83.42f));
  for (const char* bad : {"", "2", "2.i6.1.1550", "2.i6.1.1550.0.8342.1", "99.i6.1.1550.0", "2..1.1550.0", "2.i6.9.1550.0", "2.i6.1.2500.0", "2.i6.1.1550.7", "2.i6.1.-5.0", "2.../../x.1.1550.0", "2.i6.1.1550.99999999999"})
    CHECK_FALSE(challengeFrom(bad));
}
