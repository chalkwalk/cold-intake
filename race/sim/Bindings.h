#pragma once
// Which key, or which button or axis of a gamepad, does what while driving: two keys and two of the gamepad's for each action. The keys are by their place on
// the keyboard (USB's own numbers, which SDL's scancodes are), so a French one drives as an English one does; what is printed on them is the caller's to look
// up. The fine keys (FineKeys.h) have a set of keys to themselves, since their twelve levels stand where the others' gears and views are. Escape and the
// gamepad's Start always pause, whatever is set here. No SDL in here: main.cpp asks the devices.
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>

namespace race {

enum class Action {
  Throttle, Brake, SteerLeft, SteerRight, Handbrake, Clutch, GearUp, GearDown, LookBack, Camera, Reset, Restart, Pause, Photo, Lamps,
  Traction, Stability, DiffLock, LowRange, Winch, AirLess, AirMore, Hour, Weather, Oil, Livery, Blur, Details, Mixer, Count
};
constexpr int kActions = int(Action::Count);
struct ActionName { const char *id, *name; };  // in the file; on the page
inline constexpr std::array<ActionName, kActions> kActionNames = {{
    {"throttle", "Throttle"}, {"brake", "Brake"}, {"left", "Steer left"}, {"right", "Steer right"}, {"handbrake", "Handbrake"}, {"clutch", "Clutch (held)"},
    {"gear_up", "Gear up"}, {"gear_down", "Gear down"}, {"look_back", "Look back (held)"}, {"camera", "Next view"}, {"reset", "Back on the track"},
    {"restart", "Start again"}, {"pause", "Pause"}, {"photo", "Take a photo"}, {"lamps", "Dip the headlamps"}, {"traction", "Traction control"},
    {"stability", "Stability control"}, {"diff_lock", "Lock the differentials"}, {"low_range", "Low range"}, {"winch", "Winch"},
    {"air_less", "Let tyres down"}, {"air_more", "Pump tyres up"}, {"hour", "Time of day"}, {"weather", "Weather"}, {"oil", "Oil on the road"},
    {"livery", "Race paint"}, {"blur", "Motion blur"}, {"details", "Figures"}, {"mixer", "Sound mixer"}}};

namespace key {  // USB HID usage numbers, page 7
constexpr int of(char c) { return c >= 'A' && c <= 'Z' ? 4 + c - 'A' : c == '0' ? 39 : 30 + c - '1'; }
constexpr int Enter = 40, Escape = 41, Backspace = 42, Tab = 43, Space = 44, Comma = 54, Stop = 55, Slash = 56, F1 = 58, F2 = 59, F3 = 60, Right = 79, Left = 80, Down = 81, Up = 82, LShift = 225;
constexpr int kMost = 512;
}  // namespace key

// a gamepad's buttons as SDL numbers them, and its axes: 100 and on, two for each (100 its first axis pushed one way, up or left; 101 the other, down or right)
namespace pad {
constexpr int South = 0, East = 1, West = 2, North = 3, Back = 4, Guide = 5, Start = 6, LeftStick = 7, RightStick = 8, LeftShoulder = 9, RightShoulder = 10, Up = 11, Down = 12, Left = 13, Right = 14, kButtons = 26;
constexpr int kAxis = 100, kAxes = 6;
constexpr int axis(int a, bool positive) { return kAxis + 2 * a + (positive ? 1 : 0); }
constexpr int LeftTrigger = axis(4, true), RightTrigger = axis(5, true);
constexpr bool isAxis(int code) { return code >= kAxis && code < kAxis + 2 * kAxes; }
}  // namespace pad

class Bindings {
 public:
  static constexpr int kSlots = 4;  // 0, 1: keys; 2, 3: the gamepad's
  static constexpr int kNone = -1;
  enum Set { Plain, Fine, Wasd, kSets };  // the arrows' and the mouse's keys, the fine keys', and W A S D's (with the gears on E and Q)
  using Slots = std::array<int, kSlots>;

  Bindings() { reset(); }
  void reset() {
    for (auto& s : keys_) for (auto& a : s) a = {kNone, kNone};
    for (auto& a : pad_) a = {kNone, kNone};
    using A = Action;
    using key::of;
    for (Set s : {Plain, Fine, Wasd}) {
      for (auto [a, k] : {std::pair{A::Clutch, key::LShift}, {A::Camera, of('C')}, {A::Restart, key::Enter}, {A::Pause, of('P')}, {A::Lamps, of('J')}, {A::Stability, of('Y')},
                          {A::DiffLock, of('L')}, {A::LowRange, of('V')}, {A::Winch, of('I')}, {A::AirLess, of('1')}, {A::AirMore, of('2')}, {A::Hour, of('H')}, {A::Weather, of('K')},
                          {A::Oil, of('O')}, {A::Livery, of('N')}, {A::Blur, of('X')}, {A::Details, key::F1}})
        keys_[s][size_t(a)] = {k, kNone};
    }
    auto two = [&](Set s, A a, int k, int l = kNone) { keys_[s][size_t(a)] = {k, l}; };
    two(Plain, A::Throttle, key::Up, of('W')); two(Plain, A::Brake, key::Down, of('S')); two(Plain, A::SteerLeft, key::Left); two(Plain, A::SteerRight, key::Right);
    two(Plain, A::Handbrake, key::Space); two(Plain, A::GearUp, of('A'), of('E')); two(Plain, A::GearDown, of('Z'), of('Q')); two(Plain, A::LookBack, key::Tab, of('B'));
    two(Wasd, A::Throttle, of('W')); two(Wasd, A::Brake, of('S')); two(Wasd, A::SteerLeft, of('A')); two(Wasd, A::SteerRight, of('D'));
    two(Wasd, A::Handbrake, key::Space); two(Wasd, A::GearUp, of('E')); two(Wasd, A::GearDown, of('Q')); two(Wasd, A::LookBack, key::Tab, of('B'));
    for (Set s : {Plain, Wasd}) {
      two(s, A::Reset, of('R')); two(s, A::Restart, key::Enter, of('G')); two(s, A::Photo, of('F'), key::F3); two(s, A::Traction, of('T'), of('U')); two(s, A::Mixer, of('M'));
    }
    two(Fine, A::Handbrake, key::Space, of('B')); two(Fine, A::GearUp, of('T')); two(Fine, A::GearDown, of('G')); two(Fine, A::LookBack, key::Tab);
    two(Fine, A::Reset, key::Backspace); two(Fine, A::Photo, key::F3); two(Fine, A::Traction, of('U')); two(Fine, A::Mixer, key::F2);
    auto held = [&](A a, int k, int l = kNone) { pad_[size_t(a)] = {k, l}; };
    held(A::Throttle, pad::RightTrigger); held(A::Brake, pad::LeftTrigger); held(A::SteerLeft, pad::axis(0, false)); held(A::SteerRight, pad::axis(0, true));
    held(A::Handbrake, pad::South); held(A::Clutch, pad::LeftStick); held(A::GearUp, pad::RightShoulder); held(A::GearDown, pad::LeftShoulder);
    held(A::LookBack, pad::RightStick, pad::Down); held(A::Camera, pad::North); held(A::Reset, pad::Back); held(A::Restart, pad::West);
    held(A::DiffLock, pad::Right); held(A::LowRange, pad::Left); held(A::Lamps, pad::Up);
    dead = 0.08f;
    soft = 0.f;
  }

  Slots of(Set s, Action a) const { const auto &k = keys_[s][size_t(a)], &p = pad_[size_t(a)]; return {k[0], k[1], p[0], p[1]}; }

  // Nobody has to say which of the two they drive with: a key that only the other steers or drives with says it. `now`: the set in use (Plain or Wasd)
  Set meant(Set now, int k) const {
    const auto drives = [&](Set s) { for (int a = 0; a <= int(Action::SteerRight); ++a) for (int c : keys_[s][size_t(a)]) if (c == k) return true; return false; };
    const auto other = [&](Set s) { for (int a = int(Action::SteerRight) + 1; a < kActions; ++a) for (int c : keys_[s][size_t(a)]) if (c == k) return true; return false; };
    const Set then = now == Plain ? Wasd : Plain;
    // (W and S drive with the arrows too: with a hand on them, the other fingers are over A and D)
    return drives(then) && !other(now) && (!drives(now) || now == Plain) ? then : now;
  }

  // the fine keys' own places, which nothing else may have there
  static bool fineLevel(int k) {
    for (char c : {'Q', 'W', 'E', 'R', 'A', 'S', 'D', 'F', 'M'}) if (k == key::of(c)) return true;
    return k == key::Comma || k == key::Stop || k == key::Slash;
  }
  // with the fine keys the pedals and the steering are those levels: no keys to set
  static bool settable(Set s, Action a, int slot) { return slot >= 2 || s != Fine || int(a) > int(Action::SteerRight); }
  static bool allowed(Set s, int slot, int code) {
    if (slot >= 2) return pad::isAxis(code) || (code >= 0 && code < pad::kButtons && code != pad::Start && code != pad::Guide);
    return code > 3 && code < key::kMost && code != key::Escape && !(s == Fine && fineLevel(code));
  }

  // Puts a key, or a gamepad's button or axis, in a slot (kNone: empties it). One does one thing: whatever had it loses it, and is returned (Count: nothing had)
  Action set(Set s, Action a, int slot, int code) {
    Action had = Action::Count;
    if (code != kNone)
      for (int o = 0; o < kActions; ++o)
        for (int i = slot < 2 ? 0 : 2; i < (slot < 2 ? 2 : 4); ++i)
          if (int& c = slotOf(s, Action(o), i); c == code) { c = kNone; if (o != int(a)) had = Action(o); }
    slotOf(s, a, slot) = code;
    return had;
  }

  // How far a gamepad's stick is taken to be pushed (0..1), from how far it is: nothing within `dead`, and from its edge on without a jump, softer about the
  // middle by `soft` (the share that goes with the cube of the way, as MouseSteer.h's)
  float shaped(float v) const {
    const float x = std::clamp((v - dead) / std::max(1.f - dead, 0.01f), 0.f, 1.f);
    return x * (1.f - soft + soft * x * x);
  }
  float dead = 0.08f, soft = 0.f;

  // Only what differs from the start is written, so that a new version's own keys arrive
  void save(std::ostream& f) const {
    const Bindings was;
    for (Set s : {Plain, Fine, Wasd})
      for (int a = 0; a < kActions; ++a)
        for (int i = 0; i < (s == Plain ? kSlots : 2); ++i)
          if (of(s, Action(a))[size_t(i)] != was.of(s, Action(a))[size_t(i)])
            f << (i >= 2 ? "pad " : s == Plain ? "plain " : s == Fine ? "fine " : "wasd ") << kActionNames[size_t(a)].id << ' ' << i % 2 << ' ' << of(s, Action(a))[size_t(i)] << '\n';
    if (dead != was.dead) f << "stick dead 0 " << int(std::lround(100.f * dead)) << '\n';
    if (soft != was.soft) f << "stick soft 0 " << int(std::lround(100.f * soft)) << '\n';
  }
  void load(std::istream& f) {
    reset();
    std::string kind, id;
    int i = 0, code = 0;
    while (f >> kind >> id >> i >> code) {
      if (kind == "stick") { (id == "dead" ? dead : soft) = std::clamp(float(code) / 100.f, 0.f, id == "dead" ? 0.5f : 1.f); continue; }
      const Set s = kind == "fine" ? Fine : kind == "wasd" ? Wasd : Plain;
      const int slot = i + (kind == "pad" ? 2 : 0);
      if ((kind != "plain" && kind != "fine" && kind != "wasd" && kind != "pad") || i < 0 || i > 1) continue;
      for (int a = 0; a < kActions; ++a)
        if (id == kActionNames[size_t(a)].id && settable(s, Action(a), slot) && (code == kNone || allowed(s, slot, code))) slotOf(s, Action(a), slot) = code;
    }
  }
  bool operator==(const Bindings& o) const { return keys_ == o.keys_ && pad_ == o.pad_ && dead == o.dead && soft == o.soft; }

 private:
  int& slotOf(Set s, Action a, int i) { return i < 2 ? keys_[s][size_t(a)][size_t(i)] : pad_[size_t(a)][size_t(i - 2)]; }
  std::array<std::array<std::array<int, 2>, kActions>, kSets> keys_;
  std::array<std::array<int, 2>, kActions> pad_;
};

}  // namespace race
