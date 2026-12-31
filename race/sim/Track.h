#pragma once
#include "vehicle/Math.h"
#include "vehicle/Ground.h"
#include "vehicle/Surface.h"
#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

namespace race {

using TrackHit = GroundHit;

// A closed circuit: a centripetal Catmull-Rom centre line, sampled every metre,
// with a cross-section of tarmac, kerbs, grass or gravel, and a wall beyond.
// A speedway: a banked oval, its wall at the top of the banking, an apron and
// a grass infield below.
enum class TrackKind { Circuit, Street, Rally, Speedway };
// what a stage's road is made of (circuits: Tarmac)
// (Earth: a 4x4 course's trail, with obstacles to climb and cross, TrailPart)
enum class Cover { Gravel, Tarmac, Snow, Earth };

// an obstacle of a 4x4 course, over s0..s1 along it. size: its height or depth (m), a side slope's tangent; grade: how steep a
// Climb goes up (it comes down at two thirds of that). easy: a choice of lines, the gentler one to the left (1) or the right (-1)
struct TrailPart {
  enum Kind { Whoops, Twister, Climb, Rocks, Gullies, SideSlope, Step, Sand, Mud, Ford, Bog } kind;
  float s0, s1, size, grade = 0.f, easy = 0.f;
  bool pool() const { return kind == Ford || kind == Bog; }  // liquid stands in it, level
};

class Terrain;

class Track : public Ground {
 public:
  struct Jump { float s, rise, half; };
  static Track original();  // the built-in circuit (original layout, ~4.5 km)
  static Track layout(int index);  // 0: the original; then the Downs, the club circuit, the Harbour streets, the Forest stage, the Lakeshore speedway, the Pass (a tarmac stage), the Winter stage (snow), the Quarry and the Ridge (4x4)
  static Track made(int index);   // the same, worked out anew (layout() keeps it: a stage takes over a second)
  static int layouts();
  static const char* layoutName(int index);
  static TrackKind layoutKind(int index);
  static Cover layoutCover(int index);
  // a stage run against the clock goes from the line to here, and the road on beyond it to stop in (0: laps). The road itself
  // still closes on itself, so races on it go round
  float finish() const { return kind_ == TrackKind::Rally ? length_ - (trail() ? 120.f : kRunOut) : 0.f; }
  static constexpr float kRunOut = 450.f;
  // an endless flat test plane of one surface; s = x, lateral = y. kerbAtX >= 0
  // adds a 1.2 m kerb strip across it (30 mm, ridged) starting at that x. water: how deep it lies under water
  static Track flat(SurfaceType type = SurfaceType::Tarmac, float kerbAtX = -1.f, float water = 0.f);

  TrackHit query(float x, float y) const override;
  bool isFlat() const { return flat_; }
  bool walled() const override { return !flat_; }
  bool hardWalls() const override { return kind_ != TrackKind::Rally; }
  bool banked() const override { return kind_ == TrackKind::Speedway; }
  bool rough() const override { return trail(); }
  float length() const { return length_; }
  V3 startPos() const;
  float startHeading() const;
  V3 centre(float s) const;      // centre-line point at distance s
  float heading(float s) const;  // centre-line heading at s

  // Rendering: strips between lateral offsets, sampled every 2 m.
  struct Strip {
    std::vector<V3> pos, nrm;           // 2 vertices per row (inner, outer)
    std::vector<float> lat, s;          // per vertex: lateral offset and distance (texture coordinates)
    std::vector<SurfaceType> type;      // per row
    int wall = 0;                       // a barrier stands off this strip's edge: -1 its first, +1 its second
  };
  // a stage's crests that throw a car into the air: where, how high (m), and
  // half their length along the road
  const std::vector<Jump>& jumps() const { return jumps_; }
  // ditches beside a stage's road at s: 0 none .. 1 full depth (side: + left)
  float ditch(float s, float side) const;
  // the bank the plough has thrown up beside a snow road at s: 0 none .. 1 full height
  float snowbank(float s, float side) const;
  static constexpr float kSnowbank = 0.55f;
  // how much dirt and stone cars cutting the inside of a bend have dragged on to a tarmac stage's road there: 0..1
  float dragged(float s, float side) const;
  static constexpr float kDitchDepth = 0.45f;
  const std::vector<Strip>& meshStrips() const { return strips_; }

  static constexpr float kKerbWidth = 1.2f, kKerbHeight = 0.03f;
  // the kind of course, and its cross-section: a circuit's tarmac (6 m each
  // side), kerbs and 25 m of run-off; a street circuit's walls close to the
  // road; a rally stage's narrow loose road between trees
  TrackKind kind() const { return kind_; }
  Cover cover() const { return cover_; }
  // a 4x4 course: driven alone against the clock, never raced (Field), its obstacles in the order they come
  bool trail() const { return cover_ == Cover::Earth; }
  static bool layoutRaced(int index) { return layoutCover(index) != Cover::Earth; }
  const std::vector<TrailPart>& trailParts() const { return parts_; }  // (none but on a 4x4 course)
  float fordLevel(const TrailPart&) const;  // the height its water, or a bog's mud, stands at
  // a gravel trap's stones are glued this far from the tarmac, kerb or none (three kerbs' width: the
  // owner's estimate; Zandvoort's strip is a metre)
  static constexpr float kBonded = 3.f * kKerbWidth;
  // the road's own surface: a stage's gravel, otherwise tarmac
  SurfaceType roadSurface() const override { return cover_ == Cover::Gravel || cover_ == Cover::Earth ? SurfaceType::Dirt : cover_ == Cover::Snow ? SurfaceType::Snow : SurfaceType::Tarmac; }
  // what lies beside a stage's road
  SurfaceType vergeSurface() const { return cover_ == Cover::Snow ? SurfaceType::DeepSnow : SurfaceType::Grass; }
  float tarmacHalf() const { return half_; }
  // (side: the sign of the lateral offset. The same both sides but on a
  // speedway, whose outer wall stands at the road's edge on an embankment)
  float outerSide() const { return outer_; }  // the sign of a speedway's wall side, else 0
  float runoff() const { return runoff_; }
  float runoff(float side) const { return side * outer_ > 0.f ? runoffOut_ : runoff_; }
  // the barrier's face (a circuit: the edge of the run-off + 1.5 m); a tyre wall
  // (one row of stacks, 0.6 m tyres) in front of it on the outside of the gravel corners
  float barrier() const { return barrier_; }
  // where a stage's trees begin (its barrier is out of sight, behind a thicket)
  float treeLine() const { return kind_ == TrackKind::Rally ? runoff_ + 3.f : barrier_; }
  // the forest floor a stage's own ground runs into beyond its banks; none elsewhere
  const Terrain* floor() const { return floor_.get(); }
  float barrier(float side) const override { return side * outer_ > 0.f ? barrierOut_ : barrier_; }
  // the road's cross-fall at s: + where the left side is the lower (banked for
  // a left turn), as the tangent of its angle
  float bank(float s) const;
  static constexpr float kTyreDepth = kTyreWall;
  static constexpr float kInfield = -0.65f;  // a speedway's grass, inside: its level (a prior; the road's inner edge is at 0)
  static constexpr float kApron = 5.f;  // a speedway's flat tarmac below its banking
  // from the middle to where the tarmac ends on this side
  float pavedHalf(float lateral) const { return kind_ != TrackKind::Speedway ? tarmacHalf() : lateral * outer_ > 0.f ? barrierOut_ : tarmacHalf() + kApron; }
  // a circuit's pit lane: a 6 m tarmac lane in the run-off on the infield side
  // (side: the sign of its lateral offset) beside the start straight, from
  // 330 m before the line to 40 m after it (past the garages where a bend has put them further on); its
  // speed limit ends 40 m after the line (`limit`). It opens from the track's edge over
  // kPitTaper before that and closes onto it as far after. Beside it the ground is
  // paved out to the wall (`paved`: the working bays). A street has none.
  struct PitLane { bool exists = false; float side = 1, inner = 0, outer = 0, from = 0, to = 0, paved = 0, limit = 0; };
  static constexpr float kPitTaper = 120.f;
  const PitLane& pitLane() const { return pit_; }
  // a gravel trap's track-side corners are rounded off: over its last kTrapRound metres it draws back from the tarmac, to
  // the last kTrapFoot before the wall (sizes priors). trapEnd: metres to the trap's nearer end (at most kTrapRound), 0
  // where there is none; trapFrom: how far from the centre line its stones begin there
  static constexpr float kTrapRound = 14.f, kTrapFoot = 4.f;
  float trapEnd(float s, float lateral) const;
  float trapFrom(float end) const;
  bool inPitLane(float s, float lateral) const;  // (on its paving anywhere)
  bool besidePitLane(float s, float lateral, float within) const { return inPitLane(s, lateral - within) || inPitLane(s, lateral + within); }
  // where a stage's road ends on that side (m from the centre line: it wanders), and how deep its
  // ruts are, 0..1
  float roadEdge(float s, float side) const;
  float rutShare(float s) const;
  // the scenery within reach of the cars (Scenery.h obstaclesFor)
  void setObstacles(std::vector<Obstacle> o);
  // those that may be within kObstacleReach of (x, y), by index
  static constexpr float kObstacleReach = 5.f;
  const std::vector<int>& obstaclesNear(float x, float y) const override;
  const std::vector<Obstacle>& obstacles() const override { return obstacles_; }
  // a board knocked flat: no longer in the way (its radius 0)
  void knockDown(int i) { if (i >= 0 && i < int(obstacles_.size())) obstacles_[size_t(i)].r = 0.f; }

 private:
  struct Sample { V3 p; float tx, ty, curv, s; bool kerbIn, kerbOut, gravel; float trap[2] = {0, 0}, trapEnd[2] = {0, 0}; float bank = 0, crown = 0, ditch[2] = {0, 0}, rut = 0, board = 0, edge[2] = {0, 0}, heap[2] = {0, 0}, drag[2] = {0, 0}; };  // ditch: right, left (0..1); edge: how far the road reaches past half_, likewise; trap: how much of a gravel trap lies there, likewise
  bool flat_ = false;
  TrackKind kind_ = TrackKind::Circuit;
  Cover cover_ = Cover::Tarmac;
  std::vector<TrailPart> parts_;
  float hill_ = 1.f;
  float flatWater_ = 0.f, roll_ = 0.f;  // a 4x4 course's own hills, besides (m)  // a 4x4 course's own rise and fall, times the Quarry's
  float half_ = 6.f, runoff_ = 25.f, barrier_ = 26.5f;
  float runoffOut_ = 25.f, barrierOut_ = 26.5f, outer_ = 0.f;  // (outer_: the sign of a speedway's wall side, else 0)
  PitLane pit_;
  std::vector<Obstacle> obstacles_;
  std::unordered_map<long long, std::vector<int>> obstacleCells_;  // each in every cell it can be reached from
  std::shared_ptr<const Terrain> floor_;
  TrackHit section(float x, float y) const;  // query, by the road's cross-section alone
  SurfaceType flatType_ = SurfaceType::Tarmac;
  float kerbAtX_ = -1.f;
  std::vector<Sample> c_;
  std::vector<std::array<float, 2>> at_;  // the samples' places alone, side by side in memory: nearest() goes over them for every wheel
  float length_ = 0;
  float gx0_ = 0, gy0_ = 0, cell_ = 10.f;
  int gw_ = 0, gh_ = 0;
  std::vector<int> grid_;
  float step_ = 1e9f;  // the longest gap between neighbouring samples, seen from above
  std::vector<Strip> strips_;
  int nearest(float x, float y) const;
  float along(float s) const;                // the centre line's height, without a 4x4 course's obstacles
  float shaped(const TrailPart&, float s, float lat) const;
  TrackHit ground(float x, float y) const;  // query, without a 4x4 course's obstacles
  float elevation(float s) const;
  // the cross-section: height over the centre line at `lat`, and its slope
  float section(const Sample& c, float lat, float& slope) const;
  // the surface's own unevenness: random roughness, wheel ruts, washboard
  float roughness(float s, float lat) const;
  float ruts(const Sample& c, float s, float lat) const;
  std::vector<float> rough_[2];  // under the left and the right wheels, every kRoughStep
  static constexpr float kRoughStep = 0.125f;
  std::vector<Jump> jumps_;
  void buildStrips();
};

}  // namespace race
