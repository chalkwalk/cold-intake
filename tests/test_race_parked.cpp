// What stands with the public beside the track: parked cars, gazebos, flagpoles (Scenery.cpp).
#include "CarStyle.h"
#include "People.h"
#include "vehicle/RaceCar.h"
#include "Scenery.h"
#include "Terrain.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include "es/PresetIO.h"
#include <fstream>
#include <sstream>

using namespace race;

namespace {
bool parked(const SceneryInstance& in) { return in.part.rfind("parked", 0) == 0; }
}  // namespace

TEST_CASE("car_parks_stand_clear_of_the_road_and_of_each_other") {
  for (int li = 0; li < Track::layouts(); ++li) {
    CAPTURE(li);
    const Track t = Track::layout(li);
    const Terrain g(t);
    std::vector<SceneryInstance> cars;
    int gazebos = 0, poles = 0;
    for (const SceneryInstance& in : placeScenery(t, g)) {
      if (parked(in)) cars.push_back(in);
      gazebos += in.part == "gazebo";
      poles += in.part == "flagpole";
    }
    MESSAGE(Track::layoutName(li) << ": " << cars.size() << " cars, " << gazebos << " gazebos");
    if (t.kind() == TrackKind::Street) { CHECK(cars.empty()); continue; }
    CHECK(cars.size() > 30);
    CHECK(gazebos >= 5);
    CHECK(poles == 2 * gazebos);
    const bool stage = t.kind() == TrackKind::Rally;
    for (size_t i = 0; i < cars.size(); ++i) {
      const V3 p = cars[i].pos;
      const float lat = t.query(p.x, p.y).lateral, half = sceneryFootprint(cars[i].part).halfX;
      CHECK(std::fabs(lat) - half > (stage ? t.treeLine() : t.barrier(lat)));
      CHECK(cars[i].up.z > 0.9f);
      for (size_t k = i + 1; k < cars.size(); ++k) CHECK(std::hypot(cars[k].pos.x - p.x, cars[k].pos.y - p.y) > 2.1f);
      // nobody stands in one
      const float c = std::cos(cars[i].yaw), s = std::sin(cars[i].yaw);
      for (const Person& who : crowdFor(li).people) {
        const float dx = who.home.x - p.x, dy = who.home.y - p.y;
        CHECK_FALSE((std::fabs(dx * c + dy * s) < half + 0.2f && std::fabs(-dx * s + dy * c) < 1.15f));
      }
    }
  }
}

TEST_CASE("a_parked_car_stops_one_that_reaches_it") {
  Track t = Track::layout(4);
  t.setObstacles(obstaclesFor(4));
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i4_na.json");
  std::stringstream text; text << f.rdbuf();
  const auto cfg = es::parseConfig(text.str(), nullptr);
  REQUIRE(cfg);
  const Terrain g(t);
  int runs = 0, hit = 0;
  float deepest = 0.f;
  for (const SceneryInstance& in : placeScenery(t, g)) {
    if (!parked(in) || ++runs % 5) continue;
    // straight at it from 9 m on the road's side
    const TrackHit q = t.query(in.pos.x, in.pos.y);
    const V3 to = q.inward * -1.f;
    const V3 from = in.pos - to * 9.f;
    RaceCar car(raceSpecFor("i4_na"), cfg->engine, cfg->car, t, cfg->turbo);
    car.reset({from.x, from.y, t.query(from.x, from.y).height}, std::atan2(to.y, to.x));
    car.setVelocity(V3{to.x, to.y, 0.f} * 10.f);
    float furthest = -1e9f;
    for (int i = 0; i < 2500; ++i) {
      car.step({}, 0.001f);
      furthest = std::max(furthest, dot(V3{car.pos().x - in.pos.x, car.pos().y - in.pos.y, 0.f}, to));
    }
    // its nose, against the parked car's near end
    const float into = furthest + 0.5f * car.spec().boxSize.x + sceneryFootprint(in.part).halfX;
    deepest = std::max(deepest, into);
    hit += car.damage().severity() > 0.f;
    CHECK(into < 1.2f);
  }
  MESSAGE(hit << " struck of " << runs / 5 << ", the deepest " << deepest << " m into one");
  CHECK(hit == runs / 5);
}

// (their wheels were once baked from points already gone, and spread sheets over the sky)
TEST_CASE("a_parked_car_keeps_within_its_own_size") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
  for (const char* name : {"parked_hatch", "parked_estate", "parked_saloon", "parked_van"}) {
    const std::vector<float> v = bakeScenery({SceneryInstance{name, {100, 50, 3}, 0.7f}}, parts);
    REQUIRE(v.size() > 12 * 300);
    size_t out = 0;
    for (size_t i = 0; i + 12 <= v.size(); i += 12) {
      const float x = v[i] - 100.f, y = v[i + 1] - 50.f, z = v[i + 2] - 3.f, along = x * std::cos(0.7f) + y * std::sin(0.7f), across = -x * std::sin(0.7f) + y * std::cos(0.7f);
      const float n = std::sqrt(v[i + 3] * v[i + 3] + v[i + 4] * v[i + 4] + v[i + 5] * v[i + 5]);
      if (!(std::fabs(along) < 2.8f && std::fabs(across) < 1.25f && z > -0.02f && z < 2.1f && std::fabs(n - 1.f) < 0.01f)) ++out;
    }
    CHECK_MESSAGE(out == 0, name);
  }
}

// What is written on street furniture reads from left to right: seen from in front, a picture's u grows to the right
TEST_CASE("posters_are_not_mirror_images") {
  std::map<std::string, CarPart> parts;
  std::string err;
  REQUIRE_MESSAGE(loadScenery(std::string(ES_SOURCE_DIR) + "/race/assets", parts, &err), err);
  // (a block's: its shops' signs, and the adverts painted on its end walls, which some have: so, several of each)
  for (const char* name : {"column", "shelter", "kiosk", "gantry", "checkpoint", "bridge", "billboard", "block_a", "block_b", "block_c", "block_d"}) {
    std::vector<SceneryInstance> of;
    for (int k = 0; k < (std::string(name).rfind("block", 0) == 0 ? 6 : 1); ++k) of.push_back({name, {100.f + 60.f * float(k), 50, 3}, 0.7f});
    const std::vector<float> v = bakeScenery(of, parts);
    int right = 0, wrong = 0, painted = 0;
    for (size_t i = 0; i + 36 <= v.size(); i += 36) {  // (triangles)
      if (int(v[i + 11] + 0.5f) != int(kMatAdvert) || v[i + 9] < 0.f) continue;  // (a board's posts have no picture)
      const float nx = v[i + 3], ny = v[i + 4];
      if (v[i + 6] < 0.985f) ++painted;
      for (int a = 0; a < 3; ++a) {
        const float *p = &v[i + size_t(12 * a)], *q = &v[i + size_t(12 * ((a + 1) % 3))];
        const float along = -(q[0] - p[0]) * ny + (q[1] - p[1]) * nx, du = q[9] - p[9];  // (to the right of one who faces it)
        if (std::fabs(along) > 0.05f && std::fabs(du) > 0.008f) ++(along * du > 0.f ? right : wrong);
      }
    }
    INFO(name);
    CHECK(right > 0);
    CHECK(wrong == 0);
    CHECK((painted > 0) == (std::string(name).rfind("block", 0) == 0 && std::string(name) != "block_b"));
  }
}
