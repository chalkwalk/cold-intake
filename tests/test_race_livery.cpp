// The racing liveries (race/sim/Livery).
#include "Livery.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <set>

using namespace race;

namespace {
LiveryPanels coupePanels() {
  LiveryPanels p;
  p.door = {{-0.32f, 0.82f, 0.25f}, {0.84f, 0.89f, 0.89f}};
  p.bonnet = {{0.93f, -0.71f, 0.60f}, {2.20f, 0.71f, 0.95f}};
  p.glass = {{-1.39f, -0.82f, 0.93f}, {0.96f, 0.82f, 1.30f}};
  return p;
}
// a sheet with a mark in the left half of every cell only: it shows which way round writing lies
GlyphSheet leftMarks() {
  GlyphSheet g;
  g.size = 2048;
  g.ink.assign(2048u * 2048u, 0);
  for (int d = 0; d < 10; ++d)
    for (int y = 8; y < 280; ++y)
      for (int x = 10; x < 190; ++x)
        if (x < 60 || y > 270) g.ink[size_t(y) * 2048 + size_t(d * 200 + x)] = 255;  // an L
  return g;
}
}  // namespace

TEST_CASE("a_field_has_numbers_all_different_and_not_the_players") {
  for (uint32_t seed = 1; seed < 40; ++seed) {
    const auto n = raceNumbers(7, seed, 7);
    REQUIRE(n.size() == 7);
    CHECK(std::set<int>(n.begin(), n.end()).size() == 7);
    CHECK(std::count(n.begin(), n.end(), 7) == 0);
    for (int k : n) CHECK((k >= 2 && k <= 99));
  }
}

TEST_CASE("a_liverys_colours_stand_out_from_the_paint") {
  const CarStyle st;
  for (const Paint& p : paints())
    for (int n = 1; n < 100; ++n) {
      const Livery l = makeLivery(st, n, p.colour);
      CHECK(len(l.second - p.colour) > 0.15f);
      CHECK(len(l.third - l.second) > 0.15f);
      for (int s : l.sponsors) CHECK((s >= 0 && s < kSponsors));
    }
  CHECK(makeLivery(st, 0, {1, 0, 0}).number == 0);
}

TEST_CASE("numbers_read_the_right_way_round_on_both_doors") {
  const CarStyle st;
  Livery l = makeLivery(st, 1, {0.5f, 0.03f, 0.03f});
  l.round = false;
  l.plate = {1, 1, 1};
  const int n = 1024;
  const LiveryPicture pic = paintLivery(l, st, coupePanels(), leftMarks(), n);
  REQUIRE(pic.rgba.size() == size_t(n) * n * 4);
  const float mid = 0.25f + 0.56f * 0.64f;  // the plate's middle
  const int row = int((kLiveryFoot + kLiveryTall - mid) / kLiveryTall * (n / 4));
  for (int side = 0; side < 2; ++side) {
    // the door's middle in the strip (the left side's runs nose to the left); dark ink left of it, plate right of it
    const float x = 0.26f * (side == 0 ? -1.f : 1.f);
    const int c = int((0.5f + x / kLiveryLong) * n), y = row + side * n / 4;
    int dark[2] = {0, 0};
    for (int k = 1; k < 22; ++k)
      for (int h = 0; h < 2; ++h) {
        const uint8_t* q = &pic.rgba[4 * (size_t(y) * n + size_t(h ? c + k : c - k))];
        CHECK(q[3] > 250);
        dark[h] += q[0] < 100;
      }
    CHECK(dark[0] > dark[1] + 3);
  }
  // away from what is stuck on, the paint shows
  CHECK(pic.rgba[4 * (size_t(5) * n + 5) + 3] == 0);
}

TEST_CASE("arrowheads_stay_off_the_pillars_and_the_muscle_cars_clear_its_windscreen") {
  int seen = 0;
  for (const char* body : {"muscle", "rally"})
    for (int n = 1; n < 100; ++n) {
      CarStyle st;
      st.body = body;
      const Livery l = makeLivery(st, n, {0.02f, 0.05f, 0.3f});
      const Livery::Band& b = l.bands[0];
      if (b.w <= 0.f || b.n.x < 0.99f || b.n.y < 0.5f) continue;  // another arrangement
      ++seen;
      CHECK(l.belowGlass);
      if (st.body != "muscle") continue;
      // the band's rear edge on the bonnet out to 0.6 m from the middle: ahead of the glass's foot (x 0.56)
      CHECK((-b.d - b.n.y * 0.6f) / b.n.x > 0.56f);
    }
  CHECK(seen > 10);
}

TEST_CASE("every_car_has_its_number_on_a_plate_at_its_back_and_the_number_alone_brings_no_bands") {
  GlyphSheet g;
  g.size = 2048;
  g.ink.assign(2048u * 2048u, 0);
  const int n = 1024, q = n / 4;
  for (const char* body : {"coupe", "hatch", "muscle", "supercar", "saloon", "roadster", "fastback", "truck", "trail", "gt", "rally", "formula"})
    for (bool bare : {false, true}) {
      CAPTURE(body);
      CarStyle st;
      st.body = body;
      const Livery l = makeLivery(st, 27, {0.02f, 0.05f, 0.3f}, bare);
      CHECK(l.number == 27);
      CHECK((l.bands[0].w > 0.f) == !bare);
      const LiveryPicture pic = paintLivery(l, st, coupePanels(), g, n);
      // the rear's half of the ends' strip: how much of it is covered, in square metres
      int covered = 0, front = 0;
      for (int y = 3 * q; y < 4 * q; ++y)
        for (int x = 0; x < n; ++x) (x < n / 2 ? front : covered) += pic.rgba[4 * (size_t(y) * n + size_t(x)) + 3] > 200;
      const float m2 = float(covered) * (2.f * kLiveryWide / n) * (kLiveryTall / q);
      CHECK(m2 > (st.body == "muscle" ? 0.010f : 0.015f));  // (small, to go between its bright strip and its bumper)
      CHECK(m2 < 0.09f);
      CHECK(front == 0);
    }
}

TEST_CASE("adverts_go_from_a_few_to_covered_and_keep_off_the_wheels") {
  GlyphSheet g;
  g.size = 2048;
  g.ink.assign(2048u * 2048u, 0);
  for (int w = 0; w < kSponsors; ++w)  // each name a bar, six times as long as it is high
    for (int y = 30; y < 110; ++y)
      for (int x = 100; x < 580; ++x) g.ink[size_t(320 + (w / 2) * 140 + y) * 2048u + size_t((w % 2) * 1024 + x)] = 255;
  CarStyle st;
  st.body = "coupe";
  const int n = 1024, q = n / 4;
  int area[3] = {0, 0, 0};
  for (int k = 0; k < 3; ++k) {
    const LiveryPicture pic = paintLivery(makeLivery(st, 27, {0.02f, 0.05f, 0.3f}, false, k), st, coupePanels(), g, n);
    for (int y = 0; y < 2 * q; ++y)
      for (int x = 0; x < n; ++x) area[k] += pic.rgba[4 * (size_t(y) * n + size_t(x)) + 3] > 128;
    if (k < 2) continue;
    // (the left side: the nose to the viewer's left)
    for (float wheel : {0.5f * st.wheelbase, -0.5f * st.wheelbase}) {
      const int x = int((0.5f - wheel / kLiveryLong) * n), y = int((kLiveryFoot + kLiveryTall - 0.33f) / kLiveryTall * q);
      CHECK(pic.rgba[4 * (size_t(y) * n + size_t(x)) + 3] == 0);
    }
  }
  CHECK(area[1] > area[0] * 1.15);
  CHECK(area[2] > area[1] * 1.2);  // (numbers and their plates are in all three)
  // a field has all sorts
  int seen[3] = {0, 0, 0};
  for (int k = 2; k < 60; ++k) ++seen[makeLivery(st, k, {0.02f, 0.05f, 0.3f}).adverts];
  for (int k : seen) CHECK(k > 5);
}
