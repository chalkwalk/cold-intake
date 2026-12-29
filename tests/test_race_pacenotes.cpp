// Pace notes, and a stage run from A to B (DESIGN §16.44)
#include <doctest/doctest.h>
#include "LapTimer.h"
#include "PaceNotes.h"
#include "Track.h"
#include <cmath>

using namespace race;

TEST_CASE("pace_notes_say_what_the_road_does") {
  const Track t = Track::layout(4);
  const auto notes = paceNotes(t);
  CHECK(notes.size() > 25);
  CHECK(notes.back().kind == PaceNote::Finish);
  CHECK(notes.back().s == t.finish());
  int jumps = 0, lefts = 0, rights = 0;
  for (size_t i = 0; i < notes.size(); ++i) {
    const PaceNote& n = notes[i];
    CHECK(n.s <= t.finish());
    if (i) CHECK(n.s >= notes[i - 1].s);
    if (n.kind == PaceNote::Jump || n.kind == PaceNote::Crest) { ++jumps; continue; }
    if (n.kind == PaceNote::Finish) continue;
    (n.side > 0 ? lefts : rights)++;
    // the road does turn that way
    const float dh = std::remainder(t.heading(n.end) - t.heading(n.s), 6.2831853f);
    if (n.turn < 3.f) CHECK(dh * float(n.side) > 0.1f);
    CHECK(n.grade == paceGrade(n.radius));
    MESSAGE(n.s << " m: " << n.words() << " (radius " << n.radius << " m, " << n.turn * 57.3f << " deg), then " << n.gap);
  }
  CHECK(jumps > 0);
  CHECK(lefts > 5);
  CHECK(rights > 5);
}

TEST_CASE("the_co_driver_reads_the_next_note_in_time_and_drops_it_halfway_round") {
  const Track t = Track::layout(4);
  const CoDriver c(t);
  REQUIRE(c.notes().size() > 5);
  const PaceNote& n = c.notes()[2];
  CHECK(c.next(n.s) == 2);
  CHECK(c.next(0.5f * (n.s + n.end) + 0.5f) >= 3);
  CHECK(CoDriver::due(n, n.s - 150.f, 25.f));
  CHECK_FALSE(CoDriver::due(n, n.s - 300.f, 25.f));
  CHECK(CoDriver(Track::layout(0)).notes().empty());  // (none on a circuit)
}

TEST_CASE("a_stage_is_timed_from_the_lights_to_its_finish_and_that_is_its_record") {
  LapTimer lt(1000.f, 3, 900.f);
  float s = 0.2f;
  auto drive = [&](float v, float to) { while (s < to) { s += v * 0.01f; lt.update(std::fmod(s, 1000.f), 0.01f, CarPose{}, true); } };
  lt.update(s, 0.01f, CarPose{}, true);
  CHECK_FALSE(lt.timing());
  lt.startStanding();
  drive(30.f, 950.f);
  CHECK(lt.finished());
  CHECK_FALSE(lt.timing());
  CHECK(lt.lastLap() == doctest::Approx(30.f).epsilon(0.01));
  CHECK(lt.bestLap() == doctest::Approx(30.f).epsilon(0.01));
  REQUIRE(lt.bestSplits().size() == 3);
  CHECK(lt.bestSplits()[0] == doctest::Approx(10.f).epsilon(0.01));
  drive(30.f, 1500.f);  // on round, over the line: nothing starts
  CHECK_FALSE(lt.timing());
  // again from the line, quicker
  lt.abandon();
  s = 0.2f;
  lt.update(s, 0.01f, CarPose{}, true);
  lt.startStanding();
  drive(45.f, 910.f);
  CHECK(lt.bestLap() == doctest::Approx(20.f).epsilon(0.01));
  CHECK(lt.lastSplitDelta() == doctest::Approx(-10.f).epsilon(0.02));
}
