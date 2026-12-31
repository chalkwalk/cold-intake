#include "NumberPlate.h"
#include <algorithm>
#include <cmath>

namespace race {
namespace {
struct Stroke { float a, b, c, d; };  // from (a, b) to (c, d) on a grid 2 wide and 4 high, 14.2 mm a step
const std::vector<Stroke>& strokes(char ch) {
  static const std::vector<Stroke> none, all[] = {
      {{0, 0, 1, 4}, {1, 4, 2, 0}, {0.4f, 1.3f, 1.6f, 1.3f}},    // A
      {{0, 0, 0, 4}, {0, 4, 2, 4}, {0, 2, 1.6f, 2}, {0, 0, 2, 0}},  // E
      {{0, 0, 0, 4}, {0, 4, 2, 4}, {0, 2, 1.6f, 2}},              // F
      {{0, 0, 0, 4}, {2, 0, 2, 4}, {0, 2, 2, 2}},                 // H
      {{0, 0, 0, 4}, {0, 1.7f, 2, 4}, {0.7f, 2.4f, 2, 0}},        // K
      {{0, 0, 0, 4}, {0, 0, 2, 0}},                               // L
      {{0, 0, 0, 4}, {0, 4, 1, 1.8f}, {1, 1.8f, 2, 4}, {2, 4, 2, 0}},  // M
      {{0, 0, 0, 4}, {0, 4, 2, 0}, {2, 0, 2, 4}},                 // N
      {{1, 0, 1, 4}, {0, 4, 2, 4}},                               // T
      {{0, 4, 1, 0}, {1, 0, 2, 4}},                               // V
      {{0, 0, 2, 4}, {0, 4, 2, 0}},                               // X
      {{0, 4, 1, 2}, {2, 4, 1, 2}, {1, 2, 1, 0}},                 // Y
      {{0, 4, 2, 4}, {2, 4, 0, 0}, {0, 0, 2, 0}},                 // Z
      {{1, 0, 1, 4}, {1, 4, 0.3f, 3.2f}},                         // 1
      {{1.5f, 0, 1.5f, 4}, {1.5f, 4, 0, 1.3f}, {0, 1.3f, 2, 1.3f}},  // 4
      {{0, 4, 2, 4}, {2, 4, 0.7f, 0}}};                           // 7
  static const std::string names = "AEFHKLMNTVXYZ147";
  const size_t i = names.find(ch);
  return i == std::string::npos ? none : all[i];
}
}  // namespace

PlateText plateText(const CarPart& p) {
  PlateText t;
  for (float facing : {1.f, -1.f}) {
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i + 12 <= p.verts.size(); i += 12) {
      const float* v = &p.verts[i];
      if (v[0] * facing < 0.f) continue;
      if (t.corner.empty()) t.corner.assign(v, v + 12);
      for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], v[k]); hi[k] = std::max(hi[k], v[k]); }
    }
    if (hi[0] < lo[0]) continue;
    const float across = 0.5f * (lo[1] + hi[1]);
    // (a narrow first or last character leaves the middle a few millimetres off; one plate stands beside a spare wheel)
    t.at.push_back({{facing > 0.f ? hi[0] : lo[0], std::fabs(across) < 0.1f ? 0.f : across, 0.5f * (lo[2] + hi[2])}, facing});
  }
  return t;
}

std::string registration(uint32_t key) {
  uint32_t h = key * 2654435761u + 0x9e3779b9u;
  const auto draw = [&](const std::string& from) { h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return from[h % from.size()]; };
  std::string s{draw("AEFHKLMNVY"), draw("AEFHKLMNTVXY")};
  s += draw("17") ;
  s += draw("14");
  if (s[2] == '1' && s[3] == '1') s[3] = '7';  // (11 is another age's, but no other car here is so old)
  s += ' ';
  while (s.size() < 8) {  // (no vowels, and none twice: no words)
    const char c = draw("HKLMNTVXYZ");
    if (s.find(c, 5) == std::string::npos) s += c;
  }
  return s;
}

std::vector<float> plateStrokes(const PlateText& t, const std::string& s) {
  constexpr float kStep = 0.0142f, kPitch = 0.048f, kHalf = 0.00475f;
  std::vector<float> out;
  if (t.corner.size() < 12) return out;
  for (const PlateText::At& at : t.at)
    for (size_t k = 0; k < s.size(); ++k)
      for (const Stroke& l : strokes(s[k])) {
        const float along = std::hypot(l.c - l.a, l.d - l.b), ux = (l.c - l.a) / along, uz = (l.d - l.b) / along;
        const float cx = 0.5f * (l.a + l.c) * kStep + kPitch * (float(k) - 0.5f * float(s.size() - 1)) - kStep, cz = 0.5f * (l.b + l.d) * kStep - 2.f * kStep;
        const float h = 0.5f * along * kStep + kHalf;
        const float q[4][2] = {{-h, -kHalf}, {h, -kHalf}, {h, kHalf}, {-h, kHalf}};
        for (int j : {0, 1, 2, 0, 2, 3}) {
          const float x = cx + q[j][0] * ux - q[j][1] * uz, z = cz + q[j][0] * uz + q[j][1] * ux;
          // (read from ahead of the car its left, +y, is on the right)
          const float v[6] = {at.mid.x, at.mid.y + at.facing * x, at.mid.z + z, at.facing, 0.f, 0.f};
          out.insert(out.end(), v, v + 6);
          out.insert(out.end(), t.corner.begin() + 6, t.corner.begin() + 12);
        }
      }
  return out;
}

}  // namespace race
