#include <doctest/doctest.h>
#include "CarStyle.h"
#include "vehicle/Contact.h"
#include "vehicle/Damage.h"
#include "Parts.h"
#include "Scenery.h"
#include "es/PresetIO.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace race;

namespace {
es::CarConfig cfgOfD(const std::string& stem) {
  std::ifstream f(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json");
  std::stringstream s; s << f.rdbuf();
  auto c = es::parseConfig(s.str(), nullptr);
  REQUIRE(c);
  return *c;
}
struct Car {
  es::CarConfig cfg;
  RaceCar car;
  Car(const std::string& stem, const Track& t, Setup set = Setup::Stock) : cfg(cfgOfD(stem)), car(withSetup(raceSpecFor(stem), set), cfg.engine, cfg.car, t, cfg.turbo) {}
};
}  // namespace

TEST_CASE("crush_follows_campbells_line") {
  CHECK(Damage::crushFor(2.f) == 0.f);                              // a bump at walking pace: nothing
  CHECK(Damage::crushFor(13.4f) == doctest::Approx(0.64f).epsilon(0.05));  // 48 km/h into a barrier: ~0.6 m
  CHECK(Damage::crushFor(40.f) == doctest::Approx(0.8f));           // capped at the crush zone
}

TEST_CASE("a_barrier_hit_dents_the_car_where_it_struck") {
  // nose into the barrier of the Club circuit's flat plane: driven straight
  // at the wall's side of a flat track (lateral is y)
  for (float speed : {1.5f, 15.f}) {
    const Track t = Track::flat(SurfaceType::Grass);
    Car c("i4_na", t);
    c.car.reset({0, 0, 0}, 0.f);
    c.car.impact(c.car.pos() + V3{2.f, 0, 0}, V3{-1, 0, 0}, speed);
    const Damage& d = c.car.damage();
    if (speed < 2.f) {
      CHECK(d.dentCount() == 0);
    } else {
      REQUIRE(d.dentCount() == 1);
      CHECK(d.dents()[0].at.x > 1.5f);  // at the front
      CHECK(d.dents()[0].depth > 0.6f);
      CHECK(d.power() < 1.f);  // a front-engined hatch: the cooling and the engine
    }
  }
}

TEST_CASE("an_open_wheel_cars_wing_breaks_on_a_tap_and_its_downforce_goes") {
  const Track t = Track::flat();
  Car c("formula_v10", t);
  c.car.reset({0, 0, 0}, 0.f);
  const float before = c.car.gripAccel(60.f);
  const float hx = 0.5f * c.car.spec().boxSize.x;
  c.car.impact(c.car.pos() + V3{hx - 0.1f, 0, 0}, V3{-1, 0, 0}, 3.5f);  // 13 km/h into a car's gearbox
  CHECK(c.car.damage().frontAero() < 0.1f);
  CHECK(c.car.damage().rearAero() == 1.f);
  const float after = c.car.gripAccel(60.f);
  std::printf("open-wheel grip at 216 km/h: %.1f m/s^2 whole, %.1f without the front wing\n", before, after);
  CHECK(after < 0.8f * before);
}

TEST_CASE("a_knock_on_a_wheel_bends_the_suspension_and_the_car_pulls") {
  const Track t = Track::flat();
  auto pull = [&](float speed) {
    Car c("v12", t);
    c.car.reset({0, 0, 0}, 0.f);
    const float a = c.car.spec().wheelbase * (1.f - c.car.spec().frontWeight);
    // from the left, into the left front wheel
    if (speed > 0.f) c.car.impact(c.car.pos() + V3{a, 0.5f * c.car.spec().trackF + 0.1f, 0}, V3{0, -1, 0}, speed);
    c.car.setVelocity({25.f, 0, 0});
    RaceInput in; in.gear = 4; in.throttle = 0.3f;
    for (int i = 0; i < 3000; ++i) c.car.step(in, 1e-3f);
    std::printf("knock %.0f m/s: toe %.2f deg, lateral drift after 3 s %.2f m, broken %d\n", speed, c.car.damage().toe(0) * 57.3f,
                c.car.pos().y, int(c.car.damage().broken(0)));
    return std::make_pair(c.car.pos().y, c.car.damage().broken(0));
  };
  const auto clean = pull(0.f), bent = pull(4.f), wrecked = pull(10.f);
  CHECK(std::fabs(clean.first) < 0.3f);
  CHECK(std::fabs(bent.first) > 1.f);  // a bent track rod: it pulls to one side
  CHECK_FALSE(bent.second);
  CHECK(wrecked.second);  // a hard blow folds the corner
}

TEST_CASE("cars_that_collide_are_both_damaged_and_a_gentle_nudge_is_not") {
  const Track t = Track::flat();
  for (float closing : {3.f, 12.f}) {
    Car a("i4_na", t), b("v12", t);
    a.car.reset({0, 0, 0}, 0.f);
    b.car.reset({6.f, 0, 0}, 0.f);
    a.car.setVelocity({closing, 0, 0});
    RaceInput in;
    for (int i = 0; i < 1500; ++i) {
      carContact(a.car, b.car);
      a.car.step(in, 1e-3f);
      b.car.step(in, 1e-3f);
    }
    std::printf("closing %.1f m/s: dents %d and %d, severity %.2f and %.2f\n", closing, a.car.damage().dentCount(),
                b.car.damage().dentCount(), a.car.damage().severity(), b.car.damage().severity());
    if (closing < 4.f) {  // (each takes about half: 1.5 m/s, under the threshold)
      CHECK_FALSE(a.car.damage().any());
      CHECK_FALSE(b.car.damage().any());
    } else {
      CHECK(a.car.damage().any());
      CHECK(b.car.damage().any());
      CHECK(a.car.damage().dents()[0].at.x > 0.f);  // a's nose
      CHECK(b.car.damage().dents()[0].at.x < 0.f);  // b's tail
    }
  }
}

TEST_CASE("a_car_driven_into_a_countdown_board_strikes_it") {
  Track t = Track::layout(0);
  t.setObstacles(obstaclesFor(0));
  REQUIRE(t.obstacles().size() >= 9);  // (the boards before each corner)
  const Obstacle o = t.obstacles()[0];
  Car c("i4_na", t);
  // 12 m short of it, heading straight at it at 15 m/s
  const TrackHit q = t.query(o.x, o.y);
  const float h = t.heading(q.s);
  const V3 start{o.x - std::cos(h) * 12.f, o.y - std::sin(h) * 12.f, 0};
  c.car.reset(start, h);
  c.car.setVelocity({std::cos(h) * 15.f, std::sin(h) * 15.f, 0});
  RaceInput in; in.gear = 3;
  float passed = 0;
  int knocked = -1;
  for (int i = 0; i < 2000; ++i) {
    c.car.step(in, 1e-3f);
    if (const int k = c.car.takeKnocked(); k >= 0) { knocked = k; t.knockDown(k); }
    passed = std::fmax(passed, (c.car.pos().x - o.x) * std::cos(h) + (c.car.pos().y - o.y) * std::sin(h));
  }
  std::printf("into a board at 15 m/s: dents %d, severity %.2f, got %.2f m past its centre\n", c.car.damage().dentCount(), c.car.damage().severity(), passed);
  // a board is a light breakaway sign: the car goes through it, dented and
  // slowed (it is still drawn standing: open work)
  CHECK(c.car.damage().any());
  CHECK(c.car.damage().severity() < 0.9f);
  // and knocked it down: out of the way from then on
  CHECK(knocked == 0);
  CHECK(t.obstacles()[0].r == 0.f);
}

TEST_CASE("an_engine_stopped_by_damage_stops") {
  const Track t = Track::layout(0);
  Car c("i4_na", t);
  c.car.reset(t.startPos(), t.startHeading());
  RaceInput in; in.gear = 0; in.throttle = 0.f;
  for (int i = 0; i < 500; ++i) c.car.step(in, 1e-3f);
  const float idle = c.car.engineRpm();
  // a 20 m/s blow square on the nose (the i4's engine is in front)
  const float h = t.startHeading();
  const V3 fwd{std::cos(h), std::sin(h), 0};
  c.car.impact(c.car.pos() + fwd * (0.5f * c.car.spec().boxSize.x), fwd * -1.f, 20.f);
  REQUIRE(c.car.damage().power() <= 0.f);
  in.throttle = 1.f;  // (it no longer answers the throttle)
  for (int i = 0; i < 5000; ++i) c.car.step(in, 1e-3f);
  std::printf("engine stopped by damage: idle %.0f rpm, 5 s later %.0f rpm\n", idle, c.car.engineRpm());
  CHECK(idle > 500.f);
  CHECK(c.car.engineRpm() < 100.f);
}

TEST_CASE("a_hard_landing_bends_a_corner_and_a_soft_one_does_not") {
  const Track t = Track::flat();
  auto drop = [&](float height, Setup set) {
    Car c("i6", t, set);
    c.car.reset({0, 0, 0}, 0.f);
    c.car.lift(height);
    RaceInput in; in.gear = 0;
    for (int i = 0; i < 2500; ++i) c.car.step(in, 1e-3f);
    const Damage& d = c.car.damage();
    std::printf("dropped %.1f m (%s): toe %.2f deg, camber %.2f deg, flat %d, broken %d\n", height, set == Setup::Rally ? "rally" : "stock",
                std::fabs(d.toe(0)) * 57.3f, d.camber(0) * 57.3f, int(d.flat(0)), int(d.broken(0)));
    return d;
  };
  CHECK(drop(0.3f, Setup::Stock).toe(0) == 0.f);
  CHECK(std::fabs(drop(1.2f, Setup::Stock).toe(0)) > 0.01f);
  CHECK(drop(3.5f, Setup::Stock).broken(0));
  // a rally car stands more
  CHECK(std::fabs(drop(1.2f, Setup::Rally).toe(0)) < std::fabs(drop(1.2f, Setup::Stock).toe(0)));
}

TEST_CASE("a_roll_strikes_the_side_and_the_roof") {
  const Track t = Track::flat();
  Car c("i6", t);
  c.car.reset({0, 0, 0}, 0.f);
  c.car.lift(1.0f);
  c.car.setVelocity({12.f, -9.f, 0.f});
  c.car.spin({7.f, 0.f, 0.f});
  RaceInput in; in.gear = 0;
  for (int i = 0; i < 4000; ++i) c.car.step(in, 1e-3f);
  int side = 0, top = 0;
  for (int i = 0; i < c.car.damage().dentCount(); ++i) {
    const Dent& d = c.car.damage().dents()[size_t(i)];
    side += std::fabs(d.at.y) > 0.8f * 0.5f * c.car.spec().boxSize.y;
    top += d.at.z > 0.5f;
  }
  std::printf("rolled: %d dents, %d on the sides, %d on the roof\n", c.car.damage().dentCount(), side, top);
  CHECK(side > 0);
  CHECK(top > 0);
}

TEST_CASE("a_flat_tyre_drags_and_pulls_the_car_to_its_side") {
  const Track t = Track::flat();
  auto run = [&](bool flat) {
    Car c("i6", t);
    c.car.reset({0, 0, 0}, 0.f);
    c.car.setVelocity({25.f, 0, 0});
    if (flat) c.car.deflate(1);  // the right front
    RaceInput in; in.gear = 0;
    for (int i = 0; i < 3000; ++i) c.car.step(in, 1e-3f);
    std::printf("%s: %.1f m/s after 3 s, drifted %.2f m\n", flat ? "flat right front" : "sound", c.car.speedMs(), c.car.pos().y);
    return std::make_pair(c.car.speedMs(), c.car.pos().y);
  };
  const auto whole = run(false), flat = run(true);
  // (standing 5 cm lower it carries less than its share, so it drags less than a whole corner's load would)
  CHECK(flat.first < whole.first - 0.2f);
  CHECK(flat.second < whole.second - 0.3f);
}

TEST_CASE("pieces_come_off_a_hard_blow_and_settle_on_the_ground") {
  const Track t = Track::flat();
  Car c("i6", t);
  c.car.reset({0, 0, 0}, 0.f);
  Loose l;
  c.car.impact(c.car.pos() + V3{2.f, 0, 0}, {-1, 0, 0}, 2.5f);
  CHECK_FALSE(c.car.takeLoose(l));  // a tap
  c.car.impact(c.car.pos() + V3{2.f, 0, 0}, {-1, 0, 0}, 9.f);
  REQUIRE(c.car.takeLoose(l));
  CHECK_FALSE(c.car.takeLoose(l));
  Parts parts;
  parts.shed(c.car.pos() + l.at, l.out, {15.f, 0, 0}, l.crush, false, -1);
  CHECK(parts.all().size() > 3);
  const Parts::Ground flat = [](float, float, float& h, V3& n) { h = 0.f; n = {0, 0, 1}; return false; };
  float slid = 0.f;
  for (int i = 0; i < 1600; ++i) {
    parts.step(0.005f, flat);
    for (const Part& p : parts.all()) slid = std::max(slid, p.slide);
  }
  CHECK(slid > 3.f);   // they slide over the road, to be heard,
  CHECK(slid < 25.f);
  for (const Part& p : parts.all()) CHECK(p.slide == 0.f);  // and stop
  // each was heard to land, some more than once, and none goes on chattering
  const uint32_t landed = parts.strikes(), pieces = uint32_t(parts.all().size());
  CHECK(landed >= pieces);
  CHECK(landed < 12u * pieces);
  for (int i = 0; i < 400; ++i) parts.step(0.005f, flat);
  CHECK(parts.strikes() == landed);
  for (const Part& p : parts.all()) {
    CHECK(p.resting);
    CHECK(p.p.z < 0.03f);
    CHECK(p.p.z > 0.f);
    CHECK(std::fabs(p.rot.rotate({0, 0, 1}).z) > 0.99f);  // lying flat
    CHECK(p.p.x > 2.f);                                    // carried on the way the car was going
  }
  // a car drives through them
  const V3 before = parts.all()[0].p;
  parts.hit(before, {1, 0, 0}, {0, 1, 0}, 2.2f, 0.9f, {20.f, 0, 0});
  for (int i = 0; i < 1600; ++i) parts.step(0.005f, flat);
  CHECK(parts.all()[0].p.x > before.x + 1.f);
}

// (a slip of a sign had a mid-engined car's engine hurt by a blow to its nose)
TEST_CASE("a_mid_engined_cars_engine_is_hurt_from_behind_and_its_cooling_from_the_side") {
  const Track t = Track::flat();
  for (const char* name : {"v8_flatplane", "formula_v10"}) {
    CAPTURE(std::string(name));
    auto after = [&](V3 at, V3 push) {
      Car c(name, t);
      c.car.reset({0, 0, 0}, 0.f);
      c.car.impact(c.car.pos() + at, push, 15.f);
      REQUIRE(c.car.damage().dentCount() == 1);
      return c.car.damage();
    };
    const Damage nose = after({2.f, 0, 0}, {-1, 0, 0}), tail = after({-2.f, 0, 0}, {1, 0, 0}), side = after({-0.6f, 0.8f, 0}, {0, -1, 0});
    CHECK(tail.power() == 0.f);
    CHECK(side.power() == doctest::Approx(0.6f));
    CHECK(side.coolantLost());
    CHECK_FALSE(nose.coolantLost());
    if (nose.airbag()) CHECK(nose.power() == 0.f);  // (the airbag cuts the fuel, wherever the engine is)
    else CHECK(nose.power() == 1.f);
  }
}

TEST_CASE("a_piece_under_a_tyre_cuts_it_now_and_then_and_one_between_the_wheels_never") {
  const Parts::Ground flat = [](float, float, float& h, V3& n) { h = 0.f; n = {0, 0, 1}; return false; };
  // a shard or a wing lying at y, driven over; how many of `n` go, and that it is always the tyre there
  auto cuts = [&](bool wing, float y, float v, int wheel) {
    int cut = 0, met = 0;
    for (uint32_t k = 1; k <= 400; ++k) {
      Parts parts(k * 7919u);
      parts.shed({0, 0, 0.2f}, {1, 0, 0}, {0, 0, 0}, wing ? 0.01f : 0.045f, wing, -1);
      for (int i = 0; i < 800; ++i) parts.step(0.005f, flat);
      for (const Part& p : parts.all()) {
        ++met;
        const int w = parts.hit(p.p - V3{0, y, 0}, {1, 0, 0}, {0, 1, 0}, 0.01f, 0.95f, {v, 0, 0}, 1.55f, 0.24f);
        if (w >= 0) { ++cut; CHECK(w == wheel); }
        break;
      }
    }
    REQUIRE(met > 300);
    return float(cut) / float(met);
  };
  CHECK(cuts(true, 0.775f, 20.f, 0) == doctest::Approx(Parts::kWingCuts).epsilon(0.4));
  CHECK(cuts(true, -0.775f, 20.f, 1) > 0.05f);
  CHECK(cuts(true, 0.775f, -20.f, 2) > 0.05f);
  const float shard = cuts(false, 0.775f, 20.f, 0);
  CHECK(shard > 0.002f);
  CHECK(shard < 0.05f);
  CHECK(cuts(false, 0.f, 20.f, 0) == 0.f);
}

TEST_CASE("a_wing_in_the_air_dents_the_car_that_meets_it_and_a_shard_does_not") {
  const RaceCarSpec s = raceSpecFor("i4_na");
  const V3 wing{0.35f, 1.4f, 0.03f}, shard{0.2f, 0.12f, 0.006f};
  auto crush = [&](V3 size, float v) { return Damage::crushFor(Damage::sameAs(s, v, Parts::kilos(size), std::min(size.x, size.y))); };
  MESSAGE("met at 50 m/s: a wing of " << Parts::kilos(wing) << " kg leaves " << crush(wing, 50.f) << " m, a shard of " << Parts::kilos(shard) << " kg " << crush(shard, 50.f));
  CHECK(crush(wing, 50.f) > 0.05f);
  CHECK(crush(wing, 50.f) < 0.3f);
  CHECK(crush(wing, 15.f) == 0.f);  // (slowly: the bumper takes it)
  CHECK(crush(shard, 50.f) == 0.f);
  CHECK(Damage::sameAs(s, 20.f, s.mass, s.boxSize.y) == doctest::Approx(20.f));  // (as heavy and as wide as a car: a car)

  // thrown up ahead of a car, it is met; lying on the road, it goes under
  Parts p;
  p.shed({0, 0, 0.6f}, {1, 0, 0}, {0, 0, 0}, 0.f, true, 3);
  p.step(0.06f, [](float, float, float& h, V3& n) { h = -5.f; n = {0, 0, 1}; return false; });
  p.hit({-1.5f, 0, 0.5f}, {1, 0, 0}, {0, 1, 0}, 2.2f, 1.f, {40, 0, 0});
  CHECK(p.knock().speed > 25.f);
  CHECK(p.knock().kilos == doctest::Approx(Parts::kilos(wing)));
  p.hit({50.f, 0, 0.5f}, {1, 0, 0}, {0, 1, 0}, 2.2f, 1.f, {40, 0, 0});
  CHECK(p.knock().speed == 0.f);  // (nothing there)
  Parts q;
  q.shed({0, 0, 0.3f}, {1, 0, 0}, {0, 0, 0}, 0.f, true, 3);
  for (int i = 0; i < 1200; ++i) q.step(0.005f, [](float, float, float& h, V3& n) { h = 0.f; n = {0, 0, 1}; return false; });
  REQUIRE(q.all()[0].resting);
  q.hit({q.all()[0].p.x, q.all()[0].p.y, 0.5f}, {1, 0, 0}, {0, 1, 0}, 2.2f, 1.f, {40, 0, 0});
  CHECK(q.knock().speed == 0.f);
}

TEST_CASE("what_strikes_a_car_dents_its_nose") {
  const Track t = Track::flat();
  Car a("i4_na", t), b("i4_na", t);
  RaceCar& c = a.car;
  c.reset({0, 0, 0}, 0);
  c.setVelocity({45, 0, 0});
  c.struckBy(c.pos() + V3{2.f, 0.3f, 0.3f}, 45.f, 3.f, 0.35f);
  REQUIRE(c.damage().dentCount() == 1);
  CHECK(c.damage().dents()[0].at.x > 1.5f);
  CHECK(c.damage().dents()[0].dir.x < 0.f);
  RaceCar& d = b.car;
  d.reset({0, 0, 0}, 0);
  d.damageOn = false;
  d.struckBy({2, 0, 0.5f}, 45.f, 3.f, 0.35f);
  CHECK(d.damage().dentCount() == 0);
}

TEST_CASE("a_door_mirror_comes_off_a_hard_blow_beside_it_and_not_a_scrape") {
  for (const char* name : {"i4_na", "v12", "ev_dual_motor", "i6_pushrod", "formula_v10"}) {
    CAPTURE(name);
    const RaceCarSpec s = raceSpecFor(name);
    const float y = 0.5f * s.boxSize.y, x = s.wheelbase * (0.7f - s.frontWeight);
    Damage d;
    d.impact(s, s.openWheels, {x, y, 0}, {0, -1, 0}, 3.f);
    CHECK_FALSE(d.mirrorOff(0));
    d.impact(s, s.openWheels, {0.5f * s.boxSize.x, 0, 0}, {-1, 0, 0}, 9.f);  // (nor a blow on the nose)
    CHECK_FALSE((d.mirrorOff(0) || d.mirrorOff(1)));
    Loose l;
    while (d.takeLoose(l)) CHECK_FALSE(l.mirror);
    d.impact(s, s.openWheels, {x, y, 0}, {0, -1, 0}, 5.f);
    CHECK(d.mirrorOff(0));
    CHECK_FALSE(d.mirrorOff(1));
    int fell = 0;
    while (d.takeLoose(l)) fell += l.mirror ? 1 : 0;
    CHECK(fell == 1);
    d.impact(s, s.openWheels, {x, y, 0}, {0, -1, 0}, 6.f);  // (it is gone already)
    while (d.takeLoose(l)) CHECK_FALSE(l.mirror);
    d.impact(s, s.openWheels, {0, -0.3f, 0.5f * s.boxSize.z}, {0, 0, -1}, 5.f);  // rolled on to its right
    CHECK(d.mirrorOff(1));
    d.repair();
    CHECK_FALSE((d.mirrorOff(0) || d.mirrorOff(1)));
  }
}
