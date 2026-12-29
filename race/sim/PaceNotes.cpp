#include "PaceNotes.h"
#include "Track.h"
#include <algorithm>
#include <cmath>

namespace race {

int paceGrade(float r) {
  constexpr float bound[5] = {20.f, 35.f, 60.f, 100.f, 160.f};
  int g = 1;
  while (g < 6 && r > bound[g - 1]) ++g;
  return g;
}

std::string PaceNote::words() const {
  const std::string way = side > 0 ? "left" : "right";
  switch (kind) {
    case Crest: return "crest";
    case Jump: return "jump";
    case Finish: return "finish";
    case Obstacle: {
      static const char* const k[] = {"whoops", "axle twister", "climb", "rocks", "gullies", "side slope", "step", "sand", "mud", "ford", "bog"};
      const TrailPart& p = part;
      if (p.kind == TrailPart::Climb) return "climb " + std::to_string(int(100.f * p.grade + 0.5f)) + "%";
      if (p.kind == TrailPart::SideSlope) return p.size > 0.f ? "lean right" : "lean left";  // (its left side the higher)
      return std::string(p.kind == TrailPart::Bog || (p.kind == TrailPart::Ford && p.size > 1.15f) ? "deep " : "") + k[p.kind] + (p.easy > 0.f ? ", keep left" : p.easy < 0.f ? ", keep right" : "");
    }
    case Hairpin: return "hairpin " + way;
    default: break;
  }
  std::string w = way + " " + std::to_string(grade);
  if (isLong) w += " long";
  if (tightens) w += ", tightens";
  if (opens) w += ", opens";
  return w;
}

std::vector<PaceNote> paceNotes(const Track& t) {
  std::vector<PaceNote> out;
  if (t.isFlat()) return out;
  const float end = t.finish() > 0.f ? t.finish() : t.length();
  constexpr float kStep = 2.f, kBend = 1.f / 260.f;  // (straighter than that is not worth a word)
  const int n = int(end / kStep);
  std::vector<float> k(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const float s = float(i) * kStep;
    k[size_t(i)] = std::remainder(t.heading(std::fmod(s + 5.f, t.length())) - t.heading(std::fmod(s - 5.f + t.length(), t.length())), 6.2831853f) / 10.f;
  }
  for (int i = 0; i < n;) {
    if (std::fabs(k[size_t(i)]) < kBend) { ++i; continue; }
    const float side = k[size_t(i)] > 0.f ? 1.f : -1.f;
    int j = i, last = i;
    // on until it has run straight, or the other way, for 16 m
    for (; j < n && j - last < 8; ++j)
      if (side * k[size_t(j)] >= kBend) last = j;
      else if (side * k[size_t(j)] <= -kBend) break;
    PaceNote b;
    b.s = float(i) * kStep; b.end = float(last + 1) * kStep; b.side = int(side);
    float most = 0.f, sum[3] = {0, 0, 0};
    const int len = last + 1 - i;
    for (int m = i; m <= last; ++m) {
      b.turn += side * k[size_t(m)] * kStep;
      most = std::max(most, side * k[size_t(m)]);
      sum[std::min(3 * (m - i) / len, 2)] += side * k[size_t(m)];
    }
    b.radius = 1.f / most;
    b.grade = paceGrade(b.radius);
    if (b.turn > 0.17f) {  // (under 10 degrees is a kink)
      const float in = sum[0] * 3.f / float(len), late = sum[2] * 3.f / float(len);
      b.isLong = b.end - b.s > 90.f;
      if (b.turn > 2.3f ? b.radius < 25.f : b.turn > 2.1f && b.radius < 15.f) b.kind = PaceNote::Hairpin;
      else if (b.end - b.s > 40.f) { b.tightens = late > 1.6f * in; b.opens = in > 1.6f * late; }
      out.push_back(b);
    }
    i = std::max(j, last + 1);
  }
  if (t.trail()) {  // (at a walk its bends need no word, but its obstacles do)
    out.clear();
    for (const TrailPart& p : t.trailParts()) {
      if (p.s0 >= end) continue;
      PaceNote o; o.kind = PaceNote::Obstacle; o.s = p.s0; o.end = p.s1; o.part = p; out.push_back(o);
    }
  }
  for (const Track::Jump& j : t.jumps())
    if (j.s < end) { PaceNote c; c.kind = j.rise >= 0.85f ? PaceNote::Jump : PaceNote::Crest; c.s = j.s - j.half; c.end = j.s + j.half; out.push_back(c); }
  if (t.finish() > 0.f) { PaceNote f; f.kind = PaceNote::Finish; f.s = f.end = end; out.push_back(f); }
  std::sort(out.begin(), out.end(), [](const PaceNote& a, const PaceNote& b) { return a.s < b.s; });
  for (size_t i = 0; i + 1 < out.size(); ++i) out[i].gap = int(std::max(out[i + 1].s - out[i].end, 0.f) / 10.f + 0.5f) * 10;
  return out;
}

CoDriver::CoDriver(const Track& t) : notes_(t.kind() == TrackKind::Rally ? paceNotes(t) : std::vector<PaceNote>{}) {}

size_t CoDriver::next(float s) const {
  // done with halfway round it
  size_t i = 0;
  while (i < notes_.size() && s > 0.5f * (notes_[i].s + notes_[i].end)) ++i;
  return i;
}

std::string spokenNote(const PaceNote& n) {
  if (n.kind == PaceNote::Obstacle && n.part.kind == TrailPart::Climb) return "climb";  // (the percentage is for the eye)
  return n.words();
}

int spokenGap(int m) {
  static constexpr int k[] = {500, 400, 300, 250, 200, 150, 120, 100, 90, 80, 70, 60, 50, 40, 30};
  for (int g : k) if (m >= g) return g;
  return 0;
}

namespace {
// (an obstacle is taken at a walk, and read out from nearer by)
bool toSay(const PaceNote& n, float s, float v) { return n.kind == PaceNote::Obstacle ? n.s - s < 15.f + 5.f * v : CoDriver::due(n, s, v); }
}  // namespace

std::vector<std::string> NoteReader::read(const CoDriver& c, float s, float v, bool talking) {
  const std::vector<PaceNote>& all = c.notes();
  if (std::fabs(s - s_) > 40.f) { next_ = c.next(s); last_ = size_t(-1); }  // (put somewhere else)
  s_ = s;
  while (next_ < all.size() && all[next_].kind != PaceNote::Finish && all[next_].end < s) ++next_;  // (too late for that one)
  if (talking || next_ >= all.size() || !toSay(all[next_], s, v)) return {};
  std::vector<std::string> out;
  const PaceNote& n = all[next_];
  if (next_ > 0 && last_ == next_ - 1 && all[last_].gap == 0) out.push_back("into");
  out.push_back(spokenNote(n));
  // how far to the next, unless that is due too and there is no time for it
  const int gap = spokenGap(n.gap);
  if (gap > 0 && next_ + 1 < all.size() && !toSay(all[next_ + 1], s, v)) out.push_back(std::to_string(gap));
  last_ = next_++;
  return out;
}

}  // namespace race
