#include <doctest/doctest.h>
#include "MenuWalk.h"

using namespace race;

// (the owner, 2026-12-28: down past the last row turned the page, though the pages stand side by side)
TEST_CASE("up_and_down_stay_in_a_section_and_come_round_by_its_name") {
  const std::vector<int> rows{4, 8, 3, 5};
  MenuWalk w;
  CHECK(w.onNames());
  for (int p = 0; p < 4; ++p) {
    CHECK(w.page() == p);
    for (int r = 0; r < rows[size_t(p)]; ++r) { w.move(1, rows); CHECK(w.page() == p); CHECK(w.row() == r); }
    w.move(1, rows);
    CHECK(w.onNames());
    w.move(-1, rows);
    CHECK(w.row() == rows[size_t(p)] - 1);
    w.move(1, rows);
    w.turn(1, rows);
    CHECK(w.onNames());
  }
  CHECK(w.page() == 0);
}

TEST_CASE("a_section_opens_at_its_first_row_and_sections_come_round") {
  const std::vector<int> rows{4, 8, 3, 5};
  MenuWalk w;
  w.move(2, rows);
  CHECK(w.row() == 1);
  w.turn(1, rows);
  CHECK(w.page() == 1); CHECK(w.row() == 0);
  w.turn(-2, rows);
  CHECK(w.page() == 3);
  w.open(1, 7);
  w.keepWithin({4, 6, 3, 5});
  CHECK(w.row() == 5);
}
