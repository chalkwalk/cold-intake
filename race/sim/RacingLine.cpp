#include "RacingLine.h"
#include <algorithm>
#include <cmath>

namespace race {

namespace {
int pointsOf(const Track& t) { return std::max(8, int(std::floor(t.length() / RacingLine::kStep))); }
size_t at(int i, int n) { return size_t(((i % n) + n) % n); }
}  // namespace

RacingLine::RacingLine(const Track& t, float margin, float use) : length_(t.length()) {
  const int n = pointsOf(t);
  use = std::clamp(use, 0.f, 2.f);
  lat_.assign(size_t(n), 0.f);
  if (use > 0.f && use < 2.f) {
    const std::vector<float> apex = leastBend(t, margin, true);
    const float k = std::min(use, 1.f);
    for (int i = 0; i < n; ++i) lat_[size_t(i)] = k * apex[size_t(i)];
  }
  if (use > 1.f) {
    const std::vector<float> race = leastBend(t, margin, false);
    const float k = use - 1.f;
    for (int i = 0; i < n; ++i) lat_[size_t(i)] += k * (race[size_t(i)] - lat_[size_t(i)]);
  }
  // to the fixed spacing kStep for lookups
  const float step = length_ / float(n);
  std::vector<float> out(size_t(std::ceil(length_ / kStep)));
  for (size_t j = 0; j < out.size(); ++j) {
    const float f = float(j) * kStep / step, u = f - std::floor(f);
    out[j] = lat_[at(int(f), n)] * (1 - u) + lat_[at(int(f) + 1, n)] * u;
  }
  lat_ = out;
}

// offsets at the lap's n even points. apexOnly: from the middle to the inside of the
// nearest corner, within 40 m of it; the middle of the road elsewhere
std::vector<float> RacingLine::leastBend(const Track& t, float margin, bool apexOnly) {
  const int n = pointsOf(t);
  const float length = t.length(), step = length / float(n);
  // (a stage's road is narrower where the verge has crept in: the least within 6 m)
  std::vector<float> right(static_cast<size_t>(n)), left(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i)
    for (float side : {-1.f, 1.f}) {
      float e = t.tarmacHalf();
      if (t.kind() == TrackKind::Rally)
        for (float d = -6.f; d <= 6.f; d += 2.f) e = std::min(e, t.roadEdge(float(i) * step + d, side));
      (side < 0.f ? right : left)[size_t(i)] = std::max(e - margin, 0.f);
    }
  if (apexOnly) {
    constexpr float kCorner = 1.f / 300.f, kNear = 40.f, kFar = 160.f;  // what they call a corner, and how near it is (priors)
    std::vector<float> bend(static_cast<size_t>(n)), reach(bend);
    for (int i = 0; i < n; ++i) {
      const float b = bend[size_t(i)] = std::remainder(t.heading(float(i) * step + 5.f) - t.heading(float(i) * step - 5.f), 6.2831853f) / 10.f;
      // to cross w metres of road in a length L bends the path by up to 6w/L2: the wider and quicker the
      // corner, the sooner they start, so that getting to its inside is no tighter than half the corner itself
      reach[size_t(i)] = std::fabs(b) > kCorner ? std::clamp(std::sqrt(12.f * (b > 0.f ? left : right)[size_t(i)] / std::fabs(b)), kNear, kFar) : 0.f;
    }
    for (int i = 0; i < n; ++i) {
      float turn = 0.f;
      for (int j = 0; j <= int(kFar / step) && turn == 0.f; ++j)
        for (int q : {i + j, i - j})
          if (turn == 0.f && float(j) * step <= reach[at(q, n)]) turn = bend[at(q, n)];
      if (turn <= 0.f) left[size_t(i)] = 0.f;
      if (turn >= 0.f) right[size_t(i)] = 0.f;
    }
  }
  // On a speedway, whose turns are taken all but flat out, the shorter way round is worth more than the
  // gentler: length counts too, as 1/m2 of bending
  // (set on lap times, a prior: 1e-4 to 1e-3 are alike; on a road circuit any of it is slower)
  const float kShort = t.kind() == TrackKind::Speedway ? 2e-4f : 0.f;
  std::vector<double> prev;
  for (int k : {16, 8, 4, 2, 1}) {
    const int N = std::max(n / k, 8);
    std::vector<double> x(static_cast<size_t>(N)), lo(x), hi(x), cx(x), cy(x), lx(x), ly(x);
    for (int i = 0; i < N; ++i) {
      const size_t m = size_t(i);
      const float s = float(double(length) * i / N), h = t.heading(s);
      const V3 c = t.centre(s);
      cx[m] = c.x; cy[m] = c.y; lx[m] = -std::sin(h); ly[m] = std::cos(h);
      const size_t e = at(int(s / step), n);
      lo[m] = -right[e]; hi[m] = left[e];
      if (!prev.empty()) {
        const int P = int(prev.size());
        const double f = double(i) * P / N, u = f - std::floor(f);
        x[m] = prev[at(int(f), P)] * (1 - u) + prev[at(int(f) + 1, P)] * u;
      }
      x[m] = std::clamp(x[m], lo[m], hi[m]);
    }
    // each point in turn to where the bending about it (and b times the length) is least, over-relaxed
    const double H = double(length) / N, b = double(kShort) * H * H, D = 6 + 2 * b;
    const int sweeps = k == 16 ? 4000 : 800;
    for (int it = 0; it < sweeps; ++it)
      for (int i = 0; i < N; ++i) {
        const size_t m = size_t(i), a1 = at(i - 1, N), b1 = at(i + 1, N), a2 = at(i - 2, N), b2 = at(i + 2, N);
        const double wx = ((4 + b) * (cx[a1] + lx[a1] * x[a1] + cx[b1] + lx[b1] * x[b1]) - (cx[a2] + lx[a2] * x[a2] + cx[b2] + lx[b2] * x[b2])) / D - cx[m];
        const double wy = ((4 + b) * (cy[a1] + ly[a1] * x[a1] + cy[b1] + ly[b1] * x[b1]) - (cy[a2] + ly[a2] * x[a2] + cy[b2] + ly[b2] * x[b2])) / D - cy[m];
        x[m] = std::clamp(x[m] + 1.5 * (wx * lx[m] + wy * ly[m] - x[m]), lo[m], hi[m]);
      }
    prev = x;
  }
  std::vector<float> out(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) out[size_t(i)] = float(prev[at(i, int(prev.size()))]);
  return out;
}

RacingLine RacingLine::mix(const RacingLine& apex, const RacingLine& racing, float use) {
  RacingLine l = racing;
  const float a = std::clamp(use, 0.f, 1.f), b = std::clamp(use - 1.f, 0.f, 1.f);
  for (size_t i = 0; i < l.lat_.size(); ++i) l.lat_[i] = a * apex.lat_[i] + b * (racing.lat_[i] - a * apex.lat_[i]);
  return l;
}

float RacingLine::lateral(float s) const {
  const int n = int(lat_.size());
  const float f = std::fmod(std::fmod(s, length_) + length_, length_) / kStep;
  const int i0 = int(f) % n, i1 = (i0 + 1) % n;
  const float u = f - std::floor(f);
  return lat_[size_t(i0)] * (1 - u) + lat_[size_t(i1)] * u;
}

}  // namespace race
