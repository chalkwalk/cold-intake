#pragma once
// How much daylight each corner of a building gets, worked out once a model: what share of the light that falls on it comes from the
// open sky, from the ground round it, and from the building itself (a roof's underside is lit by the steps below it, not by the
// grass beside them). Rays are followed from each corner over its half space, spread as the cosine; a second pass passes on what the
// surfaces they strike give back. DESIGN 16.58.
#include "CarModel.h"
#include <array>
#include <map>
#include <string>
#include <vector>

namespace race {

// sky: 1 for level ground in the open; ground: 1 for a level ceiling over it; own: the building's own light, as the share of the
// open sky's that it passes on (its surfaces' colour in it)
struct DayShare { float sky = 0, ground = 0, own = 0; };

class SceneryLight {
 public:
  // the parts that make up one building, in its own frame (z = 0 the ground)
  explicit SceneryLight(const std::vector<const std::vector<float>*>& parts);
  // the shares of a part's corners, one a vertex
  std::vector<DayShare> corners(const std::vector<float>& verts) const;
  // at a point facing n. Without `passed`, only what comes straight from the sky and the ground
  DayShare at(V3 p, V3 n, int rays = 64) const;

 private:
  struct Node { V3 lo, hi; int from = 0, n = 0, right = 0; };
  struct Hit { float t; int tri; bool back; };
  Hit cast(V3 o, V3 d) const;
  int build(std::vector<int>& order, int from, int n);
  std::vector<V3> tri_;           // three corners each, in the tree's order
  std::vector<float> grey_;       // its colour's brightness
  std::vector<int> whose_;        // which triangle it was as given
  std::vector<DayShare> direct_;  // each triangle's middle, first pass
  std::vector<Node> nodes_;
};

// the scenery's buildings (Scenery.h sceneryParts), by part. Their faces must be small enough to carry it (make_buildings.py)
std::map<std::string, std::vector<DayShare>> lightBuildings(const std::map<std::string, CarPart>& parts, const std::vector<std::string>& buildings);
// those of all buildings: read from the assets' buildings.light (some 0.4 MB, made by `es-race-laps --light`) if it fits these parts, else worked
// out here (some seconds). saveBuildings writes it
std::map<std::string, std::vector<DayShare>> buildingsLight(const std::string& dir, const std::map<std::string, CarPart>& parts);
std::map<std::string, std::vector<DayShare>> readBuildings(const std::string& file, const std::map<std::string, CarPart>& parts);  // (empty: it does not fit)
bool saveBuildings(const std::string& file, const std::map<std::string, CarPart>& parts);
// a grandstand's rows from the front, each its treads' mean, for the seats
std::array<DayShare, 10> standRows(const std::map<std::string, CarPart>& parts, const std::map<std::string, std::vector<DayShare>>& shares);
// what reaches the chest of who sits in each row, facing the track: `sitterRows` works it out (0.15 s), `kSitters` is what it gave (the
// test compares them). Taken at the steps' edges, by their feet, it was a third too little
std::array<DayShare, 10> sitterRows(const std::map<std::string, CarPart>& parts);
extern const std::array<DayShare, 10> kSitters;

}  // namespace race
