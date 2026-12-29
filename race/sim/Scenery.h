#pragma once
// Track scenery: instances of the parts in race/assets/scenery.glb (trees,
// catch fence, pit building, grandstands, tower, marshal posts, billboards)
// placed round the circuit and baked into one world-space triangle list, in
// the car model's 12-float vertex format (CarModel.h). No GL here.
#include "CarModel.h"
#include "Terrain.h"
#include "Track.h"
#include <map>
#include <string>
#include <vector>

namespace race {

struct SceneryInstance {
  std::string part;   // also draws part + "_..." companions (see sceneryParts)
  V3 pos;             // base, on the ground
  float yaw = 0;      // radians; the part's +x along this heading
  float scale = 1, stretchX = 1;
  V3 tint{1, 1, 1};
  V3 up{0, 0, 1};  // a parked car sits as the ground slopes
  int sign = -1;           // which picture its board carries (signCell)
  float rise = 0;  // a speedway's fence: how much higher the bay's far end stands
  float legLeft = 0, legRight = 0;  // what spans the road: from pos.z to the ground at its legs, left (+x) and right
};
// a stage's clearings, where people park and put up their gazebos: along the road from s - kClearHalf to
// s + kClearHalf, on one side (+ left), from the tree line to the thicket
struct Clearing { float s, side; };
constexpr float kClearHalf = 19.f;
std::vector<Clearing> clearings(const Track&);
// the gantries and bridges that span the road, their legs either side of it
bool spansRoad(const std::string& part);
bool inClearing(const Track&, const std::vector<Clearing>&, float x, float y);

// where everything goes (deterministic)
std::vector<SceneryInstance> placeScenery(const Track&, const Terrain&);
// what of the scenery a car can strike: anything placed inside the barrier
// (on a circuit, the countdown boards in the run-off), worked out once per
// layout and kept
const std::vector<Obstacle>& obstaclesFor(int layout);
// every tree of a layout's scenery, for a camera's line of sight: x, y and the
// crown's radius (m); computed once per layout
const std::vector<V3>& treesFor(int layout);
// how much of the rain heard at p falls on leaves (0 .. 1): the crowns within 50 m against all the ground there, each by 1/r^2 from an ear
// 2 m up; half of it covered counts as a wood (a prior)
float leafiness(int layout, V3 p);
// a stage's wood, as drawn (deterministic; seeds: how many numbers it used, for what grows under it)
struct ForestTree {
  enum Kind { Fir, Birch, Shrub, FarFir, TallFir } kind;
  V3 p;
  float yaw, scale, tall, phase;
  V3 tint;
  // its trunk's radius at a bumper's height, as drawn (Render.cpp initFoliage; the far firs are pictures)
  float trunk() const { return scale * (kind == Fir ? 0.21f : kind == Birch ? 0.13f : kind == FarFir ? 0.17f : kind == TallFir ? 0.165f : 0.f); }
};
std::vector<ForestTree> forestTrees(const Track&, const Terrain&, uint32_t* seeds = nullptr);
// a circuit with its country and all that stands there, worked out once and kept: five who want it, a quarter of a second and more each time
struct LaidOut {
  Track track; Terrain ground; std::vector<SceneryInstance> things;
  std::vector<ForestTree> wood; uint32_t seeds = 0;  // a stage's
};
const LaidOut& laidOut(int layout);
float forestFloor(const Track&, const Terrain&, float x, float y);
// where a stage's trackside cameras stand, one each kPostGap: on the verge, clear of every crown
// where there is such a place (a crown's whole radius is kCrownFull of treesFor's)
constexpr float kPostGap = 120.f, kCrownFull = 1.32f;
const std::vector<V3>& stagePosts(int layout);
// whether a building stands in the straight line, seen in plan, from a to b (or round either)
bool buildingBetween(const std::vector<SceneryInstance>&, V3 a, V3 b);
// where the television camera that follows a car at `car` stands: 5 m up beyond the barrier (15 m behind a
// speedway's fence), on alternate sides every
// kPostGap (a stage's: stagePosts), the next one with neither a tree nor a building before it
V3 televisionEye(int layout, const Track&, V3 car);
bool billboardBetween(const std::vector<SceneryInstance>& things, V3 eye, V3 car);  // the face of one hides the car
// the rule obstaclesFor uses, so the renderer can find the same instances (in
// placeScenery's order, the i-th one it accepts is obstacle i)
bool strikable(const Track&, const SceneryInstance&);
// a building's plan, half length along its x and half depth along y (0, 0 for
// parts with no footprint to keep off the track: trees, fences, signs)
struct Footprint { float halfX = 0, halfY = 0; };
Footprint sceneryFootprint(const std::string& part);
// every point of an instance's footprint at least `margin` beyond the run-off
// (|lateral| > kRunoff + margin) on every stretch of the track
bool footprintClear(const SceneryInstance&, const Track&, float margin);
// whether two buildings' plans come within `gap` of each other
bool plansMeet(const SceneryInstance& a, const SceneryInstance& b, float gap = 0.f);
// the parts an instance of `part` is made of
std::vector<std::string> sceneryParts(const std::string& part);
// the seats of a grandstand ("stand"), row by row from the front with aisles between the blocks: where each stands on
// its step, which way it faces, and whether somebody has it
struct StandSeat { V3 pos; float yaw; int row; bool taken; };
constexpr float kSeatHigh = 0.42f;
std::vector<StandSeat> standSeats(const SceneryInstance&);
// a board's picture on the sheet (race/assets/make_signs.py): left, top, width, height, as shares of it. sign: an advert
// (any number: twelve of them) on a billboard, a hoarding; on a checkpoint 0 and 1 the sectors', 2 and 3 a stage's splits
struct SignCell { float u, v, w, h; };
SignCell signCell(const std::string& name, int sign);
// all instances baked into world space. In place of metalness and roughness a board's face carries its place on the
// sheet of pictures (elsewhere on it, -1), and a window metres along its wall and storeys up
// all that stands: scenery.glb (sculta) and buildings.glb (make_buildings.py), from the assets' folder
bool loadScenery(const std::string& dir, std::map<std::string, CarPart>& parts, std::string* error = nullptr);
// light: with `shares`, three numbers a vertex: its sky's share + 1, its ground's, its building's own (SceneryLight.h); all 0 where none is known
std::vector<float> bakeScenery(const std::vector<SceneryInstance>&, const std::map<std::string, CarPart>& parts,
                               const std::map<std::string, std::vector<struct DayShare>>* shares = nullptr, std::vector<float>* light = nullptr);

}  // namespace race
