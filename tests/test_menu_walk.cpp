#include <doctest/doctest.h>
#include "MenuWalk.h"

using namespace race;

TEST_CASE("up_and_down_reach_every_row_of_the_menu_and_come_round") {
  const std::vector<int> rows{4, 8, 3, 5};
  MenuWalk w;
  for (int p = 0; p < 4; ++p)
    for (int r = 0; r < rows[size_t(p)]; ++r, w.move(1, rows)) { CHECK(w.page() == p); CHECK(w.row() == r); }
  CHECK(w.page() == 0); CHECK(w.row() == 0);
  w.move(-1, rows);
  CHECK(w.page() == 3); CHECK(w.row() == 4);
  w.move(-5, rows);
  CHECK(w.page() == 2); CHECK(w.row() == 2);
}

TEST_CASE("a_section_opens_at_its_first_row_and_sections_come_round") {
  const std::vector<int> rows{4, 8, 3, 5};
  MenuWalk w;
  w.move(2, rows);
  w.turn(1, rows);
  CHECK(w.page() == 1); CHECK(w.row() == 0);
  w.turn(-2, rows);
  CHECK(w.page() == 3);
  w.open(1, 7);
  w.keepWithin({4, 6, 3, 5});
  CHECK(w.row() == 5);
}
