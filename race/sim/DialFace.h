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

// the electric car's middle screen (fastback.sculta: 330 x 104 mm, its face at x 0.571): on the left the circuit it is on, on the right how full
// its battery is. `places`: the circuit's middle, all the way round
struct CircuitMap {
  float scale = 0.f;   // m on the screen for one on the road
  bool turned = false; // (a quarter, where it fits better so)
  V3 mid;              // the road's place that is at the map's middle
  V3 on(V3 place) const;  // where that is on the screen (the car's frame)
};
CircuitMap circuitMap(const std::vector<V3>& places, bool closed, std::vector<float>& verts);
void circuitDot(std::vector<float>& verts);  // round the origin: the car on it, moved to CircuitMap::on
void batteryFace(float charge, std::vector<float>& verts);  // charge: 0 to 1
void clearScreen(CarPart&);  // of the made up map and lines the model carries there

// takes the marks that every model's dials share off those two (what lies elsewhere in the part stays)
void clearDials(CarPart& marks, const V3 at[2], const float radius[2]);

// text as strokes from (ax, ay) to (bx, by), one unit high, its middle at 0
struct LetterStroke { float ax, ay, bx, by; };
std::vector<LetterStroke> letterStrokes(const std::string&);

}  // namespace race
