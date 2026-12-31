#pragma once
// What the player reads while driving (DESIGN §16.10): the car's two dials top right with its warning
// lights under them, the lap timer top centre, the race order and the tyres top left, the map bottom
// right. Drawn with ImGui's draw list, sized for a 1600 x 900 picture and scaled to the window.
#include "Medals.h"
#include "Game.h"
#include "sim/MenuWalk.h"
#include "sim/Touch.h"
#include "es/Synth.h"
#include <array>
#include <string>
#include <vector>

struct ImFont;
struct ImVec2;

namespace race {

std::string fmtTime(float t);                    // 1:23.456; dashes for none
std::string damageText(const RaceCar&);          // what a driver would notice; empty for none

// the start menu's contents: the cars, and the choices in sections, each with what changes it: a letter, which is also its shortcut, or
// a name of its own ("Car", "Paint"; "12", "34": less and more)
struct MenuCar { std::string title, desc; float best = 0; Medal medal = Medal::None; };
struct MenuChoice { std::string key, name, value; bool fixed = false; };  // fixed: another choice settles it; shown greyed, and nothing changes it
// a place to tap or click in the menu: a choice, changed by `step`; a car, by its place in the list or (step) the next; or a section
struct MenuTap { TouchRect at; std::string key; int step = 1; int page = -1, row = -1, car = -1; };
struct MenuGroup { std::string title; std::vector<MenuChoice> rows; };

// what one thing is done with: two keys, two of a gamepad's; or, in their place, a value. fixed: the keys cannot be set
struct BindRow { std::string name; std::array<std::string, 4> of; std::string value; bool fixed = false; };

class Hud {
 public:
  void menu(const std::string& heading, const std::vector<MenuCar>&, int sel, const std::vector<MenuGroup>&, const MenuWalk&, const std::string& note);
  // the same for fingers: one car at a time and a page of choices, all large enough to tap
  void touchMenu(const std::vector<MenuCar>&, int sel, const std::vector<MenuGroup>&, const MenuWalk&, const std::string& note, bool shiftsItself);
  // while the game loads: its name over a picture (a GL texture, w x h; 0: none), and how far it has got, 0 .. 1
  void splash(unsigned picture, float w, float h, unsigned logo, float logoShape, float done);
  // while another circuit is made ready: its name, over the last picture (a GL texture of the window), t s since it began
  void loading(unsigned behind, const char* what, float t);
  // over the menu, where the loading's own words will be: the circuit chosen, before it is brought
  void coming(const char* what);
  // over a race shown while nobody is there: what it is, how to end it; black: 0 .. 1, between two of them
  void showNote(const char* what, float black, const char* how = "Press any key");
  // over a lap or a race watched again: the same, or with buttons to tap (key and name, from the right) in place of the keys
  void watch(const char* what, float black, const std::vector<std::pair<const char*, const char*>>& buttons, const char* keys);
  // over the stopped game: what to do next, one above the other, for keys and fingers alike
  // the menu's third button (Challenge.h): what it is called, and what it is; before menu() or touchMenu()
  void offer(const std::string& name, const std::string& what) { offer_ = name; offered_ = what; }
  void bindings(const char* title, const std::vector<BindRow>&, int row, int col, bool asked, const std::string& said, const std::string& how);  // the keys and buttons, to set
  void setRestart(const std::string& name) { restart_ = name; }  // the key that starts again, for what tells them to
  void pauseMenu(const std::vector<MenuChoice>&, int sel, const std::string& title = "", const std::vector<std::string>& lines = {});  // title, lines: over them, in place of "PAUSED"
  // photo mode: what the camera is set to, the keys, two buttons ("take", "back"), and what became of the last picture
  void photo(const char* set, const char* stop, const char* blur, const char* keys, const char* said);
  const MenuTap* tapped(float x, float y) const;
  void setTouch(const Touch* t) { touch_ = t; }  // drawn while driving; null: none
  // each frame, before the ImGui backends' NewFrame: the lettering at the window's size (made again
  // when that changes)
  void fit();
  void draw(const Game&, const es::Meters&);
  float scale() const { return k_; }
  // a mouse steers: a small steering wheel, turned as the car's own is, and under it where the mouse is, -1 left .. 1 right
  void setKmh(bool on) { kmh_ = on; }
  void setWheel(bool on, float at) { wheel_ = on; wheelAt_ = at; }
  void setMainBeam(bool on) { mainBeam_ = on; }
  ImFont* face() const { return small_; }

 private:
  bool mainBeam_ = false;
  bool wheel_ = false;
  float wheelAt_ = 0.f;
  bool kmh_ = false;
  float underTimer() const { return wheel_ ? 92.f * k_ : 0.f; }  // what it takes of the middle: the notes and notices move down
  void wheel(const Game&);
  void dials(const Game&, const es::Meters&);
  void cockpit(const Game&);
  void lights(const Game&, const es::Meters&, float right, float y);
  void disc(ImVec2 c, float r, Medal m);
  void timer(const Game&);
  void order(const Game&);
  void tyres(const Game&, float x, float y);
  void notices(const Game&);
  void paceNotes(const Game&);  // the co-driver's, on a stage
  void map(const Game&);
  void thumbs(const Game&);
  const Touch* touch_ = nullptr;
  std::string offer_, offered_, restart_ = "Enter";
  std::vector<MenuTap> taps_;
  float k_ = 0.f;       // the picture's size against 1600 x 900
  float made_ = 0.f;    // the pixel scale the fonts were made at
  float left_ = 0.f;    // how far down the left column reaches
  ImFont *small_ = nullptr, *mid_ = nullptr, *big_ = nullptr, *huge_ = nullptr;
};

}  // namespace race
