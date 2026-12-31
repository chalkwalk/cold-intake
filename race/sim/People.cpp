#include "People.h"
#include "vehicle/RaceCar.h"
#include "Scenery.h"
#include "Terrain.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

namespace race {

namespace {

float rnd(uint32_t a, uint32_t b) {
  uint32_t h = a * 374761393u + b * 668265263u + 0x51ED270Bu;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xFFFFFFu) / float(0x1000000);
}
float wrap(float a) { return std::remainder(a, 6.2831853f); }

// one person, with everything about them drawn from their seed
Person someone(V3 at, float side, float yaw, uint32_t id, bool marshal) {
  Person p;
  p.home = p.pos = at;
  p.side = side;
  p.yaw = yaw + 0.7f * (rnd(id, 1) - 0.5f);
  p.height = 1.58f + 0.30f * 0.5f * (rnd(id, 2) + rnd(id, 3));
  if (!marshal && rnd(id, 6) < 0.09f) p.height = 1.12f + 0.32f * rnd(id, 7);  // (a child: a prior, as the share is)
  const float h = rnd(id, 4);
  p.habit = marshal || h < 0.42f ? Habit::Idle : h < 0.62f ? Habit::Folded : h < 0.82f ? Habit::Films : h < 0.91f ? Habit::Waves : Habit::Flag;
  p.marshal = marshal;
  p.look = id * 2654435761u;
  p.gait = 6.28f * rnd(id, 5);
  p.body = 1.5f * (rnd(id, 8) + rnd(id, 9) - 1.f);
  return p;
}

Crowd place(int layout) {
  Crowd out;
  const LaidOut& laid = laidOut(layout);
  const Track& t = laid.track;
  const Terrain& ground = laid.ground;
  const float L = t.length();
  const bool stage = t.kind() == TrackKind::Rally, street = t.kind() == TrackKind::Street;
  const std::vector<V3>& trees = treesFor(layout);
  std::vector<V3> taken;  // the scenery's own places, and its radius
  struct Block { float x, y, c, s, hx, hy; };
  std::vector<Block> blocks;
  std::vector<SceneryInstance> gazebos;
  for (const SceneryInstance& in : laid.things) {
    const Footprint f = sceneryFootprint(in.part);
    if (in.part == "gazebo") gazebos.push_back(in);
    if (in.part == "flagpole") {
      out.flags.push_back({in.pos + V3{0, 0, 5.12f}, 0.5f, int(5.99f * rnd(uint32_t(in.pos.x * 7.f + 90000.f), uint32_t(in.pos.y * 7.f + 90000.f)))});
      continue;  // (at a gazebo's corner)
    }
    if (in.part == "fence" || in.part == "fence_town" || in.part == "fence_oval" || in.part == "hoarding" || in.part == "pine" || in.part == "pine_lo" || in.part == "birch" || in.part == "bush") continue;
    if (street && f.halfX > 3.f) {  // (a building: its own walls, or the circle round it takes the pavement too)
      blocks.push_back({in.pos.x, in.pos.y, std::cos(in.yaw), std::sin(in.yaw), f.halfX + 0.4f, f.halfY + 0.4f});
      continue;
    }
    taken.push_back({in.pos.x, in.pos.y, in.part == "marshal" || in.part == "billboard" ? 3.f : f.halfX > 0.f ? std::hypot(f.halfX, f.halfY) + 0.5f : 1.2f});
  }
  auto at = [&](float s, float lat) {
    s = std::fmod(s + L, L);
    const float h = t.heading(s);
    V3 p = t.centre(s) + V3{-std::sin(h), std::cos(h), 0.f} * lat;
    p.z = forestFloor(t, ground, p.x, p.y);
    return p;
  };
  auto bend = [&](float s) { return wrap(t.heading(std::fmod(s + 12.f, L)) - t.heading(std::fmod(s - 12.f + L, L))); };  // + left
  auto free = [&](V3 p, float nearest, float crown = 0.f) {
    const float lat = t.query(p.x, p.y).lateral;
    if (std::fabs(lat) < nearest) return false;  // (of whatever stretch is closest)
    if (const TrackHit q = t.query(p.x, p.y); std::max(q.water, q.bog) > 0.f) return false;
    for (const V3& c : trees)
      if (std::hypot(c.x - p.x, c.y - p.y) < (crown > 0.f ? crown : stage ? 0.62f : 0.8f) * c.z + 0.3f) return false;  // (not inside a crown)
    for (const V3& c : taken)
      if (std::hypot(c.x - p.x, c.y - p.y) < c.z) return false;
    for (const Block& b : blocks) {
      const float dx = p.x - b.x, dy = p.y - b.y;
      if (std::fabs(dx * b.c + dy * b.s) < b.hx && std::fabs(dy * b.c - dx * b.s) < b.hy) return false;
    }
    return true;
  };
  // the people from `first` on have brought chairs, or a rug to sit on, and a cool box: most of them sit (who and how many: priors, after
  // the owner's notes on the third blind round)
  auto settle = [&](size_t first, float way, uint32_t q) {
    const bool rug = out.people.size() > first + 1 && rnd(q, 62) < 0.25f;
    auto lying = [&](Belonging::Kind kind, V3 p, float yaw, int colour) {
      const float e = 0.5f;
      p.z = forestFloor(t, ground, p.x, p.y);
      out.belongings.push_back({kind, p, norm(V3{(forestFloor(t, ground, p.x - e, p.y) - forestFloor(t, ground, p.x + e, p.y)) / (2.f * e), (forestFloor(t, ground, p.x, p.y - e) - forestFloor(t, ground, p.x, p.y + e)) / (2.f * e), 1.f}), yaw, colour});
    };
    const V3 along{-std::sin(way), std::cos(way), 0.f}, ahead{std::cos(way), std::sin(way), 0.f};
    std::vector<V3> seats, rugs;
    for (size_t i = first; i < out.people.size(); ++i) {
      Person& who = out.people[i];
      const uint32_t k = who.look;
      bool room = rnd(k, 63) < 0.8f;
      for (const V3& c : seats) room = room && std::hypot(c.x - who.home.x, c.y - who.home.y) > 0.85f;
      if (!room) continue;
      seats.push_back(who.home);
      who.seat = rug ? Seat::Grass : Seat::Chair;
      who.yaw = who.seatYaw = way + 0.5f * (rnd(k, 64) - 0.5f);
      who.body = 0.f;
      who.down = 1.f;
      if (who.habit == Habit::Flag) who.habit = Habit::Idle;
      if (!rug) { lying(Belonging::FoldingChair, who.home, who.seatYaw, int(5.99f * rnd(k, 65))); continue; }
      bool bare = true;
      for (const V3& c : rugs) bare = bare && std::hypot(c.x - who.home.x, c.y - who.home.y) > 1.7f;
      if (!bare) continue;
      rugs.push_back(who.home);
      lying(Belonging::Rug, who.home + ahead * 0.25f, way + 0.6f * (rnd(k, 66) - 0.5f), int(5.99f * rnd(k, 67)));
    }
    if (!seats.empty() && rnd(q, 68) < 0.6f)
      lying(Belonging::CoolBox, seats[0] + along * (rnd(q, 69) < 0.5f ? 0.62f : -0.62f) + ahead * (0.35f * rnd(q, 70)), way + 1.2f * (rnd(q, 71) - 0.5f), int(5.99f * rnd(q, 72)));
  };
  const float gap = stage ? 85.f : street ? 75.f : 110.f;
  const int groups = int(L / gap);
  uint32_t id = 1000u * uint32_t(layout + 1);
  for (int k = 0; k < groups; ++k) {
    // the best place for a group within its own length of track: room to stand, and on the inside of
    // a bend or on a straight, not where a car that runs wide goes (as rally safety plans have it)
    // (a stage's groups are larger: 5 to 8. Photographs of a rally have thirty people at one bend; a prior)
    const int want = stage && !t.trail() ? 5 + int(3.99f * rnd(uint32_t(k), 6u + uint32_t(layout))) : 3 + int(5.99f * rnd(uint32_t(k), 6u + uint32_t(layout)));
    const float half = 1.2f + (stage ? 0.75f : 0.55f) * float(want);
    std::vector<V3> best;
    float bestScore = -1e9f, bestS = 0.f, bestSide = 1.f, bestLat = 0.f;
    for (float off = -0.42f * gap; off <= 0.42f * gap; off += 6.f)
      for (float side : {-1.f, 1.f}) {
        const float s = std::fmod((float(k) + 0.5f) * gap + off + L, L);
        if (side == t.outerSide()) continue;  // (a speedway's wall: the stands are there)
        bool wet = false;  // (by a ford or a bog: back from its shore)
        for (const TrailPart& q : t.trailParts()) wet = wet || (q.pool() && s > q.s0 - half - 1.f && s < q.s1 + half + 1.f);
        const float lat0 = stage ? t.roadEdge(s, side) + (wet ? 6.6f : 2.4f) : t.barrier(side) + (street ? 0.9f : 0.7f);
        const float deep = stage ? 5.f : street ? 2.f : 1.6f;
        std::vector<V3> spots;
        for (uint32_t i = 0; i < 60 && int(spots.size()) < want; ++i) {
          const uint32_t q = uint32_t(k) * 977u + i * 31u + (side > 0 ? 7u : 0u) + uint32_t(off * 3.f + 500.f) * 131u;
          const V3 p = at(s + (2.f * rnd(q, 8) - 1.f) * half, side * (lat0 + deep * rnd(q, 9) * rnd(q, 10)));
          if (!free(p, stage ? lat0 - 0.6f : t.barrier(side) + 0.5f)) continue;
          bool apart = true;
          for (const V3& o : spots) apart = apart && std::hypot(o.x - p.x, o.y - p.y) > 0.75f;
          if (apart) spots.push_back(p);
        }
        const float in = bend(s) * side;  // + the inside of the bend
        const float score = float(spots.size()) + (in < -0.06f ? -6.f : std::min(8.f * in, 2.f)) + rnd(uint32_t(k) * 53u + uint32_t(off + 100.f), 12);
        if (score > bestScore) { bestScore = score; best = spots; bestS = s; bestSide = side; bestLat = lat0; }
      }
    if (best.size() < 2 || bestScore < 1.f) continue;
    const float facing = t.heading(bestS) - bestSide * 1.5707963f;  // towards the road
    for (size_t i = 0; i < best.size(); ++i) out.people.push_back(someone(best[i], bestSide, facing, ++id, i == 0 && (!stage || k % 3 == 0)));
    if (stage) {
      Tape tape;
      const int spans = std::max(2, int(std::lround(2.f * (half + 0.8f) / 3.f)));
      for (int i = 0; i <= spans; ++i) tape.canes.push_back(at(bestS + (2.f * float(i) / float(spans) - 1.f) * (half + 0.8f), bestSide * (bestLat - 0.75f)));
      out.tapes.push_back(tape);
    }
  }
  // along a stage between the groups, ones to threes, half of them behind a tape of their own (every 24 m a side has them four times in
  // ten: a prior, after the owner's photographs of 2026-12-27), none on the outside of a bend
  if (stage && !t.trail()) {
    const size_t grouped = out.people.size();
    for (int k = 0; k < int(L / 24.f); ++k)
      for (float side : {-1.f, 1.f}) {
        const uint32_t q = uint32_t(k) * 739u + (side > 0.f ? 463u : 0u) + 83u * uint32_t(layout);
        if (rnd(q, 41) > 0.40f) continue;
        const float s = (float(k) + rnd(q, 42)) * 24.f;
        if (bend(s) * side < -0.06f) continue;
        const int n = 1 + int(2.99f * rnd(q, 43));
        const float lat = t.roadEdge(std::fmod(s, L), side) + 3.6f + 3.f * rnd(q, 44) * rnd(q, 45), half = 0.5f + 0.45f * float(n);
        std::vector<V3> spots;
        for (uint32_t i = 0; i < 14 && int(spots.size()) < n; ++i) {
          const V3 p = at(s + (2.f * rnd(q + i * 23u, 46) - 1.f) * half, side * (lat + 0.7f * rnd(q + i * 23u, 47)));
          bool ok = free(p, lat - 0.2f);
          for (const V3& o : spots) ok = ok && std::hypot(o.x - p.x, o.y - p.y) > 0.65f;
          for (size_t j = 0; j < grouped && ok; ++j) ok = std::hypot(out.people[j].home.x - p.x, out.people[j].home.y - p.y) > 7.f;
          if (ok) spots.push_back(p);
        }
        for (const V3& p : spots) out.people.push_back(someone(p, side, t.heading(std::fmod(s, L)) - side * 1.5707963f, ++id, false));
        const bool taped = spots.size() > 1 && rnd(q, 48) < 0.5f;
        if (!spots.empty() && rnd(q, 61) < 0.45f) settle(out.people.size() - spots.size(), t.heading(std::fmod(s, L)) - side * 1.5707963f, q);
        if (taped) {
          Tape tape;
          for (int i = 0; i <= 2; ++i) tape.canes.push_back(at(s + (float(i) - 1.f) * (half + 1.2f), side * (lat - 0.7f)));
          out.tapes.push_back(tape);
        }
      }
  }
  // a circuit's marshals by the barrier in ones and twos, more often at bends, and people about the grass behind the fence, a few
  // here and there, some walking its length with their backs to it (how often and how far back, most of them near it: priors, after photographs)
  // (a street's: behind the fence that stands on the wall's back, seven in ten close up to it, the rest further back on the pavement)
  if (t.kind() == TrackKind::Circuit || street) {
    for (int k = 0; k < int(L / 20.f); ++k)
      for (float side : {-1.f, 1.f}) {
        const uint32_t q = uint32_t(k) * 613u + (side > 0.f ? 401u : 0u) + 77u * uint32_t(layout);
        const float s = (float(k) + rnd(q, 21)) * 20.f, road = t.heading(std::fmod(s, L)) - side * 1.5707963f;
        const bool post = rnd(q, 22) < (std::fabs(bend(s)) > 0.10f ? 0.30f : 0.12f);
        // photographers in tabards behind the barrier, a few together, spread along it: across from the grid, and one place in fourteen
        // else (how many and where: priors, after the picture 01)
        const bool press = !street && (((k == int(L / 20.f) - 2 || k == int(L / 20.f) - 3) && side == (t.pitLane().side > 0.f ? -1.f : 1.f)) || rnd(q, 51) < 0.07f);
        const int n = press ? 3 + int(1.99f * rnd(q, 23)) : post ? 1 + int(1.99f * rnd(q, 23)) : rnd(q, 24) < (street ? 0.90f : 0.75f) ? (street ? 4 : 1) + int((street ? 8.99f : 3.99f) * rnd(q, 25)) : 0;  // (a street's: four to twelve, after pair 05 of the third set)
        const float way = post || press || rnd(q, 27) < 0.6f ? road : road + (rnd(q, 28) - 0.5f) * 5.f;
        std::vector<V3> spots;
        for (uint32_t tries = 0; tries < 6 && spots.empty() && n > 0; ++tries) {  // (another place near by where a tree or a hut stands)
          const uint32_t w = q + tries * 7919u;
          const float back = street && post ? 1.1f : post || press ? 0.9f : street ? (rnd(w, 32) < 0.7f ? 1.1f + 0.5f * rnd(w, 26) : 2.6f + 3.0f * rnd(w, 26)) : 4.f + 22.f * rnd(w, 26) * rnd(w, 26), on = tries ? 20.f * (rnd(w, 31) - 0.5f) : 0.f;
          for (uint32_t i = 0; i < (street ? 30u : 14u) && int(spots.size()) < n; ++i) {
            const V3 p = at(s + on + (rnd(w + i * 19u, 29) - 0.5f) * (1.5f + (press ? 3.2f : 1.1f) * float(n)), side * (t.barrier(side) + back + (post || press ? 0.5f : 1.6f) * rnd(w + i * 19u, 30)));
            bool ok = free(p, t.barrier(side) + 0.5f, 0.22f);  // (in a tree's shade, clear of its trunk)
            for (const V3& o : spots) ok = ok && std::hypot(o.x - p.x, o.y - p.y) > 0.65f;
            for (const Person& o : out.people) ok = ok && std::hypot(o.home.x - p.x, o.home.y - p.y) > 0.75f;
            if (ok) spots.push_back(p);
          }
        }
        const size_t first = out.people.size();
        for (const V3& p : spots) {
          out.people.push_back(someone(p, side, way, ++id, post || press));
          if (press) out.people.back().habit = Habit::Films;
        }
        // (over half of those who watch from the grass, well back from the barrier)
        if (!street && !post && !press && way == road && !spots.empty() && std::fabs(t.query(spots[0].x, spots[0].y).lateral) > t.barrier(side) + 3.5f && rnd(q, 61) < 0.6f) settle(first, way, q);
      }
  }
  // and round each gazebo
  for (const SceneryInstance& g : gazebos) {
    const float side = t.query(g.pos.x, g.pos.y).lateral > 0.f ? 1.f : -1.f, c = std::cos(g.yaw), sn = std::sin(g.yaw);
    std::vector<V3> spots;
    const int want = 6 + int(4.99f * rnd(id, 13));
    for (uint32_t i = 0; i < 80 && int(spots.size()) < want; ++i) {
      const uint32_t q = id * 91u + i * 17u;
      const float x = 9.f * (rnd(q, 14) - 0.5f), y = 3.3f + 3.4f * rnd(q, 15);
      V3 p = g.pos + V3{x * c - y * sn, x * sn + y * c, 0.f};
      p.z = forestFloor(t, ground, p.x, p.y);
      bool ok = free(p, stage ? t.treeLine() : t.barrier(side) + 0.5f);
      for (const V3& o : spots) ok = ok && std::hypot(o.x - p.x, o.y - p.y) > 0.8f;
      if (ok) spots.push_back(p);
    }
    for (const V3& p : spots) out.people.push_back(someone(p, side, g.yaw + 1.5707963f, ++id, false));
  }
  return out;
}

// the person's place in a car's own frame, and the outline's half sizes with room round it
struct InFrame { float x, y, hx, hy; };
InFrame inFrame(const CarSeen& c, V3 p, float room) {
  const float cs = std::cos(c.yaw), sn = std::sin(c.yaw), dx = p.x - c.pos.x, dy = p.y - c.pos.y;
  return {dx * cs + dy * sn, -dx * sn + dy * cs, c.halfX + room, c.halfY + room};
}
bool inside(const InFrame& f) { return std::fabs(f.x) < f.hx && std::fabs(f.y) < f.hy; }
float gapTo(const CarSeen& c, V3 p) {
  const InFrame f = inFrame(c, p, 0.f);
  return std::hypot(std::max(std::fabs(f.x) - f.hx, 0.f), std::max(std::fabs(f.y) - f.hy, 0.f));
}

}  // namespace

CarSeen seenFrom(const RaceCar& car) {
  const M3 R = car.rot().toMat3();
  const V3 b = car.spec().boxSize;
  CarSeen c;
  c.pos = car.pos();
  c.vel = car.vel();
  const V3 f = R.col(0), l = R.col(1), u = R.col(2);
  const V3 ahead = std::hypot(f.x, f.y) > 0.3f ? f : u;  // (standing on its nose: any way will do)
  c.yaw = std::atan2(ahead.y, ahead.x);
  const float cs = std::cos(c.yaw), sn = std::sin(c.yaw);
  auto reach = [&](float x, float y) {
    return 0.5f * (b.x * std::fabs(f.x * x + f.y * y) + b.y * std::fabs(l.x * x + l.y * y) + b.z * std::fabs(u.x * x + u.y * y));
  };
  // (0.2 m each way for what stands out of the box: wings, mirrors, a middle that is not the box's)
  c.halfX = reach(cs, sn) + 0.2f;
  c.halfY = reach(-sn, cs) + 0.1f;
  return c;
}

const Crowd& crowdFor(int layout) {
  static std::mutex m;
  static std::map<int, Crowd> cache;
  std::lock_guard<std::mutex> l(m);
  auto it = cache.find(layout);
  return it != cache.end() ? it->second : cache.emplace(layout, place(layout)).first->second;
}

People::People(const Track& t, int layout) : People(t, crowdFor(layout)) {}
People::People(const Track& t, Crowd c) : c_(std::move(c)), behind_(!t.isFlat() && t.kind() != TrackKind::Rally) {}

Gaze gazeOf(const Person& p, float time, bool carNear) {
  const float each = 3.f + 5.f * rnd(p.look, 50);
  const float x = rnd(p.look, 60u + uint32_t(time / each + 40.f * rnd(p.look, 51)));
  if (p.marshal) return carNear || x < 0.5f ? Gaze::Car : Gaze::Road;
  if (carNear) return x < 0.88f ? Gaze::Car : x < 0.95f ? Gaze::Road : Gaze::Beside;
  return x < 0.36f ? Gaze::Car : x < 0.60f ? Gaze::Road : x < 0.86f ? Gaze::Beside : Gaze::Phone;
}

void People::step(const Track& t, const std::vector<CarSeen>& cars, float dt) {
  if (dt <= 0.f) return;
  time_ += dt;
  // how each car's path curves: its direction of travel and how fast that swings
  if (lastDir_.size() != cars.size()) { lastDir_.assign(cars.size(), 0.f); turn_.assign(cars.size(), 0.f); }
  std::vector<bool> strays(cars.size());
  std::vector<float> speed(cars.size());
  for (size_t k = 0; k < cars.size(); ++k) {
    const CarSeen& c = cars[k];
    speed[k] = std::hypot(c.vel.x, c.vel.y);
    const float dir = speed[k] > 1.f ? std::atan2(c.vel.y, c.vel.x) : c.yaw;
    turn_[k] += (std::clamp(wrap(dir - lastDir_[k]) / dt, -1.5f, 1.5f) - turn_[k]) * std::min(dt / 0.1f, 1.f);
    lastDir_[k] = dir;
    // following the road: on it, and going its way
    const TrackHit q = t.query(c.pos.x, c.pos.y);
    const float along = t.isFlat() ? 0.f : t.heading(q.s);
    const float off = std::fabs(wrap(dir - along));
    strays[k] = t.isFlat() || std::fabs(q.lateral) > t.tarmacHalf() + 0.5f || std::min(off, 3.14159265f - off) > 0.3f;
    for (Tape& tape : c_.tapes) {
      if (tape.down || std::hypot(tape.canes[0].x - c.pos.x, tape.canes[0].y - c.pos.y) > 40.f) continue;
      for (size_t i = 0; i + 1 < tape.canes.size() && !tape.down; ++i)
        for (float u = 0.f; u <= 1.f; u += 0.125f)
          if (inside(inFrame(c, tape.canes[i] * (1.f - u) + tape.canes[i + 1] * u, 0.f))) { tape.down = true; ++down_; break; }
    }
  }

  // where each car will be over the next moments, once for everybody who looks at it
  constexpr float h = 0.05f;
  struct Moment { V3 at, f; float u, half; };
  std::vector<std::vector<Moment>> path(cars.size());
  std::vector<float> reach(cars.size(), 0.f);  // nobody further off than this is in its way
  for (size_t k = 0; k < cars.size(); ++k) {
    if (speed[k] < 0.7f) continue;
    const CarSeen& c = cars[k];
    // a car following the road is watched, one that has left it or is sideways is run from early
    const float ahead = strays[k] ? 2.6f : 1.1f;
    // (a car sideways sweeps its length; and the further off, the less sure its path)
    const float slew = std::fabs(std::sin(c.yaw - lastDir_[k]));
    V3 at = c.pos;
    float dir = lastDir_[k];
    for (float u = 0.f; u <= ahead; u += h) {
      const V3 f{std::cos(dir), std::sin(dir), 0.f};
      path[k].push_back({at, f, u, c.halfY + (c.halfX - c.halfY) * slew + kRoom + 0.35f + 0.45f * u});
      at += f * (speed[k] * h);
      dir += turn_[k] * h;
    }
    reach[k] = speed[k] * h * float(path[k].size()) + std::hypot(c.halfX + 0.5f + speed[k] * h, path[k].back().half) + 0.1f;
  }

  if (!t.isFlat() && facing_.size() != c_.people.size()) {
    facing_.clear();
    for (const Person& p : c_.people) facing_.push_back(t.heading(t.query(p.home.x, p.home.y).s) - p.side * 1.5707963f);
  }
  for (size_t n = 0; n < c_.people.size(); ++n) {
    Person& p = c_.people[n];
    // the nearest car, and the most pressing: whose path comes within reach of them soonest
    float nearest = 1e9f, soonest = 1e9f, need = 0.f, away = 0.f;
    int watched = -1;
    V3 out{};
    for (size_t k = 0; k < cars.size(); ++k) {
      const CarSeen& c = cars[k];
      const float d = std::hypot(c.pos.x - p.pos.x, c.pos.y - p.pos.y);
      if (d < nearest) { nearest = d; watched = int(k); }
      if (d > 110.f || speed[k] < 0.7f || d > reach[k]) continue;
      for (const auto& [at, f, u, half] : path[k]) {
        const V3 l{-f.y, f.x, 0.f}, r = p.pos - at;
        const float x = r.x * f.x + r.y * f.y, y = r.x * l.x + r.y * l.y;
        if (std::fabs(x) < c.halfX + 0.5f + speed[k] * h && std::fabs(y) < half) {
          if (u < soonest) {
            soonest = u;
            // off its path by the shorter way, but not onto the road if the other way is in reach
            auto cost = [&, half = half](float sd) {
              const float go = half - sd * y;
              const V3 to = p.pos + l * (sd * go);
              const float lat = t.isFlat() ? 99.f : t.query(to.x, to.y).lateral * p.side;
              return go + (lat < t.tarmacHalf() + 1.f && !t.isFlat() ? 3.f : 0.f) - (p.dodge == sd ? 1.f : 0.f);
            };
            away = cost(1.f) < cost(-1.f) ? 1.f : -1.f;
            need = half - away * y;
            out = l * away;
          }
          break;
        }
      }
    }

    V3 want{0, 0, 0};
    if (soonest < 1e8f) {
      p.alarm += dt;
      p.calm = 0.f;
      if (p.alarm > kReact * (0.8f + 0.4f * rnd(p.look, 20))) {
        p.dodge = away;
        want = out * std::clamp(1.6f * need / std::max(soonest, 0.1f), 2.2f, kRun);
      }
    } else {
      p.calm += dt;
      if (p.calm > 0.4f) { p.alarm = 0.f; p.dodge = 0.f; }
      // clear of a car that has stopped among them, and back to their place once it is safe
      const CarSeen* c = watched >= 0 ? &cars[size_t(watched)] : nullptr;
      const V3 home{p.home.x - p.pos.x, p.home.y - p.pos.y, 0.f};
      if (c && gapTo(*c, p.pos) < 3.f) {
        want = norm(V3{p.pos.x - c->pos.x, p.pos.y - c->pos.y, 0.f}) * 1.8f;
      } else if (len(home) > 0.15f && p.calm > 2.5f + 2.f * rnd(p.look, 21) && !(c && gapTo(*c, p.home) < 4.f)) {
        want = home * std::min(1.3f / len(home), 1.5f);
        if (c && gapTo(*c, p.pos + norm(want) * 1.2f) < 3.f) want = {0, 0, 0};
      }
    }
    // (out of a chair in half a second, down again once back at it and facing its way: priors)
    if (p.seat != Seat::None) {
      const bool sit = p.alarm <= 0.f && len(want) < 0.01f && std::hypot(p.home.x - p.pos.x, p.home.y - p.pos.y) < 0.2f && std::fabs(wrap(p.seatYaw - p.yaw)) < 0.3f;
      p.down = std::clamp(p.down + (sit ? 1.1f : -2.f) * dt, 0.f, 1.f);
      if (p.down > 0.5f) want = {0, 0, 0};
    }
    const V3 dv = want - p.vel;
    const float most = kAccel * dt;
    p.vel = len(dv) > most ? p.vel + dv * (most / len(dv)) : want;

    const V3 before = p.pos;
    if (len(p.vel) > 0.02f) {
      p.pos += p.vel * dt;
      for (int i : t.obstaclesNear(p.pos.x, p.pos.y)) {  // round a trunk
        const Obstacle& o = t.obstacles()[size_t(i)];
        const float r = std::hypot(p.pos.x - o.x, p.pos.y - o.y), least = o.r + 0.3f;
        if (o.r <= 0.f || r >= least || r < 1e-4f) continue;
        const V3 off{(p.pos.x - o.x) / r, (p.pos.y - o.y) / r, 0.f};
        p.pos.x = o.x + off.x * least;
        p.pos.y = o.y + off.y * least;
        // straight at it: go round, always the same way (a parked car is several of these in a row)
        const float speed = len(p.vel), into = -dot(p.vel, off);
        if (into > 0.5f * speed) p.pos += V3{-off.y, off.x, 0.f} * (into * dt);
      }
      if (behind_) {  // nobody climbs the barrier
        const float lat = t.query(p.pos.x, p.pos.y).lateral * p.side, least = t.barrier(p.side) + 0.5f;
        if (lat < least) { p.pos = before; p.vel = {0, 0, 0}; }
      }
    }

    // keepOut: a last leap from a car they could not run from, then the rule that nobody is
    // inside a car's outline, whatever it did
    for (size_t k = 0; k < cars.size(); ++k) {
      const CarSeen& c = cars[k];
      if (std::hypot(c.pos.x - p.pos.x, c.pos.y - p.pos.y) > 6.f + 0.35f * speed[k]) continue;
      const V3 f{std::cos(lastDir_[k]), std::sin(lastDir_[k]), 0.f}, l{-f.y, f.x, 0.f}, r = p.pos - c.pos;
      const float x = r.x * f.x + r.y * f.y, y = r.x * l.x + r.y * l.y;
      const float slew = std::fabs(std::sin(c.yaw - lastDir_[k])), half = c.halfY + (c.halfX - c.halfY) * slew + kRoom;
      if (speed[k] > 2.f && x > -c.halfX && x < c.halfX + 0.3f * speed[k] && std::fabs(y) < half) {
        const float sd = p.dodge != 0.f ? p.dodge : y >= 0.f ? 1.f : -1.f;
        p.pos += l * (sd * std::min(half - sd * y, 9.f * dt));
      }
    }
    auto hit = [&](V3 q) {
      for (const CarSeen& c : cars)
        if (inside(inFrame(c, q, kRoom))) return true;
      return false;
    };
    if (hit(p.pos)) {
      ++leaps_;
      V3 best = p.pos;
      for (float r = 0.05f; r < 30.f && hit(best); r += r < 6.f ? 0.05f : 0.5f)
        for (int i = 0; i < 24; ++i) {
          const float a = 6.2831853f * float(i) / 24.f;
          const V3 q = p.pos + V3{std::cos(a), std::sin(a), 0.f} * r;
          if (!hit(q)) { best = q; break; }
        }
      p.pos = best;
    }

    const V3 went{p.pos.x - before.x, p.pos.y - before.y, 0.f};
    const float pace = len(went) / dt;
    if (len(went) > 1e-4f) p.pos.z = p.home.z + (behind_ ? 0.f : t.query(p.pos.x, p.pos.y).height - t.query(p.home.x, p.home.y).height);
    p.gait = std::fmod(p.gait + dt * 6.2831853f * std::min(pace, 7.f) / (1.3f + 0.25f * std::min(pace, 7.f)), 6.2831853f);  // (a stride: 1.6 m walking, 2.8 m running)

    // which way they face: where they run, else the nearest car, else the road
    // (standing, each turns the head to what they look at, and the feet only for a car that comes by, not all the way round)
    float to = p.yaw, stand = p.yaw;
    const bool passing = watched >= 0 && nearest < 90.f && speed[size_t(watched)] > 3.f;
    if (pace > 0.8f) to = std::atan2(went.y, went.x);
    else {
      const float face = t.isFlat() ? p.yaw : facing_[n];  // (straight at the road)
      const float at = watched >= 0 && nearest < 130.f ? std::atan2(cars[size_t(watched)].pos.y - p.pos.y, cars[size_t(watched)].pos.x - p.pos.x) : face;
      stand = face + p.body;
      switch (gazeOf(p, time_, passing || p.alarm > 0.f)) {
        case Gaze::Car: to = at; stand += 0.6f * wrap(at - stand); break;
        case Gaze::Road: to = face + 1.1f * (rnd(p.look, 52u + uint32_t(time_ / 9.f)) - 0.5f) * 2.f; break;
        case Gaze::Beside: to = stand + (rnd(p.look, 53) < 0.5f ? 0.9f : -0.9f); break;
        case Gaze::Phone: to = stand; break;
      }
    }
    if (p.seat != Seat::None && pace < 0.8f && p.alarm <= 0.f && std::hypot(p.home.x - p.pos.x, p.home.y - p.pos.y) < 0.3f) stand = p.seatYaw;
    const float turn = wrap(to - p.yaw), swing = pace > 0.8f ? turn : wrap(stand - p.yaw);
    p.head += (std::clamp(turn, -1.1f, 1.1f) - p.head) * std::min(6.f * dt, 1.f);
    if (pace > 0.8f || std::fabs(swing) > (p.seat != Seat::None ? 0.1f : 0.35f)) p.yaw = wrap(p.yaw + std::clamp(swing, -1.f, 1.f) * std::min((pace > 0.8f ? 9.f : 2.f) * dt, 1.f));
    // (one who films takes pictures of a car standing there too, on and off)
    const bool up = pace < 0.8f && p.alarm <= 0.f && watched >= 0 && (speed[size_t(watched)] > 3.f || (p.habit == Habit::Films && gazeOf(p, time_, false) != Gaze::Beside)) && nearest < (p.habit == Habit::Films ? 90.f : 45.f);
    p.raised += ((up ? 1.f : 0.f) - p.raised) * std::min(4.f * dt, 1.f);
  }
}

// ---------- the figure ----------

std::vector<float> personMesh(bool near) {
  std::vector<float> out;
  struct Ring { float z, x, y, rx, ry; };
  struct V { V3 p, n; float w, u, ao; };
  float dense = 0.f;  // how much closer a ring's points stand in front than behind (0: evenly)
  // rings joined into a closed tube; bend: where the elbow or knee is; root: the shoulder or hip
  auto tube = [&](const std::vector<Ring>& given, int region, int limb, int sides, float bend, float root, auto&& shape) {
    std::vector<Ring> r;
    for (size_t i = 0; i < given.size(); ++i)
      if (near || i == 0 || i + 1 == given.size() || i % 2 == 0) r.push_back(given[i]);
    std::vector<std::vector<V>> v(r.size());
    for (size_t i = 0; i < r.size(); ++i)
      for (int k = 0; k < sides; ++k) {
        const float t = 6.2831853f * float(k) / float(sides), a = t - dense * std::sin(t), c = std::cos(a), s = std::sin(a);
        V q;
        q.p = shape(V3{r[i].x + r[i].rx * c, r[i].y + r[i].ry * s, r[i].z}, c, s);
        q.w = bend > 0.f ? std::clamp((bend + 0.06f - r[i].z) / 0.12f, 0.f, 1.f) : 0.f;
        q.u = root > 0.f ? std::clamp((root + 0.05f - r[i].z) / 0.12f, 0.f, 1.f) : 0.f;
        q.ao = std::clamp(0.72f + 0.2f * r[i].z, 0.72f, 1.f);
        v[i].push_back(q);
      }
    for (size_t i = 0; i < r.size(); ++i)
      for (int k = 0; k < sides; ++k) {
        const V3 du = v[i][size_t((k + 1) % sides)].p - v[i][size_t((k + sides - 1) % sides)].p;
        const V3 dz = v[std::min(i + 1, r.size() - 1)][size_t(k)].p - v[i ? i - 1 : 0][size_t(k)].p;
        const float up = dz.z < 0.f ? -1.f : 1.f;
        v[i][size_t(k)].n = norm(cross(du, dz)) * up;
      }
    auto put = [&](const V& q) {
      out.insert(out.end(), {q.p.x, q.p.y, q.p.z, q.n.x, q.n.y, q.n.z, float(region), float(limb), q.w, q.u, q.ao, 0.f});
    };
    for (size_t i = 0; i + 1 < r.size(); ++i)
      for (int k = 0; k < sides; ++k) {
        const size_t a = size_t(k), b = size_t((k + 1) % sides);
        put(v[i][a]); put(v[i][b]); put(v[i + 1][b]);
        put(v[i][a]); put(v[i + 1][b]); put(v[i + 1][a]);
      }
    for (size_t e : {size_t(0), r.size() - 1}) {  // the ends
      V mid = v[e][0];
      mid.p = {r[e].x, r[e].y, r[e].z};
      mid.n = {0, 0, (e == 0) == (r[0].z < r.back().z) ? -1.f : 1.f};
      for (int k = 0; k < sides; ++k) { put(mid); put(v[e][size_t(k)]); put(v[e][size_t((k + 1) % sides)]); }
    }
  };
  auto plain = [](V3 p, float, float) { return p; };
  const int wide = near ? 15 : 6, slim = near ? 10 : 4;
  // the hips, and a jacket over them to the collar
  tube({{0.79f, 0, 0, 0.085f, 0.10f}, {0.84f, 0, 0, 0.115f, 0.155f}, {0.93f, 0, 0, 0.115f, 0.160f}, {0.98f, 0, 0, 0.10f, 0.15f}}, kTrousers, kTorso, wide, 0, 0, plain);
  tube({{0.825f, 0, 0, 0.112f, 0.158f}, {0.83f, 0, 0, 0.138f, 0.188f}, {0.93f, 0, 0, 0.136f, 0.184f}, {1.06f, 0.006f, 0, 0.126f, 0.170f}, {1.18f, 0.010f, 0, 0.130f, 0.176f},
        {1.30f, 0.006f, 0, 0.126f, 0.184f}, {1.365f, -0.002f, 0, 0.112f, 0.190f}, {1.405f, -0.010f, 0, 0.092f, 0.176f}, {1.440f, -0.014f, 0, 0.078f, 0.132f}, {1.472f, -0.013f, 0, 0.070f, 0.090f}, {1.508f, -0.007f, 0, 0.065f, 0.067f}},
       kTop, kTorso, wide, 0, 0, [](V3 p, float c, float) {
         // a collar follows the root of the neck: 7 cm lower at the throat than at the nape (a prior; it ran level, up to the chin)
         p.z -= 0.056f * std::clamp((p.z - 1.418f) / 0.06f, 0.f, 1.f) * std::max(0.15f + c, 0.f);
         return p;
       });
  // neck and head: a jaw, a brow, a nose
  tube({{1.41f, -0.012f, 0, 0.062f, 0.068f}, {1.46f, -0.010f, 0, 0.060f, 0.061f}, {1.52f, -0.004f, 0, 0.058f, 0.057f}, {1.58f, 0.000f, 0, 0.060f, 0.058f}}, kSkin, kHead, slim, 0, 0, plain);
  if (near) {
    // a head: its outline, then sockets, brow, nose, lips, chin and cheekbones laid on it, its points closest together in front
    // (the measures of a face, chin to crown 23 cm: priors)
    const Ring key[] = {{1.522f, 0.040f, 0, 0.018f, 0.016f}, {1.530f, 0.040f, 0, 0.040f, 0.034f}, {1.545f, 0.028f, 0, 0.064f, 0.052f}, {1.580f, 0.014f, 0, 0.083f, 0.064f}, {1.615f, 0.008f, 0, 0.092f, 0.071f},
                        {1.650f, 0.005f, 0, 0.096f, 0.075f}, {1.690f, 0.002f, 0, 0.096f, 0.076f}, {1.725f, -0.002f, 0, 0.082f, 0.066f}, {1.745f, -0.002f, 0, 0.050f, 0.042f}, {1.752f, -0.002f, 0, 0.02f, 0.02f}};
    std::vector<Ring> face;
    for (float z : {1.522f, 1.528f, 1.536f, 1.545f, 1.554f, 1.562f, 1.569f, 1.575f, 1.580f, 1.585f, 1.592f, 1.599f, 1.605f, 1.611f, 1.618f, 1.626f, 1.634f, 1.642f, 1.649f, 1.656f, 1.664f, 1.672f, 1.681f, 1.694f, 1.710f, 1.727f, 1.742f, 1.752f}) {
      size_t k = 0;
      while (k + 2 < std::size(key) && z > key[k + 1].z) ++k;
      const Ring &a = key[k ? k - 1 : 0], &b = key[k], &c = key[k + 1], &d = key[std::min(k + 2, std::size(key) - 1)];
      const float u = (z - b.z) / (c.z - b.z);
      auto on = [&](float p0, float p1, float p2, float p3) { return p1 + 0.5f * u * (p2 - p0 + u * (2 * p0 - 5 * p1 + 4 * p2 - p3 + u * (3 * (p1 - p2) + p3 - p0))); };
      face.push_back({z, on(a.x, b.x, c.x, d.x), 0, on(a.rx, b.rx, c.rx, d.rx), on(a.ry, b.ry, c.ry, d.ry)});
    }
    dense = 0.58f;
    tube(face, kSkin, kHead, 30, 0, 0, [](V3 p, float c, float) {
      if (c <= 0.f) return p;
      auto at = [&](float y, float wy, float z, float wz) { const float a = (std::fabs(p.y) - y) / wy, b = (p.z - z) / wz; return std::exp(-a * a - b * b); };
      const float down = std::clamp((1.658f - p.z) / (1.658f - 1.611f), 0.f, 1.f), under = std::clamp((p.z - 1.599f) / 0.009f, 0.f, 1.f), wide = 0.0075f + 0.0075f * down * down;
      p.x += (p.z < 1.668f ? (0.004f + 0.021f * down) * under * std::exp(-std::pow(p.y / wide, 2.f)) * (p.z > 1.658f ? (1.668f - p.z) / 0.010f : 1.f) : 0.f)  // the nose
             - 0.0085f * at(0.031f, 0.015f, 1.649f, 0.011f) + 0.0045f * at(0.026f, 0.026f, 1.671f, 0.007f)  // sockets, the brow over them
             + 0.0035f * at(0.047f, 0.016f, 1.628f, 0.012f)                                                 // cheekbones
             + 0.0055f * at(0.f, 0.021f, 1.5835f, 0.0045f) + 0.0060f * at(0.f, 0.018f, 1.5735f, 0.0045f) - 0.0025f * at(0.f, 0.024f, 1.5785f, 0.002f)  // lips
             - 0.0040f * at(0.f, 0.022f, 1.562f, 0.005f) + 0.0060f * at(0.f, 0.020f, 1.545f, 0.010f);       // the chin
      return p;
    });
    dense = 0.f;
    for (float s : {1.f, -1.f})  // ears
      tube({{1.612f, 0.000f, s * 0.074f, 0.006f, 0.004f}, {1.622f, -0.004f, s * 0.078f, 0.011f, 0.007f}, {1.640f, -0.008f, s * 0.082f, 0.015f, 0.009f}, {1.658f, -0.008f, s * 0.083f, 0.016f, 0.009f}, {1.670f, -0.006f, s * 0.079f, 0.009f, 0.006f}},
           kSkin, kHead, 7, 0, 0, plain);
  } else {
    tube({{1.530f, 0.045f, 0, 0.030f, 0.028f}, {1.545f, 0.032f, 0, 0.060f, 0.050f}, {1.580f, 0.018f, 0, 0.083f, 0.066f}, {1.615f, 0.010f, 0, 0.092f, 0.073f}, {1.650f, 0.006f, 0, 0.096f, 0.076f},
          {1.690f, 0.002f, 0, 0.095f, 0.075f}, {1.725f, -0.002f, 0, 0.082f, 0.066f}, {1.745f, -0.002f, 0, 0.050f, 0.042f}},
         kSkin, kHead, wide, 0, 0, [](V3 p, float c, float s) {
           if (c > 0.95f && std::fabs(s) < 0.2f) p.x += 0.022f * std::exp(-std::pow((p.z - 1.612f) / 0.018f, 2.f)) - 0.004f * std::exp(-std::pow((p.z - 1.652f) / 0.014f, 2.f));
           return p;
         });
  }
  // (hair stands some 14 mm off the scalp over the crown, less at the sides: a prior. At the scalp's own height the scalp showed through it)
  tube({{1.565f, -0.012f, 0, 0.080f, 0.068f}, {1.61f, -0.009f, 0, 0.101f, 0.086f}, {1.66f, -0.006f, 0, 0.110f, 0.091f}, {1.70f, -0.004f, 0, 0.112f, 0.091f}, {1.741f, -0.004f, 0, 0.097f, 0.080f}, {1.766f, -0.004f, 0, 0.056f, 0.048f}},
       kHair, kHead, wide, 0, 0, [](V3 p, float c, float) {
         // (the face is clear of it, up to a hairline some 6 cm over the brow, lower at the temples: a prior. It lay 1.5 cm over the brow, as a helmet)
         if (c > 0.05f && p.z < 1.700f + 0.030f * std::clamp(2.f * c - 0.7f, 0.f, 1.f)) p.x = std::min(p.x, 0.010f + 0.02f * c);
         return p;
       });
  // a cap's peak (drawn on those who wear one)
  tube({{1.688f, 0.10f, 0, 0.075f, 0.068f}, {1.698f, 0.10f, 0, 0.070f, 0.066f}}, kBrim, kHead, slim, 0, 0, plain);
  for (float s : {1.f, -1.f}) {
    const int leg = s > 0 ? kLegL : kLegR, arm = s > 0 ? kArmL : kArmR;
    tube({{0.93f, 0, s * 0.080f, 0.085f, 0.078f}, {0.84f, 0.002f, s * 0.088f, 0.090f, 0.080f}, {0.72f, 0.004f, s * 0.090f, 0.079f, 0.072f}, {0.60f, 0.006f, s * 0.092f, 0.072f, 0.066f}, {0.572f, 0.007f, s * 0.092f, 0.070f, 0.065f}, {0.558f, 0.007f, s * 0.092f, 0.069f, 0.064f}, {0.54f, 0.008f, s * 0.092f, 0.068f, 0.063f},
          {0.48f, 0.006f, s * 0.092f, 0.066f, 0.062f}, {0.42f, 0, s * 0.092f, 0.067f, 0.061f}, {0.32f, -0.006f, s * 0.092f, 0.066f, 0.060f}, {0.18f, 0, s * 0.092f, 0.061f, 0.056f}, {0.07f, 0.006f, s * 0.092f, 0.068f, 0.058f}},
         kTrousers, leg, slim, 0.51f, 0.90f, plain);
    tube({{0.f, 0.052f, s * 0.095f, 0.125f, 0.042f}, {0.012f, 0.052f, s * 0.095f, 0.135f, 0.047f}, {0.045f, 0.046f, s * 0.095f, 0.122f, 0.046f}, {0.075f, 0.014f, s * 0.093f, 0.075f, 0.043f}, {0.11f, 0, s * 0.09f, 0.045f, 0.040f}},
         kShoes, leg, slim, 0.51f, 0.90f, plain);
    auto ay = [s](float z) { return s * (0.186f + (1.42f - z) * 0.10f); };
    tube({{1.436f, -0.012f, s * 0.120f, 0.044f, 0.022f}, {1.424f, -0.010f, s * 0.146f, 0.052f, 0.032f}, {1.400f, -0.006f, s * 0.166f, 0.056f, 0.044f}, {1.36f, -0.002f, ay(1.37f), 0.056f, 0.049f}, {1.28f, 0, ay(1.28f), 0.051f, 0.046f},
          {1.20f, 0, ay(1.20f), 0.047f, 0.043f}, {1.13f, 0, ay(1.13f), 0.044f, 0.041f}, {1.08f, 0.002f, ay(1.08f), 0.043f, 0.040f}, {0.98f, 0.006f, ay(0.98f), 0.040f, 0.036f}, {0.90f, 0.008f, ay(0.90f), 0.037f, 0.033f}},
         kTop, arm, slim, 1.13f, 1.41f, plain);
    if (near) {
      // a hand hanging: the wrist, the palm toward the leg, four fingers a little curled and the thumb in front
      tube({{0.915f, 0.008f, ay(0.915f), 0.027f, 0.021f}, {0.885f, 0.009f, ay(0.885f), 0.027f, 0.018f}, {0.862f, 0.011f, ay(0.862f), 0.034f, 0.017f}, {0.830f, 0.013f, ay(0.830f), 0.040f, 0.015f}, {0.808f, 0.015f, ay(0.808f), 0.038f, 0.012f}},
           kSkin, arm, slim, 1.13f, 1.41f, plain);
      // (at rest they lie against one another and curl, the little finger most: straight and apart they looked like a rake's teeth)
      const float tip[4] = {0.752f, 0.739f, 0.733f, 0.737f};  // (from the little finger to the first)
      for (int f = 0; f < 4; ++f) {
        const float x = 0.015f - 0.0262f + 0.0175f * float(f), y = ay(0.80f), l = 0.816f - tip[f], curl = 1.25f - 0.12f * float(f);
        tube({{0.816f, x, y, 0.0100f, 0.0105f}, {0.816f - 0.52f * l, x + 0.001f, y - s * 0.009f * curl, 0.0096f, 0.0098f}, {0.816f - 0.86f * l, x + 0.001f, y - s * 0.027f * curl, 0.0088f, 0.0090f}, {tip[f], x, y - s * 0.042f * curl, 0.0060f, 0.0070f}},
             kSkin, arm, 5, 1.13f, 1.41f, plain);
      }
      tube({{0.880f, 0.030f, ay(0.88f), 0.012f, 0.012f}, {0.848f, 0.052f, ay(0.848f) - s * 0.006f, 0.0125f, 0.012f}, {0.815f, 0.060f, ay(0.815f) - s * 0.013f, 0.0105f, 0.010f}, {0.790f, 0.060f, ay(0.79f) - s * 0.018f, 0.005f, 0.005f}},
           kSkin, arm, 5, 1.13f, 1.41f, plain);
    } else {
      tube({{0.91f, 0.008f, ay(0.91f), 0.027f, 0.021f}, {0.865f, 0.010f, ay(0.865f), 0.038f, 0.019f}, {0.81f, 0.014f, ay(0.81f), 0.040f, 0.018f}, {0.765f, 0.018f, ay(0.765f), 0.030f, 0.014f}, {0.735f, 0.02f, ay(0.735f), 0.014f, 0.008f}},
           kSkin, arm, slim, 1.13f, 1.41f, plain);
    }
  }
  // a skirt (on those who wear one), flared from the waist
  tube({{0.47f, 0.004f, 0, 0.165f, 0.215f}, {0.475f, 0.004f, 0, 0.170f, 0.220f}, {0.62f, 0.002f, 0, 0.156f, 0.206f}, {0.80f, 0, 0, 0.140f, 0.188f}, {0.92f, 0, 0, 0.126f, 0.172f}, {0.99f, 0, 0, 0.112f, 0.160f}},
       kSkirt, kTorso, wide, 0, 0, plain);
  // a rucksack (on those who carry one)
  tube({{1.02f, -0.150f, 0, 0.06f, 0.11f}, {1.04f, -0.170f, 0, 0.085f, 0.135f}, {1.20f, -0.175f, 0, 0.090f, 0.140f}, {1.36f, -0.160f, 0, 0.070f, 0.125f}, {1.41f, -0.140f, 0, 0.04f, 0.09f}}, kPack, kTorso, slim, 0, 0, plain);
  // a flag on a stick in it (for those who wave one): out beyond the hand, which is up when the arm is
  tube({{-0.42f, 0.02f, -0.245f, 0.009f, 0.009f}, {0.90f, 0.02f, -0.245f, 0.009f, 0.009f}}, kStick, kArmR, 4, 1.13f, 1.41f, plain);
  const int bits = near ? 6 : 3;
  for (int i = 0; i < bits; ++i)
    for (int k = 0; k < 6; ++k) {
      const float u = float(i + (k == 1 || k == 2 || k == 4)) / float(bits), z = k == 2 || k == 4 || k == 5 ? 0.12f : -0.40f;
      out.insert(out.end(), {0.03f + 0.75f * u, -0.245f, z, 0.f, 1.f, 0.f, float(kCloth), float(kArmR), 1.f, 1.f, 1.f, 0.f});
    }
  // a phone in the right hand (drawn while they film)
  tube({{0.70f, 0.045f, -0.246f, 0.006f, 0.040f}, {0.84f, 0.045f, -0.240f, 0.006f, 0.040f}}, kPhone, kArmR, 4, 1.13f, 1.41f, plain);
  return out;
}

std::vector<float> seatedMesh(int detail) {
  std::vector<float> out;
  if (detail >= 2) {
    // the standing figure with its hips and knees bent, as the shader bends them; without what only those by the track carry
    const std::vector<float> v = personMesh(detail == 3);
    auto turn = [](float& x, float& z, float a) { const float c = std::cos(a), s = std::sin(a), q = c * x - s * z; z = s * x + c * z; x = q; };
    for (size_t i = 0; i + 36 <= v.size(); i += 36) {
      if (v[i + 6] > float(kBrim) + 0.5f) continue;
      for (size_t k = i; k < i + 36; k += 12) {
        std::array<float, 12> q;
        std::copy_n(v.begin() + std::ptrdiff_t(k), 12, q.begin());
        const int limb = int(q[7] + 0.5f);
        if (limb == 2 || limb == 3) {
          const float knee = -1.45f * q[8], hip = 1.50f * q[9];
          q[2] -= 0.51f; turn(q[0], q[2], knee); q[2] += 0.51f; turn(q[3], q[5], knee);
          q[2] -= 0.90f; turn(q[0], q[2], hip); q[2] += 0.90f; turn(q[3], q[5], hip);
          q[1] += (limb == 2 ? 1.f : -1.f) * 0.05f * std::clamp(q[0] / 0.4f, 0.f, 1.f);
          q[7] = float(kTorso); q[8] = q[9] = 0.f;
        }
        out.insert(out.end(), q.begin(), q.end());
      }
    }
    return out;
  }
  // a closed tube through rings, each a middle and two half widths; every ring lies across the tube's own run
  struct Ring { V3 at; float a, b; };
  auto tube = [&](const std::vector<Ring>& r, V3 ea, V3 eb, int region, int limb, int sides, float bend, float root) {
    auto corner = [&](const Ring& q, int k) {
      const float t = 6.2831853f * (float(k) + 0.5f) / float(sides);
      return q.at + ea * (q.a * std::cos(t)) + eb * (q.b * std::sin(t));
    };
    auto put = [&](V3 p, V3 n) {
      out.insert(out.end(), {p.x, p.y, p.z, n.x, n.y, n.z, float(region), float(limb), bend > 0.f ? std::clamp((bend + 0.06f - p.z) / 0.12f, 0.f, 1.f) : 0.f,
                             root > 0.f ? std::clamp((root + 0.05f - p.z) / 0.12f, 0.f, 1.f) : 0.f, std::clamp(0.15f + 0.55f * p.z, 0.45f, 1.f), 0.f});
    };
    for (size_t i = 0; i + 1 < r.size(); ++i)
      for (int k = 0; k < sides; ++k) {
        const V3 a = corner(r[i], k), b = corner(r[i], k + 1), c = corner(r[i + 1], k + 1), d = corner(r[i + 1], k);
        const V3 mid = (r[i].at + r[i + 1].at) * 0.5f;
        auto n = [&](V3 p, const Ring& q) { const V3 o = p - q.at; return len(o) > 1e-5f ? norm(o) : norm(p - mid); };
        put(a, n(a, r[i])); put(b, n(b, r[i])); put(c, n(c, r[i + 1]));
        put(a, n(a, r[i])); put(c, n(c, r[i + 1])); put(d, n(d, r[i + 1]));
      }
    const V3 end = norm(r.back().at - r[r.size() - 2].at);
    for (int k = 0; k + 1 < sides - 1; ++k) { put(corner(r.back(), 0), end); put(corner(r.back(), k + 1), end); put(corner(r.back(), k + 2), end); }
  };
  const V3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
  if (detail == 0) {  // (three-sided: what is left of the far figure's outline and colours)
    tube({{{0, 0, 0.80f}, 0.16f, 0.23f}, {{0, 0, 1.44f}, 0.12f, 0.19f}}, X, Y, kTop, kTorso, 3, 0, 0);
    tube({{{0.02f, 0, 1.44f}, 0.09f, 0.075f}, {{0.02f, 0, 1.64f}, 0.11f, 0.09f}}, X, Y, kSkin, kHead, 3, 0, 0);
    tube({{{-0.01f, 0, 1.64f}, 0.12f, 0.10f}, {{0, 0, 1.75f}, 0.08f, 0.07f}}, X, Y, kHair, kHead, 3, 0, 0);
    tube({{{0.02f, 0, 0.88f}, 0.19f, 0.10f}, {{0.46f, 0, 0.90f}, 0.17f, 0.08f}}, Y, Z, kTrousers, kTorso, 3, 0, 0);
    tube({{{0.45f, 0, 0.93f}, 0.075f, 0.15f}, {{0.42f, 0, 0.44f}, 0.06f, 0.13f}}, X, Y, kTrousers, kTorso, 3, 0, 0);
    return out;
  }
  tube({{{0, 0, 0.80f}, 0.14f, 0.20f}, {{0, 0, 1.30f}, 0.14f, 0.23f}, {{0, 0, 1.46f}, 0.06f, 0.10f}}, X, Y, kTop, kTorso, 4, 0, 0);
  tube({{{0.02f, 0, 1.46f}, 0.06f, 0.05f}, {{0.02f, 0, 1.64f}, 0.10f, 0.08f}}, X, Y, kSkin, kHead, 4, 0, 0);
  tube({{{-0.01f, 0, 1.64f}, 0.112f, 0.092f}, {{0, 0, 1.75f}, 0.06f, 0.05f}}, X, Y, kHair, kHead, 4, 0, 0);
  // (the legs as one, already bent: no limb of the shader's)
  tube({{{0.02f, 0, 0.88f}, 0.17f, 0.080f}, {{0.46f, 0, 0.90f}, 0.1445f, 0.065f}}, Y, Z, kTrousers, kTorso, 4, 0, 0);
  tube({{{0.45f, 0, 0.93f}, 0.060f, 0.136f}, {{0.42f, 0, 0.44f}, 0.050f, 0.119f}}, X, Y, kTrousers, kTorso, 4, 0, 0);
  return out;
}

}  // namespace race
