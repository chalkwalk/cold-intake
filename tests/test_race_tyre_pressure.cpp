// Tyre pressure (race/sim/TyrePressure.h): the gas law, and what the pressure changes.
#include "CarStyle.h"
#include "vehicle/RaceCar.h"
#include "TestConfigs.h"
#include "Track.h"
#include "vehicle/TyrePressure.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace race;

namespace {
RaceCarSpec specAt(float adjust) {
  RaceCarSpec s = raceSpecFor("i4_na");
  s.pressureAdjF = s.pressureAdjR = adjust;
  return s;
}
float side(const TyreParams& p, float fz) { return std::fabs(tyreForce(p, 30.f, 0.3f, 30.f / p.radius, fz, 1.f).fy); }
}  // namespace

TEST_CASE("a_tyre_s_air_follows_the_gas_law") {
  // GT World Challenge Asia's bulletins: at least 1.40 bar cold, 2.00 hot, for a slick at its ~93 C
  CHECK(hotBar(1.40f, 93.f) == doctest::Approx(2.0f).epsilon(0.01));
  CHECK(hotBar(2.3f, 20.f) == doctest::Approx(2.3f));
  for (const char* car : {"i4_na", "formula_v10"})
    for (Setup set : {Setup::Stock, Setup::Track, Setup::Rally}) {
      const TyrePressureSpec p = withSetup(raceSpecFor(car), set).pressure;
      CHECK(designBar(p) > p.coldBar);
      CHECK(designBar(p) < 3.f);
    }
}

TEST_CASE("pressure_softens_cornering_at_a_light_load_and_stiffens_it_at_a_heavy_one") {
  const TyreParams p;
  TyreParams hard = p;
  const PressureEffect e = pressureEffect(0.3f);
  hard.kyMax = e.kyMax; hard.kyLoad = e.kyLoad; hard.kx = e.kx;
  CHECK(side(hard, 2000.f) < 0.95f * side(p, 2000.f));
  CHECK(side(hard, 6500.f) > 1.01f * side(p, 6500.f));
  CHECK(pressureEffect(0.f).grip == 1.f);
  CHECK(pressureEffect(0.3f).grip < 1.f);
  CHECK(pressureEffect(-0.3f).grip < 1.f);
  // the patch: some 12 cm long under a car's quarter, shorter when hard. Measured trails fall 0.44 of the
  // pressure's rise (TNO's example, ppz1); the patch alone gives about that
  const float a = patchHalfLength(3500.f, 220000.f, 0.32f), b = patchHalfLength(3500.f, 220000.f * pressureEffect(0.1f).spring, 0.32f);
  CHECK(a > 0.045f);
  CHECK(a < 0.075f);
  CHECK((1.f - b / a) / 0.1f == doctest::Approx(0.44f).epsilon(0.2));
}

TEST_CASE("a_softer_tyre_sits_lower_and_rolls_less_far") {
  const Track t = Track::layout(0);
  float height[2], speed[2], bar[2];
  for (int k = 0; k < 2; ++k) {
    RaceCar c(specAt(k ? 0.5f : -0.5f), es::test::i4(), es::test::hatch(), t);
    c.reset(t.startPos(), t.startHeading());
    RaceInput in;
    in.gear = 0;
    for (int i = 0; i < 2000; ++i) c.step(in, 1e-3f);
    height[k] = c.pos().z;
    bar[k] = c.wheel(0).pressureBar;
    const float h = t.startHeading();
    c.setVelocity(V3{std::cos(h), std::sin(h), 0.f} * 20.f);
    for (int i = 0; i < 6000; ++i) c.step(in, 1e-3f);
    speed[k] = c.speedMs();
  }
  MESSAGE("half a bar under and over: " << bar[0] << ", " << bar[1] << " bar; " << 1e3f * (height[1] - height[0]) << " mm; " << speed[0] << ", " << speed[1] << " m/s left");
  CHECK(bar[1] - bar[0] == doctest::Approx(1.07f).epsilon(0.02));  // (a bar cold, at 40 C)
  CHECK(height[1] - height[0] > 0.002f);
  CHECK(height[1] - height[0] < 0.010f);
  CHECK(speed[1] > speed[0] + 0.05f);
}
