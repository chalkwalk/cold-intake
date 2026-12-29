#include "Terrain.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
// value noise for the hills (deterministic, in [0, 1])
float hash2(int x, int y) {
  uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float(h ^ (h >> 16)) / 4294967295.f;
}
float vnoise(float x, float y) {
  const int i = int(std::floor(x)), j = int(std::floor(y));
  float u = x - float(i), v = y - float(j);
  u = u * u * (3.f - 2.f * u);
  v = v * v * (3.f - 2.f * v);
  return (hash2(i, j) * (1 - u) + hash2(i + 1, j) * u) * (1 - v) + (hash2(i, j + 1) * (1 - u) + hash2(i + 1, j + 1) * u) * v;
}
float smooth01(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}
}  // namespace

float Terrain::hills(float x, float y) {
  // rolling hills ~1 km across, up to ~80 m, with smaller folds on them
  float h = 0, a = 1, f = 1.f / 900.f, sum = 0;
  for (int o = 0; o < 4; ++o) {
    h += a * vnoise(x * f + 17.3f * o, y * f - 9.1f * o);
    sum += a;
    a *= 0.45f;
    f *= 2.1f;
  }
  h /= sum;
  return 110.f * std::max(h - 0.28f, 0.f);
}

Terrain::Terrain(const Track& t, float pad, float cell) : cell_(cell) {
  if (t.floor()) {  // (a stage has its own already: its ground runs into it, so that is drawn a little under)
    *this = *t.floor();
    drawn_ = h_;
    for (int j = 0; j <= ny_; ++j)
      for (int i = 0; i <= nx_; ++i)
        if (std::fabs(t.query(x0_ + i * cell_, y0_ + j * cell_).lateral) < t.barrier() + 8.f) drawn_[size_t(j) * (nx_ + 1) + i] -= 0.35f;
    giveWay(t, drawn_, 0.12f);  // (a ditch is narrower than the places looked at)
    return;
  }
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (float s = 0; s < t.length(); s += 5.f) {
    const V3 p = t.centre(s);
    x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y);
  }
  x0_ = x0 - pad; y0_ = y0 - pad;
  nx_ = int((x1 + pad - x0_) / cell) + 1;
  ny_ = int((y1 + pad - y0_) / cell) + 1;
  const size_t W = size_t(nx_ + 1);
  h_.assign(W * (ny_ + 1), 0.f);
  std::vector<char> pinned(h_.size(), 0);
  std::vector<float> away(h_.size(), 0.f);
  for (int j = 0; j <= ny_; ++j)
    for (int i = 0; i <= nx_; ++i) {
      const TrackHit q = t.query(x0_ + i * cell, y0_ + j * cell);
      // (further under where the road falls across, which this grid is too
      // coarse to follow; a speedway's banking stands on level ground)
      h_[j * W + i] = t.kind() == TrackKind::Speedway ? (q.lateral * t.outerSide() > 0.f && std::fabs(q.lateral) > t.barrier(q.lateral) ? -0.3f : Track::kInfield - 0.25f) : q.height - 0.25f - 3.f * std::fabs(t.bank(q.s)) - (t.kind() == TrackKind::Rally ? 0.45f : 0.f);
      pinned[j * W + i] = std::fabs(q.lateral) < t.runoff(q.lateral) + 5.f;
      away[j * W + i] = std::fabs(q.lateral);
    }
  // relax the free nodes (Gauss-Seidel on the Laplacian)
  // (border nodes average the neighbours they have)
  for (int it = 0; it < 400; ++it)
    for (int j = 0; j <= ny_; ++j)
      for (int i = 0; i <= nx_; ++i) {
        const size_t k = j * W + i;
        if (pinned[k]) continue;
        float sum = 0; int n = 0;
        if (i > 0) { sum += h_[k - 1]; ++n; }
        if (i < nx_) { sum += h_[k + 1]; ++n; }
        if (j > 0) { sum += h_[k - W]; ++n; }
        if (j < ny_) { sum += h_[k + W]; ++n; }
        h_[k] = sum / n;
      }
  // hills beyond the circuit: none within 90 m of the run-off (the paddock,
  // stands and trees stand on the flat), rising to full height 500 m out
  for (int j = 0; j <= ny_; ++j)
    for (int i = 0; i <= nx_; ++i) {
      const size_t k = j * W + i;
      h_[k] += hills(x0_ + i * cell, y0_ + j * cell) * smooth01(t.runoff() + 90.f, t.runoff() + 500.f, away[k]);
    }
  // and nowhere over what a car can stand on, as far as the walls: this grid is coarser than the road's own
  // section, and what is drawn of it would hide the road, or swallow the wheels
  // (but not where a 4x4 course's obstacles rise and dip shorter than this grid; other stages: drawn_, above)
  if (t.kind() != TrackKind::Rally || t.trail()) giveWay(t, h_, t.trail() ? 0.6f : 0.05f);
}

void Terrain::giveWay(const Track& t, std::vector<float>& h, float under) const {
  struct Spot { size_t k; float u, v, most; };  // a place on the ground: its cell, where in it, and the most it may be there
  std::vector<Spot> spots;
  for (float s = 0; s < t.length(); s += 2.f) {
    const V3 c = t.centre(s);
    const float hd = t.heading(s), lx = -std::sin(hd), ly = std::cos(hd);
    for (float side : {1.f, -1.f})
      for (float al = 0.f; al <= t.barrier(side) + 0.5f; al += 1.f) {
        const float x = c.x + lx * al * side, y = c.y + ly * al * side;
        const float fx = (x - x0_) / cell_, fy = (y - y0_) / cell_;
        const int i = std::clamp(int(fx), 0, nx_ - 1), j = std::clamp(int(fy), 0, ny_ - 1);
        spots.push_back({size_t(j) * size_t(nx_ + 1) + size_t(i), fx - float(i), fy - float(j), t.query(x, y).height - under});
      }
  }
  const size_t W = size_t(nx_ + 1);
  bool over = true;
  for (int pass = 0; over && pass < 40; ++pass) {
    over = false;
    for (const Spot& p : spots) {
      const float u = p.u, v = p.v, a = h[p.k], b = h[p.k + 1], c = h[p.k + W + 1], d = h[p.k + W];
      const float level = (a * (1 - u) + b * u) * (1 - v) + (d * (1 - u) + c * u) * v;
      const float flat = u >= v ? a + (b - a) * u + (c - b) * v : a + (c - d) * u + (d - a) * v;
      const float by = std::max(level, flat) - p.most;
      if (by <= 0.f) continue;
      if (by > 0.01f) over = true;
      // (each corner of the cell gives way by its share)
      const float w[4] = {(1 - u) * (1 - v), u * (1 - v), (1 - u) * v, u * v};
      const float sq = w[0] * w[0] + w[1] * w[1] + w[2] * w[2] + w[3] * w[3];
      for (size_t q = 0; q < 4; ++q) h[p.k + (q / 2) * W + q % 2] -= by * w[q] / sq;
    }
  }
}

float Terrain::height(float x, float y) const {
  const float fx = std::clamp((x - x0_) / cell_, 0.f, float(nx_) - 1e-3f);
  const float fy = std::clamp((y - y0_) / cell_, 0.f, float(ny_) - 1e-3f);
  const int i = int(fx), j = int(fy);
  const float u = fx - i, v = fy - j;
  return (node(i, j) * (1 - u) + node(i + 1, j) * u) * (1 - v) + (node(i, j + 1) * (1 - u) + node(i + 1, j + 1) * u) * v;
}

float Terrain::drawn(float x, float y) const {
  const float fx = std::clamp((x - x0_) / cell_, 0.f, float(nx_) - 1e-3f);
  const float fy = std::clamp((y - y0_) / cell_, 0.f, float(ny_) - 1e-3f);
  const int i = int(fx), j = int(fy);
  const float u = fx - i, v = fy - j, a = drawnNode(i, j), b = drawnNode(i + 1, j), c = drawnNode(i + 1, j + 1), d = drawnNode(i, j + 1);
  return u >= v ? a + (b - a) * u + (c - b) * v : a + (c - d) * u + (d - a) * v;
}

}  // namespace race
