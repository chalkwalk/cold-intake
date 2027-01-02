#include "LapTimer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>

namespace race {

CarPose between(const CarPose& a, const CarPose& b, float f) {
  CarPose p;
  p.pos = a.pos + (b.pos - a.pos) * f;
  // nlerp, the short way round
  Quat q2 = b.rot;
  if (a.rot.w * q2.w + a.rot.x * q2.x + a.rot.y * q2.y + a.rot.z * q2.z < 0.f) q2 = {-q2.w, -q2.x, -q2.y, -q2.z};
  p.rot = Quat{a.rot.w + (q2.w - a.rot.w) * f, a.rot.x + (q2.x - a.rot.x) * f, a.rot.y + (q2.y - a.rot.y) * f,
               a.rot.z + (q2.z - a.rot.z) * f}
              .normalized();
  p.steer = a.steer + (b.steer - a.steer) * f;
  // wheel spin angles wrap at 2π: step the short way
  auto ang = [f](float u, float v) {
    float d = std::remainder(v - u, 2.f * 3.14159265f);
    return u + d * f;
  };
  p.spinF = ang(a.spinF, b.spinF);
  p.spinR = ang(a.spinR, b.spinR);
  p.wheel = a.wheel + (b.wheel - a.wheel) * f;
  p.throttle = a.throttle + (b.throttle - a.throttle) * f;
  p.brake = a.brake + (b.brake - a.brake) * f;
  p.handbrake = a.handbrake + (b.handbrake - a.handbrake) * f;
  p.gear = a.gear; p.low = a.low; p.locked = a.locked;
  return p;
}

CarPose GhostLap::at(float t) const {
  if (poses_.empty()) return {};
  if (poses_.size() == 1) return poses_[0];
  const float x = std::clamp(t * kRate, 0.f, float(poses_.size() - 1));
  const size_t i = std::min(size_t(x), poses_.size() - 2);
  return between(poses_[i], poses_[i + 1], x - float(i));
}

LapTimer::LapTimer(float trackLength, int sectors, float finish) : length_(trackLength), finish_(finish), sectors_(std::max(sectors, 1)) {
  bestSectors_.assign(size_t(sectors_), 0.f);
}

void LapTimer::startStanding() {
  held_ = {}; lateFinish_ = false;
  timing_ = true;
  standing_ = !stage();  // (a stage's records are from a standing start)
  finished_ = false;
  void_ = false;
  lapTime_ = heldFor_ = 0;
  sampleT_ = 0;
  splits_.clear();
  recording_.clear();
  recordingS_.clear();
}

void LapTimer::abandon() {
  held_ = {}; lateFinish_ = void_ = false;
  standing_ = false;
  timing_ = false;
  finished_ = false;
  lapTime_ = heldFor_ = 0;
  lastS_ = -1;
  splits_.clear();
  recording_.clear();
  recordingS_.clear();
}

void LapTimer::update(float s, float dt, const CarPose& pose, bool onTrack) {
  if (stage() && !timing_) splitAge_ += dt;
  if (lastS_ < 0.f) { lastS_ = s; lastPose_ = pose; return; }
  if (timing_) {
    lapTime_ += dt;
    splitAge_ += dt;
    // the ghost: a pose every 1/kRate s of lap time, as the car was then: between the last frame and this one
    while (sampleT_ <= lapTime_) {
      const float f = dt > 0.f ? std::clamp(1.f - (lapTime_ - sampleT_) / dt, 0.f, 1.f) : 1.f;
      const float then = s > lastS_ && s - lastS_ < 0.1f * length_ ? lastS_ + (s - lastS_) * f : s;
      recording_.add(between(lastPose_, pose, f));
      recordingS_.push_back(recordingS_.empty() ? then : std::max(then, recordingS_.back()));
      sampleT_ += 1.f / GhostLap::kRate;
    }
  }
  // which way a line was crossed since the last frame: 1 forwards, -1 back, 0 not (or in a jump, which crosses nothing)
  const float d = std::remainder(s - lastS_, length_);
  const bool near = std::fabs(d) < 0.1f * length_;
  auto passed = [&](float line) {
    const float a = std::remainder(lastS_ - line, length_);
    return std::fabs(a) > 0.5f * length_ - std::fabs(d) ? 0 : a < 0.f && a + d >= 0.f ? 1 : a >= 0.f && a + d < 0.f ? -1 : 0;
  };
  auto done = [&] { lastS_ = s; lastPose_ = pose; };
  // the sector lines inside the lap (k L/n, k = 1..n-1), each in its turn; back over one only to make good a miss
  while (timing_ && int(splits_.size()) + 1 < sectors_) {
    const int k = int(splits_.size()) + 1, way = passed(run() * float(k) / float(sectors_));
    if (way == 0 || (way < 0 && !void_)) break;
    held_ = {};  // (the lap before is past mending)
    if (!onTrack || !near) { void_ = void_ || way > 0; break; }
    void_ = false;
    splits_.push_back(lapTime_);
    lastSplit_ = k - 1;
    lastDelta_ = !standing_ && bestSplits_.size() > size_t(k - 1) ? lapTime_ - bestSplits_[size_t(k - 1)] : 0.f;
    splitAge_ = 0;
  }
  const int over = near ? passed(stage() ? finish_ : 0.f) : 0;
  if (over == 0) return done();
  if (stage()) {
    if (!timing_ || (over < 0 && !lateFinish_)) return done();
    if (!onTrack) lateFinish_ = true;
    else { finish(pose, !void_ && int(splits_.size()) == sectors_ - 1); begin(false); finished_ = true; }
    return done();
  }
  if (held_.on) {  // the last lap's finish was missed, and its clock has run on
    if (!onTrack && over < 0) return done();
    held_.time += lapTime_;
    for (const CarPose& p : recording_.poses()) held_.recording.add(p);
    held_.recordingS.resize(held_.recording.poses().size(), run());
    if (onTrack) {
      const Held h = std::exchange(held_, {});
      lapTime_ = h.time; heldFor_ += h.heldFor; splits_ = h.splits; recording_ = h.recording; recordingS_ = h.recordingS; standing_ = h.standing;
      finish(pose, true);
    }
    begin(!onTrack || over > 0);  // (back over it: the next lap begins once the car has turned round)
    return done();
  }
  if (over < 0) return done();
  // from the grid, behind the line: the first crossing begins the lap already being timed
  if (timing_ && standing_ && splits_.empty()) return done();
  if (timing_) {
    const bool whole = !void_ && int(splits_.size()) == sectors_ - 1;
    if (whole && !onTrack) held_ = {true, standing_, lapTime_, heldFor_, splits_, recordingS_, recording_};
    finish(pose, whole && onTrack);
  }
  begin(true);
  done();
}

// a lap (or none) from here
void LapTimer::begin(bool timing) {
  timing_ = timing;
  finished_ = standing_ = void_ = lateFinish_ = false;
  lapTime_ = heldFor_ = 0;
  sampleT_ = 0;
  splits_.clear();
  recording_.clear();
  recordingS_.clear();
}

// the lap being timed has come to its end: every sector line and the finish passed on the track, or it does not count
void LapTimer::finish(const CarPose& pose, bool counts) {
  lastVoid_ = !counts;
  lastSplit_ = sectors_ - 1;
  lastDelta_ = 0;
  splitAge_ = 0;
  if (!counts) return;
  lastStanding_ = standing_;
  splits_.push_back(lapTime_);
  lastLap_ = lapTime_;
  ++laps_;
  if (standing_) return;
  lastDelta_ = bestLap_ > 0.f ? lapTime_ - bestLap_ : 0.f;
  for (int k = 0; k < sectors_; ++k) {
    const float t = splits_[size_t(k)] - (k ? splits_[size_t(k - 1)] : 0.f);
    float& b = bestSectors_[size_t(k)];
    if (b <= 0.f || t < b) b = t;
  }
  recording_.add(pose);
  recordingS_.push_back(run());  // on the line: the whole lap
  recording_.day = day_;
  if (heldFor_ > kHeldLong) recording_.day.help |= LapDay::kHeld;
  if (sittingBest_ <= 0.f || lastLap_ < sittingBest_) {
    sittingBest_ = lastLap_;
    sitting_ = recording_;
  }
  if (bestLap_ <= 0.f || lastLap_ < bestLap_) {
    bestLap_ = lastLap_;
    bestSplits_ = splits_;
    ghost_ = recording_;  // the ghost is the best lap
    ghostS_ = recordingS_;
    ++bestVersion_;
  }
}

namespace {
constexpr char kMagic[8] = {'E', 'S', 'L', 'A', 'P', '0', '0', '1'};
// after the poses, what they were driven with. (A part of its own at the end: a version of the game from before it reads the rest, and does not
// take the record for a stranger's and write over it.)
constexpr char kDrivenMagic[8] = {'D', 'R', 'I', 'V', 'E', 'N', '0', '1'};
}

bool LapTimer::saveBest(const std::string& path, uint32_t track) const {
  if (bestLap_ <= 0.f) return false;
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  const uint32_t n = uint32_t(sectors_), poses = uint32_t(ghost_.poses().size());
  bool ok = std::fwrite(kMagic, 1, 8, f) == 8 && std::fwrite(&track, 4, 1, f) == 1 && std::fwrite(&n, 4, 1, f) == 1 &&
            std::fwrite(&bestLap_, 4, 1, f) == 1 && std::fwrite(bestSplits_.data(), 4, n, f) == n &&
            std::fwrite(bestSectors_.data(), 4, n, f) == n && std::fwrite(&poses, 4, 1, f) == 1;
  for (const CarPose& p : ghost_.poses()) {
    const float v[11] = {p.pos.x, p.pos.y, p.pos.z, p.rot.w, p.rot.x, p.rot.y, p.rot.z, p.steer, p.spinF, p.spinR, 0.f};
    ok = ok && std::fwrite(v, 4, 11, f) == 11;
  }
  const float day[4] = {float(ghost_.day.setup), float(ghost_.day.weather), ghost_.day.hour, float(ghost_.day.help)};
  ok = ok && std::fwrite(kDrivenMagic, 1, 8, f) == 8 && std::fwrite(day, 4, 4, f) == 4;
  for (const CarPose& p : ghost_.poses()) {
    const float v[6] = {p.wheel, p.throttle, p.brake, p.handbrake, float(p.gear), float(p.low) + 2.f * float(p.locked)};
    ok = ok && std::fwrite(v, 4, 6, f) == 6;
  }
  ok = std::fclose(f) == 0 && ok;
  // (written aside and renamed, so a crash never leaves half a record. Not std::rename: on Windows that never replaces a file)
  std::error_code ec;
  if (ok) std::filesystem::rename(tmp, path, ec);
  return ok && !ec;
}

bool LapTimer::loadBest(const std::string& path, uint32_t track) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char magic[8];
  uint32_t tr = 0, n = 0, poses = 0;
  float best = 0;
  bool ok = std::fread(magic, 1, 8, f) == 8 && std::equal(magic, magic + 8, kMagic) && std::fread(&tr, 4, 1, f) == 1 &&
            tr == track && std::fread(&n, 4, 1, f) == 1 && n == uint32_t(sectors_) && std::fread(&best, 4, 1, f) == 1 &&
            best > 0.f && std::isfinite(best);
  if (!ok) n = 0;  // (a damaged file could ask for gigabytes)
  std::vector<float> splits(n), sectors(n);
  ok = ok && std::fread(splits.data(), 4, n, f) == n && std::fread(sectors.data(), 4, n, f) == n &&
       std::fread(&poses, 4, 1, f) == 1 && poses < 200000;
  GhostLap g;
  for (uint32_t i = 0; ok && i < poses; ++i) {
    float v[11];
    ok = std::fread(v, 4, 11, f) == 11 && std::all_of(v, v + 11, [](float x) { return std::isfinite(x); });
    CarPose p;
    p.pos = {v[0], v[1], v[2]};
    p.rot = Quat{v[3], v[4], v[5], v[6]};
    p.steer = v[7]; p.spinF = v[8]; p.spinR = v[9];
    g.add(p);
  }
  float day[4];
  if (ok && std::fread(magic, 1, 8, f) == 8 && std::equal(magic, magic + 8, kDrivenMagic) && std::fread(day, 4, 4, f) == 4) {
    std::vector<float> v(size_t(poses) * 6);
    if (std::fread(v.data(), 4, v.size(), f) == v.size()) {
      GhostLap whole;
      whole.day = {int(day[0]), int(day[1]), day[2], int(day[3])};
      for (size_t i = 0; i < poses; ++i) {
        CarPose p = g.poses()[i];
        const float* q = &v[6 * i];
        p.wheel = q[0]; p.throttle = q[1]; p.brake = q[2]; p.handbrake = q[3]; p.gear = int(q[4]); p.low = int(q[5]) & 1; p.locked = int(q[5]) & 2;
        whole.add(p);
      }
      g = whole;
    }
  }
  std::fclose(f);
  if (!ok) return false;
  setBest(best, splits, g);
  bestSectors_ = sectors;
  return true;
}

void LapTimer::setBest(float time, const std::vector<float>& splits, const GhostLap& ghost) {
  bestLap_ = time;
  bestSplits_ = splits;
  ghost_ = ghost;
  ghostS_.clear();
}

void LapTimer::setGhostDistances(const std::function<float(V3)>& distanceOf) {
  ghostS_.clear();
  for (const CarPose& p : ghost_.poses()) {
    float s = distanceOf(p.pos);
    // the first poses sit just over the line; one behind it reads as nearly a lap
    if (ghostS_.empty() && s > 0.5f * length_) s = 0.f;
    ghostS_.push_back(ghostS_.empty() ? s : std::max(s, ghostS_.back()));
  }
}

bool LapTimer::hasLiveDelta() const {
  return timing_ && !standing_ && bestLap_ > 0.f && ghostS_.size() >= 2 && ghostS_.size() == ghost_.poses().size();
}

float LapTimer::liveDelta() const {
  if (!hasLiveDelta()) return 0.f;
  const float s = lastS_ > 0.5f * length_ && lapTime_ < 5.f ? 0.f : lastS_;
  const auto it = std::lower_bound(ghostS_.begin(), ghostS_.end(), s);
  if (it == ghostS_.end()) return lapTime_ - ghost_.duration();
  const size_t i = size_t(it - ghostS_.begin());
  float t = float(i) / GhostLap::kRate;
  if (i > 0 && ghostS_[i] > ghostS_[i - 1])
    t -= (ghostS_[i] - s) / (ghostS_[i] - ghostS_[i - 1]) / GhostLap::kRate;
  return lapTime_ - t;
}

}  // namespace race
