// The height a setup stands a car at: what is drawn, what strikes the ground and the centre of gravity go together.
#include "CarModel.h"
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "SkidPlate.h"
#include "TestConfigs.h"
#include "Track.h"
#include <cmath>
#include <string>
#include <doctest/doctest.h>

using namespace race;

namespace {
const char* const kCars[] = {"i6", "ev_dual_motor", "v12", "i4_na", "v8_crossplane", "flat4_turbo_unequal", "single", "v6_60", "v8_flatplane", "v8_crossplane_tube_headers", "i6_pushrod", "formula_v10"};
}

TEST_CASE("a_setup_moves_the_body_with_its_centre_of_gravity") {
  for (const char* car : kCars) {
    CAPTURE(car);
    const RaceCarSpec stock = raceSpecFor(car);
    CHECK(stock.bodyUp == 0.f);
    for (Setup set : {Setup::Track, Setup::Rally, Setup::Drift})
      for (Cover cover : {Cover::Gravel, Cover::Tarmac, Cover::Snow, Cover::Earth}) {
        const RaceCarSpec s = withSetup(stock, set, cover);
        CHECK(s.cgHeight - stock.cgHeight == doctest::Approx(s.bodyUp));
        CHECK(floorOf(s) - floorOf(stock) == doctest::Approx(s.bodyUp));
        CHECK(s.modelZ() == doctest::Approx(stock.modelZ()));  // (the body keeps its place about its own middle)
      }
    if (!stock.openWheels) CHECK(floorOf(withSetup(stock, Setup::Track)) < floorOf(stock));
    CHECK(floorOf(withSetup(stock, Setup::Rally, Cover::Earth)) > floorOf(withSetup(stock, Setup::Track)) + 0.05f);
  }
}

TEST_CASE("the_floor_that_strikes_the_ground_is_the_one_drawn") {
  static const char* const kWheels[] = {"tyre", "rim", "disc", "caliper", "upright", "arm_", "spring", "damper", "wheel_steer", "axle", "leaf", "needle", "mudflaps"};
  for (const char* car : kCars) {
    const RaceCarSpec s = raceSpecFor(car);
    if (s.openWheels) continue;
    CAPTURE(car);
    std::map<std::string, CarPart> parts;
    std::string err;
    REQUIRE_MESSAGE(loadCarModel(std::string(ES_SOURCE_DIR "/libs/cars/models/") + carStyleFor(car).model, parts, &err), err);
    float front = -1e9f, floor = 1e9f, nose = 1e9f;
    auto each = [&](auto&& f) {
      for (const auto& [name, p] : parts) {
        bool on = true;
        for (const char* w : kWheels) on = on && name.rfind(w, 0) != 0;
        if (on) for (size_t i = 0; i + 11 < p.verts.size(); i += 12) f(p.verts[i], p.verts[i + 2]);
      }
    };
    each([&](float x, float) { front = std::max(front, x); });
    each([&](float x, float z) { if (std::fabs(x) < 0.9f) floor = std::min(floor, z); if (x > front - 0.35f) nose = std::min(nose, z); });
    CHECK(floorOf(s) == doctest::Approx(floor).epsilon(0.06));
    CHECK(s.noseUp == doctest::Approx(nose).epsilon(0.02));
    // and a guard fits under it, no more than a hand's breadth lower
    const CarPart plate = makeSkidPlate(parts, carStyleFor(car).body, 0.5f * carStyleFor(car).wheelbase);
    if (carStyleFor(car).body == "trail") { CHECK(plate.verts.empty()); continue; }
    REQUIRE_FALSE(plate.verts.empty());
    CHECK(plate.minZ > std::min(floor, nose) - 0.03f);
    CHECK(plate.maxX < front);
  }
}

TEST_CASE("rocks_break_a_low_nose_and_spare_a_raised_one") {
  const Track t = Track::layout(8);
  const TrailPart* rocks = nullptr;
  for (const TrailPart& p : t.trailParts()) if (p.kind == TrailPart::Rocks) { rocks = &p; break; }
  REQUIRE(rocks);
  auto over = [&](Setup set, float v) {
    RaceCar c(withSetup(raceSpecFor("ev_dual_motor"), set, t.cover()), es::test::i4(), es::test::hatch(), t);
    c.reset(t.centre(rocks->s0 - 12.f), t.heading(rocks->s0 - 12.f));
    RaceInput in;
    float held = 0.f;
    for (float time = 0; time < 40.f; time += 1e-3f) {
      const TrackHit q = t.query(c.pos().x, c.pos().y);
      if (q.s > rocks->s1 + 5.f) break;
      const V3 rel = c.rot().toMat3().transpose().mul(t.centre(q.s + 5.f + c.speedMs()) - c.pos());
      const float e = v - c.speedMs();
      held = std::fmin(std::fmax(held + 0.35f * e * 1e-3f, 0.f), 0.9f);
      in.steer = std::fmin(std::fmax(2.f * std::atan2(rel.y, rel.x), -1.f), 1.f);
      in.throttle = std::fmin(std::fmax(held + 0.35f * e, 0.f), 1.f);
      in.brake = std::fmin(std::fmax(-0.5f * (e + 0.5f), 0.f), 1.f);
      c.step(in, 1e-3f);
    }
    float deep = 0.f;
    for (const Dent& d : c.damage().dents()) deep = std::fmax(deep, d.depth);
    int pieces = 0;
    for (Damage d = c.damage();;) { Loose l; if (!d.takeLoose(l)) break; ++pieces; }
    MESSAGE(std::string(set == Setup::Track ? "track " : "off-road ") << v << " m/s: deepest dent " << deep << " m, pieces " << pieces << ", severity " << c.damage().severity());
    return deep;
  };
  CHECK(over(Setup::Rally, 3.f) < 0.01f);  // at a walk, not marked
  const float low = over(Setup::Track, 6.f), high = over(Setup::Rally, 6.f);
  CHECK(low > 0.08f);
  CHECK(high < 0.6f * low);
  CHECK(over(Setup::Rally, 9.f) > 0.04f);  // too fast: its bumper goes too, plates or no plates
}
