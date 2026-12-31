#pragma once
// What is printed on the two dials in the dashboard: ticks, figures, a red zone and the unit, on the scale DialScale gives the car
// (DESIGN §16.51). Flat strokes a little proud of the dial, in CarPart's vertex layout, facing the driver (-x).
#include "CarModel.h"
#include "DialScale.h"
#include <vector>

namespace race {

// where a figure stands: degrees from straight up, clockwise as the driver sees it; the scale fills 250 of them
inline float dialAngle(const DialScale& s, float value) { return 250.f * (value - s.lo) / (s.hi - s.lo) - 125.f; }

// `at` and `radius` as dialPlaces gives them; red from `redFrom` on (none past the scale's end); `unit`: "mph", "km/h", "kW" or "x1000"
void dialFace(const DialScale& s, float redFrom, const char* unit, V3 at, float radius, std::vector<float>& verts);

// the screen in the single-seater's steering wheel, in the wheel's own frame (formula.sculta: 104 x 40 mm, its middle 26 mm above the hub's):
// the gear between speed (in `unit`) and engine speed (thousands), and over them a bar of the engine speed, red past the redline
constexpr float kScreenHalfWide = 0.052f, kScreenHalfHigh = 0.020f;
constexpr V3 kScreenMid{-0.016f, 0.f, 0.026f};
constexpr int kShiftLamps = 7;  // (over it, lit in turn as the redline nears)
void wheelScreen(int gear, float speed, float rpm, float redline, std::vector<float>& verts, const char* unit = "mph");

// takes the marks that every model's dials share off those two (what lies elsewhere in the part stays)
void clearDials(CarPart& marks, const V3 at[2], const float radius[2]);

}  // namespace race
