#pragma once
// Which car each engine drives: the body model (libs/cars/models/car_<body>.glb,
// built from common.sculta + <body>.sculta), its wheelbase and track (the
// model's arches sit over wheels placed there), where the driver sits, and the
// physics spec that goes with it. Picked from the preset's name.
#include "es/ExhaustSpec.h"
#include "vehicle/RaceCar.h"
#include "Track.h"
#include <string>
#include <vector>

namespace race {

struct CarStyle {
  std::string body = "coupe";       // coupe, hatch, muscle, supercar
  std::string model = "car_coupe.glb";
  std::string make, badge;                // on its nose and tail (CarName.h): two cars may share a model
  std::string dressed() const { return model + badge; }  // the model with its badges on
  float wheelbase = 2.6f, track = 1.55f;
  // model frame (origin on the ground at mid-wheelbase, x forward, y left)
  V3 steeringWheel{0.09f, 0.36f, 0.88f};  // hub
  V3 eye{-0.40f, 0.36f, 1.10f};           // driver's eye
  // the view over the bonnet: just ahead of the windscreen's lower edge, a hand's height over the metal there; and looking back, behind the rear
  // window, over the boot (both from where each model's glass and panels are; how high over them is by eye)
  V3 bonnetEye{1.04f, 0.f, 1.22f}, bootEye{-1.49f, 0.f, 1.31f};
  bool closed = true;                     // a roof and windows round the driver
  // suspension of a left corner, from the wheel centre at static ride: the arms'
  // inner pivots and ball joints, and the spring's (or pushrod's) top mount; the
  // arm lengths are the modelled ones (the body's sculta arm_lower, arm_upper)
  V3 lowerInner{0, -0.52f, -0.13f}, lowerBall{0, -0.10f, -0.13f};
  V3 upperInner{0, -0.43f, 0.16f}, upperBall{0, -0.12f, 0.16f};
  V3 springTop{0, -0.30f, 0.40f};
  float lowerLen = 0.42f, upperLen = 0.31f;
  // a body with axle_front/axle_rear parts has solid axles on leaf springs instead:
  // the springs' eyes (height, and half the distance across)
  float leafEyeZ = 0.53f, leafY = 0.50f, leafDamper = 0.30f;  // (and how far over the eyes its dampers' tops are)
};

// Body colours offered in the menu: typical production paints (albedo in
// linear RGB, and metalness: solid colours 0, metallics ~0.6-0.8). The first
// keeps the model's own colour.
struct Paint { const char* name; V3 colour; float metal; };
const std::vector<Paint>& paints();

CarStyle carStyleFor(const std::string& presetName);
RaceCarSpec raceSpecFor(const std::string& presetName);

// A car's setup, chosen in the menu: Stock as it leaves the factory (the
// spec above); Track for circuits; Rally for stages (DESIGN §18)
enum class Setup { Stock, Track, Rally, Drift };
constexpr int kSetups = 4;
bool setupFits(const RaceCarSpec&, Setup);  // (nothing makes a front-driven car or an open-wheeler drift: Stock instead)
const char* setupName(Setup);
// cover: what the stage's road is made of, which picks a rally setup's tyres and springs, and puts every car on winter
// tyres for snow
RaceCarSpec withSetup(RaceCarSpec, Setup, Cover cover = Cover::Gravel);
// the exhaust the setup fits: Track a freer-flowing one, the others the car's own
es::ExhaustSpec withSetup(es::ExhaustSpec, Setup);
// the setup the computer drivers bring to a track: Rally on a stage, else Stock
Setup aiSetupFor(const Track&);
Setup aiSetupFor(const Track&, Setup players);  // in a race of one kind of car: on a circuit, the track setup against the track setup

}  // namespace race
