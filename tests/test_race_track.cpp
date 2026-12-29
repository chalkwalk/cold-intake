#include <doctest/doctest.h>
#include "Track.h"
#include <cmath>
#include <string>

using namespace race;

TEST_CASE("track_is_closed_and_long") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    CHECK(t.length() > (t.trail() ? 1500.f : 2000.f));  // (a 4x4 course is driven at a walk)
    CHECK(t.length() < (t.kind() == TrackKind::Rally ? 8000.f : 5000.f));
    const V3 a = t.centre(0.f), b = t.centre(t.length() - 0.5f);
    CHECK(len(a - b) < 1.5f);
  }
  CHECK(Track::layouts() == 11);
}

TEST_CASE("every_layout_keeps_its_runoffs_apart_and_its_corners_driveable") {
  // two stretches of track not adjacent along it stay further apart than both
  // run-offs (so walls never cross the tarmac), and no corner is tighter than
  // a 30 m hairpin
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    float sep = 1e9f, rmin = 1e9f;
    const float L = t.length();
    for (float a = 0; a < L; a += 4.f)
      for (float b = a + 200.f; b < L && L - (b - a) > 200.f; b += 4.f)
        sep = std::fmin(sep, len(t.centre(a) - t.centre(b)));
    for (float s = 0; s < L; s += 2.f) {
      float dh = t.heading(std::fmod(s + 10.f, L)) - t.heading(std::fmod(s - 10.f + L, L));
      while (dh > 3.14159265f) dh -= 6.2831853f;
      while (dh < -3.14159265f) dh += 6.2831853f;
      rmin = std::fmin(rmin, 20.f / std::fmax(std::fabs(dh), 1e-6f));
    }
    MESSAGE(std::string(Track::layoutName(li)) << ": " << L << " m, closest approach " << sep << " m, tightest radius " << rmin << " m");
    CHECK(sep > 2.f * t.runoff() + 40.f);
    CHECK(rmin > (t.kind() == TrackKind::Rally ? 10.f : 30.f));  // (a stage's hairpins are tighter)
  }
}

TEST_CASE("start_is_tarmac") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    const V3 p = t.startPos();
    const TrackHit h = t.query(p.x, p.y);
    CHECK(h.type == t.roadSurface());
    CHECK(h.normal.z > (t.kind() == TrackKind::Speedway ? 0.94f : 0.99f));  // (a speedway starts on its tri-oval's 18 degrees)
    CHECK(std::fabs(h.height - p.z) < 0.05f);
  }
}

TEST_CASE("lateral_bands") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.trail()) continue;  // (its obstacles are its own: tests/test_race_trail.cpp)
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    const float s = 0.5f * t.length();  // (away from the pit lane and its exit)
    const V3 c = t.centre(s);
    const float hd = t.heading(s);
    const V3 left{-std::sin(hd), std::cos(hd), 0};
    auto at = [&](float off) { const V3 p = c + left * off; return t.query(p.x, p.y); };
    for (float off : {0.f, 7.f, 15.f, 30.f}) CHECK(std::fabs(at(off).lateral - off) < 0.1f);
    const SurfaceType t0 = at(0).type, t7 = at(7).type, t15 = at(15).type, t30 = at(30).type;
    CHECK(t0 == t.roadSurface());
    if (t.kind() == TrackKind::Speedway) {
      // the apron and the grass on the inside; the wall at the road's edge outside
      CHECK(t7 == SurfaceType::Tarmac);
      CHECK(t15 == SurfaceType::Grass);
      CHECK(at(-6.5f).type == SurfaceType::Tarmac);
      CHECK(at(-7.5f).type == SurfaceType::Wall);
      continue;
    }
    if (t.kind() == TrackKind::Rally) {
      // the gravel road, its grass verge, then the trees
      CHECK((at(4.5f).type == t.vergeSurface() || at(4.5f).type == t.roadSurface()));  // (its edge wanders)
      CHECK(t7 == (t.cover() == Cover::Snow ? SurfaceType::DeepSnow : SurfaceType::Wall));
      continue;
    }
    if (t.kind() == TrackKind::Street) {
      // the road and its gutter, then the wall
      CHECK(at(6.f).type == SurfaceType::Tarmac);
      CHECK(t7 == SurfaceType::Wall);
      continue;
    }
    CHECK((t7 == SurfaceType::Kerb || t7 == SurfaceType::Grass || t7 == SurfaceType::Gravel));
    CHECK((t15 == SurfaceType::Grass || t15 == SurfaceType::Gravel));
    CHECK(t30 == SurfaceType::Wall);
  }
}

TEST_CASE("height_is_continuous") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    float prev = t.query(t.centre(0).x, t.centre(0).y).height, worst = 0;
    for (float s = 0.5f; s < t.length(); s += 0.5f) {
      const V3 c = t.centre(s);
      const float h = t.query(c.x, c.y).height;
      worst = std::fmax(worst, std::fabs(h - prev));
      prev = h;
    }
    MESSAGE("largest height step along the centre line: " << worst << " m");
    if (!t.trail()) CHECK(worst < (t.kind() == TrackKind::Rally ? 0.12f : 0.05f));  // (a stage's crests are 1 in 8)
  }
}

// Circuit rules (FIA Appendix O, 7.5): 1.5-3 % of cross-fall on straights to
// drain them, corners banked up to 10 % and never the wrong way
TEST_CASE("roads_drain_and_corners_are_banked") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.kind() == TrackKind::Speedway || t.trail()) continue;  // (a trail is as it lies: tests/test_race_trail.cpp)
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    float most = 0, leastFall = 1;
    int adverse = 0;
    for (float s = 0; s < t.length(); s += 5.f) {
      const V3 c = t.centre(s);
      const float hd = t.heading(s), b = t.bank(s);
      const V3 l{-std::sin(hd), std::cos(hd), 0};
      auto h = [&](float lat) { const V3 p = c + l * lat; return t.query(p.x, p.y).height - surface(t.roadSurface()).bumpAmp * 0.5f; };
      const float e = t.tarmacHalf() - 0.3f;
      leastFall = std::fmin(leastFall, std::fmax(std::fabs(h(e) - h(0)), std::fabs(h(-e) - h(0))) / e);
      most = std::fmax(most, std::fabs(b));
      float dh = t.heading(std::fmod(s + 10.f, t.length())) - t.heading(std::fmod(s - 10.f + t.length(), t.length()));
      while (dh > 3.14159265f) dh -= 6.2831853f;
      while (dh < -3.14159265f) dh += 6.2831853f;
      if (std::fabs(dh / 20.f) > 1.f / 150.f && b * dh < -1e-4f) ++adverse;
    }
    MESSAGE(layout << ": banked up to " << most * 100.f << " %, least fall " << leastFall * 100.f << " %");
    CHECK(most > 0.01f);
    CHECK(most <= 0.10f);
    CHECK(leastFall > 0.011f);
    CHECK(adverse == 0);
  }
}

TEST_CASE("speedway_is_banked_as_a_superspeedway") {
  const Track t = Track::layout(5);
  CHECK(t.kind() == TrackKind::Speedway);
  CHECK(std::fabs(t.length() - 4000.f) < 1.f);
  auto deg = [&](float s) { return std::atan(t.bank(s)) * 57.29578f; };
  float most = 0;
  for (float s = 0; s < t.length(); s += 5.f) most = std::fmax(most, deg(s));
  CHECK(deg(0.f) == doctest::Approx(18.f).epsilon(0.02));
  CHECK(most == doctest::Approx(31.f).epsilon(0.02));
  CHECK(deg(2000.f) == doctest::Approx(3.f).epsilon(0.05));
}

// the normal the tyres push against is the surface's own
TEST_CASE("normals_match_the_ground") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.kind() == TrackKind::Rally) continue;  // (its bumps are not in the normal)
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    float worst = 0;
    for (float s = 3.f; s < t.length(); s += 17.f)
      for (float lat : {-4.f, 0.f, 4.f}) {
        const float hd = t.heading(s);
        const V3 p = t.centre(s) + V3{-std::sin(hd), std::cos(hd), 0} * lat;
        const float d = 1.5f;
        const float gx = (t.query(p.x + d, p.y).height - t.query(p.x - d, p.y).height) / (2 * d);
        const float gy = (t.query(p.x, p.y + d).height - t.query(p.x, p.y - d).height) / (2 * d);
        worst = std::fmax(worst, len(norm(V3{-gx, -gy, 1}) - t.query(p.x, p.y).normal));
      }
    CHECK(worst < 0.03f);
  }
}

// The Forest stage's contours: crests that throw a car up, ditches, ruts
TEST_CASE("the_stage_has_jumps_ditches_and_ruts") {
  const Track t = Track::layout(4);
  REQUIRE(t.jumps().size() >= 3);
  for (const auto& j : t.jumps()) {
    auto z = [&](float s) { return t.centre(s).z; };
    // against the road's height either side, and its curve over the crest
    const float up = z(j.s) - 0.5f * (z(j.s - j.half) + z(j.s + j.half)), curve = (z(j.s - 4.f) + z(j.s + 4.f) - 2.f * z(j.s)) / 16.f;
    MESSAGE("jump at " << j.s << " m: " << up << " m high, leaves the ground from " << std::sqrt(9.81f / -curve) * 3.6f << " km/h");
    CHECK(up > 0.4f);
    CHECK(std::sqrt(9.81f / -curve) < 28.f);
    CHECK(std::sqrt(9.81f / -curve) > 14.f);
  }
  int ditch = 0, n = 0;
  float deepest = 0;
  for (float s = 0; s < t.length(); s += 5.f)
    for (float side : {-1.f, 1.f}) {
      ++n;
      if (t.ditch(s, side) < 0.9f) continue;
      ++ditch;
      const float hd = t.heading(s);
      const V3 l{-std::sin(hd), std::cos(hd), 0}, a = t.centre(s) + l * (side * t.tarmacHalf()), b = t.centre(s) + l * (side * (t.tarmacHalf() + 2.1f));
      deepest = std::fmax(deepest, t.query(a.x, a.y).height - t.query(b.x, b.y).height);
    }
  MESSAGE("ditch beside " << 100 * ditch / n << " % of the road, up to " << deepest << " m deep");
  CHECK(ditch * 5 > n);
  CHECK(deepest > 0.35f);
  CHECK(deepest < 0.9f);
}

// ISO 8608: a road of class C has Gd = 256e-6 m³ at 0.1 cycles/m; the rms
// slope over the wavelengths a car feels says which class a profile is
TEST_CASE("surfaces_are_as_rough_as_their_class") {
  auto rmsStep = [](int li) {
    const Track t = Track::layout(li);
    double sum = 0;
    int n = 0;
    float prev = 0;
    for (float s = 100.f; s < 1500.f; s += 1.f) {
      const V3 c = t.centre(s);
      const float h = t.query(c.x, c.y).height - c.z;
      if (n++) sum += double(h - prev) * (h - prev);
      prev = h;
    }
    return std::sqrt(sum / n);
  };
  const float gp = float(rmsStep(0)), stage = float(rmsStep(4));
  MESSAGE("rms height change over 1 m: Grand Prix " << gp * 1000.f << " mm, stage " << stage * 1000.f << " mm");
  // for a spectrum G·(n0/n)², the mean square change over a length d is
  // 2 pi² G n0² d; the middle of the road averages the two half-alike profiles (x 0.75)
  auto theory = [](float G) { return std::sqrt(2.f * 9.8696f * G * 0.01f * 0.75f); };
  CHECK(gp == doctest::Approx(theory(8e-6f)).epsilon(0.25));
  CHECK(stage == doctest::Approx(theory(160e-6f)).epsilon(0.25));
}

TEST_CASE("track_has_kerbs_and_gravel") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.kind() != TrackKind::Circuit) continue;  // (a street has walls, no kerbs or gravel)
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    int kerb = 0, gravel = 0;
    for (float s = 0; s < t.length(); s += 2.f) {
      const V3 c = t.centre(s);
      const float hd = t.heading(s);
      const V3 left{-std::sin(hd), std::cos(hd), 0};
      for (float side : {-1.f, 1.f}) {
        const V3 k = c + left * (side * 6.6f), g = c + left * (side * 15.f);
        kerb += t.query(k.x, k.y).type == SurfaceType::Kerb;
        gravel += t.query(g.x, g.y).type == SurfaceType::Gravel;
      }
    }
    MESSAGE("kerb samples " << kerb << ", gravel samples " << gravel);
    CHECK(kerb > 100);
    CHECK(gravel > 50);
  }
}

TEST_CASE("tarmac_spans_the_track_width_everywhere") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    const std::string layout = Track::layoutName(li);
    CAPTURE(layout);
    int bad = 0, n = 0;
    for (float s = 0; s < t.length(); s += 2.f) {
      const V3 c = t.centre(s);
      const float h = t.heading(s);
      const V3 left{-std::sin(h), std::cos(h), 0};
      for (float lat = -(t.tarmacHalf() - 0.2f); lat <= t.tarmacHalf() - 0.2f; lat += 0.4f) {
        // (a stage's edge wanders, and is a mixture for half a metre either side of itself)
        if (t.kind() == TrackKind::Rally && std::fabs(lat) > t.roadEdge(s, lat) - 0.5f) continue;
        const V3 p = c + left * lat;
        const TrackHit q = t.query(p.x, p.y);
        ++n;
        if (q.type != t.roadSurface() && !(t.trail() && (q.type == SurfaceType::Sand || q.type == SurfaceType::Mud || q.type == SurfaceType::Rock))) {
          if (bad < 12) MESSAGE("s " << s << " lat " << lat << ": " << surfaceName(q.type) << " (query lateral " << q.lateral << ", inward " << q.inward << ", s " << q.s << ")");
          ++bad;
        }
      }
    }
    MESSAGE(bad << " of " << n << " points on the tarmac are not tarmac");
    CHECK(bad == 0);
  }
}

// Owner, 2026-12-23: a real trap's edge is glued with resin, out to three kerbs' width from the tarmac, kerb or
// none; the bed beyond is unevenly deep, not raked into waves.
TEST_CASE("a_gravel_traps_edge_is_glued_and_its_bed_uneven") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.kind() != TrackKind::Circuit) continue;
    CAPTURE(li);
    int loose = 0;
    float low = 1e9f, high = -1e9f, step = 0.f;
    for (float s = 0; s < t.length(); s += 1.f) {
      const V3 c = t.centre(s);
      const float hd = t.heading(s);
      const V3 left{-std::sin(hd), std::cos(hd), 0};
      for (float side : {-1.f, 1.f}) {
        auto at = [&](float past) { const V3 p = c + left * (side * (t.tarmacHalf() + past)); return t.query(p.x, p.y); };
        if (t.trapEnd(s, side) < Track::kTrapRound) continue;  // (its ends are rounded off, away from the tarmac: below)
        if (at(9.f).type != SurfaceType::Gravel || at(Track::kBonded + 0.1f).type != SurfaceType::Gravel) continue;
        ++loose;
        CHECK(at(Track::kBonded - 0.1f).type == SurfaceType::Bonded);
        const SurfaceType near = at(0.6f).type;
        CHECK((near == SurfaceType::Kerb || near == SurfaceType::Bonded));
        // the bed against a straight line from the strip to the trap's far edge
        const float a = at(Track::kBonded).height, z = at(6.f).height, b = at(8.4f).height;
        const float dz = z - a - (b - a) * 0.5f;
        low = std::min(low, dz); high = std::max(high, dz);
        for (float d = Track::kBonded - 0.5f; d < 9.f; d += 0.1f) step = std::max(step, std::fabs(at(d + 0.1f).height - at(d).height));
      }
    }
    MESSAGE("trap samples " << loose << ", bed " << low << " to " << high << " m, largest step in 10 cm " << step);
    CHECK(loose > 50);
    CHECK(high - low > 0.06f);
    CHECK(step < 0.03f);  // nothing to trip over
  }
}

TEST_CASE("behind_an_inside_kerb_lies_painted_tarmac_that_grips_as_the_road_does") {
  const Track t = Track::layout(0);
  int painted = 0;
  for (float s = 0.f; s < t.length(); s += 5.f) {
    const V3 c = t.centre(s);
    const float h = t.heading(s);
    for (float side : {-1.f, 1.f}) {
      auto at = [&](float off) { return t.query(c.x - std::sin(h) * side * off, c.y + std::cos(h) * side * off); };
      const float half = t.tarmacHalf();
      if (at(half + 2.4f).type != SurfaceType::Painted) continue;
      ++painted;
      CHECK(at(half + 0.6f).type == SurfaceType::Kerb);
    }
  }
  CHECK(painted > 20);
  // (FIA 3503-2019: within -5 and +10 of the asphalt's wet skid resistance)
  CHECK(surface(SurfaceType::Painted).grip == surface(SurfaceType::Tarmac).grip);
  CHECK(wetGrip(SurfaceType::Painted, 1.f, 20.f, false) == wetGrip(SurfaceType::Tarmac, 1.f, 20.f, false));
}

TEST_CASE("the_pit_lane_opens_from_the_track_and_closes_onto_it") {
  for (int layout : {0, 1, 2, 5}) {
    CAPTURE(layout);
    const Track t = Track::layout(layout);
    const Track::PitLane& p = t.pitLane();
    REQUIRE(p.exists);
    CHECK(p.paved >= p.outer);
    const float L = t.length(), len = std::fmod(p.to - p.from + L, L), half = t.tarmacHalf();
    auto width = [&](float x) {  // of paving, x metres past its start
      const float s = std::fmod(p.from + x + 2.f * L, L);
      int n = 0;
      for (float l = half + 0.05f; l < p.paved + 1.f; l += 0.1f) n += t.inPitLane(s, p.side * l) ? 1 : 0;
      return 0.1f * float(n);
    };
    CHECK(width(0.5f * len) == doctest::Approx(p.paved - p.inner).epsilon(0.05));  // to the wall before the garages
    CHECK(width(-119.f) < 0.3f); CHECK(width(len + 119.f) < 0.3f);
    CHECK(width(-121.f) == 0.f); CHECK(width(len + 121.f) == 0.f);
    for (float x = -122.f; x < len + 122.f; x += 1.f) CHECK(std::fabs(width(x + 1.f) - width(x)) < 0.75f);  // no steps
    CHECK_FALSE(t.inPitLane(std::fmod(p.from + 10.f, L), -p.side * 0.5f * (p.inner + p.outer)));  // one side only
    // grass keeps its own width off the paving
    const float sm = std::fmod(p.from + 0.5f * len, L);
    CHECK_FALSE(t.inPitLane(sm, p.side * (p.inner - 0.3f)));
    CHECK(t.besidePitLane(sm, p.side * (p.inner - 0.3f), 0.35f));
    CHECK_FALSE(t.besidePitLane(sm, p.side * (p.inner - 0.4f), 0.35f));
  }
}

TEST_CASE("a_gravel_traps_ends_are_rounded_and_meet_its_tyre_wall") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    if (t.kind() != TrackKind::Circuit) continue;
    CAPTURE(li);
    int ends = 0;
    for (float side : {-1.f, 1.f}) {
      auto from = [&](float s) {  // where the stones begin, out from the tarmac (999: none)
        const V3 c = t.centre(s);
        const float hd = t.heading(s);
        const V3 left{-std::sin(hd), std::cos(hd), 0};
        for (float l = t.tarmacHalf() + Track::kKerbWidth + 0.1f; l < t.runoff(); l += 0.1f) {
          const V3 p = c + left * (side * l);
          const SurfaceType y = t.query(p.x, p.y).type;
          if (y == SurfaceType::Gravel || y == SurfaceType::Bonded) return l;
        }
        return 999.f;
      };
      float was = from(0.f);
      for (float s = 1.f; s < t.length(); s += 1.f) {
        const float is = from(s);
        if (was > 900.f && is < 900.f && t.trapEnd(s + 13.f, side) > 12.f) {
          ++ends;
          CHECK(is > t.runoff() - Track::kTrapFoot - 0.65f * (t.runoff() - t.tarmacHalf()));
          float last = is;
          for (float d = 1.f; d < 12.f; d += 1.f) { const float now = from(s + d); CHECK(now <= last + 0.15f); last = now; }
        }
        was = is;
      }
    }
    MESSAGE("trap ends " << ends);
    CHECK(ends >= 3);
  }
}

TEST_CASE("the ground is whole: each strip's last row lies on its first") {
  for (int li = 0; li < Track::layouts(); ++li) {
    const Track t = Track::layout(li);
    CAPTURE(li);
    float worst = 0.f, longest = 0.f;
    for (const auto& st : t.meshStrips()) {
      const size_t n = st.pos.size();
      for (size_t k = 0; k < 2; ++k) worst = std::max(worst, len(st.pos[k] - st.pos[n - 2 + k]));
      for (size_t k = 2; k < n; k += 2) longest = std::max(longest, st.s[k] - st.s[k - 2]);
      CHECK(st.s[n - 1] == t.length());
    }
    CHECK(worst < 0.01f);
    CHECK(longest < 2.1f);
  }
}

TEST_CASE("the paved half reaches to where the tarmac ends") {
  // (what the renderer lays soil and worn grass from: a speedway's apron lies beyond the road's edge, on its inside)
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track& t = Track::layout(k);
    if (t.kind() != TrackKind::Speedway) continue;
    const float in = -t.outerSide(), edge = t.pavedHalf(in), s = 500.f, h = t.heading(s);
    CHECK(edge > t.tarmacHalf() + 1.f);
    CHECK(t.pavedHalf(-in) == t.barrier(-in));  // (to the wall)
    auto at = [&](float lat) { const V3 c = t.centre(s); return t.query(c.x - std::sin(h) * lat, c.y + std::cos(h) * lat).type; };
    CHECK(at(in * (edge - 0.3f)) == SurfaceType::Tarmac);
    CHECK(at(in * (edge + 0.3f)) == SurfaceType::Grass);
  }
}
