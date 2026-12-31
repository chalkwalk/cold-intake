// The card at a race's end (RaceEnd.h)
#include <doctest/doctest.h>
#include "RaceEnd.h"
using namespace race;

TEST_CASE("a_races_end_says_the_place_and_the_gap_to_the_car_ahead") {
  const RaceEnd e = raceEnd(200.f, {{"A", 190.f}, {"B", 198.5f}, {"C", 203.f}, {"D", -1.f}}, FieldLevel::Amateur);
  CHECK(e.place == 3);
  CHECK(e.of == 5);
  CHECK(e.who == "B");
  CHECK(e.gap == doctest::Approx(1.5f));
  const RaceEnd won = raceEnd(180.f, {{"A", 190.f}, {"B", 185.f}}, FieldLevel::Amateur);
  CHECK(won.place == 1);
  CHECK(won.who == "B");
  CHECK(won.gap == doctest::Approx(5.f));
  const RaceEnd far = raceEnd(180.f, {stillOut("A", 190.f, 3800.f, 4000.f), {"B", -1.f}}, FieldLevel::Amateur);
  CHECK(far.about);
  CHECK(far.gap == doctest::Approx(20.f));
  CHECK(far.place == 1);
  CHECK(raceEnd(180.f, {{"A", -1.f}, {"B", -1.f}}, FieldLevel::Pro).pace == 0.f);  // (nobody home to measure by)
}

TEST_CASE("the_drivers_proposed_are_those_of_the_players_own_pace") {
  for (int i = 0; i < kFieldLevels; ++i) {
    const FieldLevel l = FieldLevel(i);
    CHECK(levelAt(Field::levelPace(l)) == l);
    // as fast as the pros, whoever the others were
    const float ref = 180.f, theirs = ref * Field::levelPace(l);
    CHECK(levelAt(raceEnd(ref, {{"A", theirs * 1.01f}, {"B", theirs * 0.99f}}, l).pace) == FieldLevel::Pro);
  }
  CHECK(levelAt(1.6f) == FieldLevel::Novice);
  CHECK(levelAt(0.9f) == FieldLevel::Pro);
}

TEST_CASE("ordinals") {
  CHECK(ordinal(1) == "1st"); CHECK(ordinal(2) == "2nd"); CHECK(ordinal(3) == "3rd"); CHECK(ordinal(8) == "8th"); CHECK(ordinal(11) == "11th"); CHECK(ordinal(22) == "22nd");
}
