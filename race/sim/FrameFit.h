#pragma once
// The picture's size following the frame rate, on a telephone (DESIGN 16.55): drawn smaller while frames are late, and larger again when
// they are not. Where a smaller picture gains nothing it is the processor that is late, and the picture gets its size back.
// The figures are priors. No GL here.
#include <algorithm>
#include <array>

namespace race {

class FrameFit {
 public:
  static constexpr std::array<float, 5> kShares{1.f, 0.85f, 0.7f, 0.6f, 0.5f};  // of the quality's own size, each way
  static constexpr int kWindow = 60;      // frames judged together, by their median
  static constexpr float kLate = 1.f / 36.f, kEarly = 1.f / 56.f, kGain = 0.05f;

  float share() const { return kShares[size_t(at_)]; }
  void start() { *this = FrameFit{}; }  // another circuit or quality: judged afresh

  // each frame, with the time since the one before; true when the share has changed
  bool frame(float dt) {
    if (dt <= 0.f || dt > 0.3f) return false;  // (the page was away)
    if (skip_ > 0) { --skip_; return false; }  // (the frames after a change, making the new pictures)
    t_[size_t(n_++)] = dt;
    if (n_ < kWindow) return false;
    n_ = 0;
    std::nth_element(t_.begin(), t_.begin() + kWindow / 2, t_.end());
    const float now = t_[kWindow / 2], before = before_;
    before_ = 0.f;
    if (before > 0.f && now > (1.f - kGain) * before) {  // smaller, and no faster
      least_ = at_ - 1;
      return go(at_ - 1);
    }
    if (now > kLate && at_ < least_) {
      if (rose_) most_ = at_ + 1;  // (it was made larger and could not hold it)
      rose_ = false;
      before_ = now;
      good_ = 0;
      return go(at_ + 1);
    }
    rose_ = false;
    good_ = now < kEarly ? good_ + 1 : 0;
    if (good_ >= 5 && at_ > most_) {
      good_ = 0;
      rose_ = true;
      return go(at_ - 1);
    }
    return false;
  }

 private:
  bool go(int to) { at_ = to; skip_ = 10; return true; }
  std::array<float, kWindow> t_{};
  int n_ = 0, at_ = 0, skip_ = 30, good_ = 0;
  int least_ = int(kShares.size()) - 1, most_ = 0;  // how far down helps, and how far up holds
  float before_ = 0.f;  // the median before the last step down
  bool rose_ = false;
};

}  // namespace race
