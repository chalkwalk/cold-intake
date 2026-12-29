#include "TrackWater.h"
#include <algorithm>
#include <cmath>

namespace race {

float gallawayFilmMm(float textureMm, float pathM, float rainMmH, float crossFall) {
  if (rainMmH <= 0.f) return 0.f;
  const float T = textureMm / 25.4f, L = pathM / 0.3048f, I = rainMmH / 25.4f;
  const float d = 3.38e-3f * std::pow(T, 0.11f) * std::pow(L, 0.43f) * std::pow(I, 0.59f) * std::pow(crossFall, -0.42f) - T;
  return std::max(d, 0.f) * 25.4f;
}

TrackWater::TrackWater(const Track& t, WaterParams p) : p_(p), length_(t.length()) {
  ns_ = std::max(1, int(std::ceil(length_ / kCell)));
  kHalf = t.tarmacHalf() + Track::kKerbWidth;
  nl_ = int(2.f * kHalf / kBand) + 1;
  w_.assign(size_t(ns_) * nl_, 0.f);
}

float TrackWater::steady(int band, float rain) const {
  // drainage path: from the crown on the centre line out to this band
  const float lat = std::fabs(-kHalf + band * kBand);
  return p_.textureMm + gallawayFilmMm(p_.textureMm, std::max(lat, 0.5f), rain, p_.crossFall);
}

void TrackWater::reset(int state, float rain) {
  for (int i = 0; i < ns_; ++i)
    for (int j = 0; j < nl_; ++j)
      w_[size_t(i) * nl_ + j] = state == 0 ? 0.f : state == 1 ? steady(j, rain) : p_.textureMm;
  updateMean();
}

void TrackWater::step(float dt, float rain) {
  if (rain <= 0.f && mean_ <= 0.f) return;  // dry, and staying so
  const float in = rain / 3600.f * dt, ev = p_.evapMmH / 3600.f * dt;
  for (int j = 0; j < nl_; ++j) {
    const float eq = rain > 0.f ? steady(j, rain) : p_.textureMm;
    for (int i = 0; i < ns_; ++i) {
      float& w = w_[size_t(i) * nl_ + j];
      if (rain > 0.f && w < eq) w = std::min(w + in, eq);
      if (w > eq) w = eq + (w - eq) * std::exp(-dt / p_.runoffS);
      if (rain <= 0.f) w = std::max(0.f, w - ev);
    }
  }
  updateMean();
}

void TrackWater::tyre(float s, float lat, float speed, float dt) {
  if (std::fabs(lat) > kHalf || speed <= 0.5f) return;
  const int i = int(std::fmod(std::fmod(s, length_) + length_, length_) / kCell) % ns_;
  const int j = std::clamp(int(std::lround((lat + kHalf) / kBand)), 0, nl_ - 1);
  // passes over this cell in dt: the share of its length rolled over
  const float passes = std::min(speed * dt / kCell, 1.f);
  float& w = w_[size_t(i) * nl_ + j];
  const float T = p_.textureMm;
  if (w > T) w = T + (w - T) * (1.f - passes);  // the film squeezed out
  w *= 1.f - p_.tyreShare * passes * std::min(w / T, 1.f);
}

float TrackWater::depth(float s, float lat) const {
  if (std::fabs(lat) > kHalf) return 0.f;
  const float fs = std::fmod(std::fmod(s, length_) + length_, length_) / kCell, fl = (lat + kHalf) / kBand;
  const int i0 = int(fs) % ns_, i1 = (i0 + 1) % ns_;
  const int j0 = std::clamp(int(fl), 0, nl_ - 1), j1 = std::min(j0 + 1, nl_ - 1);
  const float u = fs - std::floor(fs), v = std::clamp(fl - j0, 0.f, 1.f);
  auto W = [&](int i, int j) { return w_[size_t(i) * nl_ + j]; };
  return (W(i0, j0) * (1 - v) + W(i0, j1) * v) * (1 - u) + (W(i1, j0) * (1 - v) + W(i1, j1) * v) * u;
}

void TrackWater::updateMean() {
  double sum = 0;
  for (float w : w_) sum += w;
  mean_ = float(sum / std::max<size_t>(w_.size(), 1));
}

}  // namespace race
