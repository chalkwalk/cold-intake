#pragma once
// The car's model: a glTF binary (.glb) built by sculta from
// libs/cars/src, common.sculta + <body>.sculta, one node per part. Parts come back in the race's
// frame (x forward, y left, z up; glTF is y-up) as triangle lists of 12 floats
// per vertex: position 3, normal 3, base colour 3 (linear), metallic,
// roughness, material kind (CarMaterial, from the glTF material's name, which
// picks the renderer's surface detail). No GL here.
#include "vehicle/Math.h"
#include <map>
#include <string>
#include <vector>

namespace race {

enum CarMaterial { kMatPlain = 0, kMatLamp = 1, kMatPaint = 2, kMatRubber = 3, kMatCarbon = 4,
                   kMatAlloy = 5, kMatGrille = 6, kMatGlass = 7, kMatFence = 8,
                   kMatConcrete = 9, kMatAdvert = 10, kMatFoliage = 12,
                   kMatHeadlamp = 13, kMatTaillamp = 14, kMatReverseLamp = 15,
                   // with detail textures (race/assets/make_textures.py)
                   kMatPlastic = 16, kMatLeather = 17, kMatFabric = 18, kMatBrushed = 19, kMatDisc = 20,
                   kMatFloodLamp = 21,
                   // world / scenery materials (race/assets/make_textures.py)
                   kMatBark = 22, kMatStone = 23, kMatBrick = 24, kMatCladding = 25, kMatArchGlass = 26,
                   kMatLacquer = 27,
                   kMatGaugeMark = 28 };  // dial marks and needles, lit with the lamps
CarMaterial carMaterialFor(const std::string& gltfMaterialName, bool emissive);

struct CarPart;
// tells a car's panes apart: 1 + Pane (Damage.h) in each vertex's metalness, which glass has no use for
void labelPanes(CarPart& glass);

struct CarPart {
  std::vector<float> verts;  // 12 floats per vertex, three vertices per triangle
  float minX = 1e9f, minY = 1e9f, minZ = 1e9f, maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;
};

// Loads every named node of the .glb; returns false (with a reason) on failure.
bool loadCarModel(const std::string& path, std::map<std::string, CarPart>& parts, std::string* error = nullptr);

// Splits every edge longer than `edge` (m) at its middle, and again until none is: a dent (Damage.h) moves a mesh's corners alone, so a coarse
// part over a fine one would leave it. Neighbours split a shared edge alike, so no crack opens; the shape stays.
// each: floats a corner, its position first.
void splitLongEdges(std::vector<float>& verts, float edge, size_t each = 12);

// The two dials of a "gauges" part, which may differ in size: the rev counter (the driver's left, +y) and
// the speedometer. at: where a needle turns, just off the face; radius: the dial's.
void dialPlaces(const CarPart& gauges, V3 at[2], float radius[2]);

}  // namespace race
