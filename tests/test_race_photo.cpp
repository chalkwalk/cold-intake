#include <doctest/doctest.h>
#include "PhotoCamera.h"
#include "Textures.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace race;

namespace {
float flat(float, float) { return 0.f; }
}

TEST_CASE("the_photographer_starts_where_the_camera_stood") {
  PhotoCamera p;
  const V3 car{100, 50, 0.5f}, eye{94, 50, 2.3f};
  p.begin(car, eye, 50.f);
  CHECK(len(p.eye(flat) - eye) < 0.01f);
  CHECK(len(p.at() - car) < 0.001f);
  CHECK(p.fovYDeg() == doctest::Approx(50.f));
}

TEST_CASE("an_open_lens_spreads_the_far_and_near_as_a_thin_lens_does") {
  PhotoCamera p;
  p.begin({0, 0, 0.5f}, {-6, 0, 0.5f}, 50.f);
  CHECK(p.stop() == 0.f);
  CHECK(p.spread() == 0.f);
  while (p.stop() != 4.f) p.nextStop();
  while (p.lens() < 99.f) p.longer(std::log(100.f / p.lens()));
  // 100 mm at f/4 focused 6 m off: a far point is 100^2 / (4 * 5900) = 0.424 mm across on the film, whose picture is 20.25 mm high
  CHECK(p.spread() == doctest::Approx(0.5f * 0.4237f / 20.25f).epsilon(0.01));
  const float at6 = p.spread();
  p.nearer(std::log(2.f));  // (3 m: twice as near, a little over twice the disc)
  CHECK(p.spread() / at6 == doctest::Approx(5900.f / 2900.f).epsilon(0.01));
  p.nextStop(-3);
  CHECK(p.stop() == 11.f);
  p.nextStop(-1);
  CHECK(p.stop() == 0.f);
}

TEST_CASE("it_stays_above_the_ground_within_reach_and_its_lens_is_a_real_one") {
  PhotoCamera p;
  p.begin({0, 0, 0.5f}, {-6, 0, 2.f}, 50.f);
  p.turn(1.f, -9.f);
  CHECK(p.eye(flat).z >= PhotoCamera::kFoot - 1e-4f);
  const auto hill = [](float, float) { return 3.f; };
  CHECK(p.eye(hill).z == doctest::Approx(3.f + PhotoCamera::kFoot));
  p.nearer(99.f);
  CHECK(p.distance() == doctest::Approx(PhotoCamera::kNear));
  p.nearer(-99.f);
  CHECK(p.distance() == doctest::Approx(PhotoCamera::kFar));
  p.longer(99.f);
  CHECK(p.lens() == doctest::Approx(PhotoCamera::kLong));
  CHECK(p.fovYDeg() == doctest::Approx(3.866f).epsilon(0.01));  // 2 atan(10.125 / 300)
  for (int i = 0; i < 100; ++i) p.aim(1.f, 0.f);
  CHECK(len(p.at() - V3{0, 0, 0.5f}) < 6.01f);  // (never so far that the car is lost)
}

TEST_CASE("aiming_right_moves_the_car_left_in_the_picture") {
  PhotoCamera p;
  p.begin({0, 0, 0}, {-6, 0, 0.5f}, 50.f);  // (behind it, looking along x: right is -y)
  p.aim(0.2f, 0.f);
  CHECK(p.at().y < -0.1f);
  CHECK(std::fabs(p.at().x) < 0.01f);
}

TEST_CASE("a_photo_is_a_png_the_right_way_up") {
  const int w = 37, h = 23;
  std::vector<unsigned char> px(size_t(w) * h * 3);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) { unsigned char* q = &px[size_t(y * w + x) * 3]; q[0] = (unsigned char)(x * 5); q[1] = (unsigned char)(y * 9); q[2] = 77; }
  const auto png = pngOf(px, w, h);
  REQUIRE(png.size() > 60);
  const std::string path = (std::filesystem::temp_directory_path() / "cold-intake-photo-test.png").string();
  { std::ofstream f(path, std::ios::binary); f.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size())); }
  int rw = 0, rh = 0;
  const auto back = loadPicture(path, rw, rh);
  std::remove(path.c_str());
  REQUIRE(rw == w);
  REQUIRE(rh == h);
  REQUIRE(back.size() == size_t(w) * h * 4);
  bool same = true;
  for (int y = 0; y < h && same; ++y)  // (the file's first row is the picture's top: OpenGL's last)
    for (int x = 0; x < w && same; ++x) same = std::equal(&back[size_t(y * w + x) * 4], &back[size_t(y * w + x) * 4] + 3, &px[size_t((h - 1 - y) * w + x) * 3]);
  CHECK(same);
  CHECK(pngOf(px, 0, 5).empty());
}
