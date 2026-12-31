#include "DialScale.h"
#include <algorithm>
#include <cmath>

namespace race {

DialScale rpmScale(float redline) {
  const float k = std::max(redline, 1000.f) / 1000.f;
  const float step = k > 12.f ? 2.f : 1.f;
  // (at least 400 rpm of red past the redline)
  return {0.f, std::ceil((k + 0.4f) / step) * step, step, 0.5f * step};
}

DialScale speedScaleMph(float topMs) {
  const float mph = std::max(topMs, 10.f) * 2.23694f;
  // (5% in hand for a hill or a tow; at most ten labels, so that they can be read)
  const float step = 1.05f * mph > 200.f ? 40.f : 20.f;
  return {0.f, std::ceil(1.05f * mph / step) * step, step, 0.5f * step};
}

DialScale speedScaleKmh(float topMs) {
  const float top = 1.05f * std::max(topMs, 10.f) * kKmhPerMs, step = top > 320.f ? 50.f : top > 200.f ? 40.f : 20.f;
  return {0.f, std::ceil(top / step) * step, step, 0.5f * step};
}

DialScale powerScaleKw(float peakW) {
  const float kw = std::max(peakW, 1e4f) / 1000.f;
  const float step = kw > 300.f ? 100.f : kw > 120.f ? 50.f : 20.f;
  const float hi = std::ceil(1.1f * kw / step) * step;  // (the battery gives more than the motors do)
  return {-std::max(step, std::ceil(0.3f * hi / step) * step), hi, step, 0.5f * step};
}

}  // namespace race
