#include "Where.h"
#include "Hud.h"
#include "Handwheel.h"
#include "CarStyle.h"
#include "DialScale.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include <cstring>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <tuple>
#include <vector>

namespace race {

namespace {
constexpr ImU32 kInk = IM_COL32(243, 241, 234, 255), kDim = IM_COL32(169, 173, 176, 255), kFixed = IM_COL32(138, 142, 146, 255), kRed = IM_COL32(229, 53, 43, 255),
                kAmber = IM_COL32(255, 176, 46, 255), kGreen = IM_COL32(70, 209, 122, 255), kBlue = IM_COL32(110, 180, 255, 255),
                kDark = IM_COL32(21, 23, 26, 255);
ImU32 plate(float a) { return IM_COL32(13, 15, 18, int(255.f * a)); }
constexpr float kPi = 3.14159265f;

ImDrawList* dl() { return ImGui::GetBackgroundDrawList(); }
ImVec2 onCircle(ImVec2 c, float r, float a) { return {c.x + r * std::cos(a), c.y + r * std::sin(a)}; }

// the end of the character at c (UTF-8: a degree sign is two bytes)
const char* next(const char* c) {
  do ++c; while ((*c & 0xc0) == 0x80);
  return c;
}

// digits in cells of one width, so that a running time does not jitter
float digitCell(ImFont* f, float size) {
  float w = 0.f;
  for (char d = '0'; d <= '9'; ++d) w = std::max(w, f->CalcTextSizeA(size, 1e9f, 0.f, &d, &d + 1).x);
  return w;
}
float textWidth(ImFont* f, float size, const char* s) {
  const float cell = digitCell(f, size);
  float w = 0.f;
  for (const char* c = s; *c; c = next(c)) w += *c >= '0' && *c <= '9' ? cell : f->CalcTextSizeA(size, 1e9f, 0.f, c, next(c)).x;
  return w;
}
// `at` is the text's left, middle or right (align 0, 0.5, 1) and the middle of its height
void text(ImFont* f, float size, ImVec2 at, ImU32 col, const char* s, float align = 0.f, bool shade = false) {
  const float cell = digitCell(f, size);
  float x = at.x - align * textWidth(f, size, s);
  const float y = at.y - 0.5f * size;
  for (const char* c = s; *c; c = next(c)) {
    const char* e = next(c);
    const float w = f->CalcTextSizeA(size, 1e9f, 0.f, c, e).x;
    const bool digit = *c >= '0' && *c <= '9';
    const float cx = digit ? x + 0.5f * (cell - w) : x;
    if (shade) dl()->AddText(f, size, {cx + 0.05f * size, y + 0.05f * size}, IM_COL32(0, 0, 0, 150), c, e);
    dl()->AddText(f, size, {cx, y}, col, c, e);
    x += digit ? cell : w;
  }
}

// a disc shaded from its middle to its rim
void disc(ImVec2 c, float r, ImU32 middle, ImU32 rim) {
  constexpr int n = 72;
  ImDrawList* d = dl();
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  d->PrimReserve(n * 3, n + 1);
  const ImDrawIdx first = ImDrawIdx(d->_VtxCurrentIdx);
  d->PrimWriteVtx({c.x, c.y - 0.3f * r}, uv, middle);
  for (int i = 0; i < n; ++i) d->PrimWriteVtx(onCircle(c, r, 2.f * kPi * float(i) / float(n)), uv, rim);
  for (int i = 0; i < n; ++i) {
    d->PrimWriteIdx(first);
    d->PrimWriteIdx(ImDrawIdx(first + 1 + i));
    d->PrimWriteIdx(ImDrawIdx(first + 1 + (i + 1) % n));
  }
}

struct Dial {
  ImVec2 c;
  float r, k;
  DialScale s;
  float angle(float v) const {
    return (135.f + 270.f * (std::clamp(v, s.lo, s.hi) - s.lo) / (s.hi - s.lo)) * kPi / 180.f;
  }
};

// the face, its marks and figures; red from `red` up, amber from `amber` to it, green below zero
void dialFace(const Dial& d, ImFont* f, float amber, float red) {
  const float k = d.k;
  // the bezel: lit from above
  for (int i = 0; i < 96; ++i) {
    const float a0 = 2.f * kPi * float(i) / 96.f, a1 = 2.f * kPi * float(i + 1) / 96.f + 0.01f;
    const float up = 0.5f - 0.5f * std::sin(0.5f * (a0 + a1));
    const int g = int(30.f + 180.f * up * up);
    dl()->PathArcTo(d.c, d.r - 2.f * k, a0, a1, 2);
    dl()->PathStroke(IM_COL32(g, g + 2, g + 4, 255), 0, 4.f * k);
  }
  disc(d.c, d.r - 3.5f * k, IM_COL32(38, 41, 46, 238), IM_COL32(10, 11, 13, 238));
  auto band = [&](float from, float to, ImU32 col) {
    if (to <= from) return;
    dl()->PathArcTo(d.c, d.r - 11.f * k, d.angle(from), d.angle(to), 32);
    dl()->PathStroke(col, 0, 6.f * k);
  };
  if (d.s.lo < 0.f) band(d.s.lo, 0.f, kGreen);
  if (red < d.s.hi) { band(amber, red, IM_COL32(190, 130, 35, 255)); band(red, d.s.hi, kRed); }
  const int n = int(std::lround((d.s.hi - d.s.lo) / d.s.minor)), every = int(std::lround(d.s.step / d.s.minor));
  for (int i = 0; i <= n; ++i) {
    const float v = d.s.lo + d.s.minor * float(i), a = d.angle(v);
    const bool major = i % every == 0;
    const ImU32 col = v >= red - 1e-3f ? kRed : kInk;
    dl()->AddLine(onCircle(d.c, d.r - 8.f * k, a), onCircle(d.c, d.r - (major ? 20.f : 14.f) * k, a), col, (major ? 2.4f : 1.2f) * k);
    if (!major) continue;
    char b[16];
    std::snprintf(b, sizeof b, "%.0f", v);
    text(f, 15.f * k, onCircle(d.c, d.r - (std::fabs(v) >= 100.f ? 38.f : 33.f) * k, a), col, b, 0.5f);
  }
}
void needle(const Dial& d, float v) {
  const float a = d.angle(v), k = d.k;
  const ImVec2 tip = onCircle(d.c, d.r - 19.f * k, a), tail = onCircle(d.c, -16.f * k, a);
  const ImVec2 side{3.2f * k * -std::sin(a), 3.2f * k * std::cos(a)};
  const float s = 2.f * k;  // its shadow on the face
  dl()->AddTriangleFilled({tail.x + side.x + s, tail.y + side.y + s}, {tip.x + s, tip.y + s}, {tail.x - side.x + s, tail.y - side.y + s}, IM_COL32(0, 0, 0, 110));
  dl()->AddTriangleFilled({tail.x + side.x, tail.y + side.y}, tip, {tail.x - side.x, tail.y - side.y}, kRed);
  dl()->AddCircleFilled(d.c, 10.f * k, IM_COL32(27, 29, 32, 255), 32);
  dl()->AddCircle(d.c, 10.f * k, IM_COL32(74, 78, 84, 255), 32, 1.5f * k);
}

std::string gearText(const RaceCar& car) {
  const int g = car.gear();
  if (g < 0) return "R";
  if (g == 0) return "N";
  if (car.electric() && car.gearRatio(2) <= 0.f) return "D";
  return std::to_string(g);
}
std::string shortTime(float t) {  // (hundredths: thousandths are a blur while it runs)
  char b[32];
  t = std::max(t, 0.f);
  std::snprintf(b, sizeof b, "%d:%05.2f", int(t / 60.f), std::floor(std::fmod(t, 60.f) * 100.f) / 100.f);
  return b;
}
ImU32 paintOf(const Racer& r) {
  const V3 p = paints()[size_t(std::clamp(r.paint, 0, int(paints().size()) - 1))].colour;
  auto u8 = [](float x) { return int(std::clamp(std::pow(x, 1.f / 2.2f), 0.f, 1.f) * 255.f); };
  return IM_COL32(u8(p.x), u8(p.y), u8(p.z), 255);
}
}  // namespace

std::string fmtTime(float t) {
  if (t <= 0.f) return "--:--.---";
  char b[32];
  std::snprintf(b, sizeof b, "%d:%06.3f", int(t / 60.f), std::fmod(t, 60.f));
  return b;
}

std::string damageText(const RaceCar& car) {
  const Damage& d = car.damage();
  if (!d.any() && d.frontAero() >= 1.f && d.rearAero() >= 1.f) return {};
  std::string what;
  static const char* kCorner[4] = {"front left", "front right", "rear left", "rear right"};
  for (int i = 0; i < 4; ++i) {
    if (d.broken(i)) what += std::string(kCorner[i]) + " broken, ";
    else if (std::fabs(d.toe(i)) > 0.004f) what += std::string(kCorner[i]) + " bent, ";
    if (d.flat(i) && !d.broken(i)) what += std::string(kCorner[i]) + " tyre flat, ";
  }
  const bool wings = car.spec().openWheels, ev = car.electric();
  if (d.frontAero() < 0.25f) what += wings ? "front wing gone, " : "splitter gone, ";
  else if (d.frontAero() < 0.95f) what += wings ? "front wing damaged, " : "splitter damaged, ";
  if (d.rearAero() < 0.25f) what += wings ? "rear wing gone, " : "spoiler gone, ";
  else if (d.rearAero() < 0.95f) what += wings ? "rear wing damaged, " : "spoiler damaged, ";
  if (ev) {
    if (d.pack() < 1.f) what += "battery damaged, ";
    if (d.coolantLost()) what += car.driveUnits().limit() < 1.f ? "motors overheating, " : "coolant lost, ";
    if (d.cutOff()) what += "high-voltage cut-off (Enter: start again, repaired), ";
    else if (d.power() <= 0.f) what += "both motors out (Enter: start again, repaired), ";
    else if (!d.axleDrives(0)) what += "front motor out, ";
    else if (!d.axleDrives(1)) what += "rear motor out, ";
  } else if (d.rods() == 2) what += "engine broken by water (Enter: start again, repaired), ";
  else if (d.power() <= 0.f) what += "engine stopped (Enter: start again, repaired), ";
  else if (d.rods() == 1) what += "connecting rods bent by water, ";
  else if (d.power() < 1.f) what += "engine overheating, ";
  if (what.empty()) what = "dented, ";
  what.resize(what.size() - 2);
  what[0] = char(std::toupper(what[0]));
  return what;
}

void Hud::fit() {
  const ImGuiIO& io = ImGui::GetIO();
  // (the first frame has no size yet)
  const float w = io.DisplaySize.x > 0.f ? io.DisplaySize.x : 1600.f, h = io.DisplaySize.y > 0.f ? io.DisplaySize.y : 900.f;
  k_ = std::clamp(std::min(w / 1600.f, h / 900.f), 0.6f, 4.f);
  const float px = k_ * std::max(io.DisplayFramebufferScale.y, 1.f);
  if (made_ > 0.f && std::fabs(px / made_ - 1.f) < 0.03f) return;
  const bool again = made_ > 0.f;
  made_ = px;
  ImFontAtlas* a = io.Fonts;
  a->Clear();
  a->AddFontDefault();  // (the menu's and the mixer's)
  const std::string dir = assetDir() + "/fonts/InterDisplay-";
  auto load = [&](const char* face, float size) {
    const std::string path = dir + face + ".otf";
    ImFont* f = nullptr;
    if (FILE* there = std::fopen(path.c_str(), "rb")) { std::fclose(there); f = a->AddFontFromFileTTF(path.c_str(), std::round(size * px)); }
    return f ? f : a->Fonts[0];
  };
  small_ = load("SemiBold", 15.f);
  mid_ = load("Bold", 24.f);
  big_ = load("Bold", 38.f);
  huge_ = load("Bold", 58.f);
  a->Build();
  if (again) ImGui_ImplOpenGL3_DestroyFontsTexture();
  if (again) ImGui_ImplOpenGL3_CreateFontsTexture();
}

void Hud::dials(const Game& g, const es::Meters& m) {
  const RaceCar& car = g.car();
  const float k = k_, W = ImGui::GetIO().DisplaySize.x, r = 100.f * k;
  const float down = W < 1170.f * k ? 104.f * k : 0.f;  // (a telephone held upright: under the lap timer, which reaches as far)
  Dial speed{{W - 116.f * k, 114.f * k + down}, r, k, speedScale(car.topSpeedMs(), kmh_)};
  Dial left{{W - 312.f * k, 114.f * k + down}, r, k, {}};
  char b[32];
  auto lower = [&](const Dial& d, const char* figure, const char* what, float size = 38.f) {
    text(size > 30.f ? big_ : mid_, size * k, {d.c.x, d.c.y + 47.f * k}, kInk, figure, 0.5f);
    text(small_, 12.f * k, {d.c.x, d.c.y + 74.f * k}, kDim, what, 0.5f);
  };
  if (car.electric()) {
    left.s = powerScaleKw(car.peakPowerW());
    dialFace(left, small_, 1e9f, 1e9f);
    text(small_, 12.f * k, {left.c.x, left.c.y - 30.f * k}, kDim, "kW", 0.5f);
    std::snprintf(b, sizeof b, "%.0f%%", 100.f * car.battery().soc());
    lower(left, b, "BATTERY", 24.f);
    needle(left, car.battery().powerW() / 1000.f);
  } else {
    left.s = rpmScale(car.redlineRpm());
    const float red = car.redlineRpm() / 1000.f;
    dialFace(left, small_, std::min(car.peakPowerRpm() / 1000.f, red - 0.2f), red);
    text(small_, 12.f * k, {left.c.x, left.c.y - 30.f * k}, kDim, "RPM x 1000", 0.5f);
    lower(left, gearText(car).c_str(), "GEAR");
    needle(left, std::max(car.engineRpm(), 0.f) / 1000.f);
  }
  dialFace(speed, small_, 1e9f, 1e9f);
  const float reads = speedRead(std::fabs(car.speedMs()), kmh_);
  std::snprintf(b, sizeof b, "%.0f", reads);
  lower(speed, b, kmh_ ? "KM/H" : "MPH");
  needle(speed, reads);
  lights(g, m, W - 18.f * k, 226.f * k + down);
}

// from the driver's seat the car's own dials do the work: only what they have no figures for
void Hud::cockpit(const Game& g) {
  const float k = k_, W = ImGui::GetIO().DisplaySize.x;
  const ImVec2 q[4] = {{W - 200.f * k, 0.f}, {W - 20.f * k, 0.f}, {W - 34.f * k, 58.f * k}, {W - 186.f * k, 58.f * k}};
  dl()->AddConvexPolyFilled(q, 4, plate(0.78f));
  char b[32];
  std::snprintf(b, sizeof b, "%.0f", speedRead(std::fabs(g.car().speedMs()), kmh_));
  text(big_, 38.f * k, {W - 154.f * k, 29.f * k}, kInk, gearText(g.car()).c_str(), 0.5f);
  text(mid_, 28.f * k, {W - 76.f * k, 29.f * k}, kInk, b, 1.f);
  text(small_, 12.f * k, {W - 70.f * k, 34.f * k}, kDim, kmh_ ? "KM/H" : "MPH");
}

// the warning lights, from the right: dim while a system stands by, lit while it works
void Hud::lights(const Game& g, const es::Meters& m, float right, float y) {
  const RaceCar& car = g.car();
  const float k = k_, h = 19.f * k;
  float x = right;
  auto lamp = [&](const std::string& s, ImU32 lit) {
    const float w = textWidth(small_, 11.5f * k, s.c_str()) + 14.f * k;
    dl()->AddRectFilled({x - w, y}, {x, y + h}, lit ? lit : plate(0.68f), 4.f * k);
    text(small_, 11.5f * k, {x - 0.5f * w, y + 0.5f * h}, lit ? kDark : IM_COL32(141, 146, 152, 255), s.c_str(), 0.5f);
    x -= w + 5.f * k;
  };
  if (m.state.turboRpm > 0.f) {  // the boost, a bar under its figure: full at 1.5 bar
    char b[24];
    const float bar = m.state.boostPa / 1e5f, w = 74.f * k;
    std::snprintf(b, sizeof b, "%+.1f bar", bar);
    dl()->AddRectFilled({x - w, y}, {x, y + h}, plate(0.68f), 4.f * k);
    dl()->AddRectFilled({x - w + 5.f * k, y + h - 4.f * k}, {x - w + 5.f * k + (w - 10.f * k) * std::clamp(bar / 1.5f, 0.f, 1.f), y + h - 1.5f * k}, kAmber);
    text(small_, 11.5f * k, {x - 0.5f * w, y + 0.5f * h - 1.f * k}, kInk, b, 0.5f);
    x -= w + 5.f * k;
  }
  if (car.electric()) {
    lamp(gearText(car), 0);
    lamp(g.regen() >= kOnePedal ? "ONE PEDAL" : g.regen() == 0 ? "COAST" : "REGEN " + std::to_string(g.regen()), 0);
  }
  if (car.spec().lowRange > 0.f && g.track().trail()) {
    char b[24];
    std::snprintf(b, sizeof b, "%.1f bar", car.coldBar());
    lamp(b, 0);
    if (car.hooked()) { std::snprintf(b, sizeof b, "WINCH %.0f kN", car.ropePull() / 1000.f); lamp(b, kAmber); }
  }
  if (car.spec().lowRange > 0.f) lamp(car.lowRange() ? "4LO" : "4HI", car.lowRange() ? kAmber : 0);
  if (car.spec().diffLockable) lamp("DIFF", g.diffLock() ? kAmber : 0);
  if (car.spec().absFitted) lamp("ABS", car.absActive() ? kAmber : 0);
  if (car.spec().esc) lamp(g.stability() ? "ESC" : "ESC OFF", !g.stability() || car.stabilityActive() ? kAmber : 0);
  lamp(g.traction() ? "TC" : "TC OFF", !g.traction() || car.tractionCutting() ? kAmber : 0);
  if (mainBeam_) lamp("BEAM", kBlue);
  if (g.cold() ? g.snowing() > 0.f : g.weather() != 0) lamp(g.cold() ? "SNOW" : g.raining() ? "RAIN" : "WET", kBlue);
}

void Hud::disc(ImVec2 c, float r, Medal m) {
  const ImU32 col = m == Medal::Gold ? IM_COL32(236, 190, 70, 255) : m == Medal::Silver ? IM_COL32(196, 202, 210, 255) : IM_COL32(190, 118, 66, 255);
  dl()->AddCircleFilled(c, r, col, 20);
  dl()->AddCircle(c, r, IM_COL32(13, 15, 18, 200), 20, 0.25f * r);
}

void Hud::timer(const Game& g) {
  const LapTimer& lt = g.lap();
  const float k = k_, W = ImGui::GetIO().DisplaySize.x, cx = 0.5f * W, w = 336.f * k, x0 = cx - 0.5f * w;
  const ImVec2 q[4] = {{x0, 0.f}, {x0 + w, 0.f}, {x0 + w - 14.f * k, 74.f * k}, {x0 + 14.f * k, 74.f * k}};
  dl()->AddConvexPolyFilled(q, 4, plate(0.78f));
  const bool stage = g.track().kind() == TrackKind::Rally, race = g.racing(), done = race && g.playerFinish() >= 0.f;
  char b[48];
  std::string label;
  if (done) label = "FINISHED";
  else if (race && g.field().timed()) label = g.field().playersTime().crossed < 0.f ? "WAITING TO START" : "AGAINST THE CLOCK";
  else if (race) { std::snprintf(b, sizeof b, "LAP %d / %d", g.playerLap(), g.raceLaps()); label = b; }
  else if (g.start().holding()) label = stage ? "AT THE START" : "ON THE GRID";
  else if (stage) label = lt.finished() ? "STAGE FINISHED" : "STAGE";
  else if (!g.timing()) label = "OUT LAP";
  else { std::snprintf(b, sizeof b, "LAP %d", g.laps() + 1); label = b; }
  text(small_, 13.f * k, {x0 + 28.f * k, 17.f * k}, kDim, label.c_str());
  // the next time to beat, until there is none left: then one's own best
  const Medal next = g.toBeat().next(g.bestLap());
  const bool friends = g.friendsTime() > 0.f && (g.bestLap() <= 0.f || g.bestLap() > g.friendsTime());  // (theirs before any medal)
  const std::string beat = friends ? "THEIR TIME " + shortTime(g.friendsTime() + 0.001f) : next != Medal::None ? "TO BEAT " + shortTime(g.toBeat().of(next)) : "BEST " + (g.bestLap() > 0.f ? shortTime(g.bestLap()) : std::string("-:--.--"));
  text(small_, 13.f * k, {x0 + w - 28.f * k, 17.f * k}, kDim, beat.c_str(), 1.f);
  if (next != Medal::None && !friends) disc({x0 + w - 38.f * k - textWidth(small_, 13.f * k, beat.c_str()), 17.f * k}, 5.f * k, next);
  const float crossed = g.field().playersTime().crossed;  // (a race against the clock: from the line)
  const bool timed = race && g.field().timed();
  const float t = done ? g.playerFinish() : timed ? (crossed < 0.f ? 0.f : g.raceClock() - crossed) : lt.finished() ? lt.lastLap() : g.timing() ? g.lapTime() : 0.f;
  text(big_, 38.f * k, {x0 + 26.f * k, 48.f * k}, g.timing() || done ? kInk : kDim, shortTime(t).c_str());
  const ImVec2 end{x0 + w - 28.f * k, 49.f * k};
  if (done) {}
  else if (g.timing() && lt.lapVoid()) text(mid_, 20.f * k, end, kRed, "MISSED", 1.f);
  else if (timed) {}
  else if (lt.standing()) text(small_, 13.f * k, end, kDim, "STANDING", 1.f);
  else if (lt.hasLiveDelta()) {
    std::snprintf(b, sizeof b, "%+.2f", lt.liveDelta());
    text(mid_, 24.f * k, end, lt.liveDelta() <= 0.f ? kGreen : kRed, b, 1.f);
  }
  // the sectors: a bar along the top of each fills as it is driven, then its colour says how it went
  // against the best lap
  const int n = lt.sectors();
  const float gap = 4.f * k, sw = (w - 28.f * k - gap * float(n - 1)) / float(n), y = 77.f * k;
  const V3 p = g.car().pos();
  const float along = g.track().query(p.x, p.y).s / lt.run() * float(n);
  const auto &sp = lt.splits(), &best = lt.bestSplits();
  for (int i = 0; i < n; ++i) {
    const float x = x0 + 14.f * k + float(i) * (sw + gap);
    dl()->AddRectFilled({x, y}, {x + sw, y + 21.f * k}, plate(0.66f));
    std::snprintf(b, sizeof b, "S%d", i + 1);
    text(small_, 12.f * k, {x + 8.f * k, y + 12.f * k}, kDim, b);
    if (!g.timing()) continue;
    if (size_t(i) < sp.size()) {
      const float sec = sp[size_t(i)] - (i ? sp[size_t(i - 1)] : 0.f);
      ImU32 col = kInk;
      if (size_t(i) < best.size()) col = sec <= best[size_t(i)] - (i ? best[size_t(i - 1)] : 0.f) ? kGreen : kRed;
      dl()->AddRectFilled({x, y}, {x + sw, y + 3.f * k}, col);
      std::snprintf(b, sizeof b, "%.2f", sec);
      text(small_, 13.f * k, {x + sw - 8.f * k, y + 12.f * k}, kInk, b, 1.f);
    } else if (size_t(i) == sp.size()) {
      dl()->AddRectFilled({x, y}, {x + sw * std::clamp(along - float(i), 0.f, 1.f), y + 3.f * k}, kAmber);
    }
  }
}

void Hud::order(const Game& g) {
  const float k = k_, x = 24.f * k;
  if (!g.racing()) {
    text(mid_, 24.f * k, {x, 30.f * k}, kInk, !g.challenge().empty() ? g.challenge().c_str() : g.track().kind() == TrackKind::Rally ? "Stage" : "Time trial", 0.f, true);
    tyres(g, x, 56.f * k);
    left_ = 150.f * k;
    return;
  }
  struct Row { const Racer* r; float finish, progress, behind; };
  const Field& field = g.field();
  const bool timed = field.timed();  // (a 4x4 course: against the clock, so in order of how far each is behind the best to the same place)
  std::vector<Row> rows{{nullptr, g.playerFinish(), g.playerProgress(), field.behindBest(field.playersTime())}};
  for (const Racer& r : field.racers()) rows.push_back({&r, r.finishTime, r.progress, field.behindBest(r.against)});
  if (timed)
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
      auto key = [](const Row& r) { return r.r && r.r->retired ? 2e9f : r.behind < 0.f ? (r.r ? 1e9f : 1.1e9f) : r.behind; };  // (out: last; not yet over the line: before them)
      return key(a) < key(b);
    });
  else
  // those home by their time, then the rest by how far they have come
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    if ((a.finish >= 0.f) != (b.finish >= 0.f)) return a.finish >= 0.f;
    return a.finish >= 0.f ? a.finish < b.finish : a.progress > b.progress;
  });
  const int n = int(rows.size());
  int me = 0;
  while (rows[size_t(me)].r) ++me;
  char b[48];
  std::snprintf(b, sizeof b, "%d", me + 1);
  text(huge_, 58.f * k, {x, 36.f * k}, kInk, b, 0.f, true);
  const float after = x + textWidth(huge_, 58.f * k, b) + 6.f * k;
  std::snprintf(b, sizeof b, "of %d", n);
  text(mid_, 18.f * k, {after, 48.f * k}, kInk, b, 0.f, true);
  // up to five of them, the player in the middle where there is room; all of them once home
  const bool done = g.playerFinish() >= 0.f;
  const int show = done ? n : std::min(n, 5), from = std::clamp(me - show / 2, 0, n - show);
  const float w = (g.mixed() ? 216.f : 176.f) * k, h = 25.f * k, y0 = 74.f * k;
  const float v = std::max(g.car().speedMs(), 10.f);
  for (int i = 0; i < show; ++i) {
    const Row& row = rows[size_t(from + i)];
    const float y = y0 + float(i) * h, mid = y + 0.5f * (h - 2.f * k);
    const ImU32 col = row.r ? kInk : kAmber;
    dl()->AddRectFilled({x, y}, {x + w, y + h - 2.f * k}, plate(row.r ? 0.6f : 0.82f));
    if (row.r) dl()->AddRectFilled({x, y}, {x + 3.5f * k, y + h - 2.f * k}, paintOf(*row.r));
    std::snprintf(b, sizeof b, "%d", from + i + 1);
    text(small_, 14.f * k, {x + 11.f * k, mid}, col, b);
    text(small_, 14.f * k, {x + 28.f * k, mid}, col, row.r ? row.r->name.c_str() : "You");
    if (row.r && g.mixed()) text(small_, 12.f * k, {x + 102.f * k, mid}, kDim, fieldLevelName(int(row.r->level)));
    // the gap in seconds at the player's speed; a finisher's time
    std::string end;
    if (row.finish >= 0.f) end = shortTime(row.finish);
    else if (row.r && row.r->retired) end = "out";
    else if (timed && row.r && !done) {
      const float mine = field.behindBest(field.playersTime());
      if (row.behind < 0.f) end = "waits"; else { std::snprintf(b, sizeof b, "%+.1f", row.behind - std::max(mine, 0.f)); end = b; }
    } else if (row.r && !done) { std::snprintf(b, sizeof b, "%.1f", std::fabs(row.progress - g.playerProgress()) / v); end = b; }
    text(small_, 14.f * k, {x + w - 9.f * k, mid}, col, end.c_str(), 1.f);
  }
  left_ = y0 + float(show) * h + 8.f * k;
  if (done && g.tape()) {
    text(small_, 13.f * k, {x, left_ + 8.f * k}, kInk, touch_ ? "Pause to watch it again" : "Esc: watch it again", 0.f, true);
    left_ += 24.f * k;
  }
  tyres(g, x + w + 14.f * k, 66.f * k);
}

// the car from above, each tyre in the colour of what most wants saying about it
void Hud::tyres(const Game& g, float x, float y) {
  const RaceCar& car = g.car();
  const float k = k_;
  auto X = [&](float u) { return x + u * k; };
  auto Y = [&](float u) { return y + u * k; };
  dl()->AddRectFilled({X(13), Y(1)}, {X(43), Y(85)}, plate(0.7f), 11.f * k);
  dl()->AddRect({X(13), Y(1)}, {X(43), Y(85)}, IM_COL32(243, 241, 234, 140), 11.f * k, 0, 1.3f * k);
  const ImU32 glass = IM_COL32(243, 241, 234, 64);
  dl()->AddQuadFilled({X(17), Y(29)}, {X(39), Y(29)}, {X(37), Y(38)}, {X(19), Y(38)}, glass);
  dl()->AddQuadFilled({X(19), Y(62)}, {X(37), Y(62)}, {X(39), Y(69)}, {X(17), Y(69)}, glass);
  const TyreHeatSpec& hs = car.spec().heat;
  for (int i = 0; i < 4; ++i) {
    const WheelState& w = car.wheel(i);
    // its slip against its grip's peak
    const float n = w.grounded ? std::max(std::fabs(w.f.slipRatio) / 0.12f, std::fabs(std::tan(w.f.slipAngle)) / 0.149f) : 0.f;
    const float t = w.heat.treadC;
    ImU32 col = kGreen;
    if (car.damage().broken(i)) col = IM_COL32(90, 94, 100, 255);
    else if (car.damage().flat(i) || n > 1.3f || t > hs.highC + 25.f) col = kRed;
    else if (n > 0.8f || t > hs.highC) col = kAmber;
    else if (t < hs.lowC) col = kBlue;
    const float tx = i % 2 ? 46.f : 1.f, ty = i < 2 ? 9.f : 57.f;
    dl()->AddRectFilled({X(tx), Y(ty)}, {X(tx + 9.f), Y(ty + 20.f)}, col, 2.5f * k);
  }
}

// under the timer, for a few seconds: a sector's time; the start lights and the launch
void Hud::notices(const Game& g) {
  const float k = k_, cx = 0.5f * ImGui::GetIO().DisplaySize.x;
  const LapTimer& lt = g.lap();
  float y = (g.lap().stage() && g.timing() ? 236.f : 140.f) * k + underTimer();  // (clear of the pace notes)
  auto board = [&](const std::string& s, ImU32 col, const std::string& extra, ImU32 ecol, const char* note) {
    std::string told = note ? note : "";
    if (const size_t p = told.find("Enter"); p != std::string::npos) { told.replace(p, 5, touch_ ? "START" : restart_); note = told.c_str(); }
    const float gap = extra.empty() ? 0.f : 14.f * k;
    const float w = textWidth(mid_, 24.f * k, s.c_str()) + gap + textWidth(mid_, 24.f * k, extra.c_str());
    const float half = 0.5f * std::max(w, note ? textWidth(small_, 13.f * k, note) : 0.f) + 18.f * k, h = (note ? 58.f : 38.f) * k;
    dl()->AddRectFilled({cx - half, y}, {cx + half, y + h}, plate(0.7f), 5.f * k);
    text(mid_, 24.f * k, {cx - 0.5f * w, y + 19.f * k}, col, s.c_str());
    if (!extra.empty()) text(mid_, 24.f * k, {cx + 0.5f * w, y + 19.f * k}, ecol, extra.c_str(), 1.f);
    if (note) text(small_, 13.f * k, {cx, y + 44.f * k}, kDim, note, 0.5f);
    y += h + 8.f * k;
  };
  char b[64];
  const StartLights& sl = g.start();
  if (sl.holding()) {
    // five red lamps, lit one by one; they go out for the start
    const float r = 11.f * k, w = 2.6f * r * 4.f + 2.f * r;  // (small: the gantry's own are lit too, and the cars ahead are to be seen)
    dl()->AddRectFilled({cx - 0.5f * w - 14.f * k, y}, {cx + 0.5f * w + 14.f * k, y + 2.f * r + 14.f * k}, plate(0.85f), 8.f * k);
    for (int i = 0; i < 5; ++i)
      dl()->AddCircleFilled({cx - 0.5f * w + r + float(i) * 2.6f * r, y + 7.f * k + r}, r,
                            i < sl.lights() ? IM_COL32(235, 25, 20, 255) : IM_COL32(40, 12, 12, 255), 36);
    y += 2.f * r + 22.f * k;
  } else if (sl.phase() != StartPhase::None && sl.sinceGo() < (sl.zeroToSixty() > 0.f ? sl.zeroToSixty() + 5.f : 30.f)) {
    if (sl.reaction() >= 0.f) std::snprintf(b, sizeof b, "Reaction %.2f s", sl.reaction()); else std::snprintf(b, sizeof b, "GO");
    std::string sixty;
    if (sl.zeroToSixty() > 0.f) { char c[32]; std::snprintf(c, sizeof c, kmh_ ? "0-97 km/h %.1f s" : "0-60 mph %.1f s", sl.zeroToSixty()); sixty = c; }
    board(b, kInk, sixty, kInk, nullptr);
  }
  if (g.racing() && g.handicap() && g.raceClock() < g.playerRelease()) {
    std::snprintf(b, sizeof b, "Your start in %.1f s", g.playerRelease() - g.raceClock());
    board(b, kGreen, "", 0, g.field().timed() ? "one by one, 15 s apart: the best time wins" : "a head start for the slower cars");
  }
  if (g.car().damage().power() <= 0.f && std::fabs(g.car().speedMs()) < 2.f)
    board("The car can go no further", kRed, "", 0, "Enter: start again, repaired");
  if (g.car().damage().rods() == 2) board("The engine has drawn in water at speed", kRed, "", 0, "its rods are broken. Enter: start again, repaired");
  else if (g.car().drowned()) board("The engine has drawn in water", kRed, "", 0, g.car().spec().winchN > 0.f ? "it starts again once its intake is clear for a while; the winch still pulls (I)" : "it starts again once its intake is clear for a while");
  if (g.noReverse()) board("Brake to a stop for reverse", kInk, "", 0, nullptr);
  if (g.noTree()) board("No tree in reach", kInk, "", 0, "the winch needs one ahead, within 28 m");
  if (const float on = g.yellowFlag(); on > 0.f) {
    std::snprintf(b, sizeof b, "a car has stopped %.0f m ahead", 10.f * std::ceil(0.1f * on));
    board("YELLOW FLAG", kAmber, "", 0, b);
  }
  // a car beside the player's, which no view ahead shows
  if (const int sides = g.racing() ? g.field().beside(g.car()) : 0; sides) {
    const ImVec2 all = ImGui::GetIO().DisplaySize;
    for (int side : {1, 2}) {
      if (!(sides & side)) continue;
      const float d = side == 1 ? -1.f : 1.f, x = 0.5f * all.x + d * std::min(0.30f * all.x, 420.f * k), m = 0.56f * all.y, h = 34.f * k;
      for (int i = 0; i < 2; ++i) {
        const float x0 = x + d * 13.f * k * float(i);
        dl()->AddTriangleFilled({x0 + d * 22.f * k, m}, {x0, m - h}, {x0 + d * 9.f * k, m}, i ? kAmber : (kAmber & 0x00ffffff) | 0x90000000);
        dl()->AddTriangleFilled({x0 + d * 22.f * k, m}, {x0 + d * 9.f * k, m}, {x0, m + h}, i ? kAmber : (kAmber & 0x00ffffff) | 0x90000000);
      }
    }
  }
  if (g.blueFlag()) board("BLUE FLAG", kBlue, "", 0, "a car a lap ahead is behind you: let it by");
  if (g.car().spec().drift) {
    using End = DriftScore::End;
    const DriftScore& d = g.drift();
    const bool lost = d.last() != End::Banked;
    char e[48], note[64];
    if (d.on() && d.points() >= 20.f) {
      std::snprintf(b, sizeof b, "Drift %.0f", d.points());
      std::snprintf(e, sizeof e, d.times() > 1.f ? "%.0f\xc2\xb0  x%.1f" : "%.0f\xc2\xb0", std::fabs(d.angle()) * 180.f / kPi, d.times());
      board(b, kInk, e, kAmber, nullptr);
    } else if (!d.on() && d.last() != End::None && d.sinceEnd() < 3.f) {
      std::snprintf(b, sizeof b, lost ? "%.0f lost" : "+%.0f", d.points());
      std::snprintf(note, sizeof note, "best slide %.0f, in all %.0f", d.best(), d.total());
      board(b, lost ? kRed : kGreen, d.last() == End::Spun ? "spun" : d.last() == End::Off ? "off the road" : d.last() == End::Hit ? "hit something" : "", kRed, note);
    }
  }
  if (const DriftZones* z = g.zones(); z && z->last() >= 0 && g.sinceZone() < 2.5f) {
    const float share = z->share();
    std::snprintf(b, sizeof b, z->zones()[size_t(z->last())].clip ? "Clip %.0f %%" : "Zone %.0f %%", 100.f * share);
    char note[64];
    const bool whole = z->last() == int(z->zones().size()) - 1 && z->lastLap() >= 0.f;
    std::snprintf(note, sizeof note, whole ? "the whole lap's line: %.0f %%" : "the line so far this lap: %.0f %%", 100.f * (whole ? z->lastLap() : z->line()));
    board(b, share > 0.6f ? kGreen : share > 0.25f ? kAmber : kRed, "", 0, note);
  }
  const bool lap = lt.lastSplit() == lt.sectors() - 1, stage = lt.stage();
  if (g.timing() && (lt.lapVoid() || lt.finishMissed()))
    board(lt.finishMissed() ? "Finish line missed" : "Checkpoint missed", kRed, "", 0, "go back across it on the road, either way, and it counts");
  else if (lt.splitAge() < 4.f && lt.lastSplit() >= 0 && (lt.bestLap() > 0.f || !lap || lt.lastLapVoid())) {
    const float t = lap ? lt.lastLap() : lt.splits().empty() ? 0.f : lt.splits().back(), d = lt.lastSplitDelta();
    if (lap && lt.lastLapVoid()) board(stage ? "Stage not counted" : "Lap not counted", kRed, "", 0, "a checkpoint was missed");
    else {
      const Medal won = lap && (stage || !lt.lastLapStanding()) ? g.toBeat().earned(lt.lastLap()) : Medal::None;
      if (const float f = g.friendsTime(); lap && f > 0.f && lt.lastLap() < f + 0.005f) {
        std::snprintf(b, sizeof b, "%.2f", lt.lastLap() - f);
        board((stage ? "Stage " : "Lap ") + fmtTime(t), kInk, b, kGreen, "You beat their time.  Pause to send yours back");
        return;
      }
      std::string s = lap ? (stage ? "Stage " : "Lap ") : "S" + std::to_string(lt.lastSplit() + 1) + "  ", e;
      ImU32 ec = kRed;
      if (d != 0.f) { std::snprintf(b, sizeof b, "%+.2f", d); e = b; ec = d <= 0.f ? kGreen : kRed; }
      board(s + fmtTime(t), kInk, e, ec, lap && won != Medal::None ? (std::string(won == Medal::Gold ? "Gold" : won == Medal::Silver ? "Silver" : "Bronze") + (stage ? ".  Enter: run it again" : ".  Pause to watch it again")).c_str() : lap && stage ? "Enter: run it again" : lap && lt.lastLapStanding() ? "from a standing start (flying laps set the record)" : nullptr);
    }
  }
}

// The co-driver's calls: the one the car is coming to and the two after it, each an arrow bent as the road bends, its grade,
// what it does further round, and the metres of road between them
void Hud::paceNotes(const Game& g) {
  const std::vector<PaceNote>& all = g.coDriver().notes();
  if (all.empty() || !(g.lap().stage() || g.field().timed()) || !g.timing()) return;
  const float k = k_, cx = 0.5f * ImGui::GetIO().DisplaySize.x, y = 112.f * k + underTimer();
  const V3 p = g.car().pos();
  const float s = g.track().query(p.x, p.y).s, v = std::max(g.car().speedMs(), 0.f);
  const size_t first = g.coDriver().next(s);
  float x = cx - 170.f * k;
  for (size_t i = first; i < all.size() && i < first + 3; ++i) {
    const PaceNote& n = all[i];
    const bool now = i == first;
    if (now && !CoDriver::due(n, s, v)) {  // nothing yet: how far to it
      char b[32];
      std::snprintf(b, sizeof b, "%d", int((n.s - s) / 10.f) * 10);
      dl()->AddRectFilled({x, y + 24.f * k}, {x + 62.f * k, y + 60.f * k}, plate(0.62f), 5.f * k);
      text(mid_, 20.f * k, {x + 31.f * k, y + 42.f * k}, kDim, b, 0.5f);
      x += 68.f * k;
    }
    const float w = (now ? 118.f : 92.f) * k, h = (now ? 92.f : 74.f) * k, top = y + (92.f * k - h) * 0.5f;
    const ImU32 col = n.kind == PaceNote::Bend ? (n.grade <= 2 ? kRed : n.grade <= 4 ? kAmber : kInk) : n.kind == PaceNote::Hairpin ? kRed : kInk;
    dl()->AddRectFilled({x, top}, {x + w, top + h}, plate(now ? 0.8f : 0.62f), 6.f * k);
    const float u = h / 92.f;  // the drawing's scale
    const ImVec2 c{x + 0.36f * w, top + 0.42f * h};
    if (n.kind == PaceNote::Bend || n.kind == PaceNote::Hairpin) {
      // up the card, then round by the grade's own angle
      static const float kTurn[7] = {0.f, 115.f, 95.f, 72.f, 52.f, 34.f, 18.f};
      const float turn = (n.kind == PaceNote::Hairpin ? 180.f : kTurn[n.grade]) * kPi / 180.f, side = float(-n.side);
      const float r = (n.kind == PaceNote::Hairpin ? 11.f : 15.f) * u;
      ImVec2 q[16];
      float a = 0.f;
      ImVec2 at{c.x - side * (n.kind == PaceNote::Hairpin ? r : 0.35f * r), c.y + 24.f * u};
      q[0] = at;
      at.y -= 18.f * u;
      for (int j = 1; j < 14; ++j) {
        q[j] = at;
        const float da = turn / 12.f, step = r * da;
        at.x += side * std::sin(a + 0.5f * da) * step; at.y -= std::cos(a + 0.5f * da) * step;
        a += da;
      }
      const ImVec2 d{side * std::sin(turn), -std::cos(turn)}, o{-d.y, d.x};
      const float tail = (n.kind == PaceNote::Hairpin ? 14.f : 10.f) * u, head = 9.f * u;
      q[14] = {q[13].x + d.x * tail, q[13].y + d.y * tail};
      dl()->AddPolyline(q, 15, col, 0, 5.f * u);
      dl()->AddTriangleFilled({q[14].x + d.x * head, q[14].y + d.y * head}, {q[14].x + o.x * head * 0.8f, q[14].y + o.y * head * 0.8f}, {q[14].x - o.x * head * 0.8f, q[14].y - o.y * head * 0.8f}, col);
      if (n.kind == PaceNote::Bend) { const char g2[2] = {char('0' + n.grade), 0}; text(big_, 36.f * u, {x + 0.76f * w, c.y}, col, g2, 0.5f); }
    } else if (n.kind == PaceNote::Finish) {
      for (int a = 0; a < 6; ++a)
        for (int b = 0; b < 4; ++b)
          dl()->AddRectFilled({x + 0.5f * w + float(a - 3) * 9.f * u, c.y + float(b - 2) * 9.f * u}, {x + 0.5f * w + float(a - 2) * 9.f * u, c.y + float(b - 1) * 9.f * u}, (a + b) % 2 ? kInk : IM_COL32(20, 22, 26, 255));
    } else if (n.kind == PaceNote::Obstacle) {  // its own shape, from the side (across, for a side slope and a mud's ruts)
      const TrailPart& p = n.part;
      auto shape = [&](float t) {  // t: -1..1, + up, in shares of the card
        switch (p.kind) {
          case TrailPart::Whoops: return 0.5f * std::sin(9.4f * t);
          case TrailPart::Twister: return 0.55f * std::sin(6.3f * t);
          case TrailPart::Climb: return t < -0.7f ? -0.8f : t < 0.2f ? -0.8f + 1.6f * (t + 0.7f) / 0.9f : 0.8f - 0.8f * std::max(t - 0.4f, 0.f);
          case TrailPart::Rocks: return 0.7f * std::fabs(std::sin(8.f * t) * std::cos(3.f * t)) - 0.3f;
          case TrailPart::Gullies: return std::fabs(std::fabs(t) - 0.45f) < 0.16f ? -0.7f : 0.2f;
          case TrailPart::SideSlope: return (p.size > 0.f ? -0.7f : 0.7f) * t;
          case TrailPart::Step: return t < 0.f ? -0.5f : 0.4f;
          case TrailPart::Sand: return 0.25f * std::sin(7.f * t);
          case TrailPart::Mud: return std::fabs(std::fabs(t) - 0.45f) < 0.18f ? -0.45f : 0.1f;
          case TrailPart::Bog:
          case TrailPart::Ford: return std::fabs(t) < 0.7f ? -0.7f : 0.3f;
        }
        return 0.f;
      };
      ImVec2 q[33];
      for (int j = 0; j < 33; ++j) { const float t = float(j) / 16.f - 1.f; q[j] = {x + (0.5f + 0.38f * t) * w, c.y - 22.f * u * shape(t)}; }
      if (p.pool()) dl()->AddRectFilled({x + 0.24f * w, c.y - 1.f * u}, {x + 0.76f * w, c.y + 15.f * u}, p.kind == TrailPart::Ford ? kBlue : IM_COL32(122, 88, 54, 255));
      dl()->AddPolyline(q, 33, p.kind == TrailPart::Sand || p.kind == TrailPart::Mud ? kAmber : col, 0, 4.f * u);
    } else {  // the road over a crest, and off it for a jump
      ImVec2 q[17];
      for (int j = 0; j < 17; ++j) { const float t = float(j) / 8.f - 1.f; q[j] = {x + (0.5f + 0.36f * t) * w, c.y + 14.f * u - 26.f * u * (0.5f + 0.5f * std::cos(kPi * t))}; }
      dl()->AddPolyline(q, 17, col, 0, 4.f * u);
      if (n.kind == PaceNote::Jump) dl()->AddTriangleFilled({x + 0.5f * w, c.y - 28.f * u}, {x + 0.5f * w - 8.f * u, c.y - 17.f * u}, {x + 0.5f * w + 8.f * u, c.y - 17.f * u}, kAmber);
    }
    const std::string under = n.kind == PaceNote::Hairpin ? "hairpin" : n.kind == PaceNote::Crest ? "crest" : n.kind == PaceNote::Jump ? "jump" : n.kind == PaceNote::Finish ? "finish" : n.kind == PaceNote::Obstacle ? n.words()
                              : n.tightens ? "tightens" : n.opens ? "opens" : n.isLong ? "long" : "";
    if (!under.empty()) text(small_, 13.f * u, {x + 0.5f * w, top + h - 12.f * u}, n.tightens ? kRed : kInk, under.c_str(), 0.5f);
    x += w + 6.f * k;
    if (i + 1 < all.size() && i + 1 < first + 3) {
      char b[16];
      if (n.gap > 0) std::snprintf(b, sizeof b, "%d", n.gap); else std::snprintf(b, sizeof b, "into");
      text(small_, 14.f * k, {x + 17.f * k, y + 46.f * k}, kInk, b, 0.5f, true);
      x += 40.f * k;
    }
  }
}

// the circuit from above (north up), the field, the ghost and the car
void Hud::map(const Game& g) {
  static std::vector<ImVec2> unit;  // in shares of the map's size
  static float minX, minY, span, forLength = -1.f;
  static V3 forPoint{};
  const Track& tr = g.track();
  const V3 p0 = tr.centre(tr.length() * 0.37f);
  if (unit.empty() || forLength != tr.length() || forPoint.x != p0.x || forPoint.y != p0.y) {
    unit.clear();
    forLength = tr.length();
    forPoint = p0;
    float maxX = -1e9f, maxY = -1e9f;
    minX = minY = 1e9f;
    std::vector<V3> c;
    for (float s = 0; s < tr.length(); s += 10.f) {
      c.push_back(tr.centre(s));
      minX = std::min(minX, c.back().x); maxX = std::max(maxX, c.back().x);
      minY = std::min(minY, c.back().y); maxY = std::max(maxY, c.back().y);
    }
    span = std::max(maxX - minX, maxY - minY);
    for (const V3& p : c) unit.push_back({(p.x - minX - (maxX - minX)) / span, -(p.y - minY) / span});  // (against the right and the bottom)
    minX = maxX;
  }
  const ImGuiIO& io = ImGui::GetIO();
  const float k = k_, size = 170.f * k;
  // (with touch controls the right corner is the pedals': at the left, over the steering)
  const ImVec2 o = touch_ ? ImVec2{14.f * touch_->unit() + size, 0.6f * io.DisplaySize.y} : ImVec2{io.DisplaySize.x - 26.f * k, io.DisplaySize.y - 26.f * k};
  auto at = [&](V3 p) { return ImVec2{o.x + (p.x - minX) / span * size, o.y - (p.y - minY) / span * size}; };
  std::vector<ImVec2> pts;
  for (const ImVec2& u : unit) pts.push_back({o.x + u.x * size, o.y + u.y * size});
  const ImDrawFlags shut = tr.kind() == TrackKind::Rally ? 0 : ImDrawFlags_Closed;
  dl()->AddPolyline(pts.data(), int(pts.size()), plate(0.65f), shut, 9.f * k);
  // (a stage: as far as its finish; the road on from there grey, not left to its dark edging, which a dark dashboard hides)
  if (g.lap().stage()) dl()->AddPolyline(pts.data(), int(pts.size()), IM_COL32(128, 134, 142, 255), shut, 2.5f * k);
  const int bright = g.lap().stage() ? std::min(int(g.lap().run() / 10.f) + 1, int(pts.size())) : int(pts.size());
  dl()->AddPolyline(pts.data(), bright, kInk, shut, 3.5f * k);
  for (int i = 0; i < g.lap().sectors(); ++i) {
    const float s = g.lap().run() * float(i) / float(g.lap().sectors()), h = tr.heading(s);
    const ImVec2 c = at(tr.centre(s)), n{-std::sin(h) * 6.f * k, -std::cos(h) * 6.f * k};
    dl()->AddLine({c.x - n.x, c.y - n.y}, {c.x + n.x, c.y + n.y}, i ? kAmber : kRed, 2.f * k);
  }
  auto dot = [&](V3 p, ImU32 col) {
    dl()->AddCircleFilled(at(p), 5.f * k, col, 20);
    dl()->AddCircle(at(p), 5.f * k, IM_COL32(13, 15, 18, 255), 20, 1.4f * k);
  };
  if (g.ghostVisible()) dot(g.ghostPose().pos, IM_COL32(150, 200, 255, 220));
  for (const Racer& r : g.field().racers()) dot(r.car->pos(), paintOf(r));
  const V3 f = g.car().rot().rotate({1, 0, 0});
  const ImVec2 c = at(g.car().pos());
  const float hx = f.x * k, hy = -f.y * k;  // screen y runs down
  const ImVec2 a{c.x + hx * 10.f, c.y + hy * 10.f}, l{c.x - hx * 6.f - hy * 6.f, c.y - hy * 6.f + hx * 6.f}, rr{c.x - hx * 6.f + hy * 6.f, c.y - hy * 6.f - hx * 6.f};
  dl()->AddTriangleFilled(a, l, rr, kRed);
  dl()->AddTriangle(a, l, rr, kInk, 1.4f * k);
}

// the cars down the left, the choices along the bottom; the car itself stands in the space between
void Hud::menu(const std::string& heading, const std::vector<MenuCar>& cars, int sel, const std::vector<MenuGroup>& groups, const MenuWalk& walk, const std::string& note) {
  const float k = k_, H = ImGui::GetIO().DisplaySize.y, x = 24.f * k, w = 590.f * k, round = 4.f * k;
  taps_.clear();
  const ImU32 onAmber = IM_COL32(20, 20, 22, 255);
  auto place = [&](TouchRect r, MenuTap t) { t.at = r; taps_.push_back(t); };
  auto keyCap = [&](const char* s, float left, float mid) {
    const float cw = std::max(textWidth(small_, 11.5f * k, s) + 12.f * k, 22.f * k);
    dl()->AddRectFilled({left, mid - 9.f * k}, {left + cw, mid + 9.f * k}, IM_COL32(60, 64, 70, 255), 4.f * k);
    text(small_, 11.5f * k, {left + 0.5f * cw, mid}, kInk, s, 0.5f);
    return cw;
  };
  auto arrow = [&](float cx, float cy, float d) { dl()->AddTriangleFilled({cx + 6.f * k * d, cy}, {cx - 4.f * k * d, cy - 6.f * k}, {cx - 4.f * k * d, cy + 6.f * k}, kAmber); };
  text(big_, 38.f * k, {x, 38.f * k}, kInk, heading.c_str(), 0.f, true);
  // the sections
  float y = 72.f * k;
  const float gap = 6.f * k, tw = (w - gap * float(groups.size() - 1)) / float(groups.size()), th = 32.f * k;
  for (size_t i = 0; i < groups.size(); ++i) {
    const float tx = x + float(i) * (tw + gap);
    const bool open = int(i) == walk.page();
    dl()->AddRectFilled({tx, y}, {tx + tw, y + th}, open && walk.onNames() ? kAmber : plate(open ? 0.9f : 0.75f), round);
    if (open && !walk.onNames()) dl()->AddRectFilled({tx, y + th - 3.5f * k}, {tx + tw, y + th}, kAmber);
    text(small_, 14.f * k, {tx + 0.5f * tw, y + 0.5f * th}, !open ? kInk : walk.onNames() ? onAmber : kAmber, groups[i].title.c_str(), 0.5f);
    if (open && walk.onNames())  // (left and right go to the next)
      for (float d : {-1.f, 1.f}) { const float cx = tx + 0.5f * tw + d * (0.5f * tw - 13.f * k), cy = y + 0.5f * th; dl()->AddTriangleFilled({cx + 6.f * k * d, cy}, {cx - 4.f * k * d, cy - 6.f * k}, {cx - 4.f * k * d, cy + 6.f * k}, onAmber); }
    MenuTap t;
    t.page = int(i);
    place({tx, y, tx + tw, y + th}, t);
  }
  y += th + gap;
  // the open one's choices
  const float rh = 32.f * k;
  const auto& rows = groups[size_t(walk.page())].rows;
  bool carsToo = false;
  for (size_t i = 0; i < rows.size(); ++i, y += rh) {
    const MenuChoice& c = rows[i];
    const bool on = int(i) == walk.row();
    const float mid = y + 0.5f * (rh - 2.f * k), vx = x + 172.f * k, vr = x + w - 30.f * k;
    carsToo = carsToo || c.key == "Car";
    dl()->AddRectFilled({x, y}, {x + w, y + rh - 2.f * k}, plate(c.fixed ? 0.78f : on ? 0.94f : 0.86f));
    if (on) dl()->AddRectFilled({x, y}, {x + 3.5f * k, y + rh - 2.f * k}, c.fixed ? kFixed : kAmber);
    text(small_, 14.f * k, {x + 14.f * k, mid}, c.fixed ? kFixed : on ? kAmber : kDim, c.name.c_str());
    if (c.fixed) {}  // (no key, no arrows: there is nothing to press)
    else if (c.key.size() == 1 || c.key == "Tab") keyCap(c.key.c_str(), x + 112.f * k, mid);
    dl()->PushClipRect({vx, y}, {vr, y + rh}, true);
    text(small_, 14.f * k, {vx, mid}, c.fixed ? kFixed : kInk, c.value.c_str());
    dl()->PopClipRect();
    if (on && !c.fixed) { arrow(vx - 13.f * k, mid, -1.f); arrow(x + w - 14.f * k, mid, 1.f); }
    MenuTap less, more;
    less.key = more.key = c.key;
    less.row = more.row = int(i);
    less.step = -1;
    place({x + 148.f * k, y, vx - 2.f * k, y + rh}, less);
    place({x, y, x + w, y + rh}, more);
  }
  // the cars, with their best laps here
  if (carsToo) {
    y += 8.f * k;
    const float h = std::min(25.f * k, (H - 96.f * k - y) / float(cars.size()));
    for (size_t i = 0; i < cars.size(); ++i, y += h) {
      const bool on = int(i) == sel;
      const float mid = y + 0.5f * (h - 2.f * k);
      dl()->AddRectFilled({x, y}, {x + w, y + h - 2.f * k}, plate(on ? 0.94f : 0.82f));
      text(small_, 13.5f * k, {x + 14.f * k, mid}, on ? kAmber : kInk, cars[i].title.c_str());
      text(small_, 12.f * k, {x + 262.f * k, mid}, kDim, cars[i].desc.c_str());
      text(small_, 13.5f * k, {x + w - 10.f * k, mid}, cars[i].best > 0.f ? kInk : kDim, cars[i].best > 0.f ? shortTime(cars[i].best).c_str() : "-:--.--", 1.f);
      if (cars[i].medal != Medal::None) disc({x + w - 84.f * k, mid}, 5.f * k, cars[i].medal);
      MenuTap t;
      t.car = int(i);
      place({x, y, x + w, y + h}, t);
    }
  }
  // and away
  const float dh = 44.f * k, dy = H - 24.f * k - dh, dw = 190.f * k;
  dl()->AddRectFilled({x, dy}, {x + dw, dy + dh}, kAmber, round);
  text(big_, 22.f * k, {x + 0.5f * dw, dy + 0.5f * dh}, onAmber, "DRIVE", 0.5f);
  MenuTap go;
  go.key = "Enter";
  place({x, dy, x + dw, dy + dh}, go);
  const float qx = x + dw + 10.f * k;
  dl()->AddRectFilled({qx, dy}, {qx + dw, dy + dh}, plate(0.85f), round);
  text(big_, 22.f * k, {qx + 0.5f * dw, dy + 0.5f * dh}, kInk, "QUICK PLAY", 0.5f);
  MenuTap quick;
  quick.key = "Q";
  place({qx, dy, qx + dw, dy + dh}, quick);
  const float ox = qx + dw + 10.f * k, ow = std::max(dw, std::max(textWidth(big_, 17.f * k, offer_.c_str()), textWidth(small_, 12.f * k, offered_.c_str())) + 24.f * k);
  dl()->AddRectFilled({ox, dy}, {ox + ow, dy + dh}, plate(0.85f), round);
  text(big_, 17.f * k, {ox + 0.5f * ow, dy + 0.33f * dh}, kInk, offer_.c_str(), 0.5f);
  text(small_, 12.f * k, {ox + 0.5f * ow, dy + 0.75f * dh}, kAmber, offered_.c_str(), 0.5f);
  MenuTap today;
  today.key = "Y";
  place({ox, dy, ox + ow, dy + dh}, today);
  float kx = ox + ow + 18.f * k;
  const size_t under = size_t(dl()->VtxBuffer.Size);  // (the plate under the keys, as wide as they turn out)
  dl()->AddRectFilled({kx - 8.f * k, dy + 6.f * k}, {kx, dy + dh - 6.f * k}, plate(0.72f));
  for (const auto& [key, what] : {std::pair{"Enter", "drive"}, std::pair{"Q", "quick"}, std::pair{"Y", "challenge"}, std::pair{"W", "watch your best"}, std::pair{"R", "hold to rev"}, std::pair{"Arrows", "choose"}, std::pair{"Esc", "quit"}}) {
    if (key[0] == 'W' && cars[size_t(sel)].best <= 0.f) continue;
    const float from = kx;
    kx += keyCap(key, kx, dy + 0.5f * dh) + 7.f * k;
    text(small_, 13.f * k, {kx, dy + 0.5f * dh}, kInk, what, 0.f, true);
    if (key[0] == 'W') { MenuTap t; t.key = key; place({from, dy, kx + textWidth(small_, 13.f * k, what), dy + dh}, t); }
    kx += textWidth(small_, 13.f * k, what) + 18.f * k;
  }
  for (int i : {1, 2}) dl()->VtxBuffer[int(under) + i].pos.x = kx - 6.f * k;
  if (!note.empty()) {
    const float ny = dy - 18.f * k;
    dl()->AddRectFilled({x, ny - 12.f * k}, {x + textWidth(small_, 14.f * k, note.c_str()) + 20.f * k, ny + 12.f * k}, plate(0.72f), 4.f * k);
    text(small_, 14.f * k, {x + 10.f * k, ny}, kAmber, note.c_str(), 0.f, true);
  }
}

// what the thumbs have hold of
void Hud::thumbs(const Game& g) {
  const Touch& t = *touch_;
  const float u = t.unit(), round = 10.f * u;
  const auto box = [](const TouchRect& r) { return std::pair{ImVec2{r.x0, r.y0}, ImVec2{r.x1, r.y1}}; };
  for (const auto& [at, on, name, col] : {std::tuple{t.brakePedal(), t.brake(), "BRAKE", kRed}, std::tuple{t.throttlePedal(), t.throttle(), "GO", IM_COL32(96, 200, 120, 255)}}) {
    const auto [a, b] = box(at);
    dl()->AddRectFilled(a, b, plate(0.38f), round);
    const float top = b.y - on * (b.y - a.y);
    if (on > 0.01f) dl()->AddRectFilled({a.x, top}, b, (col & 0x00ffffffu) | (130u << 24), round);
    dl()->AddRect(a, b, IM_COL32(243, 241, 234, 110), round, 0, 1.5f * u);
    text(mid_, 13.f * u, {0.5f * (a.x + b.x), b.y - 14.f * u}, kInk, name, 0.5f, true);
  }
  // the steering: a track of the thumb's travel, where it came down; faint, where it might, until it does
  const float cx = t.steering() ? t.steerX() : 0.5f * (t.steerArea().x0 + t.steerArea().x1), cy = t.steering() ? t.steerY() : t.steerArea().y1 - 90.f * u;
  const int see = t.steering() ? 170 : 80;
  const float l = t.travel(), x = cx + l * t.steer();
  dl()->AddRectFilled({cx - l - 20.f * u, cy - 20.f * u}, {cx + l + 20.f * u, cy + 20.f * u}, plate(t.steering() ? 0.4f : 0.25f), 20.f * u);
  dl()->AddLine({cx, cy - 12.f * u}, {cx, cy + 12.f * u}, IM_COL32(243, 241, 234, see), 1.5f * u);
  dl()->AddCircleFilled({x, cy}, 16.f * u, IM_COL32(243, 241, 234, see), 32);
  if (!t.steering()) text(mid_, 13.f * u, {cx, cy + 34.f * u}, IM_COL32(243, 241, 234, 150), "STEER", 0.5f, true);
  for (const TouchKey& k : t.keys()) {
    const auto [a, b] = box(k.at);
    const RaceCar& car = g.car();
    const char* s = "";
    bool lit = t.held(k.what);
    switch (k.what) {
      case TouchButton::Handbrake: s = "HAND"; break;
      case TouchButton::ShiftUp: s = "+"; break;
      case TouchButton::ShiftDown: s = "-"; break;
      case TouchButton::Reverse: s = car.gear() < 0 ? "AHEAD" : "BACK"; lit = lit || car.gear() < 0; break;
      case TouchButton::Menu: s = "MENU"; break;
      case TouchButton::Camera: s = "VIEW"; break;
      case TouchButton::LookBack: s = "LOOK"; break;
      case TouchButton::Reset: s = "RESET"; break;
      case TouchButton::Start: s = "START"; lit = lit || car.damage().power() <= 0.f; break;
      case TouchButton::Low: s = "LOW"; break;
      case TouchButton::DiffLock: s = "LOCK"; break;
      case TouchButton::Winch: s = "WINCH"; break;
      case TouchButton::Lamps: s = "BEAM"; lit = lit || mainBeam_; break;
      case TouchButton::RegenLess: s = "REGEN-"; break;
      case TouchButton::RegenMore: s = "REGEN+"; break;
    }
    dl()->AddRectFilled(a, b, lit ? IM_COL32(243, 170, 60, 170) : plate(0.45f), round);
    dl()->AddRect(a, b, IM_COL32(243, 241, 234, 90), round, 0, 1.2f * u);
    text(mid_, (!s[1] ? 26.f : std::strlen(s) > 5 ? 10.8f : 12.5f) * u, {0.5f * (a.x + b.x), 0.5f * (a.y + b.y)}, kInk, s, 0.5f, true);
  }
}

void Hud::splash(unsigned picture, float w, float h, unsigned logo, float logoShape, float done) {
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y;
  dl()->AddRectFilled({0, 0}, {W, H}, IM_COL32(12, 13, 16, 255));
  if (picture) {  // over the whole window, cut to its shape
    const float s = std::max(W / w, H / h), u = 0.5f * W / (s * w), v = 0.5f * H / (s * h);
    dl()->AddImage(ImTextureID(picture), {0, 0}, {W, H}, {0.5f - u, 0.5f - v}, {0.5f + u, 0.5f + v});
  }
  dl()->AddRectFilledMultiColor({0, 0.45f * H}, {W, H}, IM_COL32(8, 9, 11, 0), IM_COL32(8, 9, 11, 0), IM_COL32(8, 9, 11, 235), IM_COL32(8, 9, 11, 235));
  const float x = 64.f * k_, y = H - 128.f * k_;
  if (logo) {
    const float high = 170.f * k_, top = y - 84.f * k_ - high;
    dl()->AddImage(ImTextureID(logo), {x, top}, {x + logoShape * high, top + high});
  }
  text(huge_, 92.f * k_, {x, y}, kInk, "COLD INTAKE", 0.f, true);
  dl()->AddRectFilled({x, H - 56.f * k_}, {x + 420.f * k_, H - 52.f * k_}, IM_COL32(255, 255, 255, 60));
  dl()->AddRectFilled({x, H - 56.f * k_}, {x + 420.f * k_ * std::clamp(done, 0.f, 1.f), H - 52.f * k_}, kAmber);
}

void Hud::loading(unsigned behind, const char* what, float t) {
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y, dark = std::min(t / 0.25f, 1.f);
  dl()->AddRectFilled({0, 0}, {W, H}, IM_COL32(12, 13, 16, 255));
  if (behind) dl()->AddImage(ImTextureID(behind), {0, 0}, {W, H}, {0, 1}, {1, 0});
  dl()->AddRectFilled({0, 0}, {W, H}, IM_COL32(8, 9, 11, int(150.f * dark)));
  const float w = std::min(420.f * k_, 0.8f * W), x = 0.5f * (W - w), y = 0.5f * H;
  text(small_, 16.f * k_, {0.5f * W, y - 58.f * k_}, kDim, "LOADING", 0.5f, true);
  text(big_, 34.f * k_, {0.5f * W, y - 24.f * k_}, kInk, what, 0.5f, true);
  // (how long it takes isn't known: a piece that goes to and fro says only that it is at work)
  const float at = 0.5f - 0.5f * std::cos(2.6f * t), piece = 0.28f * w;
  dl()->AddRectFilled({x, y + 8.f * k_}, {x + w, y + 12.f * k_}, IM_COL32(255, 255, 255, 60));
  dl()->AddRectFilled({x + at * (w - piece), y + 8.f * k_}, {x + at * (w - piece) + piece, y + 12.f * k_}, kAmber);
}

void Hud::coming(const char* what) {
  const float W = ImGui::GetIO().DisplaySize.x, x = 0.5f * W, y = 0.5f * ImGui::GetIO().DisplaySize.y, w = std::max(textWidth(big_, 34.f * k_, what), 160.f * k_) + 56.f * k_;
  dl()->AddRectFilled({x - 0.5f * w, y - 78.f * k_}, {x + 0.5f * w, y + 4.f * k_}, plate(0.86f), 8.f * k_);
  text(small_, 16.f * k_, {x, y - 58.f * k_}, kDim, "NEXT TRACK", 0.5f, true);
  text(big_, 34.f * k_, {x, y - 24.f * k_}, kInk, what, 0.5f, true);
}

void Hud::showNote(const char* what, float black, const char* how) {
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y;
  if (black > 0.f) dl()->AddRectFilled({0, 0}, {W, H}, IM_COL32(0, 0, 0, int(255.f * std::min(black, 1.f))));
  text(mid_, 20.f * k_, {32.f * k_, H - 40.f * k_}, kInk, what, 0.f, true);
  text(mid_, 20.f * k_, {W - 32.f * k_, H - 40.f * k_}, kInk, how, 1.f, true);
}

void Hud::watch(const char* what, float black, const std::vector<std::pair<const char*, const char*>>& buttons, const char* keys) {
  taps_.clear();
  if (buttons.empty()) { showNote(what, black, keys); return; }
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y, u = std::clamp(std::min(W, H * 1.6f) / 1440.f, 0.6f, 2.f) * 1.1f;
  if (black > 0.f) dl()->AddRectFilled({0, 0}, {W, H}, IM_COL32(0, 0, 0, int(255.f * std::min(black, 1.f))));
  const float edge = 20.f * u, gap = 8.f * u, w = std::min(130.f * u, (W - 2.f * edge + gap) / float(buttons.size()) - gap), h = 52.f * u;
  float x = W - edge - w;
  for (const auto& [key, name] : buttons) {
    MenuTap t;
    t.key = key;
    t.at = {x, H - edge - h, x + w, H - edge};
    dl()->AddRectFilled({t.at.x0, t.at.y0}, {t.at.x1, t.at.y1}, plate(0.7f), 6.f * u);
    text(mid_, std::min(17.f * u, 0.17f * w), {x + 0.5f * w, H - edge - 0.5f * h}, kInk, name, 0.5f);
    taps_.push_back(t);
    x -= w + gap;
  }
  text(mid_, 17.f * u, {edge, edge + 12.f * u}, kInk, what, 0.f, true);
}

void Hud::bindings(const char* title, const std::vector<BindRow>& rows, int row, int col, bool asked, const std::string& said, const std::string& how) {
  const float k = k_, W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y, x = 24.f * k, w = std::min(880.f * k, W - 2.f * x), rh = 27.f * k;
  taps_.clear();
  text(big_, 34.f * k, {x, 36.f * k}, kInk, title, 0.f, true);
  const float named = 0.27f * w, cw = (w - named) / 4.f;
  float y = 64.f * k;
  dl()->AddRectFilled({x, y}, {x + w, y + rh - 2.f * k}, plate(0.94f));
  for (const auto& [i, what] : {std::pair{0, "KEY"}, std::pair{1, "OR"}, std::pair{2, "GAMEPAD"}, std::pair{3, "OR"}})
    text(small_, 12.f * k, {x + named + (float(i) + 0.5f) * cw, y + 0.5f * rh}, kDim, what, 0.5f);
  y += rh;
  // as many as there is room for, the one marked among them
  const float foot = 92.f * k;
  const int shown = std::clamp(int((H - foot - y) / rh), 1, int(rows.size())), first = std::clamp(row - shown / 2, 0, int(rows.size()) - shown);
  for (int i = first; i < first + shown; ++i, y += rh) {
    const BindRow& r = rows[size_t(i)];
    const bool on = i == row;
    const float mid = y + 0.5f * (rh - 2.f * k);
    dl()->AddRectFilled({x, y}, {x + w, y + rh - 2.f * k}, plate(on ? 0.94f : 0.86f));
    text(small_, 14.f * k, {x + 14.f * k, mid}, on ? kAmber : kDim, r.name.c_str());
    if (!r.value.empty()) {
      text(small_, 14.f * k, {x + named + 16.f * k, mid}, kInk, r.value.c_str());
      if (on && i + 1 < int(rows.size())) for (float d : {-1.f, 1.f}) { const float cx = d < 0.f ? x + named : x + w - 16.f * k; dl()->AddTriangleFilled({cx + 6.f * k * d, mid}, {cx - 4.f * k * d, mid - 6.f * k}, {cx - 4.f * k * d, mid + 6.f * k}, kAmber); }
      MenuTap t;
      t.key = "bind"; t.row = i; t.at = {x, y, x + w, y + rh};
      taps_.push_back(t);
      continue;
    }
    for (int c = 0; c < 4; ++c) {
      const float cx = x + named + float(c) * cw;
      const bool here = on && c == col, fixed = r.fixed && c < 2;
      dl()->AddRectFilled({cx + 3.f * k, y + 2.f * k}, {cx + cw - 3.f * k, y + rh - 4.f * k}, here ? (asked ? kAmber : IM_COL32(92, 74, 40, 255)) : IM_COL32(60, 64, 70, r.of[size_t(c)].empty() || fixed ? 70 : 200), 4.f * k);
      dl()->PushClipRect({cx + 4.f * k, y}, {cx + cw - 4.f * k, y + rh}, true);
      text(small_, 13.f * k, {cx + 0.5f * cw, mid}, here && asked ? IM_COL32(20, 20, 22, 255) : fixed ? kFixed : kInk, here && asked ? (c < 2 ? "press a key" : "press or push") : r.of[size_t(c)].c_str(), 0.5f);
      dl()->PopClipRect();
      MenuTap t;
      t.key = "bind"; t.row = i; t.step = c; t.at = {cx, y, cx + cw, y + rh};
      taps_.push_back(t);
    }
  }
  if (shown < int(rows.size())) {  // how far down the list this is
    const float top = 64.f * k + rh, tall = float(shown) * rh, share = float(shown) / float(rows.size());
    dl()->AddRectFilled({x + w + 5.f * k, top}, {x + w + 9.f * k, top + tall}, plate(0.6f), 2.f * k);
    dl()->AddRectFilled({x + w + 5.f * k, top + tall * float(first) / float(rows.size())}, {x + w + 9.f * k, top + tall * (float(first) / float(rows.size()) + share)}, kAmber, 2.f * k);
  }
  // and what to do here
  const float by = H - 22.f * k - 36.f * k, bw = 110.f * k;
  dl()->AddRectFilled({x, by}, {x + bw, by + 36.f * k}, plate(0.9f), 4.f * k);
  text(big_, 18.f * k, {x + 0.5f * bw, by + 18.f * k}, kInk, "BACK", 0.5f);
  MenuTap back;
  back.key = "back"; back.at = {x, by, x + bw, by + 36.f * k};
  taps_.push_back(back);
  const std::string& line = !said.empty() ? said : how;
  dl()->AddRectFilled({x + bw + 10.f * k, by + 5.f * k}, {x + bw + 30.f * k + textWidth(small_, 14.f * k, line.c_str()), by + 31.f * k}, plate(0.78f), 4.f * k);
  text(small_, 14.f * k, {x + bw + 20.f * k, by + 18.f * k}, said.empty() ? kInk : kAmber, line.c_str());
}

void Hud::pauseMenu(const std::vector<MenuChoice>& rows, int sel, const std::string& title, const std::vector<std::string>& lines) {
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y, u = std::clamp(std::min(W, H * 1.6f) / 1440.f, 0.6f, 2.f) * 1.1f;
  taps_.clear();
  dl()->AddRectFilled({0, 0}, {W, H}, IM_COL32(8, 9, 11, 120));
  const bool values = std::any_of(rows.begin(), rows.end(), [](const MenuChoice& c) { return !c.value.empty(); });  // (the settings: more of them, and wider)
  const float w = std::min((values ? 640.f : 340.f) * u, W - 32.f), h = (values ? 32.f : 54.f) * u, gap = (values ? 4.f : 8.f) * u, x = 0.5f * (W - w);
  const float said = values ? 0.f : 24.f * u * float(lines.size());
  float y = 0.5f * (H - float(rows.size()) * (h + gap) + said) + 20.f * u;
  text(big_, 34.f * u, {0.5f * W, y - said - 34.f * u}, kInk, values ? "SETTINGS" : title.empty() ? "PAUSED" : title.c_str(), 0.5f, true);
  if (!values)
    for (size_t i = 0; i < lines.size(); ++i) text(mid_, 17.f * u, {0.5f * W, y - said - 2.f * u + 24.f * u * float(i)}, kInk, lines[i].c_str(), 0.5f, true);
  for (size_t i = 0; i < rows.size(); ++i, y += h + gap) {
    const bool on = int(i) == sel;
    dl()->AddRectFilled({x, y}, {x + w, y + h}, on ? kAmber : plate(0.85f), 6.f * u);
    const ImU32 ink = on ? IM_COL32(20, 20, 22, 255) : kInk;
    if (values && !rows[i].value.empty()) {
      text(mid_, 16.f * u, {x + 14.f * u, y + 0.5f * h}, ink, rows[i].name.c_str());
      dl()->PushClipRect({x + 170.f * u, y}, {x + w - 8.f * u, y + h}, true);
      text(mid_, 16.f * u, {x + 170.f * u, y + 0.5f * h}, ink, rows[i].value.c_str());
      dl()->PopClipRect();
    } else text(mid_, (values ? 16.f : 19.f) * u, {0.5f * W, y + 0.5f * h}, ink, rows[i].name.c_str(), 0.5f);
    MenuTap t;
    t.key = rows[i].key;
    t.row = int(i);
    t.at = {x, y, x + w, y + h};
    taps_.push_back(t);
  }
}

void Hud::photo(const char* set, const char* stop, const char* blur, const char* keys, const char* said) {
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y, u = std::clamp(std::min(W, H * 1.6f) / 1440.f, 0.6f, 2.f) * 1.1f;
  taps_.clear();
  const float w = 130.f * u, h = 48.f * u, edge = 20.f * u, gap = 8.f * u;
  float x = W - edge - w;
  for (const auto& [key, name] : {std::pair<const char*, const char*>{"take", "TAKE"}, {"focus", stop}, {"blur", blur}, {"back", "BACK"}}) {
    const TouchRect at{x, H - edge - h, x + w, H - edge};
    const bool take = key[0] == 't';
    dl()->AddRectFilled({at.x0, at.y0}, {at.x1, at.y1}, take ? kAmber : plate(0.7f), 6.f * u);
    text(mid_, 19.f * u, {x + 0.5f * w, H - edge - 0.5f * h}, take ? IM_COL32(20, 20, 22, 255) : kInk, name, 0.5f);
    MenuTap t;
    t.key = key;
    t.at = at;
    taps_.push_back(t);
    x -= w + gap;
  }
  text(big_, 26.f * u, {edge, edge + 14.f * u}, kInk, "PHOTO", 0.f, true);
  text(mid_, 17.f * u, {edge, edge + 44.f * u}, kInk, set, 0.f, true);
  if (*said) text(mid_, 17.f * u, {edge, H - edge - (*keys ? 40.f : 14.f) * u}, kAmber, said, 0.f, true);
  if (*keys) text(mid_, 15.f * u, {edge, H - edge - 12.f * u}, kInk, keys, 0.f, true);
}

const MenuTap* Hud::tapped(float x, float y) const {
  for (const MenuTap& t : taps_)
    if (t.at.has(x, y)) return &t;
  return nullptr;
}

void Hud::touchMenu(const std::vector<MenuCar>& cars, int sel, const std::vector<MenuGroup>& groups, const MenuWalk& walk, const std::string& note, bool shiftsItself) {
  const float W = ImGui::GetIO().DisplaySize.x, H = ImGui::GetIO().DisplaySize.y, u = std::clamp(std::min(W / (W < 0.8f * H ? 398.f : 844.f), H / 390.f), 0.7f, 1.8f);
  const float x = 14.f * u, w = std::min(370.f * u, W - 2.f * x), round = 6.f * u;
  taps_.clear();
  const auto tile = [&](TouchRect r, ImU32 fill, MenuTap tap) {
    dl()->AddRectFilled({r.x0, r.y0}, {r.x1, r.y1}, fill, round);
    tap.at = r;
    taps_.push_back(tap);
  };
  const auto arrow = [&](float cx, float cy, float d) { dl()->AddTriangleFilled({cx + 8.f * u * d, cy}, {cx - 6.f * u * d, cy - 9.f * u}, {cx - 6.f * u * d, cy + 9.f * u}, kAmber); };
  // the car
  float y = 12.f * u;
  const float ch = 54.f * u, aw = 48.f * u;
  dl()->AddRectFilled({x, y}, {x + w, y + ch}, plate(0.8f), round);
  MenuTap back, on;
  back.key = on.key = "Car";
  back.step = -1;
  tile({x, y, x + aw, y + ch}, plate(0.5f), back);
  tile({x + w - aw, y, x + w, y + ch}, plate(0.5f), on);
  arrow(x + 0.5f * aw, y + 0.5f * ch, -1.f);
  arrow(x + w - 0.5f * aw, y + 0.5f * ch, 1.f);
  const MenuCar& c = cars[size_t(sel)];
  dl()->PushClipRect({x + aw, y}, {x + w - aw, y + ch}, true);
  text(mid_, 14.5f * u, {x + aw + 10.f * u, y + 18.f * u}, kInk, c.title.c_str());
  text(mid_, 12.f * u, {x + aw + 10.f * u, y + 38.f * u}, kDim, (c.desc + (c.best > 0.f ? "   best " + shortTime(c.best) + (c.medal != Medal::None ? std::string(", ") + medalName(c.medal) : std::string()) : std::string())).c_str());
  dl()->PopClipRect();
  y += ch + 8.f * u;
  // the pages of choices
  const float gap = 6.f * u, tw = (w - gap * float(groups.size() - 1)) / float(groups.size()), th = 34.f * u;
  for (size_t i = 0; i < groups.size(); ++i) {
    const float tx = x + float(i) * (tw + gap);
    const bool open = int(i) == walk.page();
    MenuTap tap;
    tap.page = int(i);
    tile({tx, y, tx + tw, y + th}, open ? kAmber : plate(0.75f), tap);
    text(mid_, 13.f * u, {tx + 0.5f * tw, y + 0.5f * th}, open ? IM_COL32(20, 20, 22, 255) : kInk, groups[i].title.c_str(), 0.5f);
  }
  y += th + gap;
  std::vector<MenuChoice> rows;
  for (const MenuChoice& row : groups[size_t(walk.page())].rows) if (row.key != "Car") rows.push_back(row);  // (it has its own place, above)
  const float rh = std::min(38.f * u, (H - y - 8.f * u) / float(std::max(rows.size(), size_t(6))));
  for (MenuChoice row : rows) {
    if (row.key == "L") { row.name = "Gears"; row.value = shiftsItself ? "Shift by themselves" : "You shift, + and -"; }
    MenuTap tap;
    tap.key = row.key;
    const bool both = row.key == "12" || row.key == "34";
    if (both) {
      const float half = x + 0.5f * w;
      MenuTap less;
      less.key = row.key;
      less.step = -1;
      dl()->AddRectFilled({x, y}, {x + w, y + rh - 3.f * u}, plate(0.72f), round);
      tile({x, y, half, y + rh - 3.f * u}, 0, less);
      tile({half, y, x + w, y + rh - 3.f * u}, 0, tap);
    } else if (row.fixed) dl()->AddRectFilled({x, y}, {x + w, y + rh - 3.f * u}, plate(0.66f), round);
    else tile({x, y, x + w, y + rh - 3.f * u}, plate(0.72f), tap);
    const float mid = y + 0.5f * (rh - 3.f * u);
    if (const size_t p = row.value.find(" ("); p != std::string::npos) row.value.resize(p);  // (the keyboard's asides)
    text(mid_, 12.5f * u, {x + 12.f * u, mid}, row.fixed ? kFixed : kDim, row.name.c_str());
    const float in = both ? 130.f * u : 90.f * u;
    if (both) arrow(x + in - 16.f * u, mid, -0.7f);
    dl()->PushClipRect({x + in, y}, {x + w - 24.f * u, y + rh}, true);
    text(mid_, 13.f * u, {x + in + 2.f * u, mid}, row.fixed ? kFixed : kInk, row.value.c_str());
    dl()->PopClipRect();
    if (!row.fixed) arrow(x + w - 14.f * u, mid, 0.7f);
    y += rh;
  }
  const float dw = 170.f * u, dh = 58.f * u;
  MenuTap go;
  go.key = "Enter";
  tile({W - x - dw, H - x - dh, W - x, H - x}, kAmber, go);
  text(mid_, 22.f * u, {W - x - 0.5f * dw, H - x - 0.5f * dh}, IM_COL32(20, 20, 22, 255), "DRIVE", 0.5f);
  MenuTap quick;
  quick.key = "Q";
  const float qh = 40.f * u, qy = H - x - dh - 8.f * u - qh;
  tile({W - x - dw, qy, W - x, qy + qh}, plate(0.85f), quick);
  text(mid_, 15.f * u, {W - x - 0.5f * dw, qy + 0.5f * qh}, kInk, "QUICK PLAY", 0.5f);
  float ny = qy;
  if (cars[size_t(sel)].best > 0.f) {
    ny -= 8.f * u + qh;
    MenuTap best;
    best.key = "W";
    tile({W - x - dw, ny, W - x, ny + qh}, plate(0.85f), best);
    text(mid_, 15.f * u, {W - x - 0.5f * dw, ny + 0.5f * qh}, kInk, "WATCH BEST LAP", 0.5f);
  }
  ny -= 8.f * u + qh;
  MenuTap rev;
  rev.key = "Rev";
  tile({W - x - dw, ny, W - x, ny + qh}, plate(0.85f), rev);
  text(mid_, 15.f * u, {W - x - 0.5f * dw, ny + 0.5f * qh}, kInk, "HOLD TO REV", 0.5f);
  const float oh = 50.f * u;
  ny -= 8.f * u + oh;
  MenuTap today;
  today.key = "Y";
  tile({W - x - dw, ny, W - x, ny + oh}, plate(0.85f), today);
  text(mid_, 13.5f * u, {W - x - 0.5f * dw, ny + 0.33f * oh}, kInk, offer_.c_str(), 0.5f);
  dl()->PushClipRect({W - x - dw + 4.f * u, ny}, {W - x - 4.f * u, ny + oh}, true);
  text(mid_, 10.5f * u, {W - x - 0.5f * dw, ny + 0.74f * oh}, kAmber, offered_.c_str(), 0.5f);
  dl()->PopClipRect();
  if (!note.empty()) {  // (what is said of an engine is long: over as many lines as it needs, beside the choices)
    const float size = 13.f * u, wide = W < 0.8f * H ? W - 2.f * x : W - w - 4.f * x;
    const ImVec2 box = mid_->CalcTextSizeA(size, 1e9f, wide, note.c_str());
    const float nx = W - x - box.x, top = ny - 12.f * u - box.y;
    dl()->AddRectFilled({nx - 8.f * u, top - 5.f * u}, {W - x + 4.f * u, top + box.y + 5.f * u}, plate(0.6f), round);
    dl()->AddText(mid_, size, {nx, top}, kAmber, note.c_str(), nullptr, wide);
  }
}

// The car's own steering wheel, as far round as it is (Handwheel.h), its top marked as a racing wheel's is. Turned past a quarter, how far is
// written in the middle: at half a turn and beyond the wheel alone could be read more than one way. Under it, where the mouse is
void Hud::wheel(const Game& g) {
  const float k = k_, r = 34.f * k, turn = -handwheelTurn(g.car()), up = -0.5f * kPi;  // (to the right is clockwise here)
  const ImVec2 c{0.5f * ImGui::GetIO().DisplaySize.x, 106.f * k + r + 6.f * k};
  const ImU32 rim = IM_COL32(232, 232, 228, 255), edge = IM_COL32(12, 14, 18, 190), far = IM_COL32(255, 96, 40, 255), mark = std::fabs(turn) > kPi ? far : kAmber;
  auto on = [&](float a, float out) { return ImVec2{c.x + out * std::cos(a), c.y + out * std::sin(a)}; };
  ImDrawList* d = dl();
  if (g.style().body == "formula") {  // a yoke: two grips, a flat top and bottom
    const auto at = [&](float x, float y) { const float cs = std::cos(turn), sn = std::sin(turn); return ImVec2{c.x + r * (x * cs - y * sn), c.y + r * (x * sn + y * cs)}; };
    const ImVec2 q[8] = {at(-0.62f, -0.55f), at(0.62f, -0.55f), at(0.93f, -0.30f), at(0.93f, 0.42f), at(0.60f, 0.60f), at(-0.60f, 0.60f), at(-0.93f, 0.42f), at(-0.93f, -0.30f)};
    d->AddConvexPolyFilled(q, 8, edge);  // (its middle is its screen's)
    d->AddPolyline(q, 8, edge, ImDrawFlags_Closed, 9.f * k);
    d->AddPolyline(q, 8, rim, ImDrawFlags_Closed, 5.5f * k);
    d->AddLine(at(-0.14f, -0.55f), at(0.14f, -0.55f), mark, 6.5f * k);
  } else {
    for (const bool under : {true, false}) {  // (an edge round it, for a bright sky)
      const ImU32 col = under ? edge : rim;
      const float wide = (under ? 9.f : 5.5f) * k;
      d->AddCircle(c, r - 2.f * k, col, 48, wide);
      for (float a : {0.f, kPi, 0.5f * kPi}) d->AddLine(on(a + turn, 10.f * k), on(a + turn, r - 4.f * k), col, wide);
    }
    d->AddCircleFilled(c, 14.f * k, IM_COL32(12, 14, 18, 230), 24);
    d->AddCircle(c, 14.f * k, rim, 24, 2.f * k);
    d->PathArcTo(c, r - 2.f * k, up + turn - 0.16f, up + turn + 0.16f, 8);
    d->PathStroke(mark, 0, 6.5f * k);
  }
  if (std::fabs(turn) > 0.5f * kPi + 0.02f) text(small_, 12.5f * k, c, mark, std::to_string(int(std::lround(std::fabs(turn) / kDeg))).c_str(), 0.5f);
  const float w = 40.f * k, y = c.y + r + 15.f * k;
  d->AddRectFilled({c.x - w, y - 1.5f * k}, {c.x + w, y + 1.5f * k}, plate(0.8f));
  d->AddCircleFilled({c.x + w * wheelAt_, y}, 4.f * k, kAmber, 16);
}

void Hud::draw(const Game& g, const es::Meters& m) {
  if (g.cameraMode() == CameraMode::Cockpit) { cockpit(g); lights(g, m, ImGui::GetIO().DisplaySize.x - 20.f * k_, 66.f * k_); }
  else dials(g, m);
  timer(g);
  order(g);
  std::string hurt = damageText(g.car());
  if (const size_t p = hurt.find("Enter"); p != std::string::npos) hurt.replace(p, 5, touch_ ? "START" : restart_);
  if (!hurt.empty()) {
    const float sev = g.car().damage().severity(), x = 24.f * k_, y = left_, size = 14.f * k_, wrap = 250.f * k_;
    const ImVec2 box = small_->CalcTextSizeA(size, 1e9f, wrap, hurt.c_str());
    dl()->AddRectFilled({x, y}, {x + box.x + 22.f * k_, y + box.y + 10.f * k_}, plate(0.7f));
    dl()->AddRectFilled({x, y}, {x + 3.5f * k_, y + box.y + 10.f * k_}, sev > 0.66f ? kRed : kAmber);
    dl()->AddText(small_, size, {x + 12.f * k_, y + 5.f * k_}, kInk, hurt.c_str(), nullptr, wrap);
    left_ = y + box.y + 18.f * k_;
  }
  if (wheel_) wheel(g);
  paceNotes(g);
  notices(g);
  map(g);
  if (touch_) thumbs(g);
}

}  // namespace race
