#pragma once
// The ground round the circuit: a 25 m grid pinned 0.25 m under the track's
// surface within 30 m of the centre line and relaxed smoothly in between
// (so stretches of track at different heights meet without a step), with
// rolling hills rising from ~120 m beyond the track out to 1.6 km. Shared by
// the renderer's ground mesh and the scenery's placement.
#include "Track.h"
#include <cstdint>
#include <vector>

namespace race {

class Terrain {
 public:
  explicit Terrain(const Track&, float pad = 1600.f, float cell = 25.f);
  static float hills(float x, float y);  // the hills' height before the ramp from the track
  float height(float x, float y) const;  // bilinear; clamped at the edges
  float drawn(float x, float y) const;   // on the two flat triangles each cell is drawn as
  float x0() const { return x0_; }
  float y0() const { return y0_; }
  float cell() const { return cell_; }
  int nx() const { return nx_; }  // cells; nodes are nx+1 by ny+1
  int ny() const { return ny_; }
  float node(int i, int j) const { return h_[size_t(j) * (nx_ + 1) + i]; }
  // a corner of the ground as it is drawn: a stage's is lower than the ground itself, to stay under the strip that lies on it
  float drawnNode(int i, int j) const { return drawn_.empty() ? node(i, j) : drawn_[size_t(j) * (nx_ + 1) + i]; }

 private:
  float x0_, y0_, cell_;
  int nx_, ny_;
  std::vector<float> h_, drawn_;
  // lowers `h`'s corners till neither its cells nor their triangles come within `under` of what a car can stand on
  void giveWay(const Track&, std::vector<float>& h, float under) const;
};

}  // namespace race
