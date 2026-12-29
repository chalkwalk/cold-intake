#pragma once
// The country round a circuit, beyond its own ground: fields with hedges between them, their
// crops, and woods, out to where the hills end. Only seen, never driven on. Sizes and shares are
// priors (a lowland farm's fields are some 2 to 6 hectares).
#include <vector>
#include "Terrain.h"
#include "Track.h"

namespace race {

enum class Crop { Pasture, Hay, Barley, Plough, Wood };

struct Field {
  Crop crop;
  float edge;    // metres to the nearest boundary
  bool hedged;   // that boundary has a hedge on it
  uint32_t id;
};
Field fieldAt(float x, float y);
bool firWood(const Field&);  // a wood planted with firs (three in ten: a prior); the rest are broadleaved
// what the field's ground does to the turf's colour (1, 1, 1: the turf itself)
V3 cropTint(const Field&);

constexpr float kCountryFrom = 200.f, kCountryTo = 1250.f;  // metres from the circuit's middle line

struct CountryPlant {
  enum Kind { Broad, Fir, Shrub } kind;
  V3 p;
  float yaw, scale, tall, v;
};
std::vector<CountryPlant> countryPlants(const Track&, const Terrain&);

}  // namespace race
