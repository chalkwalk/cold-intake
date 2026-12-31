#include <doctest/doctest.h>
#include "Bindings.h"
#include <map>
#include <sstream>

using namespace race;

TEST_CASE("as_they_come_no_key_does_two_things") {
  const Bindings b;
  for (auto s : {Bindings::Plain, Bindings::Fine, Bindings::Wasd}) {
    std::map<int, int> keys, pads;
    for (int a = 0; a < kActions; ++a)
      for (int i = 0; i < Bindings::kSlots; ++i) {
        const int c = b.of(s, Action(a))[size_t(i)];
        if (c == Bindings::kNone) continue;
        CAPTURE(s); CAPTURE(kActionNames[size_t(a)].id);
        CHECK(++(i < 2 ? keys : pads)[c] == 1);
        CHECK(Bindings::allowed(s, i, c));
        CHECK(Bindings::settable(s, Action(a), i));
      }
  }
}

TEST_CASE("a_key_given_to_something_else_leaves_what_had_it") {
  Bindings b;
  CHECK(b.set(Bindings::Plain, Action::GearUp, 0, key::of('C')) == Action::Camera);
  CHECK(b.of(Bindings::Plain, Action::Camera)[0] == Bindings::kNone);
  CHECK(b.of(Bindings::Plain, Action::GearUp)[0] == key::of('C'));
  CHECK(b.of(Bindings::Fine, Action::Camera)[0] == key::of('C'));  // the other set is as it was
  CHECK(b.set(Bindings::Plain, Action::GearUp, 1, key::of('C')) == Action::Count);  // moved from its own other place
  CHECK(b.of(Bindings::Plain, Action::GearUp)[0] == Bindings::kNone);
  CHECK(b.set(Bindings::Fine, Action::Handbrake, 2, pad::RightShoulder) == Action::GearUp);
  CHECK(b.of(Bindings::Plain, Action::Handbrake)[2] == pad::RightShoulder);  // a gamepad's are the same with either
  // number 4 is a key and a button: neither takes the other's place
  CHECK(b.set(Bindings::Plain, Action::Winch, 0, key::of('A')) == Action::Count);
  CHECK(b.of(Bindings::Plain, Action::Reset)[2] == pad::Back);
}

TEST_CASE("what_was_set_is_there_the_next_time_and_a_damaged_file_does_no_harm") {
  Bindings b;
  b.set(Bindings::Plain, Action::GearUp, 0, key::of('C'));
  b.set(Bindings::Fine, Action::Photo, 1, key::of('P'));
  b.set(Bindings::Wasd, Action::Winch, 1, key::of('Z'));
  b.set(Bindings::Plain, Action::Throttle, 3, pad::South);
  b.set(Bindings::Plain, Action::Oil, 0, Bindings::kNone);
  b.dead = 0.15f; b.soft = 0.45f;
  std::stringstream f;
  b.save(f);
  Bindings c;
  c.load(f);
  CHECK(c == b);
  std::stringstream none;
  Bindings().save(none);
  CHECK(none.str().empty());
  std::istringstream bad("plain gear_up 0 41\nplain gear_up 7 5\nfine throttle 0 5\nfine photo 0 20\npad photo 0 6\npad photo 1 999\nplain nothing 0 5\nplain camera 0 -7\nstick dead 0 900\nplain camera zero");
  Bindings d;
  d.load(bad);
  CHECK(d.dead == 0.5f);
  d.dead = Bindings().dead;
  CHECK(d == Bindings());
}

TEST_CASE("a_stick_is_still_within_its_dead_zone_and_whole_at_its_end") {
  Bindings b;
  b.dead = 0.2f;
  for (float soft : {0.f, 0.45f, 0.8f}) {
    b.soft = soft;
    CHECK(b.shaped(0.f) == 0.f);
    CHECK(b.shaped(0.2f) == 0.f);
    CHECK(b.shaped(0.21f) < 0.02f);  // no jump at its edge
    CHECK(b.shaped(1.f) == doctest::Approx(1.f));
    float last = 0.f;
    for (float v = 0.f; v <= 1.f; v += 0.01f) { CHECK(b.shaped(v) >= last); last = b.shaped(v); }
  }
  CHECK(b.shaped(0.5f) < 0.2f);
}

TEST_CASE("the_keys_themselves_say_which_way_they_are_driven_with") {
  Bindings b;
  using S = Bindings;
  for (char c : {'W', 'S', 'D'}) CHECK(b.meant(S::Plain, key::of(c)) == S::Wasd);
  for (char c : {'A', 'Z', 'C', 'R'}) CHECK(b.meant(S::Plain, key::of(c)) == S::Plain);  // (A is the arrows' gear up)
  for (char c : {'W', 'S', 'D', 'A', 'E', 'Q'}) CHECK(b.meant(S::Wasd, key::of(c)) == S::Wasd);
  for (int k : {key::Up, key::Down, key::Left, key::Right}) { CHECK(b.meant(S::Wasd, k) == S::Plain); CHECK(b.meant(S::Plain, k) == S::Plain); }
  b.set(S::Plain, Action::Winch, 1, key::of('D'));  // given a use of its own with the arrows: it is that
  CHECK(b.meant(S::Plain, key::of('D')) == S::Plain);
}
