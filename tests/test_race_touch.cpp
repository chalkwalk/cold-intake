#include <doctest/doctest.h>
#include "Touch.h"
#include <utility>
#include <vector>

using namespace race;

TEST_CASE("the left thumb steers from wherever it comes down, and straight ahead follows it past full") {
  Touch t;
  t.layOut(844, 390, false, false);
  t.down(1, 150, 250);
  CHECK(t.steer() == 0.f);
  t.move(1, 150 + 0.5f * t.travel(), 300);
  CHECK(t.steer() == doctest::Approx(0.5f));
  t.move(1, 150 + 2.f * t.travel(), 300);
  CHECK(t.steer() == 1.f);
  t.move(1, 150 + 1.5f * t.travel(), 300);  // back by half the travel: half as much at once
  CHECK(t.steer() == doctest::Approx(0.5f));
  t.up(1);
  CHECK(t.steer() == 0.f);
  CHECK_FALSE(t.steering());
}

TEST_CASE("a pedal goes down by how high the thumb rests on it, and both thumbs work at once") {
  Touch t;
  t.layOut(844, 390, true, false);
  const TouchRect& p = t.throttlePedal();
  const float x = 0.5f * (p.x0 + p.x1), h = p.y1 - p.y0;
  t.down(1, 100, 250);
  t.move(1, 100 - t.travel(), 250);
  t.down(2, x, p.y1 - 1);
  CHECK(t.throttle() == 0.f);
  float before = 0.f;
  for (float up = 0.2f; up < 0.85f; up += 0.1f) {
    t.move(2, x, p.y1 - up * h);
    CHECK(t.throttle() > before);
    before = t.throttle();
  }
  t.move(2, x, p.y0 + 2);
  CHECK(t.throttle() == 1.f);
  CHECK(t.steer() == -1.f);
  // slid across to the brake: off the one and on to the other
  t.move(2, 0.5f * (t.brakePedal().x0 + t.brakePedal().x1), p.y0 + 2);
  CHECK(t.throttle() == 0.f);
  CHECK(t.brake() == 1.f);
}

TEST_CASE("a button is pressed once, held while the finger stays, and lies on the screen clear of the others") {
  for (auto [w, h] : {std::pair{667.f, 375.f}, std::pair{844.f, 390.f}, std::pair{1180.f, 820.f}, std::pair{800.f, 830.f}, std::pair{390.f, 844.f}, std::pair{412.f, 915.f}})
    for (int kind = 0; kind < 6; ++kind) {  // the player's gears or not; a 4x4, an electric car, or the same after dark
      const bool shifts = kind % 2 == 1;
      Touch t;
      t.layOut(w, h, shifts, kind < 4, kind >= 2, kind >= 4);
      CHECK(t.keys().size() == 3u + 4u + 1u + (shifts ? 0u : 1u) + (kind < 4 ? 3u : 0u) + (kind >= 2 ? 1u : 0u));
      const auto& keys = t.keys();
      for (size_t i = 0; i < keys.size(); ++i) {
        const TouchRect& a = keys[i].at;
        CHECK((a.x0 >= t.steerArea().x1 || a.y1 <= t.brakePedal().y0));  // (a row over the pedals may reach over the steering's corner)
        CHECK((a.x1 <= t.brakePedal().x0 || a.y1 <= t.brakePedal().y0));
        CHECK((a.x0 >= 0.f && a.x1 <= w));
        CHECK(a.y0 >= 0.f);
        CHECK(a.y1 <= h);
        for (size_t j = 0; j < i; ++j) {
          const TouchRect& b = keys[j].at;
          CHECK((a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0));
        }
        t.down(9, 0.5f * (a.x0 + a.x1), 0.5f * (a.y0 + a.y1));
        CHECK(t.held(keys[i].what));
        CHECK(t.pressed() == std::vector<TouchButton>{keys[i].what});
        CHECK(t.pressed().empty());
        t.up(9);
        CHECK_FALSE(t.held(keys[i].what));
      }
      CHECK(t.steerArea().x1 > 0.3f * w);  // room for a thumb
    }
}
