#pragma once
// What makes an engine's sound, in a line: read off its geometry (the same the sound is worked out from), never written by hand.
#include "es/CarConfig.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace race {

// degrees of crank from each firing to the next, of the cylinders of one bank (or of all: -1), round the cycle's 720
inline std::vector<int> firingGaps(const es::EngineSpec& e, int bank = -1) {
  const std::vector<float> all = es::firingAngles(e);
  std::vector<float> at;
  for (size_t i = 0; i < all.size(); ++i)
    if (bank < 0 || (i < e.bank.size() && e.bank[i] == bank)) at.push_back(all[i]);
  std::sort(at.begin(), at.end());
  std::vector<int> gaps;
  for (size_t i = 0; i < at.size(); ++i) gaps.push_back(int(std::lround(i + 1 < at.size() ? at[i + 1] - at[i] : at[0] + 720.f - at[i])));
  return gaps;
}

inline std::string engineFacts(const es::CarConfig& c) {
  const es::EngineSpec& e = c.engine;
  if (e.motor.fitted) return "No cylinders: what you hear is its gears' teeth, its motors' magnets, the tyres and the wind";
  char b[128];
  const char* kind = e.layout == es::Layout::V ? "V" : e.layout == es::Layout::Flat ? "flat-" : e.layout == es::Layout::Single ? "single" : "straight-";
  std::snprintf(b, sizeof b, "%.1f litre %s%s%s", double(es::displacement(e)) * 1000.0, kind, e.layout == es::Layout::Single ? "" : e.layout == es::Layout::V && e.cylinders == 2 ? "-twin" : std::to_string(e.cylinders).c_str(),
                c.turbo.fitted ? " with a turbo" : e.supercharger.fitted ? ", supercharged" : "");
  std::string s = b;
  const auto even = [](const std::vector<int>& g) { return g.empty() || *std::max_element(g.begin(), g.end()) - *std::min_element(g.begin(), g.end()) <= 2; };
  const auto span = [](const std::vector<int>& g) { return std::to_string(*std::min_element(g.begin(), g.end())) + " to " + std::to_string(*std::max_element(g.begin(), g.end())) + "\u00b0"; };
  const std::vector<int> all = firingGaps(e);
  if (all.empty()) return s;
  if (all.size() == 1) s += ": fires once in two turns";
  else if (even(all)) s += ": fires every " + std::to_string(all[0]) + "\u00b0 of its crank";
  else s += ": fires unevenly, " + span(all) + " apart";
  if (const std::vector<int> one = firingGaps(e, 0); e.layout != es::Layout::Inline && one.size() > 1)
    s += even(one) ? ", and evenly on each side too" : even(all) ? ", but unevenly on each side: " + span(one) + " apart" : "";
  std::snprintf(b, sizeof b, ". At %.0f rpm, %.0f times a second", double(e.redlineRpm), double(e.redlineRpm) / 120.0 * e.cylinders);
  return s + b;
}

}  // namespace race
