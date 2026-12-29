#pragma once
// A car's mirrors: where each glass sits, how its driver has set it, and what they see in it. No GL here.
#include "vehicle/Math.h"
#include "CarStyle.h"
#include <vector>

namespace race {

struct MirrorGlass {
  V3 centre;      // model frame (CarStyle.h)
  V3 n, u, v;     // out of the glass, across it, up it
  float hw, hh;   // half its width and height, m
  float power;    // its outline |a/hw|^p + |b/hh|^p = 1: 2 an ellipse, more a rounded box
  float radius;   // convex, m; 0 flat
  bool door;
  V3 view;        // the way it looks: what the driver sees in its middle
  float back;     // x its housing's back is joined at
};

struct Box3 { V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; bool any() const { return hi.x >= lo.x; } };

// half the width of a body's door mirror head, whether it is round, and its underside's height if stalks
// reach in below it; reach: half its extent across when it is turned to the driver (the models' _mBody)
struct MirrorHead { float half; bool round; float under = 0.f, reach = 0.f; };
MirrorHead mirrorHead(const std::string& body);

// from the parts' extents: the interior mirror's, and a left door mirror head's
std::vector<MirrorGlass> mirrorsFor(const CarStyle&, const Box3& interior, const Box3& door);

// where a ray from the eye goes after the glass at (a, b) metres from its middle (unit; model frame)
V3 mirrorRay(const MirrorGlass&, V3 eye, float a, float b);
// the tangents of half the picture needed to hold everything seen in it, across and up, about `view`
void mirrorField(const MirrorGlass&, V3 eye, float& across, float& up);

}  // namespace race
