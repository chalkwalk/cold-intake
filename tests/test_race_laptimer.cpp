#include <fstream>
#include <iterator>
#include <doctest/doctest.h>
#include "LapTimer.h"
#include <cmath>
#include <cstdio>
#include <string>

using namespace race;

namespace {
// drive round a 300 m lap at v m/s for t seconds, from s0
void drive(LapTimer& lt, float& s, float v, float t, float dt = 0.01f, bool onTrack = true) {
  for (float u = 0; u < t; u += dt) {
    s = std::fmod(s + v * dt, 300.f);
    CarPose p; p.pos = {s, 0, 0};
    lt.update(s, dt, p, onTrack);
  }
}
}  // namespace

TEST_CASE("lap_timer_times_laps_and_splits_from_the_first_crossing") {
  LapTimer lt(300.f);
  float s = 250.f;
  drive(lt, s, 10.f, 6.f);  // out lap: crosses the line at 5 s
  CHECK(lt.timing());
  CHECK(lt.laps() == 0);
  drive(lt, s, 10.f, 20.f);  // 10 s and 20 s into the lap: the sector lines at 100 and 200 m
  REQUIRE(lt.splits().size() == 2);
  CHECK(lt.splits()[0] == doctest::Approx(10.f).epsilon(0.01));
  CHECK(lt.splits()[1] == doctest::Approx(20.f).epsilon(0.01));
  drive(lt, s, 10.f, 10.f);  // completes the lap 30 s in
  CHECK(lt.laps() == 1);
  CHECK(lt.lastLap() == doctest::Approx(30.f).epsilon(0.01));
  CHECK(lt.bestLap() == doctest::Approx(30.f).epsilon(0.01));
  CHECK(lt.bestSectors()[2] == doctest::Approx(10.f).epsilon(0.02));
  // the ghost replays it: 15 s in, the car was at 150 m
  CHECK(lt.ghost().duration() == doctest::Approx(30.f).epsilon(0.01));
  CHECK(lt.ghost().at(15.f).pos.x == doctest::Approx(150.f).epsilon(0.01));
  // a faster second lap (10 m at 10 m/s, then 100/9 m/s): the first split
  // comes at 9.1 s, 0.9 s up on the best lap's
  drive(lt, s, 100.f / 9.f, 9.5f);
  CHECK(lt.lastSplit() == 0);
  CHECK(lt.lastSplitDelta() == doctest::Approx(-0.9f).epsilon(0.05));
  // finish it (faster: the ghost becomes it), then a slow lap (the ghost stays)
  drive(lt, s, 100.f / 9.f, 20.f);
  CHECK(lt.laps() == 2);
  const float best = lt.bestLap();
  CHECK(best < 29.f);
  CHECK(lt.ghost().duration() == doctest::Approx(best).epsilon(0.01));
  drive(lt, s, 5.f, 70.f);
  CHECK(lt.laps() == 3);
  CHECK(lt.lastLap() > 50.f);
  CHECK(lt.ghost().duration() == doctest::Approx(best).epsilon(0.01));
}

TEST_CASE("lap_timer_does_not_count_a_lap_after_a_reset_or_a_short_cut") {
  LapTimer lt(300.f);
  float s = 280.f;
  drive(lt, s, 10.f, 3.f);  // crosses the line: timing
  drive(lt, s, 10.f, 5.f);
  lt.abandon();  // the car was reset
  CHECK_FALSE(lt.timing());
  s = 290.f;
  drive(lt, s, 10.f, 2.f);  // across the line again: a new lap starts
  CHECK(lt.timing());
  // jump from 50 m to 290 m (skipping both sector lines) and cross the line
  s = 290.f;
  CarPose p;
  lt.update(s, 0.01f, p);
  drive(lt, s, 10.f, 2.f);
  CHECK(lt.laps() == 0);  // not a lap: the sector lines were never passed
}

TEST_CASE("best_lap_and_its_ghost_survive_a_restart") {
  const std::string path = "es_race_test_best.lap";
  {
    LapTimer lt(300.f);
    float s = 250.f;
    drive(lt, s, 10.f, 40.f);  // a 30 s lap
    REQUIRE(lt.laps() == 1);
    CHECK(lt.saveBest(path, 42));
  }
  LapTimer other(300.f);
  CHECK_FALSE(other.loadBest(path, 7));  // another circuit's record
  LapTimer lt(300.f);
  REQUIRE(lt.loadBest(path, 42));
  CHECK(lt.bestLap() == doctest::Approx(30.f).epsilon(0.01));
  CHECK(lt.bestSplits().size() == 3);
  CHECK(lt.ghost().at(15.f).pos.x == doctest::Approx(150.f).epsilon(0.01));
  std::remove(path.c_str());
}

// On Windows a plain rename never replaces a file: the first best lap would have been the last kept
TEST_CASE("a_better_lap_replaces_the_one_saved_and_a_damaged_file_is_refused") {
  const std::string path = "es_race_test_better.lap";
  auto lap = [&](float speed) {
    LapTimer lt(300.f);
    float s = 250.f;
    drive(lt, s, speed, 400.f / speed);
    REQUIRE(lt.laps() == 1);
    REQUIRE(lt.saveBest(path, 42));
  };
  auto saved = [&]() { LapTimer lt(300.f); return lt.loadBest(path, 42) ? lt.bestLap() : 0.f; };
  lap(10.f);
  CHECK(saved() == doctest::Approx(30.f).epsilon(0.01));
  lap(20.f);
  CHECK(saved() == doctest::Approx(15.f).epsilon(0.01));
  std::string whole;
  { std::ifstream f(path, std::ios::binary); whole.assign(std::istreambuf_iterator<char>(f), {}); }
  auto with = [&](const std::string& bytes) { std::ofstream(path, std::ios::binary) << bytes; return saved(); };
  int taken = 0;
  for (size_t n = 0; n < 400; n += 3) taken += with(whole.substr(0, n)) > 0.f;  // cut short
  CHECK(taken == 0);
  for (size_t at = 8; at < 60; at += 4) {  // any figure of its head as large as can be, or no number
    std::string b = whole;
    for (size_t k = 0; k < 4; ++k) b[at + k] = char(0xff);
    with(b);
  }
  std::string b = whole;
  for (size_t k = 0; k < 4; ++k) b[12 + k] = char(k == 3 ? 0x7f : 0xff);  // two thousand million sectors
  CHECK(with(b) == 0.f);
  std::remove(path.c_str());
}

TEST_CASE("a_lap_counts_only_with_every_checkpoint_crossed_on_the_track") {
  // off the track between checkpoints: the lap counts
  {
    LapTimer lt(300.f);
    float s = 250.f;
    drive(lt, s, 10.f, 6.f);           // timing from the line at 5 s
    drive(lt, s, 10.f, 2.f, 0.01f, false);  // a moment on the grass at 10-30 m
    drive(lt, s, 10.f, 27.5f);         // back on, through both sector lines and the finish
    CHECK(lt.laps() == 1);
    CHECK_FALSE(lt.lastLapVoid());
    CHECK(lt.bestLap() > 0.f);
  }
  // a sector line crossed off the track: the lap is void, runs on, and does
  // not count; the next lap, all on the track, does
  {
    LapTimer lt(300.f);
    float s = 250.f;
    drive(lt, s, 10.f, 6.f);
    drive(lt, s, 10.f, 8.f);                // to 90 m
    drive(lt, s, 10.f, 2.f, 0.01f, false);  // across the 100 m line off the track
    CHECK(lt.lapVoid());
    drive(lt, s, 10.f, 20.f);               // over the finish
    CHECK(lt.lastLapVoid());
    CHECK(lt.bestLap() == 0.f);
    CHECK(lt.ghost().duration() == 0.f);
    CHECK(lt.timing());
    CHECK_FALSE(lt.lapVoid());
    drive(lt, s, 10.f, 30.f);
    CHECK_FALSE(lt.lastLapVoid());
    CHECK(lt.bestLap() == doctest::Approx(30.f).epsilon(0.01));
  }
  // the finish line itself crossed off the track: not counted
  {
    LapTimer lt(300.f);
    float s = 250.f;
    drive(lt, s, 10.f, 6.f);
    drive(lt, s, 10.f, 28.f);               // to 290 m
    drive(lt, s, 10.f, 2.f, 0.01f, false);  // across the line off the track
    CHECK(lt.lastLapVoid());
    CHECK(lt.bestLap() == 0.f);
  }
}

// A standing start: timed from the lights going out, splits and all, but a lap
// from a standstill is its own event: it never becomes the best lap, the ghost or
// a best sector. The flying laps after it count as usual.
TEST_CASE("a_standing_lap_is_timed_from_the_start_but_never_the_best") {
  LapTimer lt(300.f);
  float s = 0.1f;
  drive(lt, s, 0.f, 0.5f);  // on the line, waiting for the lights
  CHECK_FALSE(lt.timing());
  lt.startStanding();
  CHECK(lt.timing());
  CHECK(lt.standing());
  drive(lt, s, 10.f, 30.f);  // round and over the line 29.99 s in
  CHECK(lt.laps() == 1);
  CHECK(lt.lastLap() == doctest::Approx(30.f).epsilon(0.01));
  CHECK(lt.lastLapStanding());
  CHECK(lt.bestLap() == 0.f);
  CHECK(lt.ghost().empty());
  CHECK(lt.bestSectors()[0] == 0.f);
  CHECK_FALSE(lt.standing());  // the next lap is a flying one
  drive(lt, s, 10.f, 30.f);
  CHECK(lt.laps() == 2);
  CHECK_FALSE(lt.lastLapStanding());
  CHECK(lt.bestLap() == doctest::Approx(30.f).epsilon(0.01));
}

// The live delta: how far ahead of or behind the best lap the car is right now,
// at the same distance round the lap (as a time-trial screen shows it).
TEST_CASE("live_delta_compares_with_the_best_lap_at_the_same_distance") {
  LapTimer lt(300.f);
  float s = 250.f;
  drive(lt, s, 10.f, 6.f);   // out lap, then timing
  CHECK_FALSE(lt.hasLiveDelta());  // nothing to compare with yet
  drive(lt, s, 10.f, 30.f);  // a 30 s lap at 10 m/s: the best
  REQUIRE(lt.laps() == 1);
  drive(lt, s, 100.f / 9.f, 13.5f);  // the next lap faster: 150 m in 13.5 s, not 15
  REQUIRE(lt.hasLiveDelta());
  CHECK(lt.liveDelta() == doctest::Approx(-1.5f).epsilon(0.03));
  // a ghost loaded from a file has poses but no distances: the game gives them
  LapTimer lt2(300.f);
  GhostLap g;
  for (int i = 0; i <= 900; ++i) { CarPose p; p.pos = {10.f * float(i) / GhostLap::kRate, 0, 0}; g.add(p); }
  lt2.setBest(30.f, {10.f, 20.f, 30.f}, g);
  lt2.setGhostDistances([](V3 p) { return p.x; });
  float s2 = 290.f;
  drive(lt2, s2, 10.f, 1.5f);           // over the line
  drive(lt2, s2, 5.f, 10.f);            // a slow start: 50 m in 10 s (the best took 5)
  REQUIRE(lt2.hasLiveDelta());
  CHECK(lt2.liveDelta() == doctest::Approx(5.f).epsilon(0.05));
}

// (a race starts behind the line: crossing it seconds later used to read "Lap not counted")
TEST_CASE("crossing_the_line_from_the_grid_is_not_a_lap") {
  LapTimer lt(3000.f);
  CarPose p;
  float s = 2950.f;
  lt.update(s, 0.01f, p);
  lt.startStanding();
  auto go = [&](float metres) {
    for (float d = 0; d < metres; d += 0.5f) { s += 0.5f; if (s >= 3000.f) s -= 3000.f; lt.update(s, 0.01f, p); }
  };
  go(100.f);  // over the line
  CHECK(!lt.lastLapVoid());
  CHECK(lt.standing());
  CHECK(lt.laps() == 0);
  CHECK(lt.lapTime() == doctest::Approx(2.f).epsilon(0.02));
  go(3000.f);  // round to it again: one lap, from a standing start
  CHECK(lt.laps() == 1);
  CHECK(lt.lastLapStanding());
  CHECK(!lt.lastLapVoid());
  CHECK(lt.bestLap() <= 0.f);
}

// The owner's: a missed checkpoint can be gone back for, and crossed either way; so can the finish
TEST_CASE("a_missed_checkpoint_or_finish_is_made_good_by_going_back") {
  auto back = [](LapTimer& lt, float& s, float t, bool onTrack = true) {
    for (float u = 0; u < t; u += 0.01f) { s = std::fmod(s - 0.1f + 300.f, 300.f); CarPose p; p.pos = {s, 0, 0}; lt.update(s, 0.01f, p, onTrack); }
  };
  LapTimer lt(300.f);
  float s = 250.f;
  drive(lt, s, 10.f, 14.f);               // 90 m into the lap
  drive(lt, s, 10.f, 2.f, 0.01f, false);  // the 100 m line, on the grass
  CHECK(lt.lapVoid()); CHECK(lt.splits().empty());
  SUBCASE("back over it, then on") {
    back(lt, s, 2.f);
    CHECK_FALSE(lt.lapVoid());
    CHECK(lt.splits().size() == 1);
    drive(lt, s, 10.f, 21.5f);
    CHECK(lt.laps() == 1); CHECK_FALSE(lt.lastLapVoid());
    CHECK(lt.lastLap() == doctest::Approx(34.f).epsilon(0.01));  // (the time it cost stays)
  }
  SUBCASE("back past it on the grass, then forwards on the road") {
    back(lt, s, 2.f, false);
    CHECK(lt.lapVoid());
    drive(lt, s, 10.f, 2.f);
    CHECK_FALSE(lt.lapVoid());
  }
  SUBCASE("the finish") {
    back(lt, s, 2.f);
    drive(lt, s, 10.f, 20.f);               // to 290 m
    drive(lt, s, 10.f, 2.f, 0.01f, false);  // over the finish on the grass
    CHECK(lt.finishMissed()); CHECK(lt.laps() == 0);
    SUBCASE("back over it") {
      back(lt, s, 1.5f);
      CHECK(lt.laps() == 1); CHECK_FALSE(lt.finishMissed()); CHECK_FALSE(lt.lastLapVoid());
      CHECK(lt.lastLap() == doctest::Approx(36.f).epsilon(0.01));
      CHECK(lt.ghost().duration() == doctest::Approx(36.f).epsilon(0.01));
      CHECK_FALSE(lt.timing());
      drive(lt, s, 10.f, 2.f);  // round again: the next lap
      CHECK(lt.timing()); CHECK(lt.laps() == 1);
    }
    SUBCASE("round and over it forwards") {
      back(lt, s, 2.f, false);
      CHECK(lt.laps() == 0);
      drive(lt, s, 10.f, 2.f);
      CHECK(lt.laps() == 1); CHECK(lt.timing()); CHECK(lt.lapTime() < 1.5f);
    }
    SUBCASE("not gone back for: the next lap counts by itself") {
      drive(lt, s, 10.f, 30.f);
      CHECK_FALSE(lt.finishMissed());
      CHECK(lt.laps() == 1); CHECK(lt.lastLap() == doctest::Approx(30.f).epsilon(0.01));
    }
  }
}

TEST_CASE("a_stages_missed_finish_can_be_gone_back_for") {
  LapTimer lt(300.f, 3, 240.f);
  float s = 1.f;
  drive(lt, s, 0.f, 0.1f);
  lt.startStanding();
  drive(lt, s, 10.f, 23.f);
  drive(lt, s, 10.f, 2.f, 0.01f, false);
  CHECK_FALSE(lt.finished()); CHECK(lt.finishMissed()); CHECK(lt.timing());
  for (int i = 0; i < 200; ++i) { s -= 0.1f; lt.update(s, 0.01f, {}); }
  CHECK(lt.finished()); CHECK_FALSE(lt.lastLapVoid()); CHECK_FALSE(lt.finishMissed());
  CHECK(lt.lastLap() == doctest::Approx(26.f).epsilon(0.02));
}
