#include <doctest/doctest.h>
#include "MouseSteer.h"

using namespace race;

TEST_CASE("the_mouse_holds_the_steering_where_it_was_moved_to") {
  MouseSteer m;
  CHECK(m.steer() == 0.f);
  for (int i = 0; i < 10; ++i) m.moved(0.1f * MouseSteer::kReach * 1920.f, 1920.f);
  CHECK(m.steer() == doctest::Approx(1.f));
  m.moved(5000.f, 1920.f);  // (past the lock nothing is stored up: the way back starts at once)
  m.moved(-0.5f * MouseSteer::kReach * 1920.f, 1920.f);
  CHECK(m.at() == doctest::Approx(0.5f));
  CHECK(m.steer() < 0.5f);  // (soft about the middle)
  CHECK(m.steer() > 0.25f);
  m.moved(-MouseSteer::kReach * 1920.f, 1920.f);
  CHECK(m.at() == doctest::Approx(-0.5f));
  m.centre();
  CHECK(m.steer() == 0.f);
}

TEST_CASE("a_wider_window_asks_the_same_of_the_hand") {
  MouseSteer a, b;
  a.moved(100.f, 1000.f);
  b.moved(384.f, 3840.f);
  CHECK(a.steer() == doctest::Approx(b.steer()));
}
