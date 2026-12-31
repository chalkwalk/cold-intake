#include <doctest/doctest.h>
#include "FrameFit.h"

using race::FrameFit;

namespace {
// a machine that takes `fixed` seconds a frame, and `whole` more for the whole picture; shown at 60 a second at most
struct Machine { float fixed, whole; float frame(float share) const { return std::max(fixed + whole * share * share, 1.f / 60.f); } };
int run(FrameFit& f, const Machine& m, float seconds) {
  int changes = 0;
  for (float t = 0.f; t < seconds;) { const float dt = m.frame(f.share()); t += dt; changes += f.frame(dt); }
  return changes;
}
}

TEST_CASE("a picture too large for the graphics shrinks until frames come in time, and settles") {
  FrameFit f;
  const Machine m{0.004f, 0.045f};
  run(f, m, 30.f);
  CHECK(m.frame(f.share()) < FrameFit::kLate);
  CHECK(f.share() > 0.5f);
  CHECK(run(f, m, 60.f) == 0);
}

TEST_CASE("where the processor is late the picture keeps its size") {
  FrameFit f;
  run(f, {0.050f, 0.001f}, 30.f);
  CHECK(f.share() == 1.f);
  CHECK(run(f, {0.050f, 0.001f}, 60.f) == 0);
}

TEST_CASE("it grows back once there is time, and tries a size that will not hold only once") {
  FrameFit f;
  run(f, {0.004f, 0.060f}, 30.f);
  const float small = f.share();
  CHECK(small < 1.f);
  run(f, {0.002f, 0.010f}, 60.f);
  CHECK(f.share() == 1.f);
  FrameFit g;
  const Machine edge{0.002f, 0.029f};  // full: 31 ms, late; the next size down 23 ms
  run(g, edge, 60.f);
  CHECK(run(g, edge, 120.f) == 0);
  CHECK(g.share() == 0.85f);
}

TEST_CASE("told the graphics' own time it aims at the rate asked for, and no smaller than asked") {
  const auto after = [](FrameFit f, float fixed, float whole) { for (int i = 0; i < 6000; ++i) f.frame(fixed + whole * f.share() * f.share()); return f.share(); };
  CHECK(after(FrameFit(60.f), 0.002f, 0.010f) == 1.f);
  CHECK(after(FrameFit(60.f), 0.002f, 0.016f) == 0.86f);   // 18 ms, then 15.8 (15.5 is the most), then 13.8
  CHECK(after(FrameFit(60.f), 0.002f, 0.040f) == 0.7f);    // out of reach: as small as allowed, which is quicker though late
  CHECK(after(FrameFit(60.f, 0.86f), 0.002f, 0.040f) == 0.86f);
  CHECK(after(FrameFit(60.f, 1.f), 0.002f, 0.040f) == 1.f);
  CHECK(after(FrameFit(30.f), 0.002f, 0.025f) == 1.f);
}
