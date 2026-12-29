#include "TrackRubber.h"
#include "Oil.h"
#include <algorithm>
#include <cmath>

namespace race {

namespace { constexpr float kG = 9.81f; }

TrackRubber::TrackRubber(const Track& t, const RacingLine& line)
    : length_(t.length()), half_(t.tarmacHalf() + Track::kKerbWidth), ns_(std::max(2, int(std::ceil(length_ / kCell)))),
      nl_(int(2.f * half_ / kBand) + 1), on_(t.kind() != TrackKind::Rally) {
  for (auto& f : f_) f.assign(size_t(ns_) * nl_, 0.f);
  bytes_.assign(size_t(ns_) * nl_ * 3, 0);
  line_.resize(ns_);
  work_.assign(ns_, 0.f);
  // how hard a car on the line works its tyres: a point mass at 1 g in any direction, 0.4 g forwards, up to 75 m/s
  std::vector<V3> p(ns_);
  for (int i = 0; i < ns_; ++i) {
    const float s = i * kCell, hd = t.heading(s);
    line_[i] = line.lateral(s);
    p[i] = t.centre(s) + V3{-std::sin(hd), std::cos(hd), 0} * line_[i];
  }
  std::vector<float> k(ns_), v(ns_);
  constexpr int kSpan = 6;  // 12 m each way: the line's points are not that smooth
  for (int i = 0; i < ns_; ++i) {
    const V3 a = p[i] - p[(i + ns_ - kSpan) % ns_], b = p[(i + kSpan) % ns_] - p[i];
    k[i] = std::fabs(std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y)) / (kSpan * kCell);
    v[i] = std::min(75.f, std::sqrt(kG / std::max(k[i], 1e-5f)));
  }
  auto left = [&](int i) { const float ay = v[i] * v[i] * k[i] / kG; return kG * std::sqrt(std::max(1.f - ay * ay, 0.f)); };
  for (int n = 0; n < 2 * ns_; ++n) {
    const int i = n % ns_, j = (i + 1) % ns_;
    v[j] = std::min(v[j], std::sqrt(v[i] * v[i] + 2.f * kCell * std::min(left(i), 0.4f * kG)));
  }
  for (int n = 2 * ns_; n > 0; --n) {
    const int i = n % ns_, j = (i + ns_ - 1) % ns_;
    v[j] = std::min(v[j], std::sqrt(v[i] * v[i] + 2.f * kCell * left(i)));
  }
  std::vector<float> use(ns_);
  for (int i = 0; i < ns_; ++i) {
    const int j = (i + 1) % ns_;
    use[i] = std::min(1.f, std::hypot(v[i] * v[i] * k[i], (v[j] * v[j] - v[i] * v[i]) / (2.f * kCell)) / kG);
  }
  for (int i = 0; i < ns_; ++i) {  // (over 20 m)
    for (int d = -5; d <= 5; ++d) work_[i] += use[(i + d + ns_) % ns_] / 11.f;
  }
  reset(0);
}

void TrackRubber::reset(int state) {
  for (int i = 0; i < ns_; ++i)
    for (int j = 0; j < nl_; ++j) {
      const float off = std::fabs(-half_ + j * kBand - line_[i]);
      // cars differ by about a metre in where they put their wheels, 0.8 m either side
      const float x = std::clamp((off - 0.9f) / 1.9f, 0.f, 1.f), in = 1.f - x * x * (3.f - 2.f * x);
      const size_t c = size_t(i) * nl_ + j;
      f_[0][c] = on_ ? (state == 0 ? 0.2f : 1.f) * in * (0.3f + 0.7f * work_[i]) : 0.f;
      f_[1][c] = on_ && state != 0 ? grimeCover(off) / kGrimeMax : 0.f;
      f_[2][c] = 0.f;
    }
  picture();
}

void TrackRubber::tyre(float s, float lat, float speed, float work, float dt) {
  if (!on_ || std::fabs(lat) > half_ || speed <= 0.5f) return;
  const int i = int(std::fmod(std::fmod(s, length_) + length_, length_) / kCell) % ns_;
  const int j = std::clamp(int(std::lround((lat + half_) / kBand)), 0, nl_ - 1);
  const float passes = std::min(speed * dt / kCell, 1.f), w = std::clamp(work, 0.f, 1.f);
  float& r = f_[0][size_t(i) * nl_ + j];
  float& l = f_[1][size_t(i) * nl_ + j];
  r += (1.f - r) * passes * w / kRubberPasses;
  l *= 1.f - 0.03f * passes;  // swept aside: some thirty passes clear a line
  const float fl = (lat + half_) / kBand, v = fl - std::floor(fl);  // (of the soil, from both cells it runs between)
  const int j0 = std::min(int(fl), nl_ - 1), j1 = std::min(j0 + 1, nl_ - 1);
  f_[2][size_t(i) * nl_ + j0] *= 1.f - 0.03f * passes * (1.f - v);
  f_[2][size_t(i) * nl_ + j1] *= 1.f - 0.03f * passes * v;
  // crumbs, thrown 1.5 to 3 m to either side
  throw_ = (throw_ + 1) % 8;
  const int to = j + (throw_ < 4 ? 3 + throw_ : -(throw_ - 1));
  if (to >= 0 && to < nl_) {
    float& c = f_[1][size_t(i) * nl_ + to];
    c += (1.f - c) * passes * w / kRubberPasses;
  }
  changed_ = true;
}

void TrackRubber::drop(float s, float lat, float speed, float dirt, float dt) {
  if (!on_ || dirt <= 0.f || std::fabs(lat) > half_) return;
  const int i = int(std::fmod(std::fmod(s, length_) + length_, length_) / kCell) % ns_;
  const float fl = (lat + half_) / kBand, v = fl - std::floor(fl), lay = std::min(speed * dt / kCell, 1.f) * kSoilLaid * std::min(dirt, 1.f);
  for (int k = 0; k < 2; ++k) {  // (shared by the two cells it runs between)
    float& c = f_[2][size_t(i) * nl_ + std::min(int(fl) + k, nl_ - 1)];
    c += (1.f - c) * lay * (k ? v : 1.f - v);
  }
  changed_ = dropped_ = true;
}

void TrackRubber::step(float dt, float rain) {
  if (!on_) return;
  since_ += dt;
  shown_ += dt;
  if (dropped_ && shown_ > 0.25f) picture();
  if (since_ < 1.f) return;
  if (rain > 0.f) {
    const float r = std::exp(-since_ / 2700.f * rain / 6.f), l = std::exp(-since_ / 600.f * rain / 6.f);
    for (float& x : f_[0]) x *= r;
    for (int k : {1, 2})
      for (float& x : f_[k]) x *= l;
    changed_ = true;
  }
  since_ = 0.f;
  if (changed_) picture();
}

float TrackRubber::at(int which, float s, float lat) const {
  if (std::fabs(lat) > half_) return 0.f;
  const float fs = std::fmod(std::fmod(s, length_) + length_, length_) / kCell, fl = (lat + half_) / kBand;
  const int i0 = int(fs) % ns_, i1 = (i0 + 1) % ns_, j0 = std::clamp(int(fl), 0, nl_ - 1), j1 = std::min(j0 + 1, nl_ - 1);
  const float u = fs - std::floor(fs), v = std::clamp(fl - j0, 0.f, 1.f);
  auto F = [&](int i, int j) { return f_[which][size_t(i) * nl_ + j]; };
  return (F(i0, j0) * (1 - v) + F(i0, j1) * v) * (1 - u) + (F(i1, j0) * (1 - v) + F(i1, j1) * v) * u;
}

float TrackRubber::grip(float s, float lat, float wetness) const {
  if (!on_) return 1.f;
  const float w = std::clamp(wetness, 0.f, 1.f);
  return (1.f + rubber(s, lat) * (kRubberDry * (1.f - w) - kRubberWet * w)) *
         (1.f - loose(s, lat) * kGrimeMax * (1.f - kOilGrip) * (1.f + w)) *
         (1.f - soil(s, lat) * (kSoilDry * (1.f - w) + kSoilWet * w));
}

void TrackRubber::picture() {
  for (size_t c = 0; c < f_[0].size(); ++c)
    for (int k = 0; k < 3; ++k) bytes_[3 * c + k] = (unsigned char)(std::lround(255.f * std::clamp(f_[k][c], 0.f, 1.f)));
  changed_ = dropped_ = false;
  shown_ = 0.f;
  ++version_;
}

}  // namespace race
