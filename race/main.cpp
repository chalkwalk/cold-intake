// Cold Intake. Drive a car round a circuit and hear the engine
// model driven by the car's physics. Native only.
//   cold-intake [preset.json]       (default: the car menu)
// Headless checks: ES_SCREENSHOT=out.ppm (ES_SCREENSHOT_AFTER, default 4 s)
// saves a frame and quits; ES_VIDEO=out.mp4 (ES_VIDEO_FRAMES, ES_VIDEO_FPS, ES_VIDEO_KEEP) films with sound; ES_AUTODRIVE=1 follows the centre line,
// =lap a computer driver laps, and ES_WRECK=metres,degrees,seconds[,late] has them lose it there after a lap (on a stage, the first time there), `late` seconds straight on first (Game::chauffeur); ES_PRESSURE=front,rear tenths of a bar;
// ES_START_S=metres starts that far round the lap; ES_OFF_ROAD=degrees,m/s leaves the road there; ES_LAMPS=brake,reverse
// lights them; ES_GHOST_DEMO=1 draws a ghost beside the car; ES_MENU=1 shows the
// car menu. With no preset given it starts at the menu. Best laps are kept in
// $XDG_DATA_HOME/cold-intake (or ~/.local/share/cold-intake), one file per car.
#define GL_GLEXT_PROTOTYPES 1
#include "Where.h"
#include "DataFolder.h"
#include "LoadTimes.h"
#include "Audio.h"
#include "AudioShared.h"
#include "es/Direct.h"
#include "Game.h"
#include "Gl.h"
#include "Threads.h"
#include "Hud.h"
#include "sim/EngineFacts.h"
#include "sim/MouseSteer.h"
#include "sim/PhotoCamera.h"
#include "sim/Bindings.h"
#include "sim/Challenge.h"
#include "sim/QuickPlay.h"
#include "sim/Textures.h"
#include "sim/Fetched.h"
#include "sim/FrameFit.h"
#include "sim/RaceEnd.h"
#include "sim/CarName.h"
#include "Render.h"
#include "EchoWalls.h"
#include "Scenery.h"
#include "es/PresetIO.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <random>
#include <set>
#include <thread>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <functional>
#include <future>
#include <utility>
#include <map>
#include <cstring>
#include <optional>
#include <sstream>
#include <vector>
#if ES_WEB
#include <emscripten.h>
#endif

namespace fs = std::filesystem;
#ifdef _WIN32
#define popen _popen
#define pclose _pclose
constexpr const char* kPipe = "wb";
#else
constexpr const char* kPipe = "w";
#endif
using namespace race;

void race::findData(const char* base) {
  std::error_code ec;
  if (!base || !fs::exists(std::string(base) + "data/assets/stars.txt", ec)) return;
  assetDir() = carDir() = std::string(base) + "data/assets";
  presetDir() = std::string(base) + "data/presets";
}

namespace {

// a race's field sizes (Choices::race), and its laps
constexpr int kFieldSizes[] = {0, 3, 7, 7, 4, 4, 7};  // (3: the handicap race, 7 other cars; 4 to 6: MixedGrid's)
constexpr int kRaceKinds = 7, kMixedRace = 4, kReverseRace = 5, kTrafficRace = 6;
constexpr int kTrailRace = 7;  // (on a 4x4 course only: Choices::trailRace)
// laps of a race of this kind (five through traffic, for time to make a bad first lap good; ES_LAPS: checks)
int gLaps = 0, gOthers = 3, gGrid = 0;  // Choices::laps, others, grid
int raceLaps(int kind) {
  static const char* const v = std::getenv("ES_LAPS");
  return v ? std::max(std::atoi(v), 1) : gLaps > 0 ? gLaps : kind == kTrafficRace ? 5 : 3;
}
int fieldSize(int kind) { return kind == 1 ? gOthers : kFieldSizes[kind]; }
// the player's place on the grid of a plain race (Game::startRace)
int gridPlace(int kind) { return kind != 1 || gGrid == 0 ? -1 : gGrid == 1 ? (gOthers + 1) / 2 : 0; }
float gPace = 0.f;  // Choices::pace
int gRace = 0, gLevel = 0, gSetup = 0, gDamage = 0;
int gBlur = 0;
int gVoice = 0;  // Choices::voice
int gAlone = 0;  // Choices::alone
float gVolume = 0.3f;
int gHead = 0;
constexpr float kHeadScale[3] = {1.f, 0.5f, 0.f};  // the head's movement in the cockpit view: natural, gentle, still
int gLivery = 0, gNumber = 7, gAdverts = 1;  // Choices::livery, number, adverts
int gQuality = race::kNormalQuality;  // the graphics (Render.h qualities())
int gRefsPending = 0;  // reference laps still being timed (the handicap race)

constexpr float kKeysFor = 10.f;  // the keys are listed for so long after the menu (s)

// the control scheme in use, and the fine keys seen held this frame (for the
// overlay that shows what the keyboard reports: some cannot see every chord)
int gControls = 0;  // 0 arrows, 1 fine keys (FineKeys.h), 2 a mouse (MouseSteer.h), its buttons or up and down for the pedals, 3 a mouse to steer and the fine keys' pedals
constexpr int kControls = 4;
bool finePedals() { return gControls == 1 || gControls == 3; }
bool mouseSteers() { return gControls >= 2; }
MouseSteer gMouse;
bool gWasd = false;      // with the arrows' scheme: the last of its driving keys pressed was W, A, S or D's (Bindings::meant)
bool gKmh = false;       // speeds read in km/h
int gFull = 0;           // the whole screen
float gRestartHeld = 0;  // how long the key that starts again has been held, in a race (s)
constexpr float kRestartHold = 1.f;
bool gTouch = false;  // driven with the thumbs (Touch.h)
int gLine = 0, gSteerHelp = 0, gAutoGears = 0;  // help (Guide.h): the line on the road, a hand on the steering; with keys or a gamepad, gears that change by themselves
int gGears = 0;       // with them: 0 the gears change by themselves, 1 the player's
FineKeyState gFineSeen;
Bindings gBind;         // which key or button does what (the menu's page of them)
bool gPadSeen = false;  // the gamepad was used last, not the keys: what is said of them is of it
SDL_Gamepad* gPad = nullptr;
Bindings::Set keySet() { return finePedals() ? Bindings::Fine : gControls == 0 && gWasd ? Bindings::Wasd : Bindings::Plain; }
static_assert(key::of('A') == int(SDL_SCANCODE_A) && key::of('0') == int(SDL_SCANCODE_0) && key::of('1') == int(SDL_SCANCODE_1) && key::Enter == int(SDL_SCANCODE_RETURN) && key::Tab == int(SDL_SCANCODE_TAB) &&
              key::Slash == int(SDL_SCANCODE_SLASH) && key::F1 == int(SDL_SCANCODE_F1) && key::Up == int(SDL_SCANCODE_UP) && key::LShift == int(SDL_SCANCODE_LSHIFT) && key::kMost == int(SDL_SCANCODE_COUNT));
static_assert(pad::Start == int(SDL_GAMEPAD_BUTTON_START) && pad::Right == int(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) && pad::kButtons == int(SDL_GAMEPAD_BUTTON_COUNT) && pad::RightTrigger == pad::axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, true));
// what is printed on a key here, on the keyboard they have
std::string keyName(int code) {
  if (code == Bindings::kNone) return {};
  if (code == key::Enter) return "Enter";
  const std::string s = SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_Scancode(code), SDL_KMOD_NONE, false));
  return !s.empty() ? s : SDL_GetScancodeName(SDL_Scancode(code));
}
std::string padName(int code) {
  if (code == Bindings::kNone) return {};
  static const char* const axes[] = {"L stick left", "L stick right", "L stick up", "L stick down", "R stick left", "R stick right", "R stick up", "R stick down", "", "L trigger", "", "R trigger"};
  if (pad::isAxis(code)) return axes[code - pad::kAxis];
  switch (gPad ? SDL_GetGamepadButtonLabel(gPad, SDL_GamepadButton(code)) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A"; case SDL_GAMEPAD_BUTTON_LABEL_B: return "B"; case SDL_GAMEPAD_BUTTON_LABEL_X: return "X"; case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross"; case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle"; case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square"; case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
    default: break;
  }
  static const char* const names[] = {"Bottom button", "Right button", "Left button", "Top button", "Back", "Guide", "Start", "L stick in", "R stick in", "L shoulder", "R shoulder", "D-pad up", "D-pad down", "D-pad left", "D-pad right"};
  return code < int(std::size(names)) ? names[code] : "Button " + std::to_string(code + 1);
}
// the first of what is set for this, on what was used last; nothing if nothing is
std::string inputName(Action a) {
  const auto of = gBind.of(keySet(), a);
  if (gPadSeen) return padName(of[2] != Bindings::kNone ? of[2] : of[3]);
  return keyName(of[0] != Bindings::kNone ? of[0] : of[1]);
}
// how far one of the gamepad's is pressed or pushed, 0..1
float padPull(SDL_Gamepad* p, int code) {
  if (!p || code == Bindings::kNone) return 0.f;
  if (!pad::isAxis(code)) return SDL_GetGamepadButton(p, SDL_GamepadButton(code)) ? 1.f : 0.f;
  const float v = SDL_GetGamepadAxis(p, SDL_GamepadAxis((code - pad::kAxis) / 2)) / 32767.f;
  return std::clamp((code - pad::kAxis) % 2 ? v : -v, 0.f, 1.f);
}

// the figures behind the HUD (F1): temperatures, pressures, sector times
void details(const Game& g, const es::Meters& m, const Hud& h) {
  const RaceCar& car = g.car();
  ImGui::SetNextWindowPos({24.f * h.scale(), 300.f * h.scale()});
  ImGui::SetNextWindowBgAlpha(0.7f);
  ImGui::PushFont(h.face());
  const float unit = ImGui::GetFontSize() / 13.f, hudW = 330.f * unit;
  ImGui::SetNextWindowSizeConstraints({hudW, 0.f}, {hudW, 1e5f});
  ImGui::Begin("##details", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs);
  ImGui::Text("%s", g.carName().c_str());
  ImGui::Separator();
  ImGui::Text("Last   %s", fmtTime(g.lastLap()).c_str());
  ImGui::Text("Best   %s", fmtTime(g.bestLap()).c_str());  // (on a stage: the last and best stage times)
  // split times: each sector this lap, its delta to the best lap at that line
  // (green when ahead), and the best time seen through each sector
  {
    const LapTimer& lt = g.lap();
    const auto& sp = lt.splits();
    const auto& best = lt.bestSplits();
    for (int k = 0; k < lt.sectors(); ++k) {
      const float bs = lt.bestSectors()[size_t(k)];
      if (size_t(k) < sp.size() && g.timing()) {
        const float sec = sp[size_t(k)] - (k ? sp[size_t(k - 1)] : 0.f);
        ImGui::Text("S%d  %6.2f", k + 1, sec);
        if (size_t(k) < best.size()) {
          const float d = sp[size_t(k)] - best[size_t(k)];
          ImGui::SameLine();
          ImGui::TextColored(d <= 0.f ? ImVec4(0.35f, 1.f, 0.4f, 1) : ImVec4(1.f, 0.4f, 0.35f, 1), "%+.2f", d);
        }
      } else {
        ImGui::TextDisabled("S%d  %6s", k + 1, "--.--");
      }
      ImGui::SameLine(150.f * unit);
      if (bs > 0.f) ImGui::TextDisabled("best %.2f", bs); else ImGui::TextDisabled("best --.--");
    }
  }
  ImGui::Separator();
  if (car.electric())
    ImGui::Text("battery %.0f%%  %.0f C   motors %.0f C   %+.0f kW", 100.f * car.battery().soc(), car.battery().tempC(), car.driveUnits().tempC(), car.battery().powerW() / 1000.f);
  if (m.state.turboRpm > 0.f) ImGui::Text("boost %+.2f bar", m.state.boostPa / 1e5f);
  ImGui::Text("traction control %s%s (%s)", g.traction() ? "on" : "off", car.tractionCutting() ? ", cutting" : "", inputName(Action::Traction).c_str());
  if (car.spec().esc)
    ImGui::Text("stability control %s%s (%s)   %s", g.stability() ? "on" : "off", car.stabilityActive() ? ", acting" : "", inputName(Action::Stability).c_str(), car.spec().absFitted ? "ABS on" : "no ABS");
  else
    ImGui::Text("no stability control fitted   %s", car.spec().absFitted ? "ABS on" : "no ABS");
  if (car.spec().lowRange > 0.f) ImGui::Text("low range %s (%s, at a walk)", car.lowRange() ? "in" : "out", inputName(Action::LowRange).c_str());
  if (car.spec().diffLockable) ImGui::Text("diff lock %s (%s)", g.diffLock() ? "on" : "off", inputName(Action::DiffLock).c_str());
  if (g.snowing() > 0.f) ImGui::Text("snowing: seen for about %.0f m", snowSight(g.snowing()));
  if (g.weather() != 0 && !g.cold()) {
    // the water under the tyres: the road's texture holds ~0.8 mm before a film stands on it
    const float mm = g.water().params().textureMm * 0.25f *
                     (car.wheelWetness(0) + car.wheelWetness(1) + car.wheelWetness(2) + car.wheelWetness(3));
    ImGui::Text("%s   water under the tyres %.2f mm", g.raining() ? "raining" : "drying", mm);
  }
  // each tyre's slip against its grip peak: green gripping, amber at the peak, red sliding
  ImGui::TextUnformatted("tyres");
  for (int i = 0; i < 4; ++i) {
    const WheelState& w = car.wheel(i);
    const float n = std::max(std::fabs(w.f.slipRatio) / 0.12f, std::fabs(std::tan(w.f.slipAngle)) / 0.149f);
    const ImVec4 col = n < 0.8f ? ImVec4(0.3f, 0.8f, 0.3f, 1) : n < 1.3f ? ImVec4(0.95f, 0.75f, 0.2f, 1) : ImVec4(0.95f, 0.25f, 0.2f, 1);
    if (i % 2) ImGui::SameLine(110.f * unit);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, col);
    char label[32];
    std::snprintf(label, sizeof label, "%s %s", i < 2 ? "F" : "R", surfaceName(w.surface));
    ImGui::ProgressBar(w.grounded ? std::min(n / 2.f, 1.f) : 0.f, {95.f * unit, 0}, label);
    ImGui::PopStyleColor();
  }
  {
    const float tf = 0.5f * (car.wheel(0).brakeTempC + car.wheel(1).brakeTempC);
    const float tr = 0.5f * (car.wheel(2).brakeTempC + car.wheel(3).brakeTempC);
    const float thHot = car.spec().carbonBrakes ? 850.f : 550.f;
    const float thWarm = car.spec().carbonBrakes ? 600.f : 350.f;
    const float tMax = std::max(tf, tr);
    const ImVec4 bc = tMax >= thHot ? ImVec4(0.95f, 0.25f, 0.2f, 1) : tMax >= thWarm ? ImVec4(0.95f, 0.75f, 0.2f, 1) : ImVec4(0.78f, 0.82f, 0.85f, 1);
    ImGui::TextColored(bc, "brakes %.0f / %.0f C", tf, tr);
    // the treads: blue below their window, amber over it, red well over; and what is left of them
    float worn = 0.f;
    for (int i = 0; i < 4; ++i) {
      const TyreHeatSpec& hs = car.spec().heat;
      const TyreHeat& h = car.wheel(i).heat;
      const ImVec4 c = h.treadC < hs.lowC ? ImVec4(0.45f, 0.7f, 1.f, 1) : h.treadC > hs.highC + 25.f ? ImVec4(0.95f, 0.25f, 0.2f, 1) : h.treadC > hs.highC ? ImVec4(0.95f, 0.75f, 0.2f, 1) : ImVec4(0.45f, 0.9f, 0.45f, 1);
      if (i) ImGui::SameLine();
      ImGui::TextColored(c, i == 3 ? "%.0f C" : i == 1 ? "%.0f  /" : "%.0f", h.treadC);
      worn = std::max(worn, h.wornMm / hs.depthMm);
    }
    // and their pressures, now: amber a fifth off what the setup wants hot, red two fifths
    for (int i = 0; i < 4; ++i) {
      const float off = std::fabs(car.wheel(i).pressureOff);
      const ImVec4 c = car.damage().flat(i) || off > 0.4f ? ImVec4(0.95f, 0.25f, 0.2f, 1) : off > 0.2f ? ImVec4(0.95f, 0.75f, 0.2f, 1) : ImVec4(0.45f, 0.9f, 0.45f, 1);
      if (i) ImGui::SameLine();
      ImGui::TextColored(c, i == 3 ? "%.2f bar" : i == 1 ? "%.2f  /" : "%.2f", car.wheel(i).pressureBar);
    }
    if (worn > 0.02f) ImGui::Text("most worn tyre: %.0f%% of its tread left", 100.f * (1.f - worn));
  }
  ImGui::End();
  ImGui::PopFont();
}

// what drives what, in a line: of the gamepad when that was last used, else of the keys. all: every one of them
std::string keysText(const Game& g, bool all) {
  std::string s;
  const auto add = [&](const std::string& with, const char* what) { if (!with.empty()) s += (s.empty() ? "" : "   ") + with + " " + what; };
  const auto two = [](Action a, Action b) { const std::string x = inputName(a), y = inputName(b); return x.empty() || y.empty() ? x + y : x + "/" + y; };
  using A = Action;
  if (gPadSeen) {
    const std::string l = inputName(A::SteerLeft), r = inputName(A::SteerRight);
    if (l.find(" stick left") == 1 && r == l.substr(0, 1) + " stick right") add(l.substr(0, 7), "steer"); else add(two(A::SteerLeft, A::SteerRight), "steer");
    add(inputName(A::Throttle), "throttle"); add(inputName(A::Brake), "brake"); }
  else if (gControls == 1) s = "QWER throttle   ASDF brake   M , . / steer   (two keys: between)";
  else if (gControls == 3) s = "mouse steers   QWER throttle   ASDF brake   (two keys: between)   left / right button, wheel gear   middle button handbrake";
  else if (gControls == 2) { s = "mouse steers   left button throttle   right button brake   wheel gear   middle button handbrake"; add(two(A::Throttle, A::Brake), "pedals too"); }
  else { add(two(A::SteerLeft, A::SteerRight), "steer"); add(inputName(A::Throttle), "throttle"); add(inputName(A::Brake), "brake"); }
  add(two(A::GearUp, A::GearDown), "gear (below N: reverse)");
  if (!all) {
    add(inputName(A::Camera), "view"); add(inputName(A::Reset), "back on the track"); add(gPadSeen ? "Start" : "Esc", "menu"); add(inputName(A::Details), "all the keys");
    return s;
  }
  add(inputName(A::Handbrake), "handbrake"); add(inputName(A::Clutch), "clutch");
  add(inputName(A::Traction), "traction"); add(inputName(A::Stability), "stability"); add(inputName(A::Camera), "view"); add(inputName(A::LookBack), "look back");
  add(inputName(A::Lamps), "dip lamps");
  if (g.challenge().empty() && !g.racing()) { add(inputName(A::Hour), "hour"); add(inputName(A::Weather), "weather"); add(inputName(A::Oil), "oil"); }
  add(inputName(A::Livery), "livery"); add(inputName(A::Blur), "blur"); add(inputName(A::Reset), "reset"); add(inputName(A::Restart), "start");
  add(inputName(A::Mixer), "mixer"); add(inputName(A::Photo), "photo"); add(inputName(A::Details), "details"); add(gPadSeen ? "Start" : "Esc", "menu");
  if (g.car().spec().lowRange > 0.f) {
    s += "\n";
    std::string road;
    std::swap(s, road);
    add(inputName(A::LowRange), "low range (at a walk)"); add(inputName(A::DiffLock), "locks");
    if (g.car().spec().winchN > 0.f) add(inputName(A::Winch), "winch");
    add(two(A::AirLess, A::AirMore), "tyres down / up (standing)");
    s = road + s;
  }
  return s;
}

// the keys, along the bottom, at `shown` of full strength; the fine scheme's as the keyboard reports them
void keysLine(const Game& g, const Hud& h, float shown, bool all) {
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, shown);
  ImGui::PushFont(h.face());
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos({12, io.DisplaySize.y - 12}, 0, {0, 1});
  ImGui::SetNextWindowBgAlpha(0.45f);
  ImGui::Begin("##keys", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs);
  ImGui::PushTextWrapPos(io.DisplaySize.x - 36.f - 200.f * h.scale());  // (the map has the corner)
  ImGui::TextUnformatted(keysText(g, all).c_str());
  ImGui::PopTextWrapPos();
  if (finePedals() && !gPadSeen) {
    // the keys the keyboard reports held, and where the pedals and wheel are
    const char* names[3][4] = {{"Q", "W", "E", "R"}, {"A", "S", "D", "F"}, {"M", ",", ".", "/"}};
    const bool* held[3] = {gFineSeen.throttle, gFineSeen.brake, gFineSeen.steer};
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y - 70.f), ImGuiCond_Always, ImVec2(0.5f, 1.f));
    ImGui::SetNextWindowBgAlpha(0.35f);
    ImGui::Begin("keys", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs);
    for (int r = 0; r < (mouseSteers() ? 2 : 3); ++r) {
      for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        ImGui::TextColored(held[r][i] ? ImVec4(1, 0.85f, 0.2f, 1) : ImVec4(0.45f, 0.45f, 0.45f, 1), "[%s]", names[r][i]);
      }
      ImGui::SameLine(150.f * h.scale());
      const float v = r == 0 ? g.input().throttle : r == 1 ? g.input().brake : 0.5f - 0.5f * g.driverSteer();
      ImGui::ProgressBar(v, ImVec2(160.f * h.scale(), 0), r == 0 ? "throttle" : r == 1 ? "brake" : "steering");
    }
    ImGui::End();
  }
  ImGui::End();
  ImGui::PopFont();
  ImGui::PopStyleVar();
}

// everything over the picture while driving; `since`: seconds since they left the menu
void hud(Hud& h, const Game& g, const es::Meters& m, bool showMixer, bool showDetails, float since, AudioShared& audio, bool audioOk) {
  h.setWheel(mouseSteers() && !gTouch, gMouse.at());
  h.setKmh(gKmh);
  h.setRestart(inputName(Action::Restart));
  h.draw(g, m);
  if (showDetails) details(g, m, h);
  const float shown = showDetails ? 1.f : std::clamp((kKeysFor - since) / 1.5f, 0.f, 1.f);
  if (shown > 0.01f && !gTouch) keysLine(g, h, shown, showDetails);
  if (gRestartHeld > 0.f && !gTouch) {
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const float k = h.scale(), w = 240.f * k, x = 0.5f * (ImGui::GetIO().DisplaySize.x - w), y = 0.62f * ImGui::GetIO().DisplaySize.y;
    d->AddRectFilled({x, y}, {x + w, y + 34.f * k}, IM_COL32(13, 15, 18, 190), 5.f * k);
    d->AddRectFilled({x, y + 29.f * k}, {x + w * std::min(gRestartHeld / kRestartHold, 1.f), y + 34.f * k}, IM_COL32(255, 176, 32, 255), 2.f * k);
    d->AddText(h.face(), 15.f * k, {x + 14.f * k, y + 7.f * k}, IM_COL32(235, 238, 240, 255), ("Hold " + inputName(Action::Restart) + " to start again").c_str());
  }
  ImGuiIO& io = ImGui::GetIO();
  if (!audioOk) ImGui::GetForegroundDrawList()->AddText(h.face(), 15.f * h.scale(), {24.f * h.scale(), io.DisplaySize.y - 70.f * h.scale()}, IM_COL32(255, 110, 90, 255), "no audio device");
  if (showMixer) {
    ImGui::SetNextWindowPos({io.DisplaySize.x - 12, 260.f * h.scale()}, ImGuiCond_FirstUseEver, {1, 0});
    ImGui::Begin("Layers");
    static es::LayerControl lc[es::kMaxLayers];
    for (int i = 0; i < es::Synth::layerCount(); ++i) {
      ImGui::PushID(i);
      bool ch = ImGui::Checkbox("mute", &lc[i].muted);
      ImGui::SameLine();
      ch |= ImGui::Checkbox("solo", &lc[i].solo);
      ImGui::SameLine();
      ImGui::Text("%-11s %5.0f us", es::Synth::layerName(i), m.layerMicros[i]);
      if (ch) audio.synth.setLayer(i, lc[i]);
      ImGui::PopID();
    }
    if (ImGui::SliderFloat("volume", &gVolume, 0.f, 1.f)) audio.synth.setMasterGain(gVolume);
    ImGui::End();
  }
}

// the cars on offer: every preset, with its body, drive and best lap
struct CarEntry {
  std::string path, stem, title, desc;
  std::string drives;  // how it drives (CarName.h)
  float best = 0;
  int help = 0;  // what it was driven with (LapDay)
  TimesToBeat toBeat;
};

const char* bodyName(const std::string& b) {
  if (b == "hatch") return "hot hatch";
  if (b == "muscle") return "muscle coupe";
  if (b == "supercar") return "mid-engined supercar";
  if (b == "saloon") return "sports saloon";
  if (b == "fastback") return "electric fastback";
  if (b == "roadster") return "roadster";
  if (b == "truck") return "V8 pickup";
  if (b == "trail") return "short 4x4";
  if (b == "formula") return "single-seater";
  if (b == "gt") return "grand tourer";
  if (b == "rally") return "rally saloon";
  return "coupe";
}

// a car's records on a circuit (the first circuit keeps the plain name it always had)
std::string recordPath(const std::string& dir, const std::string& stem, int track) {
  // (.b: since the roads are banked and the Forest stage rebuilt, 2026-12-21; earlier times stay in their own files.
  // .c: a stage since it runs from A to B, 2026-12-25)
  return dir + "/" + stem + (track > 0 ? "." + std::to_string(track) : std::string()) + (Track::layoutKind(track) == TrackKind::Rally ? ".c.lap" : ".b.lap");
}

// the times of day offered (local solar time, Daylight.h): morning, midday,
// afternoon, low evening sun, sunset, dusk, night
const float kHours[] = {6.f, 9.f, kDefaultHour, 17.f, 19.f, 20.f, 20.6f, 21.2f, 23.5f};
float nextHour(float h, int step) {
  const int n = int(sizeof(kHours) / sizeof(kHours[0]));
  int i = 0;
  for (int k = 0; k < n; ++k)
    if (std::fabs(kHours[k] - h) < std::fabs(kHours[i] - h)) i = k;
  return kHours[(i + step + n) % n];
}
const char* oilName(int o) {
  return o == 3 ? "raced on, oil dusted with cement" : o == 2 ? "raced on, oil down" : o == 1 ? "raced on: rubber on the line, crumbs and dust off it" : "green: little rubber down";
}
// a challenge's lap: kept apart from the car's record here, whose weather may have been another
std::string challengePath(const std::string& dir, const Challenge& c) { return dir + "/challenge." + challengeText(c, false) + ".lap"; }
// (one a day would pile up: the thirty last driven stay)
void forgetOldChallenges(const std::string& dir) {
  std::error_code ec;
  std::vector<std::pair<fs::file_time_type, fs::path>> all;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (const std::string n = e.path().filename().string(); n.rfind("challenge.", 0) == 0 && e.path().extension() == ".lap") all.push_back({e.last_write_time(ec), e.path()});
  std::sort(all.rbegin(), all.rend());
  for (size_t i = 30; i < all.size(); ++i) fs::remove(all[i].second, ec);
}
Challenge todaysChallenge() {
  // (ES_TODAY=2027-01-01: checks)
  int y = 0, m = 0, d = 0;
  if (const char* v = std::getenv("ES_TODAY"); v && std::sscanf(v, "%d-%d-%d", &y, &m, &d) == 3) return challengeOf(dayNumber(y, m, d));
  const std::time_t now = std::time(nullptr);
  const std::tm t = *std::localtime(&now);
  return challengeOf(dayNumber(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday));
}
// gives a link to whatever the system has for sharing: the clipboard, or a telephone's own sheet. What it did, in words
const char* giveLink(const std::string& code, const std::string& words) {
#if ES_WEB
  EM_ASM({ if (Module.giveLink) Module.giveLink(UTF8ToString($0), UTF8ToString($1), $2); }, code.c_str(), words.c_str(), gTouch ? 1 : 0);
  return gTouch ? "Send it to a friend" : "Link copied: send it to a friend";
#else
  (void)words;
  return SDL_SetClipboardText(("https://intake.chalkwalkmusic.com/play/?challenge=" + code).c_str()) ? "Link copied: send it to a friend" : "The clipboard would not take it";
#endif
}

const char* weatherName(int w, bool cold) {
  if (cold) return w == 1 ? "light snow" : w == 2 ? "snow" : "dry";
  return w == 3 ? "drying after rain" : w == 2 ? "raining" : w == 1 ? "rain starting" : "dry";
}
std::string fmtHour(float h) {
  char b[16];
  const int m = int(std::lround(h * 60.f)) % (24 * 60);
  std::snprintf(b, sizeof b, "%02d:%02d", m / 60, m % 60);
  return b;
}

constexpr int kPressSteps = 5;    // how far the tyre pressures can be set from the setup's: 0.5 bar
int gPressF = 0, gPressR = 0;     // (tenths of a bar)

// the menu's last choices: circuit, car, and each car's paint
struct Choices {
  int track = 0;
  float hour = kDefaultHour;  // time of day (Daylight.h)
  int weather = 0;            // 0 dry, 1 rain starting, 2 raining, 3 drying (Game::setWeather)
  int oil = 0;                // oil on the track (Game::setOil): 0 clean .. 3 oil dusted
  int gears = 0;              // touch: 0 they change by themselves, 1 the player's
  int line = 0, steerHelp = 0, autoGears = 0;  // help: 1 on (a newcomer starts with the line and the gears)
  int controls = 0;           // 0 arrows (W/S), 1 fine keys (FineKeys.h)
  int race = 0;               // 0 time trial alone; else a race against kFieldSizes[race] cars
  int voice = 0;              // the co-driver on a stage: 0 heard and shown, 1 shown only
  int trailRace = 0;          // on a 4x4 course: 0 alone, 1 a race against the clock
  int level = 1;              // the field's level (Field.h): 0 novice, 1 amateur, 2 club, 3 pro
  int damage = 0;             // 0 damage on, 1 off
  int quality = kNormalQuality;  // Render.h qualities()
  int pressF = 0, pressR = 0;  // tyre pressures, tenths of a bar over the setup's
  int livery = 0;             // racing liveries: 0 in races and on rally stages, 1 always, 2 never, 3 the numbers alone, always, 4 in races only
  int number = 7;             // the player's
  int adverts = 1;            // how many adverts the player's race paint carries: 0 a few, 1 some, 2 covered (Livery.h)
  int blur = 1;               // motion blur (on unless switched off: the owner, 2026-12-27)
  int head = 0;               // the head in the cockpit view: 0 natural, 1 gentle, 2 still
  int view = 0;               // to drive from (CameraMode): 0 behind, 1 the seat, 2 over the bonnet, 4 behind and looking into the bend
  int alone = 0;              // left alone at the menu: 0 a race to watch, 1 the same in silence, 2 nothing
  int wasd = 0;               // with controls 0: 1 last driven with W A S D, 0 with the arrows
  int laps = 0;               // of a race: 0 as its kind has them (raceLaps)
  int others = 3, grid = 0;   // a plain race: how many opponents; 0 from the back, 1 the middle, 2 pole
  float pace = 0;             // the player's in their last races, against the reference driver's (RaceEnd.h); 0: not known
  int volume = 30;            // hundredths
  int mouseReach = 1, mouseCentring = 0;  // MouseSteer.h
  int kmh = -1;               // speeds: 0 mph, 1 km/h, -1 as the player's country has them
  int full = 0;               // the whole screen
  int regen = 2;              // an electric car's lift-off regeneration (RaceInput::regen)
  int setup = 0;              // the car's setup (CarStyle.h Setup): 0 stock, 1 track, 2 rally, 3 drift
  std::string car;
  std::map<std::string, int> paint;
};
// what a challenge settles; the rest (view, help, controls, paint) stays the player's
void challengeChoices(Choices& to, const Challenge& c) {
  to.track = c.track; to.car = c.car; to.setup = c.setup; to.hour = c.hour; to.weather = c.weather;
  to.oil = to.pressF = to.pressR = to.race = to.trailRace = to.damage = 0;
}
Choices loadChoices(const std::string& dir) {
  Choices c;
  std::ifstream f(dir + "/choices.txt");
  std::string key;
  while (f >> key) {
    if (key == "track") f >> c.track;
    else if (key == "car") f >> c.car;
    else if (key == "livery") f >> c.livery;
    else if (key == "number") f >> c.number;
    else if (key == "adverts") f >> c.adverts;
    else if (key == "motionblur") f >> c.blur;
    else if (key == "head") f >> c.head;
    else if (key == "regen") f >> c.regen;
    else if (key == "view") f >> c.view;
    else if (key == "alone") f >> c.alone;
    else if (key == "hour") f >> c.hour;
    else if (key == "weather") f >> c.weather;
    else if (key == "oil") f >> c.oil;
    else if (key == "controls") f >> c.controls;
    else if (key == "wasd") f >> c.wasd;
    else if (key == "volume") f >> c.volume;
    else if (key == "mouse") f >> c.mouseReach >> c.mouseCentring;
    else if (key == "kmh") f >> c.kmh;
    else if (key == "laps") f >> c.laps;
    else if (key == "others") f >> c.others;
    else if (key == "grid") f >> c.grid;
    else if (key == "pace") f >> c.pace;
    else if (key == "full") f >> c.full;
    else if (key == "gears") f >> c.gears;
    else if (key == "help") f >> c.line >> c.steerHelp >> c.autoGears;
    else if (key == "race") f >> c.race;
    else if (key == "voice") f >> c.voice;
    else if (key == "trailrace") f >> c.trailRace;
    else if (key == "level") { f >> c.level; ++c.level; }  // (saved when there were three: today's novice is a tier below them)
    else if (key == "drivers") f >> c.level;
    else if (key == "setup") f >> c.setup;
    else if (key == "pressures") f >> c.pressF >> c.pressR;
    else if (key == "damage") f >> c.damage;
    else if (key == "quality") f >> c.quality;
    else if (key == "paint") { std::string stem; int i = 0; f >> stem >> i; c.paint[stem] = i; }
    else std::getline(f, key);  // (and "blur", saved as off by everyone while that was the default)
  }
  c.track = std::clamp(c.track, 0, Track::layouts() - 1);
  c.voice = std::clamp(c.voice, 0, 1);
  c.setup = std::clamp(c.setup, 0, kSetups - 1);
  c.livery = std::clamp(c.livery, 0, 4);
  c.adverts = std::clamp(c.adverts, 0, 2);
  c.head = std::clamp(c.head, 0, 2);
  if (c.view != int(CameraMode::Follow)) c.view = std::clamp(c.view, 0, 2);
  c.alone = std::clamp(c.alone, 0, 2);
  c.number = std::clamp(c.number, 1, 99);
  // (from a later version, or damaged: never past the end of what this one has)
  if (!(c.hour >= 0.f && c.hour < 24.f)) c.hour = kDefaultHour;
  c.weather = std::clamp(c.weather, 0, 3);
  c.oil = std::clamp(c.oil, 0, 3);
  c.controls = std::clamp(c.controls, 0, kControls - 1);
  c.volume = std::clamp(c.volume, 0, 100);
  c.mouseReach = std::clamp(c.mouseReach, 0, 2);
  c.mouseCentring = std::clamp(c.mouseCentring, 0, 2);
  c.kmh = std::clamp(c.kmh, -1, 1);
  c.race = std::clamp(c.race, 0, kRaceKinds - 1);
  if (c.race == 2) { c.race = 1; c.others = 7; }  // (it was a kind of its own: seven opponents)
  c.laps = std::clamp(c.laps, 0, 50);
  c.others = std::clamp(c.others, 1, 7);
  c.grid = std::clamp(c.grid, 0, 2);
  if (!(c.pace > 0.5f && c.pace < 3.f)) c.pace = 0.f;
  c.level = std::clamp(c.level, 0, kFieldLevels - 1);
  c.regen = std::clamp(c.regen, 0, kOnePedal);
  for (int* v : {&c.gears, &c.line, &c.steerHelp, &c.autoGears, &c.trailRace, &c.damage, &c.blur, &c.wasd, &c.full}) *v = std::clamp(*v, 0, 1);
  c.pressF = std::clamp(c.pressF, -kPressSteps, kPressSteps);
  c.pressR = std::clamp(c.pressR, -kPressSteps, kPressSteps);
  return c;
}
void saveChoices(const std::string& dir, const Choices& c) {
  if (dir.empty()) return;
  std::ofstream f(dir + "/choices.tmp");
  f << "track " << c.track << "\ncar " << c.car << "\nhour " << c.hour << "\nweather " << c.weather << "\noil " << c.oil << "\ncontrols " << c.controls << "\nhelp " << c.line << " " << c.steerHelp << " " << c.autoGears << "\ngears " << c.gears << "\nrace " << c.race << "\nvoice " << c.voice << "\ntrailrace " << c.trailRace << "\ndrivers " << c.level << "\nsetup " << c.setup << "\npressures " << c.pressF << " " << c.pressR << "\ndamage " << c.damage << "\nquality " << c.quality << "\n";
  f << "laps " << c.laps << "\nothers " << c.others << "\ngrid " << c.grid << "\npace " << c.pace << "\n";
  f << "livery " << c.livery << "\nnumber " << c.number << "\nadverts " << c.adverts << "\nmotionblur " << c.blur << "\nhead " << c.head << "\nregen " << c.regen << "\nview " << c.view << "\nalone " << c.alone << "\nwasd " << c.wasd << "\nvolume " << c.volume << "\nmouse " << c.mouseReach << " " << c.mouseCentring << "\nkmh " << c.kmh << "\nfull " << c.full << "\n";
  for (const auto& [stem, i] : c.paint) f << "paint " << stem << " " << i << "\n";
  f.close();  // (then in place of the last at one stroke: never half a file)
  std::error_code ec;
  if (f) fs::rename(dir + "/choices.tmp", dir + "/choices.txt", ec);
}

// where best laps are kept: $XDG_DATA_HOME/cold-intake, else ~/.local/share/cold-intake
std::string recordsDirectory() {
  std::string base;
  if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) base = x;
#ifdef _WIN32
  else if (const char* a = std::getenv("LOCALAPPDATA"); a && *a) base = a;
#endif
  else if (const char* h = std::getenv("HOME"); h && *h) base = std::string(h) + "/.local/share";
  else return {};
  return dataFolder(base);
}

std::shared_ptr<es::CarConfig> loadPreset(const std::string& path) {
  std::ifstream f(path);
  if (!f) { std::fprintf(stderr, "can't open %s\n", path.c_str()); return nullptr; }
  std::stringstream ss;
  ss << f.rdbuf();
  std::string err;
  auto cfg = es::parseConfig(ss.str(), &err);
  if (!cfg) { std::fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str()); return nullptr; }
  return std::make_shared<es::CarConfig>(*cfg);
}

// reference laps for the handicap race (Field.h referenceLap): each car's
// standing and flying laps on a circuit, timed by the computer driver in the
// background (4 threads) and kept in the records folder. Those of the cars the
// game comes with are shipped (assets/reference_laps.txt, by es-race-laps), so
// this times only cars added since. kVersion goes up whenever the driver or the
// physics change enough to move them.
class References {
 public:
  static constexpr int kVersion = 7;  // (2: loose-surface tyres, rally setups on a stage; 3: tyre pressure; 4: firmer braking; 5: the hatch's gears; 6: five more cars' gears; 7: the racing line)
  explicit References(std::string dir) : dir_(std::move(dir)) {
    std::ifstream f(assetDir() + "/reference_laps.txt");
    for (std::string line; std::getline(f, line);) {
      std::istringstream is(line);
      int track = 0;
      std::string stem;
      ReferenceLap r;
      if (is >> track >> stem >> r.standing >> r.flying && r.flying > 0.f) have_[keyOf(stem, track)] = r;
    }
  }
  ~References() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
  }
  // time every car on this circuit that has no reference yet
  void want(int track, const std::vector<CarEntry>& cars) {
    std::vector<Job> jobs;
    {
      std::lock_guard<std::mutex> l(m_);
      for (const CarEntry& c : cars) {
        const std::string key = keyOf(c.stem, track);
        if (have_.count(key) || queued_.count(key)) continue;
        ReferenceLap r;
        if (load(c.stem, track, r)) { have_[key] = r; continue; }
        queued_.insert(key);
        jobs.push_back({c.stem, c.path, track});
      }
    }
    if (jobs.empty()) return;
    if (worker_.joinable()) worker_.join();  // (an earlier batch; it is short or done)
    worker_ = Worker([this, jobs]() { run(jobs); });
  }
  int pending() const {
    std::lock_guard<std::mutex> l(m_);
    return int(queued_.size());
  }
  void wait() {
    if (worker_.joinable()) worker_.join();
  }
  bool get(const std::string& stem, int track, ReferenceLap& r) const {
    std::lock_guard<std::mutex> l(m_);
    auto it = have_.find(keyOf(stem, track));
    if (it == have_.end()) return false;
    r = it->second;
    return true;
  }

 private:
  struct Job { std::string stem, path; int track; };
  static std::string keyOf(const std::string& stem, int track) { return stem + "@" + std::to_string(track); }
  std::string file(const std::string& stem, int track) const {
    return dir_ + "/reference_" + stem + "_" + std::to_string(track) + ".txt";
  }
  bool load(const std::string& stem, int track, ReferenceLap& r) const {
    if (dir_.empty()) return false;
    std::ifstream f(file(stem, track));
    int v = 0;
    return f >> v >> r.standing >> r.flying && v == kVersion && r.flying > 0.f;
  }
  void run(std::vector<Job> jobs) {
    std::atomic<size_t> next{0};
    auto one = [&]() {
      for (size_t i = next++; i < jobs.size() && !stop_; i = next++) {
        const Job& j = jobs[i];
        const Track t = Track::layout(j.track);
        const auto cfg = loadPreset(j.path);
        ReferenceLap r;
        if (cfg) r = referenceLap(t, *cfg, j.stem);
        std::lock_guard<std::mutex> l(m_);
        queued_.erase(keyOf(j.stem, j.track));
        if (r.flying <= 0.f) continue;
        have_[keyOf(j.stem, j.track)] = r;
        if (!dir_.empty()) {
          std::ofstream f(file(j.stem, j.track));
          f << kVersion << " " << r.standing << " " << r.flying << "\n";
        }
      }
    };
    std::vector<Worker> pool;
    for (int k = 0; k < 4; ++k) pool.emplace_back(one);  // (the workspace's limit of 4)
    for (auto& t : pool) t.join();
  }
  std::string dir_;
  mutable std::mutex m_;
  std::map<std::string, ReferenceLap> have_;
  std::set<std::string> queued_;
  Worker worker_;
  std::atomic<bool> stop_{false};
};

// the times to beat in this car here (Medals.h). On a 4x4 course gold is the computer driver's time (assets/trail_times.txt), in its quicker setup
TimesToBeat toBeatHere(int track, const std::string& stem) {
  static const std::vector<std::string> lines = [] {
    std::vector<std::string> all;
    std::ifstream f(assetDir() + "/trail_times.txt");
    for (std::string l; std::getline(f, l);) all.push_back(l);
    return all;
  }();
  TimesToBeat t = timesToBeat(assetDir() + "/times_to_beat.txt", track, stem);
  for (const std::string& line : lines) {
    std::istringstream is(line);
    int k = 0, setup = 0;
    std::string car;
    float s = 0.f;
    if (is >> k >> car >> setup >> s && k == track && car == stem && (t.gold <= 0.f || s < t.gold)) t.gold = s;
  }
  return t;
}

// the cars the computer drivers get round a 4x4 course in, and the setup each does it with
std::vector<Field::TrailEntrant> trailEntrants(int track) {
  std::vector<Field::TrailEntrant> out;
  std::ifstream f(assetDir() + "/trail_times.txt");
  for (std::string line; std::getline(f, line);) {
    std::istringstream is(line);
    int k = 0, s = 0;
    std::string car;
    if (!(is >> k >> car >> s) || k != track || s != int(Setup::Rally)) continue;
    if (const auto c = loadPreset(presetDir() + "/" + car + ".json")) out.push_back({car, *c, Setup(s)});
  }
  return out;
}

// a surface as the sound's layers number them (es::TyreContact)
int soundSurface(SurfaceType s) {
  return s == SurfaceType::Tarmac || s == SurfaceType::Painted ? 0 : s == SurfaceType::Rock ? 8 : s == SurfaceType::Sand ? 6 : s == SurfaceType::Mud ? 7 : s == SurfaceType::Kerb ? 1 : (s == SurfaceType::Snow || s == SurfaceType::DeepSnow) ? 5 : (s == SurfaceType::Gravel || s == SurfaceType::Dirt) ? 3 : s == SurfaceType::Bonded ? 4 : 2;
}

// a car's tyres as the sound's layers take them
void tyresHeard(const RaceCar& car, es::TyreContact out[4]) {
  for (int i = 0; i < 4; ++i) {
    const WheelState& w = car.wheel(i);
    es::TyreContact& t = out[i];
    t.slipSpeed = w.f.slipSpeed; t.slipRatio = w.f.slipRatio; t.slipAngle = w.f.slipAngle;
    t.load = w.grounded ? w.load : 0.f;
    t.rollSpeed = std::fabs(car.speedMs());
    t.surface = soundSurface(w.surface);
    t.wet = std::min(car.wheelWetness(i), 1.f);
    t.stirW = w.stirW;
    t.thick = w.bog > w.water ? 1.f : 0.f;
    const Surface& under = surface(w.surface);
    t.ridgeHeight = w.surface == SurfaceType::Kerb ? under.bumpAmp : 0.f;
    t.ridgePitch = under.bumpPitch;
  }
}

// (the menu's sections and what each choice is now; what changes one: main's `change`)
// the picture as it stands in the window's own buffer
void writePpm(const char* path, int w, int h) {
  std::vector<unsigned char> px(size_t(w) * h * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  if (FILE* o = std::fopen(path, "wb")) {
    std::fprintf(o, "P6 %d %d 255\n", w, h);
    for (int y = h - 1; y >= 0; --y) std::fwrite(&px[size_t(y) * w * 3], 1, size_t(w) * 3, o);
    std::fclose(o);
  }
}

// photo mode: the picture as it stands, before anything is drawn over it. Into the player's pictures; a browser downloads it. What to tell them
std::string savePhoto(int w, int h) {
  std::vector<unsigned char> px(size_t(w) * h * 3), png;
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
#if ES_WEB
  std::vector<unsigned char> four(size_t(w) * h * 4);  // (a browser reads four or none)
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, four.data());
  for (size_t i = 0; i < size_t(w) * h; ++i) std::copy(&four[4 * i], &four[4 * i] + 3, &px[3 * i]);
#else
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
#endif
  png = pngOf(px, w, h);
  char name[64];
  const std::time_t t = std::time(nullptr);
  std::strftime(name, sizeof name, "Cold Intake %Y-%m-%d %H.%M.%S.png", std::localtime(&t));
  if (png.empty()) return "The picture could not be made";
#if ES_WEB
  EM_ASM({
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([HEAPU8.slice($0, $0 + $1)], { type: 'image/png' }));
    a.download = UTF8ToString($2);
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  }, png.data(), int(png.size()), name);
  return "Downloaded: " + std::string(name);
#else
  const char* own = SDL_getenv("ES_PHOTOS");  // (checks: a folder of their own)
  const char* pictures = own ? own : SDL_GetUserFolder(SDL_FOLDER_PICTURES);
  const fs::path dir = own ? fs::path(own) : pictures ? fs::path(pictures) / "Cold Intake" : fs::path(recordsDirectory()) / "photos";
  std::error_code ec;
  fs::create_directories(dir, ec);
  fs::path to = dir / name;
  for (int i = 2; fs::exists(to, ec); ++i) to = dir / (std::string(name, std::strlen(name) - 4) + " " + std::to_string(i) + ".png");
  std::ofstream f(to, std::ios::binary);
  f.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
  f.close();
  return f ? "Saved: " + to.string() : "Could not write " + to.string();
#endif
}

// whether how good the others are is the player's to choose: not alone, nor where the kind of race says who they are
bool levelChosen() { return gRace != 0 && gRace != kTrailRace && gRace < kMixedRace; }

std::vector<MenuGroup> menuGroups(const std::vector<CarEntry>& cars, int sel, int track, int paint, float hour, int weather, int oil, std::string& note) {
  char b[96];
  auto upper = [](std::string s) { if (!s.empty()) s[0] = char(std::toupper(s[0])); return s; };
  const TyrePressureSpec ps = withSetup(raceSpecFor(cars[size_t(sel)].stem), Setup(gSetup)).pressure;
  std::snprintf(b, sizeof b, "%.2f bar cold (setup's %.2f)", ps.coldBar + 0.1f * gPressF, ps.coldBar);
  const std::string front = b;
  std::snprintf(b, sizeof b, "%.2f bar cold (setup's %.2f)", ps.coldBar + 0.1f * gPressR, ps.coldBar);
  const std::string rear = b;
  const std::string livery = gLivery == 0 ? "In races and on stages" : gLivery == 4 ? "In races only" : gLivery == 1 ? "Always" : gLivery == 3 ? "Number only" : "Off";
  std::string race = Track::layoutRaced(track) ? "Time trial, alone" : "Alone, against the clock", drivers = upper(fieldLevelName(gLevel));
  if (gRace == 0) drivers = "None: you drive alone (set by Race)";
  else if (gRace == kTrailRace) { race = "Three others, sent off 15 s apart: the best time wins"; drivers = "Novice, amateur and pro, in cars that can; you go last"; }
  else if (gRace == kMixedRace) { std::snprintf(b, sizeof b, "%d laps, four others", raceLaps(gRace)); race = b; drivers = "One of each: pro on pole, you last"; }
  else if (gRace == kReverseRace) { std::snprintf(b, sizeof b, "%d laps, four others, reversed grid", raceLaps(gRace)); race = b; drivers = "One of each: novice on pole, you last"; }
  else if (gRace == kTrafficRace) { std::snprintf(b, sizeof b, "%d laps, seven others, reversed grid", raceLaps(gRace)); race = b; drivers = "Two of each and one pro: novices first, you last"; }
  else { std::snprintf(b, sizeof b, gRace == 3 ? "%d laps, handicap, %d other cars" : "%d laps, %d others", raceLaps(gRace), fieldSize(gRace)); race = b; }
  if (levelChosen() && gPace > 0.f) {
    const FieldLevel own = levelAt(gPace);
    drivers += int(own) == gLevel ? "   (about your pace)" : std::string("   (your own pace is nearer ") + (own == FieldLevel::Amateur ? "an " : "a ") + fieldLevelName(int(own)) + "'s)";
  }
  if (gRace == 3 && gRefsPending > 0) { std::snprintf(b, sizeof b, "Timing reference laps: %d to go", gRefsPending); note = b; }
  std::vector<MenuGroup> all{
      {"TRACK", {{"Tab", "Circuit", Track::layoutName(track)}, {"H", "Time", fmtHour(hour)}, {"K", "Weather", upper(weatherName(weather, Track::layoutCover(track) == Cover::Snow))}, {"O", "Surface", upper(oilName(oil))}}},
      {"CAR", {{"Car", "Car", cars[size_t(sel)].title}, {"Paint", "Paint", upper(paints()[size_t(paint)].name)}, {"N", "Livery", livery}, {"B", "Number", std::to_string(gNumber)},
               {"A", "Adverts", gAdverts == 0 ? "A few" : gAdverts == 1 ? "Some" : "Covered in them"},
               {"U", "Setup", gSetup == 1 ? "Track: stiff, low, semi-slicks, limited-slip" : gSetup == 3 ? (setupFits(raceSpecFor(cars[size_t(sel)].stem), Setup::Drift) ? "Drift: 55 degrees of lock, rear drive, locked diff, hard rears" : "Stock (this car cannot be set up to drift)") : gSetup == 2 ? !Track::layoutRaced(track) ? "Off road: lifted and soft; four-wheel drive for the pickup; low range (V) and locks (L)" : "Rally: long travel, gravel tyres, limited-slip, lamp pod at night" : "Stock, as from the factory"},
               {"12", "Front tyres", front}, {"34", "Rear tyres", rear}}},
      {"RACE", {{"P", "Race", race}, {"I", "Drivers", drivers, !levelChosen()}, {"D", "Damage", gDamage == 1 ? "Off" : "On"},
                {"G", "Line", gLine ? "On the road: green go, amber lift, red brake" : "None"}, {"T", "Steering", gSteerHelp ? "Helped along the road" : "Yours alone"},
                {"J", "Gears", (gTouch ? gGears == 0 : gAutoGears == 1) ? "Change by themselves" : "Yours to change"}}},
      {"SETTINGS", {{"L", "Controls", gControls == 1 ? "Fine keys: QWER, ASDF, M , . /" : gControls == 2 ? "Mouse: buttons go and stop, wheel for gears" : gControls == 3 ? "Mouse, pedals on QWER and ASDF" : gWasd ? "W A S D, gears on E and Q (or the arrows: just press one)" : "Arrows, gears on A and Z (or W A S D: just press W, S or D)"},
                    {"M", "Keys", gBind == Bindings() ? "As they came: choose your own" : "Your own"},
                    {"V", "Graphics", upper(qualities()[size_t(gQuality)].name)}, {"X", "Motion blur", !gBlur ? "Off" : qualities()[size_t(gQuality)].blur ? "On" : "On, but not at this quality"},
                    {"E", "Head", gHead == 0 ? "Natural: sways, looks into turns, dazed by a crash (from the seat)" : gHead == 1 ? "Gentle: half as much" : "Still"},
                    {"C", "Co-driver", gVoice == 1 ? "Shown only" : "Reads the stage out"},
                    {"S", "Left alone", gAlone == 0 ? "Shows a race, with its sound" : gAlone == 1 ? "Shows a race in silence" : "Stays at the menu"}}}};
  if (gRace > 0 && gRace != kTrailRace) {
    auto& r = all[2].rows;
    std::vector<MenuChoice> more{{"Laps", "Laps", std::to_string(raceLaps(gRace))}};
    if (gRace == 1) {
      more.push_back({"Others", "Opponents", std::to_string(gOthers)});
      more.push_back({"Grid", "You start", gGrid == 0 ? "At the back" : gGrid == 1 ? "In the middle" : "On pole"});
    }
    r.insert(r.begin() + 1, more.begin(), more.end());
  }
  auto& rows = all.back().rows;
  if (gTouch) rows.erase(rows.begin() + 1);  // (thumbs have no keys)
  else if (mouseSteers()) {
    static const char* const reach[] = {"Short: a small movement is full lock", "Medium", "Long: finer, and further to go"};
    static const char* const back[] = {"Off: the wheel stays where it is put", "Light: it eases back as the car rolls", "Firm: it comes back as the car rolls"};
    rows.insert(rows.begin() + 2, {{"Reach", "Mouse's reach", reach[gMouse.reach]}, {"Centring", "Self-centring", back[gMouse.centring]}});
  }
  rows.insert(rows.begin(), {"Volume", "Volume", std::to_string(int(std::lround(100.f * gVolume))) + " %"});
  if (!ES_WEB && !gTouch) rows.push_back({"Full", "Screen", gFull ? "The whole of it (F11)" : "A window (F11: the whole screen)"});
  rows.push_back({"Speeds", "Speeds", gKmh ? "km/h" : "mph"});
  return all;
}

void menu(Hud& h, const std::vector<CarEntry>& cars, int sel, const std::vector<MenuGroup>& groups, const MenuWalk& walk, std::string note, bool audioOk) {
  std::vector<MenuCar> list;
  for (const CarEntry& c : cars) list.push_back({c.title, c.desc, c.best, c.toBeat.earned(c.best)});
  if (const TimesToBeat& t = cars[size_t(sel)].toBeat; note.empty() && gRace == 0 && t.gold > 0.f)
    note = "To beat here in this car: bronze " + fmtTime(t.of(Medal::Bronze)) + ", silver " + fmtTime(t.of(Medal::Silver)) + ", gold " + fmtTime(t.gold);
  if (const CarEntry& c = cars[size_t(sel)]; c.help && c.best > 0.f && gRace == 0) {
    std::string with;
    for (const auto& [bit, what] : {std::pair{LapDay::kLine, "the line"}, std::pair{LapDay::kSteering, "steering help"}, std::pair{LapDay::kGears, "automatic gears"}, std::pair{LapDay::kHeld, "the clock held while the computer lagged"}})
      if (c.help & bit) with += (with.empty() ? "" : ", ") + std::string(what);
    note += (note.empty() ? "" : ".   ") + ("Your best was with " + with);
  }
  if (note.empty() || (walk.page() < int(groups.size()) && groups[size_t(walk.page())].title == "CAR" && walk.row() <= 0 && note.compare(0, 7, "To beat") == 0))
    if (const std::string& d = cars[size_t(sel)].drives; !d.empty()) note = d;
  if (!audioOk) note = "No audio device";
  if (gTouch) h.touchMenu(list, sel, groups, walk, note, gGears == 0);
  else h.menu(gRace == 0 ? "Time trial" : gRace == 3 ? "Handicap race" : "Race", list, sel, groups, walk, note);
}

// The game cannot start: said on the terminal, and in a window for whoever began it with a click (not in a check's run)
int giveUp(const std::string& why) {
  std::fprintf(stderr, "%s\n", why.c_str());
  if (!ES_WEB && !std::getenv("ES_SCREENSHOT") && !std::getenv("ES_VIDEO")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Cold Intake cannot start", why.c_str(), nullptr);
  return 1;
}

}  // namespace

#if ES_WEB
// what the start needs of the circuit, a part at a time ahead of main, so that the page can say how far it is; 0 when there is no more
extern "C" EMSCRIPTEN_KEEPALIVE int es_warm(int step) {
  const std::string dir = recordsDirectory();
  int k = dir.empty() ? 0 : loadChoices(dir).track;
  if (const char* v = std::getenv("ES_TRACK")) k = std::atoi(v);
  if (const char* v = std::getenv("ES_CHALLENGE")) if (const auto c = challengeFrom(v)) k = c->track;
  k = std::clamp(k, 0, Track::layouts() - 1);
  if (step == 0) Track::layout(k);
  else if (step == 1) laidOut(k);
  else { obstaclesFor(k); crowdFor(k); }
  return step < 2;
}
// the file of the car the game will start with
extern "C" EMSCRIPTEN_KEEPALIVE const char* es_first_car() {
  static std::string path;
  const std::string dir = recordsDirectory();
  std::string car = dir.empty() ? std::string() : loadChoices(dir).car;
  if (const char* v = std::getenv("ES_CHALLENGE")) if (const auto c = challengeFrom(v)) car = c->car;
  path = carDir() + "/" + carStyleFor(car.empty() ? "flat4_turbo_unequal" : car).model;
  return path.c_str();
}
#endif

int main(int argc, char** argv) {
  if (!ES_WEB) findData(SDL_GetBasePath());
  // the cars: every preset in presets/ (a path on the command line goes
  // straight to driving it)
  std::vector<CarEntry> cars;
  {
    std::vector<std::string> paths;
    for (const auto& e : fs::directory_iterator(presetDir()))
      if (e.path().extension() == ".json") paths.push_back(e.path().string());
    std::sort(paths.begin(), paths.end());
    const Track flat = Track::flat();
    for (const auto& p : paths) {
      auto cfg = loadPreset(p);
      if (!cfg) continue;
      CarEntry c;
      c.path = p;
      c.stem = fs::path(p).stem().string();
      const CarName* const called = carName(c.stem);
      c.title = called ? std::string(called->make) + " " + called->model + ", " + called->engine : cfg->name;
      if (called) c.drives = called->drives;
      const RaceCarSpec spec = raceSpecFor(c.stem);
      c.desc = std::string(bodyName(carStyleFor(c.stem).body)) + ", " +
               (spec.partTime ? "4WD" : spec.drive == Drive::All ? "AWD" : spec.drive == Drive::Front ? "FWD" : "RWD");
      char size[48];
      std::snprintf(size, sizeof size, ", %.0f kg, %.0f hp", double(spec.mass), double(RaceCar(spec, cfg->engine, cfg->car, flat, cfg->turbo).peakPowerW()) / 745.7);
      c.desc += size;
      cars.push_back(c);
    }
  }
  const std::string recordsDir = recordsDirectory();
  const std::string keysFile = recordsDir.empty() ? std::string() : recordsDir + "/keys.txt";
  if (std::ifstream f(keysFile); f) gBind.load(f);
  // the page where keys and buttons are set
  constexpr int kSetRows = kActions + 3;  // (and the stick's dead zone, its middle, and all as it came)
  bool setting = false, asked = false;    // it is open; the next key or button is the one
  int setRow = 0, setCol = 0;
  std::string setSaid;
  std::array<bool, 2 * pad::kAxes> axisHeld{};  // pushed since before it was asked for: not an answer
  std::array<bool, kActions> axisWas{};
  Choices choices = recordsDir.empty() ? Choices{} : loadChoices(recordsDir);
  std::optional<Challenge> challenge;  // being driven (what it settles stands in `choices`, the player's own in ownChoices)
  std::optional<Challenge> sent;       // a friend's, that the game was opened with
  std::optional<Choices> ownChoices;  // the player's, while quick play's are in use: those are never saved
  auto keep = [&]() { if (!ownChoices) saveChoices(recordsDir, choices); };
  // (someone here for the first time: the line, and gears that change by themselves)
  if (recordsDir.empty() || !fs::exists(recordsDir + "/choices.txt")) choices.line = choices.autoGears = 1;
  // (a telephone starts at the lightest quality; what is chosen there afterwards stays)
  if (std::getenv("ES_PHONE") && (recordsDir.empty() || !fs::exists(recordsDir + "/choices.txt"))) choices.quality = 0;
  if (const char* v = std::getenv("ES_HOUR")) choices.hour = float(std::atof(v));
  if (const char* v = std::getenv("ES_WEATHER")) choices.weather = std::clamp(std::atoi(v), 0, 3);
  if (const char* v = std::getenv("ES_OIL")) choices.oil = std::clamp(std::atoi(v), 0, 3);
  if (const char* v = std::getenv("ES_CONTROLS")) choices.controls = std::clamp(std::atoi(v), 0, kControls - 1);
  if (const char* v = std::getenv("ES_RACE")) choices.race = std::clamp(std::atoi(v), 0, kRaceKinds - 1);
  if (const char* v = std::getenv("ES_LEVEL")) choices.level = std::clamp(std::atoi(v), 0, kFieldLevels - 1);
  if (const char* v = std::getenv("ES_RACE")) choices.trailRace = std::atoi(v) > 0 ? 1 : 0;
  choices.race = std::clamp(choices.race, 0, kRaceKinds - 1);
  gVoice = choices.voice;
  // a circuit chosen in the menu and not yet brought (selectTrack); -1: none. choices.track is always the one that stands
  int wanted = -1;
  auto aimed = [&]() { return wanted >= 0 ? wanted : choices.track; };
  auto land = [&]() { if (wanted >= 0) choices.track = std::exchange(wanted, -1); };
  auto raceHere = [&]() { return Track::layoutRaced(aimed()) ? choices.race : choices.trailRace ? kTrailRace : 0; };
  gRace = raceHere();
  gLevel = choices.level = std::clamp(choices.level, 0, kFieldLevels - 1);
  gSetup = choices.setup;
  gLaps = choices.laps; gOthers = choices.others; gGrid = choices.grid; gPace = choices.pace;
  if (const char* v = std::getenv("ES_LIVERY")) choices.livery = std::clamp(std::atoi(v), 0, 4);
  if (const char* v = std::getenv("ES_NUMBER")) choices.number = std::clamp(std::atoi(v), 1, 99);
  if (const char* v = std::getenv("ES_ADVERTS")) choices.adverts = std::clamp(std::atoi(v), 0, 2);
  if (std::getenv("ES_SCREENSHOT")) choices.blur = 0;  // stills are sharp unless asked for
  if (const char* v = std::getenv("ES_BLUR")) choices.blur = std::atoi(v) != 0;
  gBlur = choices.blur;
  if (const char* v = std::getenv("ES_HEAD")) choices.head = std::clamp(std::atoi(v), 0, 2);
  gHead = choices.head;
  gLivery = choices.livery;
  gAdverts = choices.adverts;
  gNumber = choices.number;
  if (const char* v = std::getenv("ES_PRESSURE"); v && std::sscanf(v, "%d,%d", &choices.pressF, &choices.pressR) == 2) {
    choices.pressF = std::clamp(choices.pressF, -kPressSteps, kPressSteps);
    choices.pressR = std::clamp(choices.pressR, -kPressSteps, kPressSteps);
  }
  gPressF = choices.pressF; gPressR = choices.pressR;
  gDamage = choices.damage = std::clamp(choices.damage, 0, 1);
  gControls = std::clamp(choices.controls, 0, kControls - 1);
  gGears = choices.gears = std::clamp(choices.gears, 0, 1);
  if (const char* v = std::getenv("ES_HELP")) std::sscanf(v, "%d,%d,%d", &choices.line, &choices.steerHelp, &choices.autoGears);  // (checks)
  gLine = choices.line = std::clamp(choices.line, 0, 1);
  gSteerHelp = choices.steerHelp = std::clamp(choices.steerHelp, 0, 1);
  gAutoGears = choices.autoGears = std::clamp(choices.autoGears, 0, 1);
  gWasd = choices.wasd == 1;
  gVolume = 0.01f * float(choices.volume);
  gMouse.reach = choices.mouseReach; gMouse.centring = choices.mouseCentring;
  if (const char* v = std::getenv("ES_KMH")) choices.kmh = std::atoi(v) != 0;  // (checks)
  // (on the road's signs: miles in the United States, Britain and Liberia)
  gKmh = choices.kmh == 1 || (choices.kmh < 0 && []() {
    int n = 0;
    SDL_Locale** l = SDL_GetPreferredLocales(&n);
    const std::string where = l && n > 0 && l[0]->country ? l[0]->country : "";
    SDL_free(l);
    return !where.empty() && where != "US" && where != "GB" && where != "LR";
  }());
  gTouch = std::getenv("ES_TOUCH") != nullptr;
  Touch touch;
  if (const char* v = std::getenv("ES_TRACK")) choices.track = std::clamp(std::atoi(v), 0, Track::layouts() - 1);
  if (const char* v = std::getenv("ES_CHALLENGE")) {
    sent = challengeFrom(v);
    if (sent && std::none_of(cars.begin(), cars.end(), [&](const CarEntry& c) { return c.stem == sent->car; })) sent.reset();
    if (sent) {
      if (choices.car.empty()) choices.car = "flat4_turbo_unequal";
      ownChoices = choices;
      challengeChoices(choices, *sent);
      challenge = sent;
      gRace = 0; gDamage = 0; gSetup = choices.setup; gPressF = gPressR = 0;
    }
  }
  bool opening = challenge.has_value();  // (straight to it, once the page is uncovered)
  int sel = 0;
  for (size_t i = 0; i < cars.size(); ++i)
    if (cars[i].stem == (choices.car.empty() ? std::string("flat4_turbo_unequal") : choices.car)) sel = int(i);
  auto paintOf = [&](int i) {
    auto it = choices.paint.find(cars[size_t(i)].stem);
    return it == choices.paint.end() ? 0 : std::clamp(it->second, 0, int(paints().size()) - 1);
  };
  bool inMenu = true;
  if (argc > 1) {
    const std::string stem = fs::path(argv[1]).stem().string();
    auto it = std::find_if(cars.begin(), cars.end(), [&](const CarEntry& c) { return c.path == argv[1] || c.stem == stem; });
    if (it == cars.end()) {
      CarEntry c;
      c.path = argv[1];
      c.stem = stem;
      c.title = stem;
      cars.push_back(c);
      it = cars.end() - 1;
    }
    sel = int(it - cars.begin());
    inMenu = false;
  }
  // headless checks drive at once
  if (std::getenv("ES_SCREENSHOT") || std::getenv("ES_VIDEO") || std::getenv("ES_CAR_SHOW") || std::getenv("ES_FPS")) inMenu = false;
  if (std::getenv("ES_MENU")) inMenu = true;  // checks: screenshot the menu
  if (cars.empty()) return giveUp("Its files are not where they should be: no cars in " + presetDir() + ". Unpack the whole folder, and keep the program inside it.");
  auto cfg = loadPreset(cars[size_t(sel)].path);
  if (!cfg) return 1;

  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
  if (!SDL_Init(SDL_INIT_VIDEO)) return giveUp(std::string("No display: ") + SDL_GetError());
  for (SDL_InitFlags also : {SDL_INIT_AUDIO, SDL_INIT_GAMEPAD})  // (it can be played without: the menu says so of the sound)
    if (!SDL_InitSubSystem(also)) std::fprintf(stderr, "SDL_InitSubSystem: %s\n", SDL_GetError());
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, ES_WEB ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, ES_WEB ? 0 : 3);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  int winW = 1600, winH = 900;
  if (const char* v = std::getenv("ES_SIZE")) std::sscanf(v, "%dx%d", &winW, &winH);  // checks: the window's size, "2560x1440"
  SDL_Window* win = SDL_CreateWindow("Cold Intake", winW, winH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!win) return giveUp(std::string("No window: ") + SDL_GetError());
  SDL_GLContext gl = SDL_GL_CreateContext(win);
  if (!gl) return giveUp(std::string("It needs OpenGL 3.3; a newer graphics driver may help. (") + SDL_GetError() + ")");
  SDL_GL_MakeCurrent(win, gl);
  if (!loadGl()) return giveUp("It needs OpenGL 3.3, which this graphics driver has not; a newer one may help.");
  // checks: ES_FPS=seconds runs without vsync and prints the frame times (from 2 s in)
  const double fpsFor = SDL_getenv("ES_FPS") ? SDL_atof(SDL_getenv("ES_FPS")) : 0.0;
  SDL_GL_SetSwapInterval((fpsFor > 0 || std::getenv("ES_VIDEO") || std::getenv("ES_SCREENSHOT")) ? 0 : 1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  ImGui::StyleColorsDark();
  ImGui_ImplSDL3_InitForOpenGL(win, gl);
  ImGui_ImplOpenGL3_Init(ES_WEB ? "#version 300 es" : "#version 330 core");
  loaded("the window");
  startShaders(Track::layoutKind(choices.track), Track::layoutCover(choices.track));
  loaded("shaders sent off");
  Hud display;
  // while the rest loads (in the browser the page has its own: web/race.html). ES_SPLASH=file.ppm: checks, a picture of it
  const char* splashShot = std::getenv("ES_SPLASH");
  GLuint splashPicture = 0, splashLogo = 0;
  int splashW = 1, splashH = 1, logoW = 1, logoH = 1;
  auto splash = [&](float done) {
    if (ES_WEB || ((std::getenv("ES_SCREENSHOT") || std::getenv("ES_VIDEO") || std::getenv("ES_FPS")) && !splashShot)) return;
    auto bring = [](const char* file, GLuint& tex, int& w, int& h) {
      const std::vector<uint8_t> px = loadPicture(assetDir() + file, w, h);
      if (px.empty()) return;
      glGenTextures(1, &tex);
      glBindTexture(GL_TEXTURE_2D, tex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
      glGenerateMipmap(GL_TEXTURE_2D);
      glBindTexture(GL_TEXTURE_2D, 0);
    };
    if (!splashPicture) {
      bring("/splash.jpg", splashPicture, splashW, splashH);
      bring("/logo.png", splashLogo, logoW, logoH);  // (logo.svg, drawn 1024 pixels wide)
    }
    SDL_PumpEvents();
    ImGui_ImplSDL3_NewFrame();  // (first: the window's size, which the letters are made for)
    display.fit();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    display.splash(splashPicture, float(splashW), float(splashH), splashLogo, float(logoW) / float(logoH), done);
    ImGui::Render();
    int w, h;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (splashShot && done > 0.5f) writePpm(splashShot, w, h);
    SDL_GL_SwapWindow(win);
  };
  splash(0.1f);
  bool dipped = SDL_getenv("ES_DIPPED") != nullptr;  // the headlamps, after dark (J; checks)
  bool showDetails = SDL_getenv("ES_DETAILS") != nullptr;  // (F1; checks)
  float driving = 0.f;  // seconds since the menu
  bool paused = false;
  // photo mode, while paused: the camera, what is held of it, and what became of the last picture
  bool photo = false, photoTake = false, photoTurns = false, photoAims = false;
  PhotoCamera photoCam;
  int photoBlur = 0;  // what moves is blurred, the camera 0 held still, 1 turned after the car, 2 carried along beside it; 3: nothing is
  std::string photoSaid;
  float photoSaidFor = 0.f;
  std::map<int64_t, ImVec2> photoFingers;
  int pauseRow = 0;
  bool raceCard = false;       // the pause is the card at a race's end
  bool cardShown = false;      // (once a race)
  std::string cardTitle;
  std::vector<std::string> cardLines;
  FieldLevel cardLevel = FieldLevel::Novice;  // whose pace the player's was
  bool pauseSettings = false;  // the pause's page of settings
  // the best lap of this sitting by car and track (a restart begins a new Game)
  std::map<std::pair<std::string, int>, std::pair<float, GhostLap>> sitting;
  std::function<std::vector<MenuChoice>()> pauseRows;
  std::function<std::optional<Challenge>()> toSend;
  std::string linkSaid;  // what became of it, on its row

  static AudioShared audio;
  // the car's sound, with the exhaust its setup fits; sent only when either changes
  std::shared_ptr<const es::CarConfig> soundCfg;
  int soundSetup = -1;
  auto sendSound = [&]() {
    if (soundCfg == cfg && soundSetup == choices.setup) return;
    soundCfg = cfg;
    soundSetup = choices.setup;
    auto c = std::make_shared<es::CarConfig>(*cfg);
    c->exhaust = withSetup(c->exhaust, Setup(choices.setup));
    audio.synth.requestConfig(std::move(c));
  };
  sendSound();
  audio.synth.pollConfig();
  audio.synth.setMasterGain(gVolume);
  audio.synth.setEarAdapts(true);
  // the co-driver's voice
  static es::SpeechPack speechPack;
  static es::SpeechQueue speechQueue;
  // (in the browser it comes when a stage first wants it; nothing is said before)
  auto bringVoice = [&, asked = false]() mutable {
    const std::string path = assetDir() + "/codriver.voice";
    if (asked || !fetched(path)) return;
    asked = true;
    if (!speechPack.load(path)) std::fprintf(stderr, "no co-driver's voice (race/assets/codriver.voice)\n");
  };
  if (!ES_WEB) bringVoice();
  audio.synth.setSpeech(&speechPack, &speechQueue);
  NoteReader noteReader;
  float talkingFor = 0.f;
  // the field's cars, heard with the cheap model (es/Direct.h); ES_NO_OTHERS=1: silent, as before
  static es::OtherCars otherCars(48000.f);
  if (!std::getenv("ES_NO_OTHERS")) audio.synth.setOthers(&otherCars);
  if (std::getenv("ES_ONLY_OTHERS"))  // (checks: the player's car silent)
    for (int i = 0; i < es::Synth::layerCount(); ++i) { es::LayerControl off; off.muted = true; audio.synth.setLayer(i, off); }
  if (const char* v = std::getenv("ES_MUTE")) { es::LayerControl off; off.muted = true; audio.synth.setLayer(std::atoi(v), off); }  // (checks: one layer silent, by number)
  std::map<std::string, std::shared_ptr<const es::DirectTable>> cheapSounds;
  auto cheapSound = [&](const std::string& preset) {
    auto it = cheapSounds.find(preset);
    if (it == cheapSounds.end()) {
      const std::string path = presetDir() + "/direct/" + preset + ".esd";
      if (!fetched(path)) return std::shared_ptr<const es::DirectTable>{};
      it = cheapSounds.emplace(preset, es::DirectTable::read(path)).first;
      if (!it->second) std::fprintf(stderr, "no cheap sound at %s: %s will be silent in a race\n", path.c_str(), preset.c_str());
    }
    return it->second;
  };
  const char* aerr = nullptr;
  // (in the browser after the first frames: a sound system asked for just before some seconds' work is given up on)
  // (a video's sound is made in step with its pictures instead: below)
  bool audioOk = ES_WEB || SDL_getenv("ES_VIDEO") || audioStart(audio, &aerr);
  if (!audioOk) std::fprintf(stderr, "audio: %s\n", aerr ? aerr : "?");

  // while a circuit is made ready: the last picture, a little darker, what is coming, and a bar that keeps moving; the work goes on on
  // another thread. (A browser has none: its page shows the bar, web/race.html.) Nothing is drawn in a check's run, or for what is ready at once
  GLuint behind = 0;
  bool loading = false, elsewhere = false;  // elsewhere: another circuit
  uint64_t loadingSince = 0;
  auto loadingFrame = [&]() {
    const float t = float(SDL_GetTicksNS() - loadingSince) * 1e-9f;
    if (!elsewhere && t < 0.3f) return;
    SDL_PumpEvents();
    ImGui_ImplSDL3_NewFrame();
    display.fit();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    display.loading(behind, Track::layoutName(choices.track), t);
    ImGui::Render();
    int w, h;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    static const char* look = std::getenv("ES_LOADING_SHOT");  // (checks: "file.ppm", a picture of it)
    static int drawnSo = 0;
    if (look && ++drawnSo == 30) writePpm(look, w, h);
    SDL_GL_SwapWindow(win);
  };
  const std::function<void(const std::function<void()>&)> meanwhile = [&](const std::function<void()>& work) {
#if !ES_WEB
    if (loading) {
      auto done = std::async(std::launch::async, work);
      while (done.wait_for(std::chrono::milliseconds(8)) != std::future_status::ready) loadingFrame();
      done.get();
      return;
    }
#endif
    work();
  };

  int savedBest = 0;
  auto lapPath = [&](int i) { return challenge ? challengePath(recordsDir, *challenge) : recordPath(recordsDir, cars[size_t(i)].stem, choices.track); };
  // a fresh session in the chosen car, with its best lap from disk
  auto newGame = [&](int i) {
    sendSound();
    std::unique_ptr<Game> g;
    meanwhile([&]() {
      g = std::make_unique<Game>(*cfg, cars[size_t(i)].stem, choices.track, Setup(choices.setup), 0.1f * choices.pressF, 0.1f * choices.pressR);
      // (and what the first picture and sound would stop to work out)
      EchoWalls::of(choices.track);
      treesFor(choices.track);
    });
    if (!recordsDir.empty()) g->loadBest(lapPath(i));
    if (challenge) g->setChallenge(challenge->today ? "Today's challenge" : "A friend's challenge", challenge->beat);
    savedBest = g->lap().bestVersion();
    g->setRegen(choices.regen);
    if (!SDL_getenv("ES_CAMERA")) g->setCamera(CameraMode(choices.view));
    g->setToBeat(toBeatHere(choices.track, cars[size_t(i)].stem));
    return g;
  };
  loaded("sound, voice, settings");
  std::unique_ptr<Game> gamePtr = newGame(sel);
  loaded("the game");
  splash(0.4f);
  // best laps on this circuit, for the menu
  auto loadBests = [&]() {
    for (auto& c : cars) {
      LapTimer lt(gamePtr->track().length(), 3, gamePtr->track().finish());
      c.best = !recordsDir.empty() && lt.loadBest(recordPath(recordsDir, c.stem, choices.track), gamePtr->trackId()) ? lt.bestLap() : 0.f;
      c.help = c.best > 0.f ? lt.ghost().day.help : 0;
      c.toBeat = toBeatHere(choices.track, c.stem);
    }
  };
  loadBests();
  References refs(recordsDir);
  if (gRace == 3) refs.want(choices.track, cars);
  Renderer renderer;
  renderer.setMotionBlur(gBlur != 0);
  if (const char* v = std::getenv("ES_QUALITY")) choices.quality = std::atoi(v);  // checks
  gQuality = choices.quality = std::clamp(choices.quality, 0, int(qualities().size()) - 1);
  renderer.setQuality(choices.quality);
  loaded("best laps");
  splash(0.6f);
  if (!renderer.init(gamePtr->track(), gamePtr->style(), &laidOut(choices.track))) return giveUp("The graphics driver would not take the game's shaders. Please tell us which graphics chip and driver you have.");
  if (splashPicture) glDeleteTextures(1, &splashPicture);
  if (splashLogo) glDeleteTextures(1, &splashLogo);
  if (const char* v = std::getenv("ES_PAINT")) choices.paint[cars[size_t(sel)].stem] = std::atoi(v);
  renderer.setPaint(paintOf(sel));
  auto paintZones = [&]() { renderer.setZones(gamePtr->zones() ? gamePtr->zones()->paint() : std::vector<float>{}); };
  paintZones();
  renderer.meanwhile = meanwhile;
  // a fresh session with all that is chosen, on the circuit chosen; car: with its model too
  int drawnTrack = choices.track;
  auto renew = [&](bool car) {
    elsewhere = choices.track != drawnTrack;
    if (elsewhere) renderer.expect(Track::layoutKind(choices.track), Track::layoutCover(choices.track));
    gamePtr = newGame(sel);
    paintZones();
    if (car) { renderer.setCar(gamePtr->style()); renderer.setPaint(paintOf(sel)); }
    if (elsewhere) { renderer.setTrack(gamePtr->track(), &laidOut(choices.track)); drawnTrack = choices.track; loadBests(); }
  };
  // what may take seconds waits for the end of the frame, whose picture then stays up meanwhile. (The last thing asked for is what is done)
  std::function<void()> later;
  int laterFor = 0;
  auto soon = [&](std::function<void()> f) { later = std::move(f); laterFor = 0; };
  auto nextView = [&]() { gamePtr->toggleCamera(); choices.view = int(gamePtr->cameraMode()); keep(); };
  // pick another car: its sound, its model, a fresh session
  auto selectCar = [&](int i) {
    auto c = loadPreset(cars[size_t(i)].path);
    if (!c) return;
    sel = i;
    cfg = c;
    gamePtr = newGame(sel);
    paintZones();
    renderer.setCar(gamePtr->style());
    renderer.setPaint(paintOf(sel));
    choices.car = cars[size_t(sel)].stem;
    keep();
  };
  auto selectPaint = [&](int step) {
    const int n = int(paints().size());
    choices.paint[cars[size_t(sel)].stem] = (paintOf(sel) + step + n) % n;
    renderer.setPaint(paintOf(sel));
    keep();
  };
  auto bringTrack = [&]() {
    land();
    renew(false);
    if (gRace == 3) refs.want(choices.track, cars);
    keep();
  };
  // the next circuit, or the one before: its name at once, itself when no other has been asked for in 0.7 s (the owner's), as bringing one takes a while
  constexpr uint64_t kSettleNs = 700000000;
  uint64_t wantedAt = 0;
  auto selectTrack = [&](int step) {
    const int n = Track::layouts();
    wanted = (aimed() + step + n) % n;
    wantedAt = SDL_GetTicksNS();
    if (wanted == choices.track) { wanted = -1; loadBests(); }  // (back where it was: nothing to bring)
    else for (auto& c : cars) { c.best = 0.f; c.help = 0; c.toBeat = toBeatHere(wanted, c.stem); }  // (the best laps come with it)
    gRace = raceHere();
  };
  if (const char* v = std::getenv("ES_THEN_TRACK")) { selectTrack(std::atoi(v) - choices.track); later = nullptr; bringTrack(); }  // checks: this track after ES_TRACK, in one sitting

  auto switchBlur = [&]() {
    gBlur = choices.blur = 1 - choices.blur;
    renderer.setMotionBlur(gBlur != 0);
    keep();
  };

  // the menu: where the player is in it, and what a choice does when changed (d: on or back)
  MenuWalk walk;
  if (const char* v = std::getenv("ES_MENU_AT")) { int page = 0, row = 0; std::sscanf(v, "%d,%d", &page, &row); walk.open(page, row); }  // checks (row -1: the names)
  auto groupsNow = [&](std::string& note) { return menuGroups(cars, sel, aimed(), paintOf(sel), choices.hour, choices.weather, choices.oil, note); };
  auto rowsNow = [&]() {
    std::string note;
    std::vector<int> n;
    for (const MenuGroup& g : groupsNow(note)) n.push_back(int(g.rows.size()));
    return n;
  };
  auto inForce = [&]() {
    gLaps = choices.laps; gOthers = choices.others; gGrid = choices.grid; gPace = choices.pace;
    gPressF = choices.pressF; gPressR = choices.pressR;
    gWasd = choices.wasd == 1; gMouse.reach = choices.mouseReach; gMouse.centring = choices.mouseCentring;
    gLivery = choices.livery; gAdverts = choices.adverts; gHead = choices.head; gNumber = choices.number; gVoice = choices.voice;
    gDamage = choices.damage; gLevel = choices.level; gGears = choices.gears; gLine = choices.line; gSteerHelp = choices.steerHelp; gAutoGears = choices.autoGears; gControls = choices.controls; gQuality = choices.quality; gAlone = choices.alone;
  };
  const bool looked = std::getenv("ES_SCREENSHOT") || std::getenv("ES_VIDEO") || std::getenv("ES_FPS");  // (a check's window stays the size it asked for)
  auto fullScreen = [&](bool on) {
    if (ES_WEB || looked) return;
    gFull = choices.full = on;
    SDL_SetWindowFullscreen(win, on);
  };
  if (choices.full) fullScreen(true);
  // a setting is the player's own whatever they are driving for the moment (quick play, a challenge)
  auto keepSettings = [&]() {
    if (!ownChoices) { keep(); return; }
    Choices& o = *ownChoices;
    o.wasd = choices.wasd; o.volume = choices.volume; o.mouseReach = choices.mouseReach; o.mouseCentring = choices.mouseCentring; o.kmh = choices.kmh; o.full = choices.full;
    o.controls = choices.controls; o.quality = choices.quality; o.blur = choices.blur; o.head = choices.head; o.voice = choices.voice; o.line = choices.line; o.steerHelp = choices.steerHelp;
    saveChoices(recordsDir, o);
  };
  auto change = [&](const std::string& key, int d) {
    if (key == "M") { setting = !gTouch; asked = false; setSaid.clear(); return; }
    auto step = [&](int& v, int n) { v = (v + d + n) % n; };
    auto press = [&](int& bar10) { bar10 = std::clamp(bar10 + d, -kPressSteps, kPressSteps); };
    if (key == "Car") { selectCar((sel + d + int(cars.size())) % int(cars.size())); return; }
    if (key == "Paint") { selectPaint(d); return; }
    if (key == "Tab") { selectTrack(d); return; }
    if (key == "Volume") { choices.volume = std::clamp((choices.volume + 5 * d) / 5 * 5, 0, 100); gVolume = 0.01f * float(choices.volume); audio.synth.setMasterGain(gVolume); }
    else if (key == "Laps") {
      static constexpr int many[] = {2, 3, 5, 8, 12, 20};
      const int now = raceLaps(gRace);
      int at = 0;
      while (at < 5 && many[at] < now) ++at;
      step(at, 6);
      choices.laps = many[at];
    }
    else if (key == "Others") choices.others = (choices.others - 1 + d + 7) % 7 + 1;
    else if (key == "Grid") step(choices.grid, 3);
    else if (key == "Reach") step(choices.mouseReach, 3);
    else if (key == "Centring") step(choices.mouseCentring, 3);
    else if (key == "Speeds") { gKmh = !gKmh; choices.kmh = gKmh; }
    else if (key == "Full") fullScreen(!gFull);
    else if (key == "12") press(choices.pressF);
    else if (key == "34") press(choices.pressR);
    else if (key.size() != 1) return;
    else switch (key[0]) {
      case 'O': step(choices.oil, 4); break;
      case 'P':
        if (Track::layoutRaced(aimed())) { step(choices.race, kRaceKinds); if (choices.race == 2) step(choices.race, kRaceKinds); } else step(choices.trailRace, 2);
        gRace = raceHere();
        if (gRace == 3) refs.want(choices.track, cars);
        break;
      case 'N': {
        static constexpr int order[] = {0, 4, 1, 3, 2};  // (off comes last)
        int at = int(std::find(order, order + 5, choices.livery) - order) % 5;
        step(at, 5);
        choices.livery = order[at];
        break;
      }
      case 'A': step(choices.adverts, 3); break;
      case 'X': switchBlur(); break;
      case 'E': step(choices.head, 3); break;
      case 'B': choices.number = (choices.number - 1 + d + 99) % 99 + 1; break;
      case 'C': step(choices.voice, 2); break;
      case 'S': step(choices.alone, 3); break;
      case 'D': step(choices.damage, 2); break;
      case 'U':
        do step(choices.setup, kSetups);
        while (!setupFits(raceSpecFor(cars[size_t(sel)].stem), Setup(choices.setup)));
        gSetup = choices.setup;
        gamePtr = newGame(sel); paintZones();  // (the car in the picture is the one set up)
        break;
      case 'G': step(choices.line, 2); break;
      case 'T': step(choices.steerHelp, 2); break;
      case 'J': step(gTouch ? choices.gears : choices.autoGears, 2); break;
      case 'I':
        if (!levelChosen()) return;
        step(choices.level, kFieldLevels);
        break;
      case 'L': if (gTouch) step(choices.gears, 2); else step(choices.controls, kControls); break;
      case 'V': step(choices.quality, int(qualities().size())); renderer.setQuality(choices.quality); break;
      case 'K': step(choices.weather, 4); break;
      case 'H': choices.hour = nextHour(choices.hour, d); break;
      default: return;
    }
    inForce();
    keepSettings();
  };
  // all of `choices` at once, whatever they were
  auto settle = [&]() {
    const auto c = std::find_if(cars.begin(), cars.end(), [&](const CarEntry& e) { return e.stem == choices.car; });
    if (c != cars.end()) if (auto loadedCar = loadPreset(c->path)) { sel = int(c - cars.begin()); cfg = loadedCar; }
    gSetup = choices.setup;
    gRace = raceHere();
    inForce();
    renew(true);
  };
  auto quick = [&](uint32_t seed) {
    land();
    const QuickPlay q = quickPlay(seed);
    if (!ownChoices) { choices.car = cars[size_t(sel)].stem; ownChoices = choices; }
    choices.track = q.track; choices.car = q.car; choices.setup = int(q.setup); choices.paint[q.car] = q.paint;
    choices.livery = q.livery ? 1 : 2; choices.number = q.number; choices.adverts = q.adverts;
    choices.hour = q.hour; choices.weather = 0; choices.oil = 0; choices.pressF = choices.pressR = 0;
    choices.autoGears = 1; choices.gears = 0;  // (they change by themselves: the simplest way in)
    choices.race = 1; choices.level = 0; choices.trailRace = 0; choices.laps = 0; choices.others = 3; choices.grid = 0;  // (three novices; the 4x4 alone)
    settle();
  };
  // today's challenge, or the friend's the game was opened with
  auto offered = [&]() { return sent ? *sent : todaysChallenge(); };
  auto takeUp = [&](const Challenge& c) {
    if (!ownChoices) { choices.car = cars[size_t(sel)].stem; ownChoices = choices; }
    challengeChoices(choices, c);
    challenge = c;
    if (!recordsDir.empty()) forgetOldChallenges(recordsDir);
  };
  // left alone at the menu: computer drivers, seen by the trackside cameras, one track after another until a key is pressed
  static constexpr float kAlone = 15.f, kShow = 150.f;  // s at the menu before; and of each (priors)
  const bool checking = std::getenv("ES_SCREENSHOT") || std::getenv("ES_VIDEO") || std::getenv("ES_CAR_SHOW") || std::getenv("ES_FPS") || std::getenv("ES_AUTODRIVE");
  // (ES_ALONE=seconds[,seed]: checks. Not on a telephone: its battery, and a minute to load each track)
  const char* aloneSet = std::getenv("ES_ALONE");
  const float aloneAfter = aloneSet ? float(std::atof(aloneSet)) : kAlone;
  const bool mayShow = aloneSet || (!checking && !std::getenv("ES_PHONE"));
  bool watching = false;
  float alone = 0.f, shown = 0.f, stopped = 0.f;

  // a race against the field chosen in the menu (none for a time trial)
  auto beginRace = [&]() {
    // (a film's race is the same each time it is made, so that its cuts stay right; ES_SEED: another)
    const uint32_t seed = SDL_getenv("ES_SEED") ? uint32_t(SDL_atoi(SDL_getenv("ES_SEED"))) : SDL_getenv("ES_SCREENSHOT") || SDL_getenv("ES_VIDEO") ? 1u : uint32_t(SDL_GetTicksNS() >> 10);
    gamePtr->setNumber(gNumber);
    if (gRace == 0) {
      // a stage is timed from a standing start at its line, never a flying lap
      if (gamePtr->track().kind() == TrackKind::Rally && !SDL_getenv("ES_START_S")) gamePtr->standingStart(seed);
      return;
    }
    if (gRace == kTrailRace) { gamePtr->startTrailRace(trailEntrants(choices.track), seed, paintOf(sel)); return; }
    if (gRace != 3) {
      gamePtr->startRace(fieldSize(gRace), gRace >= kMixedRace ? kFieldLevels + gRace - kMixedRace : gLevel, raceLaps(gRace), seed, paintOf(sel), gridPlace(gRace));
      return;
    }
    // the handicap: seven other cars drawn from the rest, each with its
    // reference race time (a standing lap and flying laps after it)
    refs.want(choices.track, cars);
    if (refs.pending() > 0) {
      std::fprintf(stderr, "timing reference laps (%d to go)...\n", refs.pending());
      refs.wait();
    }
    auto entrant = [&](int i, Entrant& e) {
      ReferenceLap r;
      const auto c = loadPreset(cars[size_t(i)].path);
      if (!c || !refs.get(cars[size_t(i)].stem, choices.track, r)) return false;
      e = Entrant{cars[size_t(i)].stem, *c, r.standing + float(raceLaps(gRace) - 1) * r.flying};
      return true;
    };
    Entrant me;
    if (!entrant(sel, me)) { gamePtr->startRace(kFieldSizes[2], gLevel, raceLaps(gRace), seed, paintOf(sel)); return; }
    std::vector<int> pool;
    for (int i = 0; i < int(cars.size()); ++i) if (i != sel) pool.push_back(i);
    std::mt19937 rng(seed);
    std::shuffle(pool.begin(), pool.end(), rng);
    std::vector<Entrant> others;
    for (int i : pool) {
      if (int(others.size()) == kFieldSizes[3]) break;
      Entrant e;
      if (entrant(i, e)) others.push_back(std::move(e));
    }
    gamePtr->startHandicap(others, me, gLevel, raceLaps(gRace), seed, paintOf(sel));
  };
  const char* shot = SDL_getenv("ES_SCREENSHOT");
  const double shotAt = SDL_getenv("ES_SCREENSHOT_AFTER") ? SDL_atof(SDL_getenv("ES_SCREENSHOT_AFTER")) : 4.0;
  const char* vidPath = SDL_getenv("ES_VIDEO");
  const int vidTotal = SDL_getenv("ES_VIDEO_FRAMES") ? std::max(1, SDL_atoi(SDL_getenv("ES_VIDEO_FRAMES"))) : 360;
  const int vidFps = SDL_getenv("ES_VIDEO_FPS") ? std::max(1, SDL_atoi(SDL_getenv("ES_VIDEO_FPS"))) : 60;
  const bool carShow = SDL_getenv("ES_CAR_SHOW") != nullptr;
  const float carShowAngleDeg = SDL_getenv("ES_CAR_SHOW_ANGLE") ? float(SDL_atof(SDL_getenv("ES_CAR_SHOW_ANGLE"))) : 0.f;
  FILE* vidPipe = nullptr;
  int vidFrame = 0, vidW = 0, vidH = 0;
  // ES_VIDEO_KEEP="6.6-11.3 18.4-21.9" (s): the parts that will be used. The rest is driven and heard but not drawn (black), which is most of a film's time.
  // A second either side is drawn too: what a picture owes to the ones before it (movement, what lies on the glass) is there by the cut
  std::vector<std::pair<double, double>> vidKeep;
  if (const char* keep = SDL_getenv("ES_VIDEO_KEEP")) {
    std::istringstream parts(keep);
    double a = 0.0, b = 0.0;
    for (std::string one; parts >> one;)
      if (std::sscanf(one.c_str(), "%lf-%lf", &a, &b) == 2) vidKeep.push_back({a - 1.0, b + 1.0});
  }
  std::vector<unsigned char> vidBuf;
  FILE* vidSound = nullptr;  // (raw, until the pictures are done)
  const std::string vidSoundPath = vidPath ? std::string(vidPath) + ".f32" : std::string();
  const bool hired = SDL_getenv("ES_AUTODRIVE") && std::string(SDL_getenv("ES_AUTODRIVE")) == "lap";
  const bool autodrive = SDL_getenv("ES_AUTODRIVE") != nullptr && !hired;
  const bool noHud = SDL_getenv("ES_NO_HUD") != nullptr;  // (check aid: the scene alone)
  SDL_Gamepad* pad = nullptr;
  bool quit = false, showMixer = false;
  int64_t revFinger = -1;  // the one held on the menu's REV
  float revved = 0.f;  // s more that the menu tells what makes the engine's sound
  bool mouseGo = false, mouseStop = false, mouseHand = false, mouseHeld = false, pauseNow = false;  // the buttons down; the pointer given up to the steering
  es::Meters meters;
  uint64_t last = SDL_GetTicksNS();
  int fresh = 3;  // pictures since something was loaded, counted down
  const uint64_t start = last;
  if (autodrive) gamePtr->shiftUp();
  if (autodrive && std::string(SDL_getenv("ES_AUTODRIVE")) == "drift") gamePtr->shiftUp();
  if (const char* v = SDL_getenv("ES_CAMERA"); v && (std::string(v) == "cockpit" || std::string(v) == "pillar")) gamePtr->setCamera(CameraMode::Cockpit);
  if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "tv") gamePtr->setCamera(CameraMode::Trackside);
  if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "follow") gamePtr->setCamera(CameraMode::Follow);
  if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "bonnet") gamePtr->setCamera(CameraMode::Bonnet);
  if (const char* v = SDL_getenv("ES_START_S")) gamePtr->placeAt(float(SDL_atof(v)));
  if (SDL_getenv("ES_STANDING")) gamePtr->standingStart(1u);  // checks: the grid under the lights
  if (hired) {
    float at = -1.f, deg = 0.f, tug = -1.f, late = 0.f;
    if (const char* v = SDL_getenv("ES_WRECK")) std::sscanf(v, "%f,%f,%f,%f", &at, &deg, &tug, &late);
    gamePtr->chauffeur(at, deg * 0.0174532925f, tug, late);
  }
  if (!inMenu && !carShow) beginRace();
  auto show = [&]() {
    land();
    const char* comma = aloneSet ? strchr(aloneSet, ',') : nullptr;
    const Show w = showRace(comma ? uint32_t(std::atoi(comma + 1)) : uint32_t(SDL_GetTicksNS() >> 10), choices.track);
    if (!ownChoices) { choices.car = cars[size_t(sel)].stem; ownChoices = choices; }
    choices.track = w.play.track; choices.car = w.play.car; choices.setup = int(w.play.setup); choices.paint[w.play.car] = w.play.paint;
    choices.livery = 1; choices.number = w.play.number; choices.adverts = w.play.adverts;
    choices.hour = w.play.hour; choices.weather = w.weather; choices.oil = 0; choices.pressF = choices.pressR = 0;
    choices.race = w.race; choices.level = w.level; choices.trailRace = 0; choices.voice = 1;
    settle();
    gamePtr->setCamera(CameraMode::Trackside);
    gamePtr->chauffeur();
    beginRace();
    inMenu = false;
    watching = true;
    shown = stopped = 0.f;
    audio.synth.setMasterGain(gAlone == 0 ? gVolume : 0.f);
  };
  // a lap watched again (Replay.h), as it was driven: its setup, weather and hour
  std::unique_ptr<Game> waiting;  // the drive it was watched from, waiting
  std::optional<Choices> heldChoices;
  std::string replayTitle;
  auto here = [&]() { return std::pair{cars[size_t(sel)].stem, choices.track}; };
  auto asChosen = [&]() { gSetup = choices.setup; inForce(); };
  auto watchLap = [&](const GhostLap& lap, float time, const std::string& title) {
    if (lap.empty()) return;
    const GhostLap kept = lap;  // (it may be the game's that is put away here)
    heldChoices = choices;
    if (paused) waiting = std::move(gamePtr);
    if (kept.day.setup >= 0) { choices.setup = kept.day.setup; choices.weather = kept.day.weather; choices.hour = kept.day.hour; }
    asChosen();
    gamePtr = newGame(sel);
    paintZones();
    gamePtr->setWeather(choices.weather);
    gamePtr->setHour(choices.hour);
    gamePtr->setCamera(CameraMode::Trackside);
    gamePtr->replay(kept);
    replayTitle = title + ", " + fmtTime(time);
    inMenu = paused = false;
    watching = true;
    touch.letGo();
  };
  // the whole race driven just now, or as much as there is of it (RaceTape.h)
  bool faster = false;  // (a touch screen's: a key or a button is held)
  auto watchRace = [&]() {
    const auto tape = gamePtr->tape();
    if (!tape || tape->moments.empty()) return;
    heldChoices = choices;
    waiting = std::move(gamePtr);
    gamePtr = newGame(sel);
    paintZones();
    gamePtr->setHour(choices.hour);
    gamePtr->setCamera(CameraMode::Trackside);
    gamePtr->play(tape);
    inMenu = paused = faster = false;
    watching = true;
    touch.letGo();
  };
  // who is watched and how they are doing
  auto watchedRace = [&]() {
    const Game& g = *gamePtr;
    const Field& f = g.field();
    const int who = g.following();
    const std::string name = who < 0 ? "You" : f.racers()[size_t(who)].name;
    if (f.timed()) return "The race again     " + name;
    struct At { float finish, progress; };
    auto at = [&](int i) { return i < 0 ? At{g.playerFinish(), g.playerProgress()} : At{f.racers()[size_t(i)].finishTime, f.racers()[size_t(i)].progress}; };
    const At me = at(who);
    int place = 1;
    for (int i = -1; i < int(f.racers().size()); ++i) {
      const At a = at(i);
      if (i != who && (a.finish >= 0.f ? me.finish < 0.f || a.finish < me.finish : me.finish < 0.f && a.progress > me.progress)) ++place;
    }
    char b[96];
    std::snprintf(b, sizeof b, "The race again     lap %d of %d     %s, place %d", std::clamp(int(std::floor(me.progress / g.track().length())) + 1, 1, std::max(g.raceLaps(), 1)), g.raceLaps(), name.c_str(), place);
    return std::string(b);
  };
  auto endReplay = [&]() {
    watching = false;
    choices = *heldChoices;
    heldChoices.reset();
    asChosen();
    if (waiting) {
      gamePtr = std::move(waiting);
      savedBest = gamePtr->lap().bestVersion();
      sendSound();
      paused = true;
    } else {
      gamePtr = newGame(sel);
      inMenu = true;
      alone = 0.f;
    }
    paintZones();
  };
  auto watchBest = [&]() { if (wanted < 0 && gamePtr->lap().bestLap() > 0.f) watchLap(gamePtr->lap().ghost(), gamePtr->lap().bestLap(), "Your best lap"); };
  auto watchSitting = [&]() { if (const auto it = sitting.find(here()); it != sitting.end()) watchLap(it->second.second, it->second.first, "This session's best lap"); };
  // the lap to challenge a friend with: a challenge's own best, or else this session's here, alone, in the hour and weather it was driven in
  toSend = [&]() -> std::optional<Challenge> {
    const LapTimer& lt = gamePtr->lap();
    if (challenge) {
      if (lt.bestLap() <= 0.f) return {};
      Challenge c = *challenge;
      c.beat = lt.bestLap();
      return c;
    }
    const auto it = sitting.find(here());
    if (gRace != 0 || it == sitting.end() || it->second.first <= 0.f || it->second.second.day.setup < 0) return {};
    const LapDay& d = it->second.second.day;
    return Challenge{choices.track, cars[size_t(sel)].stem, d.setup, d.hour, d.weather, it->second.first, false};
  };
  // the next circuit a race can be held on
  auto nextCircuit = [&]() {
    int t = choices.track;
    do t = (t + 1) % Track::layouts(); while (!Track::layoutRaced(t));
    return t;
  };
  // the player is home, and the others too or some seconds behind: how it went, and what next
  auto showCard = [&]() {
    const Game& g = *gamePtr;
    std::vector<RaceTime> others;
    for (const Racer& r : g.field().racers()) others.push_back(r.finishTime >= 0.f ? RaceTime{r.name, r.finishTime} : r.retired ? RaceTime{r.name} : stillOut(r.name, g.raceClock(), r.progress, g.field().goal(g.raceLaps())));
    const RaceEnd e = raceEnd(g.playerFinish(), others, FieldLevel(gLevel));
    cardTitle = ordinal(e.place) + " of " + std::to_string(e.of);
    char b[120];
    std::string line = fmtTime(g.playerFinish());
    if (!e.who.empty()) {
      std::snprintf(b, sizeof b, e.about ? ", some %.0f s ahead of %s" : e.place == 1 ? ", %.1f s ahead of %s" : ", %.1f s behind %s", e.gap, e.who.c_str());
      line += b;
    }
    cardLines = {line};
    if (const float best = g.lap().sittingBest(); best > 0.f && gRace != kTrailRace) {
      const Medal m = g.toBeat().earned(best);
      cardLines.push_back("Best lap " + fmtTime(best) + (m != Medal::None ? std::string(", ") + medalName(m) : std::string()));
    }
    raceCard = true;
    pauseRow = 0;
    if (e.pace > 0.f && levelChosen()) {
      cardLevel = levelAt(e.pace);
      // (half of what it was: one race with a spin in it is not the player's pace. A prior)
      choices.pace = choices.pace > 0.f ? 0.5f * (choices.pace + e.pace) : e.pace;
      if (ownChoices) ownChoices->pace = choices.pace;
      gPace = choices.pace;
      if (!ownChoices) keep();
      if (int(cardLevel) != gLevel) {
        cardLines.push_back(std::string("That was the pace of ") + (cardLevel == FieldLevel::Amateur ? "an " : "a ") + fieldLevelName(int(cardLevel)) + " driver");
        pauseRow = int(cardLevel) > gLevel ? 1 : gLevel + 1 < kFieldLevels ? 2 : 1;
      }
    }
  };
  pauseRows = [&]() {
    if (pauseSettings) {  // the menu's own that can change while the car stands there
      std::string note;
      const auto groups = groupsNow(note);
      std::vector<MenuChoice> rows;
      for (const MenuChoice& c : groups.back().rows) if (c.key != "M" && c.key != "S") rows.push_back(c);
      for (const MenuGroup& g : groups) if (g.title == "RACE") for (const MenuChoice& c : g.rows) if (c.key == "G" || c.key == "T" || c.key == "J") rows.push_back(c);
      rows.push_back({"done", "Back", ""});
      return rows;
    }
    if (raceCard) {
      std::vector<MenuChoice> rows{{"restart", "Race again", ""}};
      if (levelChosen()) {
        if (gLevel + 1 < kFieldLevels) rows.push_back({"harder", std::string("Against ") + fieldLevelName(gLevel + 1) + " drivers", ""});
        if (gLevel > 0) rows.push_back({"easier", std::string("Against ") + fieldLevelName(gLevel - 1) + " drivers", ""});
      }
      if (gRace != kTrailRace) rows.push_back({"elsewhere", std::string("Race at ") + Track::layoutName(nextCircuit()), ""});
      if (gamePtr->tape()) rows.push_back({"race", "Watch the race", ""});
      rows.push_back({"photo", "Take a photo", ""});
      rows.push_back({"resume", "Drive on", ""});
      rows.push_back({"menu", "Quit to the menu", ""});
      return rows;
    }
    std::vector<MenuChoice> rows{{"resume", "Resume", ""}, {"restart", "Restart", ""}};
    if (const auto tape = gamePtr->tape(); tape && tape->seconds > 5.f) rows.push_back({"race", gamePtr->playerFinish() >= 0.f ? "Watch the race" : "Watch the race so far", ""});
    const float best = gamePtr->lap().bestLap();
    const auto it = sitting.find(here());
    if (it != sitting.end() && (best <= 0.f || it->second.first > best)) rows.push_back({"sitting", "Watch this session's best  " + fmtTime(it->second.first), ""});
    if (best > 0.f && !gamePtr->lap().ghost().empty()) rows.push_back({"best", "Watch your best  " + fmtTime(best), ""});
    if (const auto c = toSend()) rows.push_back({"link", linkSaid.empty() ? "Dare a friend to beat " + fmtTime(c->beat) : linkSaid, ""});
    rows.push_back({"photo", "Take a photo", ""});
    rows.push_back({"settings", "Settings", ""});
    rows.push_back({"menu", "Quit to the menu", ""});
    return rows;
  };
  auto endShow = [&]() {
    watching = false;
    inMenu = true;
    alone = 0.f;
    choices = *ownChoices;
    settle();
    ownChoices.reset();
    audio.synth.setMasterGain(gVolume);
  };
  struct ShowCar { std::unique_ptr<RaceCar> car; CarStyle style; };
  std::vector<ShowCar> showCars;
  V3 showOrigin{0, 0, 0}, showFwd{1, 0, 0}, showLeft{0, 1, 0};
  if (carShow) {
    renderer.setPaint(0);
    const float showS = SDL_getenv("ES_START_S") ? float(SDL_atof(SDL_getenv("ES_START_S")))
                                                 : (gamePtr->track().length() - 40.f);
    if (!SDL_getenv("ES_START_S")) gamePtr->placeAt(showS);
    DriverKeys pk;
    pk.padActive = true;
    pk.padBrake = 1.f;
    pk.handbrake = true;
    for (int i = 0; i < 30; ++i) gamePtr->update(pk, 1.f / 60.f, 101325.f);
    showOrigin = gamePtr->track().centre(showS);
    const float showHeading = gamePtr->track().heading(showS);
    showFwd = {std::cos(showHeading), std::sin(showHeading), 0.f};
    showLeft = {-std::sin(showHeading), std::cos(showHeading), 0.f};
    struct Slot { const char* stem; float da, lat, yawDeg; };
    static constexpr Slot kSlots[] = {
        {"single", -1.6f, -3.3f, -14.f},
        {"v8_flatplane", -1.6f, 3.3f, 14.f},
        {"v12", -5.4f, -5.5f, -20.f},
        {"v6_60", -5.9f, -1.9f, -6.f},
        {"v8_crossplane", -5.9f, 1.9f, 6.f},
        {"flat4_turbo_unequal", -5.4f, 5.5f, 20.f},
        {"i4_na", -11.0f, -3.8f, -12.f},
        {"v8_crossplane_tube_headers", -11.8f, 0.0f, 0.f},
        {"i6", -11.0f, 3.8f, 12.f},
    };
    for (const Slot& sl : kSlots) {
      std::string path = presetDir() + "/" + sl.stem + ".json";
      auto it = std::find_if(cars.begin(), cars.end(), [&](const CarEntry& e) { return e.stem == sl.stem; });
      if (it != cars.end()) path = it->path;
      auto c = loadPreset(path);
      if (!c) {
        std::fprintf(stderr, "car show: failed to load %s\n", path.c_str());
        continue;
      }
      auto sc = std::make_unique<RaceCar>(withSetup(raceSpecFor(sl.stem), Setup::Stock), c->engine, c->car,
                                          gamePtr->track(), c->turbo);
      sc->setManifoldVolume(c->intake.plenumVolume);
      V3 p = showOrigin + showFwd * sl.da + showLeft * sl.lat;
      p.z = gamePtr->track().query(p.x, p.y).height;
      sc->reset(p, showHeading + sl.yawDeg * 0.0174532925f);
      RaceInput park;
      park.gear = 0;
      park.brake = 1.f;
      park.handbrake = 1.f;
      for (int i = 0; i < 500; ++i) sc->step(park, 0.001f, 101325.f);
      showCars.push_back({std::move(sc), carStyleFor(sl.stem)});
    }
  }
  if (SDL_getenv("ES_DAMAGE_DEMO")) {  // checks: the front left corner and the right side struck
    const V3 box = gamePtr->car().spec().boxSize;
    gamePtr->strike({0.5f * box.x - 0.1f, 0.35f * box.y, 0.1f}, {-0.8f, -0.6f, 0}, 9.f);
    gamePtr->strike({-0.2f, -0.5f * box.y, 0.15f}, {0, 1, 0}, 7.f);
  }

  if (const char* v = SDL_getenv("ES_BLOW")) {  // checks: "x,y,z,dx,dy,dz,speed": struck at (x, y, z) half boxes from its middle, along d
    V3 at, d;
    float speed = 0.f;
    if (std::sscanf(v, "%f,%f,%f,%f,%f,%f,%f", &at.x, &at.y, &at.z, &d.x, &d.y, &d.z, &speed) == 7) {
      const V3 box = gamePtr->car().spec().boxSize;
      gamePtr->strike({0.5f * box.x * at.x, 0.5f * box.y * at.y, 0.5f * box.z * at.z}, norm(d), speed);
    }
  }

  if (const char* v = SDL_getenv("ES_DIRT")) {  // checks: soil,dust,washed (0..1) on the car from the start
    CarDirt d;
    float soil = 0.f;
    std::sscanf(v, "%f,%f,%f", &soil, &d.dust, &d.washed);
    for (float& x : d.soil) x = soil;
    gamePtr->dirty(d);
  }

  if (const char* v = SDL_getenv("ES_OFF_ROAD")) {  // checks: "turn,speed": leaving the road at so many degrees and m/s
    float turn = 0.f, speed = 0.f;
    std::sscanf(v, "%f,%f", &turn, &speed);
    gamePtr->throwOff(turn * 0.0174533f, speed);
  }

  auto startDriving = [&](int way) {  // 0 as chosen, 1 quick play, 2 the challenge offered
    land();
    if (way == 2) { takeUp(offered()); settle(); }
    else if (way == 1) quick(std::getenv("ES_QUICK_SEED") ? uint32_t(std::atoi(std::getenv("ES_QUICK_SEED"))) : uint32_t(SDL_GetTicksNS() >> 10)); else renew(false);
    inMenu = paused = raceCard = false;
    touch.letGo();
    gMouse.centre();
    beginRace();
  };
  auto toMenu = [&]() {
    paused = false;
    pauseRow = 0;
    touch.letGo();
    inMenu = true;
    challenge.reset();
    if (ownChoices) {
      ownChoices->view = choices.view;  // (changed on the way: theirs)
      ownChoices->regen = choices.regen;
      choices = *ownChoices; settle(); ownChoices.reset();
    } else renew(false);
  };
  auto frame = [&]() {
#if ES_WEB
    static int framesDrawn = 0;
    if (++framesDrawn == 3) {
      audioOk = audioStart(audio, &aerr);
      if (!audioOk) std::fprintf(stderr, "audio: %s\n", aerr ? aerr : "?");
    }
#endif
    SDL_Event ev;
    bool go = false, goQuick = false, goToday = false;  // out of the menu, to drive
    auto drive = [&]() {
      const int q = goToday ? 2 : goQuick ? 1 : 0;
      go = goQuick = goToday = false;
      soon([&startDriving, q]() { startDriving(q); });
    };
    auto pause = [&](bool on) { linkSaid.clear(); paused = on; pauseRow = 0; pauseSettings = false; raceCard = false; touch.letGo(); };
    auto photoSees = [&]() {
      renderer.setMotionBlur(photo ? photoBlur < 3 : gBlur != 0);
      renderer.setPhoto(photo, Renderer::Held(std::min(photoBlur, 2)));
    };
    auto photograph = [&](bool on) {
      photo = on;
      if (!on && watching) pause(false);  // (out of a replay: it goes on)
      photoTurns = photoAims = false;
      photoFingers.clear();
      photoSaid.clear();
      photoBlur = gBlur ? 0 : 3;
      if (const char* v = std::getenv("ES_PHOTO_BLUR")) photoBlur = std::atoi(v);  // (checks)
      photoSees();
      if (on) {
        pause(true);
        // (from outside, whatever they drove from: the seat's camera has none of the driver's own head)
        const CameraMode was = gamePtr->cameraMode();
        if (was != CameraMode::Trackside) gamePtr->setCamera(CameraMode::Chase);
        const Camera c = gamePtr->camera();
        photoCam.begin(gamePtr->followed().pos(), c.eye, c.fovYDeg);
        gamePtr->setCamera(was);
        // (checks: ES_PHOTO="round,up,nearer,mm": the camera moved by so much, radians and shares, and its lens)
        float r = 0.f, u = 0.f, n = 0.f, mm = 0.f;
        if (const char* v = std::getenv("ES_PHOTO"); v && std::sscanf(v, "%f,%f,%f,%f", &r, &u, &n, &mm) == 4) {
          photoCam.turn(r, u); photoCam.nearer(n); photoCam.longer(std::log(mm / photoCam.lens()));
        }
      }
    };
    auto photoButton = [&](const std::string& key) {
      if (key == "take") photoTake = true;
      else if (key == "focus") photoCam.nextStop();
      else if (key == "blur") { photoBlur = (photoBlur + 1) % 4; photoSees(); }
      else photograph(false);
    };
    auto pauseDo = [&](const std::string& what, int step = 1) {
      if (what == "settings" || what == "done") { pauseSettings = what == "settings"; pauseRow = 0; return; }
      if (pauseSettings) { change(what, step); return; }
      if (what == "photo") { photograph(true); return; }
      if (what == "race") { watchRace(); return; }
      if (what == "best") { watchBest(); return; }
      if (what == "sitting") { watchSitting(); return; }
      if (what == "link") {
        if (const auto c = toSend()) linkSaid = giveLink(challengeText(*c), "Beat my " + fmtTime(c->beat) + " at " + Track::layoutName(c->track));
        return;
      }
      const LapTimer& lt = gamePtr->lap();
      if (what != "resume" && lt.bestLap() > 0.f) { cars[size_t(sel)].best = lt.bestLap(); cars[size_t(sel)].help = lt.ghost().day.help; }  // (already saved)
      if (what == "restart") soon([&startDriving]() { startDriving(0); });
      else if (what == "harder" || what == "easier") {
        choices.level = std::clamp(choices.level + (what == "harder" ? 1 : -1), 0, kFieldLevels - 1);
        inForce();
        if (!ownChoices) keep();
        soon([&startDriving]() { startDriving(0); });
      } else if (what == "elsewhere") {
        soon([&]() { choices.track = nextCircuit(); settle(); if (!ownChoices) keep(); startDriving(0); });
      }
      else if (what == "menu") soon(toMenu);
      else pause(false);
    };
    auto menuTap = [&](const MenuTap& t) {
      if (t.page >= 0) walk.open(t.page);
      else if (t.car >= 0) selectCar(t.car);
      else if (t.key == "Enter") go = true;
      else if (t.key == "Q") goQuick = true;
      else if (t.key == "Y") goToday = true;
      else if (t.key == "W") watchBest();
      else change(t.key, t.step);
    };
    // checks: ES_PRESS="1:Down 1.5:Return 4:Escape 5:@800,450": keys, and clicks, at seconds on the run's own clock
    static std::istringstream presses(std::getenv("ES_PRESS") ? std::getenv("ES_PRESS") : "");
    static std::string nextPress;
    if (nextPress.empty()) presses >> nextPress;
    if (const size_t colon = nextPress.find(':'); colon != std::string::npos && double(last - start) * 1e-9 >= std::atof(nextPress.c_str())) {
      const std::string what = nextPress.substr(colon + 1);
      SDL_Event e{};
      if (what[0] == '~') { e.type = SDL_EVENT_MOUSE_MOTION; e.motion.xrel = float(std::atof(what.c_str() + 1)); }  // (~120: the mouse moved so far to the right)
      else if (what[0] == '#') {  // (#b0=1, #a0=-0.8: a gamepad there isn't: its button, or how far its axis is pushed; the first such plugs it in)
        static SDL_Joystick* made = nullptr;
        if (!made) {
          SDL_VirtualJoystickDesc d;
          SDL_INIT_INTERFACE(&d);
          d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT; d.name = "Pretend gamepad";
          made = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d));
          for (int i : {int(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), int(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)}) SDL_SetJoystickVirtualAxis(made, i, -32768);  // (at rest)
        }
        int i = 0;
        float v = 0.f;
        if (std::sscanf(what.c_str(), "#b%d=%f", &i, &v) == 2) SDL_SetJoystickVirtualButton(made, i, v > 0.5f);
        else if (std::sscanf(what.c_str(), "#a%d=%f", &i, &v) == 2) SDL_SetJoystickVirtualAxis(made, i, Sint16(32767.f * v));
        else if (what == "#off") { SDL_JoystickID id = SDL_GetJoystickID(made); SDL_CloseJoystick(made); SDL_DetachVirtualJoystick(id); }
      }
      else if (what[0] == '@') { e.type = SDL_EVENT_MOUSE_BUTTON_DOWN; e.button.button = SDL_BUTTON_LEFT; std::sscanf(what.c_str(), "@%f,%f", &e.button.x, &e.button.y); }
      else { e.type = SDL_EVENT_KEY_DOWN; e.key.key = SDL_GetKeyFromName(what.c_str()); e.key.scancode = SDL_GetScancodeFromKey(e.key.key, nullptr); }
      if (e.type) SDL_PushEvent(&e);
      nextPress.clear();
    }
    if (pauseNow) { pauseNow = false; pause(true); }
    // (in the middle of a race one slip of a finger would lose it all: there the key is held)
    const auto mustHold = [](const Game& g) { return g.racing() && !g.start().holding() && g.playerFinish() < 0.f; };
    // (a race: the whole of it again, with everybody in it)
    const auto startAgain = [&](Game& g) { if (g.racing()) soon([&startDriving]() { startDriving(0); }); else g.standingStart(uint32_t(SDL_GetTicksNS() >> 10)); };
    // what is pressed, not held, while driving. back: with Shift, the other way round what goes round
    const auto act = [&](Action a, bool back) {
      Game& game = *gamePtr;
      const auto shift = [&](int way) { if (way > 0) game.shiftUp(); else game.shiftDown(); if (gAutoGears) game.holdGear(4.f); };  // (chosen by hand: kept for 4 s)
      switch (a) {
        case Action::GearUp: shift(1); break;
        case Action::GearDown: shift(-1); break;
        case Action::Camera: nextView(); break;
        case Action::Reset: game.resetToTrack(); break;
        case Action::Restart: if (!mustHold(game)) startAgain(game); break;  // (else held: below)
        case Action::Pause: pause(true); break;
        case Action::Photo: photograph(true); break;
        case Action::Lamps: dipped = !dipped; break;
        case Action::Traction: game.toggleTraction(); break;
        case Action::Stability: game.toggleStability(); break;
        case Action::DiffLock: game.toggleDiffLock(); break;
        case Action::LowRange: game.toggleLowRange(); break;
        case Action::Winch: game.winch(); break;
        case Action::AirLess: game.addAir(-1); break;
        case Action::AirMore: game.addAir(1); break;
        case Action::Hour: if (!challenge && !game.racing()) { choices.hour = nextHour(choices.hour, back ? -1 : 1); keep(); } break;  // (a challenge's are the same for everybody)
        case Action::Weather: if (!challenge && !game.racing()) { choices.weather = (choices.weather + (back ? 3 : 1)) % 4; keep(); } break;
        case Action::Oil: if (!challenge && !game.racing()) { choices.oil = (choices.oil + (back ? 3 : 1)) % 4; keep(); } break;
        case Action::Livery:  // on or off, as seen from here (the menu has the whole choice)
          gLivery = choices.livery = gLivery == 3 ? 2 : gLivery == 1 || (gLivery == 0 && game.competing()) || (gLivery == 4 && game.racing()) ? 3 : game.competing() ? 0 : 1;
          keep();
          break;
        case Action::Blur: switchBlur(); break;
        case Action::Details: showDetails = !showDetails; break;
        case Action::Mixer: showMixer = !showMixer; break;
        case Action::Throttle: case Action::Brake: case Action::SteerLeft: case Action::SteerRight: case Action::Handbrake: case Action::Clutch: case Action::LookBack: case Action::Count: break;
      }
    };
    // the page of keys and buttons
    const auto keepKeys = [&]() { if (!keysFile.empty()) { std::ofstream f(keysFile); gBind.save(f); } };
    const auto ask = [&]() {
      setSaid.clear();
      if (setRow == kSetRows - 1) { gBind.reset(); keepKeys(); setSaid = "Every key and button is as it came"; return; }
      if (setRow >= kActions) return;
      if (!Bindings::settable(keySet(), Action(setRow), setCol)) { setSaid = "With the fine keys these stay where they are: four strengths each. The arrows' keys can be set (Controls, in Settings)"; return; }
      if (setCol >= 2 && !pad) { setSaid = "No gamepad is connected"; return; }
      asked = true;
      for (int i = 0; i < 2 * pad::kAxes; ++i) axisHeld[size_t(i)] = padPull(pad, pad::kAxis + i) > 0.3f;
    };
    const auto answer = [&](int code) {
      const auto name = [&](int c) { return setCol >= 2 ? padName(c) : keyName(c); };
      asked = false;
      if (!Bindings::allowed(keySet(), setCol, code)) { setSaid = name(code) + " is taken: it does one thing always"; return; }
      const Action had = gBind.set(keySet(), Action(setRow), setCol, code);
      setSaid = std::string(kActionNames[size_t(setRow)].name) + ": " + name(code);
      if (had != Action::Count) {
        const auto left = gBind.of(keySet(), had);
        const bool none = left[setCol >= 2 ? 2 : 0] == Bindings::kNone && left[setCol >= 2 ? 3 : 1] == Bindings::kNone;
        setSaid += std::string(".  It was for: ") + kActionNames[size_t(had)].name + (none ? (setCol >= 2 ? ", which has no button now" : ", which has no key now") : "");
      }
      keepKeys();
    };
    const auto empty = [&]() {
      if (setRow < kActions && Bindings::settable(keySet(), Action(setRow), setCol)) { gBind.set(keySet(), Action(setRow), setCol, Bindings::kNone); setSaid.clear(); keepKeys(); }
    };
    const auto across = [&](int d) {
      if (setRow == kActions) gBind.dead = std::clamp(std::round(100.f * gBind.dead + float(d)) / 100.f, 0.f, 0.4f);
      else if (setRow == kActions + 1) gBind.soft = std::clamp(std::round(100.f * gBind.soft + 15.f * float(d)) / 100.f, 0.f, 0.9f);
      else { setCol = (setCol + d + Bindings::kSlots) % Bindings::kSlots; return; }
      keepKeys();
    };
    const auto setKeys = [&](const SDL_Event& e) {
      if (asked) {
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) { if (e.key.key == SDLK_ESCAPE) asked = false; else if (setCol < 2) answer(int(e.key.scancode)); }
        else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) { if (setCol >= 2) answer(int(e.gbutton.button)); else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) asked = false; }
        else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) asked = false;
        return;
      }
      if (e.type == SDL_EVENT_KEY_DOWN) switch (e.key.key) {
        case SDLK_UP: setRow = (setRow + kSetRows - 1) % kSetRows; break;
        case SDLK_DOWN: setRow = (setRow + 1) % kSetRows; break;
        case SDLK_PAGEUP: setRow = std::max(setRow - 10, 0); break;
        case SDLK_PAGEDOWN: setRow = std::min(setRow + 10, kSetRows - 1); break;
        case SDLK_LEFT: across(-1); break;
        case SDLK_RIGHT: across(1); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: if (!e.key.repeat) ask(); break;
        case SDLK_DELETE: case SDLK_BACKSPACE: empty(); break;
        case SDLK_ESCAPE: if (!e.key.repeat) setting = false; break;
        default: break;
      }
      if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: setRow = (setRow + kSetRows - 1) % kSetRows; break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: setRow = (setRow + 1) % kSetRows; break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: across(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: across(1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: ask(); break;
        case SDL_GAMEPAD_BUTTON_WEST: empty(); break;
        case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_START: setting = false; break;
        default: break;
      }
      if (e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y != 0.f) setRow = std::clamp(setRow + (e.wheel.y > 0.f ? -1 : 1), 0, kSetRows - 1);
      const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
      if (click || e.type == SDL_EVENT_MOUSE_MOTION)
        if (const MenuTap* t = click ? display.tapped(e.button.x, e.button.y) : display.tapped(e.motion.x, e.motion.y)) {
          if (t->key == "back") { if (click) setting = false; }
          else {
            setRow = t->row;
            if (setRow < kActions) setCol = t->step;
            if (click && (setRow == kActions || setRow == kActions + 1)) across(e.button.button == SDL_BUTTON_RIGHT ? -1 : 1);
            else if (click && e.button.button == SDL_BUTTON_RIGHT) empty();
            else if (click) ask();
          }
        }
    };
    while (SDL_PollEvent(&ev)) {
      ImGui_ImplSDL3_ProcessEvent(&ev);
      if (!ES_WEB && ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && (ev.key.key == SDLK_F11 || (ev.key.key == SDLK_RETURN && (ev.key.mod & SDL_KMOD_ALT)))) { fullScreen(!gFull); keepSettings(); continue; }
      Game& game = *gamePtr;
      const auto shift = [&](int way) { if (way > 0) game.shiftUp(); else game.shiftDown(); if (gAutoGears) game.holdGear(4.f); };  // (chosen by hand: kept for 4 s)
      if (ev.type == SDL_EVENT_QUIT) quit = true;
      if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_WHEEL || ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) alone = 0.f;
      if (later && !inMenu) continue;  // (about to go elsewhere)
      if (watching && heldChoices && !photo) {
        // a race has more to press, and is longer to find the place in again: only what says so leaves it. A lap, any other key
        const bool race = game.playing();
        std::string what;
        const auto on = [&](float x, float y) { const MenuTap* t = display.tapped(x, y); return t ? t->key : std::string(); };
        if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) switch (ev.key.key) {
          case SDLK_F: case SDLK_F3: what = "photo"; break;
          case SDLK_C: what = "camera"; break;
          case SDLK_LEFT: what = race ? "before" : "back"; break;
          case SDLK_RIGHT: what = race ? "next" : "back"; break;
          case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_P: what = "back"; break;
          default: if (!race) what = "back";
        }
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) switch (ev.gbutton.button) {
          case SDL_GAMEPAD_BUTTON_WEST: what = "photo"; break;
          case SDL_GAMEPAD_BUTTON_NORTH: what = "camera"; break;
          case SDL_GAMEPAD_BUTTON_DPAD_LEFT: case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: what = race ? "before" : "back"; break;
          case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: what = race ? "next" : "back"; break;
          case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_START: what = "back"; break;
          default: if (!race) what = "back";
        }
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID) {
          what = on(ev.button.x, ev.button.y);
          if (what.empty() && !race && !gTouch) what = "back";
        }
        if (ev.type == SDL_EVENT_FINGER_DOWN && SDL_GetTouchDeviceType(ev.tfinger.touchID) == SDL_TOUCH_DEVICE_DIRECT) {
          gTouch = true;  // (its buttons are there from now on)
          int pw = 1, ph = 1;
          SDL_GetWindowSize(win, &pw, &ph);
          what = on(ev.tfinger.x * float(pw), ev.tfinger.y * float(ph));
        }
        const int n = int(game.field().racers().size()) + 1;
        if (what == "photo") photograph(true);
        else if (what == "faster") faster = !faster;
        else if (what == "next" || what == "before") game.follow((game.following() + 1 + (what == "next" ? 1 : n - 1)) % n - 1);
        else if (what == "camera") {
          if (game.following() >= 0) game.toggleCamera();
          else if (game.cameraMode() == CameraMode::Bonnet) game.setCamera(CameraMode::Trackside);
          else if (game.cameraMode() == CameraMode::Trackside) game.setCamera(CameraMode::Chase);
          else game.toggleCamera();
        } else if (what == "back") endReplay();
        if (!what.empty() || ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_MOTION) continue;
      } else if (watching && !photo && (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)) { soon(endShow); continue; }
      if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = gPad = SDL_OpenGamepad(ev.gdevice.which);
      if (ev.type == SDL_EVENT_GAMEPAD_REMOVED && pad && ev.gdevice.which == SDL_GetGamepadID(pad)) {  // (unplugged, or its battery: stopped until they have it again)
        SDL_CloseGamepad(pad);
        pad = gPad = nullptr;
        if (gPadSeen && !inMenu && !paused && !watching) pause(true);
        gPadSeen = false;
        int n = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) { if (n > 0) pad = gPad = SDL_OpenGamepad(ids[0]); SDL_free(ids); }
      }
      if (ev.type == SDL_EVENT_KEY_DOWN) gPadSeen = false;
      if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) gPadSeen = true;
      const bool finger = ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_MOTION || ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED;
      if (finger && SDL_GetTouchDeviceType(ev.tfinger.touchID) == SDL_TOUCH_DEVICE_DIRECT) {
        gTouch = true;
        int pw = 1, ph = 1;
        SDL_GetWindowSize(win, &pw, &ph);
        const float fx = ev.tfinger.x * float(pw), fy = ev.tfinger.y * float(ph);
        const auto id = int64_t(ev.tfinger.fingerID);
        if (photo) {
          // one finger goes round the car, two pinched come nearer, or move what is looked at
          if (ev.type == SDL_EVENT_FINGER_DOWN) {
            if (const MenuTap* tap = display.tapped(fx, fy)) photoButton(tap->key);
            else photoFingers[id] = {fx, fy};
          } else if (ev.type == SDL_EVENT_FINGER_MOTION && photoFingers.count(id)) {
            const ImVec2 was = photoFingers[id];
            const float dx = (fx - was.x) / float(ph), dy = (fy - was.y) / float(ph);
            if (photoFingers.size() == 1) photoCam.turn(-3.f * dx, 2.f * dy);
            else {
              ImVec2 other = photoFingers.begin()->first == id ? std::next(photoFingers.begin())->second : photoFingers.begin()->second;
              const float a = std::hypot(was.x - other.x, was.y - other.y), b = std::hypot(fx - other.x, fy - other.y);
              if (a > 1.f && b > 1.f) photoCam.nearer(std::log(b / a));
              photoCam.aim(-0.5f * dx, 0.5f * dy);
            }
            photoFingers[id] = {fx, fy};
          } else photoFingers.erase(id);
        } else if (paused) {
          if (ev.type == SDL_EVENT_FINGER_DOWN) if (const MenuTap* tap = display.tapped(fx, fy)) pauseDo(tap->key);
        } else if (!inMenu) {
          if (ev.type == SDL_EVENT_FINGER_DOWN) touch.down(id, fx, fy);
          else if (ev.type == SDL_EVENT_FINGER_MOTION) touch.move(id, fx, fy);
          else touch.up(id);
        } else if (const MenuTap* tap = ev.type == SDL_EVENT_FINGER_DOWN ? display.tapped(fx, fy) : nullptr) {
          if (tap->key == "Rev") revFinger = id;
          else menuTap(*tap);
        } else if (id == revFinger && ev.type != SDL_EVENT_FINGER_MOTION) revFinger = -1;
        continue;
      }
      if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) touch.letGo();
      if (inMenu && setting) { setKeys(ev); continue; }
      if (inMenu) {
        const auto rows = rowsNow();
        auto here = [&]() { std::string note; return groupsNow(note)[size_t(walk.page())].rows[size_t(walk.row())].key; };  // (not on the names)
        auto across = [&](int d) { if (walk.onNames()) walk.turn(d, rows); else change(here(), d); };
        // (held down, only what is quick to change and has far to go runs on)
        auto runsOn = [](const std::string& k) { return k == "B" || k == "H" || k == "12" || k == "34" || k == "Paint" || k == "Volume"; };
        if (ev.type == SDL_EVENT_KEY_DOWN) {
          const SDL_Keycode key = ev.key.key;
          const bool held = ev.key.repeat;
          const int d = (ev.key.mod & SDL_KMOD_SHIFT) ? -1 : 1;
          if (key == SDLK_UP) walk.move(-1, rows);
          else if (key == SDLK_DOWN) walk.move(1, rows);
          else if (key == SDLK_PAGEUP) walk.turn(-1, rows);
          else if (key == SDLK_PAGEDOWN) walk.turn(1, rows);
          else if (key == SDLK_LEFT || key == SDLK_RIGHT) { if (!held || (!walk.onNames() && runsOn(here()))) across(key == SDLK_LEFT ? -1 : 1); }
          else if (key == SDLK_TAB) { if (!held) change("Tab", d); }
          else if (key >= SDLK_1 && key <= SDLK_4) change(key <= SDLK_2 ? "12" : "34", key == SDLK_1 || key == SDLK_3 ? -1 : 1);
          else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) { if (!held) go = true; }
          else if (key == SDLK_ESCAPE) { if (!held) quit = true; }
          else if (key == SDLK_Q) { if (!held) goQuick = true; }
          else if (key == SDLK_Y) { if (!held) goToday = true; }
          else if (key == SDLK_W) { if (!held) { watchBest(); break; } }
          else if (key >= SDLK_A && key <= SDLK_Z && (!held || key == SDLK_B)) change(std::string(1, char('A' + (key - SDLK_A))), d);
        }
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) switch (ev.gbutton.button) {
          case SDL_GAMEPAD_BUTTON_DPAD_UP: walk.move(-1, rows); break;
          case SDL_GAMEPAD_BUTTON_DPAD_DOWN: walk.move(1, rows); break;
          case SDL_GAMEPAD_BUTTON_DPAD_LEFT: across(-1); break;
          case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: across(1); break;
          case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: walk.turn(-1, rows); break;
          case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: walk.turn(1, rows); break;
          case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START: go = true; break;
          case SDL_GAMEPAD_BUTTON_NORTH: goQuick = true; break;
          case SDL_GAMEPAD_BUTTON_BACK: goToday = true; break;
          case SDL_GAMEPAD_BUTTON_WEST: watchBest(); break;
          default: break;
        }
        // (a finger's own events come as the mouse's too: those are left out)
        if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID && !gTouch) {
          if (const MenuTap* t = display.tapped(ev.motion.x, ev.motion.y); t && t->row >= 0) walk.open(walk.page(), t->row);
        }
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID) {
          if (const MenuTap* t = display.tapped(ev.button.x, ev.button.y)) {
            MenuTap tap = *t;
            if (ev.button.button == SDL_BUTTON_RIGHT) tap.step = -tap.step;
            menuTap(tap);
          }
        }
        if (ev.type == SDL_EVENT_MOUSE_WHEEL && ev.wheel.y != 0.f) walk.move(ev.wheel.y > 0.f ? -1 : 1, rows);
        if (go || goQuick || goToday) drive();
        else walk.keepWithin(rowsNow());
        continue;
      }
      if (photo) {
        if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) switch (ev.key.key) {
          case SDLK_ESCAPE: case SDLK_P: case SDLK_BACKSPACE: photograph(false); break;
          case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: photoTake = true; break;
          case SDLK_X: photoButton("blur"); break;
          case SDLK_Z: photoCam.nextStop(ev.key.mod & SDL_KMOD_SHIFT ? -1 : 1); break;
          default: break;
        }
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) switch (ev.gbutton.button) {
          case SDL_GAMEPAD_BUTTON_SOUTH: photoTake = true; break;
          case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_START: photograph(false); break;
          case SDL_GAMEPAD_BUTTON_WEST: photoButton("blur"); break;
          case SDL_GAMEPAD_BUTTON_NORTH: photoCam.nextStop(); break;
          default: break;
        }
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID) {
          if (const MenuTap* t = display.tapped(ev.button.x, ev.button.y)) photoButton(t->key);
          else (ev.button.button == SDL_BUTTON_LEFT ? photoTurns : photoAims) = true;
        }
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) (ev.button.button == SDL_BUTTON_LEFT ? photoTurns : photoAims) = false;
        if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID) {
          int pw = 1, ph = 1;
          SDL_GetWindowSize(win, &pw, &ph);
          const float dx = ev.motion.xrel / float(ph), dy = ev.motion.yrel / float(ph);
          if (photoTurns) photoCam.turn(-3.f * dx, 2.f * dy);
          if (photoAims) photoCam.aim(-dx, dy);
        }
        if (ev.type == SDL_EVENT_MOUSE_WHEEL) photoCam.nearer(0.1f * ev.wheel.y);
        continue;
      }
      if (paused) {
        const int n = int(pauseRows().size());
        int by = 0, step = 1;
        bool yes = false;
        if (ev.type == SDL_EVENT_KEY_DOWN) {
          if (ev.key.key == SDLK_UP) by = -1;
          if (ev.key.key == SDLK_DOWN) by = 1;
          if (pauseSettings && (ev.key.key == SDLK_LEFT || ev.key.key == SDLK_RIGHT)) { step = ev.key.key == SDLK_LEFT ? -1 : 1; if (pauseRow < n - 1 && (!ev.key.repeat || pauseRows()[size_t(pauseRow)].key == "Volume")) pauseDo(pauseRows()[size_t(pauseRow)].key, step); continue; }
          if (ev.key.repeat && by == 0) continue;
          yes = ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER || ev.key.key == SDLK_SPACE;
          if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_P) { if (pauseSettings) pauseDo("done"); else pause(false); continue; }
        }
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
          if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP) by = -1;
          if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) by = 1;
          yes = ev.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH;
          if (pauseSettings && pauseRow < n - 1 && (ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT || ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) { yes = true; step = ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? -1 : 1; }
          if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START || ev.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) { if (pauseSettings) pauseDo("done"); else pause(false); continue; }
        }
        if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID) if (const MenuTap* t = display.tapped(ev.motion.x, ev.motion.y)) pauseRow = t->row;
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID) if (const MenuTap* t = display.tapped(ev.button.x, ev.button.y)) { pauseRow = t->row; yes = true; if (ev.button.button == SDL_BUTTON_RIGHT) step = -1; }
        pauseRow = (pauseRow + by + n) % n;
        if (yes) pauseDo(pauseRows()[size_t(pauseRow)].key, step);
        continue;
      }
      if (watching) continue;
      if (mouseSteers() && !showMixer) {
        if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID) {
          int pw = 1, ph = 1;
          SDL_GetWindowSize(win, &pw, &ph);
          gMouse.moved(ev.motion.xrel, float(pw));
        }
        if ((ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) && ev.button.which != SDL_TOUCH_MOUSEID) {
          const bool down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
          if (gControls == 3) {  // (the pedals are the other hand's: the buttons are the gears)
            if (down && ev.button.button == SDL_BUTTON_LEFT) shift(1);
            if (down && ev.button.button == SDL_BUTTON_RIGHT) shift(-1);
          } else {
            if (ev.button.button == SDL_BUTTON_LEFT) mouseGo = down;
            if (ev.button.button == SDL_BUTTON_RIGHT) mouseStop = down;
          }
          if (ev.button.button == SDL_BUTTON_MIDDLE) mouseHand = down;
        }
        if (ev.type == SDL_EVENT_MOUSE_WHEEL && ev.wheel.y != 0.f) shift(ev.wheel.y > 0.f ? 1 : -1);
      }
      if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST && !shot && !vidPath && !hired && !autodrive && !carShow && fpsFor <= 0.0) { pause(true); continue; }
      if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
        if (ev.key.key == SDLK_ESCAPE) pause(true);
        else {
          if (gControls == 0) if (const bool w = gBind.meant(gWasd ? Bindings::Wasd : Bindings::Plain, int(ev.key.scancode)) == Bindings::Wasd; w != gWasd) { gWasd = w; choices.wasd = w; keepSettings(); }
          for (int a = 0; a < kActions; ++a) {
          const auto of = gBind.of(keySet(), Action(a));
          if (int(ev.key.scancode) == of[0] || int(ev.key.scancode) == of[1]) act(Action(a), (ev.key.mod & SDL_KMOD_SHIFT) != 0);
          }
        }
      }
      if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) pause(true);
        else for (int a = 0; a < kActions; ++a) {
          const auto of = gBind.of(keySet(), Action(a));
          if (int(ev.gbutton.button) == of[2] || int(ev.gbutton.button) == of[3]) act(Action(a), false);
        }
      }
    }
    if (inMenu && setting && asked && setCol >= 2)
      for (int i = 0; i < 2 * pad::kAxes && asked; ++i) {
        const float v = padPull(pad, pad::kAxis + i);
        if (v < 0.3f) axisHeld[size_t(i)] = false;
        else if (v > 0.6f && !axisHeld[size_t(i)]) answer(pad::kAxis + i);
      }
    if (setting) alone = 0.f;
    // (an axis set to something that is pressed: pressed half way)
    for (int a = 0; a < kActions; ++a) {
      const auto of = gBind.of(keySet(), Action(a));
      const bool on = std::max(pad::isAxis(of[2]) ? padPull(pad, of[2]) : 0.f, pad::isAxis(of[3]) ? padPull(pad, of[3]) : 0.f) > 0.5f;
      if (on && !axisWas[size_t(a)] && !inMenu && !paused && !watching && !photo && !later) act(Action(a), false);
      axisWas[size_t(a)] = on;
    }
    // (only in a window somebody could be looking at)
    if (later) {}
    else if (wanted >= 0 && inMenu && SDL_GetTicksNS() - wantedAt > kSettleNs) soon(bringTrack);
    else if (inMenu && mayShow && choices.alone < 2 && alone > aloneAfter && (aloneSet || (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS))) soon(show);
    else if (watching && heldChoices) { if (gamePtr->playing() ? gamePtr->watchedAll() : gamePtr->replaying()->over()) endReplay(); }
    else if (watching && (shown > kShow || stopped > 8.f)) soon(show);  // the next
    Game& game = *gamePtr;
    // (a screenshot run keeps its own clock, 1/60 s a frame: the same picture
    // whatever the frame rate, in a window or offscreen without vsync)
    static uint64_t frameNo = 0;
    const uint64_t stepNs = vidPath ? uint64_t(1000000000.0 / double(vidFps)) : 16666667ull;
    const uint64_t now = (shot || vidPath) ? start + frameNo++ * stepNs : SDL_GetTicksNS();
    // (the first pictures of a place take long, its shaders and textures on their way to the graphics: none of that is driven)
    const float dt = std::min(float(now - last) * 1e-9f, fresh > 0 ? 0.05f : 1e9f);
    fresh = std::max(fresh - 1, 0);
    last = now;
#if ES_WEB
    const bool covered = EM_ASM_INT({ return Module.waiting || !Module.at ? 1 : 0; });  // (the page still covers the game, until a click)
#else
    constexpr bool covered = false;
#endif
    if (covered) alone = 0.f;
    else if (std::exchange(opening, false) && inMenu) { inMenu = false; beginRace(); }
    alone = inMenu ? alone + std::min(dt, 0.1f) : 0.f;
    if (watching) {
      shown += std::min(dt, 0.1f);
      const bool still = shown > 20.f && std::fabs(game.car().speedMs()) < 1.f;
      stopped = still || game.playerFinish() >= 0.f ? stopped + std::min(dt, 0.1f) : 0.f;
    }

    // the race is over: once the others are home, or have had eight seconds more (priors)
    if (const float home = game.playerFinish(); !game.racing() || home < 0.f) cardShown = false;
    else if (!cardShown && !inMenu && !paused && !watching && !carShow && !photo && ((!autodrive && !looked) || std::getenv("ES_CARD"))) {
      const float since = game.raceClock() - home;
      const auto& all = game.field().racers();
      const bool allHome = std::all_of(all.begin(), all.end(), [](const Racer& r) { return r.finishTime >= 0.f || r.retired; });
      if (since > (allHome ? 3.f : 8.f)) { cardShown = true; paused = true; pauseSettings = false; touch.letGo(); showCard(); }
    }

    if (photo) {
      // held: round the car and up (arrows, the left stick), where it looks (WASD, the right stick), nearer and farther (R F, the triggers), the lens (Q E, the shoulders)
      const bool* ks = SDL_GetKeyboardState(nullptr);
      const auto held = [&](SDL_Scancode plus, SDL_Scancode minus) { return float(ks[plus]) - float(ks[minus]); };
      const auto stick = [&](SDL_GamepadAxis a) { const float v = pad ? SDL_GetGamepadAxis(pad, a) / 32767.f : 0.f; return std::fabs(v) > 0.12f ? v : 0.f; };
      const auto button = [&](SDL_GamepadButton b) { return pad && SDL_GetGamepadButton(pad, b) ? 1.f : 0.f; };
      const float by = std::min(dt, 0.1f);
      photoCam.turn(by * 1.2f * (held(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT) + stick(SDL_GAMEPAD_AXIS_LEFTX)), by * 0.8f * (held(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN) - stick(SDL_GAMEPAD_AXIS_LEFTY)));
      photoCam.aim(by * 0.5f * (held(SDL_SCANCODE_D, SDL_SCANCODE_A) + stick(SDL_GAMEPAD_AXIS_RIGHTX)), by * 0.5f * (held(SDL_SCANCODE_W, SDL_SCANCODE_S) - stick(SDL_GAMEPAD_AXIS_RIGHTY)));
      photoCam.nearer(by * (held(SDL_SCANCODE_R, SDL_SCANCODE_F) + stick(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - stick(SDL_GAMEPAD_AXIS_LEFT_TRIGGER)));
      photoCam.longer(by * (held(SDL_SCANCODE_E, SDL_SCANCODE_Q) + button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) - button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)));
      photoSaidFor -= dt;
    }

    // a mouse that steers gives up its pointer while it does
    {
      const bool want = mouseSteers() && !gTouch && !inMenu && !paused && !watching && !carShow && !showMixer && !autodrive;
      if (want != mouseHeld) {
        mouseHeld = want;
        SDL_SetWindowRelativeMouseMode(win, want);
        mouseGo = mouseStop = mouseHand = false;
        if (inMenu) gMouse.centre();
      }
#if ES_WEB
      // (Escape frees the pointer, and the browser keeps that key to itself: it is the player's pause)
      static bool locked = false;
      const bool is = want && EM_ASM_INT({ return document.pointerLockElement ? 1 : 0; });
      if (want && locked && !is) pauseNow = true;
      locked = is;
#endif
    }

    // input
    DriverKeys k;
    bool shifts = false;  // the gearbox changes by itself
    const auto keyDown = [&](Action a) {
      const auto of = gBind.of(keySet(), a);
      const bool* ks = SDL_GetKeyboardState(nullptr);
      return (of[0] != Bindings::kNone && ks[of[0]]) || (of[1] != Bindings::kNone && ks[of[1]]);
    };
    const auto padOf = [&](Action a) { const auto of = gBind.of(keySet(), a); return std::max(padPull(pad, of[2]), padPull(pad, of[3])); };
    if (!inMenu) revFinger = -1;
    {
      static int placed = 0;
      if (game.placed() != placed) { placed = game.placed(); gMouse.centre(); }  // (back on the track, or at the start: the wheel straight)
      gMouse.settle(paused ? 0.f : std::min(dt, 0.1f), game.car().speedMs());
      const bool hold = !inMenu && !paused && !watching && !photo && mustHold(game) && (keyDown(Action::Restart) || padOf(Action::Restart) > 0.5f);
      gRestartHeld = hold ? gRestartHeld + std::min(dt, 0.1f) : 0.f;
      if (gRestartHeld > kRestartHold) { gRestartHeld = 0.f; startAgain(game); }
    }
    // (the mixer's own slider sets the volume too)
    if (const int v = int(std::lround(100.f * gVolume)); v != choices.volume && !SDL_GetMouseState(nullptr, nullptr)) { choices.volume = v; keepSettings(); }
    if (carShow) { k.padActive = true; k.padBrake = 1.f; k.handbrake = true; }
    else if (inMenu) {  // the car idles in the showroom, and revs while R or a gamepad's trigger is held
      k.padActive = true;
      k.padBrake = 1.f;
      static const bool always = SDL_getenv("ES_REV") != nullptr;  // (checks)
      const float pull = pad ? SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.f : 0.f;
      k.padThrottle = always || revFinger != -1 || SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_R] ? 1.f : pull > 0.04f ? pull : 0.f;
      revved = k.padThrottle > 0.f ? 5.f : revved - dt;
    }
    else {
    const bool* ks = SDL_GetKeyboardState(nullptr);
    if (finePedals()) {
      // fine keys, by position on the keyboard (scancodes, whatever the layout)
      static const SDL_Scancode th[4] = {SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R};
      static const SDL_Scancode br[4] = {SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F};
      static const SDL_Scancode st[4] = {SDL_SCANCODE_M, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH};
      k.fine = true;
      for (int i = 0; i < 4; ++i) {
        k.fineKeys.throttle[i] = ks[th[i]];
        k.fineKeys.brake[i] = ks[br[i]];
        k.fineKeys.steer[i] = ks[st[i]];
      }
      gFineSeen = k.fineKeys;
      k.handbrake = mouseHand;
      if (gControls == 3) { k.mouse = true; k.mouseSteer = -gMouse.steer(); }
    } else {
      k.up = keyDown(Action::Throttle);
      k.down = keyDown(Action::Brake);
      k.left = keyDown(Action::SteerLeft) && gControls != 2;  // (the mouse alone steers: two hands on one wheel pull against each other)
      k.right = keyDown(Action::SteerRight) && gControls != 2;
      k.handbrake = mouseHand;
      if (gControls == 2) {
        k.mouse = true;
        k.mouseSteer = -gMouse.steer();
        k.up = k.up || mouseGo;
        k.down = k.down || mouseStop;
      }
    }
    k.handbrake = k.handbrake || keyDown(Action::Handbrake) || padOf(Action::Handbrake) > 0.5f;
    k.clutch = keyDown(Action::Clutch) || padOf(Action::Clutch) > 0.5f;
    if (pad) {
      const float right = gBind.shaped(padOf(Action::SteerRight)) - gBind.shaped(padOf(Action::SteerLeft)), go = padOf(Action::Throttle), stop = padOf(Action::Brake);
      if (right != 0.f || go > 0.02f || stop > 0.02f) {
        k.padActive = gPadSeen = true;
        k.padSteer = -right;
        k.padThrottle = go;
        k.padBrake = stop;
      }
    }
    }
    {
      // held: a look behind (Tab; B too, where it is not the handbrake; a gamepad's right stick pressed, or its pad's down)
      const bool behind = keyDown(Action::LookBack) || padOf(Action::LookBack) > 0.5f || (gTouch && touch.lookBack());
      game.lookBack(!inMenu && !paused && (behind || SDL_getenv("ES_LOOK_BACK")));
    }
    if (gTouch && !inMenu && !paused && !watching && !carShow) {
      const ImVec2 size = ImGui::GetIO().DisplaySize;
      touch.layOut(size.x, size.y, gGears == 1, game.car().spec().partTime, renderer.dark(), game.car().electric() && gGears == 0);
      if (!k.up && !k.down && !k.left && !k.right && !k.fine && !k.padActive) {
        k.padActive = true;
        k.padSteer = -touch.steer();
        k.padThrottle = touch.throttle();
        k.padBrake = touch.brake();
      }
      k.handbrake = k.handbrake || touch.handbrake();
      for (const TouchButton b : touch.pressed())
        switch (b) {
          case TouchButton::ShiftUp: game.shiftUp(); if (gGears == 0) game.holdGear(4.f); break;
          case TouchButton::ShiftDown: game.shiftDown(); if (gGears == 0) game.holdGear(4.f); break;
          case TouchButton::Reverse: game.reverse(); break;
          case TouchButton::Camera: nextView(); break;
          case TouchButton::Reset: game.resetToTrack(); break;
          case TouchButton::Start: startAgain(game); break;
          case TouchButton::Low: game.toggleLowRange(); break;
          case TouchButton::DiffLock: game.toggleDiffLock(); break;
          case TouchButton::Winch: game.winch(); break;
          case TouchButton::Lamps: dipped = !dipped; break;
          case TouchButton::RegenLess: game.setRegen(game.regen() - 1); break;
          case TouchButton::RegenMore: game.setRegen(game.regen() + 1); break;
          case TouchButton::Menu: {
            SDL_Event leave{};
            leave.type = SDL_EVENT_KEY_DOWN;
            leave.key.key = SDLK_ESCAPE;
            SDL_PushEvent(&leave);
            break;
          }
          case TouchButton::Handbrake: case TouchButton::LookBack: break;
        }
      if (gGears == 0) shifts = true;
    }
    display.setTouch(gTouch && !inMenu && !paused && !watching ? &touch : nullptr);
    // the picture is as large as the graphics keep up with (ES_FIT=1: in a check too, ES_FIT=0: never)
    static const bool phone = std::getenv("ES_PHONE") != nullptr, fits = std::getenv("ES_FIT") ? std::atoi(std::getenv("ES_FIT")) != 0 : phone || !looked;
    if (fits) {
      static FrameFit fit;
      static int track = -1, quality = -1;
      if (track != choices.track || quality != choices.quality) { track = choices.track; quality = choices.quality; const Quality& q = qualities()[size_t(quality)]; fit = phone || ES_WEB ? FrameFit() : FrameFit(q.fps, q.least); renderer.setShare(1.f); }
      if (!inMenu && !paused && fit.frame(phone || ES_WEB ? dt : 0.001f * renderer.graphicsMs())) {
        renderer.setShare(fit.share());
        std::fprintf(stderr, "picture: %.0f %% of its size\n", double(100.f * fit.share()));
      }
    }
    if (autodrive && !inMenu) {
      game.autodrive(k);
      // ES_AUTODRIVE=skid: a handbrake slide after 6 s (for checking marks and squeal)
      const double t = double(now - start) * 1e-9;
      if (std::string(SDL_getenv("ES_AUTODRIVE")) == "skid" && t > 6.0 && t < 7.2) {
        k.padSteer = 1.f; k.handbrake = true; k.padThrottle = 0;
      }
      // ES_AUTODRIVE=reverse: backwards from a standstill, gently, then ahead again after 9 s
      if (std::string(SDL_getenv("ES_AUTODRIVE")) == "reverse") {
        k = DriverKeys{};
        k.up = std::fmod(t, 1.0) < 0.5;
        if (t < 9.0) { if (game.car().gear() >= 0) game.shiftDown(); }
        else if (game.car().gear() < 1) game.shiftUp();
      }
      // ES_AUTODRIVE=creep: first gear and no pedal; reverse asked for in vain after 9 s
      if (std::string(SDL_getenv("ES_AUTODRIVE")) == "creep") {
        k = DriverKeys{};
        if (t < 9.0) { if (game.car().gear() < 1) game.shiftUp(); }
        else if (t < 9.1) game.reverse();
      }
      // ES_AUTODRIVE=drift: a tug of the handbrake, then a slide of 30 degrees to the left held on the arrow keys (start it moving with ES_OFF_ROAD=0,16)
      if (std::string(SDL_getenv("ES_AUTODRIVE")) == "drift") {
        k = DriverKeys{};
        const M3 R = game.car().rot().toMat3();
        const float slip = -std::atan2(dot(game.car().vel(), R.col(1)), dot(game.car().vel(), R.col(0)));
        k.up = t > 0.45;
        k.handbrake = t > 0.3 && t < 0.6;
        k.left = t < 0.9 || slip < 0.45f;
        k.right = t >= 0.9 && slip > 0.65f;
      }
      // ES_AUTODRIVE=grass: steer off onto the grass after 5 s (soil tracks)
      if (std::string(SDL_getenv("ES_AUTODRIVE")) == "grass" && t > 5.0 && t < 6.5) k.padSteer = -1.f;
      static float cool = 0;
      cool -= dt;
      if (cool <= 0 && !game.car().electric() && game.car().engineRpm() > 6000 && game.car().gear() < 4) { game.shiftUp(); cool = 0.5f; }
    }

    // physics, then the sound follows it
    while (audio.synth.readMeters(meters)) {}
    const float ahead = meters.state.turbo.chargePa > 0.f ? meters.state.turbo.chargePa : 101325.f;
    if (!game.playing()) {  // (a race watched again has what was chosen then)
      game.setWeather(choices.weather);
      game.setHour(choices.hour);
      game.setOil(choices.oil);
      game.setDamage(choices.damage == 0 && !game.replaying());
      game.setHelp(gLine == 1 && !inMenu && !watching, gSteerHelp == 1 && !inMenu && !watching);
    }
    const bool gearsByThemselves = gTouch ? gGears == 0 : gAutoGears == 1;
    if (!gTouch && gearsByThemselves && !inMenu && !paused && !watching && !carShow && !hired && !autodrive) shifts = true;
    game.setDay({choices.setup, choices.weather, choices.hour, (gLine ? LapDay::kLine : 0) + (gSteerHelp ? LapDay::kSteering : 0) + (gearsByThemselves ? LapDay::kGears : 0)});
    game.setHeadMotion(kHeadScale[gHead]);
    renderer.setKmh(gKmh);
    audio.held.store(paused);
    if (paused) {}
    else if (game.playing()) {
      constexpr float kFaster = 4.f, kMost = 0.05f;  // (and no more than so many seconds' work a picture: a slow machine goes as fast as it can)
      const bool held = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE] || (pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH));
      game.watch(std::min(dt, 0.1f) * (faster || held ? kFaster : 1.f), kMost);
    } else game.catchUp(k, dt, ahead, shifts);
    if (!watching && game.regen() != choices.regen) { choices.regen = game.regen(); keep(); }
    if (const LapTimer& lt = game.lap(); !watching && lt.sittingBest() > 0.f && lt.stage() == (game.track().finish() > 0.f))
      if (auto& kept = sitting[here()]; kept.first <= 0.f || lt.sittingBest() < kept.first) kept = {lt.sittingBest(), lt.sittingLap()};
    // a new best lap is saved at once
    if (game.lap().stage() == (game.track().finish() > 0.f) && game.lap().bestVersion() != savedBest) {
      savedBest = game.lap().bestVersion();
      if (!recordsDir.empty() && !watching) {
        game.saveBest(lapPath(sel));
        if (challenge) {  // (and the car's record here, if it is quicker than that too)
          LapTimer lt(game.track().length(), 3, game.track().finish());
          const std::string own = recordPath(recordsDir, cars[size_t(sel)].stem, choices.track);
          if (!lt.loadBest(own, game.trackId()) || lt.bestLap() > game.bestLap()) game.saveBest(own);
        }
      }
    }
    const RaceCar& car = game.car();
    es::Controls c;
    c.external = true;
    c.externalRpm = car.engineRpm();
    c.externalSpeedMs = car.speedMs();
    c.externalTorqueNm = car.motorTorqueNm();
    c.externalRunning = car.damage().power() > 0.f;
    c.externalPower = car.electric() ? 1.f : car.damage().power();
    for (int a = 0; a < 2; ++a) { c.motorOn[a] = car.damage().axleDrives(a); c.motorTurns[a] = !car.damage().shaftOut(a); }
    c.throttle = car.heardThrottle();
    c.externalShiftCut = car.shiftCut();
    c.externalAntiLag = car.spec().antiLag;
    c.externalLimiter = car.engine().limiter;
    c.externalLeftOut = car.torqueLeftOut();
    c.gear = car.gear();
    tyresHeard(car, c.tyres);
    c.airSpeedMs = car.airSpeed();
    c.dragArea = car.dragArea();
    c.blow = car.blow();
    if (game.cameraMode() == CameraMode::Cockpit && !inMenu) c.hearing = game.dazedHearing();
    c.rain = game.rainOnCar();
    c.echoes = game.echoes();
    if ((game.cameraMode() == CameraMode::Trackside || game.following() >= 0) && !inMenu) {
      // as television does: heard from where the camera stands, theirs as the others' (below), coming, passing and going
      const Camera tv = game.camera();
      const V3 f = norm(V3{tv.at.x - tv.eye.x, tv.at.y - tv.eye.y, 0.f}), d = car.pos() - tv.eye, v = game.cameraMode() == CameraMode::Trackside ? car.vel() : car.vel() - game.followed().vel();
      c.beside = {true, d.x * f.x + d.y * f.y, -d.x * f.y + d.y * f.x, d.z, v.x * f.x + v.y * f.y, -v.x * f.y + v.y * f.x, v.z};
      {
        const TrackHit h = game.track().query(tv.eye.x, tv.eye.y);
        c.beside.near = len(tv.eye - game.track().centre(h.s));
      }
      c.echoes = game.echoesOf(car, tv.eye, f);
      for (int k = 0; k < c.echoes.n; ++k) c.echoes.e[k].z = d.z;
    }
    audio.synth.setControls(c);
    // the co-driver reads the road out
    if ((game.lap().stage() || game.field().timed()) && !choices.voice) bringVoice();
    if (paused) {}
    else if (inMenu || car.damage().power() <= 0.f || !(game.lap().stage() || game.field().timed()) || choices.voice) {
      if (talkingFor > 0.f) speechQueue.hush();
      talkingFor = 0.f;
    } else {
      talkingFor = std::max(talkingFor - dt, 0.f);
      float gap = 0.12f;
      for (const std::string& w : noteReader.read(game.coDriver(), game.along(), std::max(car.speedMs(), 0.f), talkingFor > 0.f))
        if (const int p = speechPack.find(w); p >= 0 && speechQueue.say(p, gap)) { talkingFor += gap + speechPack.seconds(p); gap = 0.05f; }
    }
    audio.synth.setListener(game.cameraMode() != CameraMode::Cockpit ? es::ListenerPos::ExteriorRear : es::ListenerPos::Cabin);
    audio.synth.setEar(game.style().eye.x, game.style().eye.y, game.style().eye.z);
    audio.synth.setClosed(game.style().closed);
    {
      const Damage& d = game.car().damage();
      unsigned open = 0;
      const Pane panes[es::Listener::kPanes] = {Pane::Rear, Pane::FrontLeft, Pane::FrontRight, Pane::BackLeft, Pane::BackRight};
      for (int i = 0; i < es::Listener::kPanes; ++i) if (d.gone(panes[i])) open |= 1u << i;
      audio.synth.setOpen(open);
    }
    audio.synth.setMounts(car.spec().engineMounts, car.spec().bushes);
    audio.synth.pollConfig();

    display.fit();
    driving = inMenu ? 0.f : paused ? driving : driving + dt;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    gRefsPending = refs.pending();
    display.setMainBeam(renderer.mainBeam());
    if (inMenu) {
      const Challenge c = offered();
      const auto car = std::find_if(cars.begin(), cars.end(), [&](const CarEntry& e) { return e.stem == c.car; });
      display.offer(c.today ? "TODAY'S CHALLENGE" : "A FRIEND'S CHALLENGE", std::string(Track::layoutName(c.track)) + (car == cars.end() ? "" : ", " + car->title) + (c.beat > 0.f ? ", " + fmtTime(c.beat) : c.weather == 0 ? "" : std::string(", ") + weatherName(c.weather, Track::layoutCover(c.track) == Cover::Snow)));
    }
    if (inMenu && setting) {
      std::vector<BindRow> rows;
      for (int a = 0; a < kActions; ++a) {
        BindRow r{kActionNames[size_t(a)].name, {}, ""};
        const auto of = gBind.of(keySet(), Action(a));
        for (int i = 0; i < 4; ++i) r.of[size_t(i)] = i < 2 ? keyName(of[size_t(i)]) : padName(of[size_t(i)]);
        if (keySet() == Bindings::Fine && a < 4) { r.fixed = true; r.of[0] = a == 0 ? "Q W E R" : a == 1 ? "A S D F" : a == 2 ? "M ," : ". /"; r.of[1].clear(); if (gControls == 3 && a >= 2) r.of[0] = "the mouse"; }
        rows.push_back(r);
      }
      char b[80];
      std::snprintf(b, sizeof b, gBind.dead > 0.f ? "The first %d%% of its way does nothing" : "None", int(std::lround(100.f * gBind.dead)));
      rows.push_back({"Stick's dead zone", {}, b});
      std::snprintf(b, sizeof b, gBind.soft > 0.f ? "%d%% softer about the middle" : "Straight", int(std::lround(100.f * gBind.soft)));
      rows.push_back({"Stick's middle", {}, b});
      rows.push_back({"All as it came", {}, "Enter: puts every key and button back"});
      display.bindings(finePedals() ? "Keys and buttons: the fine keys" : "Keys and buttons", rows, setRow, setCol, asked, setSaid,
                       asked ? "Esc: leave it as it was" : gPadSeen ? padName(pad::South) + ": set it    " + padName(pad::West) + ": empty it    D-pad: choose    " + padName(pad::East) + ": back" : "Enter: set it    Delete: empty it    arrows: choose    Esc: back");
    } else if (inMenu) { std::string note; const auto groups = groupsNow(note); if (revved > 0.f) note = engineFacts(game.config()); menu(display, cars, sel, groups, walk, note, audioOk); if (wanted >= 0 && !later) display.coming(Track::layoutName(wanted)); } else if (photo) {
      char set[120], stop[16] = "All sharp";
      if (photoCam.stop() > 0.f) std::snprintf(stop, sizeof stop, "f/%.2g", photoCam.stop());
      std::snprintf(set, sizeof set, "%.0f mm lens, %.1f m away, %s%s", photoCam.lens(), photoCam.distance(), photoCam.stop() > 0.f ? stop : "all of it sharp", photoBlur == 0 ? ", camera held still" : photoBlur == 1 ? ", camera turned after the car" : photoBlur == 2 ? ", camera carried beside the car" : ", movement frozen");
      display.photo(set, stop, photoBlur == 0 ? "Still" : photoBlur == 1 ? "Turning" : photoBlur == 2 ? "Alongside" : "Frozen", gTouch ? "One finger: round the car. Two: nearer, and where to look" : "Drag or arrows: round the car   right drag or WASD: where to look   wheel or R F: nearer   Q E: lens   Z: focus   X: blur   Enter: take   Esc: back",
                    photoSaidFor > 0.f ? photoSaid.c_str() : "");
    }
    else if (paused) { if (raceCard) display.pauseMenu(pauseRows(), pauseRow, cardTitle, cardLines); else display.pauseMenu(pauseRows(), pauseRow); }
    else if (watching && heldChoices) {
      const bool race = game.playing();
      const float at = race ? game.watched() : game.replaying()->time(), all = race ? game.tape()->seconds : game.replaying()->duration();
      std::vector<std::pair<const char*, const char*>> buttons;  // (right to left)
      if (gTouch) {
        buttons = {{"back", "BACK"}, {"photo", "PHOTO"}, {"camera", "CAMERA"}};
        if (race) { buttons.push_back({"next", "NEXT CAR"}); buttons.push_back({"faster", faster ? "SLOWER" : "FASTER"}); }
      }
      display.watch(((race ? watchedRace() : replayTitle) + "     now " + fmtTime(at)).c_str(), std::max(1.f - at / 0.5f, 1.f - (all - at) / 0.5f), buttons,
                    race ? "Left, Right: another car   C: camera   Space: faster   F: a photo   Esc: back" : "C: another camera   F: a photo     any other key: back");
    }
    else if (watching) {
      const float end = std::max(shown - (kShow - 0.7f), stopped - 7.3f);
      display.showNote((std::string(Track::layoutName(choices.track)) + ", " + cars[size_t(sel)].desc.substr(0, cars[size_t(sel)].desc.find(',')) + "     " + fmtHour(choices.hour) + ", " + weatherName(choices.weather, Track::layoutCover(choices.track) == Cover::Snow)).c_str(), std::max(1.f - shown / 0.7f, end / 0.7f));
    }
    else if (!noHud) hud(display, game, meters, showMixer, showDetails, driving, audio, audioOk);
    ImGui::Render();
    int w, h;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    Camera cam = game.camera();
    if (inMenu) {
      // the showroom: round the car at the start line
      const double t = double(now - start) * 1e-9;
      const float a = float(t * 0.25);
      cam.eye = car.pos() + V3{7.5f * std::cos(a), 7.5f * std::sin(a), 1.8f};
      // (a speedway's banking rises 3 m over that circle: over the ground there, and this side of the wall)
      if (const TrackHit h = game.track().query(cam.eye.x, cam.eye.y); game.track().kind() == TrackKind::Speedway) {
        const float wall = game.track().barrier(h.lateral) - 0.6f, over = std::fabs(h.lateral) - wall;
        if (over > 0.f) {
          const float hd = game.track().heading(h.s);
          cam.eye = cam.eye + V3{-std::sin(hd), std::cos(hd), 0} * (h.lateral > 0.f ? -over : over);
        }
        cam.eye.z = std::max(cam.eye.z, game.track().query(cam.eye.x, cam.eye.y).height + 1.2f);
      }
      // (aimed to the car's left, so that it stands right of the menu's list)
      cam.at = car.pos() + V3{1.5f * std::sin(a), -1.5f * std::cos(a), 0.05f};
      cam.up = {0, 0, 1};
      cam.fovYDeg = 45;
    }
    if (photo) {
      cam = Camera{};
      cam.eye = photoCam.eye([&](float x, float y) { return game.track().query(x, y).height; });
      cam.at = photoCam.at();
      cam.fovYDeg = photoCam.fovYDeg();
      cam.nearPlane = 0.2f;
    }
    renderer.setFocus(photo ? photoCam.spread() : 0.f, len(cam.at - cam.eye), photoTake);
    if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "top") {
      // overview for checks: above the circuit's middle, looking down
      cam.eye = {450, 450, 1900}; cam.at = {450, 451, 0}; cam.up = {0, 1, 0}; cam.fovYDeg = 50; cam.fog = false;
    }
    if (const char* v = SDL_getenv("ES_EYE")) {
      // for checks: from one spot on the track to another, "s,lateral,height,s,lateral,height"
      float e[6] = {};
      std::sscanf(v, "%f,%f,%f,%f,%f,%f", &e[0], &e[1], &e[2], &e[3], &e[4], &e[5]);
      auto spot = [&](float at, float lat, float h) {
        const float hd = game.track().heading(at);
        const V3 p = game.track().centre(at) + V3{-std::sin(hd), std::cos(hd), 0} * lat;
        return V3{p.x, p.y, p.z + h};
      };
      cam.eye = spot(e[0], e[1], e[2]); cam.at = spot(e[3], e[4], e[5]); cam.up = {0, 0, 1}; cam.fovYDeg = 50;
    }
    if (const char* v = SDL_getenv("ES_SHOT")) {
      // to match a photograph: "round,distance,height,lens[,aim right,aim up]": degrees round the car from its nose (left positive), m off,
      // m above the road, the lens in mm on 36 x 24 film, and where it points, m from the car's middle across the picture and up
      float e[6] = {30, 10, 1.6f, 100, 0, 0};
      std::sscanf(v, "%f,%f,%f,%f,%f,%f", &e[0], &e[1], &e[2], &e[3], &e[4], &e[5]);
      const V3 f = car.rot().rotate({1, 0, 0}), way = norm(V3{f.x, f.y, 0});
      const float a = e[0] * 0.0174533f;
      const V3 off = way * std::cos(a) + V3{-way.y, way.x, 0} * std::sin(a);
      const float road = game.track().query(car.pos().x, car.pos().y).height;
      cam.eye = V3{car.pos().x, car.pos().y, road + e[2]} + off * e[1];
      cam.at = car.pos() + V3{-off.y, off.x, 0} * e[4] + V3{0, 0, e[5]};
      cam.up = {0, 0, 1}; cam.fog = true;
      cam.fovYDeg = 2.f * std::atan(0.5f * 36.f * 9.f / 16.f / std::max(e[3], 8.f)) / 0.0174533f;  // (16:9, as wide as the film)
    }
    if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "back") {
      // looking back down the track from ahead of the car (scenery checks)
      const V3 f = car.rot().rotate({1, 0, 0});
      cam.eye = car.pos() + f * 30.f + V3{0, 0, 7.f}; cam.at = car.pos() - f * 80.f; cam.up = {0, 0, 1}; cam.fovYDeg = 60;
    }
    if (const char* v = SDL_getenv("ES_CAMERA"); v && (std::string(v) == "side" || std::string(v) == "rear")) {
      // close views for checking the model: three-quarter front or rear, 5 m off
      const M3 R = car.rot().toMat3();
      const bool front = std::string(v) == "side";
      const V3 off = R.mul(V3{front ? 3.6f : -3.6f, 3.2f, 0.4f});
      cam.eye = car.pos() + off; cam.at = car.pos() + V3{0, 0, -0.1f}; cam.up = {0, 0, 1}; cam.fovYDeg = 45; cam.fog = true;
    }
    if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v).rfind("ref_", 0) == 0) {
      // reference views of the whole car (for comparison and image work): square
      // on from the front, the left side, the rear, straight down, and a
      // three-quarter front view (side_r: the right side); framed for a car up to ~5 m long
      const M3 R = car.rot().toMat3();
      const std::string w = std::string(v).substr(4);
      V3 off{4.8f, 4.2f, 1.0f};
      cam.fovYDeg = 32;
      cam.up = {0, 0, 1};
      if (w == "front") off = {6.0f, 0, 0.45f};
      else if (w == "side") off = {0, 7.6f, 0.3f};
      else if (w == "side_r") off = {0, -7.6f, 0.3f};  // the right side, where the left is blocked
      else if (w == "rear") off = {-6.0f, 0, 0.45f};
      else if (w == "top") { off = {0, 0, 11.f}; cam.up = R.col(0); }
      else if (w == "low_rear") off = {-3.6f, 1.3f, -0.42f};  // under the tail and the nose, for the chassis
      else if (w == "low_front") off = {3.6f, 1.3f, -0.42f};
      // ES_REF_SCALE < 1 brings the camera closer and widens the lens to keep the
      // car's framing (for narrow streets, where 7.6 m to the side is a wall)
      if (const char* k = SDL_getenv("ES_REF_SCALE")) {
        const float f = std::clamp(float(SDL_atof(k)), 0.2f, 1.f);
        off = off * f;
        cam.fovYDeg = 2.f * std::atan(std::tan(0.5f * cam.fovYDeg * 0.0174533f) / f) / 0.0174533f;
      }
      cam.eye = car.pos() + R.mul(off); cam.at = car.pos() + V3{0, 0, -0.1f}; cam.fog = true;
    }
    if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "cabin") {
      // the dash and front seats, from between the headrests (checking interiors)
      const M3 R = car.rot().toMat3();
      const CarStyle st = carStyleFor(cars[size_t(sel)].stem);
      const V3 o{0.5f * (car.hardpoint(0).x + car.hardpoint(2).x), 0, car.spec().modelZ()};
      const bool single = std::fabs(st.eye.y) < 0.05f;
      cam.eye = car.pos() + R.mul(o + V3{st.eye.x - (single ? 0.12f : 0.22f), single ? 0.f : -0.04f, st.eye.z + (single ? 0.12f : 0.f)});
      cam.at = car.pos() + R.mul(o + V3{st.steeringWheel.x + 0.2f, single ? 0.f : 0.07f, st.steeringWheel.z - 0.10f});
      cam.up = {0, 0, 1}; cam.fovYDeg = 72; cam.nearPlane = 0.10f; cam.fog = true;
    }
    if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "wheel") {
      // close on the left front wheel, for checking tyre, rim and brake detail
      const M3 R = car.rot().toMat3();
      const V3 wheel = car.pos() + R.mul(V3{1.25f, 0.75f, -0.2f});
      cam.eye = wheel + R.mul(V3{0.5f, 1.3f, 0.25f}); cam.at = wheel; cam.up = {0, 0, 1}; cam.fovYDeg = 40; cam.fog = true;
    }
    if (const char* v = SDL_getenv("ES_CAMERA"); v && std::string(v) == "pillar") {
      // from the driver's eye, turned 40 degrees left and a little up: the left
      // A-pillar, where it meets the dash and the roof
      const M3 R = car.rot().toMat3();
      cam.at = cam.eye + R.mul(V3{7.7f, 6.4f, 1.2f});
    }
    if (carShow) {
      const V3 ctr = showOrigin + showFwd * (-5.2f) + V3{0.f, 0.f, 0.70f};
      const float theta = vidPath ? (6.2831853f * float(vidFrame) / float(vidTotal)) : (carShowAngleDeg * 0.0174532925f);
      const float dist = 18.2f, elev = 6.4f;
      cam.eye = ctr + showFwd * (dist * std::cos(theta)) + showLeft * (dist * std::sin(theta)) + V3{0.f, 0.f, elev};
      cam.at = ctr;
      cam.up = {0.f, 0.f, 1.f};
      cam.fovYDeg = 38.f;
      cam.fog = true;
    }
    // a window taller than wide sees as much across as a square one three quarters as wide as high would
    if (w > 0 && 4 * w < 3 * h) cam.fovYDeg = std::min(2.f * std::atan(std::tan(0.5f * cam.fovYDeg * 0.0174533f) * 0.75f * float(h) / float(w)) / 0.0174533f, 100.f);
    DrawExtras ex;
    if (game.following() >= 0) ex.centre = &game.followed();
    ex.brake = car.brakeLight() ? 1.f : 0.f;
    ex.reverse = car.gear() < 0 ? 1.f : 0.f;
    if (carShow) { ex.brake = 0.f; ex.reverse = 0.f; }
    if (const char* v = SDL_getenv("ES_LAMPS")) {  // checks: force "brake", "reverse" or both
      if (std::string(v).find("brake") != std::string::npos) ex.brake = 1.f;
      if (std::string(v).find("reverse") != std::string::npos) ex.reverse = 1.f;
    }
    ex.debris = &game.debris();
    ex.strewn = &game.strewn();
    ex.sparks = &game.sparks();
    ex.crumbs = &game.crumbs();
    static const bool noDust = std::getenv("ES_NO_DUST") != nullptr;  // (checks: what the plumes cost)
    if (!noDust) ex.dust = &game.dust();
    ex.parts = &game.parts();
    ex.cones = &game.cones();
    ex.people = &game.people();
    if (carShow)
      for (size_t i = 0; i < showCars.size(); ++i)
        ex.others.push_back({showCars[i].car.get(), gLivery == 1 ? int(i) % 11 : 0, &showCars[i].style, gLivery == 1 ? 11 + 7 * int(i) : 0});
    else if (game.racing())
      for (const Racer& r : game.field().racers())
        ex.others.push_back({r.car.get(), r.paint, &r.style, gLivery == 2 ? 0 : r.number, game.glassOf(ex.others.size())});
    {
      // where each of them is from the ears: the camera's place, facing along its view, level with the road
      es::OtherCarsState heard;
      const V3 f = norm(V3{cam.at.x - cam.eye.x, cam.at.y - cam.eye.y, 0.f});
      if (game.racing() && !carShow && !inMenu)
        for (size_t i = 0; i < std::min(game.field().racers().size(), size_t(es::kMaxOthers)); ++i) {
          const Racer& r = game.field().racers()[i];
          const V3 d = r.car->pos() - cam.eye;
          es::OtherCar& o = heard.car[i];
          o.x = d.x * f.x + d.y * f.y; o.y = -d.x * f.y + d.y * f.x; o.z = d.z;
          V3 v = r.car->vel();
          if (game.cameraMode() != CameraMode::Trackside) v = v - game.followed().vel();  // (every other view goes along with the car)
          o.vx = v.x * f.x + v.y * f.y; o.vy = -v.x * f.y + v.y * f.x; o.vz = v.z;
          o.rpm = r.car->engineRpm(); o.load = r.car->engine().load; 
          {
            // foot off (a crackle map keeps the fuel and fires it late: its table's closed throttle has that), or down with the fuel or spark cut
            const es::EngineCoreOut& e = r.car->engine();
            const bool off = r.car->heardThrottle() < 0.02f, cut = e.fuelCut || e.sparkCut || e.retardDeg > 0.f;
            o.held = cut && !off;
            o.fuelCut = off && (cut || r.car->throttle() > 0.02f);
          }
          o.running = r.car->damage().power() > 0.f;
          o.speed = std::fabs(r.car->speedMs());
          o.surface = -1;
          for (int w = 0; w < 4; ++w) if (r.car->wheel(w).grounded) { o.surface = soundSurface(r.car->wheel(w).surface); o.wet = std::min(r.car->wheelWetness(w), 1.f); break; }
          tyresHeard(*r.car, o.tyres);
          o.blow = r.car->blow();
          o.vent = r.heard.vent();
          if (d.x * d.x + d.y * d.y < 150.f * 150.f) {
            o.echoes = game.echoesOf(*r.car, cam.eye, f);
            for (int k = 0; k < o.echoes.n; ++k) o.echoes.e[k].z = d.z;
          }
          o.on = true;
          otherCars.setTable(int(i), cheapSound(r.preset));
        }
      {  // (in a menu too: nothing lands there, and the count goes on)
        const Parts& parts = game.parts();
        auto put = [&](const Parts::Struck& q, es::Landing& l) {
          const V3 d = q.at - cam.eye;
          l.x = d.x * f.x + d.y * f.y; l.y = -d.x * f.y + d.y * f.x; l.z = d.z;
          l.length = q.size.x; l.width = q.size.y; l.thick = q.size.z;
          l.speed = q.speed; l.soft = q.soft; l.board = q.board;
        };
        heard.landings.count = parts.strikes();
        for (uint32_t k = 0; k < std::min(parts.strikes(), Parts::kHeard); ++k) {
          put(parts.strike(parts.strikes() - 1 - k), heard.landings.recent[(parts.strikes() - 1 - k) % Parts::kHeard]);
        }
        if (!inMenu)
          for (const Game::Sliding& s : game.sliding(cam.eye)) {
            if (heard.landings.sliding == es::Landings::kSliding) break;
            auto& to = heard.landings.slide[heard.landings.sliding++];
            to.id = s.id;
            put(s.plate, to.plate);
          }
      }
      otherCars.write(heard);
    }
    renderer.setBareNumbers(gLivery == 3);
    renderer.setAdverts(choices.adverts);
    renderer.setNumber(gLivery == 1 || gLivery == 3 || (gLivery == 0 && game.competing()) || (gLivery == 4 && game.racing()) ? gNumber : 0);
    ex.ghost = game.ghostVisible() && !photo && !watching;
    if (ex.ghost) ex.ghostPose = game.ghostPose();
    if (SDL_getenv("ES_GHOST_DEMO")) {  // checks: a ghost beside the car, to its right
      ex.ghost = true;
      ex.ghostPose = game.pose();
      ex.ghostPose.pos = ex.ghostPose.pos + car.rot().rotate({1.5f, -3.5f, 0});
    }
    // the hour's light; the headlamps (always on) light the road at a grazing
    // angle: at night the eye adapts to that road, along with the daylight (as to
    // some 1.5 lux of dipped beam, 2.7 of main: priors, set so that the road some
    // 20 m ahead is bright and not white)
    renderer.setWeather(game.groundWetness(), game.raining(), game.soak(), game.snowing());
    renderer.setWater(game.water());
    renderer.setGlass(game.car(), game.glass());
    game.setScreenFacing(renderer.screenFacing());
    renderer.setOil(game.oil());
    if (const char* age = std::getenv("ES_KNOCK_ALL")) {  // (checks: every board struck at 20 m/s this many seconds ago)
      std::vector<FallenBoard> all;
      for (int i = 0; i < int(game.track().obstacles().size()); ++i) {
        const Obstacle& o = game.track().obstacles()[size_t(i)];
        const float h = game.track().heading(game.track().query(o.x, o.y).s);
        if (o.soft >= 1.f) continue;
        all.push_back(FallenBoard::struck(game.track(), i, V3{std::cos(h), std::sin(h), 0.f} * 20.f));
        all.back().age = float(std::atof(age));
      }
      renderer.setKnocked(all);
    } else {
      renderer.setKnocked(game.knocked());
      renderer.setAirbag(game.car(), game.airbag(), game.eyeFromWheel());
    }
    renderer.setRubber(game.rubber(), game.grimy());
    renderer.setTurf(game.turf(), cam.eye);
    renderer.setRuts(game.ruts(), cam.eye);
    if (static bool wound = false; !wound && !inMenu && std::getenv("ES_WINCH")) { wound = true; game.winch(); }  // (checks: hooked at once)
    renderer.setWake(game.wake());
    renderer.setRope(car.hooked(), car.ropeFrom(), car.ropeTo(), car.ropePull());
    renderer.setDipped(dipped);
    renderer.setDaylight(daylightAt(choices.hour), dipped ? 1.5f : 2.7f, car.spec().lampPod);
    if (shot || vidPath) renderer.setClock(double(now - start) * 1e-9);
    renderer.setStill(paused);
    renderer.setDazed(game.cameraMode() == CameraMode::Cockpit && !inMenu && !photo ? game.dazedSight() : 0.f);
    if (static const char* held = std::getenv("ES_DAZED"); held) renderer.setDazed(float(std::atof(held)));  // (to look at it, and time it)
    const double vidAt = double(vidFrame) / vidFps;
    const bool drawn = !vidPath || vidKeep.empty() || std::any_of(vidKeep.begin(), vidKeep.end(), [&](const auto& k) { return vidAt >= k.first && vidAt <= k.second; });
    if (drawn) {
      renderer.beginFrame(w, h);
      renderer.setGuide(game.guide() && !photo ? game.guide()->paint(car) : std::vector<float>{});
      renderer.draw(cam, car, game.skids(), w, h, ex);
      renderer.endFrame();
    }
    if (photoTake && photo) { photoSaid = savePhoto(w, h); photoSaidFor = 6.f; }
    photoTake = false;
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    if (vidPath && !quit) {
      if (!vidPipe) {
        vidW = w;
        vidH = h;
        vidBuf.resize(size_t(w) * size_t(h) * 3);
        char cmd[2048];
        std::snprintf(cmd, sizeof cmd,
                      "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - -vf vflip "
                      "-c:v libx264 -preset fast -crf %d -pix_fmt yuv420p \"%s\"",
                      w, h, vidFps, SDL_getenv("ES_VIDEO_CRF") ? SDL_atoi(SDL_getenv("ES_VIDEO_CRF")) : 18, vidPath);  // (0: nothing lost, to compare two)
        vidPipe = popen(cmd, kPipe);
        if (!vidPipe) {
          std::fprintf(stderr, "video: popen failed for %s\n", vidPath);
          quit = true;
        }
      }
      if (vidPipe) {
        if (w == vidW && h == vidH) {
          glPixelStorei(GL_PACK_ALIGNMENT, 1);
          if (drawn) glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, vidBuf.data());
          else std::fill(vidBuf.begin(), vidBuf.end(), uint8_t(0));
          std::fwrite(vidBuf.data(), 1, vidBuf.size(), vidPipe);
        }
        // the sound of this frame's time
        if (!vidSound) vidSound = std::fopen(vidSoundPath.c_str(), "wb");
        const int from = int(int64_t(vidFrame) * 48000 / vidFps), n = int(int64_t(vidFrame + 1) * 48000 / vidFps) - from;
        std::vector<float> heard(size_t(n) * 2);
        audio.render(heard.data(), n);
        if (vidSound) std::fwrite(heard.data(), sizeof(float), heard.size(), vidSound);
        ++vidFrame;
        if (vidFrame >= vidTotal) quit = true;
      }
    }

    if (shot && double(now - start) * 1e-9 > shotAt) {
      writePpm(shot, w, h);
      const TrackHit th = game.track().query(car.pos().x, car.pos().y);
      std::printf("distance %.1f m, speed %.1f m/s, gear %d, rpm %.0f; at s %.0f m, %.1f m across (%s%s)\n", game.distance(),
                  car.speedMs(), car.gear(), car.engineRpm(), th.s, th.lateral, surfaceName(th.type), th.tyres ? ", tyre wall" : "");
      quit = true;
    }
    if (later && !ES_WEB) {  // (this picture stays up while it is done)
      if (!behind) glGenTextures(1, &behind);
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glBindTexture(GL_TEXTURE_2D, behind);
      glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 0, 0, w, h, 0);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    SDL_GL_SwapWindow(win);
    if (static bool first = true; first) { first = false; loaded("the first picture"); }
    if (later) {
#if ES_WEB
      if (laterFor == 0) EM_ASM({ if (Module.busy) Module.busy(1); });
      const bool now_ = ++laterFor > 2;  // (the page has shown that it is busy by then)
#else
      const bool now_ = true;
#endif
      if (now_) {
        const auto f = std::move(later);
        later = nullptr;
        loading = !ES_WEB && (!checking || std::getenv("ES_LOADING_SHOT"));
        loadingSince = SDL_GetTicksNS();
        f();
        // (what was pressed meanwhile was not meant for what is there now: a second Tab would send it off again)
        SDL_PumpEvents();
        for (const Uint32 e : {SDL_EVENT_KEY_DOWN, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_WHEEL, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_FINGER_DOWN}) SDL_FlushEvent(e);
        loading = false;
        last = SDL_GetTicksNS();  // (loading is no time driven)
        fresh = 3;
#if ES_WEB
        EM_ASM({ if (Module.busy) Module.busy(0); });
#endif
      }
    }
#if ES_WEB
    EM_ASM({ if (Module.frameDone) Module.frameDone(); });
#endif
    if (fpsFor > 0) {
      static std::vector<double> frames;
      static uint64_t last = 0;
      static const double longest = SDL_getenv("ES_FPS_LONG") ? SDL_atof(SDL_getenv("ES_FPS_LONG")) : 1e9;  // (says when each frame longer than so many ms came)
      const double t = double(now - start) * 1e-9;
      if (t > 2.0) {
        // two frames may wait in the queue, as they do behind a display: the processor and the
        // GPU work at once (a glFinish here had each wait for the other)
        static GLsync waiting[2] = {nullptr, nullptr};
        static int turn = 0;
        if (GLsync& f = waiting[turn]; true) {
          if (f) { glClientWaitSync(f, GL_SYNC_FLUSH_COMMANDS_BIT, ES_WEB ? 0ull : 1000000000ull); glDeleteSync(f); }
          f = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
          glFlush();  // (as a window's swap does; offscreen the driver kept a frame back and sent two at once, which looked like uneven frames)
          turn = 1 - turn;
        }
        const uint64_t n = SDL_GetTicksNS();
        if (last) { frames.push_back(double(n - last) * 1e-6); if (frames.back() > longest) std::printf("long frame: %.1f ms at %.2f s, %.0f m round\n", frames.back(), t, game.track().query(car.pos().x, car.pos().y).s); }
        last = n;
      }
      if (t > 2.0 + fpsFor) {
        std::sort(frames.begin(), frames.end());
        double sum = 0; for (double f : frames) sum += f;
        std::printf("renderer %s, %dx%d: %zu frames, mean %.2f ms (%.1f fps), median %.2f ms, 95th %.2f ms, worst %.2f ms\n",
                    reinterpret_cast<const char*>(glGetString(GL_RENDERER)), w, h, frames.size(), sum / double(frames.size()),
                    1000.0 * double(frames.size()) / sum, frames[frames.size() / 2], frames[frames.size() * 95 / 100], frames.back());
        quit = true;
      }
    }
  };
#if ES_WEB
  // the browser calls for each frame; what main holds stays where it is (its last line never returns)
  static std::function<void()> each = frame;
  emscripten_set_main_loop([] { each(); }, 0, true);
#endif
  while (!quit) frame();
  if (vidPipe) {
    int rc = pclose(vidPipe);
    if (vidSound) {
      std::fclose(vidSound);
      const std::string both = std::string(vidPath) + ".tmp.mp4";
      const std::string cmd = "ffmpeg -y -loglevel error -i \"" + std::string(vidPath) + "\" -f f32le -ar 48000 -ac 2 -i \"" + vidSoundPath +
                              "\" -c:v copy -c:a aac -b:a 256k -movflags +faststart \"" + both + "\"";
      if (rc == 0) rc = std::system(cmd.c_str());
      if (rc == 0) rc = std::rename(both.c_str(), vidPath);
      if (rc == 0) std::remove(vidSoundPath.c_str());
    }
    std::printf("video: %d frames (%dx%d @ %d fps) -> %s (rc=%d)\n", vidFrame, vidW, vidH, vidFps, vidPath, rc);
  }
  audioStop();
  renderer.shutdown();
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_GL_DestroyContext(gl);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
