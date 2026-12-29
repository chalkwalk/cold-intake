#pragma once
// Skid marks and off-track wheel tracks: a ring buffer of quads laid at each
// tyre's contact patch while it slides (rubber, dark) or rolls over grass or
// gravel (torn-up soil). Each vertex carries (opacity, soil?, 0) in place of a
// colour; the renderer's mark material draws rubber or soil from it.
#include "vehicle/Math.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace race {

class SkidMarks {
 public:
  static constexpr int kCapacity = 40000;   // segments
  static constexpr int kFloats = 6 * 6;     // 6 vertices × (pos3, opacity, soil, 0)

  SkidMarks() : v_(size_t(kCapacity) * kFloats, 0.f) {}

  // the pens: the player's four wheels, the old marks' (OldMarks.h), then each rival's
  static constexpr int kOldPens = 4, kRivalPens = 8, kPens = 8 + 4 * 24;

  // wheel i is at p, on ground whose normal is `up`, the car's left being `side`; intensity 0..1 (opacity);
  // soil or rubber. Call every frame; segments are laid as it moves, square to the way it goes: a tyre
  // dragged sideways leaves a mark as wide as its patch is long.
  void update(int i, bool marking, V3 p, V3 side, V3 up, float width, float intensity, bool soil) {
    if (i < 0 || i >= kPens) return;
    Track& t = last_[i];
    if (!marking) { t.valid = false; return; }
    if (!t.valid) { t = {p, {}, {}, intensity, true, false}; return; }
    const V3 d = p - t.p;
    const float dist = len(d);
    if (dist < 0.3f) return;
    if (dist > 3.f) { t = {p, {}, {}, intensity, true, false}; return; }  // a jump (reset): start again
    V3 across = cross(up, d);
    const float al = len(across);
    if (al < 1e-3f) return;
    across = across * (1.f / al);
    const float square = std::min(1.f, std::fabs(dot(across, side)));
    const V3 half = across * (0.5f * (width * square + kPatch * std::sqrt(1.f - square * square)));
    const V3 at = p + V3{0, 0, 0.012f};
    // (joined to the last piece, unless it turned back on itself)
    if (!t.joined || dot(t.right - t.left, across) <= 0.f) { t.left = t.p + V3{0, 0, 0.012f} - half; t.right = t.p + V3{0, 0, 0.012f} + half; }
    const V3 a0 = t.left, a1 = t.right, b0 = at - half, b1 = at + half;
    const V3 ca0{t.intensity, soil ? 1.f : 0.f, -1.f}, ca1{t.intensity, soil ? 1.f : 0.f, 1.f};
    const V3 cb0{intensity, soil ? 1.f : 0.f, -1.f}, cb1{intensity, soil ? 1.f : 0.f, 1.f};
    float* o = &v_[size_t(head_) * kFloats];
    auto put = [&](V3 q, V3 c) { *o++ = q.x; *o++ = q.y; *o++ = q.z; *o++ = c.x; *o++ = c.y; *o++ = c.z; };
    put(a0, ca0); put(a1, ca1); put(b1, cb1);
    put(a0, ca0); put(b1, cb1); put(b0, cb0);
    dirtyLo_ = std::min(dirtyLo_, head_);
    dirtyHi_ = std::max(dirtyHi_, head_ + 1);
    head_ = (head_ + 1) % kCapacity;
    count_ = std::min(count_ + 1, kCapacity);
    t = {p, b0, b1, intensity, true, true};
  }
  void clearTracks() { for (auto& t : last_) t.valid = false; }

  const float* data() const { return v_.data(); }
  int count() const { return count_; }
  // segments changed since the last take (half-open range), then reset
  bool takeDirty(int& lo, int& hi) {
    if (dirtyHi_ <= dirtyLo_) return false;
    lo = dirtyLo_; hi = dirtyHi_;
    dirtyLo_ = kCapacity; dirtyHi_ = 0;
    return true;
  }

 private:
  static constexpr float kPatch = 0.15f;  // a contact patch's length (m)
  struct Track { V3 p, left, right; float intensity = 0; bool valid = false, joined = false; };
  std::vector<float> v_;
  Track last_[kPens];
  int head_ = 0, count_ = 0, dirtyLo_ = kCapacity, dirtyHi_ = 0;
};

}  // namespace race
