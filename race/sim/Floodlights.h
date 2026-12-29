#pragma once
// The circuit's floodlights by night: every light pole's lamp head (scenery
// "light_pole", 18 m up, aimed across the track) summed into a map of the
// horizontal illuminance on the ground, baked once per circuit for the shader.
#include "Scenery.h"
#include "Terrain.h"
#include "Track.h"
#include <vector>

namespace race {

struct FloodMap {
  float x0 = 0, y0 = 0, cell = 2;  // world position of texel (0,0)'s centre, and its size (m)
  int nx = 0, ny = 0;
  std::vector<float> lux;  // nx * ny, row-major from y0
  // each lamp head's intensity toward angle th off its aim: k exp(-(th/40 deg)^2)
  // candela, so the illuminance it gives at r metres, normal to it, is that / r^2
  float k = 0;
  float at(float x, float y) const;  // bilinear, 0 off the map
};

// Average horizontal illuminance on the track's tarmac: between the ~500 lux
// that sports-lighting standards ask of competition venues and the higher
// levels of televised night races (a prior).
constexpr float kFloodTarmacLux = 800.f;

// the lamp heads of the poles among `scenery`: positions (m) and aim (unit)
struct FloodLamp { V3 pos, aim; };
std::vector<FloodLamp> floodLamps(const Track&, const std::vector<SceneryInstance>& scenery);
// a lamp's illuminance (lux) at p on a face normal to the light
float floodIlluminance(const FloodLamp&, float k, V3 p);
// The key lights on a car at p: the four floodlights giving it the most light
// (illuminance normal to each), strongest first. So that nothing switches at
// once as the car moves, each one's weight fades in as it rises above the
// fifth strongest (full at 1.5x it), and the first two's shadows each fade
// out as the third catches up (full at 1.6x it, gone when level).
struct KeyLights {
  int n = 0;
  int lamp[4] = {-1, -1, -1, -1};  // indices into the lamps
  float lux[4] = {0, 0, 0, 0}, weight[4] = {0, 0, 0, 0}, shadow[2] = {0, 0};
};
KeyLights keyLightsAt(const std::vector<FloodLamp>&, float k, V3 p);
FloodMap bakeFloodlights(const Track&, const Terrain&, const std::vector<FloodLamp>&, float meanTarmacLux = kFloodTarmacLux);

}  // namespace race
