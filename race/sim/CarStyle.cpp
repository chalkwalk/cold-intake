#include "CarStyle.h"
#include "CarName.h"
#include <algorithm>
#include <cmath>

namespace race {

namespace {
bool has(const std::string& s, const char* k) { return s.find(k) != std::string::npos; }
}  // namespace

const std::vector<Paint>& paints() {
  static const std::vector<Paint> p = {
      {"as built", {0, 0, 0}, -1.f},
      {"red", {0.55f, 0.03f, 0.03f}, 0.f},
      {"white", {0.80f, 0.80f, 0.78f}, 0.f},
      {"black", {0.02f, 0.02f, 0.022f}, 0.f},
      {"silver metallic", {0.62f, 0.63f, 0.64f}, 0.8f},
      {"blue metallic", {0.04f, 0.10f, 0.34f}, 0.6f},
      {"racing green", {0.02f, 0.14f, 0.06f}, 0.f},
      {"yellow", {0.88f, 0.62f, 0.03f}, 0.f},
      {"orange", {0.85f, 0.30f, 0.02f}, 0.f},
      {"gunmetal", {0.20f, 0.21f, 0.22f}, 0.7f},
      {"sky blue", {0.23f, 0.52f, 0.78f}, 0.f},
  };
  return p;
}

CarStyle carStyleFor(const std::string& name) {
  CarStyle c;
  if (has(name, "i4")) {
    c.body = "hatch"; c.bonnetEye = {0.89f, 0.f, 1.22f}; c.bootEye = {-1.80f, 0.f, 1.28f};
    c.wheelbase = 2.50f; c.track = 1.50f;
    c.steeringWheel = {0.13f, 0.36f, 0.90f}; c.eye = {-0.34f, 0.36f, 1.15f};
  } else if (has(name, "v8_crossplane_tube_headers")) {
    c.body = "truck"; c.bonnetEye = {1.25f, 0.f, 1.54f}; c.bootEye = {-0.91f, 0.f, 1.56f};
    c.wheelbase = 3.20f; c.track = 1.72f;
    c.steeringWheel = {0.29f, 0.42f, 1.26f}; c.eye = {-0.18f, 0.42f, 1.52f};
  } else if (has(name, "v8_crossplane")) {
    c.body = "muscle"; c.bonnetEye = {0.64f, 0.f, 1.27f}; c.bootEye = {-1.38f, 0.f, 1.34f};
    c.wheelbase = 2.86f; c.track = 1.64f;
    c.steeringWheel = {-0.13f, 0.38f, 0.86f}; c.eye = {-0.62f, 0.38f, 1.07f};
  } else if (has(name, "v12")) {
    c.body = "gt"; c.bonnetEye = {0.69f, 0.f, 1.19f}; c.bootEye = {-1.70f, 0.f, 1.27f};
    c.wheelbase = 2.78f; c.track = 1.62f;
    c.steeringWheel = {-0.07f, 0.36f, 0.84f}; c.eye = {-0.54f, 0.36f, 1.08f};
  } else if (has(name, "v8_flatplane")) {
    c.body = "supercar"; c.bonnetEye = {0.83f, 0.f, 1.08f}; c.bootEye = {-1.05f, 0.f, 1.36f};
    c.wheelbase = 2.65f; c.track = 1.66f;
    c.steeringWheel = {0.01f, 0.36f, 0.76f}; c.eye = {-0.47f, 0.36f, 0.915f};  // (at -0.55, 0.98 a helmet came through the roof)
  } else if (has(name, "flat4")) {
    c.body = "rally"; c.bonnetEye = {1.02f, 0.f, 1.23f}; c.bootEye = {-1.36f, 0.f, 1.44f};
    c.wheelbase = 2.56f; c.track = 1.56f;
    c.steeringWheel = {0.13f, 0.36f, 0.94f}; c.eye = {-0.34f, 0.36f, 1.20f};
  } else if (has(name, "i6_pushrod")) {
    // the short-wheelbase 4x4
    c.closed = false;
    c.body = "trail"; c.bonnetEye = {0.70f, 0.f, 1.54f}; c.bootEye = {-1.90f, 0.f, 1.74f};
    c.wheelbase = 2.37f; c.track = 1.50f;
    c.steeringWheel = {0.01f, 0.36f, 1.08f}; c.eye = {-0.44f, 0.36f, 1.41f};
    c.leafEyeZ = 0.575f; c.leafY = 0.46f; c.leafDamper = 0.10f;
  } else if (has(name, "i6")) {
    c.body = "saloon"; c.bonnetEye = {0.99f, 0.f, 1.31f}; c.bootEye = {-1.74f, 0.f, 1.42f};
    c.wheelbase = 3.02f; c.track = 1.62f;
    c.steeringWheel = {0.19f, 0.38f, 1.00f}; c.eye = {-0.28f, 0.38f, 1.27f};
  } else if (has(name, "ev_")) {
    c.body = "fastback"; c.bonnetEye = {1.20f, 0.f, 1.15f}; c.bootEye = {-1.95f, 0.f, 1.46f};
    c.wheelbase = 2.96f; c.track = 1.66f;
    c.steeringWheel = {0.23f, 0.38f, 0.93f}; c.eye = {-0.24f, 0.38f, 1.17f};
  } else if (has(name, "formula")) {
    // an open-wheel single-seater: the driver lies back between the axles
    c.closed = false;
    c.body = "formula"; c.bonnetEye = {0.74f, 0.f, 0.90f}; c.bootEye = {-0.95f, 0.f, 1.22f};
    c.wheelbase = 3.05f; c.track = 1.46f;
    c.steeringWheel = {0.36f, 0.f, 0.58f}; c.eye = {-0.06f, 0.f, 0.80f};
    // the arms reach in to the tub's sides (0.10 m off the centre line, inside
    // its section at the axles) and the pushrod to its top
    c.lowerInner = {0, -0.63f, -0.05f}; c.upperInner = {0, -0.63f, 0.17f};
    c.springTop = {0, -0.63f, 0.16f}; c.lowerLen = 0.53f; c.upperLen = 0.51f;
  } else if (has(name, "single") || has(name, "vtwin")) {
    c.closed = false;
    c.body = "roadster"; c.bonnetEye = {0.56f, 0.f, 1.10f}; c.bootEye = {-1.30f, 0.f, 1.28f};
    c.wheelbase = 2.30f; c.track = 1.45f;
    c.steeringWheel = {-0.25f, 0.36f, 0.76f}; c.eye = {-0.72f, 0.36f, 1.00f};
  }
  c.model = "car_" + c.body + ".glb";
  if (const CarName* n = carName(name)) { c.make = n->make; c.badge = n->badge; }
  return c;
}

// Priors from typical published kerb weights and weight splits for each kind
// of car; the CoM heights follow the body heights.
// Differentials and Ackermann are priors too: the kind of differential each
// kind of car commonly has, with locks inside published ranges (clutch-type
// 25-60% on power; torque-sensing TBR 2.5-4), not one car's figures.
RaceCarSpec raceSpecFor(const std::string& name) {
  const CarStyle c = carStyleFor(name);
  RaceCarSpec s;
  // the modern road cars; not the thin-rimmed classics or the bench-seated truck. The flat four's saloon has one as it
  // leaves the factory; a rally setup, with its harness, has none (withSetup)
  s.rallyEngine = c.body == "rally";
  s.airbag = c.body == "saloon" || c.body == "fastback" || c.body == "coupe" || c.body == "hatch" || c.body == "supercar" || c.body == "rally";
  s.screen = c.body != "formula";
  s.windows = s.screen && c.closed;
  s.wheelbase = c.wheelbase; s.trackF = s.trackR = c.track;
  if (has(name, "formula")) {
    // an open-wheel single-seater of the 3.0 L V10 era: 605 kg with the driver
    // (the class's minimum), ~46% on the front, the CoM ~0.28 m up; downforce
    // equal to the car's weight at ~170 km/h (ClA 4.4 m²) and CdA ~1.25 m²,
    // typical published figures for the period; stiff springs and little travel
    s.drive = Drive::Rear; s.mass = 605; s.frontWeight = 0.46f; s.cgHeight = 0.28f;
    s.trackR = 1.42f;
    s.boxSize = {4.0f, 1.4f, 0.7f};
    s.cdA = 1.25f; s.clA = 4.4f;
    // 40% of the downforce on the front axle, by where its parts stand (GroundAero)
    s.aeroFront = 0.40f;
    s.rideFreqF = 4.5f; s.rideFreqR = 5.0f; s.dampRatio = 0.45f; s.travel = 0.035f;
    s.dampKnee = 0.10f; s.dampFastRatio = 0.55f;
    // (third springs stiff enough that the plank only brushes the road at top speed: a car may wear 1 mm off it in a race)
    s.heaveF = 350000.f; s.heaveR = 150000.f;
    // published static ride heights: 30-35 mm at the front axle, 75-80 at the rear
    s.clearance = 0.035f; s.clearanceRear = 0.078f;
    s.unsprung = 0.025f; s.tyreSpring = 250000.f; s.tyreDamp = 250.f;  // (light carbon and magnesium corners, ~15 kg: priors)
    s.antiDive = 0.45f; s.antiSquat = 0.35f;
    s.camberF = -2.5f; s.camberR = -1.8f; s.casterDeg = 7.0f;
    s.carbonBrakes = true; s.brakeMassF = 1.4f; s.brakeMassR = 1.2f; s.brakeFadeC = 900.f;
    s.camberCompDegPerKN = 0.015f; s.rearLatToeDegPerKN = 0.005f; s.rearLongToeDegPerKN = 0.003f;
    s.arbF *= s.mass / 1300.f * 2.f; s.arbR *= s.mass / 1300.f * 2.f;
    s.maxSteerDeg = 24; s.brakeTorque = 11000; s.handbrakeTorque = 0;
    s.complianceDegPerG = 0.3f;  // a racing car's stiff steering
    s.diffR = {50.f, 0.50f, 0.30f};  // a racing limited-slip differential
    s.ackermann = 0.2f;
    s.esc = false;
    s.slicks = s.paintedTyres = true;
    // off blankets at 80 C; carcass flexing from the mean of West 2020's fitted p2 (TyreHeat.h).
    // His super-soft works at 90-105 C on a circuit of long hard corners; these circuits work the
    // tyres far less, so this is a harder compound, chosen to work there: window and wear priors
    s.heat = {0.34f, 60.f, 105.f, 0.75f, 80.f, 0.5f, 3.f, 0.90f, 0.0234f};
    s.pressure = {1.15f, 88.f};  // (1.7 bar hot: a prior; carcasses settle near 88 C here)
    s.openWheels = true;
    s.creeps = false;
    s.engineMounts = 40.f; s.bushes = 4.f;  // the engine is bolted to the tub and carries the rear suspension
    // anti-lock brakes have been banned in this kind of racing since 1994
    s.absFitted = false;  // the class never had stability control (traction control was legal in 2005)
    // slicks (priors within published figures for racing tyres): higher peak
    // friction, reached at a smaller slip angle, falling more with load
    s.tyre.mu = 1.6f; s.tyre.fz0 = 4000.f; s.tyre.loadSens = 0.18f;
    s.tyre.By = 22.f; s.tyre.relaxLen = 0.3f;
    s.tyre.radius = 0.33f; s.tyre.inertia = 1.2f;
    s.rearWidthRatio = 380.f / 300.f;
  } else if (has(name, "flat4")) {
    // a turbocharged flat-4 rally-derived saloon: all-wheel drive
    s.drive = Drive::All; s.mass = 1350; s.frontWeight = 0.58f; s.cgHeight = 0.50f;
    s.boxSize = {4.42f, 1.88f, 1.46f};
    // a clutch-type rear LSD, 1.5-way, plus a viscous + clutch-coupled centre
    // diff with driver-selectable lock (rally-derived AWD)
    s.diffR = {50.f, 0.40f, 0.20f};
    s.diffC = {25.f, 0.25f, 0.15f, 18.f};
    s.diffLockable = true;
  } else if (c.body == "fastback") {
    // a track-focused electric fastback, two motors: heavy, but the pack in the floor keeps it low.
    // Mass, power and size as published for such a car; weight split and CoM height priors
    s.drive = Drive::All; s.mass = 2200; s.frontWeight = 0.49f; s.cgHeight = 0.45f;
    s.awdFrontSplit = 0.4f;  // the motors' torque split; no shaft joins the axles
    s.reverseRatio = 3.5f;   // (the motors turn backwards)
    s.tyre.radius = 0.35f; s.rearWidthRatio = 1.f;
    s.tyre.fz0 *= 1.35f;     // 275 mm tyres, rated for the weight
    s.diffR = {60.f, 0.45f, 0.25f};  // an electronically controlled rear differential
    s.boxSize = {4.56f, 1.94f, 1.57f};
    s.cdA = 0.62f; s.clA = 0.45f;    // Cd ~0.27 over 2.3 m²; a ducktail and wing (downforce a prior)
    s.brakeMassF = 13.5f; s.brakeMassR = 10.5f; s.brakeFadeC = 680.f;  // 400 mm fronts
    // sold as a track car, tyres and suspension too (the owner, 2026-12-22, of the Ioniq 6 N; Hyundai's guide has
    // performance dampers, an electronic limited-slip differential and 275/35R20 P Zeros): between a sports car's
    // springs and the track setup's, the setup's damping, a supercar's tyres. The figures are priors
    s.trackBuilt = true;
    s.rideFreqF = 2.2f; s.rideFreqR = 2.3f; s.dampRatio = 0.45f; s.bushes = 1.5f;
    s.arbF *= s.mass / 1300.f; s.arbR *= s.mass / 1300.f;
    s.antiDive = 0.35f; s.antiSquat = 0.35f;
    s.camberF = -1.6f; s.camberR = -1.8f;
  } else if (c.body == "hatch") {
    // a front-drive hot hatch: light, nose-heavy, tall
    s.drive = Drive::Front; s.mass = 1180; s.frontWeight = 0.62f; s.cgHeight = 0.52f;
    // a helical (torque-sensing) front differential, TBR ~2.5
    s.diffF = {0.f, 0.43f, 0.43f};
    s.boxSize = {4.0f, 1.75f, 1.42f};
  } else if (c.body == "muscle") {
    // a front-engined V8 muscle coupé: heavy, rear-wheel drive
    s.drive = Drive::Rear; s.mass = 1650; s.frontWeight = 0.54f; s.cgHeight = 0.50f;
    s.tyre.radius = 0.345f;
    // a clutch-type limited-slip rear axle, the usual option on V8 coupés
    s.diffR = {100.f, 0.35f, 0.35f};
    s.brakeMassF = 10.5f; s.brakeMassR = 7.0f;
    s.boxSize = {4.78f, 1.94f, 1.33f};
  } else if (c.body == "gt") {
    // a front-mid transaxle V12 grand tourer: balanced, rear-drive, wide staggered tyres
    s.drive = Drive::Rear; s.mass = 1550; s.frontWeight = 0.47f; s.cgHeight = 0.45f;
    s.tyre.radius = 0.345f;
    s.rearWidthRatio = 315.f / 255.f;
    s.ackermann = 0.4f;
    s.brakeTorque = 5500;
    s.groundEffect = 0.20f; s.camberF = -1.5f; s.camberR = -1.8f; s.casterDeg = 7.0f;
    s.brakeMassF = 10.5f; s.brakeMassR = 7.5f; s.brakeFadeC = 680.f;
    s.camberCompDegPerKN = 0.035f; s.rearLatToeDegPerKN = 0.018f; s.rearLongToeDegPerKN = 0.010f;
    s.antiDive = 0.35f; s.antiSquat = 0.30f;
    s.diffR = {60.f, 0.45f, 0.25f};
    s.boxSize = {4.68f, 1.94f, 1.31f};
    s.cdA = 0.64f;
  } else if (c.body == "truck") {
    // a full-size V8 crew-cab pickup: heavy, tall, nose-heavy, soft long-travel springs
    s.drive = Drive::Rear; s.mass = 2150; s.frontWeight = 0.57f; s.cgHeight = 0.72f;
    s.tyre.radius = 0.395f;
    s.diffR = {100.f, 0.35f, 0.35f};
    s.diffLockable = true;
    s.antiDive = 0.15f; s.antiSquat = 0.30f;
    s.intakeUp = 0.90f; s.hullUp = 0.50f;  // (behind its high grille: a prior)
    s.boxSize = {5.10f, 2.02f, 1.70f};
    s.cdA = 1.28f; s.clA = 0.f; s.groundEffect = 0.f;
    s.brakeMassF = 12.0f; s.brakeMassR = 8.0f;
    s.rideFreqF = 1.6f; s.rideFreqR = 1.7f; s.travel = 0.16f;
    s.arbF *= s.mass / 1300.f; s.arbR *= s.mass / 1300.f;
  } else if (c.body == "trail") {
    // a short-wheelbase 4x4 of the 1990s: mass, length and width as listed for the best known of them with a pushrod six
    // (auto-data.net); the rest priors. Two beam axles on leaf springs, 31-inch mud tyres, a part-time transfer box whose
    // low range is 4 to 1, and a lock in each axle
    s.drive = Drive::Rear; s.mass = 1725; s.frontWeight = 0.50f; s.cgHeight = 0.67f;  // (half the track over it 1.12: the class's static stability factor, from memory)
    s.tyre.radius = 0.395f;
    s.springBase = 2.f * c.leafY / c.track;
    s.partTime = true;
    s.lowRange = 4.f;
    s.diffR = {60.f, 0.35f, 0.35f};
    s.diffLockable = s.lockFront = true;
    s.antiDive = 0.10f; s.antiSquat = 0.20f;
    s.boxSize = {3.80f, 1.74f, 1.75f};
    s.winchN = 40e3f;  // (9,000 lb: the usual size for the class)
    s.intakeUp = 1.72f; s.hullUp = 0.50f; s.tub = true;  // (a snorkel up its windscreen pillar)
    s.clearance = 0.35f;  // (its skid plate; the axles hang lower, below the wheels' middles)
    s.cdA = 1.45f; s.clA = 0.f; s.groundEffect = 0.f;  // (Cd ~0.55 over 2.6 m2, open)
    s.brakeMassF = 9.0f; s.brakeMassR = 6.0f;
    s.unsprung = 0.05f;
    s.rideFreqF = 1.5f; s.rideFreqR = 1.55f; s.travel = 0.20f; s.dampRatio = 0.50f;
    s.arbF *= 1.2f; s.arbR *= 1.3f;  // (much of its roll stiffness, on springs so far in)
    s.floorBlow = 0.10f; s.stopSpeed = 5.f;  // plates underneath
    s.maxSteerDeg = 34;
    s.esc = false;
  } else if (c.body == "supercar") {
    // mid-engined: weight over the driven rear wheels, low CoM
    s.drive = Drive::Rear; s.mass = 1450; s.frontWeight = 0.42f; s.cgHeight = 0.42f;
    s.diffR = {60.f, 0.45f, 0.25f};  // clutch-type, 1.5-way
    s.ackermann = 0.4f;               // set up for the limit
    s.groundEffect = 0.20f; s.camberF = -1.6f; s.camberR = -2.0f; s.casterDeg = 7.0f;
    s.brakeMassF = 11.0f; s.brakeMassR = 8.0f; s.brakeFadeC = 720.f;
    s.camberCompDegPerKN = 0.035f; s.rearLatToeDegPerKN = 0.018f; s.rearLongToeDegPerKN = 0.010f;
    s.antiDive = 0.35f; s.antiSquat = 0.30f;
    s.boxSize = {4.45f, 2.00f, 1.16f};
    s.rearWidthRatio = 305.f / 245.f;  // typical staggered sizes: 245 front, 305 rear
  } else if (c.body == "saloon") {
    // a front-engined, rear-drive sports saloon: four doors, heavier, taller
    s.drive = Drive::Rear; s.mass = 1600; s.frontWeight = 0.53f; s.cgHeight = 0.54f;
    s.tyre.radius = 0.355f;
    s.brakeMassF = 10.5f; s.brakeMassR = 7.0f;
    s.boxSize = {4.78f, 1.88f, 1.49f};
    s.cdA = 0.68f;  // Cd ~0.31 over ~2.2 m²
    // anti-roll bars scaled with mass from the 1300 kg reference (the springs
    // already scale with corner mass), so the roll balance is the reference's
    s.arbF *= s.mass / 1300.f; s.arbR *= s.mass / 1300.f;
  } else if (c.body == "roadster") {
    // a light open two-seater with a motorcycle engine (a kit-car class weight)
    s.drive = Drive::Rear; s.mass = 620; s.frontWeight = 0.47f; s.cgHeight = 0.40f;
    s.unsprung = 0.045f; s.tyreSpring = 150000.f; s.tyreDamp = 130.f;  // (narrow tyres; ~28 kg corners: priors)
    s.diffR = {0.f, 0.50f, 0.50f};  // a torque-sensing rear differential, TBR ~3
    s.ackermann = 0.4f;             // a track-day car
    s.boxSize = {3.90f, 1.68f, 1.05f};
    s.cdA = 0.75f; s.clA = 0.f;  // open, upright screen: Cd ~0.5 over ~1.5 m², no downforce
    s.groundEffect = 0.f;
    s.arbF *= s.mass / 1300.f; s.arbR *= s.mass / 1300.f;  // (as the saloon)
  } else {
    // the coupé with the flat-4 and any other engine: rear-wheel drive
    s.drive = Drive::Rear; s.mass = 1350; s.frontWeight = 0.53f; s.cgHeight = 0.48f;
  }
  if (!s.openWheels) {
    // stock tyres for the kind of car: peak friction set so the steady cornering limit lands in the
    // range road tests give each kind (family cars and hatches ~0.90-0.95 g, sports saloons and
    // coupes ~0.95, supercars on their own tyres ~1.0+, full-size pickups ~0.75-0.8). Priors.
    s.tyre.mu = c.body == "trail" ? 0.95f : c.body == "truck" ? 1.02f : c.body == "saloon" ? 1.06f : c.body == "hatch" || c.body == "muscle" ? 1.05f
              : c.body == "gt" ? 1.12f : c.body == "supercar" || c.body == "fastback" || c.body == "roadster" ? 1.15f : 1.08f;
    // a wheel and tyre's inertia grows with about the cube of its radius (mass ~r, times r^2)
    s.tyre.inertia = 1.1f * std::pow(s.tyre.radius / 0.32f, 3.f);
    // brakes that can lock the wheels with a fifth in hand, as road cars' can (the default was
    // one figure for all, and the truck took 72 m from 100 km/h)
    s.brakeTorque = 1.2f * s.tyre.mu * s.mass * 9.81f * s.tyre.radius;
  }
  // the undersides of the models as drawn (m): the floor between the wheels, and the lowest of the nose
  static const struct { const char* body; float floor, nose; } kUnder[] = {
      {"coupe", 0.150f, 0.148f}, {"fastback", 0.165f, 0.142f}, {"gt", 0.148f, 0.132f}, {"hatch", 0.195f, 0.195f}, {"muscle", 0.170f, 0.155f}, {"rally", 0.170f, 0.156f},
      {"roadster", 0.170f, 0.210f}, {"saloon", 0.172f, 0.165f}, {"supercar", 0.128f, 0.126f}, {"truck", 0.330f, 0.455f}, {"trail", 0.350f, 0.560f}};
  for (const auto& u : kUnder) if (c.body == u.body) { s.clearance = u.floor; s.noseUp = u.nose; }
  // their outlines from above, as drawn (m, from the middle between the axles): nose, tail and half the width, without the door mirrors
  // (the single-seater's: across its wheels)
  static const struct { const char* body; float nose, tail, side; } kOutline[] = {
      {"coupe", 2.22f, 2.12f, 0.94f}, {"fastback", 2.38f, 2.29f, 1.00f}, {"formula", 2.69f, 2.42f, 0.f}, {"gt", 2.37f, 2.33f, 0.97f}, {"hatch", 2.11f, 1.94f, 0.91f},
      {"muscle", 2.42f, 2.44f, 0.99f}, {"rally", 2.31f, 2.30f, 0.96f}, {"roadster", 1.92f, 2.00f, 0.84f}, {"saloon", 2.39f, 2.46f, 0.99f}, {"supercar", 2.31f, 2.27f, 1.02f},
      {"truck", 2.62f, 2.65f, 1.05f}, {"trail", 1.94f, 2.02f, 0.87f}};
  for (const auto& o : kOutline) if (c.body == o.body) { s.noseAt = o.nose; s.tailAt = o.tail; s.sideAt = o.side > 0.f ? o.side : 0.5f * widthOver(s); }
  if (c.body == "fastback") s.driveEff = 0.97f;  // two gear meshes on each axle, ~1.5% each
  else if (s.drive == Drive::All) s.driveEff = 0.90f;  // (a centre and a second axle's gears more)
  return s;
}

const char* setupName(Setup s) {
  return s == Setup::Track ? "track" : s == Setup::Rally ? "rally" : s == Setup::Drift ? "drift" : "stock";
}

// Priors after common practice (A2: to calibrate): a track setup is stiffer
// and lower, with semi-slick tyres and a limited-slip differential; a rally
// setup is softer, with long-travel coilovers (0.27 m in all against a road car's
// ~0.16), softer anti-roll bars, gravel tyres and limited-slip differentials.
// A stiffer subframe needs nothing: the body is rigid in this model.
bool setupFits(const RaceCarSpec& s, Setup set) { return set != Setup::Drift || (s.drive != Drive::Front && !s.openWheels); }

RaceCarSpec withSetup(RaceCarSpec s, Setup set, Cover cover) {
  if (s.partTime && cover != Cover::Tarmac) {  // the lever pulled: both axles tied, and most of the bite of a mud tyre
    s.drive = Drive::All;
    s.awdFrontSplit = 0.5f;
    s.diffC = {5000.f, 1.f, 1.f, 0.f};
    s.driveEff = 0.90f;
    s.tyre.looseBite = 0.4f;
  }
  if (cover == Cover::Snow) {
    // every car on winter tyres: a road car's, whatever it wears otherwise (Surface.h Snow is their grip), working cold
    s.slicks = s.paintedTyres = false;
    s.tyre.mu = std::min(s.tyre.mu, 1.0f);
    s.heat = TyreHeatSpec{};
    s.heat.lowC = -10.f;
  }
  if (set == Setup::Stock || !setupFits(s, set)) return s;
  s.antiLag = set == Setup::Rally && cover != Cover::Earth && s.rallyEngine;
  auto lsd = [](DiffSpec& d, float pre, float lp, float lc) { if (d.open()) d = {pre, lp, lc}; };
  const bool front = s.drive != Drive::Rear, rear = s.drive != Drive::Front;
  if (set == Setup::Track) {
    s.liftG = 0.25f;
    if (!s.trackBuilt) {
      s.rideFreqF *= 1.3f; s.rideFreqR *= 1.3f;
      s.travel *= 0.75f;
      s.arbF *= 1.5f; s.arbR *= 1.5f;
      s.engineMounts *= 2.f;  // (harder rubber)
      s.bushes *= 2.f;
    }
    s.dampRatio = std::max(s.dampRatio, 0.45f);
    s.dampFastRatio = 0.55f;
    s.reboundRatio = 1.5f;  // (racing dampers: more even)
    s.camberF = std::min(s.camberF, -2.0f); s.camberR = std::min(s.camberR, -1.5f);
    s.camberCompDegPerKN *= 0.6f;
    s.brakeFadeC = std::max(s.brakeFadeC, 680.f);
    if (!s.openWheels) s.raise(-0.02f);  // (lowered; a single-seater's plank is as low as it goes)
    s.windowNet = !s.openWheels && !s.tub;
    s.paintedTyres = true;
    if (!s.slicks) {
      s.tyre.mu *= 1.12f;  // semi-slicks
      // (they work hotter than a road tyre, and start warmed by the drive there: priors)
      s.heat.lowC = 60.f; s.heat.highC = 110.f; s.heat.cold = 0.88f; s.heat.startC = 60.f;
      s.heat.wearRate = 0.35f; s.heat.depthMm = 5.f;
      s.pressure = {1.7f, 58.f};  // (2.05 bar hot, near the 2.0 GT3 slicks are run at)
    }
    if (rear) lsd(s.diffR, 40.f, 0.40f, 0.25f);
    if (front) lsd(s.diffF, 20.f, 0.30f, 0.15f);
  } else if (set == Setup::Drift) {
    s.drift = true;
    // steering kits for drifting give 55 to 65 degrees (makers' figures: Wisefab), with next to no Ackermann
    s.maxSteerDeg = 55.f;
    s.ackermann = 0.1f;
    s.complianceDegPerG *= 0.5f;  // (rod ends for rubber)
    s.casterDeg = 7.f;
    // all to the rear wheels, tied together (a locked differential: as good as, for a clutch pack)
    s.drive = Drive::Rear;
    s.diffF = s.diffC = DiffSpec{};
    s.diffR = {400.f, 0.95f, 0.95f, 60.f};
    // stiff, low, the front leant in for its lock (priors after common practice)
    if (!s.trackBuilt) { s.rideFreqF *= 1.35f; s.rideFreqR *= 1.2f; s.travel *= 0.8f; s.arbF *= 1.5f; }
    s.dampRatio = std::max(s.dampRatio, 0.5f);
    s.dampFastRatio = 0.55f;
    s.reboundRatio = 1.5f;
    s.raise(-0.02f);
    s.camberF = -4.f; s.camberR = -1.f;
    s.handbrakeTorque *= 2.f;  // (hydraulic)
    s.esc = false;
    // a semi-slick in front, a hard tyre behind that keeps most of its grip as it slides (priors)
    s.tyre.mu *= 1.12f;
    s.rearGrip = 0.88f;
    s.rearCx = 1.4f; s.rearCy = 1.2f;
    s.heat.lowC = 40.f; s.heat.highC = 140.f; s.heat.wearRate = 0.06f;
    s.steerAidShare = 0.95f; s.slideReach = 1.3f; s.slideLead = 0.35f;
  } else if (cover == Cover::Earth) {
    // for a 4x4 course: long soft springs, the body lifted, anti-roll bars let go so that the axles can twist, a mud tyre let
    // down to grip, plates underneath. A pickup is its four-wheel-drive version: a part-time system, whose two axles are
    // tied together, low range (about 2.7 to 1 is usual) and a lock for each axle (the L key). All priors but that
    s.rideFreqF = std::max(s.rideFreqF * 0.8f, 1.2f); s.rideFreqR = std::max(s.rideFreqR * 0.8f, 1.25f);
    s.travel = s.partTime ? 0.24f : std::max(1.4f * s.travel, 0.17f);
    s.arbF *= 0.1f; s.arbR *= 0.1f;
    s.dampRatio = std::max(s.dampRatio, 0.45f);
    // (the pickup's four-wheel-drive version stands higher as it leaves the factory; a single-seater has no height of its own to add to)
    s.raise(s.openWheels ? 0.10f : !s.partTime && s.boxSize.z > 1.6f ? 0.07f : 0.05f);
    s.plates = !s.openWheels && !s.partTime;  // (the 4x4 has its own)
    s.noseBlow = 0.4f;  // (the plate stops short of the bumper: a prior)
    s.stopSpeed = 6.f; s.floorBlow = 0.05f; s.hydraulicStops = true;
    s.slicks = s.paintedTyres = false;
    s.tyre.looseBite = 0.5f;
    s.heat = TyreHeatSpec{};
    s.pressure = {1.4f, 45.f};
    s.lampPod = true;
    s.esc = false; s.airbag = false;
    if (!s.partTime && s.boxSize.z > 1.6f) {  // the pickup
      s.drive = Drive::All;
      s.awdFrontSplit = 0.5f;
      s.diffC = {5000.f, 1.f, 1.f, 0.f};
      s.lowRange = 2.7f;
      s.diffLockable = s.lockFront = true;
    }
  } else if (cover == Cover::Tarmac) {
    // a rally car on asphalt: lower and stiffer than on gravel, softer than a circuit's; the same limited slip and no
    // stability control; a soft-compound asphalt tyre, less than a semi-slick as it must take cold and dirt (priors)
    if (!s.trackBuilt) { s.rideFreqF *= 1.15f; s.rideFreqR *= 1.15f; s.travel *= 0.9f; s.arbF *= 1.25f; s.arbR *= 1.25f; }
    s.dampRatio = std::max(s.dampRatio, 0.42f);
    s.reboundRatio = 1.5f;
    if (!s.openWheels) s.raise(-0.01f);
    s.stopSpeed = std::max(s.stopSpeed, 4.f);
    s.airbag = false;
    if (!s.slicks && !s.partTime) { s.tyre.mu *= 1.08f; s.heat.wearRate = 0.3f; }  // (the 4x4 keeps its mud tyres: with more grip it would tip)
    s.lampPod = true;
    s.slideLead = 0.35f;
    s.esc = false;
    if (rear) lsd(s.diffR, 30.f, 0.40f, 0.25f);
    if (front) lsd(s.diffF, 20.f, 0.30f, 0.15f);
    if (s.drive == Drive::All) s.diffC = {40.f, 0.35f, 0.20f, 30.f};
  } else {
    if (!s.partTime) { s.rideFreqF = std::max(s.rideFreqF * 0.7f, 1.3f); s.rideFreqR = std::max(s.rideFreqR * 0.7f, 1.35f); }  // (the 4x4 is soft enough)
    // 0.27 m in all with the droop its springs leave, the most the top class may have
    // (since 2022; before, over 0.3 m: PMW Magazine's technical review)
    s.travel = std::max(s.travel, 0.13f);
    if (!s.partTime) { s.arbF *= 0.5f; s.arbR *= 0.5f; }  // (its bars are most of what holds it up on springs so far in)
    s.dampRatio = std::max(s.dampRatio, 0.4f);
    s.reboundRatio = 1.5f;  // (a soft bump to soak up the gravel; rebound to keep the wheel down)
    // raised for the travel (a single-seater more, or it rides on its floor: priors)
    if (!s.partTime) s.raise(s.openWheels ? 0.06f : 0.03f);
    s.plates = !s.openWheels && !s.partTime;
    s.noseBlow = 0.3f;  // (the guard comes up behind the bumper: a prior)
    // built to land: hydraulic bump stops, braced turrets and arms, plates under the sump and floor (priors)
    s.stopSpeed = 6.f; s.hydraulicStops = true;
    s.floorBlow = 0.1f;
    s.tyre.looseBite = cover == Cover::Snow ? 0.f : 0.5f;
    // studs (384 of 7 mm in a rally tyre): on snow and ice "similar to, or slightly more than, what gravel rally tyres
    // give on gravel" (Pirelli): 1.02 of that, over a winter tyre's
    if (cover == Cover::Snow)
      s.tyre.snowBite = 1.02f * surface(SurfaceType::Dirt).grip * (1.f + 0.5f * surface(SurfaceType::Dirt).loose) / surface(SurfaceType::Snow).grip;
    s.airbag = false;
    s.slicks = s.paintedTyres = false;
    s.heat = TyreHeatSpec{};
    if (cover == Cover::Snow) s.heat.lowC = -10.f;
    s.pressure = {2.0f, 45.f};  // (below a road car's, above a circuit's, to save the rims: a prior)
    s.heat.wearRate = 0.25f;  // (a soft gravel tyre: a prior)
    s.lampPod = true;
    s.slideLead = 0.35f;  // (no stability control: the steering catches the slide, looking ahead at it as the drift setup's does)
    s.esc = false;  // (gravel needs the slide, and rally cars have none)
    // (nor have they ABS, but it stays: a brake key is all or nothing, and without it the fronts lock
    // and the car runs straight on. It costs 7-9% of the stopping distance on gravel.)
    if (rear) lsd(s.diffR, 30.f, 0.35f, 0.25f);
    if (front) lsd(s.diffF, 20.f, 0.30f, 0.15f);
    if (s.drive == Drive::All) s.diffC = {40.f, 0.35f, 0.20f, 30.f};
  }
  return s;
}

// What a track-day exhaust changes: everything behind the catalyst. No centre silencer, and a
// packed straight-through main silencer in place of a chambered or turbo-style one; a car that
// has that already gets a shorter one (0.30 m). The catalyst and the pipes' bores stay, and so
// does the power: no measured gain was found to take. Prior after common practice (A2).
es::ExhaustSpec withSetup(es::ExhaustSpec x, Setup set) {
  if (set != Setup::Track || x.muffler == es::Muffler::None) return x;
  const bool free = x.muffler == es::Muffler::StraightThrough && !x.resonator;
  x.resonator = false;
  x.muffler = es::Muffler::StraightThrough;
  if (free) x.mufflerLength = std::min(x.mufflerLength, 0.30f);
  return x;
}

Setup aiSetupFor(const Track& t, Setup players) { return t.kind() != TrackKind::Rally && players == Setup::Track ? players : aiSetupFor(t); }
Setup aiSetupFor(const Track& t) { return t.kind() == TrackKind::Rally ? Setup::Rally : Setup::Stock; }

}  // namespace race
