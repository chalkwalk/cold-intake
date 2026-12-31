#pragma once
// What each car is called, and how it drives. The makes are made up (GOALS N4: no real ones; BrandMark.h), a model's figure is its engine's size
// (20: 2.0 litres; a roadster's in cc), and the badge is what its tail says. The engine is said beside each in the menu. How it drives follows from its spec: where the weight and the drive are, and how much of each. Power is the model's own.
#include <string>

namespace race {

struct CarName { const char* stem; const char* make; const char* model; const char* badge; const char* engine; const char* drives; };

inline constexpr CarName kCarNames[] = {
    {"ev_dual_motor", "Halden", "E2", "E2", "two motors", "Very quick and very heavy: nothing to wait for on the way out, a lot to stop on the way in"},
    {"flat4_turbo_unequal", "Tavori", "25T", "25T", "flat-4 turbo", "Grips on anything, noses wide on tarmac: brake early, then wait for the turbo and let all four pull"},
    {"formula_v10", "Fennick", "F10", "", "V10", "The faster it goes the harder it grips: trust it in quick bends, take care in slow ones"},
    {"i4_na", "Tavori", "20", "20", "inline-4", "Light, simple and forgiving: the front wheels do it all, so slow in and patient out. A good one to begin with"},
    {"i6", "Halden", "30", "30", "inline-6", "Smooth, even and easy to read: it leans, and tells you before it slides"},
    {"i6_pushrod", "Brannock", "40", "40", "pushrod inline-6", "Short, tall and slow: made for rocks and ruts, not for bends"},
    {"single", "Merrow", "Roadster 700", "700", "one cylinder", "Hardly any power and hardly any weight: never lift where you need not"},
    {"v12", "Merrow", "60", "60", "V12", "Long-legged and balanced: most of its power is near the top of the revs"},
    {"v6_60", "Merrow", "35S", "35S", "V6, supercharged", "Pulls from anywhere: feed the power in, or its rear wheels let go"},
    {"v8_crossplane", "Brannock", "60S", "60S", "cross-plane V8", "Heavy, with more pull than its rear tyres can use: brake straight, squeeze the throttle"},
    {"v8_crossplane_tube_headers", "Brannock", "60 Pickup", "60", "V8, tube headers", "Tall and nose-heavy: slow for bends, happiest off the road"},
    {"v8_flatplane", "Veltari", "45", "45", "flat-plane V8", "Sharp, with the engine behind you: quick to turn in, and to turn round if you lift in a bend"},
    {"vtwin", "Merrow", "Roadster 1850", "1850", "V-twin", "Light, and pulls from low revs: change up early"},
};

inline const CarName* carName(const std::string& stem) {
  for (const CarName& c : kCarNames) if (stem == c.stem) return &c;
  return nullptr;
}

}  // namespace race
