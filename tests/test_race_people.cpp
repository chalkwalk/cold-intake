// The people beside the track are never struck (People.h).
#include "CarStyle.h"
#include "People.h"
#include "vehicle/RaceCar.h"
#include "Scenery.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include "es/PresetIO.h"
#include <fstream>
#include <sstream>

using namespace race;

namespace {
// how far outside a car's outline a person's middle is (negative: inside)
float clearOf(const CarSeen& c, V3 p) {
  const float cs = std::cos(c.yaw), sn = std::sin(c.yaw), dx = p.x - c.pos.x, dy = p.y - c.pos.y;
  return std::max(std::fabs(dx * cs + dy * sn) - c.halfX, std::fabs(-dx * sn + dy * cs) - c.halfY);
}
es::CarConfig config() {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/i4_na.json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}
}  // namespace

TEST_CASE("people_stand_on_every_layout_clear_of_the_road") {
  for (int i = 0; i < Track::layouts(); ++i) {
    CAPTURE(i);
    const Track t = Track::layout(i);
    const Crowd& c = crowdFor(i);
    float nearest = 1e9f;
    int wet = 0;
    for (const Person& p : c.people) { const TrackHit q = t.query(p.home.x, p.home.y); nearest = std::min(nearest, std::fabs(q.lateral)); wet += std::max(q.water, q.bog) > 0.f; }
    CHECK(wet == 0);
    MESSAGE(Track::layoutName(i) << ": " << c.people.size() << " people, the nearest " << nearest << " m from the middle of the road");
    CHECK(c.people.size() > 40);
    CHECK(nearest > (t.kind() == TrackKind::Rally ? t.tarmacHalf() + 1.5f : std::min(t.barrier(1.f), t.barrier(-1.f)) + 0.4f));
  }
}

TEST_CASE("cars_driven_off_at_the_people_touch_nobody") {
  Track t = Track::layout(4);
  t.setObstacles(obstaclesFor(4));
  const es::CarConfig cfg = config();
  const Crowd& crowd = crowdFor(4);
  int runs = 0, leaps = 0, ran = 0, back = 0;
  float closest = 1e9f, fastest = 0.f;
  for (size_t n = 0; n < crowd.people.size(); n += 9)
    for (float speed : {12.f, 30.f}) {
      // from the middle of the road 25 m before them, straight at them
      const V3 who = crowd.people[n].home;
      const TrackHit q = t.query(who.x, who.y);
      const V3 from = t.centre(std::fmod(q.s - 25.f + t.length(), t.length()));
      const float yaw = std::atan2(who.y - from.y, who.x - from.x);
      RaceCar car(raceSpecFor("i4_na"), cfg.engine, cfg.car, t, cfg.turbo);
      car.reset(from, yaw);
      car.setVelocity(V3{std::cos(yaw), std::sin(yaw), 0.f} * speed);
      People people(t, 4);
      RaceInput in;
      in.throttle = 1.f;
      in.gear = 2;
      std::vector<V3> last;
      for (const Person& p : people.all()) last.push_back(p.pos);
      bool moved = false;
      for (int f = 0; f < 150; ++f) {
        for (int i = 0; i < 25; ++i) car.step(in, 0.001f);
        const CarSeen c = seenFrom(car);
        people.step(t, {c}, 0.025f);
        for (size_t k = 0; k < last.size(); ++k) {
          const V3 p = people.all()[k].pos;
          closest = std::min(closest, clearOf(c, p));
          fastest = std::max(fastest, std::hypot(p.x - last[k].x, p.y - last[k].y) / 0.025f);
          moved = moved || len(p - people.all()[k].home) > 0.5f;
          last[k] = p;
        }
      }
      ++runs;
      ran += moved;
      leaps += people.leaps();
      // the car gone, they walk back
      for (int f = 0; f < 1200; ++f) people.step(t, {}, 0.025f);
      bool home = true;
      for (const Person& p : people.all()) home = home && std::hypot(p.pos.x - p.home.x, p.pos.y - p.home.y) < 0.6f;
      back += home;
    }
  MESSAGE(runs << " cars: people ran in " << ran << ", nearest anyone came to a car's outline " << closest << " m, fastest move " << fastest
               << " m/s, moved by the last rule " << leaps << " times; all back in place after " << back);
  CHECK(closest > People::kRoom - 0.02f);
  CHECK(ran > runs / 2);
  CHECK(leaps < runs);
  CHECK(back == runs);
}

TEST_CASE("nobody_is_inside_a_car_whatever_it_does") {
  // cars that chase the nearest person, spin among them, or appear on top of them
  const Track t = Track::flat(SurfaceType::Grass);
  Crowd c;
  for (int i = 0; i < 24; ++i) {
    Person p;
    p.home = p.pos = {float(i % 6) * 1.1f, float(i / 6) * 1.1f, 0.f};
    p.look = uint32_t(i) * 7919u;
    c.people.push_back(p);
  }
  People people(t, c);
  std::vector<CarSeen> cars(3);
  for (size_t k = 0; k < 3; ++k) { cars[k].pos = {-30.f - 12.f * float(k), 4.f * float(k), 0.f}; }
  float closest = 1e9f;
  for (int f = 0; f < 4000; ++f) {
    for (size_t k = 0; k < 3; ++k) {
      CarSeen& car = cars[k];
      V3 prey = people.all()[(size_t(f) / 300 + 7 * k) % 24].pos;
      const float to = std::atan2(prey.y - car.pos.y, prey.x - car.pos.x), v = k == 0 ? 8.f : k == 1 ? 25.f : 45.f;
      car.vel = V3{std::cos(to), std::sin(to), 0.f} * v;
      car.yaw = k == 1 ? car.yaw + 0.2f : to;  // (one of them spinning)
      car.pos += car.vel * 0.025f;
      if (f % 500 == 499) car.pos = {prey.x, prey.y, 0.f};
    }
    people.step(t, cars, 0.025f);
    for (const Person& p : people.all())
      for (const CarSeen& car : cars) closest = std::min(closest, clearOf(car, p.pos));
  }
  MESSAGE("nearest " << closest << " m, by the last rule " << people.leaps());
  CHECK(closest > People::kRoom - 0.02f);
}

TEST_CASE("those_who_sit_get_up_for_a_car_and_sit_down_again") {
  const Track t = Track::flat(SurfaceType::Grass);
  Crowd c;
  for (Seat s : {Seat::Chair, Seat::Grass}) {
    Person p;
    p.home = p.pos = {0.f, s == Seat::Chair ? 0.6f : -0.6f, 0.f};
    p.look = 77u + uint32_t(s);
    p.seat = s;
    p.down = 1.f;
    c.people.push_back(p);
  }
  People people(t, c);
  for (int f = 0; f < 80; ++f) people.step(t, {}, 0.025f);
  for (const Person& p : people.all()) { CHECK(p.down == 1.f); CHECK(p.pos.x == 0.f); }
  CarSeen car;
  car.pos = {-45.f, 0.f, 0.f};
  car.vel = {18.f, 0.f, 0.f};
  float closest = 1e9f, up = 1.f;
  for (int f = 0; f < 240; ++f) {
    car.pos += car.vel * 0.025f;
    people.step(t, {car}, 0.025f);
    for (const Person& p : people.all()) { closest = std::min(closest, clearOf(car, p.pos)); up = std::min(up, p.down); }
  }
  CHECK(closest > People::kRoom - 0.02f);
  CHECK(up == 0.f);
  for (int f = 0; f < 800; ++f) people.step(t, {}, 0.025f);
  for (const Person& p : people.all()) CHECK(p.down == 1.f);
  // some have brought chairs, and each chair has its sitter
  for (int layout : {0, 4}) {
    int sitting = 0, chairs = 0;
    for (const Person& p : crowdFor(layout).people) sitting += p.seat == Seat::Chair;
    for (const Belonging& b : crowdFor(layout).belongings) chairs += b.kind == Belonging::FoldingChair;
    MESSAGE("layout " << layout << ": " << chairs << " chairs, " << crowdFor(layout).people.size() << " people");
    CHECK(sitting == chairs);
    CHECK(chairs > 10);
  }
}

TEST_CASE("a_car_following_the_stage_does_not_scatter_them") {
  const Track t = Track::layout(4);
  People people(t, 4);
  CarSeen c;
  int frames = 0, running = 0;
  for (float s = 0.f; s < t.length(); s += 25.f * 0.025f) {
    c.pos = t.centre(s);
    c.yaw = t.heading(s);
    c.vel = V3{std::cos(c.yaw), std::sin(c.yaw), 0.f} * 25.f;
    people.step(t, {c}, 0.025f);
    ++frames;
    for (const Person& p : people.all()) running += len(p.vel) > 2.f;
  }
  MESSAGE("person-seconds running in a lap down the middle: " << 0.025f * float(running) << " over " << 0.025f * float(frames) << " s");
  CHECK(0.025f * float(running) < 0.2f * float(people.all().size()));
  for (const Person& p : people.all()) CHECK(finite(p.pos));
}

TEST_CASE("the_figure_is_a_person_1_75_m_tall") {
  for (bool near : {true, false}) {
    const std::vector<float> v = personMesh(near);
    float lo = 1e9f, hi = -1e9f;
    for (size_t i = 0; i < v.size(); i += 12) {
      if (v[i + 6] >= float(kCloth)) continue;  // (a flag, for those who wave one)
      lo = std::min(lo, v[i + 2]); hi = std::max(hi, v[i + 2]);
      CHECK(std::fabs(len(V3{v[i + 3], v[i + 4], v[i + 5]}) - 1.f) < 0.01f);
    }
    MESSAGE("triangles: " << v.size() / 36);
    CHECK(lo == doctest::Approx(0.f));
    CHECK(hi == doctest::Approx(1.752f).epsilon(0.01));
    CHECK(v.size() / 36 < (near ? 4600u : 700u));
  }
}

TEST_CASE("the_seated_figure_keeps_its_size_as_it_loses_detail") {
  size_t was = 0;
  for (int detail : {0, 1, 2, 3}) {
    CAPTURE(detail);
    const std::vector<float> v = seatedMesh(detail);
    float hi = 0.f, wide = 0.f, front = 0.f;
    for (size_t i = 0; i < v.size(); i += 12) {
      hi = std::max(hi, v[i + 2]); wide = std::max(wide, std::fabs(v[i + 1])); front = std::max(front, v[i]);
      CHECK(std::fabs(len(V3{v[i + 3], v[i + 4], v[i + 5]}) - 1.f) < 0.01f);
    }
    CHECK(hi == doctest::Approx(1.75f).epsilon(0.01));
    CHECK(wide > 0.12f); CHECK(wide < 0.30f);
    CHECK(front > 0.42f); CHECK(front < 0.65f);
    CHECK(v.size() > was);
    was = v.size();
    MESSAGE("triangles: " << v.size() / 36);
    if (detail == 0) CHECK(v.size() / 36 <= 36u);
  }
}

TEST_CASE("people_do_not_all_look_at_the_car") {
  using namespace race;
  int car = 0, near = 0, phone = 0, changed = 0;
  constexpr int kMany = 400;
  for (int i = 0; i < kMany; ++i) {
    Person p;
    p.look = uint32_t(i) * 7919u + 13u;
    const Gaze g = gazeOf(p, 20.f, false);
    car += g == Gaze::Car;
    phone += g == Gaze::Phone;
    near += gazeOf(p, 20.f, true) == Gaze::Car;
    changed += gazeOf(p, 40.f, false) != g;
    CHECK(gazeOf(p, 20.f, false) == g);  // (the same moment, the same answer)
  }
  CHECK(car < kMany / 2);      // a standing car holds under half of them
  CHECK(phone > kMany / 20);
  CHECK(near > kMany * 3 / 4);  // one that comes by, most
  CHECK(changed > kMany / 2);  // and nobody stares at one thing for ever
}
