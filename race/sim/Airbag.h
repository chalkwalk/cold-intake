#pragma once
// The driver's airbag (DESIGN §17.6): when it is full, when it has gone slack, and its shape. Whether it fires is
// Damage's to say. t: seconds since the blow that fired it. No SDL or GL.
// Sources: nine drivers' bags filmed at 5,000 frames a second (NHTSA, Sullivan 1992): full in 25 ms, reaching 14
// inches from the wheel, the tethered ones; the gas lit about 12 ms into a crash (NHTSA's sled tests). Priors: 0.58 m
// across (some 60 litres), and how soon it hangs slack.
#include "vehicle/Math.h"
#include <vector>

namespace race {

struct Airbag {
  static constexpr float kSense = 0.012f, kFill = 0.025f;  // s
  static constexpr float kDeep = 0.36f, kRadius = 0.29f;   // m, full
  static constexpr float kFace = 0.10f;                    // m from the eye to what meets the bag first
  static float full(float t);   // 0 folded in the wheel .. 1 filled
  static float slack(float t);  // 0 firm .. 1 hanging
  // its cloth, 12 floats a vertex as a CarPart's: the hub at the origin, the driver on the -x side, z up along the wheel.
  // The driver's face flattens it (`eye`: the same frame)
  static void cloth(float t, V3 eye, std::vector<float>& verts);
};

}  // namespace race
