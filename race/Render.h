#pragma once
#include "ArmPlan.h"
// Grey-box renderer for the race test bed (milestone 1): flat-shaded track,
// a box car with wheels, a sky gradient and fog. OpenGL 3.3 core, native only.
#include "CarModel.h"
#include "CarStyle.h"
#include "EnvLight.h"
#include "FallenBoard.h"
#include "LapTimer.h"
#include "vehicle/Math.h"
#include <array>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <string>
#include "vehicle/RaceCar.h"
#include "Skids.h"
#include "Debris.h"
#include "DialFace.h"
#include "DustPlume.h"
#include "Parts.h"
#include "People.h"
#include "Daylight.h"
#include "Floodlights.h"
#include "Oil.h"
#include "RacingLine.h"
#include "Livery.h"
#include "Mirror.h"
#include "TrackRubber.h"
#include "TrackWater.h"
#include "Terrain.h"
#include "Track.h"
#include "NumberPlate.h"
#include "WetGlass.h"
#include "GlassCrumbs.h"
#include "GroundLight.h"
#include "PressedTurf.h"
#include "vehicle/Ruts.h"
#include "Wake.h"
#include "Cones.h"
#include "Strewn.h"
#include "Standing.h"
#include <array>
#include <memory>
#include <vector>

namespace race {

struct Mat4 {
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // column-major
  static Mat4 perspective(float fovY, float aspect, float zn, float zf);
  static Mat4 lookAt(V3 eye, V3 at, V3 up);
  static Mat4 translate(V3 t);
  static Mat4 scale(V3 s);
  static Mat4 fromRot(const M3& r);
  Mat4 operator*(const Mat4& o) const;
};

struct Camera {
  V3 eye, at, up{0, 0, 1};
  float fovYDeg = 60;
  float nearPlane = 0.35f;
  bool fog = true;
};

// what the car's lamps show: running lights (head and tail lamps lit at
// their running level), the brake lights, the reversing lights; and the ghost
struct DrawExtras {
  float running = 1.f, brake = 0.f, reverse = 0.f;
  bool ghost = false;
  CarPose ghostPose;
  // the other cars in a race (the same model), each with its paint (paints())
  struct Other { const RaceCar* car; int paint; const CarStyle* style; int number = 0; const WetGlass* glass = nullptr; };  // style: null for the player's model
  std::vector<Other> others;
  const DustPlume* dust = nullptr;  // the clouds behind the cars
  const Debris* debris = nullptr;  // thrown up off the track
  const Strewn* strewn = nullptr;  // and lying on it
  const Sparks* sparks = nullptr;
  const GlassCrumbs* crumbs = nullptr;
  const Parts* parts = nullptr;    // pieces of the cars on it
  const Cones* cones = nullptr;  // a drifter's markers
  const People* people = nullptr;  // beside it
  const RaceCar* centre = nullptr;  // the car watched, where it is not the player's: the finest shadows and the reflections are round it
};

// How much the picture may cost (the owner, 2026-12-31): performance holds 60 fps even if the picture suffers, normal has the full look at
// full size and 60 where it fits, high is the best there is at a steady 30 on the reference machine (Vega 8). Distances in metres.
struct Quality {
  const char* name;
  float scale;     // the scene's pixels per screen pixel, each way
  int nearShadow;  // the near shadow map's size
  float hero;      // trees nearer than this have boughs standing out of them
  float small;     // ferns, shrubs and verge tufts are drawn to here
  float grass;     // grass grows on the verges to here (0: painted only)
  float perM2;     // its tufts
  int shade = 0;   // samples a pixel for the shade where things meet (drawShade); 0: none
  int reflections = 128;  // pixels each way of a face of the cube the cars mirror
  int faces = 1;          // of its six, how many are drawn anew each frame
  int samples = 4;        // of an edge in a pixel
  bool blur = true;       // motion blur, where it is on
  float fps = 60.f;       // the picture is drawn smaller while the graphics cannot keep this up (FrameFit.h)
  float least = 0.8f;     // but no smaller than this share of `scale`
};
const std::vector<Quality>& qualities();
constexpr int kNormalQuality = 1;

struct LaidOut;  // (Scenery.h)
void startShaders(TrackKind kind, Cover cover);  // the large programs, ahead of Renderer::init: call once the GL context stands
class Renderer {
 public:
  void setQuality(int index);
  void setShare(float s) { share_ = s; }  // of the quality's size each way that is drawn (FrameFit.h)
  void setGuide(const std::vector<float>& paint);  // Guide::paint, each frame; empty: none
  void setZones(const std::vector<float>& paint);  // DriftZones::paint; empty: none
  bool init(const Track&, const CarStyle&, const LaidOut* laid);
  // around a frame (scene and HUD): see Render.cpp
  void beginFrame(int w, int h);
  // a fixed clock for the clouds' drift (screenshot runs); < 0: the real one
  void setClock(double seconds) { clock_s_ = seconds; }
  void setStill(bool on) { still_ = on; }  // the game stands still: so does what moves by itself
  void endFrame();
  void draw(const Camera&, const RaceCar&, SkidMarks&, int width, int height, const DrawExtras& = {});
  // the boards knocked down (Game::knocked): drawn where they have been thrown, the rest standing
  // the driver's airbag in `car` (Airbag.h): s since it fired, below 0 none; the driver's eye from the wheel's hub (car's frame)
  // the rain on the player's glass, and their wipers; the way their windscreen faces (none: {0, 0, 0})
  void setGlass(const RaceCar& car, const WetGlass&);
  V3 screenFacing() const { return screen_ && screen_->fitted() ? screen_->out : V3{0, 0, 0}; }
  void setAirbag(const RaceCar& car, float t, V3 eyeFromWheel);
  void setKnocked(const std::vector<FallenBoard>& knocked);
  // set: given the work of a new circuit that needs no GL, to do however it likes before it returns (on another thread, the window kept alive)
  std::function<void(const std::function<void()>&)> meanwhile;
  void expect(TrackKind, Cover);  // a circuit of this kind is about to be asked for
  void setTrack(const Track&, const LaidOut*);  // rebuild the circuit's meshes (the menu)
  // the body colour (CarStyle's paints(); index 0 keeps the model's own)
  void setPaint(int index);
  void setDazed(float k) { dazed_ = k; }  // the driver's sight after a blow: 0 clear .. 1 (Daze.h)
  void setMotionBlur(bool on) { wantsBlur_ = on; blurOrNot(); }
  float graphicsMs() const;  // the scene's time on the graphics, some frames ago (0: not known, as in a browser)
  void setKmh(bool on) { kmh_ = on; }  // what the cars' own dials read in
  // a photograph of a world standing still: blurred, if at all, by the speeds the cars had, the camera swung along with the player's
  // photo mode, and how the camera was held while what moves was blurred: still, turned after the car, or carried along beside it
  enum class Held { Still, Turned, Carried };
  void setPhoto(bool on, Held held = Held::Still) { photo_ = on; held_ = held; blurOrNot(); }
  // a lens that is sharp at one distance only (m; PhotoCamera::spread, 0: sharp everywhere); fine: many more samples, for the picture taken
  void setFocus(float spread, float at, bool fine) { focusSpread_ = spread; focusAt_ = at; focusFine_ = fine; }
  void setAdverts(int level);  // how many the player's own car carries (Livery::adverts)
  void setBareNumbers(bool on);  // numbers with no livery round them, on every car
  void setNumber(int n) { number_ = n; }  // the player's racing number, and its livery with it (Livery.h); 0: plain paint
  void setCar(const CarStyle&);  // swap the car model (the car menu)
  bool modelHere(const CarStyle&) const;  // (in the browser a car's model may still be on its way: Fetched.h)
  void shutdown();
  void drawContactShadows(const RaceCar&, const Mat4& vp);
  // the hour's light (Daylight.h), and the artificial light (lux) on the road
  // that the exposure adapts to along with it
  // how wet the circuit is (0..1, RaceCar::setWetness) and whether it is
  // raining (an overcast sky); call before setDaylight
  void setWeather(float wetness, bool raining, float soak = 0.f, float snow = 0.f);  // snow: 0 none .. 1 steady; soak: how far a stage's ground has softened
  void setOil(const std::vector<OilPatch>& o) { oil_ = o; }
  void setWater(const TrackWater&);  // the water on the road, for the shader
  // the racing line, and whether the road is raced on (grime off the line)
  void setRubber(const TrackRubber&, bool grimy);
  void setTurf(PressedTurf&, V3 eye);  // the grass wheels have laid down
  void setRope(bool on, V3 from, V3 to, float pull) { ropeOn_ = on; ropeFrom_ = from; ropeTo_ = to; ropePull_ = pull; }  // the winch's
  void setWake(const Wake&);  // the waves round the player's car in a ford or a bog
  void setRuts(Ruts* r, V3 eye);  // none: a track without soft ground
  void setDaylight(const Daylight&, float artificialLux, bool lampPod = false);  // lampPod: the player's car has one
  const Daylight& daylight() const { return day_; }
  float exposure() const { return exposure_; }
  void setDipped(bool d) { dipped_ = d; }  // the driver's switch: else the main beam, once it is dark
  bool dark() const { return dark_; }
  bool mainBeam() const { return dark_ && !dipped_; }
  bool podFitted(const RaceCar& c) const { return dark_ && c.spec().lampPod; }  // a rally setup's, after dark

 private:
  struct Mesh { unsigned vao = 0, vbo = 0; int count = 0; bool indexed = false; V3 mid{0, 0, 0}; float reach = 0.f, halfX = 0.f; V3 half{0, 0, 0}; unsigned cast = 0; int castCount = 0; struct Part { int first = 0, count = 0; }; std::array<Part, 2> coarse; };  // reach: the radius of a sphere at mid holding it (0: not known); cast: its coarse form, for the far cars' shadow map (castOf)
  // the view's four side planes and the one through the eye (vp's own space)
  struct ViewSides { V3 n[5]; float d[5]; explicit ViewSides(const Mat4& vp); bool sees(V3 c, float r) const; };
  struct Chunk { int first, count; V3 mid; float reach; float thick = 0.f; };  // (thick: its broadest triangle's narrow side)
  int sceneH_ = 1080;  // the height of the picture being drawn, in pixels
  std::vector<Chunk> trackChunks_;  // the track's triangles in order, by the thousand
  struct Pool { int part = 0; float level = 0.f, kind = 2.f; std::set<std::pair<int, int>> squares; std::map<std::pair<int, int>, std::pair<float, float>> uv; Mesh mesh; };  // (uv: along, across)
  std::vector<Pool> pools_;
  Mesh wake_;
  bool ropeOn_ = false;
  V3 ropeFrom_{0, 0, 0}, ropeTo_{0, 0, 0};
  float ropePull_ = 0.f;
  unsigned ropeVao_ = 0, ropeVbo_ = 0;
  unsigned wakeEbo_ = 0;
  int wakePool_ = -1, wakeAt_[2] = {0, 0};
  void layPools(const Track&);
  void fillPool(Pool&, int x0, int y0);  // but for the window of Wake there
  void drawTrack(const Mat4& vp);   // those in view
  std::vector<Chunk> sceneChunks_;  // the scenery's, in the order it was built (boardRange_ counts on that)
  std::vector<Chunk> hiderChunks_;  // the big buildings' walls (hiders_)
  void drawScenery(const Mat4& vp, V3 eye);
  void drawChunks(const std::vector<Chunk>&, const Mat4& vp, V3 eye, bool indexed = false);  // of the mesh bound, those in view, the nearest first
  std::vector<std::pair<size_t, size_t>> boardRange_;  // each strikable instance's floats in scenery_
  std::vector<std::vector<float>> boardVerts_;
  std::vector<V3> boardFoot_;
  std::vector<float> boardFace_;
  std::vector<int> boardState_;
  unsigned prog_ = 0, skyProg_ = 0, skyVao_ = 0;
  int uMvp_ = -1, uModel_ = -1, uTint_ = -1, uEye_ = -1, uAlpha_ = -1, uFog_ = -1;
  int uDentN_ = -1, uDentA_ = -1, uDentB_ = -1;  // a car's dents (Damage.h)
  Daylight day_ = daylightAt(kDefaultHour);
  float exposure_ = 1.f;
  V3 lightDir_ = day_.sunDir, lightCol_ = day_.sunColour;  // the sun's, or after dark the moon's
  Mat4 toCar_;                                             // the player's car (outOfCar in the shaders)
  V3 carLo_, carHi_, cabin_;
  void placeCarBox(const RaceCar& car);
  void setCarBox(unsigned prog);
  void placeOthers(const DrawExtras&, V3 eye);
  void setOtherCars(unsigned prog);
  float toOthers_[128], othersLo_[24], othersHi_[24];
  int othersNear_ = 0;
  bool envDirty_ = true;
  // the headlamps: each side's lens centre in the model frame (none: no lamps)
  std::vector<V3> headlamps_;
  V3 headWorld_[2], headF_{1, 0, 0}, headL_{0, 1, 0}, headU_{0, 0, 1};
  V3 podWorld_{0, 0, 0};  // the middle of the lamps over the bonnet (LampPod.h), on a night stage
  bool podOn_ = false;
  float lampsNow_[3] = {0, 0, 0};
  void setLamps(float running, float brake, float reverse);
  bool headOn_ = false, dark_ = false, dipped_ = false;
  // the floodlights' illuminance on the ground (Floodlights.h), as a texture
  unsigned floodTex_ = 0;
  FloodMap floodMap_;
  float floodBox_[4] = {0, 0, 0, 0};  // x0, y0, 1/width, 1/height (m)
  bool floodOn_ = false;
  float wet_ = 0, clock_ = 0, soak_ = 0;
  bool rain_ = false;   // cloud over the whole sky, and what falls from it: rain, or snow_
  float snow_ = 0.f;
  float haze() const { 
    if (snow_ > 0.f) return 3.9f / snowSight(snow_);
    // visibility is 3.9 over this (Koschmieder). A clear day's is 20 to 40 km (the Met Office's "very good"): 26 here, a town's 20; dust hangs
    // over a dry dirt road all day (a prior). It was 11, 8 and 3.5: a low sun laid a veil over a stand 100 m off that no photograph has
    if (!ground_ || rain_ || wet_ > 0.3f) return 0.00035f;
    if (ground_->trail() || (ground_->kind() == TrackKind::Rally && ground_->cover() == Cover::Gravel)) return 0.0005f;
    return ground_->kind() == TrackKind::Street ? 0.0002f : 0.00015f;
  }
  // dressed for a warm day: dry, and no snow about
  float warm() const { return !rain_ && wet_ < 0.02f && (!ground_ || ground_->cover() != Cover::Snow) ? 1.f : 0.f; }
  std::vector<OilPatch> oil_;
  std::unique_ptr<Standing> stands_;
  std::map<const RaceCar*, GroundLight> below_;  // each car's, following what lies beside it in some tenths of a second
  void groundLight(const RaceCar&, const M3& R);
  unsigned turfTex_ = 0;
  std::vector<signed char> turfBytes_;
  unsigned standTex_ = 0;  // what stands round the track (Standing.h), for the wet road's reflections
  struct Span { V3 at, through; float lo, hi, half, tone; };  // a bridge or gantry over the road: its foot's middle, the way through, m
  std::vector<Span> spans_;
  std::unique_ptr<GroundMap> belowMap_;  // the ground's light, for what stands beside it (GroundLight.h)
  unsigned belowTex_ = 0;
  V3 belowSun_{0, 0, 0};
  int belowRow_ = 0;                  // how far it has got: a few rows a frame, the whole at once on a new track
  void lightBelow();                  // its share of sun again, if the sun has moved
  void setBelow(unsigned prog);
  float standBox_[4] = {0, 0, 0, 0};  // its corner; 1 / its side; 1 if there
  unsigned waterTex_ = 0, rubberTex_ = 0, noiseTex_ = 0;
  int uNoiseLoc_ = -1;
  unsigned groundProg_ = 0;  // the ground's half of the main shader; each of its uniforms, there and in the main program
  struct SharedUniform { unsigned type; int from, to; };
  std::vector<SharedUniform> groundUniforms_, sceneUniforms_;
  unsigned sceneProg_ = 0;
  struct Ground { unsigned prog = 0; std::vector<SharedUniform> uniforms; };
  std::map<std::pair<int, int>, Ground> grounds_;  // the ground's program by kind of track and cover (groundFor)
  void countTextures(unsigned prog) const;
  void shareUniforms(unsigned own, std::vector<SharedUniform>& into);
  bool groundFor(const Track& t);
  void useShared(unsigned prog, const std::vector<SharedUniform>& shared);
  void useScene();
  void useGround();
  int rubberNl_ = 0, rubberNs_ = 0, rubberSeen_ = -1;
  bool grimy_ = false;
  int waterNl_ = 0, waterNs_ = 0, waterFrame_ = 0;
  float waterInvT_ = 1.f;
  bool waterAny_ = false;
  float roadHalf_ = 6.f, outer_ = 0.f, apron_[2] = {0.f, 0.f};  // the tarmac's half width; a speedway's wall side, and how far its tarmac goes on beyond the road there and on the other
  float waterHalf_ = 7.2f;  // the water grid's half width (TrackWater)  // any water on the road at all (else the shader skips it)
  float oilA_[32] = {}, oilB_[32] = {};
  std::vector<V3> floodLamps_;  // every lamp head; the four nearest the car go to the shader
  std::vector<FloodLamp> floodAims_;  // the same, with their aims
  float pitBays_ = 0;                // the garages' middle, metres past the pit lane's start
  float floodK_ = 0;                  // their intensity scale (FloodMap::k)
  // the car's key lights at night: the four strongest floodlights on it,
  // faded in by keyW_; the first two cast the car's shadows, by keyS_
  int keyN_ = 0;
  FloodLamp key_[4];
  float keyW_[4] = {0, 0, 0, 0}, keyS_[2] = {0, 0};
  float share_ = 1.f;
  unsigned shadowFbo2_ = 0;
  Mat4 lightVp2_, carVp_;
  float carLamps_[40] = {};  // the cars' lamps a wet road mirrors after dark: place, strength (< 0: red)
  float bodyAt_[20] = {}, bodyTo_[20] = {}, bodyCol_[60] = {};  // the nearest cars as a wet road mirrors them (wetLamps)
  float reflPts_[64] = {};
  V3 carPos_{0, 0, 0};
  std::map<std::pair<unsigned, const char*>, int> lightLocs_;  // setLightUniforms' cache  // the lamps a wet road reflects (xyz, weight)
  float farBox_[4] = {0, 0, 0, 0};
  float farCars_ = 0.f;  // by day: the second layer holds the other cars
  bool keyShadow_ = false;
  bool farCar_ = false;  // drawModelCar: a far car, small parts left out  // the strongest is a floodlight: the car's map is from it

  void setLightUniforms(unsigned prog);
  int uSkyInvVp_ = -1, uLightVp_ = -1, uUnlit_ = -1, uTexLoc_ = -1, uShadowLoc_ = -1;
  unsigned depthProg_ = 0, shadowFbo_ = 0, shadowTex_ = 0, surfTex_ = 0, carTex_ = 0, worldTex_ = 0;
  unsigned worldAlbTex_ = 0, worldNrmTex_ = 0, foliageTex_ = 0, foliageLitTex_ = 0;
  int uCarTexLoc_ = -1, uWorldTexLoc_ = -1, uWorldAlbLoc_ = -1, uWorldNrmLoc_ = -1, uTrackKindLoc_ = -1;
  int trackKind_ = 0;
  int uDepthMvp_ = -1, uWheel_ = -1, uPlateMid_ = -1, uLamps_ = -1, uPaint_ = -1;
  V3 paint_{0, 0, 0};
  float paintMetal_ = -1.f;  // < 0: the model's own paint
  unsigned skidVao_ = 0, skidVbo_ = 0;
  unsigned zoneVao_ = 0, zoneVbo_ = 0;  // a drifter's zones, painted on the road
  int zoneCount_ = 0;
  unsigned guideProg_ = 0, guideVao_ = 0, guideVbo_ = 0;
  int guideCount_ = 0;
  unsigned rutTex_ = 0;
  std::vector<signed char> rutBytes_;
  float rutOn_ = 0.f;
  unsigned shadowProg_ = 0, shadowVao_ = 0, shadowVbo_ = 0;
  int uShadowVp_ = -1;
  // the scenery's shadow maps (static casters: scenery and posts)
  struct SceneShadow {
    int size = 2048;
    unsigned tex = 0, fbo = 0;
    Mat4 vp;
    V3 centre{0, 0, 0};
    float half = 80.f, depth = 1.f;
    bool valid = false;
  };
  SceneShadow near_, far_{4096};
  float nearAt_[4] = {0, 0, 2, 3};  // where the near one gives way to the far one, in its own clip space: its middle now, where the fade begins and ends
  V3 sceneMin_{0, 0, 0}, sceneMax_{0, 0, 0};
  unsigned sceneDepthProg_ = 0;
  int uSceneDepthMvp_ = -1, uSceneDrop_ = -1, uShadowNearLoc_ = -1, uShadowFarLoc_ = -1, uLightVpNear_ = -1, uNearAt_ = -1, uLightVpFar_ = -1, uSceneBias_ = -1;
  void renderSceneShadow(SceneShadow&, V3 centre, V3 sun, float half);
  void drawDust(const DustPlume&, const Mat4& vp, V3 eye, V3 right, V3 up);
  unsigned dustProg_ = 0, dustVao_ = 0, dustVbo_ = 0;
  unsigned debrisProg_ = 0, debrisVao_ = 0, debrisVbo_ = 0, rainProg_ = 0, snowProg_ = 0, veilProg_ = 0;
  Mesh plate_;                          // a unit box, for the pieces of cars
  Mesh cone_;
  std::map<std::string, V3> ownPaint_;  // each model's own body colour
  void drawParts(const DrawExtras&, const Mat4& vp, V3 eye);
  void drawCones(const Cones&, const Mat4& vp, V3 eye);
  void makeCone();
  unsigned sparkProg_ = 0, sparkVao_ = 0, sparkVbo_ = 0;
  void drawSparks(const Sparks&, const Mat4& vp, int w, int h);
  unsigned crumbProg_ = 0, crumbVao_ = 0, crumbVbo_ = 0;
  void drawCrumbs(const GlassCrumbs&, const Mat4& vp, V3 eye, int w, int h);
  void drawDebris(const Debris*, const Strewn*, const Mat4& vp, float pxPerRad, V3 eye);
  V3 footMin_{-2.2f, -0.9f, 0.15f}, footMax_{2.2f, 0.9f, 0.15f};  // the model's footprint (ContactShadow.h)
  // the sky's environment: a cube map (reflections, haze) and its light on
  // matte surfaces as spherical harmonics (EnvLight.h)
  unsigned envTex_ = 0, envFbo_ = 0;
  unsigned cloudProg_ = 0, shapeTex_ = 0, domeTex_[2] = {0, 0}, domeFbo_ = 0, cloudShadeTex_ = 0, fibreTex_ = 0, skyTex_ = 0;
  float skyHour_ = -1.f;  // the hour skyTex_ is for  // the clouds, and their shade on the ground (CloudDome.h)
  int domeNow_ = 0, domeStrip_ = 256;
  double domeMade_[2] = {-1e9, -1e9}, domeClock_ = 0, domeDone_ = -1e9, shadeMade_ = 0;
  bool domeComing_ = false;
  V3 domeEye_[2], domeAt_{0, 0, 0}, shadeFrom_{0, 0, 0};
  std::vector<float> shadeHere_;
  float dayExposure_ = 1.f, lift_ = 1.f;
  double adaptedAt_ = -1e9;
  float cloudShadeAt(V3 p) const;
  void adaptToShade(V3 at);
  V3 domeOff(int k, double now, V3 eye) const;
  V3 domeSun_{0, 0, 0};
  const void* domeGround_ = nullptr;
  void growClouds(double now, V3 eye);
  void setClouds(double now, V3 eye);
  unsigned reflTex_ = 0, reflFbo_ = 0, reflDepth_ = 0;  // the scene round the player's car
  // the sky, track, scenery and plants within `reach` of c, ahead of it (`ahead` zero: all round), into the bound buffer
  void drawSurround(const Mat4& vp, V3 c, V3 ahead, float reach, float time, float linearOut);
  // the player's mirrors (Mirror.h): from the driver's seat, the view behind drawn small for each in sight, in turn
  void renderMirrors(const Camera&, const Mat4& vp, const RaceCar&, const DrawExtras&, float time);
  void drawMirrors(const Mat4& vp, const RaceCar&);
  V3 bodyTone(const CarStyle&, const Paint&, int number, V3 at) const;  // what colour a car is there, its livery's bands with it
  unsigned glareProg_ = 0, glareVao_ = 0, glareVbo_ = 0;
  void drawGlare(const Mat4& vp, const Mat4& proj, const Camera&, const RaceCar&, const DrawExtras&);  // the veil round the lamps at night (Glare.h)
  void wetLamps(V3 eye, V3 look, const RaceCar&, const DrawExtras&);  // fills reflPts_ and carLamps_
  struct MirrorView { MirrorGlass glass; unsigned tex = 0; Mat4 look; bool ready = false, seen = false; };  // look: ray (model frame) to picture
  std::vector<MirrorView> mirrors_;
  std::string mirrorsOf_;  // the model they were made for
  unsigned mirrorProg_ = 0, mirrorFbo_ = 0, mirrorDepth_ = 0, mirrorVao_ = 0, mirrorVbo_ = 0;
  int mirrorNext_ = 0;
  bool mirrorPicture_ = false;  // a car some way off is being drawn small, in a mirror's picture
  bool mirrorsUp_ = false;  // the player's car is being drawn with drawMirrors' glasses
  V3 mirrorEye_{0, 0, 0};  // the driver's, in the model's frame
  int reflAge_[6] = {5, 4, 3, 2, 1, 0};  // frames since each side of it was drawn
  Mesh reflScenery_;  // the scenery again, sorted into cells for the reflection pass
  std::map<long long, std::pair<int, int>> reflCells_;  // cell -> first vertex, count
  bool reflReady_ = false;
  int reflSize_ = 0;
  void sizeReflections();
  int uEnvLoc_ = -1, uShLoc_ = -1, uSkyTime_ = -1, uSkyLinear_ = -1;
  float sh_[27] = {};
  double envAt_ = -1e9;
  void renderEnvironment(float time, bool projectLight);
  double clock_s_ = -1.0;
  bool still_ = false;
  double lastDrawn_ = -1.0, stoodStill_ = 0.0;
  Quality q_ = qualities()[kNormalQuality];
  unsigned msFbo_ = 0, msRb_[2] = {0, 0}, msDepth_ = 0;  // the scene's own multisampled buffer
  unsigned resFbo_ = 0, resTex_[2] = {0, 0};  // it resolved, at its own size: colour, depth
  // motion blur: how each pixel moved while the shutter was open, then the picture smeared along it (Render.cpp kMoveFs)
  struct Moving { V3 pos; M3 rot; };
  struct Move {
    bool on = false, valid = false;  // valid: the last frame's view is known and this follows from it
    double at = -1.0;
    V3 eye, fwd;
    Mat4 turn;                       // the view without its place
    std::map<const RaceCar*, Moving> cars;
    // this frame's uniforms
    Mat4 inv, still;
    float share = 0.f;               // of the last frame's movement, the shutter's
    int n = 0, wheels = 0;
    float reach[32], go[32], ball[32], toCar[128], was[128], is[128], lo[32], hi[32], road[32], hub[128], axle[128], spin[32], foot[32];
  } move_;
  void drawNear(const Mat4& proj, bool noCars = false);
  std::vector<Mat4> solidBox_;  // the cars whose depth went first: from the eye's space to each one's box
  void drawShade(const Mat4& proj);
  void noteMovement(const Camera&, const Mat4& proj, const RaceCar&, const DrawExtras&, double now);
  void drawBlur();
  bool photo_ = false;
  Held held_ = Held::Still;
  float dazed_ = 0.f;
  unsigned dazeProg_ = 0, dazeTex_ = 0;
  void drawDazed();
  float focusSpread_ = 0.f, focusAt_ = 10.f, depthP_[2] = {0.f, 0.f};
  bool focusFine_ = false;
  unsigned focusProg_ = 0;
  void drawFocus();
  unsigned moveProg_ = 0, blurProg_ = 0, moveFbo_ = 0, moveTex_ = 0;
  unsigned shadeProg_ = 0, shadeNearProg_ = 0, shadeNearTex_ = 0, shadeNearFbo_ = 0, shadeFbo_ = 0, shadeTex_ = 0, shadeLayProg_ = 0;  // where things meet (drawShade), at half the picture's size
  int winW_ = 0, winH_ = 0;
  int msW_ = 0, msH_ = 0, msN_ = 0;
  bool wantsBlur_ = false;
  void blurOrNot() { move_.on = wantsBlur_ && (q_.blur || photo_); }
  void renderReflections(V3 at, float time, V3 eye, V3 look);
  Mesh track_, cube_, wheel_, posts_, scenery_, hiders_, verge_;
  struct FoliageProto { unsigned vao = 0, vbo = 0, ibo = 0; int vertCount = 0; };  // (vertCount: of the index)
  struct FoliageInstance { float px, py, pz, scale; float cy, sy, hScale, phase; float r, g, b, pad; };
  struct FoliageLayer { FoliageProto proto; unsigned instVbo = 0; int instCount = 0; bool castShadow = true; bool refl = false; float top = 0, wide = 0; };  // (top, wide: its height and half its breadth at scale 1)
  std::vector<FoliageLayer> foliage_;
  std::vector<std::vector<std::array<float, 2>>> cardShapes_;  // each plant picture's outline
  // the plants by 24 m cells, each with one list a layer, and the grass near the eye by
  // 6 m cells grown as they come into reach
  struct PlantCell { V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; std::vector<std::vector<FoliageInstance>> plants; };
  std::map<long long, PlantCell> plantCells_;
  std::map<long long, std::vector<FoliageInstance>> grassCells_;
  std::unordered_map<long long, FoliageInstance> turfCells_;  // squares of turf drawn blade by blade (scale 0: none there)
  // where each square round the eye is kept, looked up once (null: not yet)
  struct TurfNear {
    int gx = 0, gy = 0, n = -1;
    std::vector<const FoliageInstance*> of;
    void about(int x, int y, int reach) {
      const size_t all = size_t(2 * reach + 1) * size_t(2 * reach + 1);
      if (of.size() == all && x == gx && y == gy && reach == n) return;
      gx = x; gy = y; n = reach;
      of.assign(all, nullptr);
    }
  } turfNear_;
  std::unique_ptr<Track> ground_;  // a copy, to grow the grass on
  std::vector<std::vector<FoliageInstance>> picked_;
  // what the next drawFoliage draws: the plants within `reach` of the eye (in view, given
  // vp), trees beyond `hero` in their simple form
  V3 grassAt_{0, 0, 0};  // the middle of the drawn grass: the eye, or what a long lens is turned on
  void pickFoliage(V3 eye, const Mat4* vp, float reach, float hero, float small, float grass);
  unsigned foliageProg_ = 0, foliageFirstProg_ = 0, foliageDepthProg_ = 0;
  int uFolVp_ = -1, uFolTex_ = -1, uFolBarkTex_ = -1;
  int uFolClock_ = -1, uFolDepthVp_ = -1, uFolDepthTex_ = -1;
  void initFoliage();
  void buildFoliageInstances(const Track&, const Terrain&, const std::vector<struct SceneryInstance>&, const LaidOut*);
  void drawFoliage(const Mat4& vp, V3 eye, float fog, float linearOut, float clock, bool reflOnly = false);
  void drawFoliageDepth(const Mat4& vp);
  void solidFirst(const RaceCar&, const Mat4& vp);
  int grain_ = 0;  // the form the car being drawn is in (carGrain)
  int carGrain(float far, float fovYDeg) const;
  void drawCorners(const Mesh&) const;
  unsigned solidProg_ = 0;
  // what every shader lit like the plants needs: the eye, the sky's light, the shadow maps
  void setFoliageLight(unsigned prog, V3 eye, float fog, float linearOut);
  // the people beside the track (People.h), near ones in full, and their shadows on the ground
  struct PersonInstance { float at[4], turn[4], arms[4], pose[4], top[4], legs[4]; };
  void drawPeople(const People&, const Mat4& vp, V3 eye, float fog, float linearOut, float reach);
  unsigned peopleProg_ = 0, peopleVao_[6] = {}, peopleVbo_[6] = {}, peopleIbo_[6] = {}, peopleInst_ = 0, tapeVao_ = 0, tapeVbo_ = 0, brollyVao_ = 0, brollyVbo_ = 0;
  void makePeople();
  // the stands' crowds
  struct CrowdBlock { V3 mid; size_t from, n; };
  void seatCrowd(const std::vector<struct SceneryInstance>&, const std::array<struct DayShare, 10>& rows);
  unsigned shareVbo_ = 0, sceneIbo_ = 0;  // the buildings' daylight, a corner (SceneryLight)
  void drawCrowd(const Mat4& vp, V3 eye, float fog);
  std::vector<CrowdBlock> blocks_;
  unsigned crowdInst_ = 0;
  unsigned signTex_ = 0;  // the boards' pictures (textures/signs.png)
  void useSigns();
  std::vector<Star> stars_;
  unsigned starProg_ = 0, starVao_ = 0, starVbo_ = 0;
  int starCount_ = 0;
  float starsAt_ = -1.f;  // the hour they are placed for
  void drawStars(const Mat4& vp, V3 eye, float pixel, float time);
  int peopleCount_[6] = {}, tapeCount_ = 0, gearFrom_ = 0, tapesDown_ = -1;
  const void* tapesOf_ = nullptr;
  const People* people_ = nullptr;  // this frame's
  std::unique_ptr<Terrain> terrain_;
  CarStyle style_;
  std::map<std::string, Mesh> car_;  // the sculta car's parts (empty: grey box)
  // the live car, or (ghost set) a pose of it with its wheels at static ride
  void drawModelCar(const RaceCar&, const Mat4& vp, bool depthOnly, const CarPose* ghost = nullptr, float alpha = 1.f);
  void makeTextures();
  int uTyrePaint_ = -1;
  void drawCar(const RaceCar&, const Mat4& vp, bool depthOnly);
  struct ModelSet {
    std::map<std::string, Mesh> parts;
    CarStyle style;
    V3 footMin{0, 0, 0}, footMax{0, 0, 0};
    std::vector<V3> headlamps;
    float wheelDims[4] = {0.32f, 0.229f, 0.113f, 0.165f};  // tyre and rim radius, half width, disc radius
    V3 dials[2] = {{0, 0, 0}, {0, 0, 0}};  // tachometer and speedometer, their middles
    float dialSize[2] = {0.055f, 0.055f};  // and radii
    Windscreen screen;
    LiveryPanels panels;
    Box3 mirrorIn, mirrorDoor;  // the interior mirror's extent, and the left door mirror head's
    std::vector<V3> pod;  // the night stage's lamps (none on an open-wheeler)
    std::vector<V3> taillamps;
    PlateText plate;  // where its registration is (NumberPlate.h), and those made so far
    std::map<uint32_t, Mesh> plates;
  };
  CarStyle coming_;  // the car asked for, if its model has yet to come
  bool carComing_ = false;
  V3 dials_[2] = {{0, 0, 0}, {0, 0, 0}};
  float dialSize_[2] = {0.055f, 0.055f};
  float wheelDims_[4] = {0.32f, 0.229f, 0.113f, 0.165f};
  std::map<std::string, ModelSet> models_;  // by model file
  std::map<std::string, Mesh> driver_;      // the person at the wheel, in every one of them
  std::map<std::string, std::array<float, 12>> cabinCube_;  // by model: the daylight at the driver's chest, six ways (sky, ground)
  std::map<std::string, ArmPlan> arms_;     // each model's driver: their arms over the whole turn of its wheel
  float trackWithin_ = 0.f;  // drawTrack: only what lies within this of the car (m; 0: all of it)
  Mesh castSheet_;
  bool castPass_ = false;  // into the far cars' map: coarse forms do
  bool shadowPass_ = false;  // a depth pass seen from the sun or a lamp, not from the camera
  ModelSet buildModel(const CarStyle&);
  // the liveries made so far, by model, paint and number
  struct LiveryLook { Livery livery; unsigned tex = 0; V3 base; float behind = -1e3f, top = 1e3f, strip = 1e3f; };  // (strip: where the windscreen's begins) behind this x its bands stop at this height
  std::map<std::string, LiveryLook> liveries_;
  GlyphSheet glyphs_;
  int number_ = 0;
  uint32_t plateKey_ = 0;  // whose registration the cars drawn next have
  const char* paintName_ = "";
  int uStrip_ = -1, uGlove_ = -1, uLivery_ = -1, uBand_ = -1, uBandCol_ = -1, uLiveryPart_ = -1, uLiveryTex_ = -1, uBandTop_ = -1, uUnder_ = -1, uSoil_ = -1, uGrime_ = -1, uTide_ = -1, uGrit_ = -1, uKeepShade_ = -1;
  float bandTop_[2] = {-1e3f, 1e3f};
  bool liveried_ = false;  // the car now being drawn has one
  bool bare_ = false;
  int adverts_ = 1;
  struct LiveryWant { const CarStyle* style; Paint paint; int number; };
  void makeLiveries(const std::vector<LiveryWant>&);
  void useLivery(const CarStyle&, const Paint&, int number);  // for the cars drawn next (0: none)
  const ModelSet& model(const CarStyle&);
  void useModel(const ModelSet&);
  Mesh upload(const std::vector<float>& v);  // pos3 nrm3 col3 uv2 mat1 per vertex
  Mesh airbag_;            // the player's, while it has fired (count 0: it has not)
  std::vector<float> airbagCloth_;
  bool kmh_ = false;
  std::map<std::string, Mesh> dialFaces_;  // what is printed on each car's two dials, by its model and scales
  const Mesh& dialFacesOf(const RaceCar&);
  void drawScreen(const RaceCar&, const Mat4& vp, const Mat4& body, float alpha);
  Mesh screenMap_, screenDot_;
  std::map<int, Mesh> screenCharge_;  // by percent
  CircuitMap screenMapOf_;
  bool screenMapMade_ = false;
  Mesh wheelScreen_;  // the single-seater's, as it reads now
  std::vector<float> wheelScreenVerts_;
  const Windscreen* screen_ = nullptr;  // the active car's
  const Windscreen* wipersOf_ = nullptr;
  const RaceCar* wetCar_ = nullptr;
  WetGlass glass_;
  Mesh wipers_;
  std::vector<float> wiperVerts_;
  float wipersAt_ = -1.f;
  // the same of each rival, taken up while their car is drawn
  struct WetOn { const Windscreen* screen = nullptr; const Windscreen* wipersOf = nullptr; const RaceCar* car = nullptr; WetGlass glass; Mesh wipers; float at = -1.f; };
  std::vector<WetOn> theirs_;
  void swapWet(WetOn&);
  int uDrops_ = -1, uGone_ = -1, uCrack_ = -1, uCrackN_ = -1;
  V3 eye_{0, 0, 0};  // where the view being drawn is from
  void wetGlass(const M3& R);
  void uploadLive(Mesh&, const std::vector<float>& verts, float lit);
  const RaceCar* airbagIn_ = nullptr;
  float airbagAt_ = -1.f;
  V3 airbagEye_{0, 0, 0};
  // the outside of a car, kept to be made finer once it is dented: a dent moves a mesh's corners alone. (Fine from the start, a race of eight took
  // 1.5 ms a frame longer.) By the coarse mesh's vertex array
  struct Bend { std::vector<float> corners; std::vector<unsigned> index; float edge = 0.f; Mesh fine; };
  std::unordered_map<unsigned, Bend> bends_;
  int bendLeft_ = 0;  // triangles that may still be made finer this frame
  const Mesh& bent(const Mesh& coarse);
  Mesh uploadCar(const std::vector<float>& v, const std::vector<float>& occ, Bend* keep = nullptr, const std::vector<float>* cabin = nullptr, bool layered = false);  // + occ1; layered: its faces lie a hair apart, and are never gathered (coarse)
  void drawMesh(const Mesh&, const Mat4& vp, const Mat4& model, V3 tint, float alpha = 1.f);
};

}  // namespace race
