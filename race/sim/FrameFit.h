#pragma once
// The picture's size following the frame rate (DESIGN 16.55): drawn smaller while frames are late, and larger again when
// they are not. Where a smaller picture gains nothing it is the processor that is late, and the picture gets its size back.
// The figures are priors. No GL here.
#include <algorithm>
#include <array>

namespace race {

class FrameFit {
 public:
  static constexpr std::array<float, 5> kShares{1.f, 0.85f, 0.7f, 0.6f, 0.5f};  // of the quality's own size, each way: a telephone's
  static constexpr std::array<float, 5> kFine{1.f, 0.93f, 0.86f, 0.78f, 0.7f};   // a computer's, whose screen shows more
  static constexpr int kWindow = 60;      // frames judged together, by their median
  static constexpr float kLate = 1.f / 36.f, kEarly = 1.f / 56.f, kGain = 0.05f;

  FrameFit() = default;
  // for so many frames a second, told the graphics' own time for each: late from 0.93 of the time there is (the rest is the lettering's and the
  // display's), and with room for a larger picture under two thirds of it
  explicit FrameFit(float fps, float least = 0.7f) : shares_(kFine), late_(0.93f / fps), early_(0.67f / fps), graphics_(true) {
    while (least_ > 0 && shares_[size_t(least_)] < least - 1e-4f) --least_;
  }

  float share() const { return shares_[size_t(at_)]; }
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
    // (its own time told, the graphics need no such proof: what differs from one second to the next is the view)
    if (!graphics_ && before > 0.f && now > (1.f - kGain) * before) {  // smaller, and no faster
      least_ = at_ - 1;
      return go(at_ - 1);
    }
    if (now > late_ && at_ < least_) {
      if (rose_) most_ = at_ + 1;  // (it was made larger and could not hold it)
      rose_ = false;
      before_ = now;
      good_ = 0;
      return go(at_ + 1);
    }
    rose_ = false;
    good_ = now < early_ ? good_ + 1 : 0;
    if (good_ >= 5 && at_ > most_) {
      good_ = 0;
      rose_ = true;
      return go(at_ - 1);
    }
    return false;
  }

 private:
  bool go(int to) { at_ = to; skip_ = 10; return true; }
  std::array<float, 5> shares_ = kShares;
  float late_ = kLate, early_ = kEarly;
  bool graphics_ = false;
  std::array<float, kWindow> t_{};
  int n_ = 0, at_ = 0, skip_ = 30, good_ = 0;
  int least_ = int(kShares.size()) - 1, most_ = 0;  // how far down helps, and how far up holds
  float before_ = 0.f;  // the median before the last step down
  bool rose_ = false;
};

}  // namespace race
