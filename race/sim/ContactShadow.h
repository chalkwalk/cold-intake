#pragma once
// Contact shadows: the dark ground under a car and under each tyre, where
// the body and the tyres hide the sky. The sun's shadow map gives the sharp
// shadow on one side; this is the soft ambient occlusion underneath, which a
// shadow map from one direction cannot give. Each is a quad on the ground with
// an opacity at each corner from how high the car stands above that corner:
// full at or below hFull, gone at or above hClear, so a corner lifting off
// (a jump, a roll, a wheel in the air) lightens its side. No GL here.
#include <algorithm>
#include <cmath>
#include "vehicle/Math.h"

namespace race {

// opacity for a height h above the ground: 1 at or below hFull, 0 at or above hClear
inline float shadowAlpha(float h, float hFull, float hClear) {
  const float a = (hClear - h) / (hClear - hFull);
  return a < 0.f ? 0.f : a > 1.f ? 1.f : a;
}

// the road under a car, as the car's own frame has it: at + along * x + across * y, `over` metres up. From where its tyres stand (0 FL, 1 FR, 2 RL,
// 3 RR, in that frame): it dives, squats and rolls over a road that does not
struct RoadUnder { float at = 0.f, along = 0.f, across = 0.f; };
inline RoadUnder roadUnderCar(const V3 (&t)[4], float over) {
  RoadUnder r;
  const float lx = 0.5f * (t[0].x + t[1].x - t[2].x - t[3].x), ly = 0.5f * (t[0].y + t[2].y - t[1].y - t[3].y);
  if (std::fabs(lx) > 0.1f) r.along = 0.5f * (t[0].z + t[1].z - t[2].z - t[3].z) / lx;
  if (std::fabs(ly) > 0.1f) r.across = 0.5f * (t[0].z + t[2].z - t[1].z - t[3].z) / ly;
  for (const V3& p : t) r.at += 0.25f * (p.z - r.along * p.x - r.across * p.y);
  r.at += over;
  return r;
}

struct ShadowInput {
  V3 pos;              // the body's centre of mass, world
  M3 rot;              // body to world
  V3 origin;           // model origin in the body frame (model point + origin = body point)
  V3 footMin, footMax; // the model's footprint (x, y) and its underside height (z of footMin)
  V3 hardpoint[4];     // body frame, 0 FL, 1 FR, 2 RL, 3 RR
  V3 contact[4];       // world: the ground under each wheel
  V3 centre[4];        // world: each wheel's centre
  float steer[4] = {0, 0, 0, 0};  // each wheel's steer angle, radians, + to the left
  float tyreRadius = 0.32f;
  float tyreHalf[4] = {0.11f, 0.11f, 0.11f, 0.11f};  // half each tyre's width
};

// one quad: corners in order round it (front left of the quad first), the
// opacity at each, and, as fractions of its length (U) and width (V) in from
// each edge, the clear rim (in) and the fade inside it (edge)
struct ShadowQuad {
  V3 corner[4];
  float alpha[4];
  float inU = 0.f, inV = 0.f, edgeU = 0.3f, edgeV = 0.3f;
};

struct ContactShadows {
  ShadowQuad body;
  ShadowQuad sky;  // the ground up to kSkyReach outside the outline (no rims): where the body hides the sky, skyHidden
  ShadowQuad wheel[4];  // the ground up to kTyreReach round where each tyre stands (inU, inV: half its length and width, m)
};

// the heights at which each quad's corners are fully dark and clear, metres:
// the body's underside stands ~0.15 m up at rest; a tyre touches at 0
constexpr float kBodyShadowFull = 0.20f, kBodyShadowClear = 0.80f;
constexpr float kWheelShadowFull = 0.02f, kWheelShadowClear = 0.25f;
// the body's quad is its footprint (the body's outline seen from above), clear
// for kBodyShadowClearRim in from the outline, then fading in over
// kBodyShadowFade: fully dark from 0.45 m inside. Prior: the owner's figures.
constexpr float kBodyShadowClearRim = 0.15f, kBodyShadowFade = 0.30f;

// Under cloud there is no sun's shadow, and all the light is the sky's. The share of an evenly bright sky that a car hides from the ground
// (cosine-weighted: a level surface's view factor). Beside a long wall of height H, d from its foot: (1 - d / sqrt(d^2 + H^2)) / 2. In from
// the edge of a slab h above the ground, x: what comes in under that edge is (1 - x / sqrt(x^2 + h^2)) / 2. Across and along the car
// multiplied together: a quarter at a corner, as it must be.
constexpr float kSkyReach = 1.4f;    // the quad's margin, m: 9 % is still hidden there, and is faded out over the last 0.6 m
constexpr float kBodyTall = 1.0f;    // the body's height for this, between the bonnet's and the roof's (a prior)
inline float skyHiddenAcross(float x, float half, float h) {  // x from the middle, half the width
  auto edge = [&](float in) { const float t = in < 0.f ? kBodyTall : h; return 0.5f * (1.f + in / std::sqrt(in * in + t * t)); };
  return std::max(edge(half - x) + edge(half + x) - 1.f, 0.f);
}
inline float skyHidden(float x, float y, float halfL, float halfW, float h) { return skyHiddenAcross(x, halfL, h) * skyHiddenAcross(y, halfW, h); }

// A tyre does the same to the ground at its foot, as a block as wide as it is, 0.55 of its radius long either way and 1.6 of it high,
// its underside kTyreGap up (the block's sizes: priors, for a round thing).
constexpr float kTyreReach = 0.42f, kTyreGap = 0.012f, kTyreLong = 0.55f, kTyreTall = 1.6f;
// How dark that leaves the ground: only the sky's light is hidden here; the sun's has its own shadow. sky, sun: what each gives level
// ground; lit: how much of the sun reaches it. In shade all of it counts, in full sun at noon about a fifth.
inline float contactShade(float hidden, float sky, float sun, float lit) { return hidden * sky / std::max(sky + lit * sun, 1e-6f); }

// The other side of that gap: the light left to a tread h radii above the road it stands on, of what it would have clear of it. Worked out for a
// round tyre as wide as you like, each piece of road under it seeing the sky past the tyre by x^2 / (x^2 + 1): this fits it within 3 % to half way
// up the axle (test_race_contact_shadow). The shader takes 0.85 of it from a tread, a tyre being narrow, and 0.3 from a side (priors).
inline float tyreOpen(float h) { return 1.f - std::exp(-3.f * std::max(h, 0.f)); }

ContactShadows contactShadows(const ShadowInput&);

}  // namespace race
