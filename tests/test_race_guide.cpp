// Help for the player (race/sim/Guide).
#include "../race/sim/CarStyle.h"
#include "../race/sim/Field.h"
#include "../race/sim/Guide.h"
#include "es/PresetIO.h"
#include <cmath>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace race;

namespace {
es::CarConfig cfg(const std::string& stem) {
  std::stringstream s;
  s << std::ifstream(std::string(ES_SOUND_DIR) + "/presets/" + stem + ".json").rdbuf();
  std::string err;
  return *es::parseConfig(s.str(), &err);
}
struct Went { float lap = 0, off = 0, most = 0; };  // m gone, s with no wheel on the road, m from the middle of the road at most
// somebody who steers as `hands` says of the car and does what the colour under their nose tells them
Went goes(const Track& t, const std::string& stem, bool help, float seconds) {
  const es::CarConfig c = cfg(stem);
  RaceCar car(withSetup(raceSpecFor(stem), aiSetupFor(t), t.cover()), c.engine, c.car, t, c.turbo);
  V3 p; float h;
  Field::gridSlot(t, 0, p, h);
  car.reset(p, h);
  const Guide g(t, car);
  Went w;
  float last = t.query(p.x, p.y).s, foot = 0.f, brake = 0.f;
  RaceInput in;
  for (float clock = 0.f; clock < seconds; clock += 1e-3f) {
    const TrackHit q = t.query(car.pos().x, car.pos().y);
    const float k = Guide::urgency(car.speedMs(), g.speedAt(q.s + 8.f + 0.2f * car.speedMs()));
    foot += std::clamp((k < 0.25f ? 1.f : 0.f) - foot, -8e-3f, 1.25e-3f);
    brake += std::clamp((k > 0.75f ? 1.f : 0.f) - brake, -8e-3f, 4e-3f);
    in.throttle = foot; in.brake = brake;
    in.steer = car.steerFor(help ? Guide::helped(0.f, g.steer(car)) : 0.f);
    const float rpm = car.speedMs() / car.spec().tyre.radius * car.gearRatio(std::max(car.gear(), 1)) * 9.5493f;
    in.gear = std::max(car.gear(), 1);
    if (rpm > 0.96f * car.redlineRpm() && car.gearRatio(in.gear + 1) > 0.f) ++in.gear;
    else if (in.gear > 1 && rpm * car.gearRatio(in.gear - 1) / car.gearRatio(in.gear) < 0.7f * car.redlineRpm()) --in.gear;
    car.step(in, 1e-3f);
    w.lap += Field::advance(t, car.pos(), last);
    bool on = false;
    for (int i = 0; i < 4; ++i) on = on || std::fabs(t.query(car.wheel(i).contact.x, car.wheel(i).contact.y).lateral) < t.tarmacHalf() + 0.8f;
    if (!on) w.off += 1e-3f;
    w.most = std::max(w.most, std::fabs(q.lateral));
  }
  MESSAGE(stem << std::string(help ? " helped: " : " alone: ") << w.lap << " m of " << t.length() << ", off " << w.off << " s, furthest out " << w.most);
  return w;
}
}  // namespace

TEST_CASE("with_the_steering_helped_and_no_hands_on_it_the_car_stays_on_the_road") {
  for (const auto& [k, stem] : {std::pair{0, "i6"}, std::pair{2, "i4_na"}, std::pair{1, "flat4_turbo_unequal"}, std::pair{2, "v8_crossplane"}, std::pair{4, "flat4_turbo_unequal"}}) {
    INFO(k << " " << stem);
    const Went w = goes(Track::layout(k), stem, true, 120.f);
    CHECK(w.lap > 2000.f);
    CHECK(w.off == 0.f);
  }
  CHECK(goes(Track::layout(2), "i4_na", false, 30.f).off > 1.f);  // (and without, it does not)
}

TEST_CASE("the_players_hands_have_their_way_over_the_help") {
  CHECK(Guide::helped(0.f, 0.6f) == doctest::Approx(0.6f));
  CHECK(Guide::helped(1.f, -1.f) >= 0.7f);
  CHECK(Guide::helped(-1.f, 1.f) <= -0.7f);
  for (float g : {-1.f, 0.f, 0.5f}) CHECK(Guide::helped(0.6f, g) > Guide::helped(0.2f, g));  // (at 1 both are all the lock there is)
}

TEST_CASE("the_line_ahead_is_green_to_go_and_red_to_brake_and_lies_on_the_road") {
  const Track t = Track::layout(0);
  const es::CarConfig c = cfg("i6");
  RaceCar car(raceSpecFor("i6"), c.engine, c.car, t, c.turbo);
  const Guide g(t, car);
  // before the slowest place on the lap
  float slow = 0.f;
  for (float s = 0.f; s < t.length(); s += 5.f) if (g.speedAt(s) < g.speedAt(slow)) slow = s;
  const auto painted = [&](float before, float v) {
    const float s = slow - before, h = t.heading(s);
    car.reset(t.centre(s), h);
    car.setVelocity({v * std::cos(h), v * std::sin(h), 0.f});
    return g.paint(car);
  };
  const auto colour = [](const std::vector<float>& v, size_t dash) { return std::pair{v[dash * 42 + 3], v[dash * 42 + 4]}; };  // (red, green)
  const auto fast = painted(60.f, 50.f), gentle = painted(60.f, 0.7f * g.speedAt(slow));
  REQUIRE(fast.size() > 42 * 14);
  CHECK(fast.size() % 42 == 0);
  CHECK(colour(fast, 12).first > 0.8f);
  CHECK(colour(fast, 12).second < 0.3f);
  CHECK(colour(gentle, 5).first < 0.3f);
  CHECK(colour(gentle, 5).second > 0.6f);
  for (size_t i = 0; i < fast.size(); i += Guide::kFloats) {
    const TrackHit q = t.query(fast[i], fast[i + 1]);
    CHECK(std::fabs(q.lateral) < t.tarmacHalf());
    CHECK(fast[i + 2] - q.height == doctest::Approx(0.015f).epsilon(0.05));
  }
}
