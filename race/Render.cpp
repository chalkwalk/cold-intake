#define GL_GLEXT_PROTOTYPES 1
#include "Where.h"
#include "Airbag.h"
#include "Render.h"
#include "sim/Badges.h"
#include "Fetched.h"
#include "CloudDome.h"
#include "SkyTable.h"
#include "ArmPlan.h"
#include "DriverPose.h"
#include "LoadTimes.h"
#include "CardOutline.h"
#include "CoarseMesh.h"
#include "ContactShadow.h"
#include "Countryside.h"
#include "LampPod.h"
#include "RollCage.h"
#include "SkidPlate.h"
#include "Scenery.h"
#include "SceneryLight.h"
#include "DialFace.h"
#include "Glare.h"
#include "Guide.h"
#include "Standing.h"
#include "Textures.h"
#include "WheelShade.h"
#include <string_view>
#include <unordered_map>
#include "Gl.h"
#include "Threads.h"
#include <algorithm>
#include <array>
#include <optional>
#include <chrono>
#include <atomic>
#include <set>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <unordered_map>
#include <thread>
#include <vector>


namespace race {
namespace {

constexpr float kPi = 3.14159265f;
constexpr int kEnvSize = 128;
constexpr float kReflCell = 40.f;  // the reflection pass's scenery cells (m)

// how far the dents push a point of the car (Damage.h)
#define ES_DENTS R"(uniform int uDentN; uniform vec4 uDentA[12], uDentB[12];
vec3 dentAt(vec3 at) {
  vec3 by = vec3(0.0);
  for (int i = 0; i < uDentN; ++i) {
    float d = length(at - uDentA[i].xyz) / uDentA[i].w;
    if (d < 1.0) {
      float f = (1.0 - d * d); f *= f;
      float fold = 0.8 + 0.35 * sin(dot(at, vec3(23.0, 17.0, 29.0))) * sin(d * 11.0);
      by += uDentB[i].xyz * uDentB[i].w * f * fold;
    }
  }
  return by;
}
)"
// nine samples of a shadow map (each the mean of four texels, by the hardware) placed and weighted so that together they are a smooth
// tent five texels wide: I. Castano, "Shadow Mapping Summary, part 1" (The Witness, 2013). Evenly spaced and weighted, as they were,
// they left a weave on every gap in the leaves
#define ES_TENT R"(
void tent(float at, out float base, out vec3 to, out vec3 share) {
  base = floor(at + 0.5);
  float s = at + 0.5 - base;
  base -= 0.5;
  share = vec3(4.0 - 3.0 * s, 7.0, 1.0 + 3.0 * s) / 12.0;
  to = vec3((3.0 - 2.0 * s) / (4.0 - 3.0 * s) - 2.0, (3.0 + s) / 7.0, s / (1.0 + 3.0 * s) + 2.0);
}
)"
constexpr int kRutUnit = 21;   // and of the ruts in soft ground
constexpr int kTurfUnit = 20;  // the texture unit of the grass laid down by wheels
constexpr int kDomeUnit = 18, kShadeUnit = 17, kFibreUnit = 9, kDomeSize = 2048, kShadeSize = 512;  // (and 19: the clouds, CloudDome.h)
constexpr int kMostTextures = 13;  // that one shader may read; and no unit past twice as many
constexpr int kSkyUnit = 23;    // the clear sky by day (SkyTable)
constexpr int kBelowUnit = 22;  // the ground's light (GroundMap)
#define ES_BELOW R"(
// the light of the ground beside something standing (GroundMap: colour and share of sun, and its height), less the mean the sky holds. What a
// wall gets at a height h comes half from nearer than 1.7 h, half from further
uniform sampler2DArray uBelowMap; uniform vec4 uBelowBox; uniform vec3 uBelowMean; uniform vec4 uBelowLit;  // corner, 1 / side, texels a side (0: none); sun, sky, wet, floodlights
vec3 belowAt(vec3 p, vec2 way) {
  if (uBelowBox.w < 0.5) return vec3(0.0);
  vec2 uv = (p.xy - uBelowBox.xy) * uBelowBox.z;
  float off = 1.7 * clamp(p.z - textureLod(uBelowMap, vec3(uv, 1.0), 0.0).r, 1.2, 20.0);
  vec2 there = uv + way * off * uBelowBox.z;
  float wide = log2(max(off * uBelowBox.z * uBelowBox.w, 1.0)), lux = 0.0;
  vec4 g = textureLod(uBelowMap, vec3(there, 0.0), wide);
  if (uBelowLit.w > 0.0) lux = textureLod(uBelowMap, vec3(there, 1.0), wide).g;  // (by night, what the floodlights throw on it)
  return g.rgb * (uBelowLit.y + uBelowLit.x * g.a * cloudShade(p.xy) + uBelowLit.w * lux) * uBelowLit.z - uBelowMean;
}
// how much of the sky's light gets to p past what stands round it (a), and what that passes on of the light on it (rgb), by which of
// its sides the sun is on (GroundMap::bounce). Clear of it all by 24 m up
vec4 aroundAt(vec3 p) {
  if (uBelowBox.w < 0.5) return vec4(0.0, 0.0, 0.0, 1.0);
  vec2 uv = (p.xy - uBelowBox.xy) * uBelowBox.z;
  vec4 g = textureLod(uBelowMap, vec3(uv, 1.0), 0.0);
  float h = p.z - g.r, open_ = mix(mix(g.b, g.a, clamp(h / 8.0, 0.0, 1.0)), 1.0, smoothstep(8.0, 24.0, h));
  vec4 by = textureLod(uBelowMap, vec3(uv, 2.0), 0.0);
  return vec4(by.rgb * clamp((1.0 - open_) / max(1.0 - g.b, 0.02), 0.0, 1.0) * (uBelowLit.y + by.a * uBelowLit.x) * uBelowLit.z, open_);
}
// the same for a building's side, asked for 3 m before it (at it, the map holds the building itself). There the building hides the half
// of the sky behind the wall, all but 0.15 of it (GroundMap::open's kSolid); the wall looks out on the other half
vec4 aroundWall(vec3 p, vec2 n) {
  vec4 a = aroundAt(p + vec3(3.0 * n, 0.0));
  float front = mix(a.a, clamp(2.0 * a.a - 0.15, 0.0, 1.0), dot(n, n));
  return vec4(a.rgb * clamp((1.0 - front) / max(1.0 - a.a, 0.02), 0.0, 1.0), front);
}
)"
const char* kVs = R"(#version 330 core
)" ES_CLOUD_SHADE R"(out float vSunHere;
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in vec3 aCol;
layout(location=3) in vec2 aUv; layout(location=4) in float aMat; layout(location=5) in float aOcc;
layout(location=6) in vec2 aCabin;
uniform mat4 uMvp, uModel, uLightVp, uLightVp2, uLightVpNear, uLightVpFar;
// a car's dents (Damage.h), in its model frame: A = centre and radius, B = the
// push (unit) and the depth. Each pushes the panel in, most at its centre,
// with a crumple: ripples across the push, as folded sheet metal
)" ES_DENTS R"(out vec3 vNrm, vCol, vWorld, vObj, vObjN; out vec2 vUv, vCabin; out float vMat, vOcc; out vec4 vLight, vLight2, vLightNear, vLightFar;
#ifndef RUTS
out vec4 vAround;
#endif
#ifdef BELOW
out vec3 vBelow;
#endif
)" ES_BELOW R"(
#ifdef RUTS
// the ground as wheels have left it (Ruts.h): 64 m round the eye, repeated; sand and mud alone sink (aCol.g; over 1.5 is water)
uniform sampler2D uRuts; uniform vec3 uRutsAt;  // the eye's place; 1 on a 4x4 course, whose fine mesh sinks, 2 elsewhere, 0 none
#endif
void main() {
  vec3 pos = aPos + dentAt(aPos);
#ifdef RUTS
  if (uRutsAt.z > 0.5 && uRutsAt.z < 1.5 && abs(aCol.g) > 0.02 && aCol.g < 1.5) pos.z -= 0.40 * textureLod(uRuts, pos.xy / 64.0, 0.0).r * (1.0 - smoothstep(24.0, 29.0, distance(pos.xy, uRutsAt.xy)));
#endif
  vec4 w = uModel * vec4(pos, 1.0);
  vObj = pos; vObjN = aNrm;
  vSunHere = cloudShade(w.xy);
  vWorld = w.xyz; vNrm = mat3(uModel) * aNrm; vCol = aCol; vUv = aUv; vMat = aMat; vOcc = aOcc; vCabin = aCabin;
#ifdef BELOW
  vBelow = belowAt(w.xyz, length(vNrm.xy) > 0.05 ? normalize(vNrm.xy) : vec2(0.0));
  if (aCabin.x > 0.3) { vCabin = 2.0 * aCabin; vOcc = 2.0 * aOcc; }  // (a building's shares, sent as halves)
#endif
#ifdef RUTS
  // (the ground, at the map's own height. Its three colours go where nothing else does: with the share, where a car has its cabin's, and
  // in the fourth places of the scenery's shadow maps, 1 under parallel light. One varying more took 2.7 ms of a frame on the PN50)
  vCabin = vec2(1.0, 0.0);
  vec3 sent = vec3(0.0);
  if (uBelowBox.w > 0.5) {
    vec2 uv = (w.xy - uBelowBox.xy) * uBelowBox.z;
    // (what stands up of it, a barrier or a wall, does not see the houses behind it, and faces half the sky before it: as aroundWall. It had the
    // sky of the ground at its foot, 0.36 of it on a street where the road before it had 0.70, and its shade was half as light as it should be)
    float up_ = length(vNrm.xy) / max(length(vNrm), 1e-3), stands_ = smoothstep(0.3, 0.8, up_);
    if (up_ > 0.3) uv += 3.0 * stands_ * normalize(vNrm.xy) * uBelowBox.z;
    vec4 by = textureLod(uBelowMap, vec3(uv, 2.0), 0.0);
    float round_ = textureLod(uBelowMap, vec3(uv, 1.0), 0.0).b;
    vCabin.x = mix(round_, clamp(2.0 * round_ - 0.15, 0.0, 1.0), stands_);
    sent = by.rgb * clamp((1.0 - vCabin.x) / max(1.0 - round_, 0.02), 0.0, 1.0) * (uBelowLit.y + by.a * uBelowLit.x) * uBelowLit.z;
    // (what stands up of the ground, a barrier, a tyre wall, a bank, has light off the ground before it, as cars and houses have)
    if (up_ > 0.3) sent += stands_ * 0.5 * max(belowAt(w.xyz, normalize(vNrm.xy)) + uBelowMean * (1.0 - vCabin.x), vec3(0.0));
  }
#elif defined(BELOW)
  vAround = aroundWall(w.xyz, vNrm.xy);
#else
  vAround = aroundAt(w.xyz);
#endif
  vLight = uLightVp * w;
  vLight2 = uLightVp2 * w;
  vLightNear = uLightVpNear * w;
  vLightFar = uLightVpFar * w;
#ifdef RUTS
  vCabin.y = sent.r; vLightNear.w = sent.g; vLightFar.w = sent.b;
#endif
  gl_Position = uMvp * vec4(pos, 1.0);
  if (uDentN > 0) {
    // which of two layers is in front is judged as the car was built: between their corners a coarse one (a grille) and a fine one (the
    // bumper round it) follow a dent some way apart, and cut through each other. It also keeps a wing pushed onto its wheel outside it
    vec4 built = uMvp * vec4(aPos, 1.0);
    if (built.w > 0.05 && gl_Position.w > 0.05) gl_Position.z = built.z / built.w * gl_Position.w;
  }
})";

const char* kFs = R"(#version 330 core
#ifdef LAND
#define vAround vec4(vCabin.y, vLightNear.w, vLightFar.w, vCabin.x)
#else
in vec4 vAround;
#endif
uniform vec3 uBelowMean;
#ifdef BELOW
in vec3 vBelow;
#endif
in vec3 vNrm, vCol, vWorld, vObj, vObjN; in vec2 vUv, vCabin; in float vMat, vOcc; in vec4 vLight, vLight2, vLightNear, vLightFar;
uniform mat4 uModel;
// the cars' detail textures (race/assets/make_textures.py; Textures.h for the
// order): R albedo x2, G roughness x2, BA tangent-space normal x, y
uniform sampler2DArray uCarTex;
// the world's detail textures (Textures.h worldDetailLayers):
// 0 asphalt, 1 gravel, 2 grass, 3 concrete, 4 masonry, 5 cladding, 6 bark
uniform sampler2DArray uWorldTex;
// full-colour paired ground maps (Textures.h worldAlbedoLayers/worldNormalLayers):
// 0 asphalt, 1 gravel, 2 grass, 3 forest, 4 concrete, 5 gravel_trap, 6 a pine's bark (kFoliageFs)
uniform sampler2DArray uWorldAlb, uWorldNrm;
uniform int uTrackKind;  // 0 Circuit, 1 Street, 2 Rally
uniform sampler2D uRuts; uniform vec3 uRutsAt;
// how deep wheels have pressed the ground at w (m; below 0 heaped), and which way it falls
float rutAt(vec2 w, out vec2 fall) {
  float near = 0.40 * (1.0 - smoothstep(24.0, 29.0, distance(w, uRutsAt.xy)));
  vec2 c = w / 64.0, ex = vec2(0.07 / 64.0, 0.0);
  fall = near * vec2(textureLod(uRuts, c + ex, 0.0).r - textureLod(uRuts, c - ex, 0.0).r,
                     textureLod(uRuts, c + ex.yx, 0.0).r - textureLod(uRuts, c - ex.yx, 0.0).r) / 0.14;
  return near * textureLod(uRuts, c, 0.0).r;
}
// where a mesh is too coarse to sink: the place in the furrow that the eye sees through w, and how much of the sun gets there
// past the furrow's walls and what is heaped beside it
float gRutSun = 1.0;
vec2 intoRut(vec2 w, vec3 toSun, vec3 eye) {
  float near = 0.40 * (1.0 - smoothstep(24.0, 29.0, distance(w, uRutsAt.xy)));
  if (near < 0.001) return w;
  vec3 look = normalize(vWorld - eye);
  vec2 along = look.xy / max(-look.z, 0.12);
  float z = 0.0, was = near * textureLod(uRuts, w / 64.0, 0.0).r;
  if (was > 0.0) {
    const float dz = 0.02;
    for (int i = 1; i <= 8; ++i) {
      float d = near * textureLod(uRuts, (w + along * (dz * float(i))) / 64.0, 0.0).r, at = dz * float(i);
      if (d <= at) { float a = was - z, b = at - d; z += dz * a / max(a + b, 1e-4); break; }
      z = at; was = d;
    }
  }
  vec2 p = w + along * z;
  float deep = near * textureLod(uRuts, p / 64.0, 0.0).r;
  vec2 up = toSun.xy / max(toSun.z, 0.08);
  float over = 0.0;
  for (int i = 1; i <= 5; ++i) {
    float h = 0.025 * float(i);
    over = max(over, deep - h - near * textureLod(uRuts, (p + up * h) / 64.0, 0.0).r);
  }
  gRutSun = 1.0 - smoothstep(0.0, 0.012, over);
  return p;
}
uniform float uLying;    // 1: what is drawn stands out in the snow, and wears it
uniform int uCover;      // a stage's road: 0 gravel, 1 tarmac, 2 snow, 3 earth (a 4x4 course: vCol.g + sand - mud 2 water, vCol.b - rock)
uniform vec3 uTint, uEye; uniform float uAlpha, uFog, uUnlit;
#define uSkyLevelF uSkyLevel
uniform float uSkyLevel;
// a racing livery (Livery.h): bands of colour where 0 < n . (x, |y|, z) + d < w, and a picture of what is stuck on
uniform float uLivery; uniform vec4 uStrip, uBand[3], uBandCol[3]; uniform sampler2D uLiveryTex;
// dirt (CarDirt.h): each wheel's soil; the wheels' x, front and rear, dust, washed into streaks; a wheel's own
uniform vec4 uSoil, uGrime; uniform float uGrit; uniform vec3 uTide;  // (liquid mud: how high it has stood on the body, how much of it is left; how far a body on big wheels stands above a low car's)
uniform vec4 uUnder;        // under a livery, the body's own colour and metalness: the muscle car's inlaid stripes take it
uniform vec2 uBandTop;      // behind this x (the bonnet's rear edge) the bands stop at this height
uniform float uLiveryPart;  // 1: the part is all in the first band's colour
uniform vec4 uPaint;      // the chosen body colour and its metalness; w < 0: as modelled
uniform vec3 uTyrePaint;  // the paint of the maker's name on a racing tyre; black: none
uniform vec4 uWheel;      // this car's tyre radius, rim radius, half its tyre's width, and brake disc radius (m)
uniform vec3 uLamps;      // running lights, brake lights, reversing lights (0..1)
uniform float uPlateMid;  // over 0: a rear number plate is drawn, its middle so high (model frame)
uniform sampler2DArray uTex; uniform sampler2DArrayShadow uShadow; uniform sampler2DShadow uShadowNear, uShadowFar;  // (uShadow: two of the cars', a layer each)
uniform float uWet, uRain, uClock, uSoak;
// rain on the car's glass (WetGlass.h): uDrops 0 none .. 1 wet. The windscreen's plane: its lower middle (and in w the x that parts it
// from the rear window) and the way up it; each pane's (front, sides, rear) rain caught and catching, how far its drops have run
// down and with the air; the wipers: spindle and the blade's two ends, its angles at rest and at the top, and where they are now
// broken glass (Damage.h): a bit for each pane gone; where cracks spread over the windscreen from, and how badly; how many
uniform float uWoodRim;  // a steering wheel's rim is of varnished wood; 2: the single-seater's wheel
uniform float uGlove;  // drawing a single-seater driver's hands: pale suede gloves (1 the left, 2 the right)
uniform float uNet;  // a racing car's window net, behind the driver's window
uniform int uGone, uCrackN; uniform vec4 uCrack[2];
uniform float uDrops; uniform vec4 uPaneO; uniform vec3 uPaneUp; uniform mat3 uBodyR;
uniform vec3 uCaught, uCatch, uRanDown, uRanAir; uniform vec4 uWipA[2], uWipB; uniform vec3 uWipT;
float gLow = 0.0;  // on a stage's loose road, how low it lies here for water to stand: the wheels' tracks and its edges
float gMud = 0.0;  // how muddy a stage's ground is here
float gBog = 0.0;  // standing in water without rain: 1 mud, 2 a ford
float gPaved = 0.0, gSnow = 0.0;  // how much of it is a tarmac road's, or snow
float turf = 0.0;  // the share of it that is living grass
uniform vec4 uNearAt;  // the near scenery map's fade: its middle now, where it begins and ends (Renderer::nearAt_)
uniform float uKeepShade;  // 1: alpha tells how far the cars' shadow darkens the ground (the motion blur's)
// the car's key floodlights (Render.h key_), strongest first: position, aim
// and intensity scale (w), and each one's weight (fading in as it rises above
// the fifth strongest); the first two cast the car's shadow (uShadow's
// two layers), each by its own strength uKeyS. uKeyShadow: the car's maps are
// the floodlights' (else the first is the sun's).
// the lamps a wet road reflects: the sixteen nearest the eye (xyz), each
// fading out (w) before it leaves the set, so no streak appears at once
uniform vec4 uReflPts[16]; uniform vec4 uCarLamps[10];
// the nearest cars, for a wet road to mirror: the ground's place under the middle and half the length; which way it faces (xy), half
// the width, the height; its colour at the tail, the flank and the nose, and 1 if there
uniform vec4 uBodyAt[5], uBodyTo[5], uBodyCol[15];
uniform vec4 uKeyPos[4], uKeyAim[4], uKeyW; uniform vec3 uCarPos; uniform vec2 uKeyS; uniform int uKeyN; uniform float uKeyShadow, uFarCars; uniform vec4 uFarBox;  // (uFarCars: by day the second layer holds the other cars, 1 / the span of its depth)
// the water on the road (TrackWater.h): depth (mm) per cell, across x along;
// uWaterDim = (bands, cells along, 1 / texture depth, on)
uniform vec3 uBelow[4]; uniform vec4 uBelowOn;  // a car's: the ground's light on its four sides (GroundLight.h) less the mean the sky holds; its way ahead xy, 1 if set
uniform sampler2D uStand; uniform vec4 uStandBox;  // what stands round the track (Standing.h)
uniform vec4 uSpanA[3], uSpanB[3];  // what spans the road near by: middle xy, its underside and top; the way through it xy, half its length (0: none), its tone; and 1 more for a gantry's truss with a board on top, 2 for a checkpoint's with one before it
uniform sampler2D uWater; uniform vec4 uWaterDim; uniform float uWaterHalf, uRoadHalf, uOuter, uLapLen; uniform vec2 uApron;
// where the tarmac ends on this side (a speedway's goes on beyond the road's edge: to its wall, and over its apron)
float pavedHalf(float lat) { return uRoadHalf + (lat * uOuter > 0.0 ? uApron.x : uApron.y); }
uniform vec4 uPit, uPitS;  // the pit lane (Track::PitLane): side, inner, outer, paved; its start, length, and from its start the garages' middle and the limit's end
// the rubber on the road and the crumbs and dust off it (TrackRubber.h), cells as uWater's; uRubberDim =
// (bands, cells along, raced on, any)
uniform sampler2D uRubber; uniform vec4 uRubberDim;
uniform vec4 uOilA[8], uOilB[8]; uniform int uOilN;  // oil patches (Oil.h): centre xy, along xy; length, width, dusted  // how wet the ground is (0..1), raining (0/1), seconds
uniform vec2 uSceneBias;  // the scenery maps' depth bias (near, far), in their depth units
uniform samplerCube uEnv; uniform vec3 uSH[9];
// the scene round the player's car (Renderer::renderReflections), and the
// switch that has this shader write linear light into it
uniform samplerCube uRefl; uniform vec4 uReflAt; uniform vec3 uReflUp; uniform float uReflSize;  // (the cube's middle and its height over the road, the road's own up)
 uniform float uLinearOut;
out vec4 frag;
uniform vec3 sunDir, uSunCol; uniform float uExposure;
in float vSunHere;  // the clouds' shade
#define uSunCol (uSunCol * vSunHere)
const vec3 horizon = vec3(0.72, 0.80, 0.88);
)" ES_TENT R"(
// one map, filtered (tent); -1 outside it
float pcf(sampler2DShadow m, vec4 l, float bias) {
  vec3 p = l.xyz / l.w * 0.5 + 0.5;
  if (p.x < 0.01 || p.x > 0.99 || p.y < 0.01 || p.y > 0.99 || p.z > 1.0) return -1.0;
  float size = float(textureSize(m, 0).x), bu, bv, s = 0.0;
  vec3 tu, tv, wu, wv;
  tent(p.x * size, bu, tu, wu);
  tent(p.y * size, bv, tv, wv);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) s += wu[i] * wv[j] * texture(m, vec3(vec2(bu + tu[i], bv + tv[j]) / size, p.z - bias));
  return s;
}
float pcf(sampler2DArrayShadow m, float layer, vec4 l, float bias) {
  vec3 p = l.xyz / l.w * 0.5 + 0.5;
  if (p.x < 0.01 || p.x > 0.99 || p.y < 0.01 || p.y > 0.99 || p.z > 1.0) return -1.0;
  float size = float(textureSize(m, 0).x), bu, bv, s = 0.0;
  vec3 tu, tv, wu, wv;
  tent(p.x * size, bu, tu, wu);
  tent(p.y * size, bv, tv, wv);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) s += wu[i] * wv[j] * texture(m, vec4(vec2(bu + tu[i], bv + tv[j]) / size, layer, p.z - bias));
  return s;
}
// the sun's shadow: the car's own map (14 m round it), and the scenery's
// (160 m round the camera, else the whole circuit's)
// (the map is 40 m deep: 1.6 cm. At 6 cm the wipers cast nothing on the dash, nor a mirror's edge on its door)
const float kCarBias = 0.0004;
float carShadowMap() {
  float car = pcf(uShadow, 0.0, vLight, kCarBias);
  return car < 0.0 ? 1.0 : car;
}
// key light i's shadow from the car (1 lit)
float keyShadow(int i) {
  if (i > 1 || uKeyShadow < 0.5) return 1.0;
  float m = i == 0 ? carShadowMap() : pcf(uShadow, 1.0, vLight2, kCarBias);
  return mix(1.0, m < 0.0 ? 1.0 : m, uKeyS[i]);
}
float gSelf = 1.0;    // the sun's share past what a surface's own shader has standing on it (a tyre wall's stacks)
float gNoCar = 1.0;  // set by shadow(): the sun's share were the cars' shadow not there
float shadow() {
  if (uSunCol.x + uSunCol.y + uSunCol.z <= 0.0) return 1.0;  // (night: no sun to shade; everything it scales is the sun's)
  float car = uKeyShadow > 0.5 ? 1.0 : pcf(uShadow, 0.0, vLight, kCarBias);
  // (that map begins 20 m sunward of the car: with a low sun, ground out there read as lit and hid the other cars' shadows, half a one
  // where its edge crossed a car. 8 m more for what stands before the edge and is not in it)
  if (vLight.z < -0.6 * vLight.w) car = -1.0;
  // (only where a car stands between: uFarBox, their extent as the sun sees them)
  if (car < 0.0 && uFarCars > 0.0 && all(greaterThan(vLight2.xy, uFarBox.xy)) && all(lessThan(vLight2.xy, uFarBox.zw))) car = pcf(uShadow, 1.0, vLight2, 0.10 * uFarCars);
  // (from the near map to the far one by degrees, at a distance that goes with the camera: Renderer::nearAt_)
  vec2 off = abs(vLightNear.xy - uNearAt.xy);
  float past = smoothstep(uNearAt.z, uNearAt.w, max(off.x, off.y)), sc = past < 1.0 ? pcf(uShadowNear, vec4(vLightNear.xyz, 1.0), uSceneBias.x) : -1.0;
  if (sc < 0.0) past = 1.0;
  if (past > 0.0) {
    float wide = pcf(uShadowFar, vec4(vLightFar.xyz, 1.0), uSceneBias.y);
    sc = sc < 0.0 ? wide : mix(sc, wide < 0.0 ? 1.0 : wide, past);
  }
  gNoCar = sc < 0.0 ? 1.0 : sc;
  gNoCar *= gSelf;
  return min(car < 0.0 ? 1.0 : car, gNoCar);
}
// integer hash value noise (world coordinates reach a few km: no sin() hashes)
float hash(ivec2 p) {
  uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float(h ^ (h >> 16)) / 4294967295.0;
}
float vnoise(vec2 x) {
  vec2 f = fract(x), u = f * f * (3.0 - 2.0 * f);
  ivec2 i = ivec2(floor(x));
  return mix(mix(hash(i), hash(i + ivec2(1, 0)), u.x), mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), u.x), u.y);
}
// four octaves of it, baked over 64 x 64 units (bakeNoise): computed here it was a third of the ground's cost
uniform sampler2D uNoise;
uniform vec3 uTufts;  // where grass is drawn growing: round this place (m), and how far from it
float fbm(vec2 x) { return texture(uNoise, x / 64.0).r; }
// soil and dust on the body at o (its normal f, both in the model's frame), each 0..1
vec2 bodyDirt(vec3 o, vec3 f) {
  vec3 af = abs(f);
  vec2 p = af.y >= af.x && af.y >= af.z ? o.xz : af.z >= af.x ? o.xy : o.yz;
  float high = o.z - uTide.z;  // (over the road, as on a low car)
  float left = smoothstep(-0.2, 0.2, o.y);
  vec2 by = vec2(mix(uSoil.y, uSoil.x, left), mix(uSoil.w, uSoil.z, left));  // from the front wheel, the rear
  vec2 d = uGrime.xy - o.x;  // how far behind each
  vec2 fan = smoothstep(-0.55, -0.2, d) * (1.0 - smoothstep(0.7, 2.2, d)) * (1.0 - smoothstep(vec2(0.15), 0.6 + 0.45 * smoothstep(-0.3, 0.6, d), vec2(high)));
  float tail = smoothstep(0.4, 0.8, -f.x);
  float s = max(max(by.x * fan.x, by.y * fan.y), tail * 0.5 * (uSoil.z + uSoil.w) * (1.0 - smoothstep(0.35, 1.15, high)));
  vec2 pr = mat2(0.8, 0.6, -0.6, 0.8) * p;  // (turned, so its cells do not line up with the panels)
  float n = clamp(0.5 + 1.7 * (0.6 * fbm(pr * 7.0) + 0.4 * fbm(pr * 29.0 + 11.0) - 0.5), 0.0, 1.0);  // spatter
  s = smoothstep(-0.16, 0.20, 1.5 * s - n) * (0.45 + 0.6 * s);
  if (uTide.y > 0.0) s = max(s, uTide.y * (0.80 + 0.2 * n) * (1.0 - smoothstep(-0.02, 0.05, o.z - uTide.x + 0.16 * (n - 0.5) + 0.10 * (fbm(p * 1.7) - 0.5))) * smoothstep(0.10, 0.45, uTide.y + 0.35 * (n - 0.5)));
  float u = uGrime.z * clamp(0.14 + 0.62 * (1.0 - smoothstep(0.2, 1.0, high)) + 0.45 * tail + 0.12 * max(f.z, 0.0), 0.0, 1.0) * (0.45 + 1.0 * fbm(p * 2.5));
  float run = smoothstep(0.25, 0.7, vnoise(vec2((af.x > af.y ? o.y : o.x) * 24.0, o.z * 2.0)));
  return clamp(vec2(s, u) * mix(1.0, run, 0.8 * uGrime.w), 0.0, 0.92);
}
// world-space gradient of a scalar on the surface, from screen derivatives
vec3 surfaceGrad(float f, vec3 n) {
  vec3 px = dFdx(vWorld), py = dFdy(vWorld);
  float d = dot(n, cross(px, py));
  if (abs(d) < 1e-12) return vec3(0.0);
  return (dFdx(f) * cross(py, n) + dFdy(f) * cross(n, px)) / d;
}
// A surface layer sampled at x (in tiles) with no visible period: stochastic
// tiling (Quilez, "Texture Repetition", 2017, technique 3). Value noise ~3
// tiles across picks one of eight offsets of the tile, and neighbouring offsets
// cross-fade where they meet, weighted by the texture's own contrast so the seam
// follows its detail. Alpha is the layer's height.
void noTileAt(vec2 x, out vec2 oa, out vec2 ob, out float t0) {
  float l = vnoise(x * 0.35 + 7.1) * 8.0;
  float ia = floor(l);
  oa = sin(vec2(3.0, 7.0) * ia); ob = sin(vec2(3.0, 7.0) * (ia + 1.0));
  t0 = fract(l);
}
vec4 noTile(float L, vec2 x) {
  vec2 oa, ob; float f;
  noTileAt(x, oa, ob, f);
  vec2 dx = dFdx(x), dy = dFdy(x);
  vec4 a = textureGrad(uTex, vec3(x + oa, L), dx, dy), b = textureGrad(uTex, vec3(x + ob, L), dx, dy);
  return mix(a, b, smoothstep(0.2, 0.8, f - 0.1 * dot(a.rgb - b.rgb, vec3(1.0))));
}
// the same, with dh: the height's slope per tile, over one texel of the mip
// read (so the bumps fade with distance as the mips smooth the height)
vec4 noTile(float L, vec2 x, out vec2 dh) {
  vec2 oa, ob; float f;
  noTileAt(x, oa, ob, f);
  vec2 dx = dFdx(x), dy = dFdy(x);
  vec4 a = textureGrad(uTex, vec3(x + oa, L), dx, dy), b = textureGrad(uTex, vec3(x + ob, L), dx, dy);
  float t = smoothstep(0.2, 0.8, f - 0.1 * dot(a.rgb - b.rgb, vec3(1.0)));
  float e = max(1.0 / 512.0, max(length(dx), length(dy)));
  vec2 ex = vec2(e, 0.0), ey = vec2(0.0, e);
  float hx = mix(textureGrad(uTex, vec3(x + oa + ex, L), dx, dy).a, textureGrad(uTex, vec3(x + ob + ex, L), dx, dy).a, t);
  float hy = mix(textureGrad(uTex, vec3(x + oa + ey, L), dx, dy).a, textureGrad(uTex, vec3(x + ob + ey, L), dx, dy).a, t);
  vec4 c = mix(a, b, t);
  dh = vec2(hx - c.a, hy - c.a) / e;
  return c;
}
// the normal tilted by a height's world-space slope g (metres per metre)
vec3 tiltN(vec3 n, vec3 g) {
  return normalize(n - (g - n * dot(n, g)));
}
// A detail texture across the part's three axes (triplanar, in its own frame, so
// it moves with it), tile t metres; the normal map's tilts are added along each
// plane's axes and blended by the normal (Golus, "Normal Mapping for a Triplanar
// Shader", 2017).
void triplanar(float L, float t, vec3 on, out vec4 det, out vec3 onD) {
  vec3 w = pow(abs(on), vec3(4.0)); w /= w.x + w.y + w.z;
  vec4 a = texture(uCarTex, vec3(vObj.yz / t, L));
  vec4 b = texture(uCarTex, vec3(vObj.xz / t, L));
  vec4 c = texture(uCarTex, vec3(vObj.xy / t, L));
  det = a * w.x + b * w.y + c * w.z;
  vec2 na = a.ba * 2.0 - 1.0, nb = b.ba * 2.0 - 1.0, nc = c.ba * 2.0 - 1.0;
  onD = normalize(on + w.x * vec3(0.0, na.x, na.y) + w.y * vec3(nb.x, 0.0, nb.y) + w.z * vec3(nc.x, nc.y, 0.0));
}
// A detail texture round the wheel's axle (y): u from the angle (`turns` tiles a
// turn), v from (radius or y); T and B the directions of increasing u and v. The
// angle's derivatives are taken from whichever of two branch cuts is smooth
// here, so the seam does not drop to the smallest mip.
void polar(float L, float turns, float v, vec3 B, vec3 on, out vec4 det, out vec3 onD) {
  float a = atan(vObj.z, vObj.x), a2 = atan(-vObj.z, -vObj.x);
  float s = turns / 6.2831853;
  float dax = dFdx(a), day = dFdy(a);
  if (abs(dax) > 3.0 || abs(day) > 3.0) { dax = dFdx(a2); day = dFdy(a2); }
  vec2 uv = vec2(a * s, v);
  det = textureGrad(uCarTex, vec3(uv, L), vec2(dax * s, dFdx(v)), vec2(day * s, dFdy(v)));
  float r = max(length(vObj.xz), 1e-4);
  vec3 T = vec3(-vObj.z / r, 0.0, vObj.x / r);
  vec2 tn = det.ba * 2.0 - 1.0;
  onD = normalize(on + T * tn.x + B * tn.y);
}
// The maker's name painted on a racing tyre: the sidewall map's own letters, 1.8 times as large, twice round; v: how far in from the middle of
// where it stands, in sidewalls of the map's 90 mm
float paintedName(float v) {
  float a = atan(vObj.z, vObj.x) / 3.14159265, a2 = atan(-vObj.z, -vObj.x) / 3.14159265;
  float dax = dFdx(a), day = dFdy(a);
  if (abs(dax) > 0.9 || abs(day) > 0.9) { dax = dFdx(a2); day = dFdy(a2); }
  vec2 uv = vec2(0.25 + (fract(a) - 0.5) / 1.8, 0.55 + v / 1.8);
  return smoothstep(0.53, 0.63, textureGrad(uCarTex, vec3(uv, 6.0), vec2(dax, dFdx(v)) / 1.8, vec2(day, dFdy(v)) / 1.8).r);
}
// World detail map (uWorldTex) sampled with stochastic tiling: returns
// (albedo multiplier, roughness multiplier), outputs tangent-space normal xy.
vec2 noTileWorld(float L, vec2 x, out vec2 tn) {
  vec2 oa, ob; float f;
  noTileAt(x, oa, ob, f);
  vec2 dx = dFdx(x), dy = dFdy(x);
  vec4 a = textureGrad(uWorldTex, vec3(x + oa, L), dx, dy);
  vec4 b = textureGrad(uWorldTex, vec3(x + ob, L), dx, dy);
  float t = smoothstep(0.2, 0.8, f - 0.1 * dot(a.rgb - b.rgb, vec3(1.0)));
  vec4 c = mix(a, b, t);
  tn = c.ba * 2.0 - 1.0;
  return vec2(2.0 * c.r, 2.0 * c.g);
}
// World-space triplanar detail projection (uWorldTex) for buildings and bark.
void worldTriplanar(float L, float t, vec3 wp, vec3 wn, out vec2 ar, out vec3 nOut) {
  vec3 w = pow(abs(wn), vec3(4.0)); w /= max(w.x + w.y + w.z, 1e-5);
  vec4 a = texture(uWorldTex, vec3(wp.yz / t, L));
  vec4 b = texture(uWorldTex, vec3(wp.xz / t, L));
  vec4 c = texture(uWorldTex, vec3(wp.xy / t, L));
  vec4 det = a * w.x + b * w.y + c * w.z;
  ar = 2.0 * det.rg;
  vec2 na = a.ba * 2.0 - 1.0, nb = b.ba * 2.0 - 1.0, nc = c.ba * 2.0 - 1.0;
  nOut = normalize(wn + w.x * vec3(0.0, na.x, na.y) + w.y * vec3(nb.x, 0.0, nb.y) + w.z * vec3(nc.x, nc.y, 0.0));
}
// A ground scan (colour + height, occlusion/roughness/normal) laid with no visible repeat: hexagonal
// patches, each the scan at an offset and turned to an angle of its own, blended where they
// meet by weight and by height, so stones stay whole (Mikkelsen, "Practical Real-Time
// Hex-Tiling", JCGT 2022). Shifted copies alone, all one way up, still lined up in bands.
// Concrete (4) keeps its way up. `ao` is the map's own, for the light, not the colour.
// what is left of thick road paint: cracked across and along every hand or three, chipped out where cracks meet, close to (sizes: priors, after
// the pictures 08 and 12, whose lines are broken up like dried mud)
float chipped(vec2 w, float px) {
  if (px > 0.060) return 1.0;
  float seen = 1.0 - smoothstep(0.015, 0.060, px);
  float a = abs(fbm(w * 2.6 + 3.0) - 0.5 + 0.35 * (fbm(w * 11.0 + 17.0) - 0.5)), gone = smoothstep(0.57, 0.62, fbm(w * 4.3 + 51.0) + 0.25 * (fbm(w * 19.0) - 0.5));
  return 1.0 - seen * max(0.75 * (1.0 - smoothstep(0.004, 0.012 + 0.8 * px, a)), 0.85 * gone);
}
// a scan's light and dark spread wider about its mean, its colours as they were
vec3 deeper(vec3 alb, float L, float by) {
  const vec3 y = vec3(0.2126, 0.7152, 0.0722);
  float mean = dot(textureLod(uWorldAlb, vec3(0.5, 0.5, L), 20.0).rgb, y), here = max(dot(alb, y), 1e-4);
  return alb * clamp((mean + (here - mean) * (1.0 + by)) / here, 0.15, 2.5);
}
float lowSun() { return smoothstep(0.75, 0.30, sunDir.z) * (1.0 - max(uWet, uRain)) * step(0.02, sunDir.z); }
// what is nearly grey (stones): the same with no test and no division, which cost registers (below)
vec3 deeperGrey(vec3 alb, float L, float by) { return max(mix(textureLod(uWorldAlb, vec3(0.5, 0.5, L), 20.0).rgb, alb, 1.0 + by), 0.15 * alb); }
void noTilePbr(float L, vec2 x, out vec3 alb, out vec2 tn, out float rough, out float ao) {
  vec2 dx = dFdx(x), dy = dFdy(x);
  vec2 g = mat2(1.0, 0.0, -0.57735027, 1.15470054) * x * 1.35;  // (patches ~0.8 of a tile)
  vec2 cell = floor(g), fr = g - cell;
  vec3 t = vec3(fr, 1.0 - fr.x - fr.y);
  float s = step(0.0, -t.z), s2 = 2.0 * s - 1.0;
  vec3 W = vec3(-t.z * s2, s - t.y * s2, s - t.x * s2);
  ivec2 c0 = ivec2(cell);
  ivec2 v[3] = ivec2[3](c0 + ivec2(int(s)), c0 + ivec2(int(s), 1 - int(s)), c0 + ivec2(1 - int(s), int(s)));
  vec4 cA = vec4(0.0), cN = vec4(0.0);
  tn = vec2(0.0);
  float sum = 0.0;
  W = W * W * W; W *= W;
  W /= W.x + W.y + W.z;
  // where a pixel covers more than a fiftieth of the scan its stones have blurred together, and
  // so have the seams: the nearest patch alone will do
  float least = max(dot(dx, dx), dot(dy, dy)) > 0.0004 ? max(W.x, max(W.y, W.z)) : 0.05;
  for (int i = 0; i < 3; ++i) {
    if (W[i] < least) continue;
    float h = hash(v[i]), h2 = hash(v[i] + ivec2(37, 101));
    float an = L == 4.0 ? 0.0 : 6.2831853 * h;
    float c = cos(an), sn = sin(an);
    mat2 R = mat2(c, sn, -sn, c);
    vec3 at = vec3(R * x + vec2(h * 17.3, h2 * 11.9), L);
    vec2 rx = R * dx, ry = R * dy;
    vec4 a = textureGrad(uWorldAlb, at, rx, ry), n = textureGrad(uWorldNrm, at, rx, ry);
    float k = W[i] * (0.08 + a.a * a.a);
    cA += k * a;
    cN += k * n;
    tn += k * ((n.ba * 2.0 - 1.0) * R);  // (turned back: v * R is the transpose)
    sum += k;
  }
  cA /= sum; cN /= sum; tn /= sum;
  alb = cA.rgb;
  // (the tarmac scan is speckled a little harder than tarmac in photographs of circuits: brought a fifth of the way to its mean, a prior)
  if (L == 0.0) alb = mix(vec3(0.117, 0.115, 0.112), alb, 0.8);
  ao = cN.r;
  rough = clamp(2.0 * cN.g, 0.35, 1.0);
  float soaked = L == 3.0 ? 1.4 * uWet : L == 2.0 ? 0.3 * uWet : 0.0;
  // (soaked, a wood's litter and a turf's thatch turn black in their hollows while what lies on top still shines: a picture of a stage in the
  // rain had 0.88 of its mean there, ours 0.31. Priors)
  if (soaked > 0.0) alb = deeper(alb, L, soaked);
  // (on a circuit only the road and the traps ask for it, below: at each of the fourteen look-ups it took the driver's dry-weather copy of this
  // program from 84 registers to 128, from three waves at once to two, and 2 ms of a frame on a Vega 7: AMD_DEBUG=stats,ps says)
  if (uTrackKind == 2 && (L < 1.5 || L == 5.0)) {
    // with the sun low every stone stands in its neighbour's shadow, and the texture of tarmac and gravel deepens; the scan holds only the
    // stones' colours and its relief blurs out in a few metres. So the colours' own spread is widened, up to twice as wide (generated pictures at
    // 7:00 had 0.32 of its mean on a road at 2 mm a pixel and 0.37 on gravel, ours 0.15 and 0.16; at midday they agree), and loose gravel,
    // which has more shade in it, darkens by up to a quarter, a trap's by two fifths (priors)
    float low = lowSun();
    alb = deeperGrey(alb, L, 1.1 * low) * (1.0 - (L > 1.5 ? 0.40 : L > 0.5 ? 0.25 : 0.0) * low);
  }
}
// the sky's radiance in a direction (as the sky pass draws it), with the
// track's dark ground below the horizon; rough reflections blur toward the mean
vec3 skyRadiance(vec3 d, float rough) {
  // the sky cube map (linear), blurred down its mips for rough surfaces; the
  // sun's disc is left to the specular lobe
  return min(textureLod(uEnv, d, rough * 7.0).rgb, vec3(4.0));
}
// what a shiny surface near the player's car mirrors: the scene round the car
// (trees, barriers, the road), fading to the sky alone 6-12 m from the cube's
// centre, past which its parallax would show
vec3 nearRadiance(vec3 d, float rough) {
  vec3 s = skyRadiance(d, rough);
  // (another car mirrors what stands round the player's: nearer the truth than an empty sky. The distances are priors)
  float w = 1.0 - (CAR ? smoothstep(25.0, 60.0, distance(vWorld, uReflAt.xyz)) : smoothstep(6.0, 12.0, distance(vWorld, uReflAt.xyz)));
  if (w <= 0.0) return s;
  if (CAR) {
    // the road is right beside the car, not far off: the ray is followed down to it, and that place looked up from the cube's middle
    float down = -dot(d, uReflUp), high = dot(vWorld - uReflAt.xyz, uReflUp) + uReflAt.w;
    if (down > 1e-3 && high > 0.0 && distance(vWorld, uReflAt.xyz) < 5.0) d = normalize(vWorld + d * min(high / down, 60.0) - uReflAt.xyz);
  }
  // the mip whose pixels are as wide as the GGX lobe (roughness squared, some two radians of it at 1)
  float lod = max(log2(rough * rough * 1.27 * uReflSize), 0.0);
  return mix(s, min(textureLod(uRefl, d, lod).rgb, vec3(4.0)), w);
}
// light from the whole sky on a matte surface facing n (EnvLight.h)
vec3 skyAmbient(vec3 n) {
  vec3 e = uSH[0] * 0.282095
         + uSH[1] * 0.488603 * n.y + uSH[2] * 0.488603 * n.z + uSH[3] * 0.488603 * n.x
         + uSH[4] * 1.092548 * n.x * n.y + uSH[5] * 1.092548 * n.y * n.z
         + uSH[6] * 0.315392 * (3.0 * n.z * n.z - 1.0)
         + uSH[7] * 1.092548 * n.x * n.z + uSH[8] * 0.546274 * (n.x * n.x - n.y * n.y);
  return max(e, vec3(0.0));
}
// what a wet surface mirrors of what stands round it: the ray followed over the map of tops, in steps that grow; a rough
// surface spreads the ray, so what it only nearly meets counts in part
#ifdef KEEP
vec3 standing(vec3 p, vec3 d, float rough, vec3 beyond, float lamps) { return beyond; }  // (the ground's own: named here, it would be the other program's seventeenth texture)
#else
vec3 standing(vec3 p, vec3 d, float rough, vec3 beyond, float lamps) {
  float flat_ = max(length(d.xy), 1e-3), slope = d.z / flat_, t = 3.0, seen = 0.0;
  vec2 dir = d.xy / flat_;
  vec3 col = vec3(0.0);
  float cell = 1.0 / (uStandBox.z * 1024.0);
  for (int i = 0; i < 16 && seen < 0.95; ++i) {
    if (slope * t > 60.0) break;  // (over the tallest building)
    // (as coarse a map as the step is long)
    vec4 m = textureLod(uStand, (p.xy + dir * t - uStandBox.xy) * uStandBox.z, max(log2(0.36 * t / cell) - 0.3, 0.0));
    float over = m.a - (p.z + slope * t);
    if (over <= -0.5 * (0.6 + 0.30 * rough * t) || m.a < p.z + 1.0) { t *= 1.36; continue; }  // (nothing here reaches the ray: most steps)
    // (a wood is no wall: its crowns end raggedly, light and dark between its trunks as the eye passes along it. Priors)
    vec2 hit = p.xy + dir * t;
    float leafy = step(m.r * 1.05, m.g), rag = vnoise(hit * 0.9 + p.z + slope * t);
    over -= leafy * 3.0 * rag * smoothstep(8.0, 2.0, abs(over));
    m.rgb *= mix(1.0, 0.35 + 1.5 * rag * rag + 0.5 * smoothstep(0.0, 14.0, slope * t), leafy);
    float k = clamp(over / (0.6 + 0.30 * rough * t) + 0.5, 0.0, 1.0) * step(p.z + 1.0, m.a);  // (not the ground itself)
    col += (1.0 - seen) * k * m.rgb;
    seen += (1.0 - seen) * k;
    t *= 1.36;
  }
  // what spans the road: a beam of so much height, the light under it showing beneath; a truss is part open (scenery.sculta's sizes), on legs
  float beam = 0.0;
  vec3 beams = vec3(0.0);
  for (int i = 0; i < 3 && uSpanB[i].z > 0.0; ++i) {
    vec2 c = uSpanA[i].xy - p.xy;
    float through = dot(dir, uSpanB[i].xy), ts = dot(c, uSpanB[i].xy) / (abs(through) < 0.05 ? 0.05 : through);
    if (ts < 1.0 || ts > 250.0) continue;
    vec2 off = dir * ts - c;
    float z = p.z + slope * ts, soft = 0.15 + 0.30 * rough * ts, l = abs(dot(off, vec2(-uSpanB[i].y, uSpanB[i].x)));
    float kind = floor(uSpanB[i].w), h = z - uSpanA[i].z, high = uSpanA[i].w - uSpanA[i].z, L = uSpanB[i].z;
    vec3 board = kind < 0.5 ? vec3(0.0, high, L) : kind < 1.5 ? vec3(1.4, high, 0.734 * L) : vec3(0.1, 1.5, 0.405 * L);
    float solid = clamp((h - board.x) / soft + 0.5, 0.0, 1.0) * clamp((board.y - h) / soft + 0.5, 0.0, 1.0) * clamp((board.z - l) / soft + 0.5, 0.0, 1.0);
    float steel = 0.0;
    if (kind > 0.5) {
      float truss = 0.6 * clamp(h / soft + 0.5, 0.0, 1.0) * clamp(((kind < 1.5 ? 1.28 : high) - h) / soft + 0.5, 0.0, 1.0) * clamp((L - l) / soft + 0.5, 0.0, 1.0);
      float legs = 0.6 * min(1.1 / soft, 1.0) * clamp((0.55 - abs(l - L + 0.5)) / soft + 0.5, 0.0, 1.0) * clamp(0.5 - h / soft, 0.0, 1.0);
      steel = max(truss, legs) * (1.0 - solid);
    }
    float k = solid + steel;
    if (k > beam) { beam = k; beams = (solid * (kind > 1.5 ? vec3(0.42, 0.29, 0.06) : vec3(fract(uSpanB[i].w))) + vec3(0.42 * steel)) / k; }  // (a sector's board is yellow, between checks)
  }
  // their sides' light: skyAmbient(side) and the sun's, side = normalize(vec3(-dir, 0.35)), with what never changes gathered up.
  // Called as it stands it needed more registers than the whole shader has room for, and the ground took 2.8 ms a frame longer
  const float kI = 0.9438584, kZ = 0.3303504;
  vec3 sky = max(uSH[0] * 0.282095 + uSH[2] * (0.488603 * kZ) + uSH[6] * (0.315392 * (3.0 * kZ * kZ - 1.0))
                 - dir.y * (kI * (uSH[1] * 0.488603 + uSH[5] * (1.092548 * kZ))) - dir.x * (kI * (uSH[3] * 0.488603 + uSH[7] * (1.092548 * kZ)))
                 + dir.x * dir.y * (kI * kI * 1.092548) * uSH[4] + (dir.x * dir.x - dir.y * dir.y) * (kI * kI * 0.546274) * uSH[8], vec3(0.0));
  vec3 lit = 0.62 * sky + 0.35 * max(kZ * sunDir.z - kI * dot(dir, sunDir.xy), 0.0) * uSunCol
           + vec3(0.35 * lamps);  // (the floodlights', as floodLight has them on a wall)
  return mix(beyond * (1.0 - seen) + col * lit, beams * lit, beam);
}
#endif
// the cars in it, each as two boxes, the body and the cabin with its dark glass; from below, its black underside. A rough
// surface blurs the edges by how far off they are
vec3 carsMirrored(vec3 p, vec3 d, float rough, vec3 beyond, float lamps) {
  float flat_ = max(length(d.xy), 1e-3), slope = max(d.z, 1e-4) / flat_, first = 1e9, glass = 0.0, seen = 0.0;
  vec2 dir = d.xy / flat_;
  vec3 tone = vec3(0.0);
  for (int i = 0; i < 5; ++i) {
    if (uBodyCol[3 * i].w < 0.5) break;
    // does the ray pass within its half diagonal, and before it has climbed over it
    vec2 c = uBodyAt[i].xy - p.xy;
    float L = uBodyAt[i].w, W = uBodyTo[i].z, H = uBodyTo[i].w, along = dot(c, dir), R = L + 0.4 * W;
    if (along < -R || abs(c.x * dir.y - c.y * dir.x) > R || slope * (along - R) > H) continue;
    vec2 f = uBodyTo[i].xy, l = vec2(-f.y, f.x);
    vec3 o = vec3(-dot(c, f), -dot(c, l), p.z - uBodyAt[i].z), q = 1.0 / vec3(dot(dir, f) + 1e-4, dot(dir, l) + 1e-4, slope);
    for (int k = 0; k < 2; ++k) {
      vec3 a = ((k == 0 ? vec3(-L, -W, 0.13 * H) : vec3(-0.68 * L, -0.80 * W, 0.62 * H)) - o) * q;
      vec3 b = ((k == 0 ? vec3(L, W, 0.64 * H) : vec3(0.30 * L, 0.80 * W, H)) - o) * q;
      vec3 n0 = min(a, b), n1 = max(a, b);
      float side = max(n0.x, n0.y), tn = max(max(side, n0.z), 0.0), tf = min(min(n1.x, n1.y), n1.z);
      if (tf <= tn || tn >= first) continue;
      // the film's slopes spread the mirrored ray, so an edge is as wide as the way to it is long: some 0.9 of the roughness (a GGX lobe's
      // half width, alpha = roughness squared, doubled by the mirror and drawn out by the low angle: a prior). Puddles count as 0.12:
      // the drops' rings tilt them (a prior)
      float way = max(side, 0.0), blur = 0.02 + 0.9 * rough * way;
      float k1 = smoothstep(0.0, 1.0, (tf - tn) / (0.35 + 6.0 * rough * way));
      float along_ = clamp((o.x + way / q.x) / L * 1.6 + 1.0, 0.0, 2.0), wide = min(0.5, 1.6 * blur / L);
      vec3 its = k == 0 ? mix(mix(uBodyCol[3 * i].rgb, uBodyCol[3 * i + 1].rgb, smoothstep(0.5 - wide, 0.5 + wide, along_)), uBodyCol[3 * i + 2].rgb, smoothstep(1.5 - wide, 1.5 + wide, along_)) : vec3(0.02);
      if (k == 0) its = mix(vec3(0.01), its, smoothstep(-blur, blur, o.z + way * slope - 0.13 * H));  // (the dark under it)
      tone = mix(tone, its, k1);
      glass = mix(glass, n0.z < side && k == 1 ? 1.0 : 0.0, k1);
      seen = mix(seen, 1.0, k1);
      if (k1 > 0.5) first = tn;
    }
  }
  if (seen <= 0.0) return beyond;
  // lit by the sky's mean, the sun and the road's own floodlight: calling the sky's functions here, met or not, slowed the whole
  // shader by 1.9 ms a frame
  vec3 sky = 0.282 * uSH[0];
  return beyond * (1.0 - seen) + tone * (0.62 * sky + 0.35 * max(-dot(dir, sunDir.xy), 0.0) * uSunCol + vec3(0.35 * lamps)) + 0.12 * glass * sky;
}
bool gone(float pane) { int p = int(pane + 0.5); return p > 0 && ((uGone >> (p - 1)) & 1) == 1; }
float wetness() { return uDrops > 1.0 ? uDrops - 1.0 : uDrops; }  // (over 1: seen from inside)
float dropHash(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
// seconds since a wiper last went over this point of the windscreen (1e6: none does)
float sinceWiped(vec2 p) {
  float s = 1e6;
  for (int i = 0; i < 2; ++i) {
    vec2 d = p - uWipA[i].xy, ab = i == 0 ? uWipB.xy : uWipB.zw;
    float r = length(d), a = (atan(d.y, -d.x) - ab.x) / max(ab.y - ab.x, 1e-3);
    if (r < uWipA[i].z || r > uWipA[i].w || a < 0.0 || a > 1.0) continue;
    float at = acos(1.0 - 2.0 * a), now = uWipT.x, w = max(uWipT.y, 5.0), t;
    if (now >= 6.2831853 - at) t = now - 6.2831853 + at;
    else if (now >= at) t = now - at;
    else t = now + at + uWipT.z * w;  // (last on the way down, before any rest)
    s = min(s, t / w);
  }
  return s;
}
// drops of one size lying where they landed: one to a cell, a new one as often as the rain brings it. tilt: the water's slope
// (the sine of its angle), cover: whether there is water here; px: a pixel's width on the glass
void lying(vec2 p, float px, float cell, float often, float size, float seed, float caught, float since, inout vec2 tilt, inout float cover) {
  vec2 c = floor(p / cell);
  float h = dropHash(c + seed), every = 1.0 / (often * cell * cell), n = floor(caught / every - h);
  if (n < 0.0) return;                                 // none yet
  if (caught - (n + h) * every > since) return;        // wiped away
  vec2 k = c + seed * 1.7 + n * vec2(0.371, 0.713);
  float r = 0.5 * size * mix(0.7, 1.35, dropHash(k)) * wetness();
  vec2 at = (vec2(dropHash(k + 3.1), dropHash(k + 8.3)) - 0.5) * max(cell - 2.4 * r, 0.0);
  vec2 d = p - (c + 0.5) * cell - at;
  d.x *= mix(0.85, 1.2, dropHash(k + 5.7));
  float l = length(d) / r, soft = (0.0003 + 0.7 * px) / r;
  float w = (1.0 - smoothstep(1.0 - soft, 1.0 + soft, l)) * min(1.0, r * r / (0.25 * px * px));
  tilt = mix(tilt, 0.766 * d / r / max(l, 1.0), w);    // (a cap that meets the glass at 50 degrees)
  cover = max(cover, w);
}
// rain standing in beads on polished paint, two sizes of them, 3 to 9 mm across, one to most cells: each a small dome that mirrors its own
// piece of sky, and gathers light at its foot. Too far off to be told apart they only blur what the paint mirrors. (Sizes, how many, how
// steep, and the blur: priors, after photographs of cars in the rain)
void beaded(vec3 o, vec3 f, float wet, inout vec3 n, inout vec3 albedo, inout float coatRough) {
  vec3 af = abs(f), tu = af.z > 0.6 || af.x > af.y ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), tv = af.z > 0.6 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
  vec2 p = vec2(dot(o, tu), dot(o, tv)), tilt = vec2(0.0);
  float px = max(length(dFdx(p)), length(dFdy(p))), seen = 1.0 - smoothstep(0.0025, 0.0065, px), cover = 0.0;
  if (seen > 0.0)
    for (int i = 0; i < 2; ++i) {
      float cell = i == 0 ? 0.0085 : 0.017;
      mat2 turn = i == 0 ? mat2(0.83, 0.56, -0.56, 0.83) : mat2(0.36, 0.93, -0.93, 0.36);  // (or they stand in rows along the panels)
      vec2 g = turn * p, c = floor(g / cell);
      c.x = floor(g.x / cell + 0.5 * mod(c.y, 2.0));
      float h = dropHash(c + float(i) * 57.0), rad = cell * mix(0.16, 0.30, dropHash(c + 11.0));
      vec2 d = g - (c + 0.5 - vec2(0.5 * mod(c.y, 2.0), 0.0)) * cell - (vec2(dropHash(c + 3.1), dropHash(c + 8.3)) - 0.5) * (cell - 2.0 * rad);
      float l = length(d) / rad, soft = 0.7 * px / rad, w = step(h, 0.72 * wet) * (1.0 - smoothstep(1.0 - soft, 1.0 + soft, l)) * min(1.0, rad * rad / (0.25 * px * px));
      tilt = mix(tilt, 0.85 * (d * turn) / rad / max(l, 1.0), w); cover = max(cover, w);
    }
  n = normalize(n + mat3(uModel) * (tu * tilt.x + tv * tilt.y) * seen);
  albedo *= mix(1.0, 0.80 - 0.75 * tilt.y, cover * seen);
  coatRough = mix(coatRough, 0.20, 0.55 * wet * (1.0 - seen));
}
// drops running (q.y the way they run), each leaving a thin track
void running(vec2 q, float px, float ran, float seed, float share, inout vec2 tilt, inout float cover) {
  if (share <= 0.0) return;
  const float lane = 0.034;
  float id = floor(q.x / lane), h = dropHash(vec2(id, seed)), a = q.y - ran * mix(0.5, 1.5, h), len = mix(0.22, 0.45, dropHash(vec2(id, seed + 4.0)));
  float ci = floor(a / len);
  if (dropHash(vec2(ci, id) + seed) > 0.5 * share) return;
  float x = q.x - (id + 0.5) * lane - 0.006 * sin(q.y * 23.0 + h * 40.0) - 0.003 * sin(q.y * 71.0 + h * 90.0);
  float y = a - (ci + 0.85) * len, r = 0.0025 * mix(0.8, 1.3, h) * wetness();
  vec2 d = vec2(x, y > 0.0 ? y : y * 0.55);
  float l = length(d) / r, soft = (0.0003 + 0.7 * px) / r, w = 1.0 - smoothstep(1.0 - soft, 1.0 + soft, l);
  float back = -y / (0.75 * len);
  if (y < 0.0 && back < 1.0) {
    float hw = 0.0011 * (1.0 - 0.6 * back) * (0.6 + 0.6 * vnoise(vec2(q.y * 160.0, id))) * wetness(), s2 = (0.0003 + 0.7 * px) / hw;
    float t = (1.0 - smoothstep(1.0 - s2, 1.0 + s2, abs(x) / hw)) * min(1.0, hw / (0.5 * px)) * smoothstep(1.0, 0.7, back);
    tilt = mix(tilt, vec2(0.5 * clamp(x / hw, -1.0, 1.0), 0.0), t * (1.0 - w));
    cover = max(cover, t);
  }
  tilt = mix(tilt, 0.766 * d / r / max(l, 1.0), w);
  cover = max(cover, w);
}
// distance haze takes the colour of the sky at the horizon behind the fragment
// filmic tone mapping (ACES, Narkowicz's fit) and the display's gamma: highlights
// roll off instead of clipping flat, as a camera's response does
vec3 toDisplay(vec3 c) {
  if (uLinearOut > 0.5) return c;
  c *= 0.9 * uExposure * ES_WB;
  c = ES_CONTRAST(c);
  c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
  return pow(c, vec3(1.0 / 2.2));
}
vec3 haze(vec3 c) {
  vec3 dv = vWorld - uEye;
  float f = 1.0 - exp(-length(dv) * uFog);
  if (f <= 0.0) return c;
  vec3 h = textureLod(uEnv, normalize(vec3(dv.xy, 0.0) + vec3(0.0, 0.0, 0.03 * length(dv.xy))), 4.0).rgb;
  return mix(c, h, f);
}
// a key floodlight's illuminance at p (lux, normal to the light), and the
// direction to it (Floodlights.cpp floodIlluminance)
float keyLux(int i, vec3 p, out vec3 l) {
  vec3 d = uKeyPos[i].xyz - p;
  float r2 = dot(d, d);
  l = d * inversesqrt(r2);
  float c = dot(-l, uKeyAim[i].xyz);
  if (c <= 0.0) return 0.0;
  // (the angle's square by its series in 1 - cos, within 1%: over 40 degrees, squared)
  float u = 1.0 - min(c, 1.0), th2 = u * (2.0 + u * (0.33333 + u * (0.08889 + u * 0.0445))) * 2.0518;
  return uKeyAim[i].w * exp(-th2) / r2;
}
// lamps' glow: set to read by day, so a night exposure would blow them white;
// past 6x the exposure no longer brightens them
float lampGain() { return min(uExposure, 6.0) / uExposure; }
// Frostbite specular occlusion (Lagarde & de Rousiers 2014)
float specOcc(float NdV, float occ, float r) {
  return clamp(pow(NdV + occ, exp2(-16.0 * r - 1.0)) - 1.0 + occ, 0.0, 1.0);
}
// a metallic/roughness material (glTF): GGX sun, sky reflection, sky ambient,
// single-Fresnel clearcoat and cavity occlusion
// in a car, daylight comes through the windows: how much of the sky (x) and of the ground outside (y) lights a surface facing n, the
// light passed on by the rest of the cabin with it (Renderer::buildModel). Baked at a part's corners (1 more, 0: not in a cabin); the
// steering wheel and the driver, who move, take it from six ways at the driver's chest (3)
uniform vec2 uCabinCube[6];
vec2 cabinCube(vec3 n) {
  float a = dot(n.xy, uBelowOn.xy), b = dot(n.xy, vec2(-uBelowOn.y, uBelowOn.x));
  return a * a * (a > 0.0 ? uCabinCube[0] : uCabinCube[1]) + b * b * (b > 0.0 ? uCabinCube[2] : uCabinCube[3]) + n.z * n.z * (n.z > 0.0 ? uCabinCube[4] : uCabinCube[5]);
}
// (the corners' shares are for the way the surface faces as a whole; its grain and folds lean toward the windows or away from them, by as
// much as the light at the driver's chest differs between the two ways)
vec2 cabinSees(vec3 n) {
  if (vCabin.x > 2.5) return cabinCube(n);
  vec3 face = normalize(vNrm) * (dot(vNrm, n) < 0.0 ? -1.0 : 1.0);
  vec2 there = cabinCube(n), flat_ = cabinCube(face);
  return (vCabin - 1.0) * clamp((there.x + there.y + 0.02) / (flat_.x + flat_.y + 0.02), 0.4, 2.5);
}
// what stands across a street, met by a wall's mirrored ray at `r`: houses some 17 m high, 25 m off, or the road before them (0: only sky), and its
// mean light (their stone, a third of it dark windows; the road: priors)
vec3 acrossStreet(vec3 n, vec3 r, float soft, out float there) {
  float go = 25.0 / max(dot(r, n), 0.06), up_ = vWorld.z + r.z * go;
  there = 1.0 - smoothstep(17.0 - 14.0 * soft, 17.0 + 14.0 * soft + 1.0, up_);
  float road = smoothstep(0.5 + 6.0 * soft, -0.5 - 6.0 * soft, up_);
  vec3 stone = vec3(0.26, 0.24, 0.21) * (0.6 * skyAmbient(-n) + 0.6 * uSunCol * max(dot(-n, sunDir), 0.0));
  return mix(stone, vec3(0.15) * (0.6 * skyAmbient(vec3(0.0, 0.0, 1.0)) + 0.45 * uSunCol * max(sunDir.z, 0.0)), road) + 0.2 * floodLight(vWorld, n);
}
// what the ground's rough sheen has over it: `sky` where the mirrored ray passes over what stands round, else what stands there. Between walls
// rising to the same angle on both sides the ground sees a share a = cos(angle) of the sky (a long canyon's view factor), so a ray under
// sqrt(1 - a^2) meets them. (it mirrored the sunset through the houses, and lay golden in their shade)
// And in the shade of something far off, that hides the glow round a low sun with the sun: there the ray takes at most what the sky has on the
// other side (a prior, for a wall in shade).
vec3 overGround(vec3 rd, float rough, vec3 sky) {
  float dusk = lowSun() * (1.0 - gNoCar);
  if (dusk > 0.0) {
    vec2 to = normalize(sunDir.xy + 1e-5);
    float at = dot(rd.xy, to), hid = dusk * smoothstep(0.0, 0.5, at) * smoothstep(sunDir.z + 0.6 + 0.3 * rough, sunDir.z + 0.1, rd.z);
    if (hid > 0.0) sky = mix(sky, min(sky, 1.0 * skyRadiance(vec3(rd.xy - 2.0 * at * to, rd.z), rough)), hid);
  }
  float a = clamp(vAround.a, 0.0, 1.0), wall = sqrt(1.0 - a * a);
#ifdef LAND
  // (a road lies along its canyon, and is mostly looked at along it: seen at an angle p from the road's own way, walls that rise to an angle t across it
  // rise to tan(e) = tan(t) sin(p). Taken as high all round, a street mirrored its brick where it should the low sky)
  if (int(vMat + 0.5) == 0 && a < 0.97) {
    vec2 way = surfaceGrad(vUv.x, vec3(0.0, 0.0, 1.0)).xy;
    float across_ = abs(way.x * rd.y - way.y * rd.x) / max(length(way) * length(rd.xy), 1e-5), t = wall / max(a, 0.05) * across_;
    wall = t / sqrt(1.0 + t * t);
  }
#endif
  float over_ = smoothstep(wall - 0.5 * rough, wall + 0.5 * rough + 0.02, rd.z);
  return a > 0.97 ? sky : mix(min(vAround.rgb / max(1.0 - a, 0.1), sky + 0.5), sky, over_);
}
// bricks 215 x 65 mm with 10 mm joints (BS EN 772's common size), in stretcher bond, by `w`, metres along the wall and up; as grey as `px` is wide. Each
// brick its own shade from orange to a burnt purple, the joints pale mortar (colours: priors). `lie`: how the joints' edges tip the surface
vec3 brickwork(vec2 w, float px, vec3 base, out vec2 lie) {
  vec2 q = w / vec2(0.225, 0.075);
  float row = floor(q.y);
  q.x += 0.5 * mod(row, 2.0);
  vec2 f = fract(q), edge = min(f, 1.0 - f) * vec2(0.225, 0.075);
  ivec2 id = ivec2(int(floor(q.x)), int(row));
  float d = min(edge.x, edge.y), k = hash(id), k2 = hash(id + ivec2(37, 11)), aa = max(px, 0.0015);
  float joint = mix(1.0 - smoothstep(0.005 - 0.5 * aa, 0.005 + 0.5 * aa, d), 0.17, smoothstep(0.020, 0.060, px));
  float own = 1.0 - smoothstep(0.05, 0.16, px), close = 1.0 - smoothstep(0.002, 0.010, px);
  vec3 b = base * mix(vec3(1.0), mix(vec3(1.22, 1.35, 1.25), vec3(0.62, 0.62, 0.95), k) * (0.82 + 0.36 * k2), own);
  b *= 1.0 + close * 0.35 * (fbm(w * vec2(60.0, 90.0)) - 0.5);
  lie = close * (1.0 - smoothstep(0.004, 0.009, d)) * step(0.003, d) * (edge.x < edge.y ? vec2(f.x < 0.5 ? -1.0 : 1.0, 0.0) : vec2(0.0, f.y < 0.5 ? -1.0 : 1.0));
  return mix(b, vec3(0.30, 0.275, 0.235) * (0.85 + 0.3 * fbm(w * 1.7)), joint);
}
// a tyre near where it stands: in the narrowing gap between tread and road the light goes out (tyreOpen, ContactShadow.h). xyz: up, w: less
// the ground there, in radii; none of it 0. Of the sky's and the ground's light alone: the sun has its shadow map
uniform vec4 uTyreFoot;
float tyreOpen() {
  if (dot(uTyreFoot.xyz, uTyreFoot.xyz) == 0.0) return 1.0;
  float shut = exp(-3.0 * max(dot(vWorld - uEye, uTyreFoot.xyz) + uTyreFoot.w, 0.0));
  return 1.0 - shut * mix(0.85, 0.30, abs(normalize(vObjN).y));
}
vec3 shadeCar(vec3 albedo, float metal, float rough, vec3 n, float coat, float coatRough, float occ) {
  bool cabin = CAR && vCabin.x > 0.5;
  vec2 sees = cabin ? cabinSees(n) : vec2(0.0);
#ifdef BELOW
  // a building's corners know what they see (SceneryLight): the sky's share, the ground's, and (in place of the occlusion) their own building's
  bool built = vCabin.x > 0.5;
  vec3 shares = built ? vec3(vCabin.x - 1.0, vCabin.y, occ) : vec3(0.0);
  if (built) occ = clamp(shares.x + shares.y + shares.z, 0.0, 1.0);
#endif
  float foot = CAR ? tyreOpen() : 1.0;
  float occDiff = occ * foot;
  if (cabin) { occDiff = 1.0; occ = min(sees.x + sees.y, 1.0); }
  vec3 v = normalize(uEye - vWorld), l = sunDir, h = normalize(v + l);
  // (at a rounded edge the normal, smoothed between corners, can point away from the eye: chrome there mirrored the sky from underneath, a dashed white line)
  if (CAR && metal > 0.5) n = normalize(n + max(0.03 - dot(n, v), 0.0) * v);
  rough = clamp(rough, 0.04, 1.0);
  float a2 = pow(rough, 4.0);
  float NdL = max(dot(n, l), 0.0), NdV = max(dot(n, v), 1e-3), NdH = max(dot(n, h), 0.0), VdH = max(dot(v, h), 0.0);
  vec3 F0 = mix(vec3(0.04), albedo, metal);
  float dd = NdH * NdH * (a2 - 1.0) + 1.0, D = a2 / (3.14159 * dd * dd);
  float k = (rough + 1.0) * (rough + 1.0) / 8.0;
  float G = NdL / (NdL * (1.0 - k) + k) * NdV / (NdV * (1.0 - k) + k);
  vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdH, 5.0);
  float diffKeep = 1.0 - metal * mix(1.0, 0.75, coat);
  vec3 kd = (1.0 - F) * diffKeep;
  // avoid double dielectric reflection when clearcoat forms the air interface
  float baseSpecScale = 1.0 - coat * (1.0 - metal);
  // (what a cabin's surface mirrors is as open as the cabin is that way, not as much as reaches it from all round)
  float open_ = cabin ? min(dot(cabinCube(reflect(-v, n)), vec2(1.0)), 1.0) : 1.0;
#ifdef BELOW
  cabin = cabin || built;  // (the sun has its own shadow map)
#endif
  float cavDirect = cabin ? 1.0 : mix(0.35, 1.0, smoothstep(0.10, 0.45, occ));
  float sh = shadow();
  vec3 sun = vec3(3.0, 2.88, 2.65) * uSunCol * sh * cavDirect;
  vec3 direct = (kd * albedo / 3.14159 + baseSpecScale * D * G * F / (4.0 * NdL * NdV + 1e-4)) * sun * NdL;
  vec3 Fe = F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(1.0 - NdV, 5.0);
  vec3 around = nearRadiance(reflect(-v, n), rough);
  if (!CAR && uTrackKind == 1 && abs(n.z) < 0.5) {  // (a street's walls and signs face the houses across it: the open horizon's glare had bleached them)
    float there;
    vec3 houses = acrossStreet(n, reflect(-v, n), rough, there);
    around = mix(around, houses, there);
  }
  vec3 env = baseSpecScale * around * Fe * (CAR && cabin ? max(open_, specOcc(NdV, occ, rough)) : specOcc(NdV, occ * foot, rough));
  // the floodlights: the key ones directly (diffuse and highlight, the first
  // shadowed when it is the strongest light), the rest as a soft fill
  // (the keys are the car's: they give way to the even fill from 40 to 70 m
  // off it, a fade fixed in space, so nothing pops)
  float fill = floodLight(vWorld, n);
  float nearCar = 1.0 - smoothstep(40.0, 70.0, distance(vWorld.xy, uCarPos.xy));
  if (uKeyN > 0 && uFloodOn > 0.5 && nearCar > 0.0) {
    // (one pass over a fixed four, those past uKeyN of no weight: a loop of unknown length with its lights kept in arrays
    // took 4 ms of a frame)
    float share = 0.0, all = floodLux(vWorld);
    vec3 lit = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
      vec3 lf;
      float lux = uKeyW[i] * keyLux(i, vWorld, lf);
      share += lux * max(lf.z, 0.0);
      float NdLf = max(dot(n, lf), 0.0);
      if (NdLf * lux <= 0.0) continue;  // faces away: nothing, and no shadow to look up
      float E = lux * keyShadow(i);
      vec3 hf = normalize(v + lf);
      float NdHf = max(dot(n, hf), 0.0), VdHf = max(dot(v, hf), 0.0);
      float ddf = NdHf * NdHf * (a2 - 1.0) + 1.0, Df = a2 / (3.14159 * ddf * ddf);
      float Gf = NdLf / (NdLf * (1.0 - k) + k) * NdV / (NdV * (1.0 - k) + k);
      float m = 1.0 - VdHf, m2 = m * m;
      vec3 Ff = F0 + (1.0 - F0) * (m2 * m2 * m);
      vec3 kdf = (1.0 - Ff) * diffKeep;
      lit += (kdf * albedo / 3.14159 + baseSpecScale * Df * Gf * Ff / (4.0 * NdLf * NdV + 1e-4)) * E * NdLf;
    }
    direct += lit * vec3(1.0, 0.97, 0.9) * (nearCar * (3.0 / 1.01e5) * cavDirect);
    fill *= mix(1.0, all > 1.0 ? clamp(1.0 - share / all, 0.2, 1.0) : 1.0, nearCar);
  }
  // (skyAmbient holds the mean ground below as well as the sky: what vAround.a takes of it goes back where the ground here is put in its place)
  vec3 under = skyAmbient(n) * vAround.a + vAround.rgb;
  if (CAR && uBelowOn.z > 0.5) {
    // (by which side the surface faces, and how much of the ground it sees)
    float a = dot(n.xy, uBelowOn.xy), b = dot(n.xy, vec2(-uBelowOn.y, uBelowOn.x));
    vec3 mean = 0.25 * (uBelow[0] + uBelow[1] + uBelow[2] + uBelow[3]);
    vec3 there = mean * max(1.0 - a * a - b * b, 0.0) + a * a * (a > 0.0 ? uBelow[0] : uBelow[1]) + b * b * (b > 0.0 ? uBelow[2] : uBelow[3]);
    under = max(under + (there + uBelowMean * (1.0 - vAround.a)) * 0.5 * (1.0 - n.z), 0.25 * under);
  }
#ifdef BELOW
  if (built) {
    // the sky as seen this way (all of it overhead for what faces down and only has it at second hand), the ground, and what the building
    // passes on: the sky's light on it, and the sun's on the part of it that stands in the sun (a third: a prior)
    float half_ = 0.5 * (1.0 + n.z);
    vec3 over = skyAmbient(vec3(0.0, 0.0, 1.0));
    vec3 sky = mix(over, max(under - (1.0 - half_) * vAround.a * uBelowMean, vec3(0.0)) / max(half_, 0.3), smoothstep(0.1, 0.4, half_));
    under = shares.x * sky + shares.y * max(vBelow + uBelowMean, vec3(0.0)) + shares.z * (over + 0.33 * uSunCol * max(sunDir.z, 0.0));
    occDiff = 1.0;
  } else
  under = max(under + (vBelow + uBelowMean * (1.0 - vAround.a)) * 0.5 * (1.0 - n.z), 0.25 * under);
#endif
  float lamps = 1.12 * (headLight(vWorld, n) + fill);
  if (CAR && cabin) { under = sees.x * (skyAmbient(vec3(0.0, 0.0, 1.0)) * vAround.a + vAround.rgb) + sees.y * skyAmbient(vec3(0.0, 0.0, -1.0)); lamps *= occ; }
  vec3 amb = albedo * diffKeep * (under + vec3(lamps)) * occDiff;
  vec3 c = direct + env + amb;
  if (CAR && coat > 0.0) {
    float cr = clamp(coatRough, 0.04, 1.0);
    // The sun is no point but half a degree across, which widens its glint; and dust and fine scratches throw a sixth of it wider
    // still (that share and its width: priors). As a point in a clean mirror it was a pixel or two: photographs of cars in the sun have
    // 1.6 to 8 % of the picture near white, ours had under 0.2.
    float ca = cr * cr + 0.0023, sa2 = ca * ca;
    float cdd = NdH * NdH * (sa2 - 1.0) + 1.0, hdd = NdH * NdH * (0.0036 - 1.0) + 1.0;
    float cD = (0.84 * sa2 / (cdd * cdd) + 0.16 * 0.0036 / (hdd * hdd)) / 3.14159;
    float ck = (cr + 1.0) * (cr + 1.0) / 8.0;
    float cG = NdL / (NdL * (1.0 - ck) + ck) * NdV / (NdV * (1.0 - ck) + ck);
    float FcH = 0.04 + 0.96 * pow(1.0 - VdH, 5.0);
    float Fc = 0.04 + (max(1.0 - cr, 0.04) - 0.04) * pow(1.0 - NdV, 5.0);
    vec3 coatSunSpec = cD * cG * FcH / (4.0 * NdL * NdV + 1e-4) * sun * NdL;
    vec3 coatEnv = Fc * specOcc(NdV, occ, cr) * nearRadiance(reflect(-v, n), cr);
    c = c * (1.0 - Fc * coat) + coat * (coatEnv + coatSunSpec);
  }
  return c;
}
// turf far off, where the blades have blurred together: lusher and thinner patches, some dried out, and where
// the drawn tufts end (pickFoliage) the clumps they would have made, lighter and yellower (priors)
vec3 turfTone(vec3 base, vec2 w) {
  float lush = clamp(0.5 + 2.4 * (0.65 * fbm(w / 13.0 + 9.0) + 0.35 * fbm(w / 4.1 + 27.0) - 0.5), 0.0, 1.0);
  // (photographs of a circuit's verges, squares of 12 pixels: brightness varying 5-9% about its mean, saturation 0.45)
  base *= mix(vec3(1.10, 1.07, 1.00), vec3(0.88, 0.92, 0.88), lush);
  base = mix(base, base * vec3(1.34, 1.10, 0.76), 0.60 * smoothstep(0.46, 0.76, fbm(w / 32.0)));
  // (dead and dry blades among the green, thick in patches a pace or two across: as toneV)
  base = mix(base, base * vec3(1.75, 1.21, 1.85), 0.62 * smoothstep(0.44, 0.66, 0.55 * fbm(w / 6.5 + 41.0) + 0.45 * fbm(w / 1.3 + 13.0)));
  // (a circuit's verges are mown short and never watered: by summer more straw than green. A prior, after the picture 02,
  // then lighter and greener after real photographs of verges, 0.18 and red to green 0.6 to 0.9; ours was 0.14 and 1.08. The blades: kBladePatch's tint)
  if (uTrackKind != 2) base *= mix(vec3(1.10, 1.30, 1.34), vec3(1.48, 1.30, 1.28), 0.20 + 0.70 * smoothstep(0.36, 0.62, fbm(w / 9.0 + 73.0)));
  float beyond = smoothstep(0.55, 0.95, distance(vWorld.xy, uTufts.xy) / max(uTufts.z, 1.0));
  if (beyond <= 0.0) return base;
  // (clumps of four sizes, each as long as a pixel does not cover it: they had faded where the drawn tufts end, at a line. As dark
  // between as the tufts are there. Priors)
  float px = max(length(dFdx(w)), length(dFdy(w)));
  float clump = 0.5 + 0.55 * (vnoise(w / 0.42) - 0.5) * (1.0 - smoothstep(0.20, 0.60, px)) + 0.60 * (vnoise(w / 0.95 + 5.0) - 0.5) * (1.0 - smoothstep(0.5, 1.5, px))
              + 0.45 * (vnoise(w / 2.3 + 31.0) - 0.5) * (1.0 - smoothstep(1.2, 3.6, px)) + 0.35 * (vnoise(w / 5.7 + 77.0) - 0.5) * (1.0 - smoothstep(3.0, 9.0, px));
  return base * mix(vec3(1.0), mix(vec3(0.60, 0.68, 0.58), vec3(1.26, 1.20, 1.14), smoothstep(0.18, 0.82, clump)), beyond);
}
// a wood's floor: rusty drifts of fallen needles, moss where it stays damp, bare dark earth between (priors). Under conifers the
// moss covers half of it, as Schreber's feather moss is reported to in black spruce (US Forest Service, FEIS), in cushions
vec3 woodTone(vec3 base, vec2 w, float conifer) {
  float drift = smoothstep(0.44, 0.62, 0.6 * fbm(w / 5.5 + 61.0) + 0.4 * fbm(w / 1.6 + 5.0));
  float moss = smoothstep(0.52 - 0.08 * conifer, 0.66 - 0.10 * conifer, 0.6 * fbm(w / 9.0 + 83.0) + 0.4 * fbm(w / 2.1 + 17.0));
  // (it wants shade: where half the sky and more is open the ground dries out, and needles, twigs and earth are all there is. A prior)
  float open_ = smoothstep(0.35, 0.65, vAround.a);
  moss *= 1.0 - 0.85 * open_;
  base *= mix(vec3(0.72, 0.72, 0.74), vec3(1.26, 1.08, 0.86), drift) * mix(vec3(1.0), vec3(1.15, 1.02, 0.93), open_);
  float l = dot(base, vec3(0.30, 0.59, 0.11));
  float px = max(length(dFdx(w)), length(dFdy(w)));
  float hump = mix(0.5, vnoise(w / 0.19 + 3.0), 1.0 - smoothstep(0.04, 0.16, px)), tuft = mix(0.5, fbm(w / 0.6 + 29.0), 1.0 - smoothstep(0.15, 0.6, px));
  l *= mix(1.0, (0.62 + 0.76 * hump) * (0.70 + 0.60 * tuft), conifer);
  return mix(base, l * mix(vec3(0.78, 1.16, 0.42), vec3(0.84, 1.13, 0.40), conifer), (0.70 + 0.12 * conifer) * moss);
}

// snow: road 1 packed by wheels, 0 lying as it fell; polish: where the wheels run and have it near ice. relief: its lumps,
// as a slope (clean new snow gives back 0.8 to 0.9 of the light, old and packed 0.5 to 0.7; the rest priors)
vec3 snowTone(vec2 w, float road, float polish, out vec2 relief, out float rough) {
  float px = max(length(dFdx(w)), length(dFdy(w)));
  vec2 e = vec2(0.04, 0.0);
  relief = vec2(0.0);
  float s1 = 1.0 - smoothstep(0.12, 0.45, px), s2 = 1.0 - smoothstep(0.03, 0.12, px), s0 = 1.0 - smoothstep(0.5, 1.8, px);
  if (s0 > 0.0) { vec2 q = w / 1.7 + 31.0; relief -= s0 * mix(0.16, 0.03, road) * vec2(vnoise(q + e.xy * 4.0) - vnoise(q), vnoise(q + e.yx * 4.0) - vnoise(q)) / (4.0 * e.x * 1.7); }
  if (s1 > 0.0) { vec2 q = w / 0.42; relief -= s1 * mix(0.045, 0.016, road) * vec2(vnoise(q + e.xy) - vnoise(q), vnoise(q + e.yx) - vnoise(q)) / (e.x * 0.42); }
  if (s2 > 0.0) { vec2 q = w / 0.11 + 7.0; relief -= s2 * mix(0.007, 0.005, road) * (1.0 - 0.7 * polish) * vec2(vnoise(q + e.xy) - vnoise(q), vnoise(q + e.yx) - vnoise(q)) / (e.x * 0.11); }
  // its grain, clumps of crystals a centimetre or two across, near enough to be seen (their steepness: a prior)
  float s3 = 1.0 - smoothstep(0.004, 0.014, px);
  if (s3 > 0.0) { vec2 q = w / 0.021 + 13.0; relief -= s3 * mix(0.0022, 0.0014, road) * (1.0 - 0.8 * polish) * vec2(vnoise(q + e.xy * 5.0) - vnoise(q), vnoise(q + e.yx * 5.0) - vnoise(q)) / (5.0 * e.x * 0.021); }
  relief = clamp(relief, vec2(-0.7), vec2(0.7));
  vec3 lying = vec3(0.70, 0.72, 0.75) * (0.93 + 0.12 * fbm(w / 6.0)), packed_ = mix(vec3(0.53, 0.55, 0.58), vec3(0.40, 0.44, 0.49), polish) * (0.86 + 0.26 * fbm(w / 3.1 + 9.0));
  rough = mix(0.92, mix(0.80, 0.42, polish), road);
  return mix(lying, packed_, road);
}

// A laminated windscreen's cracks: straight ones out from where it gave, some longer than others, and chords between them, closer
// together near the middle. Returns how much of what is behind is lost to them; white: the glass crushed there.
float cracked(vec3 o) {
  if (uCrackN == 0 || abs(vUv.x - 1.0) > 0.1) return 0.0;
  float a = 0.0;
  for (int i = 0; i < uCrackN; ++i) {
    vec3 d = o - uCrack[i].xyz;
    vec2 p = vec2(d.y, dot(d, uPaneUp));
    float r = length(p), much = uCrack[i].w, px = max(length(dFdx(p)), length(dFdy(p)));
    float n = 26.0, turn = atan(p.y, p.x) / 6.2831853 + 0.5 + 0.010 * (vnoise(vec2(r * 9.0, float(i) * 7.0)) - 0.5);
    float g = turn * n, id = floor(g + 0.5), best = 0.0;
    // the nearest of the straight ones, each a little out of place
    for (float k = -1.0; k < 1.5; k += 1.0) {
      float j = mod(id + k, n), off = (id + k + 0.7 * (dropHash(vec2(j, 3.0 + float(i))) - 0.5) - g) / n * 6.2831853;
      float long_ = (0.10 + 1.35 * pow(dropHash(vec2(j, 11.0 + float(i))), 1.6)) * (0.35 + 0.9 * much);
      float w = 0.0007 * (1.0 - 0.6 * r / long_), away = abs(off) * r;
      if (r < long_) best = max(best, min(w / px, 1.0) * (1.0 - smoothstep(w, w + 1.2 * px, away)));
    }
    // the rings: at each straight crack's step their own radius, joined by chords
    float s = floor(g), f = g - s, ringTo = 0.13 + 0.42 * much;
    for (float k = 0.0; k < 5.0; k += 1.0) {
      float base = 0.025 * pow(1.75, k);
      float r0 = base * (0.8 + 0.45 * dropHash(vec2(mod(s, n), 20.0 + k))), r1 = base * (0.8 + 0.45 * dropHash(vec2(mod(s + 1.0, n), 20.0 + k)));
      if (base > ringTo || dropHash(vec2(mod(s, n), 40.0 + k + 9.0 * float(i))) < 0.14 * k) continue;
      best = max(best, 0.8 * min(0.0006 / px, 1.0) * (1.0 - smoothstep(0.0005, 0.0005 + 1.2 * px, abs(r - mix(r0, r1, f)))));
    }
    // the middle, crushed white
    best = max(best, 0.75 * much * smoothstep(0.045, 0.012, r + 0.02 * (vnoise(p * 180.0) - 0.5)));
    a = max(a, best);
  }
  return clamp(a, 0.0, 0.92);
}
// the light a crack's broken faces throw at the eye: the sky's from all round and, facing it, the sun's
vec3 crackLight(vec3 o) {
  return 0.55 * skyAmbient(vec3(0.0, 0.0, 1.0)) + uSunCol * shadow() * (0.10 + 0.5 * pow(dropHash(floor(o.yz * 90.0)), 6.0));
}
// something laid on a pane, covering k of it: shown is the light the pane sends of its own, through the share it passes from behind
void over(vec3 c, float k, inout vec3 shown, inout float through) { shown = mix(shown, c, k); through *= 1.0 - k; }
// a pane as one blended colour (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA). The picture is kept as it is displayed, so light can't simply be
// added to it: as a screen does, out = S + behind (1 - S) t, exact over black and close elsewhere (t: what passes, as displayed)
vec4 paneOver(vec3 shown, float through) {
  vec3 S = toDisplay(shown);
  float top = max(S.r, max(S.g, S.b)), a = 1.0 - (uLinearOut > 0.5 ? through : (1.0 - min(top, 1.0)) * pow(through, 1.0 / 2.2));
  return vec4(S / max(a, 1e-3), a);
}
// rain on the car's glass at o (the model's frame), seen along -v: laid over what the glass shows
void rainOnGlass(vec3 o, vec3 v, inout vec3 shown, inout float through) {
  // rain: each drop a small lens, through which the driver sees the road and sky bent and upside down
  vec3 on = normalize(vObjN), outO = vec3(uPaneUp.z, 0.0, -uPaneUp.x), rel = o - uPaneO.xyz;
  bool side = abs(on.y) > 0.7, front = !side && o.x > uPaneO.w;
  vec3 t1 = side ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), t2 = side ? vec3(0.0, 0.0, 1.0) : front ? uPaneUp : vec3(0.8, 0.0, 0.6);
  vec2 p = front ? vec2(rel.y, dot(rel, uPaneUp)) : vec2(dot(o, t1), dot(o, t2));
  vec3 way = uBodyR * on * ((side ? on.y * o.y : front ? dot(on, outO) : -on.x + on.z) < 0.0 ? -1.0 : 1.0);  // (outwards)
  bool inside = dot(way, v) < 0.0;
  int pane = front ? 0 : side ? 1 : 2;
  float px = max(length(dFdx(p)), length(dFdy(p))), caught = uCaught[pane], since = 1e6;
  if (front) { since = sinceWiped(p); since = since < 1e5 ? since * uCatch[0] : 1e9; }
  vec2 tilt = vec2(0.0);
  float cover = 0.0;
  // how many land on a square metre a second, by size, and how wide they lie (Marshall and Palmer's law at 6 mm/h; a drop
  // of 50 degrees' contact angle, a prior, spreads to 1.75 of its own width)
  lying(p, px, 0.0052, 1580.0, 0.0014, 3.0, caught, since, tilt, cover);
  lying(p, px, 0.0083, 850.0, 0.0026, 11.0, caught, since, tilt, cover);
  lying(p, px, 0.0170, 77.0, 0.0048, 23.0, caught, since, tilt, cover);
  // (what has lain a while gathers and runs: not where the wipers have just been)
  float ripe = min(smoothstep(6.0, 25.0, caught), smoothstep(5.0, 9.0, since));
  running(vec2(p.x, -p.y), px, uRanDown[pane], 41.0, 0.8 * ripe, tilt, cover);
  // (with the air: up the windscreen and rear window's slope to the back, along the sides)
  running(side ? vec2(p.y, -p.x) : front ? p : vec2(p.x, -p.y), px, uRanAir[pane], 67.0, ripe, tilt, cover);
  if (cover > 0.003) {
    vec3 out_ = way, bent = normalize(way * sqrt(max(1.0 - dot(tilt, tilt), 0.05)) + uBodyR * (t1 * tilt.x + t2 * tilt.y));
    if (inside) {
      vec3 d = refract(refract(-v, -way, 1.0 / 1.33), -bent, 1.33);
      vec3 seen = dot(d, d) > 0.01 ? 0.92 * nearRadiance(normalize(d), 0.03) : 0.25 * skyAmbient(out_);
      over(seen * (front && o.z > 1.14 && o.x > 0.35 ? 0.4 : 1.0), cover, shown, through);
    } else {
      float f = 0.02 + 0.98 * pow(1.0 - max(dot(bent, v), 0.0), 5.0);
      shown = mix(shown, nearRadiance(reflect(-v, bent), 0.03) * f, cover);
      through = mix(through, min(through, 0.8 * (1.0 - f)), cover);
    }
  }
}
// along the lap for a stage road's patches and streaks, there and back: where the lap closes, at the start, they meet
#define alongN min(vUv.x, uLapLen - vUv.x)
void main() {
#ifdef KEEP
  // never taken: what only the ground reads is still set here, for its own program to copy (useGround)
  if (uAlpha < -1e6) {
    int k = uOilN;
    frag = uStandBox + uSpanA[2] + uSpanB[2]
         + uReflPts[k] + uCarLamps[k] + uBodyAt[k] + uBodyTo[k] + uBodyCol[k] + uOilA[k] + uOilB[k] + uWaterDim + uRubberDim + uPit + uPitS + vec4(uClock + uSoak + uWaterHalf + uRoadHalf + uOuter + uApron.x + uTufts.x + uLapLen + uLying + uSkyLevel + float(uCover + uTrackKind));
    return;
  }
#endif
  vec3 base = vCol;
  vec3 n = normalize(vNrm);
  if (CAR && uDrops > 1.0) {  // the water alone, from the driver's seat
    vec3 seen = vec3(0.0);
    float through = 1.0;
    if (wetness() > 0.002) rainOnGlass(vObj, normalize(uEye - vWorld), seen, through);
    if (gone(vUv.x)) discard;
    float cr = cracked(vObj);
    if (cr > 0.0) over(crackLight(vObj), cr, seen, through);
    float wet = 1.0 - through;
    if (wet < 0.004) discard;
    frag = vec4(toDisplay(seen / wet), wet);
    return;
  }
  if (THING) {
    int kind = int(-vMat - 2.0 + 0.5);
    bool inlaid = CAR && uLiveryPart > 1.5 && vCol.r > 0.5;
    if (inlaid) kind = 2;
    // snow lies on what is near level, ragged at its edges (how steep it holds: a prior), windows too
    float lying = 0.0;
    if (!CAR && uLying > 0.5) {
      lying = smoothstep(0.50, 0.68, normalize(vNrm).z + 0.30 * (fbm(vWorld.xy * 2.3 + vWorld.z) - 0.5) + 0.10 * (vnoise(vWorld.xy * 19.0) - 0.5));
      if (kind == 7 && lying > 0.5) kind = 0;
    }
    float fenceA = 1.0;
    vec3 albedo = vCol * uTint;
    float metal = vUv.x, rough = vUv.y, coat = 0.0, coatRough = 0.045, flake = 0.0, lens = 1.0, cover = 0.0;
    vec3 o = vObj;
    // detail textures, by material: colour and roughness multipliers, a normal map
    {
      vec3 on = normalize(vObjN), onD = on;
      vec4 det = vec4(0.5);
      bool has = true;
      float r = length(o.xz);
      if (CAR && kind == 2) {                                     // orange peel in the clear coat
        triplanar(5.0, 0.06, on, det, onD);
        // (stored ten times steeper; gone where a pixel is as wide as its ripples, or what is mirrored breaks into specks)
        onD = normalize(on + 0.1 * (1.0 - smoothstep(0.0008, 0.0025, length(fwidth(o)))) * (onD - on));
      }
      else if (CAR && kind == 4) triplanar(0.0, 0.048, on, det, onD);   // carbon twill
      else if (CAR && kind == 16 && vCabin.x > 0.5) {             // a dash's skin: a hide's grain moulded in, cells of 2 mm (a prior)
        triplanar(3.0, 0.08, on, det, onD);
        onD = normalize(on + 1.3 * (onD - on));
      }
      else if (kind == 16) triplanar(1.0, 0.04, on, det, onD);   // moulded plastic grain
      else if (CAR && kind == 17 && uWoodRim > 0.5 && uWoodRim < 1.5 && length(o.yz) > 0.14) {
        // strips of wood glued up and bent round, each a shade of its own, pores drawn out along the grain, under varnish that hands have dulled
        // in places (the strips' width, 7 mm, and the shades: priors)
        float along = atan(o.z, o.y) * 0.18, out_ = length(o.yz), ply = floor(o.x / 0.007 + 0.5), px = fwidth(o.x) + fwidth(out_);
        float figure = fbm(vec2(along * 9.0 + 7.0 * ply, out_ * 160.0 + o.x * 90.0));
        // (the grain: dark lines a millimetre or two apart that run on for a hand's length; walnut's honey brown and its near black. Priors,
        // after the photograph of pair 10; it was one red brown)
        float grain = mix(0.5, fbm(vec2(along * 7.0 + 11.0 * ply, out_ * 700.0 + o.x * 480.0 + 3.0 * figure)), 1.0 - smoothstep(0.0006, 0.0020, px));
        float pores = vnoise(vec2(along * 70.0, (out_ + 0.7 * o.x) * 2300.0 + 31.0 * ply)) * (1.0 - smoothstep(0.0004, 0.0012, px));
        float handled = smoothstep(0.35, 0.70, fbm(vec2(along * 14.0, 3.0)));
        albedo = mix(vec3(0.12, 0.042, 0.012), vec3(0.50, 0.215, 0.072), smoothstep(0.30, 0.66, 0.65 * grain + 0.35 * figure)) * (0.78 + 0.40 * hash(ivec2(int(ply) + 5, 17)))
               * (1.0 - 0.45 * smoothstep(0.62, 0.85, pores));
        rough = 0.45; coat = mix(1.0, 0.75, handled); coatRough = mix(0.06, 0.20, handled);
        has = false;
      }
      else if (CAR && uWoodRim > 0.5 && uWoodRim < 1.5 && kind == 5) {
        // its spokes: satin alloy, wiped dull and finely scratched every way, so what they mirror is wide (priors)
        float s_ = vnoise(vec2(o.y * 900.0 + o.z * 300.0, o.z * 60.0 - o.y * 20.0)) * 0.5 + vnoise(vec2(o.z * 1100.0, o.y * 70.0 + o.z * 90.0)) * 0.5;
        rough = 0.62 + 0.12 * (s_ - 0.5); albedo = vec3(0.80, 0.81, 0.82) * (0.86 + 0.22 * s_) * (0.80 + 0.30 * fbm(o.yz * 45.0)); kind = 0;  // (not a road wheel: no lacquer, no brake dust)
        has = false;
      }
      else if (CAR && uWoodRim > 0.5 && uWoodRim < 1.5 && kind == 27) {
        // its boss: moulded, a groove round the middle, rubbed grey where hands brush it (priors)
        float at = length(o.yz), g = (at - 0.031) / 0.0016, rub = smoothstep(0.45, 0.75, fbm(o.yz * 90.0 + 5.0));
        triplanar(3.0, 0.05, on, det, onD);
        onD = normalize(onD - vec3(0.0, o.yz / max(at, 1e-3)) * 1.6 * g * exp(-g * g));
        albedo = vec3(0.030, 0.030, 0.032) * (1.0 + 0.9 * rub) * (1.0 - 0.6 * exp(-g * g)); rough = 0.52; kind = 0;
        has = false;
      }
      else if (!CAR && kind == 18) {
        // a tent's cloth: pulled into long folds from its corners and its peak, creased where it lay folded, stained at its foot (priors,
        // after the photograph of pair 03 of the third set)
        bool wall_ = abs(on.z) < 0.4;
        // (vUv: its place on its own piece of cloth, from bakeScenery. By the place in the world, heights above the sea ran the folds together into stripes.
        // Its directions are found from how that place runs over the picture, whichever way the tent stands)
        vec2 at_ = vUv; metal = 0.0; rough = 0.8;
        vec3 dx_ = dFdx(vWorld), dy_ = dFdy(vWorld), r1 = cross(dy_, on), r2 = cross(on, dx_);
        float det_ = dot(dx_, r1);
        vec3 ta = vec3(1.0, 0.0, 0.0), tb = vec3(0.0, 1.0, 0.0);
        if (abs(det_) > 1e-12) { ta = (r1 * dFdx(at_.x) + r2 * dFdy(at_.x)) / det_; tb = (r1 * dFdx(at_.y) + r2 * dFdy(at_.y)) / det_; }
        vec3 h_ = vec3(0.0);
        for (int i = 0; i < 3; ++i) {
          vec2 q = at_ + (i == 1 ? vec2(0.03, 0.0) : i == 2 ? vec2(0.0, 0.03) : vec2(0.0));
          vec2 f = wall_ ? vec2(1.2 * q.x + 0.8 * (q.y - 1.0) * sin(1.6 * q.x), 0.6 * q.y) : vec2(atan(q.y, q.x) * 5.0, 0.5 * length(q));
          h_[i] = 0.050 * vnoise(f + 7.0) + 0.016 * vnoise(f * vec2(2.7, 1.3) + 31.0) + 0.006 * (1.0 - abs(2.0 * vnoise(q * vec2(3.1, 4.3) + q.yx * 2.0) - 1.0))
                - 0.004 * exp(-pow((fract(q.x / 1.3) - 0.5) * 1.3 / 0.012, 2.0)) - 0.004 * exp(-pow((fract(q.y / 0.95) - 0.5) * 0.95 / 0.012, 2.0));
        }
        vec2 sl = clamp((h_.yz - h_.x) / 0.03, -0.5, 0.5);
        onD = normalize(on - sl.x * ta - sl.y * tb);
        float foot = wall_ ? 1.0 - smoothstep(0.02, 0.45, at_.y - 0.30 * fbm(at_ * 2.0)) : 0.0;
        albedo *= mix(vec3(0.93, 0.90, 0.82), vec3(0.62, 0.55, 0.42), 0.55 * foot) * (0.90 + 0.16 * fbm(at_ * 1.3 + 3.0)) * clamp(1.0 + 9.0 * (h_.x - 0.036), 0.75, 1.15); det.rg = vec2(0.5);
      }
      else if (CAR && kind == 17) triplanar(3.0, 0.06, on, det, onD);   // leather
      else if (CAR && kind == 18) triplanar(4.0, vCabin.x > 0.5 ? 0.07 : 0.02, on, det, onD);   // cloth (a headliner's knit: 1 mm)
      else if (kind == 19) triplanar(2.0, 0.10, on, det, onD);   // brushed steel
      else if (CAR && kind == 3 && uTyrePaint.r > 0.0 && uTyrePaint.b < 0.1 && r > uWheel.x - 0.020) {
        // a slick that has run: torn into fine ridges across its way (graining), its shoulders strewn with crumbs it has picked up off the
        // road, some 3 to 10 mm across (sizes and how many: priors, after the photographs of pairs 01 and 02 of the third set)
        float a_ = atan(o.z, o.x) * uWheel.x, near = 1.0 - smoothstep(0.0010, 0.0040, length(fwidth(o)));
        vec2 g = vec2(a_ / 0.0045, o.y / 0.030);
        float r0 = vnoise(g), r1 = vnoise(g + vec2(0.35, 0.0)), torn = 0.4 + 0.6 * vnoise(vec2(a_ * 9.0, o.y * 26.0));
        onD = on + 0.8 * near * torn * (r0 - r1) * vec3(-o.z, 0.0, o.x) / max(r, 1e-4);
        float bits = 0.0, dusted = 0.0, near2 = 1.0 - smoothstep(0.0035, 0.0100, length(fwidth(o)));  // (seen from further than the ridges are)
        vec2 tilt = vec2(0.0);
        for (int k = 0; k < 2; ++k) {
          float cell = k == 0 ? 0.016 : 0.034;
          vec2 q = vec2(a_, o.y) / cell; ivec2 id = ivec2(floor(q));
          float h_ = hash(id + ivec2(k * 57, 311)), at = abs(o.y) / uWheel.z;
          if (h_ > 0.10 + 0.34 * smoothstep(0.35, 0.95, at)) continue;
          vec2 d = fract(q) - 0.5 - 0.5 * (vec2(hash(id + ivec2(5, 91)), hash(id + ivec2(23, 7))) - 0.5);
          d += 0.20 * (vec2(vnoise(q * 5.0), vnoise(q * 5.0 + 9.0)) - 0.5);
          float R = 0.13 + 1.2 * h_, e = length(d) / R;
          if (e < 1.0) { bits = max(bits, 1.0 - e * e); tilt = d / R; dusted = fract(h_ * 911.0); }
        }
        onD = normalize(onD + near2 * 1.5 * step(0.001, bits) * smoothstep(1.0, 0.6, bits) * (tilt.x * vec3(-o.z, 0.0, o.x) / max(r, 1e-4) + vec3(0.0, tilt.y, 0.0)));
        det.r = 0.5 * (0.86 + 0.30 * torn * r0) * (1.0 - 0.6 * near2 * smoothstep(0.0, 0.10, bits) * (1.0 - smoothstep(0.10, 0.35, bits)));
        // (each a crumb standing off the tread: its foot dark, its top scuffed matt and more or less full of the road's dust. Priors, after pair 02)
        det.r *= 1.0 + near2 * (0.15 + 1.1 * dusted * dusted) * smoothstep(0.25, 0.55, bits);
        det.g = 0.5;
      }
      else if (CAR && kind == 3 && r > uWheel.x - 0.020 && abs(o.y) < uWheel.z - 0.008)
        polar(7.0, 8.0, 0.5 + 0.5 * o.y / uWheel.z, vec3(0.0, 1.0, 0.0), on, det, onD);  // tread
      else if (CAR && kind == 3 && r > uWheel.y)
        polar(6.0, 2.0, (uWheel.x - r) / (uWheel.x - uWheel.y), -vec3(o.x, 0.0, o.z) / max(r, 1e-4), on, det, onD);  // sidewall
      else if (CAR && kind == 20 && abs(on.y) > 0.7)
        polar(8.0, 6.0, 1.0 - 0.6 * (uWheel.w - r) / 0.075, vec3(o.x, 0.0, o.z) / max(r, 1e-4), on, det, onD);  // disc face
      else has = false;
      if (has) {
        if (CAR && uTyrePaint.r > 0.0 && kind == 3 && r > uWheel.y && r <= uWheel.x - 0.020) {
          float name = paintedName((uWheel.x - r - (uTyrePaint.b < 0.1 ? 0.592 : 0.55) * (uWheel.x - uWheel.y)) / min(uWheel.x - uWheel.y, 0.09)) * smoothstep(0.5, 0.8, on.y);
          albedo = mix(albedo, uTyrePaint, name);
          rough = mix(rough, 0.55, name);
          det.rg = vec2(0.5);
          onD = on;
        }
        albedo *= 2.0 * det.r;
        rough = clamp(rough * 2.0 * det.g, 0.03, 1.0);
        // a tyre that has run is scrubbed matt and grey with the road's dust, its walls less; wet it is black again (new rubber gives
        // back 0.03 of the light, this 0.075: a prior, after picture 02, where the treads are some 0.4 as bright as the road)
        if (CAR && kind == 3) albedo *= mix(vec3(1.0), r > uWheel.x - 0.020 ? vec3(2.35, 2.28, 2.15) : vec3(1.35, 1.33, 1.28), 1.0 - max(uWet, uRain));
        // (handled and wiped: no cabin's trim shines evenly, nor hangs quite flat; priors)
        if (CAR && vCabin.x > 0.5 && kind >= 16 && kind <= 18) {
          float worn = vnoise(o.xy * 11.0 + o.z * 8.0);
          rough = clamp(rough * (0.82 + 0.36 * worn), 0.03, 1.0);
          albedo *= 1.07 - 0.14 * worn;
        }
        n = normalize(mat3(uModel) * onD);
      }
    }
    if (!gl_FrontFacing) n = -n;
    vec2 filth = vec2(0.0);
    if (CAR && uGrit > 0.0) filth.x = min(uGrit * (0.45 + 0.75 * vnoise(o.xz * 30.0 + o.y * 17.0)), 0.92);
    else if (CAR && uGrime.z + uSoil.x + uSoil.y + uSoil.z + uSoil.w > 0.0) {
      vec3 f = normalize(vObjN);
      filth = bodyDirt(o, f);
      if (kind == 7) filth *= f.x > 0.25 && o.z > 0.75 ? 0.0 : 0.75;  // (the wipers keep the windscreen clear)
      if (kind == 16 && abs(o.y) < 0.75 && o.x < uGrime.x && o.x > uGrime.y - 0.6) filth = vec2(0.0);  // (the cabin's plastic)
    }
    float filthy = !CAR ? 0.0 : 1.0 - (1.0 - filth.x) * (1.0 - filth.y);
    vec3 filthCol = mix(vec3(0.34, 0.265, 0.165), vec3(0.115, 0.082, 0.052), filth.x / max(filth.x + filth.y, 1e-4)) * (1.0 - 0.4 * max(uWet, uRain));
    if (CAR && (kind == 16 || kind == 0 || kind == 4) && vCabin.x < 0.5 && uUnlit < 0.5 && max(albedo.r, albedo.b) < 0.06) {
      // black plastic out of doors greys with dust and the sun (a prior; ours was half as bright as in the pictures 08 and 09)
      albedo = mix(albedo, vec3(0.200, 0.185, 0.160), (0.05 + 0.13 * vnoise(o.xz * 9.0 + 3.0 * o.y)) * (1.0 - 0.7 * max(uWet, uRain)));
    }
    if (CAR && kind == 2) {
      // paint: a clear coat over it (the panels' shut gaps are in the models)
      coat = 1.0;
      if (uPaint.w >= 0.0) { albedo = uPaint.rgb; metal = uPaint.w; rough = uPaint.w > 0.0 ? 0.3 : rough; }
      else if (inlaid) { albedo = uUnder.rgb; metal = uUnder.w; rough = 0.22; }
      // a metallic's flakes: a broad bright lobe over a quarter of the matt colour, which goes dark to the eye turned from the light. With these
      // our metallics' flop index is 11.5 to 13, the darkest reds and blues' 15 to 20; car metallics are reported at 11 to 12, over 22 the
      // most (US patents 9249330, 8361557, 10590280). It was 2 to 7, and 6.5 is where a paint is said to begin to look metallic
      if (metal >= 0.2) { metal = 1.0; rough = 0.45; }
      else metal = 0.0;
      if (uLivery > 0.5) {
        vec3 q = vec3(o.x, abs(o.y), o.z);
        // (a band slanting back across the bonnet goes straight down the side, as tape is laid: cut by one plane it swerved with each bulge
        // of a door, and looked peeled. 0.66 m: about where the bonnet turns over, a prior)
        vec3 qs = vec3(q.x, min(q.y, 0.66), q.z);
        for (int i = 0; i < 3; ++i) {
          if (uBandCol[i].w <= 0.0) continue;
          float at = dot(uBand[i].xyz, uBand[i].x != 0.0 ? qs : q) + uBand[i].w, w = max(fwidth(at), 1e-5);
          float in_ = clamp(at / w + 0.5, 0.0, 1.0) * clamp((uBandCol[i].w - at) / w + 0.5, 0.0, 1.0);
          if (o.x < uBandTop.x) in_ *= step(o.z, uBandTop.y);
          if (uLiveryPart > 0.5 && uLiveryPart < 1.5) in_ = i == 0 ? 1.0 : 0.0;
          albedo = mix(albedo, uBandCol[i].rgb, in_);
          metal *= 1.0 - in_;
        }
        // the picture, from the side the surface faces
        vec3 f = normalize(vObjN), af = abs(f);
        float tall = (1.47 - o.z) / 1.35, k = 1.0;  // (kLiveryFoot + kLiveryTall)
        vec2 uv, per;  // per: its share of the picture for a metre across and up
        vec3 dx = dFdx(o), dy = dFdy(o);
        vec2 gx, gy;
        if (af.y >= af.x && af.y >= af.z) {
          float s = o.y > 0.0 ? -1.0 : 1.0;
          uv = vec2(0.5 + s * o.x / 5.4, (o.y > 0.0 ? 0.0 : 0.25) + 0.25 * tall);
          gx = vec2(s * dx.x / 5.4, -0.25 * dx.z / 1.35); gy = vec2(s * dy.x / 5.4, -0.25 * dy.z / 1.35);
          k = step(0.0, tall) * step(tall, 1.0);
        } else if (af.z >= af.x) {
          uv = vec2(0.5 + o.x / 5.4, 0.5 + 0.25 * (0.5 - o.y / 2.1));
          gx = vec2(dx.x / 5.4, -0.25 * dx.y / 2.1); gy = vec2(dy.x / 5.4, -0.25 * dy.y / 2.1);
          k = step(0.0, f.z) * step(abs(o.y), 1.04);
        } else {
          uv = vec2(0.75 - 0.5 * o.y / 2.1, 0.75 + 0.25 * tall);
          gx = vec2(-0.5 * dx.y / 2.1, -0.25 * dx.z / 1.35); gy = vec2(-0.5 * dy.y / 2.1, -0.25 * dy.z / 1.35);
          k = step(f.x, 0.0) * step(0.0, tall) * step(tall, 1.0) * step(o.x, -0.5);  // (its tail, not every edge that looks back)
        }
        vec4 st = k * textureGrad(uLiveryTex, uv, gx, gy);
        albedo = albedo * (1.0 - st.a) + st.rgb;
        metal *= 1.0 - st.a;
        rough = mix(rough, 0.35, st.a);
        // a car that has raced: stones have chipped what meets the air, down to grey primer, most of all low on the nose; and rubber and
        // brake dust lie in a grey film behind each wheel. (Sizes, counts, strengths: priors)
        float meets = smoothstep(0.10, 0.75, f.x) * (1.0 - smoothstep(0.55, 1.05, o.z)) + 0.25 * smoothstep(0.06, 0.4, f.x);
        if (meets > 0.02) {
          vec2 cq = (af.x > af.z ? o.yz : o.yx) / 0.014;
          float wide = max(fwidth(cq.x), fwidth(cq.y));
          float chip = 0.13 * meets * 0.02;
          if (wide < 0.9) {  // (further off only their mean is left)
            vec2 cell = floor(cq);
            float h = hash(ivec2(cell) + 4096), h2 = hash(ivec2(cell) + 9001), size = 0.045 + 0.10 * h2 * h2 * h2;
            float off = length(cq - cell - 0.25 - 0.5 * vec2(h2, fract(h * 57.0))) / size;
            chip = mix(step(h, 0.13 * meets) * (1.0 - smoothstep(1.0 - min(wide / size, 0.9), 1.0 + wide / size, off)), chip, smoothstep(0.35, 0.9, wide));
          }
          albedo = mix(albedo, vec3(0.30, 0.29, 0.27), chip);
          metal *= 1.0 - chip;
          coat *= 1.0 - 0.9 * chip;
        }
        vec2 back = uGrime.xy - o.x;
        vec2 fan = smoothstep(0.15, 0.40, back) * (1.0 - smoothstep(0.5, 1.5, back)) * (1.0 - smoothstep(0.30 + 0.20 * back, 0.65 + 0.25 * back, vec2(o.z)));
        float film = 0.55 * max(fan.x, fan.y) * af.y * (0.45 + 0.9 * fbm(vec2(o.x * 1.6 + 0.6 * o.z, o.z * 7.0)));
        film *= 1.0 - 0.6 * max(uWet, uRain);
        albedo = mix(albedo, vec3(0.085, 0.080, 0.075), film);
        metal *= 1.0 - film;
        coat *= 1.0 - 0.7 * film;
        // and it has touched others: their tyres' rubber in long rubs down its sides, bumper corners scraped to the grey under the paint, on four in ten
        // of them strips of tape over a corner, and what the road throws up on its tail. (All of it: priors, after photographs of club racers)
        float its = fract(dot(uPaint.rgb, vec3(17.3, 31.7, 53.1)) + 3.7 * uBandCol[0].g + 5.3 * uBand[0].w), hand = o.y > 0.0 ? 1.0 : 0.0;
        vec2 sq = vec2(o.x, o.z) + 9.0 * vec2(its, its + 0.37 * hand);
        float px = max(length(dx), length(dy)), flank = smoothstep(0.75, 0.95, af.y) * smoothstep(0.26, 0.34, o.z) * (1.0 - smoothstep(0.62, 0.80, o.z));
        if (flank > 0.01) {
          float where = smoothstep(0.59, 0.65, fbm(sq * vec2(1.3, 4.5)) + 0.05 * (fract(its * 5.1 + 0.37 * hand) - 0.6));
          float fine = 1.0 - smoothstep(0.004, 0.014, px), lines = 0.4;
          if (fine > 0.0 && where > 0.0) {
            lines = smoothstep(0.50, 0.58, mix(0.54, vnoise(sq * vec2(1.7, 130.0)) * 0.5 + vnoise(sq * vec2(5.0, 47.0)) * 0.5, fine));
            lines *= mix(0.8, smoothstep(0.25, 0.45, vnoise(sq * vec2(70.0, 160.0))), fine);  // (it skips as it slides)
          }
          float rub = flank * where * (0.06 + 0.90 * lines);
          albedo = mix(albedo, vec3(0.035), 0.75 * rub);
          metal *= 1.0 - rub; coat *= 1.0 - 0.8 * rub;
        }
        // (a corner: past the wheels, low, where front or tail turns into the side)
        float past = max(o.x - uGrime.x, uGrime.y - o.x), turn_ = smoothstep(0.25, 0.55, af.x) * smoothstep(0.25, 0.55, af.y), low_ = smoothstep(0.24, 0.30, o.z) * (1.0 - smoothstep(0.46, 0.60, o.z));
        float corner = smoothstep(0.38, 0.50, past) * turn_ * low_;
        if (corner > 0.01) {
          vec2 cs = vec2(o.x - o.y, o.z) + 5.0 * vec2(its + 0.21 * hand, its);
          // (ragged: bare where the noise is over what is left of the corner's hold; scored along the way it slid)
          float n_ = 0.50 * fbm(cs * vec2(4.0, 9.0)) + 0.28 * vnoise(cs * vec2(9.0, 110.0)) + 0.22 * vnoise(cs * vec2(75.0, 90.0));
          float bare = smoothstep(0.0, 0.03, n_ - 1.0 + (0.34 + 0.15 * fract(its * 7.3 + 0.41 * hand + (past > o.x - uGrime.x ? 0.27 : 0.0))) * corner);  // (some corners hardly, some badly)
          albedo = mix(albedo, mix(vec3(0.25, 0.24, 0.23), vec3(0.07), smoothstep(0.45, 0.6, vnoise(cs * vec2(6.0, 170.0)))), 0.9 * bare);
          metal *= 1.0 - bare; coat *= 1.0 - bare;
        }
        {
          // paint flaked off in a few places, a hand's breadth at most, to grey primer and in the middle bare steel; and light scratches, most of them level
          // (one spot to some two thirds of a square metre, more on the tail: priors, after pair 04 of the third set)
          vec2 p2 = (af.y > max(af.x, af.z) ? o.xz : af.x > af.z ? o.yz + 7.0 : o.xy + 13.0) + 5.0 * its, g_ = p2 / 0.31, at_ = floor(g_);
          float h_ = hash(ivec2(at_) + 613), big = 0.012 + 0.045 * pow(fract(h_ * 83.0), 2.0);
          if (h_ < 0.13 + 0.12 * smoothstep(0.3, 0.8, -f.x)) {
            vec2 c_ = (g_ - at_ - 0.28 - 0.44 * vec2(fract(h_ * 47.0), fract(h_ * 129.0))) * 0.31;
            float d_ = length(c_ * vec2(0.8, 1.25)) - big * (0.15 + 1.7 * (0.7 * vnoise(p2 * 34.0) + 0.3 * vnoise(p2 * 90.0)));
            float gone_ = smoothstep(px, -px, d_), steel = smoothstep(px, -px, d_ + 0.35 * big);
            albedo = mix(albedo, mix(vec3(0.19, 0.175, 0.155), vec3(0.27, 0.255, 0.235), steel), gone_);
            metal = mix(metal, 0.5 * steel, gone_); rough = mix(rough, 0.5, gone_); coat *= 1.0 - gone_;
          }
          vec2 l_ = p2 / vec2(0.55, 0.12), i_ = floor(l_);
          float k_ = hash(ivec2(i_) + 2711);
          if (k_ < 0.16) {
            vec2 e_ = l_ - i_ - 0.5;
            float bow = 0.5 * (fract(k_ * 71.0) - 0.5) + 0.35 * (fract(k_ * 311.0) - 0.5) * e_.x * 2.0, w_ = 0.0007;
            float on_ = (1.0 - smoothstep(w_, w_ + px, abs(e_.y - bow) * 0.12)) * min(1.0, 2.0 * w_ / px) * step(abs(e_.x), 0.15 + 0.3 * fract(k_ * 557.0)) * smoothstep(0.35, 0.5, vnoise(p2 * vec2(45.0, 9.0)));
            albedo = mix(albedo, vec3(0.34, 0.34, 0.33), 0.7 * on_); coat *= 1.0 - on_;
          }
        }
        if (its < 0.4 && (o.y > 0.0) == (its < 0.2) && past > 0.3 && o.x > 0.0) {
          for (int i = 0; i < 2; ++i) {  // (five centimetres wide, torn off by hand)
            float a = (i == 0 ? 0.10 : 0.24) + its, ca = cos(a), sa = sin(a);
            vec2 q = vec2(o.x - uGrime.x - 0.52 + 0.5 * (abs(o.y) - 0.8), o.z - (i == 0 ? 0.56 : 0.47));
            q = vec2(ca * q.x + sa * q.y, ca * q.y - sa * q.x);
            float on = step(abs(q.y), 0.025) * step(abs(q.x) + 0.006 * vnoise(vec2(q.y * 400.0, float(i))), i == 0 ? 0.09 : 0.075) * step(0.35, af.y + 0.5 * af.x);
            float crease = vnoise(q * vec2(90.0, 35.0));
            albedo = mix(albedo, (its < 0.12 ? vec3(0.02) : vec3(0.34, 0.345, 0.35)) * (0.85 + 0.3 * crease), on);
            metal *= 1.0 - on; coat *= 1.0 - on; rough = mix(rough, 0.45, on);
          }
        }
        float tail = smoothstep(0.35, 0.8, -f.x) * (1.0 - smoothstep(0.35, 0.95, o.z)) * (0.35 + 0.65 * fbm(vec2(o.y * 2.2, o.z * 3.1) + its)) * (1.0 - 0.6 * max(uWet, uRain));
        albedo = mix(albedo, vec3(0.10, 0.095, 0.088), 0.45 * tail);
        metal *= 1.0 - 0.45 * tail; coat *= 1.0 - 0.5 * tail;
      }
      if (uTyrePaint.r > 0.0 && uUnlit < 0.5 && vCabin.x < 0.5) {
        // a single-seater's body comes apart in pieces: the nose off the tub, the engine cover behind the driver, the pods' tops. Shut lines 2 mm wide,
        // and quarter-turn fasteners every hand's breadth beside them (where they run: priors, after pair 02 of the third set)
        vec3 f = abs(normalize(vObjN));
        float pxJ = max(length(dFdx(o)), length(dFdy(o))), mid_ = step(abs(o.y), 0.36);
        float along = f.z > 0.6 ? o.y : o.z;
        for (int i = 0; i < 4; ++i) {
          float at = i == 0 ? o.x - 1.28 : i == 1 ? o.x + 0.47 + 0.35 * max(o.z - 0.55, 0.0) : i == 2 ? o.x - 0.18 : o.z - 0.475, here = i < 2 ? mid_ : i == 2 ? 1.0 - mid_ : (1.0 - mid_) * step(o.x, 0.18);
          if (i == 1) here *= step(0.45, o.z);
          float run = i == 3 ? o.x : along;
          if (here < 0.5 || abs(at) > 0.04 + pxJ) continue;
          float line_ = (1.0 - smoothstep(0.0010, 0.0014 + pxJ, abs(at))) * min(1.0, 0.0024 / pxJ);
          vec2 q = vec2(at + 0.016, (fract(run / 0.105) - 0.5) * 0.105);
          float r_ = length(q), fine = 1.0 - smoothstep(0.002, 0.006, pxJ), head = fine * (1.0 - smoothstep(0.0055, 0.0055 + pxJ, r_)), slot = head * step(abs(q.x + q.y), 0.0014), rim_ = fine * (1.0 - smoothstep(0.0008, 0.0008 + pxJ, abs(r_ - 0.0065)));
          albedo = mix(albedo, vec3(0.30, 0.30, 0.31), head); metal = mix(metal, 0.6, head);
          albedo *= (1.0 - 0.85 * line_) * (1.0 - 0.8 * slot) * (1.0 - 0.6 * rim_);
          coat *= (1.0 - 0.9 * line_) * (1.0 - 0.8 * head);
        }
      }
      if (uTyrePaint.r > 0.0 && uUnlit < 0.5 && o.x > 1.9 && abs(o.y) > 0.6 && abs(normalize(vObjN).y) > 0.7) {
        // the front wing's end plates: paint knocked off in flakes down to the carbon by kerbs and other cars' wheels, most of it low down and forward,
        // a brown edge round each (how much: a prior, after pair 02 of the third set)
        vec2 q = o.xz;
        float low = 1.0 - smoothstep(0.06, 0.30, o.z), pxE = max(length(dFdx(o)), length(dFdy(o)));
        float t_ = 0.60 * vnoise(q * 34.0 + 3.0) + 0.28 * vnoise(q * 95.0) + 0.12 * vnoise(q * 230.0), need = 0.83 - 0.10 * low - 0.04 * smoothstep(2.1, 2.5, o.x);
        float off_ = smoothstep(need - 6.0 * pxE, need + 0.01 + 6.0 * pxE, t_), edge_ = smoothstep(need - 0.05 - 6.0 * pxE, need, t_) - off_;
        albedo = mix(mix(albedo, vec3(0.30, 0.24, 0.17), 0.6 * clamp(edge_, 0.0, 1.0)), vec3(0.035, 0.034, 0.033), off_);
        coat *= 1.0 - 0.9 * off_;
      }
      // road grime: a film of dust on the sills and lower bumpers, thinning
      // upwards and patchy
      float grime = (1.0 - smoothstep(0.16, 0.45, o.z)) * (0.55 + 0.45 * vnoise(o.xz * 12.0 + o.y * 3.0));
      albedo = mix(albedo, vec3(0.21, 0.19, 0.16), 0.4 * grime);
      coat *= 1.0 - 0.55 * grime;
      coatRough = mix(0.08, 0.22, grime);  // (washed, not polished: what it mirrors is a little soft. A prior)
      if (max(uRain, uWet) > 0.02 && uUnlit < 0.5) beaded(o, normalize(vObjN), max(uRain, uWet), n, albedo, coatRough);
      // metallic flake in the base coat: tiny mirrors (~0.4 mm cells here,
      // 1 in 60 lit) glinting toward the sun; faded out where a pixel covers
      // many cells, so it does not shimmer at a distance
      float px = length(fwidth(o)) * 900.0;
      if (px < 2.5) {
        float hf = fract(sin(dot(floor(o * 900.0), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
        flake = step(0.983, hf) * (1.0 - smoothstep(0.6, 2.5, px)) * (1.0 - grime);
      }
    } else if (CAR && kind == 4) {
      // carbon under clear lacquer (its weave is the detail texture); raw
      // carbon (a floor's: rough) has none
      coat = 0.40 * (1.0 - smoothstep(0.42, 0.62, rough));
      coatRough = 0.18;
      if ((uLivery > 0.5 || uTyrePaint.r > 0.0) && coat > 0.2 && (vCabin.x < 0.5 || uTyrePaint.r > 0.0) && uUnlit < 0.5) {
        // a raced car's wings: lacquer polished to a mirror, its leading edges peppered by stones and dust lying in what is left of the rubber
        // it has driven through (priors, after pair 02 of the third set, where ours looked like blue cloth)
        vec3 f = normalize(vObjN);
        float pxC = max(length(dFdx(o)), length(dFdy(o))), lead = 0.25 + 0.75 * smoothstep(0.05, 0.6, f.x);
        vec2 cq = (abs(f.z) > 0.5 ? o.xy : o.yz) / 0.011, cell = floor(cq);
        float h = hash(ivec2(cell) + 7001), size = 0.03 + 0.09 * pow(fract(h * 91.0), 3.0);
        float chip = 0.7 * step(h, 0.16 * lead * smoothstep(0.42, 0.66, fbm(cq / 9.0))) * (1.0 - smoothstep(size, size + pxC / 0.011, length(cq - cell - 0.3 - 0.4 * vec2(fract(h * 57.0), fract(h * 131.0))))) * (1.0 - smoothstep(0.003, 0.010, pxC));
        float dusty = 0.04 + 0.14 * smoothstep(0.42, 0.70, fbm(o.xy * vec2(4.0, 3.0) + o.z * 5.0));
        // (a front wing runs in the dust the cars ahead throw up: its upper faces are filmed grey, streaked along the flow. A prior)
        dusty += step(1.5, o.x) * smoothstep(0.2, 0.8, f.z) * (0.30 + 0.30 * smoothstep(0.35, 0.70, fbm(vec2(o.x * 2.5, o.y * 16.0)) * 0.6 + 0.4 * fbm(o.xy * 5.0)));
        coat = 0.85; coatRough = 0.10 + 0.25 * dusty;
        // twill seen close: 2.5 mm tows, each a bundle of fibres that shines square to its own way, so that those lying one way are
        // light where the others are dark (the light taken from above; the shares: priors)
        float fine = 1.0 - smoothstep(0.0005, 0.0016, pxC);
        if (fine > 0.0) {
          vec3 af = abs(f), T1 = af.x > max(af.y, af.z) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), T2 = af.z > max(af.x, af.y) ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
          vec2 tq = vec2(dot(o, T1), dot(o, T2)) / 0.0025, tc = floor(tq), tf = fract(tq);
          bool warp = mod(tc.x + tc.y, 4.0) < 2.0;
          float lens = sin(3.14159 * (warp ? tf.y : tf.x));
          albedo = mix(albedo, mix(vec3(0.022, 0.022, 0.023) * (warp ? 3.6 : 0.9) * (0.35 + 0.75 * lens), vec3(0.150, 0.145, 0.136), dusty), fine * (1.0 - chip));
        }
        albedo = mix(mix(albedo * vec3(0.62, 0.60, 0.52), vec3(0.150, 0.145, 0.136), dusty), vec3(0.20, 0.19, 0.18), chip);
        coat *= (1.0 - 0.8 * chip) * (1.0 - 0.8 * dusty);
      }
    } else if (CAR && kind == 0 && uLivery > 0.5 && uUnlit < 0.5 && metal > 0.9 && rough > 0.12 && rough < 0.2 && vCabin.x < 0.5 && min(albedo.r, albedo.b) > 0.4) {
      // (under 0.12 are mirrors' glass and lamps' bowls. An exhaust: 0.15 to 0.18, low down behind the rear wheels)
      float pipe = step(0.145, rough) * step(o.x, uGrime.y - 0.2) * step(o.z, 0.37);
      // chrome on a car that has raced: rippled by years of knocks, pitted in patches with brown rings where rust has come through, scored along
      // its length, dull with dust low down (depths, counts: priors, after pair 04 of the third set)
      float pxC = max(length(dFdx(o)), length(dFdy(o)));
      vec2 q = abs(normalize(vObjN).y) > 0.7 ? o.xz : o.yz;
      vec2 wave = vec2(vnoise(q * vec2(9.0, 13.0)) - vnoise(q * vec2(9.0, 13.0) + vec2(0.45, 0.0)), vnoise(q * vec2(9.0, 13.0)) - vnoise(q * vec2(9.0, 13.0) + vec2(0.0, 0.45)));
      n = normalize(n + 0.16 * (wave.x * normalize(cross(vec3(0.0, 0.0, 1.0), n) + vec3(1e-5)) + vec3(0.0, 0.0, wave.y)));
      vec2 cq = q / 0.009, cell = floor(cq);
      float h = hash(ivec2(cell) + 5003), size = 0.03 + 0.14 * pow(fract(h * 91.0), 4.0), sick = smoothstep(0.50, 0.74, fbm(q * vec2(4.0, 9.0) + 3.0)) * smoothstep(0.30, 0.62, vnoise(q * 31.0));
      float r_ = length(cq - cell - 0.3 - 0.4 * vec2(fract(h * 57.0), fract(h * 131.0))), some = step(h, 0.012 + 0.45 * sick), aw = pxC / 0.009, fine = 1.0 - smoothstep(0.003, 0.010, pxC);
      float pit = mix(0.015 * (0.03 + 0.45 * sick), some * (1.0 - smoothstep(size, size + aw, r_)), fine), ring = some * fine * (1.0 - smoothstep(size, 2.4 * size + aw, r_));
      float scored = fine * smoothstep(0.66, 0.74, vnoise(q * vec2(2.0, 260.0)) * 0.5 + vnoise(q * vec2(7.0, 90.0)) * 0.5);
      float dust = 0.10 + 0.45 * (1.0 - smoothstep(0.26, 0.50, o.z)) * (0.4 + 0.6 * vnoise(q * vec2(6.0, 14.0)));
      rough = mix(rough, 0.34, clamp(0.35 * sick + 0.6 * scored + 0.5 * dust, 0.0, 1.0));
      albedo = mix(albedo, vec3(0.34, 0.26, 0.18), 0.40 * ring + 0.22 * sick);
      albedo = mix(albedo, vec3(0.20, 0.18, 0.15), 0.55 * dust); metal *= 1.0 - 0.55 * dust;
      // (exhaust tips: blued and browned by the heat, sooty)
      albedo = mix(albedo, mix(vec3(0.20, 0.15, 0.11), vec3(0.07, 0.065, 0.06), 0.8 * vnoise(q * 45.0)), 0.75 * pipe); rough = mix(rough, 0.38, pipe);
      albedo = mix(albedo, vec3(0.085, 0.052, 0.034), 0.8 * pit); metal *= 1.0 - 0.8 * pit; rough = mix(rough, 0.8, pit);
    } else if (CAR && uWoodRim > 1.5 && kind == 28) {
      // the single-seater's wheel: shift lights in dark sockets, scales printed round the knobs, paper labels written by hand (priors, after pair 01)
      metal = 0.0; rough = 0.55;
      vec2 knob = vec2(abs(o.y) - 0.0335, o.z + 0.0330), tag = vec2(abs(o.y) - 0.0600, o.z - 0.0170);
      if (o.z > 0.048) {
        float on_ = length(vec2(mod(o.y + 0.00675, 0.0135) - 0.00675, o.z - 0.0525));
        albedo = mix(vec3(0.012), 0.10 + 0.25 * vCol, smoothstep(0.0032, 0.0027, on_)); rough = 0.25;
      } else if (abs(tag.x) < 0.0055 && abs(tag.y) < 0.0135) {
        vec2 q = vec2(tag.x * sign(o.y) / 0.0100, tag.y / 0.0052);
        float row = floor(q.y), px = length(fwidth(o)), pen = abs(fract(q.y) - 0.5 - 0.55 * (vnoise(vec2(q.x * 9.0 + 31.0 * row, sign(o.y) * 7.0)) - 0.5));
        albedo = vec3(0.56, 0.52, 0.42) * (0.75 + 0.35 * fbm(o.yz * 180.0));
        albedo *= 1.0 - 0.85 * smoothstep(0.09, 0.04, pen) * step(abs(q.x), 0.40) * step(0.25, vnoise(vec2(q.x * 6.0, row * 5.0 + 3.0))) * (1.0 - smoothstep(0.0003, 0.0009, px));
        albedo *= 1.0 - 0.5 * smoothstep(0.06, 0.02, abs(fract(q.y + 0.0) - 0.0));
        rough = 0.9;
      } else if (length(knob) > 0.0126 && length(knob) < 0.0175) {
        float turn_ = atan(knob.x, knob.y) * 12.0 / 6.2831853, r_ = length(knob);
        float tick = smoothstep(0.10, 0.05, abs(fract(turn_ + 0.5) - 0.5)) * step(0.0148, r_);
        albedo = (o.y > 0.0 ? vec3(0.55, 0.55, 0.52) : vec3(0.60, 0.44, 0.04)) * (0.8 + 0.25 * vnoise(o.yz * 900.0));
        albedo = mix(albedo, turn_ > 1.5 && turn_ < 4.5 ? vec3(0.45, 0.03, 0.02) : vec3(0.02), tick);
      }
    } else if (CAR && uGlove > 0.5 && kind == 17) {
      // pale suede, blackened where it holds the rim, with a seam along each side (its shade and dirt: priors, after pair 01 of the third set)
      float held = smoothstep(0.35, 0.62, 0.6 * fbm(o.xz * 26.0 + 3.0 * o.y) + 0.4 * vnoise(o.yz * 60.0));
      // (and grimed all over in blots, darkest at the finger ends and in the creases; its nap brushed lighter and darker)
      float grimed = smoothstep(0.34, 0.66, 0.65 * fbm(o.yz * 24.0 + 17.0 * o.x) + 0.35 * fbm(o.xz * 110.0)), nap = vnoise(vec2(dot(o, vec3(70.0, 40.0, 0.0)), o.z * 160.0));
      albedo = mix(vec3(0.40, 0.355, 0.285), vec3(0.10, 0.085, 0.068), clamp(0.75 * held + 0.65 * grimed, 0.0, 0.88)) * (0.70 + 0.3 * vnoise(o.xy * 220.0) + 0.3 * nap);
      // sewn from pieces: a seam from the crook of the thumb to the cuff, the back's leather a shade darker over the knuckles, a seam across
      // under it (the hand's own axes: make_driver.py's _U, _R, _V; where the pieces meet and how dark: priors, after the same picture)
      vec3 h = vec3(o.x, uGlove > 1.5 ? -o.y : o.y, o.z) - vec3(-0.0167, 0.0291, -0.0277);
      vec3 hand_ = vec3(dot(h, vec3(0.6784, 0.4701, 0.5646)), dot(h, vec3(-0.6302, -0.0228, 0.7761)), dot(h, vec3(0.3778, -0.8823, 0.2808)));
      float side_ = hand_.z - 0.002 - 0.10 * (hand_.x + 0.03), soft_ = max(fwidth(side_), 0.0004), backs = smoothstep(soft_, -soft_, side_), over_ = hand_.x + 0.034 + 0.15 * hand_.y;
      float knuckles = backs * smoothstep(-0.0004, 0.0004, over_) * step(hand_.x, 0.012);
      albedo = mix(albedo, albedo * vec3(0.42, 0.41, 0.42), knuckles * smoothstep(0.0, 0.0016, abs(side_)));
      float s1 = abs(side_) / 0.0012, s2 = backs > 0.5 ? abs(over_) / 0.0012 : 9.0, on_ = min(s1, s2);
      albedo *= 1.0 + 0.22 * exp(-on_ * on_ * 2.0) - 0.50 * exp(-pow((on_ - 1.6) / 0.6, 2.0));
      rough = 0.92; metal = 0.0;
    } else if (CAR && kind == 27) {
      // lacquered fittings (calipers, badges): colour under a clear coat
      coat = 1.0;
    } else if (CAR && (kind == 14 || kind == 15)) {
      // tail lamp: a smooth outer lens over moulded prisms (rows 9 mm, flutes
      // 6 mm), which break up the light behind it
      vec2 q = vec2(abs(o.y) / 0.006, o.z / 0.009);
      float px2 = max(fwidth(q.x), fwidth(q.y));
      vec2 fq = abs(fract(q) - 0.5) * 2.0;
      float prism = mix(0.55 + 0.75 * (1.0 - fq.x) * (0.45 + 0.55 * fq.y), 0.86, smoothstep(0.2, 0.6, px2));
      prism = kind == 14 ? mix(1.0, prism, 0.3) : prism;  // (a clear outer cover: the flutes are faint. All of it looked like a diffuser stuck on)
      albedo *= prism; lens = prism;
      if (kind == 14 && vUv.x > 2.5) {
        // a lamp moulded in sections (vUv: a point's own place along it, outwards, and up it, 4 the middle; round ones 12, one section;
        // buildModel): red over the tail and stop lamps, amber outside over the turn signal, and a reflex reflector along the foot, all
        // under ribs; behind each a bowl with one lamp in it. Where they divide, and how deep and dark they are: priors, after photographs
        bool round_ = vUv.x > 8.0;
        vec2 b = vUv - (round_ ? 12.0 : 4.0), wb = max(fwidth(b), vec2(1e-4));
        vec3 no = normalize(vObjN), vo = normalize(transpose(mat3(uModel)) * (uEye - vWorld));
        float turn = 0.0, reflex = 0.0, edge = 0.0;
        vec2 in_ = b;  // the place in its own section, -1 to 1
        if (!round_) {
          float foot = -0.52;
          reflex = smoothstep(foot + wb.y, foot - wb.y, b.y);
          turn = (1.0 - reflex) * smoothstep(0.42 - wb.x, 0.42 + wb.x, b.x);
          edge = max(smoothstep(0.05 + wb.y, 0.03, abs(b.y - foot)), (1.0 - reflex) * smoothstep(0.014 + wb.x, 0.008, abs(b.x - 0.42)));
          float x0 = turn > 0.5 ? 0.42 : -1.0, x1 = turn > 0.5 ? 1.0 : 0.42;
          in_ = vec2((2.0 * b.x - x0 - x1) / (x1 - x0), (2.0 * b.y - foot - 1.0) / (1.0 - foot));
        }
        // the ribs, 7 mm apart, lying along it: each a small lens, bright below its crest
        float rib = o.z / 0.007, wr = fwidth(rib), ribs = mix(0.80 + 0.40 * abs(fract(rib) - 0.5) * 2.0, 1.0, smoothstep(0.25, 0.7, wr));
        // the bowl, seen through the plastic some way in: it turns what is behind the car upside down, so the sky shines in its lower half
        vec2 deep = in_ - vec2(0.0, 0.5 * vo.z);
        float bowl = mix(1.0, 0.42, smoothstep(-0.55, 0.65, deep.y)) * (1.0 - 0.45 * smoothstep(0.6, 1.0, max(abs(in_.x), abs(in_.y))));
        float grain_ = mix(0.6 + 0.8 * vnoise(floor(vec2(o.y + o.x, o.z) / 0.003)), 1.0, smoothstep(0.3, 0.8, fwidth(o.z) / 0.003));
        vec3 red = vec3(0.30, 0.010, 0.012), amber = vec3(0.62, 0.17, 0.012);
        albedo = mix(mix(red, amber, turn) * bowl * ribs, red * 0.8 * grain_, reflex);
        albedo *= 1.0 - 0.85 * edge;
        lens = (0.16 + 3.6 * exp(-4.5 * dot(in_ * vec2(1.0, 0.7), in_ * vec2(1.0, 0.7)))) * ribs * (1.0 - turn) * (1.0 - reflex) * (1.0 - edge);
        metal = 0.0;
      } else if (kind == 14) {
        // behind it, 45 mm deep, a row of reflector bowls (58 x 50 mm) with a lamp in each, seen through the plastic (n 1.5)
        vec3 no = normalize(vObjN), vo = normalize(transpose(mat3(uModel)) * (uEye - vWorld));
        bool back = abs(no.x) > abs(no.y);
        vec3 tu = back ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        vec2 slant = vec2(dot(vo - no * dot(vo, no), tu), vo.z - no.z * dot(vo, no)) / 1.5;
        vec2 cell = (vec2(back ? abs(o.y) : o.x, o.z) - vec2(back && o.y < 0.0 ? -slant.x : slant.x, slant.y) * 0.045 / sqrt(max(1.0 - dot(slant, slant), 0.3))) / vec2(0.058, 0.050);
        vec2 b = fract(cell) - 0.5;
        float r2 = dot(b, b) * 4.0, far = smoothstep(0.25, 0.7, max(fwidth(o.y) + fwidth(o.x), fwidth(o.z)) / 0.05);
        // a bowl shows the sky in its lower half and the road in its upper; between bowls the housing is dark
        float bowl = mix(0.09, (0.85 - 0.9 * b.y) * (0.75 + 0.5 * r2), 1.0 - smoothstep(0.85, 1.1, r2));
        albedo *= mix(bowl, 0.52, far);
        // (amber is a turn signal, and reflectors have no lamp: dark, both. buildModel marks a reflector by its metalness)
        if (vCol.g > 0.1 * vCol.r || vUv.x > 0.5) lens = 0.0;
        if (vCol.g > 0.1 * vCol.r) {
          // a turn signal's own lens: upright flutes 7 mm apart, counted round the corner it wraps, each darker to one side, over one bowl that shows sky low and road high
          float at_ = (abs(o.y) - o.x) / 0.007, wf = fwidth(at_);
          float flute = mix(0.55 + 0.75 * fract(at_) , 0.92, smoothstep(0.3, 0.8, wf));
          albedo = vec3(0.80, 0.27, 0.015) * flute * mix(0.75, 0.32, smoothstep(-0.4, 0.5, slant.y + 0.35 * sin(6.2831853 * fract(at_)) * (1.0 - smoothstep(0.3, 0.8, wf))));
        }
        metal = 0.0;
        lens *= mix(0.35 + 3.2 * exp(-r2 * 7.0) + 0.6 * exp(-r2 * 1.5), 1.05, far);  // (about 1 on the whole)
      }
      rough = 0.35; coat = 1.0; coatRough = 0.04;
    } else if (CAR && vUv.x > 2.5 && (kind == 13 || kind == 5 || kind == 0)) {
      // a headlamp (vUv: a point's own place across and up its lamp, 4 the middle; buildModel). 13: a clear lens that bulges, dark but
      // for what it mirrors and the lamp deep in it; else the bowl round it, hollow, which shows what is before the car upside down
      // (how far they curve, and their darkness: priors)
      vec2 b = vUv - 4.0;
      // (a wide one is a row of bowls 11 cm across, one to a lamp: the hatch's spacing)
      if (vUv.x > 15.0) b.x = 2.0 * fract((vUv.x - 20.0) / 1.1 - 2.955) - 1.0;
      float r2 = min(dot(b, b), 1.4);
      // (the lamp stands some 4 cm behind its cover, so it slides across as one walks past: a prior)
      vec3 vo = normalize(transpose(mat3(uModel)) * (uEye - vWorld));
      vec2 deep = b - vec2(vo.y, vo.z) / max(vo.x, 0.35) * 0.55;
      float d2 = min(dot(deep, deep), 1.6);
      cover = 1.0;
      vec3 across = normalize(mat3(uModel) * vec3(0.0, 1.0, 0.0)), up_ = normalize(mat3(uModel) * vec3(0.0, 0.0, 1.0));
      n = normalize(n + (kind == 13 ? 0.75 : -0.65) * (across * b.x + up_ * b.y));
      metal = kind == 13 ? 0.0 : 1.0; rough = kind == 13 ? 0.05 : 0.10; coat = 0.0;
      albedo = kind == 13 ? vec3(mix(0.03, 0.16, smoothstep(0.45, 0.95, d2))) : vec3(0.80, 0.81, 0.82) * mix(0.75, 0.40, smoothstep(0.9, 0.1, r2)) * (0.72 - 0.38 * clamp(b.y, -1.0, 1.0));  // (it sees its own housing too, more of it above)
      lens = 0.06 + 2.6 * exp(-4.5 * d2);
    } else if (CAR && kind == 1 && vUv.x > 2.5) {
      // a fog lamp: a bright bowl behind fluted glass (vUv: its own place across and up, 4 the middle; buildModel). The bowl turns what
      // is before the car upside down: the sky in its lower half, the road above. The bulb's cap in the middle
      vec2 b = vUv - 4.0;
      float r2 = dot(b, b), px2 = fwidth(o.y) / 0.007;
      float flute = mix(sin(o.y * 897.6) * 0.5, 0.0, smoothstep(0.25, 0.6, px2));
      float bowl = mix(0.62, 0.13, smoothstep(-0.35, 0.40, b.y + 0.22 * flute)) * (1.0 - 0.55 * smoothstep(0.55, 1.0, r2));
      float cap = 1.0 - smoothstep(0.05, 0.075, r2);
      albedo = vec3(0.98, 1.0, 1.0) * mix(bowl, 0.10 + 0.35 * step(b.y, -0.08), cap) * (0.9 + 0.2 * flute);
      lens = 0.25 + 2.6 * exp(-r2 * 5.0);
      metal = 0.0; rough = 0.3; coat = 1.0; coatRough = 0.03;
    } else if (CAR && kind == 5) {
      // alloy: fine circular brushing round the hub
      float r = length(o.xz);
      albedo *= 0.92 + 0.08 * vnoise(vec2(r * 900.0, 0.0));
      // (road wheels are painted or turned and then lacquered: the paint's own flakes, and over them a skin that mirrors sharply.
      // Taken as a metallic paint's; that every wheel here is finished so is a prior)
      if (metal > 0.5 && uUnlit < 0.5) { metal = 1.0; rough = max(rough, 0.40); coat = 1.0; coatRough = 0.06; }
      if (uUnlit < 0.5) {
        // brake dust, baked on and brown grey, thickest in the corners and toward the hub: without it a black wheel gave back nothing but what
        // it mirrored, 0.3 as much as the wheels in the pictures 04, 08 and 09 (how much there is, and its colour: priors)
        float dusty = min(0.20 + 0.34 * vnoise(o.xz * 21.0 + 7.0) + 0.25 * (1.0 - vOcc) + 0.30 * step(0.3, uLivery), 0.92) *  // (far more on a car that races)
                      (1.0 - 0.6 * max(uWet, uRain));
        albedo = mix(albedo, vec3(0.172, 0.158, 0.138), dusty);
        metal *= 1.0 - dusty; coat *= 1.0 - 0.6 * dusty; coatRough = mix(coatRough, 0.35, dusty);
      }
    } else if (CAR && kind == 6) {
      // grille: honeycomb mesh, the holes dark
      vec2 q = vec2(o.y, o.z) / 0.012;
      q.x += mod(floor(q.y), 2.0) * 0.5;
      vec2 f = fract(q) - 0.5;
      float hole = 1.0 - smoothstep(0.28, 0.36, max(abs(f.x), abs(f.y) * 1.2));
      albedo = mix(albedo * 2.5, vec3(0.005), hole);
      metal = mix(0.6, 0.0, hole);
    } else if (kind == 9) {
      // architectural precast concrete: triplanar detail map + 3 m panel seams + rain streaks
      vec2 ar;
      worldTriplanar(3.0, 2.8, vWorld, n, ar, n);
      albedo *= ar.x;
      rough = clamp(rough * ar.y, 0.55, 0.98);
      vec3 tng = normalize(cross(n, vec3(0.0, 0.0, 1.0)) + vec3(1e-5));
      float u = dot(vWorld, tng);
      float vert = 1.0 - abs(n.z);
      float jx = 1.0 - smoothstep(0.0, 0.035, abs(fract(u / 3.0) - 0.5) - 0.465);
      float jz = 1.0 - smoothstep(0.0, 0.035, abs(fract(vWorld.z / 3.0) - 0.5) - 0.465);
      albedo *= 1.0 - 0.24 * max(jx, jz) * vert;
      albedo *= (0.86 + 0.26 * fbm(vec2(u, vWorld.z) * 0.45));
      albedo *= 1.0 - 0.22 * vert * vnoise(vec2(u * 2.6, 0.5)) * (1.0 - smoothstep(0.0, 3.5, vWorld.z - floor(vWorld.z / 100.0) * 100.0));
      metal = 0.0;
    } else if (!CAR && kind == 22) {
      // bark: birch gets dark horizontal lenticels; conifer/broadleaf gets furrowed w_bark detail map
      if (albedo.r > 0.55 && albedo.g > 0.55) {
        float lent = smoothstep(0.76, 0.86, vnoise(vec2(vWorld.x * 3.0 + vWorld.y * 3.0, vWorld.z * 14.0)));
        float band = smoothstep(0.84, 0.92, vnoise(vec2(vWorld.z * 3.5, vWorld.x + vWorld.y)));
        albedo = mix(albedo, vec3(0.11, 0.10, 0.09), max(lent * 0.72, band * 0.55));
        rough = 0.90;
      } else {
        vec2 ar;
        worldTriplanar(6.0, 1.25, vWorld, n, ar, n);
        albedo *= ar.x * (0.88 + 0.24 * vnoise(vWorld.xy * 0.8 + vWorld.z * 0.4));
        rough = clamp(0.92 * ar.y, 0.78, 1.0);
      }
      metal = 0.0;
    } else if (!CAR && kind == 23) {
      // dressed stone / architectural render blocks
      vec2 ar;
      worldTriplanar(4.0, 3.2, vWorld, n, ar, n);
      albedo *= ar.x * (0.88 + 0.22 * fbm(vWorld.xy * 0.18 + vWorld.z * 0.12));
      rough = clamp(rough * ar.y, 0.62, 0.98);
      metal = 0.0;
    } else if (!CAR && kind == 24) {
      if (abs(n.z) < 0.5) {
        vec3 along = normalize(cross(vec3(0.0, 0.0, 1.0), n));
        vec2 w = vec2(dot(vWorld, along), vWorld.z), lie;
        albedo = brickwork(w, max(fwidth(w.x), fwidth(w.y)), albedo * vec3(1.05, 1.25, 1.25), lie) * (0.86 + 0.26 * fbm(vWorld.xy * 0.35 + vWorld.z * 0.22));
        n = normalize(n + 0.45 * (lie.x * along + vec3(0.0, 0.0, lie.y)));
      } else {
        // a ledge's top and underside: the same brick, sooty, its joints blurred in (they had the bare base colour, and glowed orange. A prior)
        albedo = mix(vec3(dot(albedo, vec3(0.30, 0.59, 0.11))), albedo, 0.55) * (0.50 + 0.24 * fbm(vWorld.xy * 1.7));
      }
      rough = 0.92;
      metal = 0.0;
    }
    // a street's walls are never clean: rain runs down from each ledge and sill, soot stays where it is sheltered, and
    // the pavement splashes the foot of the wall (strengths: priors, after photographs)
    if (!CAR && uTrackKind == 1 && (kind == 9 || kind == 23 || kind == 24) && abs(n.z) < 0.5) {
      float u = dot(vWorld.xy, vec2(-n.y, n.x));
      float pxw = max(fwidth(u), 1e-3);
      float runs = mix(smoothstep(0.52, 0.80, vnoise(vec2(u * 3.1, vWorld.z * 0.10)) * 0.65 + vnoise(vec2(u * 9.0, vWorld.z * 0.22)) * 0.35), 0.18, smoothstep(0.08, 0.4, pxw));
      float soot = smoothstep(0.40, 0.72, fbm(vec2(u * 0.16, vWorld.z * 0.13) + 7.0));
      albedo *= 1.0 - 0.42 * runs - 0.26 * soot;
      albedo *= mix(vec3(1.0), vec3(1.06, 0.97, 0.86), soot);
      albedo *= 1.0 - 0.35 * (1.0 - smoothstep(0.2, 1.6, vWorld.z + 0.5 * vnoise(vec2(u * 1.7, 3.0))));
    } else if (!CAR && uTrackKind == 1 && (kind == 23 || kind == 24) && n.z > 0.9 && vWorld.z > 8.0) {
      // a flat roof: grey mineral felt in strips a metre wide, stained where water stands
      float strip = floor(vWorld.x);
      albedo = vec3(0.17, 0.17, 0.175) * (0.88 + 0.2 * hash(ivec2(int(strip), 5))) * (0.75 + 0.5 * fbm(vWorld.xy * 0.35));
      albedo *= 1.0 - 0.3 * (1.0 - smoothstep(0.02, 0.05, abs(fract(vWorld.x) - 0.5) - 0.44));
      rough = 0.9;
    } else if (kind == 25) {
      // ribbed / corrugated architectural metal cladding & doors
      vec2 ar;
      vec3 flat_ = n;
      worldTriplanar(5.0, 2.2, vWorld, n, ar, n);
      // a rib's edge, some 2 cm, is lost in a pixel wider than that: its mirrored sky then came and went in rings. It is
      // a rougher flat sheet by then
      float lost = smoothstep(0.012, 0.05, max(length(dFdx(vWorld)), length(dFdy(vWorld))));
      n = normalize(mix(n, flat_, lost));
      albedo *= ar.x * (0.92 + 0.14 * fbm(vWorld.xy * 0.15 + vWorld.z * 0.15));
      rough = clamp(rough * ar.y + 0.2 * lost, 0.28, 0.85);
    } else if (!CAR && kind == 26) {
      // glazing: aluminium frames, and behind the glass a room each 3 m, seen in depth (the ray is followed to its
      // walls: van Dongen, "Interior Mapping", 2008). vUv: metres along the wall, storeys up
      vec3 v = normalize(uEye - vWorld);
      if (abs(n.z) < 0.5) {
        vec3 tng = normalize(cross(n, vec3(0.0, 0.0, 1.0)));
        float sunHere = dot(n, sunDir) > 0.0 ? shadow() : 0.0;  // (once: it was looked up for each thing it lights)
        const float roomW = 3.0, roomH = 3.3;
        bool works = vUv.y > 32.0;
        float u = vUv.x / roomW, s = vUv.y - (works ? 64.0 : 0.0);
        vec2 px = vec2(fwidth(u) * roomW, fwidth(s) * roomH);
        float far = smoothstep(0.25, 1.1, max(px.x, px.y));
        // frames 6 cm wide every 1.5 m, and a transom at three quarters of the storey's height
        float fu = abs(fract(2.0 * u) - 0.5) * 1.5, tz = abs(fract(s) - 0.74) * roomH;
        float bars = max(smoothstep(0.72 - px.x, 0.72 + px.x, fu), 1.0 - smoothstep(0.03 - px.y, 0.03 + px.y, tz));
        bars = mix(bars, 0.09, smoothstep(0.10, 0.5, max(px.x, px.y)));
        if (works && s >= 1.0) {
          // a brick works' windows: steel, three small panes to a light and four up, bars 25 mm wide, each light's own frame 6 cm (priors, after pair
          // 05 of the third set)
          vec2 g = abs(fract(vec2(6.0 * u, 7.0 * fract(s))) - 0.5) * vec2(0.5, roomH / 7.0);
          float fine_ = max(smoothstep(0.2375 - px.x, 0.2375 + px.x, g.x), smoothstep(roomH / 14.0 - 0.0125 - px.y, roomH / 14.0 - 0.0125 + px.y, g.y));
          bars = max(bars, mix(fine_, 0.10, smoothstep(0.03, 0.14, max(px.x, px.y))));
        }
        ivec2 room = ivec2(int(floor(u)), int(floor(s)));
        float h1 = hash(room), h2 = hash(room + ivec2(17, 31)), h3 = hash(room + ivec2(71, 5)), h4 = hash(room + ivec2(13, 97));
        bool shop = s < 1.0;
        vec3 frameTone = works ? vec3(0.055, 0.058, 0.060) : vec3(0.16, 0.165, 0.17);
        // the ray, from the glass inwards: x along, y up, z in
        vec3 d = vec3(-dot(v, tng), -v.z, max(dot(v, n), 0.05)), p = vec3(fract(u) * roomW, fract(s) * roomH, 0.0);
        float deep = shop ? 7.0 : 4.5;
        vec3 t3 = vec3(d.x > 0.0 ? (roomW - p.x) / d.x : p.x / max(-d.x, 1e-4), d.y > 0.0 ? (roomH - p.y) / d.y : p.y / max(-d.y, 1e-4), deep / d.z);
        float tm = min(t3.x, min(t3.y, t3.z));
        vec3 q = p + d * tm;
        vec3 wall = mix(vec3(0.62, 0.60, 0.55), h2 < 0.3 ? vec3(0.42, 0.47, 0.50) : h2 < 0.55 ? vec3(0.60, 0.48, 0.34) : vec3(0.66, 0.65, 0.62), 0.7);
        vec3 inside;
        if (tm == t3.z) {  // the back wall: a door or a picture on it
          vec2 c = q.xy - vec2(0.7 + 1.6 * h3, h4 < 0.5 ? 1.0 : 1.6);
          bool thing = h4 < 0.5 ? abs(c.x) < 0.42 && c.y < 1.05 : abs(c.x) < 0.5 && abs(c.y) < 0.35;
          inside = thing ? (h4 < 0.5 ? vec3(0.22, 0.14, 0.08) : vec3(0.15 + 0.4 * h1, 0.2, 0.45 - 0.3 * h1)) : wall;
        } else if (tm == t3.x) inside = wall * 0.85;
        else inside = d.y > 0.0 ? vec3(0.72) : mix(vec3(0.16, 0.12, 0.09), vec3(0.20, 0.21, 0.23), step(0.5, h3));
        // furniture: dark shapes below the sill's height, half way in
        float tf = (0.35 + 0.3 * h2) * deep / d.z;
        vec3 qf = p + d * tf;
        if (tf < tm && qf.y > 0.0 && qf.y < (qf.x < 0.9 + 1.2 * h3 ? 0.74 : 1.15 * step(0.4, h1)) && abs(qf.x - 1.5) < 1.2) { inside = vec3(0.10, 0.085, 0.07) * (0.6 + h3); q = qf; }
        // the day comes in at the window and falls off across the room; after dark some rooms have their lights on,
        // 150 to 400 lux, warm or cool (shares and levels: priors)
        vec3 dayIn = (skyAmbient(n) * 0.55 + 0.30 * uSunCol * max(dot(n, sunDir), 0.0)) * 0.20 / (1.0 + 0.45 * q.z * q.z);
        // (a fifth of what falls on the wall just inside the glass, 0.02 of it at the back: rooms average 0.02 to 0.05 of the light outdoors, the
        // daylight factor that BS 8206-2 asks for. At 0.55 and 0.10 every window was a pale tan panel by day, where real ones are dark and mirror)
        float night = 1.0 - smoothstep(0.004, 0.05, uSkyLevelF);
        bool lit = h4 * 0.999 < (shop ? 0.8 : 0.38);
        // (a shop's are on by day too)
        vec3 lamp = (lit ? (shop ? 1.0 : night) : 0.0) * mix(vec3(1.25, 0.95, 0.60), vec3(0.95, 1.0, 1.05), step(0.55, h1)) * (0.85 / 1.01e5) * (150.0 + 250.0 * h3) * (shop ? 3.0 : 1.0);
        float shutter = 0.0;
        bool goods = false;
        if (shop && uTrackKind == 1) {
          // a street's shops, one a bay: a painted riser under the glass, a door, goods in the window, some shut for the race
          float su = fract(vUv.x / 6.0) * 6.0;
          ivec2 which = ivec2(int(floor(vUv.x / 6.0)), 401);
          float k1 = hash(which), k2 = hash(which + ivec2(3, 8)), k3 = hash(which + ivec2(11, 2));
          vec3 paint = k1 < 0.3 ? vec3(0.03, 0.05, 0.04) : k1 < 0.5 ? vec3(0.16, 0.02, 0.02) : k1 < 0.7 ? vec3(0.02, 0.04, 0.10) : k1 < 0.85 ? vec3(0.42, 0.40, 0.35) : vec3(0.06, 0.055, 0.05);
          float at = 1.0 + 3.4 * k2, dx = abs(su - at), wide = 0.52;  // the door, a metre wide
          float hz = s * 4.5;
          bool door = dx < wide;
          float leaf = max(smoothstep(wide - 0.09, wide - 0.07, dx) * (1.0 - smoothstep(wide, wide + 0.02 + px.x, dx)), door ? smoothstep(0.75, 0.72, hz) + smoothstep(2.55, 2.58, hz) * (1.0 - smoothstep(2.64, 2.67, hz)) : 0.0);
          float riser = door ? 0.0 : 1.0 - smoothstep(0.82, 0.84 + px.y, hz);
          bars = max(bars * (door ? 0.0 : 1.0), max(clamp(leaf, 0.0, 1.0), riser));
          vec3 pq = p + d * (0.5 / d.z);  // goods half a metre behind the glass
          float gx = floor(pq.x / 0.42 + 7.0 * float(room.x)), tall = 1.0 + 0.9 * hash(ivec2(int(gx), 77));
          if (!door && pq.y * 1.36 < tall && hash(ivec2(int(gx), 31)) < 0.62 && far < 1.0) {
            vec3 hue = 0.5 + 0.5 * cos(6.2831853 * (vec3(0.0, 0.33, 0.67) + hash(ivec2(int(gx), 5))));
            inside = mix(vec3(0.62, 0.58, 0.50), hue, 0.12 + 0.35 * hash(ivec2(int(gx), 63))) * (0.15 + 0.6 * hash(ivec2(int(gx), 9))) * (0.8 + 0.2 * step(0.5, fract(pq.y * 4.0)));
            q.z = 0.5; goods = true;
          }
          shutter = step(0.72, k3);
          vec3 slat = (k2 < 0.5 ? vec3(0.34, 0.35, 0.36) : k2 < 0.75 ? paint * 1.6 + 0.02 : vec3(0.52, 0.51, 0.47));
          float rib = mix(0.72 + 0.28 * smoothstep(0.0, 0.35, fract(hz / 0.085)), 0.9, smoothstep(0.02, 0.08, px.y));
          frameTone = mix(paint, slat * rib * (0.72 + 0.4 * fbm(vec2(vUv.x * 0.9, hz * 0.5))) * (1.0 - 0.35 * smoothstep(1.0, 0.0, hz)), shutter);
          bars = max(bars, shutter);
        }
        // blinds or curtains, some drawn part way: lit from outside by day, glowing by night
        float drawn = h2 > 0.72 ? 0.25 + 0.75 * h3 : 0.0;
        bool blind = !shop && 1.0 - fract(s) < drawn;
        // (what stands in a shop's window has the sun on it as the wall outside does, and half its sky: no room's gloom)
        if (goods) dayIn = 0.40 * skyAmbient(n) + 0.60 * uSunCol * max(dot(n, sunDir), 0.0) * sunHere;
        vec3 behind = inside * (dayIn + lamp);
        if (blind) behind = vec3(0.62, 0.60, 0.54) * (0.45 * skyAmbient(n) + 0.45 * uSunCol * max(dot(n, sunDir), 0.0) * sunHere + 0.35 * lamp) * (0.9 + 0.1 * step(0.5, fract(s * 40.0)) * (1.0 - far));
        vec3 mean = vec3(0.30, 0.29, 0.27) * (dayIn * 0.5 + 0.8 * lamp);
        behind = mix(behind, mix(mean, behind, 0.45), far);
        // the glass: two panes' reflection (about 0.15 square on), each hung a hair out of true
        ivec2 pane = works && !shop ? ivec2(int(floor(6.0 * u)), int(floor(7.0 * s))) : ivec2(int(floor(2.0 * u)), 2 * room.y + int(fract(s) > 0.74));
        vec3 gn = normalize(n + tng * (hash(pane) - 0.5) * 0.030 + vec3(0.0, 0.0, (hash(pane + ivec2(9, 4)) - 0.5) * 0.024));
        float F = 0.13 + 0.87 * pow(1.0 - max(dot(gn, v), 0.0), 5.0);
        vec3 r = reflect(-v, gn), refl = skyRadiance(r, 0.04);
        if (uTrackKind == 1) {
          // a street's glass sees the houses across it, not the horizon: the ray is followed to a row of them 25 m off, each some 17 m wide, with
          // a height, a stone and windows of its own, those dark (their sizes and shades: priors)
          float go = 25.0 / max(dot(r, n), 0.06), ax = dot(vWorld, tng) + dot(r, tng) * go, up_ = vWorld.z + r.z * go;
          float house = floor(ax / 17.0 + 0.3 * hash(ivec2(int(floor(ax / 60.0)), 12))), k5 = hash(ivec2(int(house), 77)), k6 = hash(ivec2(int(house), 78));
          float blur = clamp(max(fwidth(ax), fwidth(up_)) / 1.2, 0.0, 1.0), top = 10.0 + 14.0 * k5;
          float over = smoothstep(top - 0.15, top + 0.15 + 2.0 * blur, up_);
          vec2 cell = vec2(ax / (2.4 + 1.2 * k6), up_ / 3.3), bay = abs(fract(cell) - 0.5);
          float pane_ = mix(step(bay.x, 0.30) * step(bay.y, 0.28), 0.34, blur);
          vec3 stone = mix(vec3(0.40, 0.37, 0.32), k6 < 0.35 ? vec3(0.26, 0.13, 0.09) : k6 < 0.7 ? vec3(0.50, 0.48, 0.44) : vec3(0.22, 0.23, 0.25), 0.8) * (0.6 * skyAmbient(-n) + 0.6 * uSunCol * max(dot(-n, sunDir), 0.0) + floodLight(vWorld, n));
          // (its windows: some with blinds down or the sky in them, each floor's course a shade darker)
          stone *= (1.0 - mix(0.30 + 0.52 * hash(ivec2(floor(cell)) + ivec2(5, 60)), 0.56, blur) * pane_) * (1.0 - 0.18 * (1.0 - blur) * step(0.44, bay.y)) * (0.6 + 0.4 * smoothstep(-0.5, 5.0, up_));
          if (up_ < 0.0 && r.z < 0.0) {  // (the ray meets the road first)
            stone = vec3(0.15) * (0.6 * skyAmbient(vec3(0.0, 0.0, 1.0)) + 0.45 * uSunCol * max(sunDir.z, 0.0));
          }
          refl = mix(stone, refl, over);
        }
        vec3 h = normalize(v + sunDir);
        vec3 cw = mix(behind * 0.78, refl, F);
        cw += vec3(2.8, 2.7, 2.5) * uSunCol * pow(max(dot(gn, h), 0.0), mix(700.0, 60.0, far)) * mix(1.0, 0.15, far) * sunHere;
        {
          // dust on the glass, lit as the wall is: a thin even film on most, on a brick works' old panes far more and no two alike, thicker towards
          // each pane's foot; a few painted over, and here and there a light of four panes standing open, dark (shares: priors, after pair 05 of the
          // third set, where dust and reflections are what shows of an upper window, not its room)
          bool old = works && !shop;
          float k7 = hash(pane + ivec2(41, 7)), k8 = hash(room + ivec2(29, 53)), film = 0.025 + 0.02 * k7;
          vec3 dust = vec3(0.30, 0.285, 0.255);
          if (old) {
            film = 0.05 + 0.20 * k7 * k7 * k7 + 0.10 * k8 + 0.08 * (1.0 - fract(7.0 * s)) * (1.0 - far);
            if (hash(pane + ivec2(3, 88)) < 0.022) { film = 0.80; dust = k7 < 0.5 ? vec3(0.055, 0.06, 0.06) : vec3(0.34, 0.35, 0.33); }
            ivec2 in_ = ivec2(int(mod(float(pane.x), 6.0)), int(floor(7.0 * fract(s))));
            if (k8 < 0.11 && in_.x >= 3 && in_.x < 5 && in_.y >= 3 && in_.y < 5) { cw = behind * 0.6; film = 0.0; }
          }
          cw = mix(cw, dust * (0.75 * skyAmbient(n) + 0.85 * uSunCol * max(dot(n, sunDir), 0.0) * sunHere + floodLight(vWorld, n)), film);
        }
        vec3 frame = frameTone * (0.6 * skyAmbient(n) + 0.85 * uSunCol * max(dot(n, sunDir), 0.0) * sunHere + floodLight(vWorld, n));
        frag = vec4(toDisplay(haze(mix(cw, frame, bars))), uAlpha);
        return;
      }
      albedo = vec3(0.16); metal = 0.0; rough = 0.6;  // (the frames' tops)
    } else if (kind == 10) {
      // a board: the picture on its face (Scenery.h signCell), plain metal elsewhere
      if (vUv.x >= 0.0) albedo = texture(uLiveryTex, vUv).rgb * 0.82;
      metal = 0.0; rough = 0.45;
      if (!CAR && vUv.x >= 0.0 && vCol.r < 0.985) {
        // painted on a wall long ago (vCol: the wall's own colour): bleached, flaked off in patches and thin over the joints (priors)
        vec2 ar;
        float u = dot(vWorld.xy, vec2(-n.y, n.x));
        vec3 wall;
        if (vCol.r > 1.9 * vCol.g) {  // (the brick block's)
          vec2 lie, w = vec2(u, vWorld.z);
          wall = brickwork(w, max(fwidth(w.x), fwidth(w.y)), 0.82 * vCol * vec3(1.05, 1.25, 1.25), lie);
          ar = vec2(clamp(dot(wall, vec3(0.6)) / max(dot(vCol, vec3(0.6)), 1e-3), 0.5, 1.2), 1.0);
        } else {
          worldTriplanar(4.0, 3.2, vWorld, n, ar, n);  // (as its wall's own blocks)
          wall = 0.82 * vCol * ar.x;
        }
        wall *= (0.86 + 0.26 * fbm(vWorld.xy * 0.35 + vWorld.z * 0.22));
        float worn = 0.55 * fbm(vec2(u, vWorld.z) * 0.55 + 11.0) + 0.45 * fbm(vec2(u * 2.2, vWorld.z * 1.1) + 3.0);
        float left = 0.80 * smoothstep(0.62, 0.44, worn) * smoothstep(0.55, 0.95, ar.x);
        albedo = mix(wall, mix(albedo, vec3(dot(albedo, vec3(0.3, 0.6, 0.1))), 0.30) * (0.55 + 0.45 * ar.x) + 0.03, left);
        albedo *= 1.0 - 0.30 * smoothstep(0.52, 0.80, vnoise(vec2(u * 3.1, vWorld.z * 0.10)) * 0.65 + vnoise(vec2(u * 9.0, vWorld.z * 0.22)) * 0.35);
        rough = 0.88;
      }
    } else if (!CAR && kind == 12) {
      // foliage (outoffocus-style): crisp needle-tuft rim cutout, underside shade, micro-tuft lighting
      vec3 v = normalize(uEye - vWorld);
      float dist = length(uEye - vWorld);
      float edgeWeight = vUv.x;
      // High-freq blade/needle noise for ragged spruce branches & grass verge tufts
      float needleN = vnoise(vWorld.xy * 11.0 + vec2(vWorld.z * 5.0, -vWorld.z * 4.0)) * 0.55
                    + vnoise(vWorld.xy * 26.0 - vec2(vWorld.z * 11.0, vWorld.z * 9.0)) * 0.45;
      float tufts = vnoise(vWorld.xy * 4.5 + vec2(vWorld.z * 2.0, -vWorld.z * 1.5));
      if (edgeWeight > 0.01) {
        float cut = 0.50 + 0.30 * tufts + 0.28 * needleN + 0.45 * smoothstep(45.0, 95.0, dist);
        if (edgeWeight > cut) discard;
      } else {
        float leafPat = vnoise(vWorld.xy * 4.8 + vWorld.z * 2.4) * 0.55 + vnoise(vWorld.xy * 13.5 - vWorld.z * 7.3) * 0.45;
        float gEdge = 1.0 - abs(dot(n, v));
        float near = 1.0 - smoothstep(28.0, 82.0, dist);
        if (near > 0.01 && leafPat < 0.38 * gEdge * near) discard;
      }
      vec3 gn = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
      if (dot(gn, v) < 0.0) gn = -gn;
      float below = smoothstep(0.15, -0.25, gn.z);
      albedo *= 1.0 - 0.42 * below;
      n = normalize(mix(n, vec3(n.x, n.y, -abs(n.z)), below * 0.75));
      if (dist < 52.0) {
        float k = 1.0 - smoothstep(16.0, 48.0, dist);
        vec2 q = vWorld.xy * 18.0 + vec2(vWorld.z * 9.0, -vWorld.z * 7.5);
        float n1 = vnoise(q), n2 = vnoise(q * 0.31 + 7.0);
        float tuft = n1 * 0.6 + n2 * 0.4;
        albedo *= mix(1.0, 0.56 + 0.78 * smoothstep(0.15, 0.85, tuft), k);
        n = normalize(n + vec3(n1 - 0.5, n2 - 0.5, 0.0) * 0.40 * k);
      }
      float clump = vnoise(vWorld.xy * 2.2 + vWorld.z * 1.4);
      albedo *= (0.68 + 0.58 * clump);
      float gEdge = 1.0 - abs(dot(n, v));
      albedo += vec3(0.06, 0.10, 0.015) * max(dot(-sunDir, v), 0.0) * (0.35 + 0.65 * gEdge);
      metal = 0.0;
      rough = 0.90;
    } else if (kind == 8) {
      // (a thin box's far face: the wire would count twice. A speedway's is one sheet, marked by no metal)
      if (vUv.x > 0.4 && dot(vNrm, uEye - vWorld) < 0.0) discard;
      // chain-link fence: 6 cm diamonds of 3.4 mm wire (fencing wire is 3-4 mm); far off, its mean coverage
      vec3 tng = normalize(cross(n, vec3(0.0, 0.0, 1.0)) + vec3(1e-5));
      float u = dot(vWorld, tng), w = vWorld.z;
      float f = abs(fract((u + w) / 0.06) - 0.5), g = abs(fract((u - w) / 0.06) - 0.5);
      // wire edges a pixel wide, so thin wires fade instead of popping
      float aa = fwidth((u + w) / 0.06);
      // (seen aslant the wires stand closer and are as thick as ever: half a wire's share of the gap between two, 0.04 seen square on)
      float c = max(abs(dot(n, normalize(uEye - vWorld))), 0.02), half_ = min(0.04 * sqrt(0.5 * (1.0 + c * c)) / c, 0.5);
      float wire = 1.0 - smoothstep(half_ - aa, half_ + aa, min(f, g)), gap = 1.0 - 2.0 * half_;
      fenceA = mix(wire, 1.0 - gap * gap, smoothstep(0.20, 0.60, aa));  // its mean coverage, far off
      // wire is round: what is seen of it faces the eye, whichever way the mesh leans; and its zinc is weathered, matt and grey (its
      // reflectance, 0.27: a prior; times pi / 4, the mean over a round wire lit from where one stands). As a flat sheet of metal it mirrored the sky, a blue veil over all behind it
      {
        // (round, some of it is in the sun from nearly anywhere: a matt rod at an angle a between eye and sun shows (sin a + (pi - a) cos a) / pi of what
        // it does with the sun behind one. Its normal is turned toward the sun until it catches that much. Facing the eye alone, a sunlit
        // fence along a street was lit by blue sky only)
        vec3 to_ = normalize(uEye - vWorld);
        float ca = clamp(dot(to_, sunDir), -0.999, 0.999), an = acos(ca), get_ = clamp((sin(an) + (3.14159 - an) * ca) / 3.14159, 0.0, 1.0);
        vec3 off_ = normalize(to_ - ca * sunDir);
        n = normalize(get_ * sunDir + sqrt(1.0 - get_ * get_) * off_);
      }
      metal = 0.0; rough = 0.8; albedo = vec3(0.206, 0.209, 0.212);
      // (wet, the weathering soaks and darkens as concrete does, and its lit top is a thinner line: a photograph's fence in the rain hides
      // the shops behind it less than this one did; 0.35: a prior)
      albedo *= mix(1.0, 0.35, max(uWet, uRain));
    } else if (CAR && kind == 7) {
      // semi-transparent Fresnel automotive glass (smoked visor, clear headlamp
      // lens, windscreen sun strip, or normal tinted glazing)
      bool out_ = gone(vUv.x);
      float net = 0.0;
      if (uNet > 0.5 && abs(vUv.x - 3.0) < 0.5) {
        // webbing 25 mm wide each way, 95 mm apart (priors), hung just inside; far off its mean cover
        vec2 q = vec2(o.x + 0.22 * o.z, o.z) / 0.095, wq = fwidth(q);
        vec2 st = 1.0 - smoothstep(vec2(0.13) - wq, vec2(0.13) + wq, abs(fract(q) - 0.5));
        net = mix(max(st.x, st.y), 0.46, smoothstep(0.3, 0.8, max(wq.x, wq.y)));
      }
      if (out_ && net < 0.02) discard;
      vec3 v = normalize(uEye - vWorld), h = normalize(v + sunDir);
      float NdV = max(dot(n, v), 0.0), NdL = max(dot(n, sunDir), 0.0), NdH = max(dot(n, h), 0.0);
      // both faces of the pane mirror: 2F / (1 + F), 8 % looked straight at
      float F1 = 0.04 + 0.96 * pow(1.0 - NdV, 5.0), Fg = 2.0 * F1 / (1.0 + F1);
      // what the glass itself passes, by the pane's label (paneKinds)
      float clear_ = vUv.y > 0.8 ? 0.12                          // a smoked one
                   : vUv.y > 0.4 ? 0.95                          // a lamp's lens
                   : vUv.y > 0.2 ? 0.88                          // a single-seater's screen: clear plastic, 3 mm
                   : o.x > 0.35 && o.z > 1.14 ? 0.30             // the windscreen's sun strip
                   : 0.82;                                       // a window: 0.75 with its reflections, as the rules ask
      vec3 refl = nearRadiance(reflect(-v, n), 0.02);
      // the sun in the glass: its own disc (0.27 degrees in radius; on a bent pane no narrower than a pixel, and dimmer for it),
      // and a faint haze round it off the dust on the glass (how much: a prior)
      vec3 bent_ = fwidth(n);
      float s2 = 1.1e-5, wide2 = s2 + 0.25 * dot(bent_, bent_);
      float gSpec = (min(900.0 * s2 / wide2, 900.0) * exp(-(1.0 - NdH) / wide2) + 3.0 * pow(NdH, 500.0)) * NdL * shadow();
      vec3 sunSp = vec3(3.0, 2.88, 2.65) * uSunCol * gSpec * 0.04;
      vec3 shown = refl * Fg + sunSp;
      float through = clear_ * (1.0 - Fg);
      if (out_) { shown = vec3(0.0); through = 1.0; }
      // (the net hangs inside: seen through the pane)
      if (net > 0.0) {
        shown += net * through * vec3(0.040, 0.040, 0.044) * (0.5 * skyAmbient(n) + 0.7 * uSunCol * NdL * shadow());
        through *= 1.0 - net;
      }
      // race paint: a strip across the windscreen's top, 0.16 m deep (a prior, after photographs of touring cars), stuck on outside
      if (!out_ && uLivery > 0.5 && abs(vUv.x - 1.0) < 0.5) {
        float k = smoothstep(-0.5, 0.5, (o.z - uStrip.w) / max(fwidth(o.z), 1e-5));
        vec4 st = textureLod(uLiveryTex, vec2(0.25 + 0.5 * o.y / 2.1, 0.75 + 0.25 * (1.47 - o.z) / 1.35), max(log2(fwidth(o.y) * 488.0), 0.0));  // (its name: Livery.cpp front)
        over((uStrip.rgb * (1.0 - st.a) + st.rgb) * (0.85 * skyAmbient(n) + 0.85 * uSunCol * NdL * shadow()) * (1.0 - Fg) + refl * Fg + sunSp, k, shown, through);
      }
      if (!out_) {
        if (uDrops > 0.0) rainOnGlass(o, v, shown, through);
        over(crackLight(o), cracked(o), shown, through);
        if (filthy > 0.0) over(filthCol * (0.6 * skyAmbient(n) + 0.85 * uSunCol * NdL * shadow()), filthy, shown, through);
      }
      // (the air before it: what is behind has had its own)
      frag = paneOver(shown * exp(-length(vWorld - uEye) * uFog), through);
      frag.a *= uAlpha;
      return;
    }
    if (lying > 0.0) {
      albedo = mix(albedo, vec3(0.80, 0.82, 0.85), lying);
      metal *= 1.0 - lying; rough = mix(rough, 0.9, lying); coat *= 1.0 - lying; flake *= 1.0 - lying;
      n = normalize(n + lying * 0.35 * vec3(vnoise(vWorld.xy * 5.0) - 0.5, vnoise(vWorld.xy * 5.0 + 31.0) - 0.5, 0.0));
    }
    if (CAR && filthy > 0.0) {
      albedo = mix(albedo, filthCol, filthy);
      metal *= 1.0 - filthy; rough = mix(rough, 0.95, filthy);
      coat *= 1.0 - filthy; flake *= 1.0 - filthy;
    }
    vec3 c = shadeCar(albedo, metal, rough, n, coat, coatRough, vOcc);
    if (!CAR && kind == 18)  // a tent's cloth lets a little through, warm: the day on its other side, and in its shade what comes down through the roof (an eighth: a prior)
      c += albedo * 0.125 * vec3(1.0, 0.93, 0.80) * (0.8 * skyAmbient(-n) + 0.8 * uSunCol * (max(dot(-n, sunDir), 0.0) + 0.6 * max(sunDir.z, 0.0) * (1.0 - shadow())));
    if (CAR && cover > 0.0) {
      // the clear cover in front of a headlamp, smooth where what is behind it is not
      vec3 nc = normalize(vNrm), vc = normalize(uEye - vWorld);
      float NdVc = max(dot(nc, vc), 0.0), F1 = 0.04 + 0.96 * pow(1.0 - NdVc, 5.0), Fc = 2.0 * F1 / (1.0 + F1);
      float g = max(dot(nc, normalize(vc + sunDir)), 0.0);
      c = c * (1.0 - Fc) + Fc * nearRadiance(reflect(-vc, nc), 0.04) + vec3(0.12, 0.115, 0.106) * uSunCol * (60.0 * pow(g, 6000.0) + 3.0 * pow(g, 500.0)) * max(dot(nc, sunDir), 0.0) * shadow();
    }
    if (CAR && flake > 0.0) {
      vec3 v = normalize(uEye - vWorld), h = normalize(v + sunDir);
      c += vec3(1.0, 0.96, 0.9) * uSunCol * flake * 2.0 * pow(max(dot(n, h), 0.0), 40.0) * shadow();
    }
    float night = smoothstep(1.3, 4.0, uExposure);
    if (CAR && kind == 1) {
      float fogOn = max(night, uRain);
      if (vUv.x > 2.5) c += vec3(1.0, 0.95, 0.84) * lens * 0.8 * fogOn * lampGain();
      else c += vCol * (0.04 + 1.16 * fogOn) * lampGain();  // fog lamps: dim by day, full at night/rain
    }
    if (CAR && uWoodRim > 1.5 && kind == 28) {  // (its shift lamps, round; what is printed on it does not glow)
      if (vObj.z > 0.048) c += vCol * smoothstep(0.0034, 0.0024, length(vec2(mod(vObj.y + 0.00675, 0.0135) - 0.00675, vObj.z - 0.0525))) * mix(0.10, 0.75, night) * max(uLamps.x, 0.35) * lampGain();
    } else if (CAR && kind == 28) c += vCol * mix(0.10, 0.75, night) * max(uLamps.x, 0.35) * lampGain();  // dial marks
    if (CAR && kind == 13) {
      float dir = 0.25 + 0.75 * pow(max(dot(n, normalize(uEye - vWorld)), 0.0), 2.5);
      c += vCol * lens * mix(0.55, 1.45, night) * dir * uLamps.x * lampGain();  // headlamps: dipped
    }
    if (kind == 21) c += vec3(1.0, 0.97, 0.9) * 4.0 * uFloodOn * lampGain();  // floodlights
    // tail lamps: 8 cd, and 100 braking (regulation 7: 4 to 12, 60 to 185), from some 150 cm2 of lens (a prior): 530 and 6,700 cd/m2, all of it
    // red (a fifth of white's luminance). By day a tail lamp is hardly to be seen lit. After dark no more than the picture can show
    if (CAR && kind == 14) {
      float lit = (530.0 * uLamps.x + 6700.0 * uLamps.y) * 3.14159 * (0.85 / 1.01e5) / 0.2126;
      c += lens * vec3(1.0, 0.022, 0.012) * min(lit, (0.45 * uLamps.x + 2.4 * uLamps.y) * lampGain());
    }
    if (CAR && kind == 15) c += vec3(1.0, 0.97, 0.9) * 1.6 * uLamps.z;  // reversing lamps
    // a rear number plate's lamp, just above it: UN regulation 4 wants a white surface there to shine with 2.5 cd/m2 or more all
    // over (8 lux); so much at its foot, and four times that at its top (a prior)
    if (CAR && uPlateMid > 0.0 && vObj.x < 0.0) c += albedo * vec3(1.0, 0.95, 0.86) * mix(8.0, 32.0, smoothstep(-0.06, 0.06, vObj.z - uPlateMid)) * (0.85 / 1.01e5) * uLamps.x;
    frag = vec4(toDisplay(haze(c)), uAlpha * fenceA);
    return;
  }
  float spec = 0.0, alpha = uAlpha, surfRough = 0.85;
  vec2 w = vWorld.xy;
  float occ = 1.0, ggx = 0.0, glued = 0.0, stack = 0.0;  // a scanned surface's occlusion; 1 where the scans' own maps light it
  // surfaces (uv in metres along and across the track): 0 tarmac, 1 grass
  // (mown), 2 gravel, 3 kerb, 4 terrain grass, 5 soil (torn-up grass, alpha in vCol.r),
  // 6 wall, 7 tyres, 8 belt, 9 gravel road
  if (GROUND) {
    int m = int(vMat + 0.5);
    // the pit lane's own outline (Track::inPitLane), finer than the mesh's two-metre lengths
    // a trap's rounded corners (Track::trapFrom; vCol: metres to its end, where its foot along the wall begins), their edge
    // as ragged as turf and spilt stones leave it
    if (m == 2 && uTrackKind == 0) {
      float end = vCol.r - 0.35 + 0.9 * (fbm(vWorld.xy / 0.9) - 0.5) + 0.4 * (vnoise(vWorld.xy / 0.16) - 0.5), q = 1.0 - clamp(end / 14.0, 0.0, 1.0);
      if (vCol.r < 13.9 && (end < 0.0 || abs(vUv.y) < uRoadHalf + (vCol.g - uRoadHalf) * (1.0 - sqrt(1.0 - q * q)))) m = 1;
    }
    float pitX = 0.0, pitIn = -99.0, pitOut = 0.0;
    if (uPit.y > 0.0 && m <= 2 && vUv.y * uPit.x > uRoadHalf) {
      float l = vUv.y * uPit.x, len = uPitS.y;
      pitX = mod(vUv.x - uPitS.x + uLapLen, uLapLen);
      if (pitX > 0.5 * (uLapLen + len)) pitX -= uLapLen;
      pitOut = max(-pitX, pitX - len);
      float lo = pitOut < 0.0 ? uPit.y : uPit.y - (uPit.y - uRoadHalf) * min(pitOut / 30.0, 1.0);
      float hi = pitOut < 0.0 ? uPit.z + (uPit.w - uPit.z) * min(-pitOut / 20.0, 1.0) : uPit.z - (uPit.z - uRoadHalf) * pitOut / 120.0;
      pitIn = min(l - lo, hi - l);
      if (m == 2 && l > uPit.z) pitIn = -99.0;  // (the bays give way to a gravel trap)
      if (pitIn > 0.0) m = 0;
      else if (m == 0 && uTrackKind == 0 && pitIn > -1.0 && l - uRoadHalf > 3.65) m = 1;
    }
    if (m == 0) {
      // asphalt: full-colour height-blended Voronoi aggregate, longitudinal rubber streaks,
      // clean weathered neutral-warm stone tone, sealed cracks & worn edge lines
      vec3 albA; vec2 tnA; float rA, aoA;
      noTilePbr(0.0, w / 1.3, albA, tnA, rA, aoA);
      if (uTrackKind != 2) albA = deeperGrey(albA, 0.0, 1.1 * lowSun());
      float lane = vUv.y, along = vUv.x;
      float cellA = floor(along / 38.0);
      float ph = fract(sin(cellA * 91.7) * 43758.5);
      // a length of it dug out and laid again: darker, finer, its joints run over with tar
      float at0 = along - 38.0 * cellA, wob = 0.05 * (fbm(w / 1.1) - 0.5);
      float in_ = min(min(at0 - 0.4, (0.55 + 0.4 * fract(ph * 7.3)) * 37.0 - at0), (ph > 0.9 ? 5.9 : 3.0) - abs(lane - (ph > 0.81 ? 2.6 : -2.6))) + wob;
      in_ = ph > 0.62 ? in_ : -1.0;
      float pw_ = max(fwidth(along), fwidth(lane));  // (not of in_: it jumps where one length ends and the next begins)
      float inPatch = smoothstep(-0.5 * pw_, 0.5 * pw_ + 0.01, in_), tar = (1.0 - smoothstep(0.035, 0.05 + pw_, abs(in_))) * min(1.0, 0.09 / pw_);
      // (asphalt reflects 0.05 of the light laid fresh, about 0.12 after five years, LBNL-49283: this road is a few years old)
      // (a little warm: a real photograph's red to green is 1.05, generated ones' 1.05 to 1.15, ours was 1.02)
      base = albA * vec3(1.27, 1.20, 1.09) * mix(1.0, 0.80, inPatch);
      occ = aoA; ggx = 1.0;
      // subtle broad tonal wear (no muddy low-freq blobs)
      base *= 0.92 + 0.14 * fbm(w / 18.0);
      // mottling at the scale of a roller's pass and of spilled binder
      base *= 0.86 + 0.28 * fbm(vec2(along / 2.6, lane / 0.8) + 5.0);
      // What still shows far off, once the stones have blurred together, is what runs along the road: each
      // of the paver's passes a shade of its own, and bands worn or stained by the traffic. Seen edge on, a
      // pixel at 60 m is over a metre long but a few cm wide. (strengths: priors, after track photographs)
      float pass = floor((lane + 0.6) / 3.8 + 0.5);
      base *= 0.90 + 0.20 * hash(ivec2(int(pass) + 40, int(floor(along / 310.0))));
      float worn = clamp(0.5 + 2.2 * (0.6 * fbm(vec2(along / 70.0, lane / 0.9) + 17.0) + 0.4 * fbm(vec2(along / 24.0, lane / 0.28) + 41.0) - 0.5), 0.0, 1.0);
      base *= 0.78 + 0.44 * worn;
      // the joints between the paver's passes, a few cm wide, and now and then a hairline crack
      float jw = max(fwidth(lane), 1e-4);
      float jd = abs(mod(lane + 0.6 + 0.02 * sin(along * 0.7), 3.8) - 1.9);
      float joint = (1.0 - smoothstep(0.012, 0.012 + 1.5 * jw, jd)) * min(1.0, 0.03 / jw);
      base *= 1.0 - 0.30 * joint * (0.4 + 0.6 * vnoise(vec2(along * 0.35, 3.0)));
      if (uTrackKind == 3) {
        // a speedway's banking bakes and creeps downhill: each joint opened into a ragged crack a finger wide, others straight across from
        // joint to joint every few metres, some filled (how many and how wide: priors, after the picture 05)
        float rag = 0.10 * (fbm(w / 0.8 + 61.0) - 0.5) + 0.03 * (vnoise(w / 0.06) - 0.5), lj = mod(lane + 0.6 + 0.02 * sin(along * 0.7), 3.8) - 1.9;
        float openJ = (1.0 - smoothstep(0.014, 0.020 + jw, abs(lj + rag))) * min(1.0, 0.034 / jw);
        float ps = floor((lane + 0.6) / 3.8), wa = max(fwidth(along), 1e-4), sq = along / 7.0 + 0.37 * ps, h_ = hash(ivec2(int(floor(sq)), int(ps) + 90));
        float at_ = (fract(sq) - 0.25 - 0.5 * h_) * 7.0, openA = h_ > 0.45 ? (1.0 - smoothstep(0.010, 0.016 + wa, abs(at_ + 2.0 * rag))) * min(1.0, 0.026 / wa) : 0.0;
        base *= 1.0 - 0.72 * max(openJ * (0.55 + 0.45 * vnoise(vec2(along * 0.2, 8.0))), 0.85 * openA);
      }
      // (looked up only where there is one; its slope there, some 0.45 a metre, gives a pixel's share of it)
      float crackHere = smoothstep(0.60, 0.68, fbm(w / 38.0)), cw = max(0.45 * pw_, 1e-4);
      if (crackHere > 0.0 && cw < 0.08) {
        float crack = abs(textureLod(uNoise, (w / 2.1 + 13.0) / 64.0, 0.0).r + 0.05 * textureLod(uNoise, w * 6.0 / 64.0, 0.0).r - 0.52);
        base *= 1.0 - 0.38 * (1.0 - smoothstep(0.0, 0.0022 + cw, crack)) * min(1.0, 0.004 / cw) * crackHere;
      }
      base = mix(base, vec3(0.022, 0.022, 0.024), 0.8 * tar);
      // cracks sealed with poured tar, in black squiggles a few cm wide: one along the road in six of ten of its 17 m
      // lengths, one across in half, as in photographs of ovals and club circuits (how many, their wander and width: priors)
      float cellS = floor(along / 17.0), atS = along - 17.0 * cellS;
      float s1 = hash(ivec2(int(cellS), 331)), s2 = hash(ivec2(int(cellS), 337)), s3 = hash(ivec2(int(cellS), 347));
      float wa_ = max(fwidth(along), 1e-4), wl_ = max(fwidth(lane), 1e-4), sealed = 0.0;
      bool alongIt = fract(7.0 * s3) >= 0.40 && atS >= 0.5 + 4.0 * s2 && atS <= 9.0 + 8.0 * s1;
      bool overIt = fract(5.0 * s2) >= 0.50 && abs(atS - 3.5 - 10.0 * s2) < 1.3 && lane >= (s3 - 0.75) * 3.0 * uRoadHalf && lane <= (s1 - 0.1) * 2.5 * uRoadHalf;
      if ((alongIt || overIt) && wl_ < 0.25) {
        vec2 bend = vec2(textureLod(uNoise, (w / 2.7 + 7.0) / 64.0, 0.0).r, textureLod(uNoise, (w / 2.7 + 33.0) / 64.0, 0.0).r) - 0.5;
        float fine = 0.62 * (textureLod(uNoise, (w * 1.7 + 3.0) / 64.0, 0.0).r - 0.5), wideS = 0.022 + 0.05 * abs(bend.x);
        if (alongIt) sealed = (1.0 - smoothstep(wideS, wideS + wl_ + 0.004, abs(lane - (s1 - 0.5) * 1.7 * uRoadHalf - 1.7 * bend.x - fine))) * min(1.0, 2.0 * wideS / wl_);
        if (overIt) sealed = max(sealed, (1.0 - smoothstep(wideS, wideS + wa_ + 0.004, abs(atS - 3.5 - 10.0 * s2 - 1.5 * bend.y - fine))) * min(1.0, 2.0 * wideS / wa_));
        sealed *= 1.0 - inPatch;
      }
      base = mix(base, vec3(0.020, 0.020, 0.022), 0.86 * sealed);
      // rubber where the tyres work, in streaks along the way they go; crumbs and dust off the line
      vec3 laid = uRubberDim.w > 0.5 ? texture(uRubber, vec2(((lane + uWaterHalf) / 0.5 + 0.5) / uRubberDim.x, (along / 2.0 + 0.5) / uRubberDim.y)).rgb : vec3(0.0);
      float streaks = vnoise(vec2(along * 0.04, lane * 4.5)) * 0.6 + vnoise(vec2(along * 0.14, lane * 12.0)) * 0.4;
      float rub = laid.r * (0.55 + 0.75 * streaks);
      base *= 1.0 - 0.64 * min(rub, 1.0);
      // (a clean track still shows the groove that years of racing have darkened)
      base *= 1.0 - 0.20 * smoothstep(0.02, 0.20, laid.r) * (0.6 + 0.8 * streaks);
      // marks left by locked and spinning wheels, pairs of them 10-50 m long, more where the tyres work
      float marks = 0.0;
      for (int k = 0; k < 3; ++k) {
        float len = 53.0 + 14.0 * float(k), at = along / len + 0.37 * float(k);
        ivec2 id = ivec2(int(floor(at)), 211 + 17 * k);
        float q = fract(at), l0 = hash(id), l1 = hash(id + ivec2(0, 5)), l2 = hash(id + ivec2(0, 9));
        float mid = (l0 - 0.5) * 1.5 * uRoadHalf + (l1 - 0.5) * 3.0 * q + (l2 - 0.5) * 3.0 * q * q;
        float off = abs(abs(lane - mid) - 0.76), wide = 0.07 + 0.045 * l1;
        float ends = smoothstep(0.05, 0.12 + 0.2 * l2, q) * (1.0 - smoothstep(0.35 + 0.5 * l1, 0.5 + 0.5 * l1, q));
        float mw = max(fwidth(lane), 1e-4);
        float ribs = 1.0 - 0.60 * smoothstep(0.1, 0.7, -cos(off * 180.0)) * (1.0 - smoothstep(0.008, 0.022, mw));  // (the tread's grooves, 35 mm apart: a prior)
        marks = max(marks, ribs * ends * (0.35 + 0.65 * l2) * (1.0 - smoothstep(wide - 0.03, wide + 0.03 + mw, off)) * min(1.0, 2.0 * wide / mw));
      }
      base *= 1.0 - 0.66 * marks * (0.7 + 0.6 * vnoise(vec2(along * 1.3, lane * 40.0))) * smoothstep(0.0, 0.5, 0.25 + laid.r * 1.6);
      float px0 = max(fwidth(along), fwidth(lane));
      float crumb = step(0.80, vnoise(w * 38.0)) * (1.0 - smoothstep(0.006, 0.03, px0));
      base = mix(base, vec3(0.022), 0.85 * crumb * laid.g * smoothstep(0.35, 0.65, fbm(w * 1.3)));
      base *= 1.0 + 0.10 * laid.g * fbm(w * 0.7);
      float relief = mix(1.0, 0.35, min(rub, 1.0));
      n = normalize(n + vec3(tnA * relief, 0.0));
      {
        // the tar stands some 3 mm proud of the road, and so do its painted edges (priors)
        float proud = sealed + smoothstep(0.075 + wl_, 0.075, abs(abs(lane) - (uRoadHalf - 0.17))) * step(pitIn, 0.0);
        n = normalize(n - 0.003 * surfaceGrad(proud, n) * (1.0 - smoothstep(0.01, 0.05, wl_)));
      }
      surfRough = clamp(rA - 0.20 * min(rub, 1.0) + 0.10 * (worn - 0.5) - 0.35 * sealed, 0.38, 0.98);  // (worn smooth is dark, and shines)
      if (uTrackKind == 1) {
        // a town's street the rest of the year: the middle line in dashes, crossings with their stop lines, all worn
        // thin by the traffic; iron covers in the lanes and gullies at the kerb (spacings and wear: priors)
        float pl = max(fwidth(lane), 1e-4), pa = max(fwidth(along), 1e-4);
        float mark = smoothstep(0.05 + pl, 0.05, abs(lane)) * min(1.0, 0.10 / pl) * smoothstep(pa, 0.0, abs(mod(along, 6.0) - 3.0) - 1.0);
        float cellX = floor(along / 230.0), atX = along - 230.0 * cellX - 60.0 - 110.0 * hash(ivec2(int(cellX), 301));
        float inX = smoothstep(pa, 0.0, abs(atX) - 1.6), offX = smoothstep(0.0, pa, abs(atX) - 2.6);
        float bars = mix(smoothstep(pl, 0.0, abs(fract(lane) - 0.5) - 0.25), 0.5, smoothstep(0.25, 0.8, pl));
        mark = max(mark * offX, inX * bars * step(abs(lane), uRoadHalf - 0.6));
        for (int k = 0; k < 2; ++k) {
          float d = k == 0 ? 1.0 : -1.0;
          mark = max(mark, smoothstep(pa, 0.0, abs(atX + 3.6 * d) - 0.15) * min(1.0, 0.30 / pa) * step(0.15, lane * -d) * step(abs(lane), uRoadHalf - 0.4));
        }
        float left = smoothstep(0.30, 0.62, fbm(w * 1.9 + 9.0) + 0.25 * (aoA - 0.5)) * (0.35 + 0.65 * fbm(w / 7.0 + 3.0));
        base = mix(base, vec3(0.62, 0.62, 0.59) * (1.0 - 0.60 * min(rub, 1.0)), 0.80 * mark * left);
        // trenches dug for pipes and filled again: a slab of another age, its edges opened into ragged cracks and the old road crazed round it,
        // in some a pair of iron lids (where, how big and how worn: priors, after pair 05 of the third set)
        for (int k = 0; k < 2; ++k) {
          float len_ = k == 0 ? 34.0 : 53.0, cT = floor(along / len_);
          ivec2 iT = ivec2(int(cT), 401 + 40 * k);
          float t1 = hash(iT), t2 = hash(iT + ivec2(0, 7)), t3 = hash(iT + ivec2(0, 13)), t4 = hash(iT + ivec2(0, 19));
          vec2 hf = k == 0 ? vec2(0.7 + 1.3 * t3, 0.55 + 0.5 * t4) : vec2(0.35 + 0.25 * t3, 1.6 + 1.2 * t4);
          vec2 qT = vec2(along - len_ * (cT + 0.2 + 0.6 * t1), lane - (uRoadHalf - hf.y - 0.5) * (2.0 * t2 - 1.0));
          if (abs(qT.x) > hf.x + 1.2 || abs(qT.y) > hf.y + 1.2) continue;
          float ragT = 0.10 * (fbm(w / 0.7 + 21.0) - 0.5) + 0.025 * (vnoise(w / 0.05) - 0.5), pT = max(pl, pa);
          float dT = max(abs(qT.x) - hf.x, abs(qT.y) - hf.y) + ragT;
          float inT = smoothstep(pT, -pT, dT), gapT = 0.006 + 0.012 * smoothstep(0.45, 0.7, vnoise(w / 0.4 + 3.0));
          base *= mix(1.0, 0.78 + 0.36 * t3, inT);
          vec2 cz = w / 0.17 + 0.5 * vec2(fbm(w / 0.3), fbm(w / 0.3 + 9.0));
          float web = abs(vnoise(cz) - 0.5) * 0.17 / 1.6, round_ = smoothstep(0.9, 0.05, abs(dT)) * smoothstep(0.42, 0.60, fbm(w / 1.4 + 33.0));
          base *= 1.0 - 0.5 * round_ * (1.0 - smoothstep(0.004, 0.008 + pT, web)) * min(1.0, 0.012 / pT);
          base *= 1.0 - 0.70 * (1.0 - smoothstep(gapT, gapT + pT, abs(dT))) * min(1.0, 2.0 * gapT / pT);
          if (k == 0 && t4 > 0.45) {
            vec2 lid = vec2(abs(qT.x) - 0.31, abs(qT.y)); float seam = abs(qT.x);
            float onLid = smoothstep(pT, -pT, max(abs(lid.x) - 0.30, lid.y - 0.30)), studT = (1.0 - smoothstep(0.02, 0.10, pl)) * step(0.45, fract(qT.x * 12.0)) * step(0.45, fract(qT.y * 12.0));
            base = mix(base, vec3(0.088, 0.083, 0.078) * (0.7 + 0.6 * studT) * (1.0 - 0.8 * smoothstep(0.012 + pT, 0.0, seam)), onLid);
            surfRough = mix(surfRough, 0.45, 0.8 * onLid);
          }
        }
        // the joints between the paver's passes have opened, each for some tens of metres and then not: a ragged crack up to a finger wide, now and
        // then a branch off across the lane (as a hill road's, below; where, how wide: priors, after pair 05)
        for (int k = 0; k < 2; ++k) {
          float at = k == 0 ? 1.15 : -2.35;
          if (abs(lane - at) > 0.75 || pl > 0.10) continue;
          float go = smoothstep(0.38, 0.46, textureLod(uNoise, vec2(along / 19.0 + 31.0, 3.0 + 13.0 * float(k)) / 64.0, 0.0).r);
          if (go <= 0.0) continue;
          float line_ = at + 0.16 * (fbm(vec2(along / 2.1, 5.0 + float(k))) - 0.5) + 0.06 * (vnoise(vec2(along / 0.15, 17.0 + float(k))) - 0.5) + 0.022 * (vnoise(w / 0.028) - 0.5);
          float wide_ = go * (0.003 + 0.009 * smoothstep(0.45, 0.85, vnoise(vec2(along / 0.5, 27.0 + float(k)))));
          float open_ = (1.0 - smoothstep(wide_, wide_ + pl + 0.003, abs(lane - line_))) * min(1.0, 2.0 * wide_ / pl);
          float cB = floor(along / 6.5), hB = hash(ivec2(int(cB), 503 + k)), off_ = lane - at;
          float across_ = abs(along - 6.5 * (cB + 0.2 + 0.6 * hB) - 0.35 * off_ - 0.22 * (fbm(vec2(lane / 0.5, cB)) - 0.5) - 0.03 * (vnoise(w / 0.06) - 0.5));
          float reach = step(0.45, fract(hB * 37.0)) * smoothstep(0.75, 0.45, abs(off_)) * step(0.0, off_ * (fract(hB * 91.0) - 0.5));
          open_ = max(open_, go * reach * (1.0 - smoothstep(0.004, 0.007 + pa, across_)) * min(1.0, 0.009 / pa));
          open_ = max(open_, 0.35 * go * smoothstep(0.07, 0.01, abs(lane - line_)) * smoothstep(0.55, 0.75, vnoise(w / 0.022)));  // (its edges crumble)
          base *= 1.0 - 0.75 * open_;
        }
        // (a cover 0.62 m across every 47 m or so; a gully's grating, 0.45 by 0.40, every 28)
        float cellM = floor(along / 47.0), side = hash(ivec2(int(cellM), 317)) > 0.5 ? 1.0 : -1.0;
        vec2 m0 = vec2(along - 47.0 * (cellM + 0.2 + 0.6 * hash(ivec2(int(cellM), 311))), lane - side * (1.1 + 1.4 * hash(ivec2(int(cellM), 313))));
        float r0 = length(m0), near = 1.0 - smoothstep(0.02, 0.10, pl);
        float iron = smoothstep(pa, 0.0, r0 - 0.31), collar = smoothstep(pa, 0.0, abs(r0 - 0.42) - 0.11);
        float studs = near * step(0.5, fract(m0.x * 14.0)) * step(0.5, fract(m0.y * 14.0));
        base = mix(base, base * 0.62, collar);
        // (six in ten were dug out and set again: a square of newer tarmac round them, its cut sealed or opened. Priors, after pair 05)
        if (fract(hash(ivec2(int(cellM), 313)) * 53.0) < 0.6 && r0 < 1.6) {
          vec2 cut = vec2(0.62 + 0.45 * hash(ivec2(int(cellM), 331)), 0.55 + 0.25 * hash(ivec2(int(cellM), 337)));
          vec2 q0 = abs(m0 - vec2(0.12, 0.05)) - cut;
          float in_ = max(q0.x, q0.y) + 0.018 * (vnoise(w / 0.11) - 0.5), pq = max(pa, pl);
          base *= 1.0 - 0.17 * smoothstep(pq, 0.0, in_) * (1.0 - iron);
          base *= 1.0 - 0.70 * (1.0 - smoothstep(0.006, 0.010 + pq, abs(in_))) * min(1.0, 0.016 / pq) * smoothstep(0.25, 0.5, vnoise(w / 0.35));
        }
        base = mix(base, vec3(0.085, 0.080, 0.075) * (0.7 + 0.7 * studs) * (1.0 - 0.8 * near * smoothstep(0.012, 0.0, abs(r0 - 0.29))), iron);
        vec2 g0 = vec2(mod(along + 11.0, 28.0) - 14.0, abs(lane) - (uRoadHalf + 0.10));
        float grate = smoothstep(pa, 0.0, abs(g0.x) - 0.225) * smoothstep(pl, 0.0, abs(g0.y) - 0.20);
        base = mix(base, mix(vec3(0.07), vec3(0.012), near * step(0.45, fract(g0.x * 16.0)) * step(abs(g0.y), 0.16)), grate);
        surfRough = mix(surfRough, 0.42, max(iron, grate) * 0.8);
      }
      // the painted edges, 15 cm wide (a speedway's inside edge yellow: below it is out of bounds)
      // the starting grid (Field::gridSlot: 8 m apart, 2.5 m either side): a line before each car's nose, its ends turned
      // back beside the wheels; repainted each year over last year's (the paint's sizes: priors)
      float back = uLapLen - 10.0 - along;
      if (uTrackKind != 2 && back > -5.0 && back < 80.0) {
        float pl = max(fwidth(lane), 1e-4), pa = max(fwidth(along), 1e-4);
        float slot = floor((back + 4.0) / 8.0), side = mod(slot, 2.0) < 0.5 ? 2.5 : -2.5;
        vec2 q = vec2(8.0 * slot - back, abs(lane - side));  // ahead of the car's middle, beside it
        float bar = smoothstep(pa, 0.0, abs(q.x - 2.55) - 0.075) * min(1.0, 0.15 / pa) * smoothstep(pl, 0.0, q.y - 1.35);
        float arms = smoothstep(pl, 0.0, abs(q.y - 1.275) - 0.075) * min(1.0, 0.15 / pl) * smoothstep(pa, 0.0, abs(q.x - 2.0) - 0.6);
        bar = max(bar, arms);
        if (slot >= 0.0 && slot < 10.0 && bar > 0.0) {  // (only where there is paint: over the whole of the grid it cost 0.5 ms)
          float left = (0.30 + 0.70 * smoothstep(0.36, 0.56, fbm(w * 1.3 + 4.0) + 0.30 * (aoA - 0.5))) * chipped(w, sqrt(pl * pa));
          base = mix(base, vec3(0.66, 0.66, 0.63) * (1.0 - 0.55 * min(rub, 1.0)), 0.88 * bar * left);
        }
      }
      float lw = max(fwidth(lane), 1e-4), le = abs(lane) - (uRoadHalf - 0.17);
      float halfW = 0.075;
      // (its sides are not ruled: a few mm of raggedness where it ran over the stones, and bites where it has broken away: priors)
      if (lw < 0.03 && abs(le) < 0.09) halfW -= (1.0 - smoothstep(0.012, 0.03, lw)) * (0.012 * vnoise(w * 70.0) + 0.034 * smoothstep(0.52, 0.72, 0.65 * fbm(w * 7.0 + 61.0) + 0.35 * fbm(w * 1.1 + 13.0)));
      float edge = smoothstep(halfW + lw, halfW, abs(le)) * min(1.0, 0.15 / lw);
      if (edge > 0.0) {
        float wear = smoothstep(0.32, 0.72, fbm(w * 2.2));
        float thin = smoothstep(0.3, 0.7, fbm(vec2(along / 6.0, lane * 3.0) + 31.0));
        // (the yellow: this year's over older coats gone orange and brown, showing where it has worn: priors, after picture 05)
        vec3 paint = (uTrackKind == 3 && lane * uOuter < 0.0 ? mix(vec3(0.66, 0.41, 0.055), vec3(0.40, 0.205, 0.045), smoothstep(0.35, 0.65, 0.6 * thin + 0.4 * fbm(w * 5.0))) : vec3(0.80, 0.80, 0.76)) * (0.86 + 0.14 * fbm(w * 0.4)) * mix(vec3(0.6 + 0.4 * aoA), vec3(1.0), 0.55 - 0.25 * thin);
        // (gone first from the tops of the stones, where tyres rub: speckled near to, thinner far off)
        float bare = smoothstep(0.50, 0.72, vnoise(w * 120.0) * 0.45 + (1.0 - aoA) * 0.35 + vnoise(w * 47.0) * 0.30 + 0.22 * (wear + thin - 0.9));
        edge *= chipped(w, sqrt(lw * max(fwidth(along), 1e-4)));
        edge *= 1.0 - 0.80 * mix(0.22, bare, 1.0 - smoothstep(0.008, 0.035, lw));
        base = mix(base, paint, edge * (1.0 - 0.32 * wear - 0.20 * thin) * (uTrackKind == 3 ? 0.85 : 1.0));
        surfRough = mix(surfRough, 0.60, edge * (1.0 - wear));
      }
      // soil and grit from the verge, blown and dragged on where no tyre sweeps it off: the last pace or so, in
      // drifts (their reach and strength: priors)
      float rim = pitIn > 0.0 ? 0.5 + pitIn : pavedHalf(lane) - abs(lane);
      float silt = (1.0 - smoothstep(0.0, 0.35 + 1.1 * fbm(vec2(along / 9.0, lane > 0.0 ? 3.0 : 47.0)), rim)) * smoothstep(0.30, 0.62, fbm(w / 0.9 + 23.0))
                 * (1.0 - 0.8 * min(1.0, 1.5 * laid.r)) * (0.35 + 0.65 * smoothstep(0.35, 0.65, fbm(vec2(along / 40.0, lane > 0.0 ? 11.0 : 71.0))));
      base = mix(base, vec3(0.200, 0.160, 0.112) * (0.75 + 0.5 * fbm(w * 5.0)) * (uTrackKind == 1 ? 0.7 : 1.0), (uTrackKind == 1 ? 0.45 : 0.85) * clamp(silt * (1.0 + 1.2 * (vnoise(w * 31.0) - 0.5) * (1.0 - smoothstep(0.01, 0.04, px0))), 0.0, 1.0));
      // what wheels have carried back from the verge or a trap: a smear in broken streaks the way they went, crumbs and
      // small stones on it
      if (laid.b > 0.01) {
        float smear = 0.55 * vnoise(vec2(along * 0.9, lane * 9.0)) + 0.45 * vnoise(vec2(along * 4.0, lane * 22.0) + 9.0);
        float cover = smoothstep(0.70 - laid.b, 0.95 - laid.b, smear) * min(1.0, 12.0 * laid.b);
        float bits = step(1.0 - 0.30 * laid.b, vnoise(w * 27.0 + 3.0)) * (1.0 - smoothstep(0.01, 0.04, px0));
        base = mix(base, vec3(0.215, 0.180, 0.135) * (0.7 + 0.6 * fbm(w * 5.0)), 0.85 * cover);
        base = mix(base, vec3(0.24, 0.215, 0.175) * (0.6 + 0.8 * vnoise(w * 9.0)), 0.9 * bits);
        surfRough = mix(surfRough, 0.95, max(cover, bits));
      }
      // the painted strip behind an inside kerb (Track.cpp; SurfaceType::Painted): two coats of green that fill the
      // tarmac's pores, rubbed through on the stones' tops and where wheels cut across; dust along its grass side (priors)
      float strip = abs(lane) - uRoadHalf;
      if (pitIn > 0.0) {
        // the pits: a lane between white lines, and beside it the working bays on concrete, cast in slabs, stained where the
        // cars stand; a line across at either end, where its speed limit begins and ends (paint and stains: priors)
        float l = lane * uPit.x, pl = max(fwidth(lane), 1e-4), pa = max(fwidth(along), 1e-4), bay = l - uPit.z;
        float flat_ = smoothstep(0.0, pl, bay);
        if (flat_ > 0.0 && pitOut < 0.0) {
          vec3 albC; vec2 tnC; float rC, aoC;
          noTilePbr(0.0, w / 0.9, albC, tnC, rC, aoC);
          vec2 slab = vec2(pitX / 5.0, bay / 3.6), jt = vec2(abs(fract(slab.x) - 0.5) * 5.0, abs(fract(slab.y) - 0.5) * 3.6);
          float gap = max(smoothstep(2.488 - pa, 2.488 + pa, jt.x) * min(1.0, 0.024 / pa), smoothstep(1.788 - pl, 1.788 + pl, jt.y) * min(1.0, 0.024 / pl));
          vec3 slabs = mix(vec3(dot(albC, vec3(0.333))) * vec3(2.2, 2.15, 2.03), vec3(0.235, 0.228, 0.212), 0.6)
                     * (0.88 + 0.22 * hash(ivec2(int(floor(slab.x)), int(floor(slab.y)) + 57))) * (0.76 + 0.44 * fbm(w / 1.9));
          float stand = exp(-pow((mod(pitX - uPitS.z, 6.0) - 3.0) / 1.5, 2.0)) * smoothstep(0.5, 1.5, bay);
          slabs *= 1.0 - 0.45 * smoothstep(0.48, 0.72, fbm(w / 0.8 + 31.0)) * (0.35 + 0.65 * stand);
          base = mix(base, slabs * (1.0 - 0.5 * gap), flat_);
          surfRough = mix(surfRough, 0.86, flat_);
        }
        float lo = pitOut < 0.0 ? uPit.y : uPit.y - (uPit.y - uRoadHalf) * min(pitOut / 30.0, 1.0);
        float mark = smoothstep(0.06 + pl, 0.06, abs(l - lo - 0.14)) * min(1.0, 0.12 / pl) * step(pitOut, 30.0);
        mark = max(mark, smoothstep(0.06 + pl, 0.06, abs(bay)) * min(1.0, 0.12 / pl) * step(pitOut, 0.0));
        mark = max(mark, smoothstep(0.06 + pl, 0.06, abs(uPit.z - (uPit.z - uRoadHalf) * pitOut / 120.0 - 0.14 - l)) * min(1.0, 0.12 / pl) * step(0.0, pitOut));
        float across = smoothstep(pa, 0.0, min(abs(pitX - 12.0), abs(pitX - uPitS.w)) - 0.15) * min(1.0, 0.30 / pa) * step(bay, 0.0);
        // (a bay's mark before each garage: a line on either side of where a car stands)
        float g = abs(mod(pitX - uPitS.z, 6.0) - 3.0), here = step(abs(pitX - uPitS.z), 60.0);
        float bays = here * smoothstep(pa, 0.0, abs(g - 2.7) - 0.05) * min(1.0, 0.10 / pa) * smoothstep(0.0, pl, bay - 0.5) * smoothstep(0.0, pl, 3.2 - bay);
        float left = smoothstep(0.20, 0.50, fbm(w * 2.1 + 14.0) + 0.25 * (aoA - 0.5));
        base = mix(base, vec3(0.70, 0.70, 0.67) * (0.8 + 0.3 * fbm(w * 0.6)), 0.88 * max(max(mark, across), bays) * left);
      } else if (uTrackKind == 0 && strip > 1.15 && strip < 3.65) {
        float scuff = smoothstep(0.52, 0.80, 0.55 * fbm(vec2(along / 3.5, lane / 0.35) + 13.0) + 0.45 * fbm(w * 3.0) + 0.16 * (1.0 - smoothstep(1.2, 2.2, strip)));
        float bare = clamp(0.18 + 0.85 * scuff, 0.0, 1.0) * smoothstep(0.35, 0.70, vnoise(w * 60.0) * 0.5 + 0.5 * scuff);
        vec3 paint = vec3(0.105, 0.225, 0.138) * (0.80 + 0.35 * fbm(w / 1.7 + 31.0)) * (0.75 + 0.5 * dot(albA, vec3(0.33)) / 0.115);
        base = mix(paint, albA * vec3(1.24, 1.22, 1.19), bare);
        // where cars have run wide along it, a wheel's mark, and the tarmac's fine cracks come through (priors, after the picture 01; the
        // green too: sun and dust have chalked it, it was half as bright as there)
        float ran = 2.15 + 1.5 * (fbm(vec2(along / 38.0, 71.0)) - 0.5), wl = max(fwidth(lane), 1e-4), rift = abs(fbm(w * 0.55 + 83.0) - 0.5 + 0.10 * (fbm(w * 4.0) - 0.5));
        float mark = smoothstep(0.13 + wl, 0.09, abs(strip - ran)) * smoothstep(0.38, 0.60, fbm(vec2(along / 24.0, 33.0)) + 0.18 * (fbm(vec2(along / 1.5, lane / 0.05)) - 0.5));
        base *= (1.0 - 0.42 * mark) * (1.0 - 0.45 * smoothstep(0.004 + 0.4 * wl, 0.001, rift) * (1.0 - smoothstep(0.01, 0.05, wl)));
        float dirty = smoothstep(2.6, 3.6, strip + 0.9 * (fbm(w / 0.8 + 5.0) - 0.5));
        base = mix(base, vec3(0.150, 0.125, 0.085) * (0.75 + 0.5 * fbm(w * 5.0)), 0.55 * dirty);
        surfRough = mix(0.62, 0.90, max(bare, dirty));
      }
    } else if (uTrackKind == 1 && m == 2) {
      // the pavement behind a street's walls: concrete flags 0.60 by 0.45 m in courses, some newer, some cracked
      // across, their joints dark; chewing gum and drips; the kerb stones along its edge
      vec3 albC; vec2 tnC; float rC, aoC;
      noTilePbr(0.0, w / 0.9, albC, tnC, rC, aoC);
      float across = vUv.y - 0.16, course = floor(across / 0.45), px = max(fwidth(vUv.x), fwidth(across));
      float al = vUv.x / 0.60 + 0.5 * mod(course, 2.0), flag = floor(al);
      vec2 f = vec2(abs(fract(al) - 0.5) * 0.60, abs(fract(across / 0.45) - 0.5) * 0.45);
      float gap = max(f.x - 0.294, f.y - 0.219);
      float jt = smoothstep(-0.5 * px - 0.002, 0.5 * px + 0.002, gap) * min(1.0, 0.012 / max(px, 1e-4) + 0.12);
      float own = hash(ivec2(int(flag), int(course) + 37)), split = hash(ivec2(int(flag) + 91, int(course)));
      base = mix(vec3(dot(albC, vec3(0.333))) * vec3(2.3, 2.25, 2.12), vec3(0.27, 0.262, 0.245), 0.55) * (0.80 + 0.36 * own) * (0.78 + 0.44 * fbm(w / 1.6));
      base *= 1.0 - 0.45 * step(0.93, split) * smoothstep(0.006 + px, 0.0, abs(fract(al) - 0.5 + 0.35 * (fbm(w * 4.0) - 0.5)) * 0.6);
      base *= 1.0 - 0.62 * jt;
      float gum = vnoise(w * 9.0 + 5.0);
      base *= 1.0 - 0.35 * smoothstep(0.86, 0.90, gum) * (1.0 - smoothstep(0.01, 0.05, px));
      base *= 1.0 - 0.30 * smoothstep(0.55, 0.75, fbm(w / 0.7 + 61.0)) * smoothstep(5.2, 3.0, vUv.y + 1.6);
      n = normalize(n + vec3(tnC * 0.35, 0.0));
      occ = aoC; ggx = 1.0; surfRough = 0.88;
    } else if (m == 1 || m == 4) {
      // grass (circuits/streets) or pine-needle/moss forest floor (Rally)
      if (uTrackKind == 2 && uCover == 2) {
        vec2 tnS;
        base = snowTone(w, 0.0, 0.0, tnS, surfRough);
        base = mix(base, vec3(0.30, 0.24, 0.17), 0.30 * smoothstep(0.60, 0.78, fbm(w / 1.3 + 3.0)));  // (needles and twigs dropped on it)
        n = normalize(n + vec3(tnS, 0.0));
        occ = 1.0; ggx = 1.0; gSnow = 1.0;
      } else if (uTrackKind == 2) {
        vec2 tnW;
        // (the wood beyond the stage's own strip)
        noTilePbr(3.0, w / 2.0, base, tnW, surfRough, occ);
        n = normalize(n + vec3(tnW * 0.8, 0.0));
        surfRough = clamp(surfRough, 0.76, 1.0);
        base = woodTone(base, w, 1.0) * (0.66 + 0.38 * fbm(w / 11.0));  // dappled canopy shade
        ggx = 1.0;
      } else {
        float ts = m == 4 ? 2.8 : 1.35;
        vec3 albG; vec2 tnG; float rG, aoG;
        noTilePbr(2.0, w / ts, albG, tnG, rG, aoG);
        // (the scan is greyer than the living plants drawn in it, which are the same grass: brought to their hue)
        base = albG * vec3(1.02, 1.04, 1.25) * (0.88 + 0.24 * fbm(w / 7.5)) * (0.94 + 0.12 * fbm(w / 1.7));
        base = turfTone(base, w); turf = 1.0;
        if (m == 4 && uTrackKind == 0) {  // (the fields beyond: Countryside.h; under its woods last year's leaves)
          float litter = smoothstep(0.80, 0.68, vCol.r + 0.10 * (fbm(w / 3.0) - 0.5));
          base *= vCol;
          if (litter > 0.0) {
            vec3 albL; vec2 tnL; float rL, aoL;
            noTilePbr(3.0, w / 2.0, albL, tnL, rL, aoL);
            albL = woodTone(albL, w, 0.0);
            albL = mix(vec3(dot(albL, vec3(0.30, 0.59, 0.11))) * vec3(1.12, 1.0, 0.78), albL, 0.55) * (0.50 + 0.36 * fbm(w / 9.0));
            base = mix(base, albL, litter);
            tnG = mix(tnG, tnL, litter); aoG = mix(aoG, aoL, litter);
          }
        }
        occ = aoG; ggx = 1.0;
        n = normalize(n + vec3(tnG * 0.7, 0.0));
        // turf stands in clumps a hand to a pace across, their hollows in shade: seen as long as they are wider
        // than a pixel (the relief: a prior)
        float pxT = max(length(dFdx(w)), length(dFdy(w)));
        float seenS = 1.0 - smoothstep(0.03, 0.12, pxT), seenL = 1.0 - smoothstep(0.10, 0.45, pxT);
        if (seenL > 0.0) {
          vec2 e = vec2(0.03, 0.0);
          vec3 hl = vec3(vnoise(w / 0.38), vnoise((w + e.xy) / 0.38), vnoise((w + e.yx) / 0.38)) * seenL;
          vec3 hs = seenS > 0.0 ? vec3(vnoise(w / 0.11 + 7.0), vnoise((w + e.xy) / 0.11 + 7.0), vnoise((w + e.yx) / 0.11 + 7.0)) * seenS : vec3(0.0);
          vec3 h = 0.030 * hl + 0.016 * hs;
          n = normalize(n + vec3(h.x - h.y, h.x - h.z, 0.0) / e.x * 0.8);
          float low = 0.6 * (hl.x + 0.5 * (1.0 - seenL)) + 0.4 * (hs.x + 0.5 * (1.0 - seenS));
          // (seen edge on the near side of each clump hides the next one's hollow)
          // (the clumps green and dark at their foot, the thatch between them paler, in patches of their own: how much is a prior, after
          // photographs of a circuit's and a road's verges. At 15 % it read as a carpet)
          low = smoothstep(0.22, 0.78, 0.72 * low + 0.28 * fbm(w / 0.9 + 19.0));
          base *= mix(vec3(1.0), mix(vec3(0.60, 0.70, 0.62), vec3(1.40, 1.30, 1.30), low), smoothstep(0.02, 0.22, normalize(uEye - vWorld).z));
          // clover and daisies in patches, heads 1 to 2 cm across, at most one to a hand's breadth (priors, after the same)
          vec2 cl = w / 0.13; ivec2 ci = ivec2(floor(cl));
          float head = length(fract(cl) - 0.2 - 0.6 * vec2(hash(ci), hash(ci + ivec2(7, 19)))) * 0.13;
          base = mix(base, vec3(0.50, 0.50, 0.43), step(hash(ci + ivec2(31, 3)), 0.30 * smoothstep(0.50, 0.68, 0.7 * fbm(w / 5.0 + 87.0) + 0.3 * fbm(w / 0.8 + 11.0))) * (1.0 - smoothstep(0.004, 0.011 + 0.7 * pxT, head + 0.006 * hash(ci + ivec2(5, 55)))) * seenS);
        }
        // under the drawn tufts: the thatch they stand in, shaded by them
        base *= mix(vec3(0.88, 0.90, 0.80), vec3(1.0), smoothstep(0.45, 1.0, distance(vWorld.xy, uTufts.xy) / max(uTufts.z, 1.0)));
        surfRough = clamp(rG, 0.74, 1.0);
        if (uTrackKind == 1 && m == 4 && vCol.r > 0.02) {
          // between the blocks and behind them: old asphalt yards, patched and stained, weeds in the cracks; the
          // grass comes back ragged where the town ends
          float town = smoothstep(0.35, 0.65, vCol.r + 0.35 * (fbm(w / 6.0 + 2.0) - 0.5));
          vec3 albY; vec2 tnY; float rY, aoY;
          noTilePbr(0.0, w / 1.5, albY, tnY, rY, aoY);
          vec2 lot = floor(w / vec2(23.0, 17.0) + 0.6 * fbm(w / 30.0));
          vec3 yard = albY * vec3(1.55, 1.52, 1.45) * (0.72 + 0.45 * hash(ivec2(lot) + ivec2(77, 13))) * (0.70 + 0.55 * fbm(w / 4.5 + 8.0));
          float rift = abs(fbm(w / 1.9 + 27.0) - 0.5);
          yard = mix(yard, vec3(0.085, 0.105, 0.045), 0.55 * smoothstep(0.016, 0.004, rift) * smoothstep(0.50, 0.65, fbm(w / 14.0)));
          yard *= 1.0 - 0.45 * smoothstep(0.62, 0.74, fbm(w / 1.3 + 83.0));
          base = mix(base, yard, town);
          n = normalize(mix(n, normalize(vNrm + vec3(tnY * 0.7, 0.0)), town));
          occ = mix(occ, aoY, town); turf *= 1.0 - town; surfRough = mix(surfRough, rY, town);
        }
        if (m == 1) {
          // mown in passes along the track, up and back: the blades lie with the mower, and show more of their
          // lit faces leaning away from the eye than toward it (1.9 m passes, 12 %: priors)
          float past = abs(vUv.y) - pavedHalf(vUv.y);
          vec3 acrossT = normalize(surfaceGrad(vUv.y, normalize(vNrm)) + vec3(1e-6));
          vec2 alongT = vec2(acrossT.y, -acrossT.x);
          float pass = (past + 0.22 * (fbm(vec2(alongN / 9.0, 3.0)) - 0.5)) / 1.9, pw = max(fwidth(pass), 1e-4);
          float tri = abs(fract(0.5 * pass) - 0.5) * 2.0 - 0.5;  // (-0.5..0.5 over a pass there and one back)
          float lie = clamp(tri / max(0.06, 0.5 * pw), -1.0, 1.0) * (1.0 - smoothstep(0.6, 1.4, pw));
          base *= 1.0 + 0.12 * lie * dot(normalize(uEye - vWorld).xy, alongT);
          // worn to the soil where wheels drop off the tarmac: a ragged hand's width, more in places
          float worn = 0.16 + 1.40 * smoothstep(0.47, 0.70, fbm(vec2(alongN / 13.0, 7.0 * sign(vUv.y)))) + 0.55 * (fbm(w / 0.55 + 71.0) - 0.45) + 0.25 * (vnoise(w / 0.12) - 0.5);
          float bare = 1.0 - smoothstep(-0.12, 0.16, past - worn);
          if (bare > 0.01) {
            vec3 albV; vec2 tnV; float rV, aoV;
            noTilePbr(1.0, w / 3.0, albV, tnV, rV, aoV);
            base = mix(base, albV * vec3(0.72, 0.66, 0.56), 0.80 * bare);
            turf = 1.0 - 0.8 * bare;
          }
        } else {
          base = mix(base, base * vec3(1.08, 0.94, 0.72), smoothstep(0.68, 0.84, fbm(w / 46.0 + 7.0)) * 0.45);
        }
      }
    } else if (m == 2) {
      // gravel traps: mostly plain, with thin broken ridges a rake or a sweep has left here and there, and
      // the bed's own swells (Track::query), whose hollows hold the finer, darker stuff
      vec3 albT; vec2 tnT; float rT, aoT;
      if (uRutsAt.z > 1.5) w = intoRut(w, sunDir, uEye);
      noTilePbr(5.0, w / 3.0, albT, tnT, rT, aoT);
      if (uTrackKind != 2) albT = deeperGrey(albT, 5.0, 1.1 * lowSun()) * (1.0 - 0.40 * lowSun());
      // (a shade redder than the scan, and brown earth showing through where the stone has been thrown thin, more towards the road: priors,
      // after the pictures 03 and 11)
      base = albT * vec3(1.00, 0.955, 0.98) * (0.72 + 0.56 * fbm(w / 14.0)) * (0.80 + 0.40 * fbm(w / 3.3 + 40.0));
      float thin_ = smoothstep(0.50, 0.68, fbm(w / 6.5 + 91.0) + 0.16 * exp(-max(abs(vUv.y) - uRoadHalf - 1.0, 0.0) / 3.5) + 0.10 * (vnoise(w / 0.05) - 0.5));
      base = mix(base, base * vec3(0.76, 0.68, 0.61), 0.75 * thin_);
      occ = aoT; ggx = 1.0;
      n = normalize(n + vec3(tnT, 0.0));
      surfRough = rT;
      // the resin, sprayed three kerbs' width from the tarmac: it darkens the stones as water does, fills
      // round them and shines; its edge is as ragged as a spray leaves it, and thin in places
      float past = abs(vUv.y) - uRoadHalf;
      glued = uTrackKind == 0 ? 1.0 - smoothstep(-0.06, 0.06, past - 3.6 + 2.2 * (fbm(w / 4.5 + 3.0) - 0.5) + 0.8 * (fbm(w / 0.8 + 3.0) - 0.5) + 0.30 * (fbm(w / 0.15) - 0.5)) : 0.0;
      if (glued > 0.0) {
        float film = glued * (0.72 + 0.42 * fbm(w / 1.9 + 23.0));
        // (years on: earth and fines trodden into it, loose stones flung back over it from the trap, more towards its edge; it
        // was one even dark band. Amounts: priors, after photographs)
        float loose = smoothstep(0.52, 0.66, 0.6 * fbm(w / 0.55 + 11.0) + 0.4 * fbm(w / 2.6 + 71.0) + 0.10 * (past - 2.0));
        film *= 1.0 - 0.85 * loose;
        float earth = smoothstep(0.35, 0.65, fbm(w / 3.7 + 57.0)) * (1.0 - 0.8 * loose);
        base = mix(base * mix(vec3(1.0), vec3(0.70, 0.63, 0.54), film), vec3(0.215, 0.165, 0.112) * (0.70 + 0.6 * fbm(w * 4.0)), 0.55 * earth);
        // (the film follows the stones: where a pixel covers several, its gloss is spread over all their tilts. A tilt of 16 degrees rms,
        // a prior, makes alpha^2 = 0.26^4 + 2 * 0.29^2, a roughness of 0.65. Against a low sun it was a sheet of white)
        float px = max(length(dFdx(w)), length(dFdy(w)));
        surfRough = mix(surfRough, mix(0.34, 0.65, smoothstep(0.003, 0.02, px)), 0.9 * film);
        n = normalize(mix(n, normalize(vNrm), 0.55 * film));
      }
      if (glued < 1.0 && uTrackKind == 0) {
        // (their height across the trap: long along it, a few cm wide, wandering, gone in most places)
        vec2 q = vec2(vUv.x / 9.0, past + 2.6 * (fbm(w / 11.0 + 3.0) - 0.5));
        const float e = 0.03;
        float r0 = 1.0 - abs(2.0 * fbm(vec2(q.x, q.y / 0.55)) - 1.0), r1 = 1.0 - abs(2.0 * fbm(vec2(q.x, (q.y + e) / 0.55)) - 1.0);
        // (gone where a pixel is wider than a few of them: far off they made one even weave)
        float here = smoothstep(0.50, 0.66, fbm(w / 12.0 + 21.0)) * (1.0 - glued) * (1.0 - smoothstep(0.05, 0.22, fwidth(past)));
        float h0 = smoothstep(0.84, 0.99, r0), h1 = smoothstep(0.84, 0.99, r1);
        vec3 acrossT = normalize(surfaceGrad(vUv.y, n) + vec3(1e-6)) * sign(vUv.y);
        n = normalize(n - here * clamp(0.022 * (h1 - h0) / e, -0.35, 0.35) * acrossT);
        base *= 1.0 + here * (0.10 * h0 - 0.03);
      }
      if (uRutsAt.z > 0.5) {
        // a wheel's furrow: its walls in their own light, the damp stones turned up in its floor, the loose ones heaped beside
        vec2 fall; float d0 = rutAt(w, fall), down_ = smoothstep(0.005, 0.05, d0);
        n = normalize(n + vec3(clamp(fall, -1.2, 1.2) * (0.7 + 0.6 * vnoise(w * 11.0)), 0.0));
        base *= 1.0 - 0.30 * down_ * (0.7 + 0.6 * vnoise(w * 6.0));
        base *= 1.0 + 0.08 * smoothstep(0.004, 0.02, -d0);
        occ *= 1.0 - 0.40 * smoothstep(0.02, 0.12, d0);
      }
    } else if (m == 9 && uCover == 2) {
      // a snow road: packed between the banks the plough has thrown up, polished where the wheels run, grit and soil
      // showing through here and there
      if (uRutsAt.z > 1.5) w = intoRut(w, sunDir, uEye);
      float lane = vUv.y, al = abs(lane), e = al - vCol.r + 0.35 * (fbm(w / 0.6) - 0.5);
      float road = 1.0 - smoothstep(-0.15, 0.35, e), tracks = 0.0;
      for (int k = 1; k < 3; ++k) {
        float c = (float(k) - 1.5) * 1.75 + 0.25 * sin(vUv.x / 37.0 + float(k));
        tracks += exp(-pow((lane - c) / 0.42, 2.0));
      }
      tracks = road * min(tracks, 1.0) * smoothstep(0.25, 0.65, fbm(vec2(alongN / 14.0, lane / 0.5) + 3.0));
      vec2 tnS;
      base = snowTone(w, road, tracks, tnS, surfRough);
      float streak = fbm(vec2(alongN / 9.0, lane / 0.55) + 41.0);
      base *= mix(1.0, 0.82 + 0.34 * streak, road);
      base = mix(base, vec3(0.30, 0.265, 0.22), road * 0.55 * smoothstep(0.50, 0.76, fbm(vec2(alongN / 5.0, lane / 0.7) + 71.0)));
      float pxR = max(length(dFdx(w)), length(dFdy(w))), pxL = max(fwidth(lane), 1e-4);
      vec3 acrossR = normalize(surfaceGrad(vUv.y, normalize(vNrm)) + vec3(1e-6));
      if (road > 0.01) {
        // combed along the way cars go by many wheels: ridges a hand apart and finer ones between, that wander and break; soil
        // and grit ground into the snow where the wheels run, thrown about in clusters of crumbs (all priors, after photographs)
        float bent = lane + 0.5 * (fbm(vec2(alongN / 24.0, 5.0)) - 0.5), seenR = 1.0 - smoothstep(0.03, 0.14, pxL);
        vec2 q0 = vec2(alongN / 5.0, bent / 0.17), q1 = vec2(alongN / 1.6, bent / 0.055 + 40.0);
        float c0 = vnoise(q0), c1 = vnoise(q1);
        float slope = 0.034 * (vnoise(q0 + vec2(0.0, 0.25)) - c0) / 0.0425 + 0.006 * (vnoise(q1 + vec2(0.0, 0.3)) - c1) / 0.0165;
        n = normalize(n - road * seenR * clamp(slope, -0.45, 0.45) * acrossR);
        base *= 1.0 + 0.46 * road * seenR * (c0 + 0.5 * c1 - 0.85);
        base *= mix(1.0, 0.86, road);  // (driven on: packed, and grey with what tyres bring)
        float worked = 0.0;
        for (int k = 0; k < 4; ++k) worked = max(worked, exp(-pow((bent - (float(k) - 1.5) * 1.45 - 0.3 * sin(alongN / 41.0 + 2.0 * float(k))) / 0.34, 2.0)) * smoothstep(0.38, 0.62, fbm(vec2(alongN / 17.0, 9.0 * float(k) + 2.0))));
        float slush = road * worked * smoothstep(0.18, 0.58, 0.55 * vnoise(vec2(alongN / 2.2, bent / 0.12)) + 0.45 * fbm(w / 0.8 + 5.0));
        base = mix(base, vec3(0.27, 0.225, 0.170), 0.80 * slush);
        float nest = road * smoothstep(0.585, 0.70, fbm(vec2(alongN / 3.2, bent / 0.9) + 57.0) + 0.10 * worked);
        float crumb = smoothstep(0.70, 0.78, vnoise(w * 27.0) * 0.7 + vnoise(w * 61.0) * 0.3 + 0.10 * nest);
        base = mix(base, vec3(0.075, 0.056, 0.040), nest * mix(0.30, crumb, 1.0 - smoothstep(0.012, 0.05, pxR)) * 0.9);
      }
      if (e > -0.3) {
        // beyond the wheels the snow lies trodden, slumped and heaped: hollows a stride and a hand across, deepest on the bank (after
        // the picture 08; how deep: priors). Without them it was one white sheet in the sun
        float deep = smoothstep(-0.3, 0.3, e) * (0.45 + 0.75 * exp(-pow((e - 0.9) / 1.0, 2.0)) ), pxM = sqrt(length(dFdx(w)) * length(dFdy(w))), s1 = 1.0 - smoothstep(0.12, 0.40, pxM), s2_ = 1.0 - smoothstep(0.04, 0.12, pxM);
        const vec2 dx = vec2(0.06, 0.0), dy = vec2(0.0, 0.06);
        vec2 a0 = w / 0.75 + 0.5 * vnoise(w / 1.7), b0 = w / 0.21 + 7.0;
        float hA = vnoise(a0), hB = vnoise(b0);
        vec2 gA = vec2(vnoise(a0 + dx / 0.75) - hA, vnoise(a0 + dy / 0.75) - hA) / 0.06 * 0.30, gB = vec2(vnoise(b0 + dx / 0.21) - hB, vnoise(b0 + dy / 0.21) - hB) / 0.06 * 0.085;
        vec2 gS = deep * (s1 * gA + s2_ * gB);
        n = normalize(n - vec3(clamp(gS, vec2(-0.9), vec2(0.9)), 0.0));
        base *= 1.0 - (0.22 * s1 * (1.0 - hA) + 0.14 * s2_ * (1.0 - hB)) * min(deep, 1.0);  // (less of the sky gets into the hollows)
      }
      {
        // lumps the plough and the wheels have turned out, thick at the banks' feet, few on the road: round ones 4 to 17 cm across in
        // cells of two sizes, each lit on one side and shading the snow on the other
        float much = max(0.85 * exp(-pow((e - 0.45) / 0.65, 2.0)), max(0.25 * smoothstep(0.3, 0.9, e), 0.025 * road));
        for (int z = 0; z < 2; ++z) {
          float size = z == 0 ? 0.34 : 0.13, seenK = 1.0 - smoothstep(0.10 * size, 0.40 * size, pxR);
          if (seenK <= 0.0) continue;
          vec2 g = w / size; ivec2 id = ivec2(floor(g)) + ivec2(0, 911 * z);
          float h1 = hash(id), h2 = hash(id + ivec2(37, 5)), h3 = hash(id + ivec2(11, 71));
          if (h1 > much) continue;
          float R = 0.12 + 0.14 * h3;
          vec2 o = (fract(g) - (0.30 + 0.40 * vec2(h2, fract(h1 * 57.0)))) / R;
          o += 0.35 * (vec2(vnoise(g * 5.0), vnoise(g * 5.0 + 19.0)) - 0.5);
          float d2 = dot(o, o), on = (1.0 - smoothstep(0.75, 1.0, d2)) * seenK;
          n = normalize(mix(n, normalize(vec3(o * 0.95, sqrt(max(1.0 - 0.8 * d2, 0.05)))), 0.85 * on));
          base = mix(base, vec3(0.70, 0.72, 0.75), 0.8 * on);
          // (its shadow, laid away from the sun)
          vec2 os = o + sunDir.xy / max(sunDir.z, 0.35) * 0.75;
          gSelf = min(gSelf, 1.0 - 0.8 * seenK * (1.0 - smoothstep(0.55, 1.1, dot(os, os))) * (1.0 - on));
        }
      }
      // (what the plough and the wheels throw on the banks' feet)
      base = mix(base, vec3(0.40, 0.385, 0.36), 0.55 * exp(-pow((e - 0.5) / 0.5, 2.0)) * smoothstep(0.35, 0.70, fbm(w / 0.5 + 13.0)));
      float bank = exp(-pow((e - 1.0) / 0.7, 2.0));
      n = normalize(n + vec3(tnS * (1.0 + 0.9 * bank), 0.0));
      occ = 1.0 - 0.15 * bank * fbm(w / 0.3); ggx = 1.0; gSnow = 1.0;
      if (uRutsAt.z > 0.5) {
        // a wheel's track in the soft snow: packed in its floor and a little bluer, crumbled along its lips
        vec2 fall; float d0 = rutAt(w, fall), down_ = smoothstep(0.01, 0.06, d0);
        n = normalize(n + vec3(clamp(fall, -1.4, 1.4) * (0.8 + 0.4 * vnoise(w * 15.0)), 0.0));
        base *= mix(vec3(1.0), vec3(0.80, 0.85, 0.91), down_);
        occ *= 1.0 - 0.35 * smoothstep(0.03, 0.18, d0);
        surfRough = mix(surfRough, 0.62, 0.6 * down_);
      }
    } else if (m == 9) {
      // a stage's ground: the gravel road, the grass that has crept over its edge, and the forest
      // floor, each running into the next in patches. vCol: where the road ends here (Track::roadEdge),
      // its ditch and its ruts, 0..1
      float lane = vUv.y, al = abs(lane);
      float e = al - vCol.r + 0.9 * (fbm(w / 0.9) - 0.5) + 0.55 * (fbm(w / 0.22 + 5.0) - 0.5);
      if (uCover == 1) e = al - vCol.r + 0.22 * (fbm(w / 0.45) - 0.5) + 0.07 * (vnoise(w / 0.07) - 0.5);  // (paved: its edge broken away in bites)
      // (loose stone thins out into the grass, not fades: mixed by the piece, 5 cm and less, where that is wider than a pixel)
      float fineE = 1.0 - smoothstep(0.02, 0.07, max(length(dFdx(w)), length(dFdy(w))));
      float road = uCover == 1 ? 1.0 - smoothstep(-0.03, 0.03 + fwidth(al), e)
                               : 1.0 - smoothstep(-0.40, 0.40, e + (fineE > 0.0 && abs(e) < 0.9 ? fineE * (0.60 * (vnoise(w / 0.022) - 0.5) + 0.35 * (vnoise(w / 0.07 + 3.0) - 0.5)) : 0.0));
      float sand = 0.0, bog = 0.0, rock = 0.0;
      if (uCover == 3) { sand = clamp(vCol.g, 0.0, 1.0); bog = clamp(-vCol.g, 0.0, 1.0); rock = clamp(-vCol.b, 0.0, 1.0); road = max(road, max(max(sand, bog), rock)); }
      float grassy = (1.0 - smoothstep(0.5, 3.0, e + 2.4 * (fbm(w / 2.6 + 13.0) - 0.5))) * smoothstep(0.30, 0.56, fbm(w / 1.7 + 29.0) + 0.10);
      vec3 W = vec3(road, (1.0 - road) * grassy, (1.0 - road) * (1.0 - grassy));
      W = max(W - 0.03, 0.0);
      W /= W.x + W.y + W.z;
      float tracks = 0.0;
      for (int k = 0; k < 4; ++k) {
        float c = (float(k) - 1.5) * 1.75 + 0.25 * sin(vUv.x / 37.0 + float(k));
        tracks += exp(-pow((lane - c) / 0.48, 2.0));
      }
      tracks = min(tracks, 1.0) * (0.70 + 0.30 * fbm(w / 6.0));
      base = vec3(0.0); occ = 0.0; surfRough = 0.0; ggx = 1.0;
      vec2 tnSum = vec2(0.0);
      vec3 al3; vec2 tn2; float r1, ao1;
      if (W.x > 0.0 && uCover == 1) {
        // a hill road's tarmac: older and greyer than a circuit's, mended in lengths, cracked along its edges where nothing
        // holds it, the wheels' lines worn smooth; dirt and stones pulled over the inside of its bends (all priors)
        noTilePbr(0.0, w / 1.3, al3, tn2, r1, ao1);
        // (stones years under traffic are worn down level with the binder: less speckle than the scan's. As warm as the circuits' tarmac, red to
        // green 1.05 as in a real photograph: it was bluer than any of the six of the third set)
        al3 = mix(vec3(0.116, 0.115, 0.112), al3, 0.62);
        vec3 st = al3 * vec3(1.43, 1.37, 1.26) * (0.80 + 0.40 * fbm(vec2(alongN / 13.0, lane / 0.55) + 41.0)) * (0.88 + 0.24 * fbm(w / 6.0));
        float cellP = floor(alongN / 23.0), hp = hash(ivec2(int(cellP), 71)), hq = hash(ivec2(int(cellP), 73)), at0 = alongN - 23.0 * cellP;
        float pw_ = max(fwidth(vUv.x), fwidth(lane)), wob = 0.05 * (fbm(w / 0.7) - 0.5);
        float in_ = hp > 0.55 ? min(min(at0 - 1.0, 4.0 + 17.0 * hq - at0), (hp > 0.88 ? 9.0 : 0.6 + 0.9 * hq) - abs(lane - (hq > 0.5 ? 1.6 : -1.6))) + wob : -1.0;
        st *= mix(1.0, 0.68, smoothstep(-0.5 * pw_, 0.5 * pw_ + 0.01, in_));
        st = mix(st, vec3(0.022), 0.75 * (1.0 - smoothstep(0.03, 0.045 + pw_, abs(in_))) * min(1.0, 0.08 / pw_));
        // the wheels' four lines, dark with rubber and oil, broken along their length, the strips between them paler
        float lines = tracks * (0.55 + 0.9 * fbm(vec2(alongN / 9.0, lane / 0.35) + 77.0));
        st *= 1.14 - 0.62 * min(lines, 1.0);
        // where they have tired it the tarmac is crazed: cells a hand across in patches along a wheel's line, dark in their cracks
        float tired = smoothstep(0.49, 0.56, fbm(vec2(alongN / 11.0, lane / 1.6) + 31.0)) * smoothstep(0.35, 0.75, tracks);
        if (tired > 0.01 && pw_ < 0.05) {
          vec2 cq = w / 0.13 + 0.8 * vec2(vnoise(w * 7.0), vnoise(w * 7.0 + 19.0)), ci = floor(cq), cf = cq - ci;
          float d1 = 9.0, d2 = 9.0;
          for (int i = 0; i < 9; ++i) {
            vec2 g = vec2(float(i % 3 - 1), float(i / 3 - 1));
            ivec2 k = ivec2(ci + g);
            vec2 q = g + vec2(hash(k), hash(k + ivec2(51, 17))) - cf;
            float d = dot(q, q);
            if (d < d1) { d2 = d1; d1 = d; } else d2 = min(d2, d);
          }
          float gapC = (sqrt(d2) - sqrt(d1)) * 0.13, open_ = 0.0075 * max(vnoise(w * 3.0 + 7.0) + 0.5 * vnoise(w * 11.0) - 0.36, 0.03);
          st *= 1.0 - 0.66 * tired * (1.0 - smoothstep(open_, open_ + max(pw_, 0.002), gapC)) * min(1.0, 2.0 * open_ / max(pw_, 1e-4));
        }
        // the joint between its two halves has opened, and here and there a crack beside a wheel's line: single, ragged, tens of metres long, a
        // finger wide where the edges have broken away, closed again in places (widths, how often: priors, after pair 06 of the third set)
        for (int k = 0; k < 3; ++k) {
          float at = k == 0 ? -0.08 : k == 1 ? -1.95 : 2.05, go = (k == 0 ? 1.0 : 0.5) * smoothstep(k == 0 ? 0.44 : 0.56, k == 0 ? 0.52 : 0.64, fbm(vec2(alongN / (k == 0 ? 23.0 : 15.0) + 9.0, 7.0 + 13.0 * float(k)))), wl = max(fwidth(lane), 1e-4);
          if (go <= 0.0 || abs(lane - at) > 0.5 || wl > 0.12) continue;
          float line_ = at + (k == 0 ? 0.10 : 0.55) * (fbm(vec2(alongN / 2.6, 3.0 + float(k))) - 0.5) + 0.05 * (vnoise(vec2(alongN / 0.16, 11.0 + float(k))) - 0.5) + 0.018 * (vnoise(w / 0.035) - 0.5);
          float wide_ = go * (0.004 + 0.022 * smoothstep(0.45, 0.80, vnoise(vec2(alongN / 0.45, 21.0 + float(k)))));
          st *= 1.0 - 0.80 * (1.0 - smoothstep(wide_, wide_ + wl + 0.003, abs(lane - line_))) * min(1.0, 2.0 * wide_ / wl);
        }
        // the middle line in dashes, worn thin
        float pl = max(fwidth(lane), 1e-4), dash = smoothstep(pw_, 0.0, abs(mod(vUv.x, 9.0) - 4.5) - 1.5) * smoothstep(0.05 + pl, 0.05, al) * min(1.0, 0.10 / pl);
        st = mix(st, vec3(0.55, 0.55, 0.52), 0.65 * dash * smoothstep(0.32, 0.62, fbm(w * 1.7 + 9.0)));
        // the edges' lines, 10 cm wide and a hand in from where the tarmac ends, rubbed off the tops of the stones
        float eL = smoothstep(0.05 + pl, 0.05, abs(al - vCol.r + 0.26)) * min(1.0, 0.10 / pl), worn_ = fbm(w * 2.2);
        float bare = smoothstep(0.50, 0.74, 0.5 * vnoise(w * 120.0) + 0.3 * vnoise(w * 47.0) + 0.35 * worn_);
        st = mix(st, vec3(0.66, 0.66, 0.63), 0.80 * eL * smoothstep(0.24, 0.50, worn_) * (1.0 - 0.75 * mix(0.25, bare, 1.0 - smoothstep(0.008, 0.035, pl))));
        // (what cracks the road cracks its paint)
        float cr = fbm(w / 0.9 + 13.0) + 0.06 * fbm(w * 6.0), cw = max(fwidth(cr), 1e-4), brittle = smoothstep(1.2, 0.2, -e) + 0.6 * smoothstep(0.58, 0.70, fbm(w / 15.0));
        st *= 1.0 - 0.55 * min(brittle, 1.0) * (1.0 - smoothstep(0.0, 0.004 + cw, abs(cr - 0.52))) * min(1.0, 0.007 / cw);
        vec3 alG; vec2 tnG; float rG, aoG;
        noTilePbr(1.0, w / 3.0, alG, tnG, rG, aoG);
        float over = vCol.b * exp(-pow(min(e, 0.0) / 1.0, 2.0)) * (0.5 + 0.9 * fbm(w / 0.8 + 5.0));
        over = smoothstep(0.18, 0.62, over + 0.30 * (vnoise(w / 0.05) - 0.5) * (1.0 - smoothstep(0.02, 0.08, pw_)));
        st = mix(st, alG * vec3(0.98, 0.90, 0.80), 0.85 * over);
        base += W.x * st; occ += W.x * mix(ao1, aoG, over); surfRough += W.x * clamp(mix(r1 - 0.12 * tracks, rG, over), 0.45, 1.0);
        tnSum += W.x * mix(tn2, tnG, over);
        gPaved = W.x * (1.0 - over);
      } else if (W.x > 0.0) {
        noTilePbr(1.0, w / 3.0, al3, tn2, r1, ao1);
        // the loose stone the tyres throw off the line lies along the middle and the edge
        float ridge = exp(-pow(lane / 0.55, 2.0)) + exp(-pow((e + 0.45) / 0.40, 2.0));
        if (uCover == 0) al3 *= vec3(0.95, 1.0, 1.13);  // (as grey as the gravel in photographs of Finnish stages)
        vec3 st = mix(al3 * 1.02, al3 * 0.76, tracks) * (0.88 + 0.24 * fbm(w / 8.0)) * (1.0 + 0.05 * ridge);
        // (its edge has soil and needles among the stones, and is no paler than the rest: 0.36 in the picture 06, ours was 0.56. Priors)
        st *= mix(vec3(1.0), vec3(0.66, 0.62, 0.55), smoothstep(-1.1, -0.1, e) * smoothstep(0.30, 0.58, fbm(w / 1.4 + 23.0) + 0.12 * (fbm(w * 4.0) - 0.5)));
        st *= 1.0 - 0.22 * smoothstep(0.68, 0.80, fbm(w / 3.0 + 7.0));
        // what is left to see far off: fines washed pale and stone laid bare in streaks along the road, loose
        // gravel in broken drifts between the wheels' lines, darker damp ground here and there (priors)
        float streak = fbm(vec2(alongN / 11.0, lane / 0.75) + 41.0), patch_ = fbm(w / 4.6 + 19.0);
        st *= (0.82 + 0.36 * streak) * (0.84 + 0.32 * patch_);
        float loose = smoothstep(0.50, 0.66, fbm(vec2(alongN / 3.2, lane / 0.8) + 71.0)) * (1.0 - tracks);
        st *= 1.0 + 0.20 * loose;
        st *= mix(vec3(1.0), vec3(0.74, 0.70, 0.66), smoothstep(0.56, 0.72, fbm(w / 17.0 + 37.0)));
        // stones lying loose on it, where the wheels have thrown them: two sizes, each in a place of its own in its
        // square, as long as it is wider than a pixel or two; past that, only the paler drifts they make (priors).
        // Each throws its shadow from the sun, half as long as a stone half as high as it is wide would (a prior)
        float strewn = clamp(0.75 * ridge + 0.65 * loose + 0.10, 0.0, 1.0) * (1.0 - 0.9 * tracks), pxS = max(length(dFdx(w)), length(dFdy(w)));
        vec2 tnL = vec2(0.0);
        vec2 away = -mat2(0.80, 0.60, -0.60, 0.80) * sunDir.xy / max(sunDir.z, 0.3);
        // (and a third, as big as a fist, few: at 15 to 30 m they and the ridges are all the detail a photograph's road has left. After a
        // generated picture of the moor's road, whose contrast from pixel to pixel there was 0.17 of its mean, ours 0.07: priors)
        for (int k = 0; k < 3; ++k) {
          float cell = k == 0 ? 0.034 : k == 1 ? 0.092 : 0.21, seen = 1.0 - smoothstep(0.22, 0.55, pxS / cell);
          if (seen <= 0.0) continue;
          vec2 q = mat2(0.80, 0.60, -0.60, 0.80) * w / cell + float(k) * 7.3;
          ivec2 id = ivec2(floor(q));
          float h0 = hash(id + 900), h1 = hash(id + ivec2(931, 57)), h2 = hash(id + ivec2(17, 977));
          if (h0 > (k == 2 ? 0.05 + 0.20 * strewn : strewn * (k == 0 ? 0.85 : 0.46))) continue;
          vec2 d = fract(q) - 0.5 - 0.22 * (vec2(h1, h2) - 0.5);
          float turn = 6.283 * h2, c0 = cos(turn), s0 = sin(turn);
          vec2 f = vec2(c0 * d.x + s0 * d.y, (c0 * d.y - s0 * d.x) * (1.2 + 0.6 * h1));
          // (crushed rock: a broken six-sided outline, each side a facet)
          vec3 sides = vec3(f.x, 0.5 * f.x + 0.866 * f.y, 0.5 * f.x - 0.866 * f.y) * (vec3(0.85) + 0.40 * fract(vec3(h1, h2, h0) * 17.3)), as = abs(sides);
          float r = mix(0.18, 0.36, h1) * (k == 2 ? 0.75 : 1.0), e0 = max(as.x, max(as.y, as.z));
          float on = (1.0 - smoothstep(r * 0.86, r, e0)) * seen, under = (1.0 - smoothstep(r, r * 1.30, e0)) * seen;
          vec2 dS = d - 0.5 * r * away;
          vec2 fS = vec2(c0 * dS.x + s0 * dS.y, (c0 * dS.y - s0 * dS.x) * (1.2 + 0.6 * h1));
          float thrown = (1.0 - smoothstep(r * 0.80, r * 1.15, max(abs(fS.x), max(abs(0.5 * fS.x + 0.866 * fS.y), abs(0.5 * fS.x - 0.866 * fS.y))))) * seen;
          st *= 1.0 - max(0.35 * under, 0.62 * thrown * (1.0 - uWet)) * (1.0 - on);
          st = mix(st, vec3(0.280, 0.268, 0.240) * (0.45 + 0.85 * h2) * mix(vec3(1.0), vec3(1.10, 0.98, 0.84), h1) * (0.80 + 0.4 * vnoise(w * 210.0)), on);
          vec2 facet = as.x > as.y && as.x > as.z ? vec2(sign(sides.x), 0.0) : as.y > as.z ? vec2(0.5, 0.866) * sign(sides.y) : vec2(0.5, -0.866) * sign(sides.z);
          facet *= smoothstep(0.30, 0.55, e0 / r) * 0.75;  // (its top flat)
          facet = vec2(c0 * facet.x - s0 * facet.y, s0 * facet.x + c0 * facet.y);
          tnL += (facet + 0.5 * (vec2(h2, h0 * 2.0) - 0.5)) * mat2(0.80, 0.60, -0.60, 0.80) * on;  // (back in the world's axes)
          tn2 *= 1.0 - on;
        }
        st *= 1.0 + 0.08 * strewn;
        gLow = W.x * min(0.35 + 0.65 * tracks + 0.55 * exp(-pow((e + 0.55) / 0.45, 2.0)), 1.0);
        // combed along the way cars go by many wheels, as the snow roads are: ridges of loose stuff a hand or two apart, that wander and
        // break, their crests dry and pale, stones gathered in their hollows (sizes: priors)
        float bent = lane + 0.7 * (fbm(vec2(alongN / 19.0, 5.0)) - 0.5), pxC = max(fwidth(lane), 1e-4), seenC = (1.0 - smoothstep(0.05, 0.20, pxC)) * smoothstep(0.30, 0.60, fbm(vec2(alongN / 12.0, lane / 1.3) + 83.0));
        vec2 qC = vec2(alongN / 3.4, bent / 0.23), qF = vec2(alongN / 1.1, bent / 0.08 + 40.0);
        float cC = vnoise(qC), cF = vnoise(qF);
        float slopeC = 0.040 * (vnoise(qC + vec2(0.0, 0.25)) - cC) / 0.0575 + 0.009 * (vnoise(qF + vec2(0.0, 0.3)) - cF) / 0.024;
        st *= 1.0 + 0.42 * seenC * (cC + 0.5 * cF - 0.75);
        base += W.x * st; occ += W.x * mix(ao1, 1.0, 0.5 * strewn); surfRough += W.x * clamp(mix(r1, 0.76, tracks), 0.62, 1.0);
        tnSum += W.x * (tn2 * mix(1.0, 0.5, tracks) + tnL);
        // the tracks lie some 3 cm lower than what is heaped beside them: their sides toward and away from the light
        float low = 0.0;
        for (int k = 0; k < 4; ++k) {
          float x = (lane - ((float(k) - 1.5) * 1.75 + 0.25 * sin(vUv.x / 37.0 + float(k)))) / 0.48;
          low += 2.0 * x / 0.48 * exp(-x * x);
        }
        vec3 over = normalize(surfaceGrad(vUv.y, normalize(vNrm)) + vec3(1e-6));
        tnSum -= W.x * (0.055 * low * (0.6 + 0.8 * fbm(vec2(alongN / 9.0, 5.0))) + seenC * clamp(slopeC, -0.5, 0.5)) * over.xy;
      }
      if (W.y > 0.0) {
        noTilePbr(2.0, w / 1.35, al3, tn2, r1, ao1);
        turf = W.y;
        vec3 grown = turfTone(al3, w) * (0.80 + 0.36 * fbm(w / 5.0));
        // under trees it grows thin: dead stalks, needles and bare earth show between, more where people walk (how much: a prior, after pair 03,
        // whose ground there is redder than green by 1.35, ours 0.84)
        grown = mix(grown, dot(al3, vec3(0.30, 0.59, 0.11)) * vec3(1.60, 1.17, 0.66), 0.25 + 0.60 * smoothstep(0.36, 0.60, 0.6 * fbm(w / 2.3 + 11.0) + 0.4 * fbm(w / 0.5 + 3.0)));
        if (uCover == 1) {  // (broken stone along the tarmac's edge)
          vec3 alG; vec2 tnG; float rG, aoG;
          noTilePbr(1.0, w / 3.0, alG, tnG, rG, aoG);
          float bare = 1.0 - smoothstep(0.15, 0.75, e + 0.7 * (fbm(w / 0.5 + 9.0) - 0.5));
          grown = mix(grown, alG * 0.85, bare); tn2 = mix(tn2, tnG, bare); r1 = mix(r1, rG, bare); turf *= 1.0 - bare;
        }
        base += W.y * grown; occ += W.y * ao1; surfRough += W.y * clamp(r1, 0.72, 1.0);
        tnSum += W.y * tn2 * 0.75;
      }
      if (W.z > 0.0) {
        noTilePbr(3.0, w / 2.0, al3, tn2, r1, ao1);
        // (within some 4 to 14 m of the road the sun gets in: dry needles and twigs lie there, paler, and little moss. A prior)
        float deepIn = smoothstep(4.0, 14.0, e);
        base += W.z * woodTone(mix(dot(al3, vec3(0.30, 0.59, 0.11)) * vec3(1.62, 1.28, 0.88), al3, 0.25 + 0.75 * deepIn), w, deepIn); occ += W.z * ao1; surfRough += W.z * clamp(r1, 0.76, 1.0);
        tnSum += W.z * tn2 * 0.8;
      }
      float pxT = max(length(dFdx(w)), length(dFdy(w)));
      if (1.0 - W.x > 0.15 && pxT < 0.12) {  // (0.12: the thickest are gone)
        // what the trees have dropped: twigs a hand or two long, and branches of a metre and more, bent, bare and grey, thick in places;
        // each round, lit on one side, its shade on the ground beside it (how many, and their sizes: priors, after photographs of pine woods)
        float many = (W.z + 0.35 * W.y) * smoothstep(0.30, 0.55, fbm(w / 5.0 + 61.0));
        for (int k = many <= 0.0 ? 3 : pxT > 0.04 ? 2 : pxT > 0.0175 ? 1 : 0; k < 3; ++k) {
          float cell = k == 0 ? 0.36 : k == 1 ? 0.62 : 1.9, thick = k == 0 ? 0.0035 : k == 1 ? 0.008 : 0.024, seen = 1.0 - smoothstep(1.2 * thick, 5.0 * thick, pxT);
          vec2 q = w / cell + 3.7 * float(k); ivec2 id = ivec2(floor(q)) + ivec2(0, 377 * k);
          float h0 = hash(id);
          if (h0 > many * (k == 2 ? 0.85 : 0.92)) continue;
          float h1 = hash(id + ivec2(53, 7)), h2 = hash(id + ivec2(19, 83));
          float turn = 6.2832 * h1, c0 = cos(turn), s0 = sin(turn);
          vec2 d = (fract(q) - 0.5) * cell, f = vec2(c0 * d.x + s0 * d.y, c0 * d.y - s0 * d.x);
          float half_ = cell * (0.28 + 0.20 * h2);
          if (abs(f.y) > 0.6 * half_ || abs(f.x) > half_) continue;  // (clear of it and its shoot)
          float t = clamp(f.x / half_, -1.0, 1.0);
          float R = thick * (1.0 - 0.45 * (0.5 + 0.5 * t)), mid = cell * (0.10 * (h2 - 0.5) * (1.0 - t * t) + 0.018 * (fbm(vec2(5.0 * t + 40.0 * h1, h0 * 90.0)) - 0.5));
          float x = f.y - mid, ends = 1.0 - smoothstep(half_ * 0.94, half_, abs(f.x));
          // (a side shoot from its middle, on most)
          vec2 g = vec2(f.x - 0.1 * half_, x) ; float along2 = 0.80 * g.x + 0.60 * g.y * sign(h2 - 0.5), side = 0.80 * g.y * sign(h2 - 0.5) - 0.60 * g.x;
          if (h0 < 0.6 * many && along2 > 0.0 && along2 < 0.55 * half_ && abs(side) < abs(x)) { x = side; R *= 0.6; ends = 1.0; }
          float aa = 0.6 * pxT, on = ends * seen * (1.0 - smoothstep(R - aa, R + aa, abs(x))) * min(1.0, 1.4 * R / max(aa, 1e-5));
          vec2 sideways = vec2(-s0, c0);
          float toSun = dot(sideways, sunDir.xy) / max(sunDir.z, 0.35);
          float shade = ends * seen * (1.0 - smoothstep(R, 2.2 * R + aa, abs(x + 1.3 * R * toSun)));
          base *= 1.0 - 0.55 * shade * (1.0 - on) * (1.0 - W.x);
          base = mix(base, mix(vec3(0.155, 0.128, 0.100), vec3(0.085, 0.060, 0.042), h2) * (0.75 + 0.5 * fbm(vec2(f.x * 40.0, x * 600.0))), on * (1.0 - W.x));
          tnSum += sideways * clamp(x / R, -1.0, 1.0) * 1.1 * on;
          turf *= 1.0 - on;
        }
      }
      base *= mix(1.0, 0.66 + 0.38 * fbm(w / 11.0), 1.0 - W.x);  // dappled canopy shade
      if (uCover == 3) {
        // a quarry's trail: browner than a gravel road; dry sand, black wet mud, and grey stone where it stands bare
        base *= mix(vec3(1.0), vec3(0.88, 0.70, 0.55), W.x);
        float grain = 0.90 + 0.20 * vnoise(w * 60.0);
        base = mix(base, vec3(0.315, 0.235, 0.145) * (0.85 + 0.30 * fbm(w / 0.8)) * grain, smoothstep(0.15, 0.75, sand + 0.5 * (fbm(w / 0.5) - 0.5)));
        tnSum = mix(tnSum, vec2(0.10 * sin(w.x * 34.0 + 9.0 * fbm(w * 1.3)), 0.04 * sin(w.y * 21.0)), 0.8 * sand);
        if (rock > 0.0) {
          vec3 alR; vec2 tnR; float rR, aoR;
          noTilePbr(4.0, vWorld.xy / 1.1 + vWorld.z * 0.7, alR, tnR, rR, aoR);
          vec3 stone = alR * vec3(0.60, 0.56, 0.50) * (0.50 + 0.80 * fbm(vWorld.xy / 0.35 + vWorld.z * 2.0));
          float bare = smoothstep(0.35, 0.65, rock + 0.25 * (fbm(w / 0.15) - 0.5));
          // its own relief, which the ground's mesh is too coarse for: broken faces some 0.45 m across, each leaning its own way, cracks between
          vec2 q = vWorld.xy / 0.46 + vWorld.z * vec2(1.4, 1.0) + 0.9 * vec2(fbm(w / 0.3), fbm(w / 0.3 + 7.0)), qi = floor(q);
          float d1 = 9.0, d2 = 9.0; vec2 lean = vec2(0.0);
          for (int k = 0; k < 9; ++k) {
            vec2 c = qi + vec2(k % 3 - 1, k / 3 - 1), h = vec2(vnoise(c * 7.31 + 0.5), vnoise(c * 5.17 + 40.5)), to = c + h - q;
            float dd = dot(to, to);
            if (dd < d1) { d2 = d1; d1 = dd; lean = 2.0 * h - 1.0; } else d2 = min(d2, dd);
          }
          float crack = (1.0 - smoothstep(0.01, 0.07, sqrt(d2) - sqrt(d1))) * smoothstep(0.40, 0.62, fbm(w / 0.6 + 21.0)), near = 1.0 - smoothstep(0.05, 0.25, fwidth(q.x) + fwidth(q.y));
          tnR = tnR * 1.6 + near * 0.28 * lean; stone *= (0.92 + 0.16 * fract(lean.x * 9.7)) * (1.0 - 0.45 * near * crack); aoR *= 1.0 - 0.4 * near * crack;
          // earth carried onto it: most where wheels climb and on what lies level, smeared up a face, and caught in its hollows
          float way = abs(abs(lane + 0.35 * (fbm(vec2(vUv.x / 5.0, 3.0)) - 0.5)) - 0.80) / 0.22, wheel = exp(-way * way), lies = smoothstep(0.75, 0.95, n.z);
          float caught = fbm(w / 0.45) + 0.35 * (fbm(vWorld.xy / 0.06 + vWorld.z * 9.0) - 0.5) + 0.12 * near * crack;
          float earth = smoothstep(0.56, 0.74, caught + 0.20 * wheel + 0.06 * lies - 0.04);
          stone = mix(stone, 0.45 * stone + 0.45 * base, 0.5 + 0.5 * wheel);  // (and a film of it all over)
          bare *= 1.0 - 0.92 * earth;
          base = mix(base, stone, bare); tnSum = mix(tnSum, tnR * 1.4, bare); surfRough = mix(surfRough, rR, bare); occ = mix(occ, aoR, bare);
        }
        if (bog > 0.0) {
          float at_ = smoothstep(0.20, 0.70, bog + 0.4 * (fbm(w / 0.6) - 0.5));
          base = mix(base, vec3(0.105, 0.074, 0.048) * (0.75 + 0.5 * fbm(w / 0.35)), at_);
          gMud = 0.85 * at_; gBog = at_; surfRough = mix(surfRough, 0.55, at_); occ = mix(occ, 1.0, 0.6 * at_);
        }
        if (vCol.g > 2.5) {  // liquid mud, churned and slumped
          float lump = fbm(w / 0.42);
          base = vec3(0.108, 0.076, 0.049) * (0.62 + 0.75 * lump); gMud = 0.8; gBog = 1.0; occ = 0.75 + 0.5 * min(lump, 0.5); surfRough = 0.42;
          tnSum = 1.6 * vec2(fbm((w + vec2(0.05, 0.0)) / 0.42) - lump, fbm((w + vec2(0.0, 0.05)) / 0.42) - lump) / 0.12;
        }
        if (uRutsAt.z > 0.5 && sand + bog > 0.02) {
          // where wheels have been: the rut's walls in their own light, its floor pressed smooth and, in mud, wet
          vec2 fall; float d0 = rutAt(w, fall);
          float down_ = smoothstep(0.005, 0.05, d0);
          tnSum = mix(tnSum, 0.35 * tnSum, down_) + clamp(fall, -1.2, 1.2) * (0.85 + 0.3 * vnoise(w * 17.0));
          // (the tread's lugs, 6 cm apart, printed in its floor)
          float lug = down_ * (1.0 - smoothstep(0.015, 0.035, fwidth(vUv.x))) * smoothstep(0.35, 0.65, vnoise(w * 4.0) + 0.25);
          tnSum += lug * 0.30 * cos(vUv.x * 104.7 + (lane > 0.0 ? 1.0 : -1.0) * 6.0 * abs(fract(lane * 4.0) - 0.5)) * normalize(vec2(dFdx(vUv.x) * dFdy(w.y) - dFdy(vUv.x) * dFdx(w.y), dFdy(vUv.x) * dFdx(w.x) - dFdx(vUv.x) * dFdy(w.x)) + 1e-7);  // (the way the trail goes)
          base *= 1.0 - (bog > sand ? 0.30 : 0.34) * down_;
          base *= 1.0 + 0.10 * smoothstep(0.004, 0.02, -d0);  // (what is heaped beside it, loose and dry)
          occ *= 1.0 - 0.45 * smoothstep(0.03, 0.18, d0);
          if (bog > sand) surfRough = mix(surfRough, 0.35, 0.6 * down_);
        }
        if (vCol.g > 1.5 && vCol.g < 2.5) { base = mix(vec3(0.135, 0.105, 0.065) * (0.8 + 0.4 * fbm(w * 0.35 + 9.0)), vec3(0.62, 0.60, 0.55), smoothstep(0.25, 0.75, vCol.r - 99.0 + 0.6 * (fbm(w / 0.3) - 0.5))); tnSum = vec2(0.0); gMud = 1.0; gBog = 2.0; occ = 1.0; surfRough = 0.1; }
      }
      n = normalize(n + vec3(tnSum, 0.0));
      if (uSoak > 0.0 && (uCover != 3 || abs(vCol.g) < 1.5)) {  // (not a ford or a bog, which are wet already)
        // mud, where Track::query has the ground soft: the gutter, the ditch's bottom, a little in the ruts
        float g = (al - vCol.r - 0.25) / 0.6, d = (al - uRoadHalf - 2.1) / 0.9;
        float ditch = uCover == 3 ? 0.0 : vCol.g;  // (a 4x4 course's says sand or mud there)
        float soft = max((0.55 + 0.45 * ditch) * exp(-g * g), ditch * exp(-d * d));
        for (int k = 1; k < 3; ++k) {
          float q = (lane - (float(k) - 1.5) * 1.75 - 0.25 * sin(vUv.x / 37.0 + float(k))) / 0.4;
          if (uCover == 0) soft = max(soft, 0.6 * vCol.b * exp(-q * q));
        }
        if (uCover == 1) soft *= 1.0 - gPaved;
        gMud = clamp(uSoak * soft * (0.55 + 0.9 * fbm(w / 1.3 + 3.0)), 0.0, 1.0);
        float cover = smoothstep(0.12, 0.60, gMud);
        base = mix(base, vec3(0.150, 0.108, 0.070) * (0.75 + 0.5 * fbm(w / 0.35)), 0.85 * cover);
        n = normalize(mix(n, normalize(vNrm), 0.6 * cover));
        occ = mix(occ, 1.0, 0.7 * cover);
        if (uRutsAt.z > 1.5) {
          // where wheels have cut into it: walls in their own light, a wet floor
          vec2 fall; float d0 = rutAt(w, fall), down_ = smoothstep(0.004, 0.03, d0);
          // (the cells, 12 cm, lay its walls back: steeper here, as cut)
          n = normalize(n + vec3(clamp(2.2 * fall, -1.0, 1.0) * (0.75 + 0.5 * vnoise(w * 17.0)), 0.0));
          float lug = (1.0 - smoothstep(0.02, 0.05, fwidth(vUv.x))) * cos(vUv.x * 104.7 + 2.0 * vnoise(w * 9.0));  // (its tread's print)
          base = mix(base, vec3(0.066, 0.046, 0.030) * (1.0 + 0.30 * lug), 0.9 * down_);
          base *= 1.0 + 0.25 * smoothstep(0.001, 0.006, -d0);
          gMud = max(gMud, 0.85 * down_); occ *= 1.0 - 0.45 * smoothstep(0.01, 0.06, d0);
        }
      }
    } else if (m == 3) {
      // kerb blocks 1 m long, red and white, weathered concrete detail under chipped paint
      vec3 albK; vec2 tnK; float rK, aoK;
      noTilePbr(4.0, w / 1.5, albK, tnK, rK, aoK);
      vec2 dK;
      vec4 kt = noTile(3.0, w / 1.2, dK);
      float blk = floor(vUv.x / 1.0);
      float fw = fwidth(vUv.x);
      float halfW = max(fw * 0.5, 1e-4);
      // analytically box-filtered 2 m period square wave (no harsh aliasing)
      float x0 = vUv.x * 0.5 - halfW * 0.5, x1 = vUv.x * 0.5 + halfW * 0.5;
      float f0 = floor(x0), f1 = floor(x1);
      float i0 = f0 * 0.5 + min(x0 - f0, 0.5);
      float i1 = f1 * 0.5 + min(x1 - f1, 0.5);
      float redF = clamp((i1 - i0) / max(x1 - x0, 1e-5), 0.0, 1.0);
      float hb = hash(ivec2(int(blk), vUv.y > 0.0 ? 5 : 9));
      vec3 redPaint = vec3(0.44, 0.130, 0.112) * (0.80 + 0.32 * hb);
      vec3 whtPaint = vec3(0.68, 0.665, 0.625) * (0.84 + 0.22 * hb);
      vec3 paint = mix(whtPaint, redPaint, redF);
      float wornK = (1.0 - smoothstep(0.2, 1.1, abs(vUv.y) - uRoadHalf)) * smoothstep(0.45, 0.75, fbm(w / 1.7 + 19.0));
      float chip = 1.0 - smoothstep(0.24, 0.39, kt.a - 0.22 * wornK);
      base = mix(paint, albK * 0.78 * (0.82 + 0.36 * fbm(w * 5.0)), chip) * mix(1.0, 0.45 + 0.55 * aoK, 0.55);
      float nearK = 1.0 - smoothstep(0.08, 0.35, fw);
      float joint = 1.0 - smoothstep(0.0, 0.025 + fw * 0.25, abs(fract(vUv.x) - 0.5) - 0.475);
      base *= 1.0 - 0.38 * joint * nearK;
      // rubber scrubbed off on it by the tyres that ride it: most on the road's side, dragged along the way they go in
      // broken streaks, heavier on some blocks than others; little of it at the back (strengths: priors, after photographs)
      float inK = abs(vUv.y) - uRoadHalf, fy = max(fwidth(vUv.y), 1e-4);
      float reach = 0.30 + 0.75 * fbm(vec2(vUv.x / 14.0, vUv.y > 0.0 ? 5.0 : 61.0));
      float drag = 0.60 * vnoise(vec2(vUv.x * 1.7, vUv.y * 13.0)) + 0.40 * vnoise(vec2(vUv.x * 5.0, vUv.y * 41.0) + 7.0);
      drag = mix(0.5, drag, 1.0 - smoothstep(0.04, 0.16, fy));
      float ridden = (1.0 - smoothstep(0.35 * reach, 1.25 * reach, inK)) * (0.35 + 0.65 * hash(ivec2(int(blk), vUv.y > 0.0 ? 23 : 29)));
      // (it catches on the concrete's grain and misses its hollows)
      float grainK = mix(0.5, 0.55 * vnoise(vec2(vUv.x * 38.0, vUv.y * 90.0)) + 0.45 * kt.a, 1.0 - smoothstep(0.008, 0.05, fy));
      float scrub = ridden * smoothstep(0.42, 0.60, 0.62 * drag + 0.38 * grainK + 0.14 * ridden);
      base = mix(base, vec3(0.040, 0.038, 0.037), 0.80 * scrub);
      vec3 along = normalize(surfaceGrad(vUv.x, n) + vec3(1e-6));
      n = normalize(n - 0.36 * nearK * cos(6.2831853 * vUv.x / 0.45) * along + vec3(tnK * mix(0.18, 0.40, chip), 0.0));
      surfRough = mix(0.52, clamp(rK, 0.7, 1.0), chip);
      spec = 0.20 * (1.0 - chip);
    } else if (m == 6) {
      // precast concrete & Jersey barriers: warm weathered wa_concrete map, 4 m seams,
      // formwork tie-holes, forklift pockets, rain streaks & bumper rubber scuffs
      vec2 uv = vUv;
      vec3 along = normalize(surfaceGrad(uv.x, n) + vec3(1e-6));
      vec3 albW; vec2 tnW; float rW, aoW;
      noTilePbr(4.0, uv / 2.2, albW, tnW, rW, aoW);
      float sec = floor(uv.x / 4.0);
      float fu4 = fract(uv.x / 4.0);
      float hs = hash(ivec2(int(sec), 71)), hs2 = hash(ivec2(int(sec), 73));
      bool isGrey = abs(vCol.r - vCol.b) < 0.08;
      vec3 cBase = isGrey ? albW * 1.15 : vCol * mix(vec3(1.0), albW * 1.5, 0.5);
      base = cBase * (0.86 + 0.24 * hs);
      if (isGrey && vCol.r > 0.72) {
        // painted white, each block a little apart in age; flaked to the concrete along its foot and its edges (priors)
        float flake = smoothstep(0.62, 0.70, 0.55 * fbm(uv * vec2(1.6, 2.4) + hs * 30.0) + 0.25 * vnoise(uv * 23.0) + 0.20 * vnoise(uv * 61.0) + 0.16 * (1.0 - smoothstep(0.05, 0.30, uv.y)));
        base = mix(vec3(0.70, 0.695, 0.665) * (0.90 + 0.12 * hs) * (0.80 + 0.20 * aoW), base, flake);
      }
      occ = aoW; ggx = 1.0;
      float vert = 1.0 - abs(n.z);
      float dirt = (1.0 - smoothstep(0.0, 0.46, uv.y)) * (0.55 + 0.45 * fbm(vec2(uv.x * 1.4, uv.y * 4.0)));
      base = mix(base, vec3(0.15, 0.13, 0.10), 0.65 * dirt * vert);
      float rain = vnoise(vec2(uv.x * 3.8, 0.3)) * smoothstep(0.4, 1.05, uv.y);
      base *= 1.0 - 0.18 * rain * vert;
      float slot = step(uv.y, 0.15) * (step(abs(fu4 - 0.24), 0.048) + step(abs(fu4 - 0.76), 0.048)) * vert;
      base = mix(base, vec3(0.03, 0.03, 0.035), 0.90 * min(slot, 1.0));
      float tieD = min(length(vec2((fu4 - 0.25) * 4.0, uv.y - 0.72)), length(vec2((fu4 - 0.75) * 4.0, uv.y - 0.72)));
      float tieHole = (1.0 - smoothstep(0.018, 0.030, tieD)) * vert;
      base = mix(base, vec3(0.05, 0.045, 0.04), 0.82 * tieHole);
      float scuff = step(0.48, hs2) * exp(-pow((uv.y - 0.38 - 0.24 * hs) / 0.12, 2.0))
                  * smoothstep(0.40, 0.60, fbm(vec2(uv.x * 0.8, uv.y * 7.0) + hs * 20.0));
      base = mix(base, vec3(0.022), 0.78 * scuff * vert);
      // rust, from the lifting loops at the top and the steel where the edge has spalled: wide at its source, thinning as it runs down, on half the sections
      // (how much: a prior, after pair 05)
      if (fract(hs2 * 7.0 + hs) > 0.5) {
        float xr = 4.0 * (fu4 - (fract(hs * 13.0) > 0.5 ? 0.25 : 0.75)) + 0.3 * (fract(hs2 * 57.0) - 0.5) + 0.05 * (vnoise(vec2(uv.y * 5.0, sec)) - 0.5);
        float run = smoothstep(0.55 - 0.5 * fract(hs * 41.0), 0.80, uv.y), streak = smoothstep(0.30, 0.62, vnoise(vec2(xr * 34.0 + 9.0 * hs, uv.y * 1.6)));
        float rust = run * (0.25 + 0.75 * streak) * smoothstep(0.07 + 0.24 * run, 0.03, abs(xr));
        base = mix(base, vec3(0.27, 0.125, 0.050) * (0.7 + 0.5 * vnoise(uv * 30.0)), 0.75 * rust);
      }
      float joint = 1.0 - smoothstep(0.008, 0.034, abs(fu4 - 0.5) * -4.0 + 2.0);
      base *= 1.0 - 0.78 * joint;
      n = normalize(n + (along * tnW.x + vec3(0.0, 0.0, 1.0) * tnW.y * vert) * 0.38);
      surfRough = clamp(rW, 0.72, 1.0);
      spec = 0.06;
    } else if (m == 7) {
      // stacked tyres. The face is a window on to rows of stacks 0.6 m across: the ray is followed to the round
      // tyre it meets, so they stand apart and turn as one drives past
      vec2 uv = vUv;
      const float P = 0.6, R = 0.297, H = 0.21;  // a stack's pitch and radius; a tyre's height
      const vec3 rubberC = vec3(0.030, 0.030, 0.032);
      float px = max(fwidth(uv.x), fwidth(uv.y));
      if (abs(n.z) < 0.5) {
        vec3 along = normalize(surfaceGrad(uv.x, n) + vec3(1e-6)), nIn = -n;
        vec3 rd = normalize(vWorld - uEye);
        vec3 ld = vec3(dot(rd, along), max(dot(rd, nIn), 0.02), rd.z);
        float tHit = 1e9, cHit = 0.0, row = 0.0, depHit = 0.31;
        // the near row, then the one behind it, half a pitch along
        for (int k = 0; k < 2 && tHit > 1e8; ++k) {
          float dep0 = k == 0 ? 0.31 : 0.83, sh = k == 0 ? 0.0 : 0.5;
          float c0 = floor((uv.x + ld.x / ld.y * (dep0 - R)) / P - sh);
          for (int q = -1; q <= 1; ++q) {
            // (no stack stands quite in line: up to 5 cm back)
            float dep = dep0 + 0.05 * hash(ivec2(int(c0) + q, 71 + k));
            vec2 o = vec2(uv.x - (c0 + float(q) + 0.5 + sh) * P, -dep);
            float A = dot(ld.xy, ld.xy), B = dot(o, ld.xy), C = dot(o, o) - R * R, D = B * B - A * C;
            if (D > 0.0) {
              float t = (-B - sqrt(D)) / A;
              if (t > -0.02 && t < tHit) { tHit = t; cHit = c0 + float(q); row = float(k); depHit = dep; }
            }
          }
        }
        vec3 mean = rubberC * 0.9;
        // painted in blocks of five stacks: white, bare, red, bare
        float block = mod(floor((cHit + 0.01) / 5.0), 4.0);
        vec3 paint = block < 0.5 ? vec3(0.62, 0.62, 0.59) : block < 1.5 ? rubberC : block < 2.5 ? vec3(0.42, 0.045, 0.035) : rubberC;
        vec3 far = (block < 0.5 || (block > 1.5 && block < 2.5) ? paint * 0.60 : vec3(0.062, 0.059, 0.055)) + vec3(0.016, 0.013, 0.010);
        if (tHit < 1e8) {
          float zz = uv.y + tHit * ld.z;
          if (zz < 0.0) { base = vec3(0.10, 0.09, 0.07); occ = 0.35; }  // the ground between them
          else {
            vec2 hp = vec2(uv.x + tHit * ld.x - (cHit + 0.5 + 0.5 * row) * P, tHit * ld.y - depHit);
            float tier = floor(zz / H), fz = fract(zz / H);
            float h = hash(ivec2(int(cHit) + 400 * int(row), int(tier)));
            // each a little out of line with the one below
            vec2 rad = normalize(hp + 0.11 * vec2(h - 0.5, fract(h * 7.0) - 0.5));
            float round_ = 2.0 * fz - 1.0;
            vec3 nn = along * rad.x + nIn * rad.y + vec3(0.0, 0.0, 1.0) * sign(round_) * pow(abs(round_), 2.2) * 1.5;
            float ang = atan(rad.x, -rad.y);
            float detail = 1.0 - smoothstep(0.006, 0.02, px);
            // the tread faces out: grooves round it, and short slanted cuts at its shoulders; the paint is
            // rubbed through where cars and boots have been
            float gw = max(fwidth(round_), 0.02), ar = abs(round_);
            float tread = 1.0 - smoothstep(0.05, 0.05 + gw, min(ar, abs(ar - 0.36)));
            float cutA = abs(fract(ang * 8.0 + 0.9 * ar + 0.5 * step(0.0, round_)) - 0.5);
            tread = max(tread, (1.0 - smoothstep(0.05, 0.13, cutA)) * step(0.42, ar) * step(ar, 0.80));
            float worn = 0.75 * smoothstep(0.50, 0.78, 0.6 * fbm(vec2(ang * 5.0 + cHit * 3.1, zz * 22.0 + tier)) + 0.4 * fbm(vec2(ang * 1.3 + cHit * 1.7, zz * 4.0)) + 0.12 * h);
            // bare rubber bleaches grey out of doors, each tyre by its own age (0.035 to 0.11: priors)
            vec3 old_ = mix(vec3(0.035, 0.035, 0.037), vec3(0.112, 0.108, 0.102), h * h) * (0.75 + 0.5 * fbm(vec2(ang * 4.0 + cHit, zz * 9.0)));
            base = mix(block < 0.5 || (block > 1.5 && block < 2.5) ? paint * (0.80 + 0.28 * fract(h * 13.0)) : old_, old_, worn) * (1.0 - 0.6 * tread * detail);
            // dust off the trap lies where a shoulder faces up, and streaks down from there
            float dusty = smoothstep(0.35, 0.95, round_) * (0.45 + 0.55 * fbm(vec2(ang * 6.0 + 3.0 * cHit, tier * 3.7))) + 0.22 * smoothstep(0.55, 0.8, fbm(vec2(ang * 14.0 + cHit * 5.0, zz * 2.0)));
            base = mix(base, vec3(0.30, 0.25, 0.185), 0.62 * min(dusty, 1.0));
            base = mix(base, vec3(0.16, 0.14, 0.11), 0.45 * (1.0 - smoothstep(0.0, 0.35, zz)));  // splashed dirt
            // dark in the grooves between tyres and deep between the stacks
            float groove = smoothstep(1.0, 0.80, abs(round_));
            // how much of the day there is between the stacks: seen from above, the way out from here past the two that stand
            // beside it (for the row behind, the two before it); what they send back again is a prior (0.7 of their colour)
            float at_ = atan(hp.x, -hp.y), hi = at_ + 1.5708, lo = at_ - 1.5708, lit = 1.0;
            vec3 sunL = vec3(dot(sunDir, along), dot(sunDir, nIn), sunDir.z);
            float flat_ = max(length(sunL.xy), 1e-3);
            for (int q = 0; q < 2; ++q) {
              float sg = q == 0 ? 1.0 : -1.0;
              vec2 o = (row < 0.5 ? vec2(sg * P, 0.0) : vec2(sg * 0.5 * P, -0.52)) - hp;
              float al = atan(o.x, -o.y), hw = asin(min(R / length(o), 1.0));
              if (q == 0) hi = min(hi, al - hw); else lo = max(lo, al + hw);
              // and the shadow each throws, as the sun goes past it
              vec2 to = sunL.xy / flat_;
              float t = dot(o, to);
              if (t > 0.0 && zz + t * sunL.z / flat_ < 1.05) lit *= smoothstep(R - 0.010, R + 0.010, abs(o.x * to.y - o.y * to.x));
            }
            float open_ = clamp(0.5 * (sin(hi - at_) - sin(lo - at_)), 0.0, 1.0) * mix(0.12, 1.0, groove);
            float gives = 0.7 * dot(paint, vec3(0.33));
            occ = max(open_ / (1.0 - gives * (1.0 - open_)), 0.03);
            lit *= mix(1.0, groove, clamp(1.4 * sunL.z, 0.0, 1.0));  // (the tyre above hangs over its groove)
            // (far off, their mean)
            occ = mix(occ, 0.62, smoothstep(0.10, 0.40, px)); gSelf = mix(lit, 0.75, smoothstep(0.10, 0.40, px));
            stack = 1.0;
            n = normalize(mix(nn, n, smoothstep(0.05, 0.25, px)));
          }
        } else { base = rubberC * 0.15; occ = 0.1; }
        base = mix(base, far, smoothstep(0.10, 0.40, px));
      } else {
        // from above: rings round dark holes
        vec2 c = vec2(fract(uv.x / P) * P - 0.5 * P, uv.y - 0.31);
        float r = length(c), block = mod(floor(uv.x / P / 5.0), 4.0);
        vec3 paint = block < 0.5 ? vec3(0.62, 0.62, 0.59) : block < 1.5 ? rubberC : block < 2.5 ? vec3(0.42, 0.045, 0.035) : rubberC;
        float aa = max(px, 0.004), tyre = smoothstep(0.165 - aa, 0.165 + aa, r) * (1.0 - smoothstep(R - aa, R + aa, r));
        base = mix(rubberC * 0.12, mix(paint, rubberC, smoothstep(0.45, 0.7, fbm(uv * 5.0))), tyre);
        occ = mix(0.15, 1.0, tyre);
        n = normalize(n + 0.9 * tyre * clamp((r - 0.231) / 0.066, -1.0, 1.0) * vec3(normalize(surfaceGrad(uv.x, n) + vec3(1e-6)).xy * c.x / max(r, 1e-3), 0.0));
      }
      spec = 0.04; surfRough = 0.9;
    } else if (m == 8) {
      // the belt strapped round the tyres: rubberised fabric, a bolted strip
      // every 1.2 m with the belt sagging between, grime low down
      vec2 uv = vUv;
      vec3 along = normalize(surfaceGrad(uv.x, n) + vec3(1e-6));
      vec4 ft = noTile(3.0, uv / 0.8);
      base = vCol * mix(vec3(1.0), ft.rgb * 2.0, 0.6);
      float fu = fract(uv.x / 1.2);
      float strip = step(abs(fu - 0.5), 0.03);
      float bolt = strip * step(length(vec2((fu - 0.5) * 1.2, fract(uv.y / 0.18) * 0.18 - 0.09)), 0.012);
      base = mix(base, vec3(0.30, 0.30, 0.31), strip * 0.85);
      base = mix(base, vec3(0.6), bolt);
      float dirt = (1.0 - smoothstep(0.15, 0.55, uv.y)) * fbm(vec2(uv.x * 2.0, uv.y * 5.0));
      base = mix(base, vec3(0.14, 0.12, 0.10), 0.5 * dirt);
      n = normalize(n + 0.25 * sin(6.2831853 * fu) * along);
      spec = 0.06 + 0.3 * strip;
    } else if (m == 5) {
      // marks: vCol = (opacity, soil?, lateral -1..1). Gravel/soil ruts have a
      // damp trough and lighter loose shoulders; tarmac skids show ribbed tread.
      float edge = abs(vCol.b);
      float feather = 1.0 - smoothstep(0.58, 1.0, edge);
      if (vCol.g > 1.5) {
        // a drifter's zones: road paint, thin and scuffed; the clips red, the outside's zones white (their wear: a prior)
        float left = smoothstep(0.22, 0.60, fbm(w * 2.7 + 5.0) * 0.7 + 0.45 * vnoise(w * 23.0));
        base = (vCol.b < 0.0 ? vec3(0.50, 0.045, 0.030) : vec3(0.62, 0.62, 0.59)) * (0.82 + 0.25 * fbm(w * 1.1));
        alpha = 0.9 * (0.35 + 0.65 * left);
      } else if (vCol.g > 0.5) {
        vec3 trough = vec3(0.24, 0.20, 0.15);
        vec3 ridge = vec3(0.42, 0.37, 0.30);
        if (uCover == 2) { trough = vec3(0.50, 0.54, 0.60); ridge = vec3(0.80, 0.82, 0.85); gSnow = 1.0; }
        float shMask = smoothstep(0.58, 0.78, edge) * (1.0 - smoothstep(0.86, 1.0, edge));
        float gr = 0.72 + 0.50 * vnoise(w * 14.0);
        base = mix(trough, ridge, shMask * 0.75) * (uTrackKind == 2 ? 1.0 - 0.45 * uSoak : 1.0) * (0.85 + 0.30 * fbm(w * 4.5)) * gr;
        float ragged = smoothstep(0.20, 0.65, fbm(w * 7.5) + 0.45 * feather);
        alpha = clamp(vCol.r * 0.85, 0.0, 0.78) * feather * ragged;
        if (uRutsAt.z > 0.5) { vec2 fall; alpha *= 1.0 - smoothstep(0.002, 0.012, rutAt(w, fall)); }  // (the ground itself is drawn pressed down there)
      } else {
        // (near to, the tread's grooves show, and rubber laid in streaks and skips: priors)
        float near = 1.0 - smoothstep(0.008, 0.03, max(length(dFdx(w)), length(dFdy(w))));
        float rib = mix(0.80, 0.30 + 0.70 * smoothstep(-0.55, -0.05, cos(vCol.b * 18.85)), near) * mix(1.0, 0.65 + 0.7 * vnoise(vec2(vCol.b * 9.0, dot(w, vec2(1.3, 1.7)))), near);
        float sh = 0.85 + 0.25 * smoothstep(0.35, 0.75, edge);
        base = vec3(0.032, 0.032, 0.034);
        alpha = clamp(vCol.r * 1.15, 0.0, 0.74) * feather * rib * sh * (0.72 + 0.28 * vnoise(w * 11.0));
      }
    }
  }
  if (uUnlit > 0.5) { frag = vec4(base, 1.0); return; }
  // Wet: water soaks into porous surfaces and darkens them (Lekner & Dorf 1988:
  // the film's internal reflection; the strengths here are priors), and leaves
  // a film that makes the road glossy. Standing water gathers in hollows of
  // the tarmac, kerb and rubber; raindrops ring its surface.
  // oil: a dark glossy film, rainbow-tinted where it floats on water; or
  // covered by a mat of pale cement dust
  float oil = 0.0, dust = 0.0;
  if (GROUND && vNrm.z > 0.5) {
    int mo = int(vMat + 0.5);
    if (mo == 0 || mo == 3 || mo == 5) {
      for (int i = 0; i < uOilN; ++i) {
        vec2 d = w - uOilA[i].xy;
        float a = dot(d, uOilA[i].zw) / (0.5 * uOilB[i].x);
        float b = dot(d, vec2(-uOilA[i].w, uOilA[i].z)) / (0.5 * uOilB[i].y);
        float e = length(vec2(a, b)) + 0.35 * (fbm(w * 1.3 + float(i) * 7.0) - 0.5);
        float cv = clamp((1.0 - e) / 0.12, 0.0, 1.0);
        if (uOilB[i].z > 0.5) dust = max(dust, cv * smoothstep(0.3, 0.6, fbm(w * 4.0) + 0.3));
        oil = max(oil, cv);
      }
      // raced on: drops of oil, more common away from the line
      if (uRubberDim.z > 0.5 && uRubberDim.w > 0.5 && mo == 0) {
        float g = texture(uRubber, vec2(((vUv.y + uWaterHalf) / 0.5 + 0.5) / uRubberDim.x, (vUv.x / 2.0 + 0.5) / uRubberDim.y)).g;
        float drops = smoothstep(0.80, 0.88, vnoise(w * 13.0) * 0.6 + vnoise(w * 31.0) * 0.4) * g;  // (a few cm across)
        oil = max(oil, drops * 0.45);
      }
      base = mix(base, vec3(0.012, 0.010, 0.008), oil * (1.0 - dust));
      base = mix(base, vec3(0.50, 0.49, 0.46) * (0.8 + 0.3 * vnoise(w * 25.0)), dust * 0.85);
    }
  }
  float wetRough = 1.0, puddle = 0.0, splash = 0.0, ripples = 0.0;
  // how wet here: on the road its own water (the texture full = 1, a film
  // above it more), elsewhere the weather's
  float wetL = max(uWet, min(gBog, 1.0)), film = 0.0;
  if (uWaterDim.w > 0.5 && GROUND) {
    int mr = int(vMat + 0.5);
    if (mr == 0 || mr == 3) {  // (their uv: metres along, across)
      vec2 tc = vec2(((vUv.y + uWaterHalf) / 0.5 + 0.5) / uWaterDim.x, (vUv.x / 2.0 + 0.5) / uWaterDim.y);
      float wl = texture(uWater, tc).r * uWaterDim.z;
      film = max(wl - 1.0, 0.0);
      wetL = min(wl, 1.0);
    }
  }
  if (wetL > 0.0 && GROUND && vNrm.z > 0.5) {
    int mw = int(vMat + 0.5);
    // (paint soaks little, sealed stones hardly; blades of grass not at all, only the thatch and soil among them)
    float soak = (mw == 3 || mw == 6) ? 0.85 : mix(mix(0.70, 0.95, glued), 1.0, turf);  // (after picture 01: its wet grass is 1.8 times as bright as the wet road, ours was 0.75)
    if (gSnow > 0.5) soak = 0.93;
    base *= mix(1.0, soak, wetL);
    if (glued > 0.0) { wetRough = mix(1.0, 0.55, wetL); n = normalize(mix(n, normalize(vNrm), 0.4 * glued * wetL)); }
    bool stage = mw == 9 && gPaved < 0.5;
    if (gPaved >= 0.5 || mw == 0 || mw == 3 || (stage && max(gMud, gLow) > 0.05)) {
      // (on a stage, water stands where the mud is)
      puddle = stage ? smoothstep(0.92, 1.02, 0.5 * gMud + 0.9 * fbm(vec2(vUv.x / 2.2, vUv.y / 0.7) + 17.0) + 0.4 * (wetL - 1.0))
                     : mw == 0 ? 0.0 : smoothstep(0.66, 0.72, fbm(w * 0.11) + 0.45 * (wetL - 1.0) + 0.6 * film + 0.05 * vnoise(w * 3.0));
      float above = 0.0;
      if (mw == 0) {
        // on a road water stands in the shallow ruts the tyres press and the hollows between them, so its pools are long and narrow; their
        // edges run round the stones, and the taller stones of the rest break its film, matt among the shine (shapes: priors, after photographs)
        float hollow = 0.55 * fbm(vec2(vUv.x / 14.0, vUv.y / 1.1) + 3.0) + 0.45 * fbm(w * 0.11);
        puddle = smoothstep(0.50, 0.58, hollow + 0.45 * (wetL - 1.0) + 0.6 * film + 0.10 * (fbm(w * 1.3 + 7.0) - 0.5) + 0.05 * (vnoise(w * 9.0) - 0.5) - 0.05 * (occ - 0.5));
        above = (1.0 - puddle) * smoothstep(0.35, 0.75, 0.6 * occ + 0.4 * fbm(vec2(vUv.x / 3.0, vUv.y / 0.35) + 51.0));
      }
      if (stage && gLow > 0.0) {
        // water standing in the wheels' tracks and along the road's low edges, in long ragged pools (their size and number: priors, after a
        // photograph of a gravel stage in the rain)
        float hollow = 0.60 * fbm(vec2(vUv.x / 7.0, vUv.y / 0.55) + 13.0) + 0.40 * fbm(w * 0.16 + 5.0);
        puddle = max(puddle, smoothstep(0.62, 0.66, hollow + 0.16 * (gLow - 0.5) + 0.40 * (wetL - 1.0) + 0.12 * (fbm(w * 1.7 + 7.0) - 0.5) + 0.06 * (fbm(w * 7.0) - 0.5)));
      }
      if (gBog > 1.5) puddle = 1.0;
      base *= 1.0 - 0.35 * puddle;
      if (stage && gLow > 0.0) base = mix(base, vec3(0.130, 0.100, 0.070) * (0.85 + 0.3 * fbm(w * 0.6)), 0.65 * puddle);  // (cloudy with silt: a prior)
      n = normalize(mix(n, normalize(vNrm), max(wetL * (stage ? 0.6 * max(gMud, 0.5 * gLow) : 0.6), puddle)));
      wetRough = stage ? mix(1.0, 0.45, wetL * max(gMud, 0.7 * gLow)) : mix(1.0, 0.3 + 0.18 * above, wetL);
      if (gBog > 1.5) {  // (a light wind's ripples)
        float r0 = fbm(w * 1.6 + vec2(0.35, 0.22) * uClock), near = 1.0 - smoothstep(10.0, 60.0, length(uEye - vWorld));
        vec2 rp = vec2(fbm(w * 1.6 + vec2(0.35, 0.22) * uClock + vec2(0.12, 0.0)), fbm(w * 1.6 + vec2(0.35, 0.22) * uClock + vec2(0.0, 0.12))) - r0;
        n = normalize(n + vec3(0.35 * near * rp, 0.0));
      }
      if (uRain > 0.5) {
        // rings from raindrops: one per 0.25 m cell each 0.6 s, at a random
        // place and phase, spreading at 0.3 m/s and fading
        vec2 q = w / 0.25;
        ivec2 cq = ivec2(floor(q));
        float hc = hash(cq), ph = fract(uClock / 0.6 + hc);
        vec2 ctr = vec2(hash(cq + ivec2(17, 3)), hash(cq + ivec2(5, 29)));
        vec2 dq = fract(q) - ctr;
        float r = length(dq) * 0.25, R = ph * 0.18;
        float ring = sin(clamp((r - R) / 0.02, -1.0, 1.0) * 3.14159) * (1.0 - ph) * step(abs(r - R), 0.02);
        // (faded out with distance, where a ring is under a pixel)
        float near = 1.0 - smoothstep(4.0, 15.0, length(uEye - vWorld));
        n = normalize(n + vec3(normalize(dq + 1e-5) * ring * 0.35 * (0.3 + 0.7 * puddle) * near, 0.0));
        // further off their slopes are a roughness: 0.35 at most, over the third of the water that has a ring, fading: a mean square of 0.0055,
        // twice which is GGX's alpha squared. Left out, far pools were mirrors, black under a night sky
        ripples = 0.011 * (1.0 - near) * (0.3 + 0.7 * puddle) * (0.3 + 0.7 * puddle);
        // the crown a drop of 2 mm or more throws up: 75 of them land on a m2 a second (as Rain.h counts them at 6 mm/h), each
        // standing 60 ms and up to 25 mm high (priors). Drawn where it hides the road behind it, seen from here
        vec3 to = vWorld - uEye;
        float away = length(to), low = max(-to.z, 0.05), flatD = max(length(to.xy), 0.05);
        if (away < 30.0 && wetL > 0.5) {
          vec2 dir = to.xy / flatD;
          float px = max(away * 0.0009, 0.0);  // (a pixel, near enough: thinner is drawn fainter, not lost)
          for (int k = 0; k < 2; ++k) {
            ivec2 cs = ivec2(floor((w - dir * 0.10 * float(k)) / 0.15));
            if (k == 1 && cs == ivec2(floor(w / 0.15))) break;
            float beat = uClock / 0.6 + hash(cs + ivec2(41, 7)), age = fract(beat) * 0.6 / 0.06;
            if (age > 1.0) continue;
            ivec2 turn = cs + ivec2(int(mod(floor(beat), 64.0)) * 31, 11);  // (elsewhere each time)
            vec2 at = (vec2(cs) + vec2(hash(turn), hash(turn + ivec2(3, 77)))) * 0.15;
            float odd = hash(turn + ivec2(19, 5)), big = 0.30 + 0.70 * odd * odd;  // (small drops are far the more common)
            vec2 off = w - at;
            float up = dot(off, dir) * low / flatD;              // how high over the road the eye's ray passes the splash
            float side = dot(off, vec2(-dir.y, dir.x));
            float tall = 0.025 * big * 4.0 * age * (1.0 - age) + 0.002, wide = 0.004 + 0.010 * big * age;
            float rim = wide * (0.45 + 0.55 * clamp(up / tall, 0.0, 1.0));  // (a cup, wider at its lip)
            float in1 = smoothstep(rim + px, max(rim - px, 0.0), abs(side)) * min(rim / px, 1.0);
            // its lip breaks into jets, no two alike, thinning toward their tips; its walls show edge on, the film between hardly
            float t = side / max(rim, 1e-4), jet = 0.5 + 0.5 * cos(t * (5.0 + 4.0 * odd) + 40.0 * odd), lip = tall * mix(0.35, 1.0, jet * jet);
            in1 *= smoothstep(-0.002 - px, 0.0, up) * smoothstep(lip + px, max(0.4 * lip - px, 0.0), up);
            in1 *= mix(0.12 + 0.30 * jet, 0.9, smoothstep(0.55, 0.95, abs(t)));
            splash = max(splash, in1 * (1.0 - 0.6 * age));
          }
          splash *= 0.6 * (1.0 - smoothstep(15.0, 30.0, away));
        }
      }
    }
  }
  float sh = shadow();
  float diff = max(dot(n, sunDir), 0.0), diffAll;
  sh *= gRutSun;
  diffAll = diff * gNoCar; diff *= sh;
  vec3 v = normalize(uEye - vWorld), hv = normalize(v + sunDir);
  float sp = spec * pow(max(dot(n, hv), 0.0), 24.0) * sh;
  float NdV = max(dot(n, v), 1e-3), skyOcc = mix(1.0, occ, stack);
  if (ggx > 0.5) {
    // the ground scans as what they are: dielectric (no metal: stone, soil, bitumen, leaves; F0 0.04),
    // their roughness and normals shaping the highlight, their occlusion the sky's light, and the
    // sun's in the crevices it can't reach from its height (micro-shadowing: Chan, "Material
    // Advances in Call of Duty: WWII", 2018)
    float open = 2.0 * occ * occ;
    float micro = clamp(max(dot(n, sunDir), 0.0) + open - 1.0, 0.0, 1.0);
    diff *= micro; diffAll *= micro;
    skyOcc = occ;
    // far off, relief smaller than a pixel is roughness
    float lost = smoothstep(0.004, 0.06, max(length(fwidth(w)), 1e-5));
    if (int(vMat + 0.5) != 0) surfRough = mix(surfRough, max(surfRough, mix(0.92, 0.50, glued)), lost);  // (tarmac keeps its low-sun glare)
    sp = 0.0;
  }
  bool level = GROUND && vNrm.z > 0.5;
  float lampHere = level ? headLightRough(vWorld, n, mix(1.0, 0.25, max(wetL, puddle))) : headLight(vWorld, n);
  float flood = floodLight(vWorld, n), floodAll = flood;
  if (uKeyShadow > 0.5 && uFloodOn > 0.5) {
    // the car's shadow from the strongest floodlight
    for (int i = 0; i < min(uKeyN, 2); ++i) {
      float cs = keyShadow(i);
      if (cs < 1.0) {
        vec3 l0;
        float e0 = uKeyW[i] * keyLux(i, vWorld, l0) * max(dot(n, l0), 0.0);
        flood = max(flood - e0 * (1.0 - cs) * (0.85 / 1.01e5), 0.0);
      }
    }
  }
  float upright = GROUND && !level ? 1.0 : 0.0;  // (these are lit as houses and cars are. By a smooth step on vNrm it kept that alive to here: 128 registers for 84, 1.6 ms)
  vec3 c = base * uTint * (mix(mix(0.6, 1.0, max(upright, clamp(2.0 - 2.0 * vAround.a, 0.0, 1.0))), mix(0.85, 1.0, upright), uRain) * skyOcc * (skyAmbient(n) * vAround.a + vAround.rgb) + 0.85 * diff * uSunCol + lampHere + flood) + sp * uSunCol;
  c = mix(c, 0.75 * (skyAmbient(vec3(0.0, 0.0, 1.0)) + 0.85 * uSunCol * sh * max(sunDir.z, 0.0) + lampHere + flood), splash);  // (white water)
  int ms = GROUND ? int(vMat + 0.5) : -1;
  if (ggx > 0.5 && ms != 0 && wetL < 0.5) {
    float r = surfRough, a2 = pow(r, 4.0), NdH = max(dot(n, hv), 0.0), NdL = max(dot(n, sunDir), 0.0);
    float dd = NdH * NdH * (a2 - 1.0) + 1.0, k = (r + 1.0) * (r + 1.0) / 8.0;
    float Fs = 0.04 + 0.96 * pow(1.0 - max(dot(v, hv), 0.0), 5.0);
    float G = 1.0 / ((NdL * (1.0 - k) + k) * (NdV * (1.0 - k) + k));  // (over NdL NdV)
    // (blades stand up: at a low look they hide each other's shine, and the sun comes through them yellow-green,
    // as through the drawn tufts; the share is a prior)
    float stand = mix(1.0, 0.30, turf);
    c += base * vec3(1.15, 1.25, 0.55) * uSunCol * pow(max(dot(-sunDir, v), 0.0), 2.5) * 0.32 * turf * sh;
    c += stand * uSunCol * 0.85 * a2 / (dd * dd) * G * Fs * 0.25 * NdL * sh;  // (0.85: the sun's light over pi, as above)
    // the sky's reflection by the fitted environment BRDF (Karis, "Physically Based Shading on
    // Mobile", 2014): a rough surface gives little of it back, even at a grazing look
    vec4 q = r * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a4 = min(q.x * q.x, exp2(-9.28 * NdV)) * q.x + q.y;
    vec2 AB = vec2(-1.04, 1.04) * a4 + q.zw;
    c += stand * overGround(reflect(-v, n), r, skyRadiance(reflect(-v, n), r)) * max(0.04 * AB.x + AB.y, 0.0) * specOcc(NdV, occ, r);
  }
  bool paved = gPaved >= 0.5;
  // rubber and paint under the film of a wet road: the water over them mirrors what it does beside them, and that is there already. They
  // show by as much of the light as goes in and comes out again (the film's: rough 0.3). Mirrored once more, they cost 3 ms of a frame
  if (ms == 5 && uTrackKind != 2) alpha *= 1.0 - wetL * (0.02 + 0.68 * pow(1.0 - max(dot(n, v), 0.0), 5.0));
  if (ms == 9 && !paved) wetL *= max(0.45 * max(smoothstep(0.10, 0.70, gMud), 0.8 * smoothstep(0.4, 0.9, gLow)), puddle);  // (a stage's road drains; its mud shines a little)
  if (ms == 0 || paved || (wetL > 0.0 && gSnow < 0.5 && (ms == 3 || (ms == 2 && glued > 0.0) || ms == 9))) {
    // asphalt's sheen: a rough, dull reflection of the sky that grows at
    // grazing angles, and the broad glare toward the sun
    // rough: the grazing rise capped at 1 - roughness (Fresnel-Schlick with
    // roughness, as in split-sum image-based lighting; Lagarde 2011)
    // Wet, the film fills the texture: water's F0 is 0.02, and in standing water
    // the reflection is nearly a mirror.
    float rough = mix(ms == 0 || paved ? surfRough : 0.5, 0.06, puddle) * wetRough;
    rough = sqrt(sqrt(rough * rough * rough * rough + ripples));
    float slick = oil * (1.0 - dust);
    rough = mix(rough, mix(0.65, 0.1, wetL), slick);  // soaked into the dry road's texture; afloat on a wet one
    rough = mix(rough, 0.95, dust);
    float f0 = mix(0.04, 0.02, wetL);
    float F = f0 + (max(1.0 - rough, f0) - f0) * pow(1.0 - max(dot(n, v), 0.0), 5.0);
    F *= mix(0.55, 1.0, max(wetL, slick));
    if (ms == 9 && !paved) F *= smoothstep(0.0, 0.3, wetL);
    if (ms == 2) F *= glued * smoothstep(0.5, 0.8, wetL);  // (drier, it is lit as the other ground is)
    vec3 rd = reflect(-v, n);
    vec3 refl = skyRadiance(rd, rough);
    if (wetL < 0.33) refl = mix(overGround(rd, rough, refl), refl, 3.0 * wetL);  // (wet, `standing` below follows the ray itself)
    // (a gravel road's wet sheen is too rough to show what stands round it: that is followed only over its pools, or it cost 2.5 ms of a frame)
    bool clear_ = wetL > 0.02 && (ms != 9 || paved || puddle > 0.02);
    if (clear_ && uStandBox.w > 0.5 && F > 0.03) refl = mix(refl, standing(vWorld, rd, rough, refl, flood), min(wetL * 3.0, 1.0));
    else if (ms == 9 && !paved) refl *= mix(0.30, 0.75, puddle);
    if (clear_ && F > 0.03) refl = mix(refl, carsMirrored(vWorld, rd, max(rough, 0.12), refl, flood), min(wetL * 3.0, 1.0));
    // a thin film of oil on water: interference colours with its thickness
    float th = fbm(w * 0.9) * 2.5 + 0.6 * dot(n, v);
    refl *= mix(vec3(1.0), 0.75 + 0.5 * (0.5 + 0.5 * cos(6.2831853 * (th + vec3(0.0, 0.33, 0.67)))), slick * wetL * 0.6);
    c = c * (1.0 - F * max(wetL, slick)) + F * refl;
    c += vec3(1.0, 0.95, 0.85) * uSunCol * 0.25 * pow(max(dot(reflect(-sunDir, n), v), 0.0), mix(6.0, 300.0, 1.0 - rough)) * sh * F * mix(4.0, 30.0, 1.0 - rough);
    // the floodlights' reflections, long streaks toward the eye on a wet road
    // (what a rough surface hides of itself, seen edge on: Smith's, for GGX)
    float nv = max(dot(n, v), 0.005);
    if (uFloodOn > 0.5 && wetL > 0.02) {
      float a2 = max(rough * rough, 0.002) * max(rough * rough, 0.002), hidden = 2.0 * nv / (nv + sqrt(a2 + (1.0 - a2) * nv * nv));
      for (int i = 0; i < 16; ++i) {
        if (uReflPts[i].w <= 0.0) break;
        vec3 lf = uReflPts[i].xyz - vWorld;
        float d2 = dot(lf, lf);
        lf *= inversesqrt(d2);
        vec3 hf = normalize(v + lf);
        float NdLf = max(dot(n, lf), 0.0), NdHf = max(dot(n, hf), 0.0);
        float ddf = NdHf * NdHf * (a2 - 1.0) + 1.0;
        // a lamp head of ~1.5e6 cd toward the track (800 lux under masts 18 m
        // up and ~60 m apart; Floodlights.h), the GGX lobe's peak capped
        float Ef = uReflPts[i].w * 1.5e6 / d2 * NdLf * (0.85 / 1.01e5);
        c += vec3(1.0, 0.97, 0.9) * min(a2 / (3.14159 * ddf * ddf), 400.0) * F * hidden / (4.0 * max(dot(n, v), 0.05)) * Ef * wetL;
      }
    }
    // the cars' own, after dark or in rain (nearer the road, so their streaks run right up to them)
    if (clear_ && uCarLamps[0].w != 0.0) {
      float a2 = max(rough * rough, 0.004) * max(rough * rough, 0.004);
      for (int i = 0; i < 10 && uCarLamps[i].w != 0.0; ++i) {
        vec3 lf = uCarLamps[i].xyz - vWorld;
        float d2 = dot(lf, lf);
        if (d2 > 400.0) continue;  // (a mirror image lies about a quarter of the way from the lamp to the eye: cars to 75 m off)
        lf *= inversesqrt(d2);
        vec3 hf = normalize(v + lf);
        float NdLf = max(dot(n, lf), 0.0), NdHf = max(dot(n, hf), 0.0);
        float ddf = NdHf * NdHf * (a2 - 1.0) + 1.0;
        float Ef = abs(uCarLamps[i].w) * lampGain() / max(d2, 0.25) * NdLf;
        c += (uCarLamps[i].w < 0.0 ? vec3(1.0, 0.045, 0.02) : vec3(1.0, 0.96, 0.88)) * min(a2 / (3.14159 * ddf * ddf), 400.0) * F / (4.0 * max(dot(n, v), 0.05)) * Ef * wetL;
      }
    }
  }
  frag = vec4(toDisplay(haze(c)), alpha);
  if (uKeepShade > 0.5) {
    vec3 extra = base * uTint * (0.85 * (diffAll - diff) * uSunCol + floodAll - flood);
    frag.a = 1.0;
    if (extra.g > 1e-5) {
      const vec3 y = vec3(0.3, 0.6, 0.1);
      frag.a = clamp(dot(frag.rgb, y) / max(dot(toDisplay(haze(c + extra)), y), 1e-3), 0.05, 1.0);
    }
  }
})";

const char* kSkyVs = R"(#version 330 core
out vec2 vNdc;
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
  vNdc = p; gl_Position = vec4(p, 0.9999, 1.0);
})";

// The sky: atmosphere (zenith-to-horizon gradient, brighter toward the sun),
// the sun's disc and glow, and a layer of cumulus 1.5 km up drifting on the
// wind. Drawn behind the scene each frame and into the environment cube map.
const char* kSkyFs = R"(#version 330 core
in vec2 vNdc; uniform mat4 uInvVp; uniform float uTime, uLinear, uSkyLevel, uDusk, uRain; out vec4 frag;
uniform vec3 sunDir, uSunCol, uMoon, uGround, uCloudSun; uniform float uExposure; uniform sampler2D uSkyTable;
)" ES_CLOUDS ES_CIRRUS R"(float hash(ivec2 p) {
  uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float(h ^ (h >> 16)) / 4294967295.0;
}
float vnoise(vec2 x) {
  vec2 f = fract(x), u = f * f * (3.0 - 2.0 * f);
  ivec2 i = ivec2(floor(x));
  return mix(mix(hash(i), hash(i + ivec2(1, 0)), u.x), mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), u.x), u.y);
}
float fbm(vec2 x) {
  float s = 0.0, a = 0.5;
  for (int o = 0; o < 6; ++o) { s += a * vnoise(x); x = mat2(1.6, 1.2, -1.2, 1.6) * x; a *= 0.5; }
  return s / 0.984;
}
// The clear sky as radiance, in the scene's unit: 1 is what a white matte surface sends
// back under 37.9 pi klux (the noon sun square on gives it 0.85, daylightAt's 101 klux).
// By day it is looked up in the hour's own table (SkyTable.h). As the sun sinks
// (uDusk) it gives way to a zenith that deepens and a horizon
// that warms on the sun's side, scaled by the hour's sky light (uSkyLevel); those colours
// are priors, toward photographs of clear summer evenings.
vec3 daySky(vec3 d) {
  float a = acos(clamp(dot(d.xy, sunDir.xy) / max(length(d.xy) * length(sunDir.xy), 1e-6), -1.0, 1.0));
  return textureLod(uSkyTable, vec2(a / 3.14159265, sqrt(max(d.z, 0.0))), 0.0).rgb;
}
// The night's glow: two towns' domes on the horizon and a dim blue above. Measured, a clear country night is 0.25 mcd/m2
// overhead and 1 to 2 toward settlements (Lake Stechlin: arXiv 1807.10593); a picture exposed for lamps shows that as black, where an eye still
// makes out the skyline. So its strength is set in the picture (a prior), and only its shape follows the measurements.
vec3 nightGlow(vec3 d) {
  float dark = 1.0 - smoothstep(0.0004, 0.02, uSkyLevel);
  if (dark <= 0.0) return vec3(0.0);
  float h = max(d.z, 0.0);
  vec2 az = normalize(d.xy + 1e-5);
  float town = pow(max(dot(az, vec2(0.80, 0.60)), 0.0), 6.0) + 0.6 * pow(max(dot(az, vec2(-0.62, 0.78)), 0.0), 14.0);
  vec3 c = vec3(0.0050, 0.0068, 0.0115) * (1.0 + 1.2 * exp(-5.0 * h)) + vec3(0.030, 0.021, 0.013) * town * exp(-9.0 * h) + vec3(0.006, 0.0055, 0.005) * exp(-7.0 * h);
  return c * dark / uExposure;
}
vec3 atmosphere(vec3 d) {
  float mu = dot(d, sunDir), h = max(d.z, 0.0);
  vec3 c = vec3(0.0);
  if (uDusk > 0.0) {
    c = mix(vec3(0.55, 0.58, 0.68), vec3(0.07, 0.13, 0.32), pow(h, 0.5));
    c *= 0.85 + 0.15 * (1.0 + mu * mu);  // Rayleigh phase
    float side = max(dot(normalize(d.xy + 1e-5), normalize(sunDir.xy + 1e-5)), 0.0);
    c += vec3(1.0, 0.42, 0.15) * (0.25 + 0.75 * pow(side, 3.0)) * exp(-h * 7.0) * 0.8;  // the evening glow
    c += vec3(1.0, 0.9, 0.72) * (0.22 * pow(max(mu, 0.0), 8.0) + 0.5 * pow(max(mu, 0.0), 200.0)) * uSunCol / max(uSunCol.g, 1e-3) * min(uSunCol.g * 4.0 + uDusk, 1.0);  // Mie glow
    c *= 0.4 * uSkyLevel;
  }
  return (uDusk < 1.0 ? mix(daySky(d), c, uDusk) : c) + nightGlow(d);
}
vec3 sky(vec3 d) {
  // the ground below the horizon, lit by the sun and the sky as the hour gives them
  float lit = 0.8 * uSunCol.g * max(sunDir.z, 0.0) / 0.84 + 0.2 * uSkyLevel;
  if (d.z < 0.0) {
    vec3 hor = atmosphere(vec3(d.xy, 0.0)) * 0.85;
    vec3 band = vec3(0.045, 0.050, 0.055) * lit;   // dark trackside horizon contrast band
    vec3 ground = uGround * lit;  // the light that comes back off it
    float t1 = smoothstep(0.0, -0.055, d.z);
    float t2 = smoothstep(-0.055, -0.28, d.z);
    return mix(mix(hor, band, t1), ground, t2);
  }
  vec3 c = atmosphere(d);
  float mu = dot(d, sunDir);
  if (uRain > 0.5) {
    // overcast: a grey sheet three times as bright at the zenith as at the
    // horizon (the CIE standard overcast sky, Moon & Spencer 1942), mottled by
    // the cloud base drifting 600 m up, lit faintly where the sun is behind it
    float base = 0.32 * (1.0 + 2.0 * d.z) / 3.0 * 2.2;
    float dist = 600.0 / max(d.z, 0.02);
    float m = fbm(d.xy * dist / 900.0 + vec2(0.006, 0.002) * uTime);
    vec3 g = vec3(0.60, 0.62, 0.66) * base * (0.8 + 0.4 * m) * (1.0 + 0.6 * pow(max(mu, 0.0), 6.0));
    return mix(g, vec3(0.55, 0.58, 0.62) * 0.32 * 0.7, smoothstep(0.25, 0.0, d.z)) * 0.4 * uSkyLevel
         + 1.8 * nightGlow(vec3(d.xy, 0.5 * d.z)) * vec3(1.15, 1.0, 0.80) * (0.75 + 0.5 * m);  // (cloud sends the towns' light back)
  }
  c += vec3(18.0, 16.0, 13.0) * uSunCol * smoothstep(0.99986, 0.99992, mu);  // the disc, 0.6 degrees
  // the moon: half a degree across, lit from where the sun is (some 4,000 cd/m2 when full, less through
  // the air low down), with its dark seas (their shapes a noise)
  float mm = dot(d, uMoon), r = length(cross(d, uMoon)) / 0.00452, e = fwidth(r);  // (outside the branch: its edge has no slopes)
  if (mm > 0.9998 && uMoon.z > -0.01) {
    vec3 mr = normalize(cross(uMoon, vec3(0.0, 0.0, 1.0))), mu3 = cross(mr, uMoon);
    vec2 q = vec2(dot(d, mr), dot(d, mu3)) / 0.00452;
    vec3 mn = normalize(mr * q.x + mu3 * q.y - uMoon * sqrt(max(1.0 - r * r, 0.0)));
    float seas = smoothstep(0.42, 0.62, fbm(q * 1.4 + 5.3));
    c += vec3(1.0, 0.97, 0.90) * exp(-vec3(0.13, 0.20, 0.36) / max(d.z, 0.04)) * 0.11 * smoothstep(-0.02, 0.35, dot(mn, sunDir))
         * mix(1.0, 0.55, seas) * (1.0 - smoothstep(1.0 - e, 1.0 + e, r));
  }
  if (uHigh.x > 0.0 && d.z > 0.02) {
    // so thin that light meets its ice once: forward most of all, so it shines round the sun
    float deep = cirrus(d) / max(d.z, 0.16) * smoothstep(0.02, 0.10, d.z);
    float back = 1.0 - exp(-deep);
    vec3 red = uDusk * vec3(0.9, 0.35, 0.15) * smoothstep(-0.12, 0.03, sunDir.z + 0.08) * uSkyLevel;  // (as the lower clouds)
    c = c * (1.0 - back) + back * ((uCloudSun + red) * 3.14159265 * (0.85 * hgSky(mu, 0.72) + 0.15 * hgSky(mu, -0.3)) + vec3(0.23, 0.27, 0.34) * uSkyLevel);
  }
  if (d.z > 0.004 && uDomeAt.y > 0.5) {
    vec4 k = domeAt(uDome, d, uDomeOff.xy);
    if (uDomeAt.x > 0.0) k = mix(k, domeAt(uDomeNext, d, uDomeOff.zw), uDomeAt.x);
    // the sun's part in its colour, the rest the sky's (what a level white card gets of it, bluer than the haze); a low sun reddens it
    vec3 cloud = k.r * (uCloudSun + uDusk * vec3(0.9, 0.35, 0.15) * smoothstep(-0.1, 0.05, sunDir.z + 0.08) * uSkyLevel) + k.g * vec3(0.23, 0.27, 0.34) * uSkyLevel;
    cloud += (1.0 - k.a) * 1.5 * nightGlow(d) * vec3(1.15, 1.0, 0.85);
    // the clear air between takes it into the haze, a third each 14 km (a prior)
    float seen = exp(-k.b / 35.0);
    c = c * k.a + (1.0 - k.a) * (1.0 - seen) * atmosphere(vec3(d.xy, max(d.z, 0.05))) + cloud * seen;
  }
  return c;
}
void main() {
  vec4 a = uInvVp * vec4(vNdc, -1.0, 1.0), b = uInvVp * vec4(vNdc, 1.0, 1.0);
  vec3 c = sky(normalize(b.xyz / b.w - a.xyz / a.w));
  // (the same tone mapping as the scene's, ACES)
  vec3 t = c * 0.9 * uExposure * ES_WB;
  t = ES_CONTRAST(t);
  t = clamp((t * (2.51 * t + 0.03)) / (t * (2.43 * t + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(uLinear > 0.5 ? c : pow(t, vec3(1.0 / 2.2)), 1.0);
})";

const char* kDepthVs = R"(#version 330 core
layout(location=0) in vec3 aPos; uniform mat4 uMvp;
void main() { gl_Position = uMvp * vec4(aPos, 1.0); })";
const char* kDepthFs = R"(#version 330 core
void main() {})";
// a car's solid parts with their dents, as deep as kVs has them
const char* kSolidVs = R"(#version 330 core
layout(location=0) in vec3 aPos; uniform mat4 uMvp;
)" ES_DENTS R"(void main() {
  gl_Position = uMvp * vec4(aPos + dentAt(aPos), 1.0);
  if (uDentN > 0) {
    vec4 built = uMvp * vec4(aPos, 1.0);
    if (built.w > 0.05 && gl_Position.w > 0.05) gl_Position.z = built.z / built.w * gl_Position.w;
  }
})";
// the scenery into its shadow maps: chain-link fence casts its mean coverage
// (29%) as an ordered dither, which the receiver's filter averages
// Instanced alpha-card foliage shaders (trees, distant forest decals, ferns, grass tufts)
const char* kFoliageVs = R"(#version 330 core
)" ES_CLOUD_SHADE R"(out float vSunHere;
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aUv;
layout(location=3) in float aLayer;
layout(location=4) in float aAo;
layout(location=5) in vec4 iPosScale;
layout(location=6) in vec4 iRotHPhase;
layout(location=7) in vec4 iTint;
uniform mat4 uVp;
uniform float uClock;
uniform vec3 uEye;
invariant gl_Position;
out vec3 vWorld, vNrm, vTint, vBelow; out vec4 vAround;
out vec2 vUv;
out float vLayer, vAo;
out float vFlat;  // 0: a picture of a whole tree seen on edge, a smear; the two crossed with it stand for the tree

)" ES_BELOW R"(
// a stage's trees are planted in a strip along the road; the wood goes on beyond it, and a low sun would have to come through that to
// light what stands here near the ground. The share of its beam that gets through, at a height h: past the strip, 40 m, it runs under
// crowns 17 m high for what is left of its slope, a tree's or a bough's width in the way every 45 m or so (all priors)
uniform float uSunSlope;  // the sun's height over its distance; 0: no wood beyond, or high enough
float throughWood(float h) { return uSunSlope > 0.0 ? exp(-max(17.0 - h - 40.0 * uSunSlope, 0.0) / uSunSlope / 45.0) : 1.0; }
// the ground's own tone where a tuft stands (the main shader's fbm and turfTone, without what is past the tufts)
uniform sampler2D uNoise;
uniform sampler2D uPressed;  // the way grass lies where a wheel rolled it, as long as it is down (PressedTurf.h): 32 m, repeated
vec2 lies(vec2 w) { return distance(w, uEye.xy) < 15.5 ? textureLod(uPressed, w / 32.0, 0.0).rg : vec2(0.0); }
float fbmV(vec2 x) { return textureLod(uNoise, x / 64.0, 0.0).r; }
vec3 toneV(vec2 w) {
  float lush = clamp(0.5 + 2.4 * (0.65 * fbmV(w / 13.0 + 9.0) + 0.35 * fbmV(w / 4.1 + 27.0) - 0.5), 0.0, 1.0);
  vec3 t = vec3(0.88 + 0.24 * fbmV(w / 7.5)) * mix(vec3(1.10, 1.07, 1.00), vec3(0.88, 0.92, 0.88), lush);
  t = mix(t, t * vec3(1.34, 1.10, 0.76), 0.60 * smoothstep(0.46, 0.76, fbmV(w / 32.0)));
  return mix(t, t * vec3(1.75, 1.21, 1.85), 0.62 * smoothstep(0.44, 0.66, 0.55 * fbmV(w / 6.5 + 41.0) + 0.45 * fbmV(w / 1.3 + 13.0)));
}
void main() {
  vFlat = 1.0;
  vSunHere = cloudShade(iPosScale.xy);
  float sc = iPosScale.w, hs = iRotHPhase.z;
  float cy = iRotHPhase.x, sy = iRotHPhase.y;
  vBelow = vec3(0.0);
  vAround = aroundAt(iPosScale.xyz);
  if (aLayer < -2.5) {
    // a square of mown turf, blade by blade (Render.cpp, kBladePatch): aPos in metres; aNrm: across the blade, and half its
    // width there; aUv: its place among those that go first with distance, and the height up it; iTint: tone, the ground's slopes
    vec2 at = iPosScale.xy + vec2(cy * aPos.x - sy * aPos.y, sy * aPos.x + cy * aPos.y);
    vec2 across = vec2(cy * aNrm.x - sy * aNrm.y, sy * aNrm.x + cy * aNrm.y);
    float d = length(uEye - vec3(at, iPosScale.z));
    vec2 lie = lies(at);
    float down = min(length(lie), 1.0);  // (what is left standing of rolled grass, and how it is drawn out along the ground: priors)
    if (aLayer < -3.5) {
      // a seed stalk, only where grass is let grow (iTint.a: the share that stand here); aNrm: which side, the lean, half its width. It turns its flat to the eye
      if (aUv.x >= iTint.a) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }
      float up = aPos.z * (0.55 + 0.18 * hs) * clamp((1.0 - d / iRotHPhase.w) / 0.25, 0.0, 1.0), h2 = aUv.y * aUv.y;
      vec2 laid = 0.9 * up * lie;
      up *= 1.0 - 0.9 * down;
      vec2 side = normalize(vec2(uEye.y - at.y, at.x - uEye.x) + 1e-5), way = vec2(cos(aUv.x * 6.2832 + cy), sin(aUv.x * 6.2832 + cy));
      float blow = 0.5 + 0.5 * sin(dot(at, vec2(0.55, 0.31)) + uClock * 1.7);
      vec2 off = way * aNrm.y * h2 + vec2(1.0, 0.6) * (0.012 + 0.03 * blow) * h2 * sin(uClock * 3.1 + aUv.x * 40.0 + at.x);
      vWorld = vec3(at + off * (1.0 - down) + laid + side * aNrm.x * max(0.75 * aNrm.z, 0.00032 * d), iPosScale.z + dot(at - iPosScale.xy, iTint.yz) + up);
      vNrm = vec3(0.0, 0.0, 1.0); vUv = vec2(aUv.x, 0.35 + 0.65 * aUv.y); vLayer = aLayer; vAo = 1.0;
      vTint = aAo * mix(vec3(1.25, 1.00, 0.95), mix(vec3(1.60, 0.98, 1.20), vec3(1.75, 1.14, 1.30), fract(aUv.x * 7.0)), smoothstep(0.3, 0.8, aUv.y));
      gl_Position = uVp * vec4(vWorld, 1.0);
      return;
    }
    // (fewer with distance, those left wider and never much thinner than a pixel; the last sink into the ground)
    float stay = clamp((1.12 - d / iRotHPhase.w - aUv.x) / 0.12, 0.0, 1.0);
    float gust = 0.5 + 0.5 * sin(dot(at, vec2(0.55, 0.31)) + uClock * 1.7) * sin(dot(at, vec2(-0.13, 0.21)) + uClock * 0.6);
    float bend = aUv.y * aUv.y * (0.006 + 0.012 * gust) * sin(uClock * 5.0 + aUv.x * 40.0 + at.x * 3.0);
    vec3 wb = vec3(at + across * aNrm.z * max(1.0, d / 3.0) + vec2(bend, 0.6 * bend) * (1.0 - down) + 0.9 * aPos.z * hs * stay * lie, iPosScale.z + dot(at - iPosScale.xy, iTint.yz) + aPos.z * hs * stay * (1.0 - 0.85 * down) - 0.004 * (1.0 - down));
    vWorld = wb;
    vNrm = vec3(0.0, 0.0, 1.0);
    vUv = aUv;
    vLayer = aLayer;
    vAo = 1.0;
    // (lying away from the eye it shows its lit faces, as mown turf does)
    vTint = vec3(iTint.x * aAo) * toneV(at) * mix(vec3(1.10, 1.30, 1.34), vec3(1.48, 1.30, 1.28), 0.20 + 0.70 * smoothstep(0.36, 0.62, fbmV(at / 9.0 + 73.0))) * (1.0 - 0.22 * dot(normalize(uEye - vec3(at, iPosScale.z)).xy, lie));
    gl_Position = uVp * vec4(wb, 1.0);
    return;
  }
  vec2 lain = abs(aLayer - 3.0) < 0.5 || abs(aLayer - 9.0) < 0.5 ? lies(iPosScale.xy) : vec2(0.0);
  vec3 lp = vec3(aPos.x * sc, aPos.y * sc, aPos.z * sc * hs * (1.0 - 0.85 * min(length(lain), 1.0)));
  // subtle wind sway weighted by card tip & height
  if (aLayer >= -0.5) {
    float swayW = (1.0 - aUv.y) * clamp(lp.z * 0.14, 0.04, 1.0);
    float ph = iRotHPhase.w + uClock * 1.15;
    lp.x += sin(ph) * 0.09 * swayW;
    lp.y += cos(ph * 0.87) * 0.07 * swayW;
  }
  vec3 wp = iPosScale.xyz + vec3(cy * lp.x - sy * lp.y, sy * lp.x + cy * lp.y, lp.z) + vec3(0.9 * aPos.z * sc * hs * lain, 0.0);
  vec3 wn = vec3(cy * aNrm.x - sy * aNrm.y, sy * aNrm.x + cy * aNrm.y, aNrm.z);
  vSunHere *= throughWood(wp.z - iPosScale.z);
  vWorld = wp;
  vNrm = aLayer > 4.5 ? wn : normalize(wn);
  vUv = aUv;
  // (a tree between its two forms, tint.a below 0, says so in the layer's hundreds: 1 to 16, the bough form with 1/16 to 16/16 of the
  // pixels; 17 to 32, the simple one with the rest)
  vLayer = aLayer + (iTint.a < 0.0 ? 100.0 * (1.0 + floor(-iTint.a * 15.99)) : 0.0);
  vAo = aAo;
  if (aLayer > 4.5 && aLayer < 14.5 && abs(aLayer - 9.0) > 0.5 && abs(aLayer - 11.0) > 0.5) {
    // (wn runs along the picture: pushPlant. Each of the three reads from left to right as it is seen, so that two seen at once fall on one
    // another; with one of them from behind, the tree was its own mirror image about the trunk. Which way round: tree by tree)
    vec2 to = normalize(uEye.xy - iPosScale.xy + 1e-4);
    vFlat = smoothstep(0.42, 0.74, abs(dot(to, normalize(vec2(-wn.y, wn.x) + 1e-5))));
    if (vFlat < 0.18) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }  // (so faint that all of it is discarded: 0.28 / 1.55 in the shaders below)
    if ((dot(wn.xy, vec2(-to.y, to.x)) < 0.0) != (fract(iRotHPhase.w * 7.31) < 0.5)) { vUv.x = 1.0 - vUv.x; vNrm = -vNrm; }
  } else if (abs(aLayer - 1.5) < 0.75 || abs(aLayer - 11.0) < 0.5) {
    vFlat = smoothstep(0.15, 0.42, abs(dot(normalize(uEye - wp), normalize(wn))));  // (a clump of leaves on edge is a smear too)
  }
  vTint = iTint.rgb;
  if (iTint.a > 0.5) vTint *= toneV(iPosScale.xy);
  // (mown, 6 cm high, the light reaches a tuft's foot: with a tall one's shade there they lay on the turf as dark flecks. A prior,
  // set so that the turf varies about its mean as much as a circuit's does in a photograph, 12 %)
  if (abs(aLayer - 3.0) < 0.5) vTint *= mix(vec3(1.0), mix(vec3(1.08, 1.12, 1.20), vec3(1.42, 1.42, 1.55), aUv.y), smoothstep(0.24, 0.12, 0.46 * sc * iRotHPhase.z));
  // (a tree: the ground on the side this leaf stands; the turf is the ground)
  vec2 from = wp.xy - iPosScale.xy;
  // (a leaf: from 3 m outside its place in the crown, which on the map stands solid)
  // (bark: the same 3 m, whole: from less a trunk stood inside its own tree, and was black)
  vAround = aroundAt(wp + vec3(3.0 * from / (length(from) + (aLayer < -0.5 ? 0.001 : 0.5)), 0.0));
  if (abs(aLayer - 3.0) > 0.5 && abs(aLayer - 9.0) > 0.5) vBelow = belowAt(wp, from / (length(from) + 0.5));
  gl_Position = uVp * vec4(wp, 1.0);
})";

// The people (People.h personMesh): limbs turned at the hip, knee, shoulder and elbow, the clothes'
// colours by region. uFlat: the figure laid along the sun's rays onto the ground, for its shadow.
const char* kPeopleVs = R"(#version 330 core
)" ES_CLOUD_SHADE R"(out float vSunHere;
)" ES_BELOW R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aPart;  // region, limb
layout(location=3) in vec4 aBend;  // share of the knee or elbow, of the hip or shoulder, occlusion; of a thing on the ground, how high above it
layout(location=4) in vec4 iAt;    // the feet, and the height (of 1.75 m)
layout(location=5) in vec4 iTurn;  // facing (cos, sin), stride's phase, stride's size
layout(location=6) in vec4 iArms;  // right shoulder and elbow, left shoulder and elbow
layout(location=7) in vec4 iPose;  // head's turn, forearms across, lean, seed
layout(location=8) in vec4 iTop;   // colour, and 1 for a cap, + 2 for a marshal
layout(location=9) in vec4 iLegs;  // colour, and the skin's tone
uniform mat4 uVp; uniform vec3 uSunTo, uSH[9], uSunCol; uniform float uFlat, uClock, uWarm;
flat out vec4 vLegs;  // bare legs' colour, and how far up they show (m of the figure; 0: long trousers)
out vec3 vWorld, vNrm, vTint, vBelow; out vec4 vAround; out vec2 vUv; out float vLayer, vAo;
out vec3 vLoc; flat out vec4 vWho; out vec3 vAcross;  // where on the figure; seed, limb, a cap, long hair; the body's left
vec2 rot(vec2 v, float a) { float c = cos(a), s = sin(a); return vec2(c * v.x - s * v.y, s * v.x + c * v.y); }
void main() {
  int limb = int(aPart.y + 0.5), region = int(aPart.x + 0.5);
  vec3 p = aPos, n = aNrm;
  // (one who has a seat: the stride's size is below 0, -1 to 0 how far down on a chair, -3 to -2 on the ground)
  float stride = max(iTurn.w, 0.0), down = iTurn.w < -1.5 ? -2.0 - iTurn.w : -min(iTurn.w, 0.0);
  bool onGrass = iTurn.w < -1.5;
  // (+ 8: in a stand's seat; one in seven has their arms up now and then)
  bool seated = iTop.w > 31.5;
  float topV = seated ? iTop.w - 32.0 : iTop.w;
  bool vest = topV > 15.5;
  if (vest) topV -= 16.0;
  bool sits = topV > 7.5;
  float topW = sits ? topV - 8.0 : topV;
  bool cap = mod(topW, 2.0) > 0.5, marshal = mod(topW, 4.0) > 1.5, waves = topW > 3.5;
  float cheer = sits ? step(0.86, fract(iPose.w * 31.7)) * smoothstep(0.3, 0.6, sin(uClock * 0.35 + iPose.w * 50.0)) : 0.0;
  if (region == 5 && !cap) p = vec3(0.0, 0.0, 1.65);            // no peak without a cap
  float seed = iPose.w, girth = 0.94 + 0.20 * fract(seed * 11.7);
  bool pack = fract(seed * 17.3) < 0.28 && !marshal && !seated, longHair = false;
  // builds: women and men, some heavier, and children (the shares and the measures are priors)
  bool child = !sits && iAt.w < 0.86, woman = fract(seed * 23.9) < 0.44 && !child;
  longHair = fract(seed * 47.3) < (child ? 0.4 : woman ? 0.74 : 0.07);
  float cut = fract(seed * 67.7);
  bool skirt = !sits && !seated && !marshal && (woman || (child && longHair)) && cut < 0.22, shorts = !marshal && !skirt && cut > (child ? 0.45 : 0.68) && uWarm > 0.5;
  float hem = skirt ? 0.95 : shorts ? 0.565 : 0.0;
  if (region == 17 && !skirt) p = vec3(0.0, 0.0, 0.9);
  if (region == 17 && fract(seed * 83.1) < 0.35) p.z = mix(0.99, p.z, 1.45);  // (a longer one)
  if (region == 17) p.x *= 1.0 + 0.9 * min(stride, 0.6) * smoothstep(0.95, 0.5, aPos.z);
  if (region == 9 && !pack) p = vec3(0.0, 0.0, 1.2);
  if (region == 1 && longHair && p.z < 1.63) {
    // (it falls to the shoulders in locks, some longer, and turns in or out at the ends as each wears it: priors)
    float hang = (1.63 - p.z) / 0.065, round_ = atan(p.y, p.x + 0.012), lock_ = sin(3.0 * round_ + 40.0 * seed) * 0.6 + sin(5.0 * round_ + 71.0 * seed) * 0.4;
    p.z -= (0.10 + 0.07 * fract(seed * 23.9) + 0.022 * lock_) * hang; p.x -= 0.02;
    p.xy *= 1.0 + hang * (0.05 * lock_ + 0.22 * (fract(seed * 67.7) - 0.45));
  }
  if (limb != 1 && limb != 6) p.xy *= girth;
  float zz = aPos.z;
  if (woman) {
    if (limb == 4 || limb == 5) { p.y -= (limb == 4 ? 1.0 : -1.0) * 0.022; p.x *= 0.92; }
    if (limb == 0) {
      p.y *= mix(1.0, 0.90, smoothstep(1.15, 1.38, zz));
      p.xy *= 1.0 - 0.10 * exp(-pow((zz - 1.10) / 0.08, 2.0));
      p.y *= 1.0 + 0.06 * exp(-pow((zz - 0.90) / 0.08, 2.0));
      if (aPos.x > 0.0 && region == 2) p.x += 0.030 * exp(-pow((zz - 1.255) / 0.055, 2.0) - pow((abs(aPos.y) - 0.070) / 0.055, 2.0));
    }
  } else if (limb == 0 && !child && region != 9) {
    float belly = 0.075 * max(fract(seed * 3.3) - 0.55, 0.0) / 0.45;
    p.x += belly * exp(-pow((zz - 1.03) / 0.12, 2.0)) * smoothstep(0.0, 0.10, aPos.x);
    p.y *= 1.0 + 1.1 * belly * exp(-pow((zz - 1.02) / 0.14, 2.0));
  }
  if (limb == 1) {
    if (woman) p.xy *= vec2(0.95, 0.94);
    else if (!child && region == 0) {
      // a man's neck goes with his build, 39 cm round on average (it was 36 on all: thinner than the thinnest twentieth of the US Army's
      // 2012 survey, 37.5). The mean and its spread: priors. The chin stays where it is
      float thick = mix(1.0, 1.04 * girth, smoothstep(1.56, 1.53, aPos.z));
      p.y *= thick; if (p.x < 0.0 || aPos.z < 1.515) p.x *= thick;
    }
    if (region == 0 && longHair && abs(aPos.y) > 0.0765) p.y = sign(aPos.y) * 0.066;  // (ears under the hair)
    if (child) p = vec3(p.xy, p.z - 1.50) * (1.0 + 0.9 * (0.86 - iAt.w)) + vec3(0.0, 0.0, 1.50);  // (their heads are nearly grown)
  }
  if ((limb == 2 || limb == 3) && region == 3 && aPos.z < hem) {  // a bare leg: no cloth round it, a calf behind
    vec2 axis = vec2(0.004, limb == 2 ? 0.092 : -0.092);
    float slim = aPos.z > 0.44 ? 0.80 : mix(0.60, 0.78, smoothstep(0.10, 0.33, aPos.z));
    p.xy = axis * girth + (p.xy - axis * girth) * slim;
    p.x -= 0.012 * exp(-pow((aPos.z - 0.34) / 0.09, 2.0));
  }
  if ((region == 10 || region == 16) && limb != 6 && !waves) p = vec3(0.0, -0.2, 1.2);
  float slack = 0.45 + 0.55 * fract(seed * 37.7);  // (a prior)
  if (region >= 10 && region < 16) {  // cloth: ripples that run out from the pole and grow on the way
    float u = limb == 6 ? aBend.x : (aPos.x - 0.03) / 0.75, big = limb == 6 ? 1.0 : 0.5;
    float w = sin(9.0 * u - 7.5 * uClock + 17.0 * (limb == 6 ? aPart.x : seed)) + 0.5 * sin(15.0 * u - 11.0 * uClock + aBend.y);
    p += n * w * u * 0.13 * big;
    n = normalize(n - 0.55 * cos(9.0 * u - 7.5 * uClock + 17.0 * (limb == 6 ? aPart.x : seed)) * (limb == 6 ? vec3(-n.y, n.x, 0.0) : vec3(1.0, 0.0, 0.0)));
    if (limb != 6 && waves) p.x = 0.03 + 0.75 * u * (1.0 - 0.38 * slack * u);  // (one in the hand is slack: its free side comes in, and hangs, below)
  }
  if (region == 6 && (iArms.x < 0.8 || waves)) p = vec3(0.0, -0.2, 1.2);   // nor a phone but when filming
  float swing = sin(iTurn.z), lift = cos(iTurn.z), a = stride;
  if (limb == 1) { p.xy = rot(p.xy, iPose.x); n.xy = rot(n.xy, iPose.x); }
  if (limb >= 2 && limb <= 5) {
    bool leg = limb < 4, left = limb == 2 || limb == 4;
    float sd = left ? 1.0 : -1.0, first, second, hinge = leg ? 0.51 : 1.13, root = leg ? 0.90 : 1.41;
    if (leg) {
      first = sd * swing * 0.62 * a + 0.12 * a;
      second = -(0.04 + 1.15 * a * max(sd * lift + 0.15, 0.0));
      // (standing, the weight is on one leg; the other's knee gives a little: priors)
      float loose = step(0.0, sd * (fract(seed * 29.7) - 0.5)) * max(1.0 - 3.0 * a, 0.0) * (0.35 + 0.65 * fract(seed * 61.3));
      first += 0.17 * loose; second -= 0.30 * loose;
      // (on a chair the shins a little out or in; on the ground the knees drawn up, or, four in ten, the legs out along it. Priors)
      bool out_ = fract(seed * 19.3) < 0.4;
      float easy = 0.25 * (fract(seed * 43.7 + (left ? 0.0 : 0.37)) - 0.4);
      first = mix(first, onGrass ? (out_ ? 1.50 : 2.34) : 1.52, down); second = mix(second, onGrass ? (out_ ? -0.12 : -1.72) : -1.48 + easy, down);
    } else {
      first = (left ? iArms.z : iArms.x) - sd * swing * 0.75 * a;
      second = (left ? iArms.w : iArms.y) + 0.95 * a;
      float rest = down * (1.0 - smoothstep(0.5, 0.9, left ? iArms.z : iArms.x)) * (1.0 - smoothstep(1.57, 1.61, left ? iArms.w : iArms.y));  // (hands on the thighs, or round the knees; not one that holds a drink)
      first = mix(first, onGrass ? 0.75 : 0.28, rest); second = mix(second, onGrass ? 0.55 : 1.15, rest);
      first = mix(first, 2.55 + 0.22 * sin(8.0 * uClock + 40.0 * seed), cheer); second = mix(second, 0.4, cheer);
    }
    p.xz = rot(p.xz - vec2(0.0, hinge), second * aBend.x) + vec2(0.0, hinge); n.xz = rot(n.xz, second * aBend.x);
    if (!leg) {  // forearms folded across the body
      vec2 o = vec2(0.0, sd * 0.22);
      p.xy = rot(p.xy - o, -sd * iPose.y * aBend.x) + o; n.xy = rot(n.xy, -sd * iPose.y * aBend.x);
    }
    p.xz = rot(p.xz - vec2(0.0, root), first * aBend.y) + vec2(0.0, root); n.xz = rot(n.xz, first * aBend.y);
  }
  if (region == 10 && limb != 6 && waves) {
    float u = (aPos.x - 0.03) / 0.75, w = (aPos.z + 0.40) / 0.52;
    p.z -= slack * u * (0.10 + 0.42 * u) * (1.15 - 0.30 * w) + 0.035 * u * sin(11.0 * u + 5.0 * w + 30.0 * seed);
    n = normalize(n + vec3(0.0, 0.0, 0.35 * slack * u));
  }
  float flown = 1.0;
  if (region >= 10 && region < 16 && limb == 6) {
    // a flag on a pole: waves run out along it, deeper toward its free end, its lower corner trailing (their size and speed: priors)
    float u = aBend.x, w = aBend.y, ph = 7.5 * u - 5.5 * uClock + 1.1 * w + aBend.w, gust = 0.75 + 0.25 * sin(0.9 * uClock + aBend.w);
    float deep = 0.17 * gust * u * (1.3 - 0.3 * u), up_ = 0.17 * gust;
    p += aNrm * (deep * sin(ph) + 0.05 * u * sin(2.3 * ph + 2.0 * w)) + vec3(0.0, 0.0, 0.075 * u * sin(0.8 * ph + 1.0));
    flown = 1.0 - 0.45 * min(3.0 * u, 1.0) * (0.5 - 0.5 * sin(ph + 0.9));  // (a trough sees less of the sky)
    float slope = (deep * 7.5 * cos(ph) + up_ * (1.3 - 0.6 * u) * sin(ph) + 0.05 * u * 17.0 * cos(2.3 * ph + 2.0 * w)) / 1.5;
    vec3 along = vec3(aNrm.y, -aNrm.x, 0.0);
    n = normalize(aNrm - along * slope);
  }
  // standing: the feet apart, the weight more on one of them
  if (limb == 2 || limb == 3) p.y += (limb == 2 ? 1.0 : -1.0) * (0.01 + 0.07 * fract(seed * 5.9)) * max(0.9 - aPos.z, 0.0) * max(1.0 - 2.0 * a, 0.0);
  if (limb != 6) p.y += (fract(seed * 9.1) - 0.5) * 0.09 * smoothstep(0.0, 0.95, aPos.z) * max(1.0 - 2.0 * a, 0.0);
  vUv = limb == 6 ? aBend.xy : region == 10 ? vec2((aPos.x - 0.03) / 0.75, (aPos.z + 0.40) / 0.52) : aPos.yz;
  if (limb != 6) {
    if (limb < 2 || limb > 3) { p.xz = rot(p.xz - vec2(0.0, 0.9), -(iPose.z - (onGrass ? -0.12 : 0.20) * down) * smoothstep(0.85, 1.2, aPos.z)) + vec2(0.0, 0.9); }
    p.z -= 0.055 * a * a * abs(swing) + (onGrass ? 0.775 : 0.375) * down;  // (the hip 0.90 m up: 0.525 over a seat 0.42 m high, 0.125 over the ground)
    p.x -= 0.08 * down;
    p *= iAt.w;
    p.xy = rot(p.xy, atan(iTurn.y, iTurn.x)); n.xy = rot(n.xy, atan(iTurn.y, iTurn.x));
    p += iAt.xyz;
  }
  if (uFlat > 0.5) {
    float up = limb == 6 ? (region >= 10 && region < 16 ? 4.0 : aBend.w) : max(p.z - iAt.z, 0.0), foot = limb == 6 ? p.z - up : iAt.z;
    p.xy -= uSunTo.xy * min(up / max(uSunTo.z, 0.05), 6.0 * up);
    p.z = foot + 0.03;
  }
  vSunHere = cloudShade(p.xy);
  vWorld = p; vNrm = n; vAo = aBend.z * flown;
  if (sits) {
    // in a stand: the row's own shares (SceneryLight) of the low sky before it, of the ground out there, and of what the stand passes on, as
    // the building's own corners are lit; less of it on what faces up or back (0.65 and 0.35: priors). As one share of the whole sky's light
    // alone, a full stand was half as bright as in a photograph, and the seats under it brighter than the people on them
    vec2 to = iTurn.xy;
    vec3 over = max(uSH[0] * 0.282095 + uSH[2] * 0.488603 + uSH[6] * 0.630784, vec3(0.0));
    vec3 front = uSH[0] * 0.282095 + uSH[1] * 0.488603 * to.y + uSH[3] * 0.488603 * to.x + uSH[4] * 1.092548 * to.x * to.y - uSH[6] * 0.315392 + uSH[8] * 0.546274 * (to.x * to.x - to.y * to.y);
    vec3 there = belowAt(vec3(p.xy + 18.0 * to, p.z), to) + uBelowMean;
    vBelow = floor(iTurn.z) * 0.01 * max(front - 0.5 * uBelowMean, vec3(0.0)) * 2.0 + fract(iTurn.z) * max(there, vec3(0.0)) + 0.025 * (over + 0.33 * uSunCol * max(uSunTo.z, 0.0));
    vBelow *= max(0.65 + 0.35 * dot(n.xy, to), 0.3);
    vAround = vec4(0.0, 0.0, 0.0, -1.0);
  } else {
    // (each side of them has the light of the place it looks out on, as walls and trees do: at the wood's edge a face has the open road before
    // it. By the spot they stood on they were black there. 5 m: a prior)
    vAround = aroundAt(p + vec3(5.0 * n.xy, 0.0));
    vBelow = belowAt(p, n.xy / (length(n.xy) + 0.3));
  }
  vLoc = aPos; vWho = vec4(seed, float(limb), cap ? 1.0 : 0.0, longHair ? 1.0 : woman || child ? 2.0 : 0.0); vAcross = vec3(-iTurn.y, iTurn.x, 0.0);
  vec3 skin = mix(vec3(0.50, 0.31, 0.21), vec3(0.09, 0.045, 0.027), iLegs.w * iLegs.w);
  vLegs = vec4(uWarm > 0.5 ? skin : vec3(0.018, 0.018, 0.022), hem);  // (tights when it is not warm)
  float h = fract(iPose.w * 7.31);
  vec3 hair = h < 0.45 ? vec3(0.025, 0.018, 0.013) : h < 0.75 ? vec3(0.075, 0.042, 0.022) : h < 0.9 ? vec3(0.22, 0.14, 0.065) : vec3(0.30, 0.29, 0.28);
  vec3 hat = fract(iPose.w * 3.7) < 0.6 ? vec3(0.03, 0.035, 0.05) : iTop.rgb;
  vTint = region == 18 ? iTop.rgb : region == 0 ? skin : region == 1 || region == 5 ? (cap ? hat : hair) : region == 2 ? (limb > 3 && !marshal && fract(seed * 13.1) < 0.2 ? vec3(0.05) + 0.25 * iTop.rgb : iTop.rgb) :
          region == 9 ? mix(vec3(0.035, 0.037, 0.045), vec3(0.16, 0.05, 0.03), step(0.7, fract(seed * 29.3))) : region == 3 ? iLegs.rgb : region == 17 ? mix(iLegs.rgb, vec3(0.20, 0.05, 0.06), step(0.6, fract(seed * 71.9))) :
          region == 4 ? mix(vec3(0.03), vec3(0.45), step(0.7, fract(iPose.w * 5.3))) : vec3(0.02);
  vLayer = float(region) + (marshal ? 20.0 : vest ? 40.0 : 0.0);
  if (region == 10 && limb != 6) vLayer = 10.0 + floor(5.99 * fract(seed * 41.3));
  gl_Position = uVp * vec4(p, 1.0);
})";
// (after the plants' own functions: kFoliageFs up to its main)
const char* kPeopleMain = R"(
uniform float uFlat;
in vec3 vLoc; flat in vec4 vWho; in vec3 vAcross; flat in vec4 vLegs;
float sunAt(vec3 p) {
  float sc = sceneF(p);
  float cs = pcfF(uShadowCar, p, uLightVpCar, 0.002);
  if (cs >= 0.0) sc = min(sc < 0.0 ? 1.0 : sc, cs);
  return sc < 0.0 ? 1.0 : sc;
}
void main() {
  float gloss_ = 0.0;  // (hair's)
  if (uFlat > 0.5) {  // only where the sun shines: the shade of a tree has no second shadow in it
    float day = dot(uSunCol, vec3(0.3333));
    vec3 amb = skyAmbF(vec3(0.0, 0.0, 1.0));
    float share = day * sunDir.z / (day * sunDir.z + dot(amb, vec3(0.3333)) + 1e-4);
    frag = vec4(0.0, 0.0, 0.0, 0.8 * share * sunAt(vWorld) * exp(-length(vWorld - uEye) * 0.004));
    return;
  }
  bool vest = vLayer > 39.5, marshal = vLayer > 19.5 && !vest;
  int region = int(vLayer - (vest ? 40.0 : marshal ? 20.0 : 0.0) + 0.5);
  vec3 n = normalize(vNrm), alb = vTint, v = normalize(uEye - vWorld);
  float shine = 0.0;
  bool flesh = region == 0;
  if (region == 7) {  // tape: red and white bars
    alb = mix(vec3(0.62, 0.60, 0.56), vec3(0.50, 0.03, 0.02), step(0.5, fract(vUv.x * 2.5 + vUv.y)));
    if (!gl_FrontFacing) n = -n;
  } else if (region >= 10 && region < 16) {  // flags, of nobody in particular
    float u = vUv.x, w = vUv.y;
    int k = region - 10;
    alb = k == 0 ? mix(vec3(0.02), vec3(0.72), mod(floor(u * 8.0) + floor(w * 5.0), 2.0))
        : k == 1 ? mix(vec3(0.70, 0.46, 0.02), vec3(0.03), step(abs(u - w), 0.16))
        : k == 2 ? mix(vec3(0.02, 0.20, 0.24), vec3(0.70), step(abs(u - 0.25 - 0.5 * abs(w - 0.5)), 0.10))
        : k == 3 ? mix(vec3(0.62, 0.17, 0.02), vec3(0.02, 0.035, 0.12), step(0.5, u))
        : k == 4 ? mix(vec3(0.42, 0.02, 0.03), vec3(0.72), step(1.2 * abs(u - 0.5) + abs(w - 0.5), 0.36))
        : mix(vec3(0.03, 0.17, 0.06), vec3(0.72, 0.60, 0.05), step(length(vec2((u - 0.5) * 1.5, w - 0.5)), 0.26));
    if (dot(n, v) < 0.0) n = -n;
    {
      // creases that run from the corners it is tied by, and the squares it was folded in (priors)
      vec3 h_ = vec3(0.0);
      for (int i = 0; i < 3; ++i) {
        float a_ = u + (i == 1 ? 0.02 : 0.0), b_ = w + (i == 2 ? 0.02 : 0.0), up_ = atan(1.02 - b_, a_ + 0.04), lo = atan(b_ + 0.02, a_ + 0.04), run = length(vec2(a_, 0.5 - b_));
        h_[i] = 0.030 * mix(vnF(vec2(up_ * 6.0, run * 1.4 + 3.0)), vnF(vec2(lo * 6.0 + 20.0, run * 1.4)), smoothstep(0.75, 0.25, b_))
              + 0.010 * vnF(vec2(a_ * 9.0 + b_ * 5.0, b_ * 8.0 - a_ * 3.0)) - 0.004 * (exp(-pow((fract(a_ * 3.0) - 0.5) / 0.05, 2.0)) + exp(-pow((fract(b_ * 2.0) - 0.5) / 0.05, 2.0)));
      }
      vec2 sl = clamp((h_.yz - h_.x) / 0.02, -0.6, 0.6);
      n = normalize(n - sl.x * normalize(cross(vec3(0.0, 0.0, 1.0), n) + vec3(1e-5)) - sl.y * vec3(0.0, 0.0, 1.0));
      alb *= 0.97 + 0.9 * clamp(sl.x + sl.y, -0.3, 0.3);
    }
    n = normalize(n + 0.25 * sunDir);  // (the light comes through it too)
  } else if (region == 18) {  // an umbrella: taut wet cloth, a shade darker along its ribs; from beneath, what comes through it
    float rib = abs(fract(vUv.x * 8.0) - 0.5) * 2.0;
    alb *= mix(0.72, 1.0, smoothstep(0.97, 0.90, rib)) * (0.92 + 0.16 * vnF(vec2(vUv.x * 40.0, vUv.y * 6.0)));
    shine = 0.5;
    if (dot(n, v) < 0.0) { n = -n; alb *= 0.6; }
  } else if (region == 19) {  // what they brought: vUv.x the colour (0..5 cloth or plastic, 6 a frame's steel, 7 a white lid), + 10 for a checked rug, vUv.y how far across it
    int k = int(vUv.x + 0.5);
    vec3 of[6] = vec3[6](vec3(0.022, 0.035, 0.10), vec3(0.03, 0.09, 0.045), vec3(0.30, 0.03, 0.03), vec3(0.03, 0.031, 0.035), vec3(0.05, 0.16, 0.34), vec3(0.20, 0.19, 0.17));
    alb = k == 6 ? vec3(0.09, 0.09, 0.10) : k == 7 ? vec3(0.62, 0.62, 0.60) : of[k % 10 % 6];
    if (k >= 10) {
      vec2 c = fract(vec2(fract(vUv.y), floor(vUv.y) / 64.0) * 7.0);
      alb = mix(alb, vec3(0.42, 0.40, 0.34), 0.45 * (step(0.55, c.x) + step(0.55, c.y)));
    }
    if (dot(n, v) < 0.0) n = -n;
  } else if (region == 8 || region == 16) alb = vec3(0.45, 0.42, 0.36);
  else if (region == 3 && vWho.y > -0.5 && vLoc.z < vLegs.w && vLegs.w > 0.0) { alb = vLegs.rgb; flesh = vLegs.r > vLegs.b * 1.05; }
  else if (region == 2 && vWho.y > 3.5 && !marshal && fract(vWho.x * 37.1) >= 0.55 && fract(vWho.x * 43.7) < 0.75 && vLegs.r > vLegs.b * 1.05 && vLoc.z < 1.205) {
    // bare below a short sleeve, on three in four of those without a jacket when it is warm (a prior)
    alb = vLegs.rgb * (1.0 - 0.45 * smoothstep(1.185, 1.205, vLoc.z)); flesh = true;
  } else if (region == 17) {  // a skirt's folds, deeper toward its hem
    float fold = sin(atan(vLoc.y, vLoc.x) * 13.0 + 5.0 * vWho.x + 1.5 * vnF(vec2(vLoc.z * 6.0, vWho.x * 9.0)));
    n = normalize(n + 0.35 * smoothstep(0.98, 0.6, vLoc.z) * fold * vAcross);
    alb *= 0.92 + 0.10 * fold;
    if (!gl_FrontFacing) alb *= 0.4;
  } else if (region == 2 || region == 3) {
    // cloth hangs in folds, across at the joints and down between
    float near = 1.0 - smoothstep(12.0, 40.0, length(uEye - vWorld));
    float sd = vWho.x, wrapped = atan(vLoc.y, vLoc.x) * 0.15 + sd * 9.0;
    bool torso = vWho.y < 0.5;
    float bent = region == 2 ? (torso ? smoothstep(1.12, 0.98, vLoc.z) : exp(-pow((vLoc.z - 1.13) / 0.09, 2.0))) : exp(-pow((vLoc.z - 0.50) / 0.10, 2.0)) + smoothstep(0.22, 0.08, vLoc.z);
    // the cloth's height over the body and its slope: creases across where a joint gathers it, long folds hanging or pulled aslant from
    // the shoulder and the hip (their depth, some 5 mm to a crease, and their spacing: priors)
    float axisY = torso ? 0.0 : sign(vLoc.y) * (region == 2 ? 0.186 + 0.10 * (1.42 - vLoc.z) : 0.092);
    vec2 q = vec2(atan(vLoc.y - axisY, vLoc.x) * (torso ? 0.15 : region == 2 ? 0.05 : 0.068) + sd * 9.0, vLoc.z);
    float way = fract(sd * 19.7) < 0.5 ? 1.0 : -1.0, pull = (torso ? 7.0 : 8.0) * way, slant = 14.0 * way, f = 0.0;  // (one way for each person: by the side, they met in a V)
    if (near > 0.0) {
      vec3 h_ = vec3(0.0);
      // (between the joints it lies smooth in places and rucked in others, more on the arms and legs than across a chest: priors, after pair 03 of the third set)
      float ruck = 0.010 * smoothstep(0.38, 0.72, vnF(q * vec2(5.0, 4.0) + 21.0)) * (torso ? 0.8 : 1.0);
      for (int i = 0; i < 3; ++i) {
        vec2 o = q + (i == 1 ? vec2(0.004, 0.0) : i == 2 ? vec2(0.0, 0.004) : vec2(0.0));
        float a_ = vnF(vec2(o.x * 9.0 - o.y * 6.0, o.y * 19.0 + o.x * slant + 3.0)), b_ = vnF(vec2(o.x * 21.0 + o.y * pull, o.y * 4.0 + 4.0));
        h_[i] = (0.0008 + ruck + 0.008 * bent) * (1.0 - abs(2.0 * a_ - 1.0)) + 0.013 * b_;
      }
      vec2 slope = near * clamp((h_.yz - h_.x) / 0.004, -0.6, 0.6);
      vec3 round_ = cross(vec3(0.0, 0.0, 1.0), n);
      n = normalize(n - slope.x * round_ - slope.y * vec3(0.0, 0.0, 1.0));
      f = near * (h_.x / (0.0070 + 0.6 * ruck + 0.004 * bent) - 1.0);
    }
    alb *= 1.0 + 0.20 * f;
    if (!marshal) alb = mix(alb, vec3(dot(alb, vec3(0.3, 0.6, 0.1))) * 1.15 + 0.012, 0.24);  // (washed many times: a prior)
    float kind = fract(sd * 37.1), other = fract(sd * 53.9), front = step(0.0, vLoc.x), y = vLoc.y, z = vLoc.z;
    vec3 second = other < 0.3 ? vec3(0.62, 0.61, 0.58) : other < 0.5 ? vec3(0.05, 0.055, 0.065) : other < 0.65 ? vec3(0.30, 0.31, 0.33) : other < 0.8 ? vec3(0.05, 0.09, 0.20) : vec3(0.36, 0.05, 0.045);
    if (region == 2 && !marshal) {
      if (kind < 0.32) {
        // a jacket worn open over a shirt
        float gap = 0.022 + 0.055 * smoothstep(1.40, 0.95, z) + 0.05 * smoothstep(1.36, 1.44, z);
        if (torso && front > 0.5) {
          float in_ = 1.0 - smoothstep(gap - 0.004, gap + 0.004, abs(y));
          alb = mix(alb, second * (1.0 + 0.2 * f), in_);
          alb *= 1.0 - 0.55 * exp(-pow((abs(y) - gap) / 0.008, 2.0));  // (the edge's shade)
        }
      } else if (kind < 0.55) {
        // zipped to the neck: the zip, a yoke of a second colour on some, pockets
        if (torso && front > 0.5) {
          alb = mix(alb, vec3(0.02), 0.8 * exp(-pow(y / 0.006, 2.0)));
          alb *= 1.0 - 0.5 * exp(-pow((abs(y) - 0.085 - 0.25 * (z - 0.99)) / 0.005, 2.0)) * step(0.93, z) * step(z, 1.05);
        }
        if (other > 0.45 && z > 1.27 + (torso ? 0.0 : 0.02)) alb = second;
        alb *= 1.0 - 0.4 * exp(-pow((z - 1.27) / 0.005, 2.0));
      } else if (kind < 0.70) {
        // a checked shirt
        // (the body's by how far across it, or front to back at its sides: by the turn round it, the checks ran together at the neck like a gathered sack)
        float over_ = torso ? (abs(dot(n, vAcross)) > 0.75 ? vLoc.x + 0.05 : y) : wrapped;
        vec2 c = vec2(over_ * 22.0, z * 22.0);
        vec2 band = smoothstep(0.42, 0.46, abs(fract(c) - 0.5) * 2.0 * 0.8);
        vec3 chk = mix(alb, second, 0.5 * (band.x + band.y));
        alb = mix(mix(alb, second, 0.35), chk, near);
        if (torso) {
          // its front: a buttoned edge, a pocket on the chest, a collar turned down, and the neck open or not (their sizes: priors)
          float neckV = front * step(0.4, other) * step(vLegs.b * 1.05, vLegs.r) * smoothstep(0.003, -0.003, abs(y) - 0.55 * (z - 1.335));
          float wing = z - (1.385 - (front > 0.5 ? 0.35 * abs(abs(y) - 0.055) : 0.0)), px = fwidth(z) + 0.001;
          if (front > 0.5) {
            alb *= 1.0 - 0.40 * exp(-pow((y - 0.016) / 0.003, 2.0));
            vec2 b_ = vec2(y, (fract(z / 0.085) - 0.5) * 0.085);
            alb = mix(alb, vec3(0.42, 0.41, 0.38), near * (1.0 - smoothstep(0.0045, 0.0045 + px, length(b_))) * step(z, 1.34));
            float pk = max(abs(y - 0.085) - 0.045, abs(z - 1.235) - 0.052);
            alb *= 1.0 - 0.30 * near * exp(-pow(pk / 0.003, 2.0)) * step(other, 0.8);
          }
          alb *= 1.0 - 0.45 * exp(-pow(min(wing, 0.0) / 0.010, 2.0)) * step(wing, 0.0);  // (the shade under the collar)
          alb *= mix(1.0, 1.10, step(0.0, wing));
          if (neckV > 0.0) { alb = mix(alb, vLegs.rgb * 0.8, neckV); flesh = neckV > 0.5; }
        }
      } else if (kind < 0.85) {
        // a hooded top: its pocket, cords, and the hood lying on the shoulders
        if (torso && front > 0.5) {
          float px = max(abs(y) - 0.10 + 0.35 * max(z - 1.0, 0.0), abs(z - 0.99) - 0.07);
          alb *= 1.0 - 0.4 * exp(-pow(px / 0.006, 2.0));
          alb = mix(alb, vec3(0.55), 0.8 * exp(-pow((abs(y) - 0.028) / 0.004, 2.0)) * step(1.27, z) * step(z, 1.42));
        }
        alb *= 1.0 - 0.35 * exp(-pow((z - 1.415) / 0.014, 2.0));
      } else if (torso) {
        // something printed on the chest, or a band round it
        if (other < 0.5) alb = mix(alb, second, smoothstep(0.062, 0.056, abs(z - 1.22)));
        else if (front > 0.5) alb = mix(alb, second, smoothstep(0.0, 0.008, 0.062 - length(vec2(y * 0.8, z - 1.25))) * step(0.35, vnF(vec2(y, z) * 60.0)));
      }
    }
    if (region == 2) alb *= 1.0 - 0.45 * exp(-pow((z - (torso ? 0.850 : 0.925)) / 0.007, 2.0));  // (hems and cuffs)
    if (vest && region == 2 && torso) {
      // a yellow waistcoat over whatever they wear: two silver bands round it, two over the shoulders, a neck cut in a V, its front open a
      // finger's width (its cut, and one in six wearing one: priors, after photographs of stewards and photographers)
      float neck = front > 0.5 ? 0.012 + 0.24 * max(z - 1.20, 0.0) : 0.075 * smoothstep(1.38, 1.42, z), cover = smoothstep(0.0, 0.004, abs(y) - max(neck, front > 0.5 ? 0.008 : 0.0)) * step(0.90, z) * step(abs(y), 0.185);
      if (front < 0.5 && z < 1.38) cover = step(0.90, z) * step(abs(y), 0.185);
      bool band = abs(z - 1.00) < 0.025 || abs(z - 1.13) < 0.025 || (abs(abs(y) - 0.115) < 0.025 && z > 1.13);
      alb = mix(alb, band ? vec3(0.55, 0.56, 0.55) : vec3(0.52, 0.68, 0.04) * (1.0 + 0.2 * f), cover);
      if (band && cover > 0.5) shine = 1.0;
    }
    if (region == 3) {
      // seams down the sides, turned hems, and denim worn pale on the thigh and the seat
      bool denim = alb.b > 1.25 * alb.r;
      float worn = exp(-pow((z - 0.68) / 0.14, 2.0)) * front * (0.5 + 0.8 * vnF(vec2(y * 40.0, z * 22.0)));
      if (denim) alb = mix(alb, alb * 2.1 + 0.02, 0.80 * worn);
      else alb *= 1.0 + 0.35 * worn;
      alb *= 1.0 - 0.3 * exp(-pow(vLoc.x / 0.006, 2.0));
      alb *= 1.0 - 0.3 * exp(-pow((z - 0.105) / 0.006, 2.0));
      alb *= 1.0 - 0.25 * smoothstep(0.16, 0.07, z) * vnF(vec2(wrapped * 30.0, z * 40.0));  // (dirt from the ground)
    }
    if (marshal && region == 2 && (abs(vUv.y - 1.02) < 0.022 || abs(vUv.y - 1.17) < 0.022)) { alb = vec3(0.55, 0.56, 0.55); shine = 1.0; }
  } else if (region == 0 && vUv.y > 1.6 && vUv.y < 1.70) {
    // brows, and eyes: the white, the iris, the lashes over them (far off no more than their shade)
    float ax = abs(vUv.x) - 0.031, az = vUv.y - 1.649, face = step(0.03, vLoc.x) * step(0.5, vWho.y) * step(vWho.y, 1.5);
    float open = face * (1.0 - smoothstep(0.85, 1.1, length(vec2(ax / 0.0135, az / 0.0052))));
    float iris = 1.0 - smoothstep(0.0045, 0.0058, length(vec2(ax, az - 0.0006)));
    float hue = fract(vWho.x * 91.7);
    alb = mix(alb, mix(vec3(0.27, 0.25, 0.235), hue < 0.6 ? vec3(0.035, 0.018, 0.010) : hue < 0.85 ? vec3(0.05, 0.09, 0.14) : vec3(0.06, 0.08, 0.04), iris), open);
    alb *= 1.0 - 0.80 * face * exp(-pow(ax / 0.014, 2.0) - pow((az - 0.0058 + 9.0 * ax * ax) / 0.0018, 2.0));
    alb *= 1.0 - 0.60 * face * exp(-pow(ax / 0.017, 2.0) - pow((vUv.y - 1.670 + 6.0 * ax * ax) / 0.0038, 2.0));
  }
  if (region == 0 && vWho.y > 0.5 && vWho.y < 1.5) {
    float face = step(0.02, vLoc.x);
    {
      // blood near the skin: the nose, the ears and the cheeks redder, the brow and the jaw less, no two patches alike; and the lines a face has, from
      // the nose to the mouth's corners, under the eyes, across the brow, deeper on the grey-haired (their depth: priors)
      float ay = abs(vLoc.y), z = vLoc.z, m_ = vnF(vLoc.yz * 38.0 + vWho.x * 50.0) * 0.6 + vnF(vLoc.yz * 110.0 + vLoc.x * 60.0) * 0.4;
      float red = 0.35 * face * exp(-pow(vLoc.y / 0.016, 2.0) - pow((z - 1.612) / 0.018, 2.0)) + 0.35 * smoothstep(0.066, 0.078, ay) * step(1.57, z) * step(z, 1.67) + 0.5 * (m_ - 0.5);
      alb *= vec3(1.0) + red * vec3(0.06, -0.16, -0.17);
      alb *= 0.90 + 0.20 * m_;
      float old = 0.35 + 0.65 * fract(vWho.x * 73.1);
      float fold = exp(-pow((ay - 0.019 - 0.42 * (1.612 - z)) / 0.0035, 2.0)) * step(1.578, z) * step(z, 1.614);
      fold += 0.6 * exp(-pow((z - 1.6335 + 3.5 * pow(ay - 0.031, 2.0) * 4.0) / 0.0028, 2.0)) * step(abs(ay - 0.031), 0.016);
      fold += 0.35 * smoothstep(0.75, 0.95, abs(2.0 * fract(z / 0.013 + 0.6 * vnF(vLoc.yz * 30.0)) - 1.0)) * smoothstep(1.680, 1.688, z) * step(ay, 0.045);
      alb *= mix(vec3(1.0), vec3(0.72, 0.60, 0.56), clamp(face * old * fold, 0.0, 1.0));
    }
    alb = mix(alb, alb * vec3(0.85, 0.52, 0.50), 0.7 * face * exp(-pow(vLoc.y / 0.020, 2.0) - pow((vLoc.z - 1.583) / 0.006, 2.0)));  // lips
    alb *= mix(vec3(1.0), vec3(1.10, 0.92, 0.90), face * exp(-pow((abs(vLoc.y) - 0.045) / 0.02, 2.0) - pow((vLoc.z - 1.62) / 0.022, 2.0)));  // cheeks
    if (vWho.w < 0.5 && fract(vWho.x * 61.3) < 0.45)  // a beard, or a day without a razor
      alb = mix(alb, vec3(0.05, 0.035, 0.025), (fract(vWho.x * 61.3) < 0.25 ? 0.75 : 0.28) * smoothstep(1.601, 1.592, vLoc.z - 1.1 * max(abs(vLoc.y) - 0.030, 0.0)) * smoothstep(1.518, 1.530, vLoc.z) * step(-0.01, vLoc.x)
                * (1.0 - face * smoothstep(1.25, 0.85, length(vec2(vLoc.y / 0.024, (vLoc.z - 1.579) / 0.0085)))));
  } else if (region == 1) {
    if (vWho.z < 0.5 || vLoc.z < 1.66) {
      // hair: strands, and an uneven edge (a cap's cloth has neither)
      float str = vnF(vec2(atan(vLoc.y, vLoc.x + 0.02) * 26.0 + vWho.x * 40.0, vLoc.z * 18.0)), near = 1.0 - smoothstep(10.0, 30.0, length(uEye - vWorld));
      if ((vWho.w < 0.5 || vWho.w > 1.5) && vLoc.z < 1.592 + 0.035 * str + 0.05 * smoothstep(-0.05, 0.03, vLoc.x)) discard;
      if (vWho.w > 0.5 && vWho.w < 1.5) {
        // (long hair: waves down its length, thin ends that finish at different heights, darker underneath and toward the neck. Priors)
        float hang = clamp((1.63 - vLoc.z) / 0.065, 0.0, 1.0), fine_ = vnF(vec2(atan(vLoc.y, vLoc.x + 0.02) * 60.0 + vWho.x * 40.0, vLoc.z * 9.0));
        if (hang > 0.70 + 0.55 * (0.5 * str + 0.5 * fine_)) discard;
        str = mix(str, fine_, 0.45) + 0.16 * hang * sin(hang * 9.0 + 6.0 * vnF(vec2(atan(vLoc.y, vLoc.x + 0.02) * 4.0, vWho.x * 30.0)));
        alb *= 1.0 - 0.35 * hang * smoothstep(-0.03, 0.05, vLoc.x);
      }
      alb *= 1.0 + near * 1.1 * (str - 0.45);
      n = normalize(n + near * 0.6 * (str - 0.5) * vAcross);
      // (each strand is a thin cylinder: together they shine in a band across the head, not a spot. Kajiya and Kay 1989; its strength a prior)
      float along = dot(normalize(v + sunDir), normalize(vec3(0.0, 0.0, 1.0) - n * n.z + 1e-4));
      gloss_ = near * (0.35 + 1.3 * str) * pow(max(1.0 - along * along, 0.0), 30.0);
    }
  }
  float sc = sunAt(vWorld), ndl = max(dot(n, sunDir), 0.0);
  float lamp = floodLight(vWorld, n) + headLight(vWorld, n) * (1.0 + 12.0 * shine);  // (tape throws the lamps back)
  vec3 under = skyAmbF(n) * vAround.a + vAround.rgb;
  under = max(under + (vBelow + uBelowMean * (1.0 - vAround.a)) * 0.5 * (1.0 - n.z), 0.25 * under);
  if (vAround.a < -0.5) under = vBelow;  // (seated in a stand: kPeopleVs)
  // (a sitter's row share has the stand's own shade in it already: only their neighbours' and their own body's is left, half as deep. A prior)
  float open_ = vAround.a < -0.5 ? 0.5 + 0.5 * vAo : 0.80 * vAo;
  // (light goes a little way into skin and comes out red: it reaches round past the shade's edge, red furthest. How far: a prior)
  vec3 turned = flesh ? max((dot(n, sunDir) + vec3(0.09, 0.045, 0.035)) / vec3(1.09, 1.045, 1.035), 0.0) : vec3(ndl);
  vec3 c = alb * (open_ * under + 0.92 * turned * sc * uSunCol + lamp);
  c += gloss_ * (0.03 + 0.25 * alb) * ndl * sc * uSunCol;
  if (flesh) {  // (and it has a soft sheen)
    vec3 h = normalize(v + sunDir);
    c += 0.035 * pow(max(dot(n, h), 0.0), 18.0) * ndl * sc * uSunCol * 3.0;
  }
  vec3 dv = vWorld - uEye;
  float f = 1.0 - exp(-length(dv) * uFog);
  if (f > 0.0) c = mix(c, textureLod(uEnv, normalize(vec3(dv.xy, 0.0) + vec3(0.0, 0.0, 0.03 * length(dv.xy))), 4.0).rgb, f);
  frag = vec4(toDispF(c), 1.0);
})";

// the plants' depth alone, with the holes and soft edges drawFoliage's own shader gives them
const char* kFoliageFirstFs = R"(#version 330 core
in vec3 vWorld;
in vec2 vUv;
in float vLayer, vFlat;
uniform sampler2DArray uFoliageTex;
uniform vec3 uEye;
out vec4 frag;
bool givesWay(float part) {  // whether this pixel is the tree's other form's (kFoliageVs, vLayer)
  if (part < 0.5) return false;
  float d = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), k = (part - 0.5) / 16.0;
  return k < 1.0 ? d > k : d <= k - 1.0;
}
void main() {
  float part = floor((vLayer + 50.0) / 100.0), layer_ = vLayer - 100.0 * part, vLayer = layer_;
  if (givesWay(part)) discard;
  float alpha = 1.0;
  if (vLayer >= -0.5) {
    float cov = vFlat * texture(uFoliageTex, vec3(vUv, vLayer)).a * mix(1.0, 1.55, smoothstep(25.0, 150.0, length(uEye - vWorld)));
    if (cov < 0.28) discard;
    alpha = clamp(cov * 1.15, 0.0, 1.0);
  }
  frag = vec4(0.0, 0.0, 0.0, alpha);
})";
const char* kFoliageFs = R"(#version 330 core
in vec3 vWorld, vNrm, vTint, vBelow; in vec4 vAround; uniform vec3 uBelowMean;
in vec2 vUv;
in float vLayer, vAo, vFlat;
uniform sampler2DArray uFoliageTex, uWorldAlb, uWorldNrm, uFoliageLit;
uniform samplerCube uEnv;
uniform sampler2DShadow uShadowNear, uShadowFar; uniform sampler2DArrayShadow uShadowCar;
uniform mat4 uLightVpNear, uLightVpFar, uLightVpCar;
uniform vec2 uSceneBias;
uniform vec3 uSH[9], sunDir, uSunCol, uEye;
uniform float uSunSlope;
in float vSunHere;  // the clouds' shade
#define uSunCol (uSunCol * vSunHere)
uniform float uExposure, uFog, uLinearOut, uWet, uRain;
uniform int uCover;
out vec4 frag;
float hashF(ivec2 p) {
  uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float(h ^ (h >> 16)) / 4294967295.0;
}
float vnF(vec2 x) {
  vec2 f = fract(x), u = f * f * (3.0 - 2.0 * f);
  ivec2 i = ivec2(floor(x));
  return mix(mix(hashF(i), hashF(i + ivec2(1, 0)), u.x), mix(hashF(i + ivec2(0, 1)), hashF(i + ivec2(1, 1)), u.x), u.y);
}
)" ES_TENT R"(
float pcfF(sampler2DShadow m, vec3 wp, mat4 vp, float bias) {
  vec4 l = vp * vec4(wp, 1.0);
  vec3 p = l.xyz / l.w * 0.5 + 0.5;
  if (p.x < 0.01 || p.x > 0.99 || p.y < 0.01 || p.y > 0.99 || p.z > 1.0) return -1.0;
  // (far off one sample does: the map's own filter softens it)
  if (length(uEye - wp) > 45.0) return texture(m, vec3(p.xy, p.z - bias));
  float size = float(textureSize(m, 0).x), bu, bv, s = 0.0;
  vec3 tu, tv, wu, wv;
  tent(p.x * size, bu, tu, wu);
  tent(p.y * size, bv, tv, wv);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) s += wu[i] * wv[j] * texture(m, vec3(vec2(bu + tu[i], bv + tv[j]) / size, p.z - bias));
  return s;
}
uniform vec4 uNearAt;  // (as the main shader's)
float sceneF(vec3 wp) {
  vec2 off = abs((uLightVpNear * vec4(wp, 1.0)).xy - uNearAt.xy);
  float past = smoothstep(uNearAt.z, uNearAt.w, max(off.x, off.y)), sc = past < 1.0 ? pcfF(uShadowNear, wp, uLightVpNear, uSceneBias.x) : -1.0;
  if (sc >= 0.0 && past <= 0.0) return sc;
  float wide = pcfF(uShadowFar, wp, uLightVpFar, uSceneBias.y);
  return sc < 0.0 ? wide : mix(sc, wide < 0.0 ? 1.0 : wide, past);
}
float pcfF(sampler2DArrayShadow m, vec3 wp, mat4 vp, float bias) {
  vec4 l = vp * vec4(wp, 1.0);
  vec3 p = l.xyz / l.w * 0.5 + 0.5;
  if (p.x < 0.01 || p.x > 0.99 || p.y < 0.01 || p.y > 0.99 || p.z > 1.0) return -1.0;
  if (length(uEye - wp) > 45.0) return texture(m, vec4(p.xy, 0.0, p.z - bias));
  float size = float(textureSize(m, 0).x), bu, bv, s = 0.0;
  vec3 tu, tv, wu, wv;
  tent(p.x * size, bu, tu, wu);
  tent(p.y * size, bv, tv, wv);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) s += wu[i] * wv[j] * texture(m, vec4(vec2(bu + tu[i], bv + tv[j]) / size, 0.0, p.z - bias));
  return s;
}
vec3 skyAmbF(vec3 n) {
  vec3 e = uSH[0] * 0.282095
         + uSH[1] * 0.488603 * n.y + uSH[2] * 0.488603 * n.z + uSH[3] * 0.488603 * n.x
         + uSH[4] * 1.092548 * n.x * n.y + uSH[5] * 1.092548 * n.y * n.z
         + uSH[6] * 0.315392 * (3.0 * n.z * n.z - 1.0)
         + uSH[7] * 1.092548 * n.x * n.z + uSH[8] * 0.546274 * (n.x * n.x - n.y * n.y);
  return max(e, vec3(0.0));
}
vec3 toDispF(vec3 c) {
  if (uLinearOut > 0.5) return c;
  c *= 0.9 * uExposure * ES_WB;
  c = ES_CONTRAST(c);
  c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
  return pow(c, vec3(1.0 / 2.2));
}
bool givesWay(float part) {  // whether this pixel is the tree's other form's (kFoliageVs, vLayer)
  if (part < 0.5) return false;
  float d = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), k = (part - 0.5) / 16.0;
  return k < 1.0 ? d > k : d <= k - 1.0;
}
void main() {
  vec3 n = normalize(vNrm);
  vec3 v = normalize(uEye - vWorld);
  float dist = length(uEye - vWorld);
  vec3 alb;
  float alpha = 1.0;
  float part = floor((vLayer + 50.0) / 100.0), layer_ = vLayer - 100.0 * part, vLayer = layer_;
  if (uLinearOut < 0.5 && givesWay(part)) discard;
  // (metres across a tree's own picture, for what varies over its crown: along one line over the ground it was drawn out into bars where the eye looks along that)
  bool wholeTree = vLayer > 4.5 && vLayer < 14.5 && abs(vLayer - 9.0) > 0.5 && abs(vLayer - 11.0) > 0.5;
  float across = wholeTree ? vUv.x * 10.0 + 57.0 * vTint.g : vWorld.x + 0.6 * vWorld.y;
  // (and up it, in the same metres: an oak's picture also stands for bilberry half a metre tall, where the world's drew every clump out into an upright bar)
  float upIt = wholeTree ? -11.0 * vUv.y : vWorld.z, small = wholeTree ? clamp(length(fwidth(vWorld)) / (10.0 * length(fwidth(vUv)) + 1e-6), 0.03, 1.0) : 1.0;
  float crown = -1.0;  // a whole tree: how its boughs, shading each other, take the sun here
  bool blade = vLayer < -2.5, isBark = vLayer < -0.5 && !blade;
  if (blade) {
    // the ground scan's own mean colour, brought to living grass as it is there; its foot stands in the shade of the rest (priors)
    alb = vec3(0.0817, 0.1072, 0.0494) * vTint * mix(vec3(0.56, 0.58, 0.54), vec3(1.55, 1.48, 1.36), smoothstep(0.0, 0.85, vUv.y));
    n = vec3(0.0, 0.0, 1.0);
  } else if (isBark) {
    if (vLayer < -1.5) {
      // white birch: papery, stained with grey; short dark dashes lying round it; black scars where boughs were, wider than
      // tall and part of the way round; the foot of an old tree is black and furrowed
      float up = vWorld.z, round = vUv.x * 6.0 + floor(vWorld.x) * 3.7;
      alb = mix(vec3(0.50, 0.47, 0.42), vec3(0.36, 0.33, 0.29), smoothstep(0.35, 0.75, vnF(vec2(round * 0.9, up * 0.8))));
      float dash = smoothstep(0.70, 0.80, vnF(vec2(round * 1.7, up * 26.0))) * smoothstep(0.35, 0.6, vnF(vec2(round, up * 3.0) + 9.0));
      float scar = smoothstep(0.74, 0.84, vnF(vec2(round * 0.8 + 31.0, up * 2.6)));
      float foot = smoothstep(0.86, 0.98, vUv.y + 0.10 * (vnF(vec2(round * 2.0, up * 3.0)) - 0.5));
      alb = mix(alb, vec3(0.07, 0.062, 0.055), max(max(dash * 0.7, scar * 0.9), foot * 0.85));
    } else {
      // a pine's bark, scanned, once round the trunk and up it by the metre (vUv.y, downward); its rusty plates greyed, for a fir (a prior)
      vec3 at = vec3(vUv.x, vUv.y * 0.7, 6.0);
      vec4 b = texture(uWorldAlb, at), m = texture(uWorldNrm, at);
      float grey = 0.55;
      vec3 rust = vec3(1.0);
      // (a pine's own: from a third of the way up the plates are thin and rusty: colour and height by eye from photographs)
      if (vLayer < -1.2) { float up = smoothstep(4.0, 8.5, -vUv.y); grey = mix(0.74, 0.10, up); rust = mix(vec3(1.0), vec3(1.5, 1.05, 0.75), up); }
      alb = 1.25 * rust * mix(b.rgb, vec3(dot(b.rgb, vec3(0.33))) * vec3(1.08, 1.0, 0.92), grey);
      vec2 tn = (m.zw * 2.0 - 1.0) * (1.0 - smoothstep(12.0, 40.0, dist));
      vec3 round_ = normalize(vec3(-n.y, n.x, 0.0) + vec3(1e-5, 0.0, 0.0)), up_ = cross(n, round_);
      n = normalize(n + round_ * tn.x - up_ * tn.y);
      alb *= 1.45 * sqrt(m.r);  // (with m.r alone, 0.03 of the light came back and trunks were black posts; dry bark gives 0.05 to 0.15: a prior)
    }
  } else {
    vec4 tex = texture(uFoliageTex, vec3(vUv, vLayer));
    float cov = vFlat * tex.a * mix(1.0, 1.55, smoothstep(25.0, 150.0, dist));
    if (cov < 0.28) discard;
    alpha = uLinearOut > 0.5 ? 1.0 : clamp(cov * 1.15, 0.0, 1.0);
    alb = tex.rgb * vTint;
    if (abs(vLayer - 3.0) < 0.5 || abs(vLayer - 9.0) < 0.5) alb *= vec3(1.0, 0.98, 1.36);  // (as the turf: DESIGN 16.17)
    // (one model's leaves are half as green again as every other tree's here: brought toward them)
    if (abs(vLayer - 1.5) < 0.75 || abs(vLayer - 7.0) < 0.5) alb *= mix(vec3(1.0), abs(vLayer - 2.0) < 0.5 ? vec3(1.0, 0.95, 1.0) : vec3(1.20, 0.86, 1.05), smoothstep(1.02, 1.20, alb.g / max(alb.r, 1e-4)));
    // (a tuft's pale stems stand in the shade of the turf round them; only its tips are in the open: priors)
    if (abs(vLayer - 3.0) < 0.5) alb *= mix(vec3(1.08), vec3(0.66, 0.72, 0.58), smoothstep(0.35, 0.95, vUv.y));
    // (the bark in the broad trees' pictures came green as the leaves were tinted, and smooth: told from leaves by its blue, over 0.45 of its
    // green where theirs is under 0.4, it gets dry bark's own grey brown and upright furrows. Colour and furrows: priors)
    if (vLayer > 4.5 && vLayer < 14.5 && abs(vLayer - 9.0) > 0.5 && !(vLayer > 5.5 && vLayer < 7.5) && vLayer < 12.5) {
      float wood = smoothstep(0.42, 0.56, tex.b / max(tex.g, 1e-3)), up = upIt;
      float furrow = vnF(vec2(vUv.x * 210.0, up * 1.6)) * 0.65 + vnF(vec2(vUv.x * 520.0, up * 5.0)) * 0.35;
      alb = mix(alb, dot(tex.rgb, vec3(0.30, 0.59, 0.11)) * vec3(0.95, 0.80, 0.66) * mix(1.0, 0.45 + 1.1 * furrow, 1.0 - smoothstep(60.0, 140.0, dist)), wood);
      // (leaves in clumps an arm or two across, the gaps between them near black: over the crown 0.6 as bright as it was and twice as
      // uneven, as measured off the pictures 11 and 12. Priors)
      vec2 at = vec2(across, upIt * 1.25);
      alb *= mix(mix(0.30, 1.02, smoothstep(0.32, 0.66, 0.6 * vnF(at * 1.3) + 0.4 * vnF(at * 3.7 + 9.0))) * vec3(0.98, 1.0, 1.0), vec3(1.0), wood);
    }
    if (!gl_FrontFacing) n = -n;
    bool whole = wholeTree;
    if (whole) {
      // a whole tree on crossed pictures: lit as the round crown it stands for, seen from here, so that the pictures agree
      vec2 to = normalize(v.xy + vec2(1e-5)), at = vNrm.xy * (2.0 * vUv.x - 1.0), side = at - to * dot(at, to);
      n = normalize(vec3(side + to * sqrt(max(1.0 - dot(side, side), 0.0)), 0.15 + 0.5 * (1.0 - vUv.y)));
      float lit = vLayer < 6.5 ? vLayer - 5.0 : abs(vLayer - 7.0) < 0.5 ? 2.0 : abs(vLayer - 10.0) < 0.5 ? 3.0 : vLayer > 11.5 ? vLayer - 8.0 : -1.0;
      if (lit > -0.5) {
        // lit from the left, right, above and this side (render_plants_light.py), blended by the squares of the sun's direction in the
        // picture's frame, as an ambient cube is (2.8 below: a prior, for the spread of light and dark in photographs of such a wood); from behind, what the darker side has. Over their mean: 1 / (4 mean) is what the picture's
        // own colour, taken under an even white sky, stands for
        vec4 q = texture(uFoliageLit, vec3(vUv, lit));
        q = pow(q, vec4(3.5));
        float x = dot(sunDir.xy, vNrm.xy), z = sunDir.z, back = 0.6 * min(q.r, q.g), y2 = max(1.0 - x * x - z * z, 0.0);
        bool ours = dot(sunDir.xy, vec2(vNrm.y, -vNrm.x)) * dot(v.xy, vec2(vNrm.y, -vNrm.x)) > 0.0;
        crown = (x * x * (x < 0.0 ? q.r : q.g) + max(z, 0.0) * z * q.b + y2 * (ours ? q.a : back)) / (4.0 / 6.0 * (q.r + q.g + q.b + q.a + 2.0 * back) + 0.02);
      }
    }
    // soft upward-biased normal so intersecting cards blend as a volumetric crown
    // (grass takes the light as the ground it covers does)
    n = normalize(mix(n, vec3(0.0, 0.0, 1.0), abs(vLayer - 3.0) < 0.5 || abs(vLayer - 9.0) < 0.5 ? 0.92 : whole ? 0.12 : 0.38));
  }
  if (!blade && !isBark && uCover != 2 && (vLayer < 1.25 || vLayer > 12.5)) {
    // needles: more olive than the pictures of them came, and between the boughs, where the crown shades itself, near black (measured
    // off the picture 06: red to green 0.85, the darkest tenth a tenth as bright as the lightest. Priors)
    vec2 q = vec2(across, upIt * 1.7);
    // (not the trunk and boughs in a pine's picture, told by being redder than green: tinted as needles they were yellow poles. Grey brown
    // below, rusty from a third of the way up, as the near form's bark: priors)
    float wood = vLayer > 12.5 && vLayer < 14.5 ? smoothstep(0.90, 1.02, alb.r / (vTint.r / vTint.g) / max(alb.g, 1e-4)) : 0.0;
    vec3 bark = dot(alb, vec3(0.30, 0.59, 0.11)) * (vLayer < 13.5 ? 0.5 : 1.0) * mix(vec3(1.10, 1.0, 0.90), vec3(1.55, 1.03, 0.72), smoothstep(0.68, 0.45, vUv.y));
    alb *= vec3(1.42, 1.16, 0.85) * mix(0.34, 1.26, smoothstep(0.34, 0.62, 0.62 * vnF(q * 1.1) + 0.38 * vnF(q * 3.9 + 5.0)));
    alb = mix(alb, bark, wood);
  }
  if (uCover == 2 && !blade) {
    // snow lying on the boughs, in lumps, more toward a branch's upper side and a crown's top; a plastering up one side of
    // the trunks (how much: a prior)
    float lump = 0.6 * vnF(vec2(vWorld.x + 0.7 * vWorld.y, vWorld.z * 1.6 - 0.4 * vWorld.y) * 1.9) + 0.4 * vnF(vec2(vWorld.x * 0.8 - vWorld.y, vWorld.z * 1.8) * 6.5);
    float lies = isBark ? max(smoothstep(0.50, 0.72, lump + 0.35 * n.x) * 0.8, 1.25 * smoothstep(0.25, 0.60, n.z + 0.3 * (lump - 0.5))) : 0.0;
    if (!isBark) {
      // (in clumps with sharp edges a hand or two across, longer than tall, the boughs between them bare and dark; softer where a
      // pixel covers one. Coverage about two fifths: a prior, from the picture 08)
      float clump = vnF(vec2((vWorld.x + 0.6 * vWorld.y) * 6.0, vWorld.z * 11.0)), crumb = vnF(vec2((vWorld.x - 0.7 * vWorld.y) * 19.0, vWorld.z * 27.0));
      float wide = mix(0.045, 0.16, smoothstep(0.02, 0.10, length(fwidth(vWorld))));
      float bar = mix(0.575, 0.615, smoothstep(40.0, 140.0, distance(vWorld, uEye)));
      lies = smoothstep(bar - wide, bar + wide, 0.42 * lump + 0.38 * clump + 0.20 * crumb + 0.10 * (n.z - 0.4)) * 1.2;
      alb *= vec3(0.80, 0.66, 0.72);  // (needles in winter: duller, more olive)
    }
    alb = mix(alb, vec3(0.64, 0.67, 0.72), min(0.80 * lies, 1.0));
  }
  float sc = 1.0;
  if (abs(vLayer - 6.0) > 0.5 && abs(vLayer - 14.0) > 0.5) {  // not the distant trees (f_fir_b, f_pine_b)
    vec3 from = crown < 0.0 ? vWorld : vWorld + 2.5 * small * sunDir;  // (its own shade is in the picture: from outside the crown, what others throw)
    // (the leaves of a crown stand nearer and further than its flat picture, on which another's shade fell in long streaks. The depth: a prior)
    if (crown >= 0.0) { vec2 at = vec2(across, upIt * 1.25); from += 3.2 * small * v * (0.6 * vnF(at * 2.3 + 3.0) + 0.4 * vnF(at * 7.1) - 0.5); }
    sc = sceneF(from);
  }
  if (dist < 40.0) {  // the car's own shadow on the grass
    float cs = pcfF(uShadowCar, vWorld, uLightVpCar, 0.002);
    if (cs >= 0.0) sc = min(sc < 0.0 ? 1.0 : sc, cs);
  }
  bool turf = blade || abs(vLayer - 3.0) < 0.5 || abs(vLayer - 9.0) < 0.5;
  // (what comes through leaves and round them into their shade: priors; at 0.45 for everything a wood had no dark in it)
  float sh = sc < 0.0 ? 1.0 : mix(isBark || turf ? 0.06 : uSunSlope > 0.0 ? mix(0.07, 0.22, smoothstep(0.15, 0.60, uSunSlope)) : 0.22, 1.0, sc);  // (a low beam has more leaves to come through)
  // rain: bark soaks and darkens as the ground does; leaves only hold a film and hang heavier, showing more of
  // the dark between them, a tuft of grass as much as the turf it stands in (priors)
  alb *= mix(1.0, isBark ? 0.62 : turf ? 0.95 : 0.84, uWet);
  float ndl = isBark || turf ? max(dot(n, sunDir), 0.0) : crown >= 0.0 ? 2.8 * crown : clamp(dot(n, sunDir) * 0.55 + 0.45, 0.0, 1.0);
  if (crown >= 0.0) ndl -= 0.8 * max(ndl - 0.8, 0.0);  // (never much more than the whole beam: a low sun bleached trunks and leaves)
  // (leaves face every way: they catch about 0.6 of a lamp's beam whichever side it is on)
  float lamp = floodLight(vWorld, n) + (isBark ? 1.0 : 0.6) * headLight(vWorld, isBark ? n : v);
  // (under cloud the sky is all the light there is, and weighs as the sun does)
  vec3 under = skyAmbF(n) * vAround.a + vAround.rgb;
  under = max(under + (vBelow + uBelowMean * (1.0 - vAround.a)) * 0.5 * (1.0 - n.z), 0.25 * under);
  vec3 c = alb * vAo * (mix(0.68, 0.92, uRain) * under + 0.92 * ndl * sh * uSunCol + lamp);
  if (!isBark && !turf) {
    // the wax on leaves and needles mirrors, white where they are green: facets turned every way send on F / 4 as a matt
    // surface would (E F / 4 pi), F at half the angle from sun to eye; of the sky, a twentieth. In glints, a clump at a time
    float half_ = sqrt(max(0.5 + 0.5 * dot(v, sunDir), 0.0)), Fr = min(0.04 + 0.96 * pow(1.0 - half_, 5.0), 0.12);  // (held: toward the sun leaves hide each other's edges. A prior)
    float glint = 0.4 + 1.2 * smoothstep(0.35, 0.8, vnF(vWorld.xy * 5.0 + vWorld.z * 7.0));
    glint *= smoothstep(0.0, 0.05, dot(alb, vec3(0.3, 0.6, 0.1))) * (crown < 0.0 ? 1.0 : min(2.0 * crown, 1.0));  // (none from the dark between the leaves)
    c += vAo * (0.92 * 0.25 * Fr * glint * sh * uSunCol + 0.05 * skyAmbF(vec3(0.0, 0.0, 1.0)) * vAround.a);
  }
  if (!isBark) {
    // (sunlight through a leaf needs the sun on it: unshaded, a low sun lit up the depths of a wood)
    float sss = pow(max(dot(-sunDir, v), 0.0), 2.5) * 0.32 * vAo * sh;
    c += alb * (uCover == 2 ? vec3(0.8, 0.85, 0.9) : vec3(1.15, 1.25, 0.55)) * uSunCol * sss;
  }
  vec3 dv = vWorld - uEye;
  float f = 1.0 - exp(-length(dv) * uFog);
  if (f > 0.0) {
    vec3 h = textureLod(uEnv, normalize(vec3(dv.xy, 0.0) + vec3(0.0, 0.0, 0.03 * length(dv.xy))), 4.0).rgb;
    c = mix(c, h, f);
  }
  frag = vec4(toDispF(c), alpha);
})";

const char* kFoliageDepthVs = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=2) in vec2 aUv;
layout(location=3) in float aLayer;
layout(location=5) in vec4 iPosScale;
layout(location=6) in vec4 iRotHPhase;
uniform mat4 uVp;
out vec2 vUv;
out float vLayer;
void main() {
  float sc = iPosScale.w, hs = iRotHPhase.z;
  float cy = iRotHPhase.x, sy = iRotHPhase.y;
  vec3 lp = vec3(aPos.x * sc, aPos.y * sc, aPos.z * sc * hs);
  vec3 wp = iPosScale.xyz + vec3(cy * lp.x - sy * lp.y, sy * lp.x + cy * lp.y, lp.z);
  vUv = aUv;
  vLayer = aLayer;
  gl_Position = uVp * vec4(wp, 1.0);
})";

const char* kFoliageDepthFs = R"(#version 330 core
in vec2 vUv;
in float vLayer;
uniform sampler2DArray uFoliageTex;
void main() {
  if (vLayer >= -0.5) {
    if (texture(uFoliageTex, vec3(vUv, vLayer)).a < 0.42) discard;
  }
})";

const char* kSceneDepthVs = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=4) in float aMat;
uniform mat4 uMvp; out float vMat;
// the ground casts from a little under itself, so that it does not shade itself (walls, tyres and belts,
// materials 6 to 8, from where they are)
uniform float uDrop;
void main() {
  vMat = aMat;
  bool wall = aMat > 5.5 && aMat < 8.5;
  gl_Position = uMvp * vec4(aPos - vec3(0.0, 0.0, wall ? 0.0 : uDrop), 1.0);
})";
const char* kSceneDepthFs = R"(#version 330 core
in float vMat;
const float bayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
void main() {
  if (vMat < -1.5 && int(-vMat - 2.0 + 0.5) == 8) {
    ivec2 q = ivec2(gl_FragCoord.xy) & 3;
    if ((bayer[q.y * 4 + q.x] + 0.5) / 16.0 > 0.154) discard;
  }
})";

// Debris (Debris.h): round points, sized in metres and drawn to scale.
// Colours are linear albedos, lit by the sun at a fixed share and the sky;
// the same tone mapping as the scene's.
// how far a point is outside the player's car (metres; below 0 inside it): the body to its waist, and over that the cabin
// where it has a roof. What the air carries is not drawn in there.
#define ES_CAR_BOX \
  "uniform mat4 uToCar; uniform vec3 uCarLo, uCarHi, uCabin;\n" \
  "float outOfCar(vec3 p) {\n" \
  "  vec3 q = (uToCar * vec4(p, 1.0)).xyz;\n" \
  "  float y = max(uCarLo.y - q.y, q.y - uCarHi.y);\n" \
  "  float body = max(max(max(uCarLo.x - q.x, q.x - uCarHi.x), y), max(uCarLo.z - q.z, q.z - uCabin.z));\n" \
  "  float cabin = max(max(max(uCabin.x - q.x, q.x - uCabin.y), y), max(uCabin.z - 0.01 - q.z, q.z - uCarHi.z));\n" \
  "  return min(body, cabin);\n" \
  "}\n"

// how much of the sky something small in the air sees past the car over it (uToCar and the box as above): the car's floor is a rectangle, and what it takes
// of the sky is its solid angle, exactly; within the body's height that fades out
// (the player's car, and of the others the one nearest, which the vertex shader finds for each puff or crumb: ES_CAR_NEAR)
#define ES_CAR_SKY \
  "uniform mat4 uToCars[8]; uniform vec3 uCarsLo[8], uCarsHi[8]; flat in int vNearCar;\n" \
  "float skyPast(vec3 q, vec3 lo, vec3 hi) {\n" \
  "  float z = max(lo.z - q.z, 0.04);\n" \
  "  vec2 a = lo.xy - q.xy, b = hi.xy - q.xy;\n" \
  "  vec4 x = vec4(b.x, a.x, b.x, a.x), y = vec4(b.y, b.y, a.y, a.y), t = atan(x * y / (z * sqrt(x * x + y * y + z * z)));\n" \
  "  return 1.0 - clamp((t.x - t.y - t.z + t.w) / 6.2831853, 0.0, 1.0) * (1.0 - smoothstep(lo.z, lo.z + 0.5, q.z));\n" \
  "}\n" \
  "float skyPastCar(vec3 p) {\n" \
  "  float s = skyPast((uToCar * vec4(p, 1.0)).xyz, uCarLo, uCarHi);\n" \
  "  if (vNearCar >= 0) s = min(s, skyPast((uToCars[vNearCar] * vec4(p, 1.0)).xyz, uCarsLo[vNearCar], uCarsHi[vNearCar]));\n" \
  "  return s;\n" \
  "}\n"
#define ES_CAR_NEAR \
  "uniform mat4 uToCars[8]; uniform vec3 uCarsLo[8], uCarsHi[8]; uniform int uOthers; flat out int vNearCar;\n" \
  "int nearCar(vec3 p) {\n" \
  "  int k = -1;\n" \
  "  float least = 3.0;\n" \
  "  for (int i = 0; i < uOthers; ++i) {\n" \
  "    vec3 q = (uToCars[i] * vec4(p, 1.0)).xyz;\n" \
  "    float d = length(max(max(uCarsLo[i] - q, q - uCarsHi[i]), vec3(0.0)));\n" \
  "    if (d < least) { least = d; k = i; }\n" \
  "  }\n" \
  "  return k;\n" \
  "}\n"

// Sparks (Sparks.h): each a streak as long as it flies while the shutter is open (1/60 s), never thinner than a pixel
// and a bit; added to the picture, its colour that of iron cooling from white-yellow to red. How bright: a prior.
// the veil round a lamp at night (Glare.h): a patch of the picture centred on it, laid over what is there. How much of the lamp is in sight
// is read from the picture's depth
const char* kGlareVs = R"(#version 330 core
layout(location=0) in vec4 aAt; layout(location=1) in vec3 aHow;  // place, lux at the eye; reach (degrees), 1 red, its lens's radius (m)
uniform mat4 uVp; uniform vec4 uP; uniform sampler2D uDepth; uniform vec3 uSize;  // the depth picture's size, 1 if there is one
flat out vec3 vTo; flat out float vLux, vReach, vRed, vLens; out vec2 vRay;
void main() {
  vec4 c = uVp * vec4(aAt.xyz, 1.0);
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  vTo = vec3(0.0); vRay = vec2(0.0); vLux = 0.0; vReach = aHow.x; vRed = aHow.y; vLens = max(degrees(aHow.z / max(c.w, 0.3)), 0.1);
  if (c.w < 0.3) return;
  vec2 at = c.xy / c.w, out_ = max(abs(at) - 0.98, 0.0);
  float seen = 1.0;
  if (uSize.z > 0.5) {
    seen = 0.0;
    vec2 px = (at * 0.5 + 0.5) * uSize.xy, r = max(vec2(0.05 / c.w) * uP.xy * 0.5 * uSize.xy, 0.7);
    for (int i = -1; i <= 1; ++i)
      for (int j = -1; j <= 1; ++j)
        seen += step(c.w - 0.4, texelFetch(uDepth, clamp(ivec2(px + r * vec2(i, j)), ivec2(0), ivec2(uSize.xy) - 1), 0).r) / 9.0;
  }
  vLux = aAt.w * seen * max(1.0 - 12.0 * max(out_.x, out_.y), 0.0);  // (gone soon after its lamp has left the picture)
  if (vLux <= 0.0) return;
  vec2 t = at / uP.xy;
  vTo = normalize(vec3(t, 1.0));
  vec2 q = vec2((gl_VertexID & 1) == 0 ? -1.0 : 1.0, gl_VertexID < 2 ? -1.0 : 1.0);
  vRay = t + q * tan(radians(aHow.x)) * (1.0 + dot(t, t)) * 1.1;
  gl_Position = vec4(vRay * uP.xy, 0.0, 1.0);
})";
const char* kGlareFs = R"(#version 330 core
flat in vec3 vTo; flat in float vLux, vReach, vRed, vLens; in vec2 vRay; out vec4 frag;
uniform float uExposure;
float veil(float t) { return 10.0 / (t * t * t) + 5.265 / (t * t); }  // (glareVeil)
void main() {
  float deg = degrees(length(cross(normalize(vec3(vRay, 1.0)), vTo)));
  if (deg > vReach) discard;
  float edge = 1.0 - deg * deg / (vReach * vReach);
  float l = vLux * veil(max(deg, vLens)) * edge * edge;  // cd/m2 (over the lens itself no more than at its rim)
  vec3 c = l * 3.14159 * (0.85 / 1.01e5) * mix(vec3(1.0, 0.97, 0.90), vec3(1.0, 0.045, 0.02) * 3.0, vRed) * 0.9 * uExposure * ES_WB;
  c = ES_CONTRAST(c);
  c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(c, vec3(1.0 / 2.2)), 0.0);
})";
// the line ahead (Guide.h): a help, not a thing in the world, so as bright on the screen by night as by day
const char* kGuideVs = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aCol;
uniform mat4 uVp; out vec4 vC;
void main() { vC = aCol; gl_Position = uVp * vec4(aPos, 1.0); }
)";
const char* kGuideFs = R"(#version 330 core
in vec4 vC; out vec4 frag;
void main() { frag = vC; }  // (the picture is kept as exposed already)
)";
const char* kSparkVs = R"(#version 330 core
layout(location=0) in vec3 aAt; layout(location=1) in vec3 aVel; layout(location=2) in float aHeat;
uniform mat4 uVp; uniform vec2 uSize;
flat out float vHeat; out vec2 vAcross;
void main() {
  vec4 a = uVp * vec4(aAt, 1.0), b = uVp * vec4(aAt - aVel / 60.0, 1.0);
  vHeat = aHeat;
  bool head = gl_VertexID < 2;
  float side = (gl_VertexID & 1) == 0 ? -1.0 : 1.0;
  vAcross = vec2(side, head ? 1.0 : 0.0);
  if (a.w < 0.2 || b.w < 0.2) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
  vec2 d = (a.xy / a.w - b.xy / b.w) * uSize;
  float l = length(d);
  d = l > 0.01 ? d / l : vec2(1.0, 0.0);
  vec4 c = head ? a : b;
  float half_ = max(1.1, 0.0025 * uSize.y / c.w);
  c.xy += (vec2(-d.y, d.x) * side + d * (head ? 0.7 : -0.7)) * half_ * 2.0 / uSize * c.w;
  gl_Position = c;
})";
const char* kSparkFs = R"(#version 330 core
flat in float vHeat; in vec2 vAcross; out vec4 frag;
void main() {
  float a = (1.0 - abs(vAcross.x) * abs(vAcross.x)) * (0.25 + 0.75 * vAcross.y) * smoothstep(0.0, 0.35, vHeat);
  frag = vec4(mix(vec3(1.0, 0.24, 0.03), vec3(1.0, 0.80, 0.42), smoothstep(0.25, 0.9, vHeat)) * a, 0.0);
})";

// Crumbs of a broken window (GlassCrumbs.h): 7 mm lumps, never drawn under a pixel but fainter instead, green-white, each
// catching the sun from its own few directions.
const char* kCrumbVs = R"(#version 330 core
layout(location=0) in vec4 aAt;  // and its seed
uniform mat4 uVp; uniform vec2 uSize; uniform vec3 uEye;
flat out float vSeed, vShare; out vec2 vQ; flat out vec3 vTo;
void main() {
  vec4 c = uVp * vec4(aAt.xyz, 1.0);
  vQ = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
  float half_ = 0.0035 * (0.7 + 0.6 * fract(aAt.w * 17.0)) * uSize.y / max(c.w, 0.05), drawn = max(half_, 0.7);
  vShare = min(3.0 * half_ * half_ / (drawn * drawn), 1.0);  // (one is drawn for three)
  vSeed = aAt.w; vTo = normalize(uEye - aAt.xyz);
  c.xy += vQ * drawn * 2.0 / uSize * c.w;
  gl_Position = c;
})";
const char* kCrumbFs = R"(#version 330 core
flat in float vSeed, vShare; in vec2 vQ; flat in vec3 vTo; out vec4 frag;
uniform vec3 uSunCol, sunDir; uniform float uExposure, uSkyLevel;
void main() {
  float ang = vSeed * 40.0;
  vec2 q = abs(mat2(cos(ang), sin(ang), -sin(ang), cos(ang)) * vQ);
  if (max(q.x, q.y) > 0.78) discard;
  // one of its faces, by chance, throws the sun at the eye
  vec3 f = normalize(vec3(sin(vSeed * 91.0), cos(vSeed * 57.0), 0.5 + fract(vSeed * 13.0)));
  float glint = pow(max(dot(reflect(-sunDir, f), vTo), 0.0), 40.0);
  vec3 col = vec3(0.62, 0.70, 0.66) * (0.30 * uSunCol + 0.55 * uSkyLevel + uFloodOn * 650.0 * (0.85 / 1.01e5)) + 14.0 * glint * uSunCol;
  col *= 0.9 * uExposure;
  col = ES_CONTRAST(col);
  col = clamp((col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(col, vec3(1.0 / 2.2)), min(vShare * (0.8 + 6.0 * glint), 1.0));
})";

const char* kDebrisVs = R"(#version 330 core
)" ES_CLOUD_SHADE ES_CAR_NEAR R"(out float vSunHere;
layout(location=0) in vec3 aPos; layout(location=1) in float aSize; layout(location=2) in float aKind;
layout(location=3) in float aAlpha; layout(location=4) in float aSeed; layout(location=5) in float aTurn; layout(location=6) in vec3 aVel;
uniform mat4 uVp; uniform float uScale, uShut; uniform vec3 uEye; uniform vec2 uSize;
flat out float vKind, vAlpha, vSeed, vTurn, vPx, vLong; out vec3 vWorld; out vec2 vAt; flat out vec2 vWay;
void main() {
  // a square facing the eye; what is solid is drawn out along the way it flies while the shutter is open (uShut, s)
  gl_Position = uVp * vec4(aPos, 1.0);
  float px = uScale * aSize / max(gl_Position.w, 0.1), half_ = 0.5 * clamp(px, 1.0, 900.0);
  vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
  bool puff = aKind > 2.5 && aKind < 4.5 || aKind > 7.5;
  vec4 was = uVp * vec4(aPos - aVel * uShut, 1.0);
  vec2 way = puff || was.w < 0.1 || gl_Position.w < 0.1 ? vec2(0.0) : (gl_Position.xy / gl_Position.w - was.xy / was.w) * 0.5 * uSize;
  float far = min(length(way), 160.0);
  vWay = far > 0.01 ? normalize(way) : vec2(1.0, 0.0);
  vLong = 0.5 * far / half_;  // half the streak, in half sizes
  vAt = corner * vec2(1.0 + vLong, 1.0);
  vec2 mid = far > 0.01 ? -0.5 * vWay * far : vec2(0.0);
  gl_Position.xy += (mid + (vWay * vAt.x + vec2(-vWay.y, vWay.x) * vAt.y) * half_) * 2.0 / uSize * gl_Position.w;
  vSunHere = cloudShade(aPos.xy);
  vNearCar = nearCar(aPos);
  vKind = aKind; vWorld = aPos; vSeed = aSeed; vTurn = aTurn; vPx = max(px, 1.0);
  // under a pixel across: fade with coverage; dust/spray fade gently near the lens
  vAlpha = aAlpha * clamp(px, 0.0, 1.0);
  if (aKind > 2.5 && aKind < 4.5 || aKind > 8.5) vAlpha *= smoothstep(1.0, 3.2, length(aPos - uEye));
  vAlpha /= 1.0 + 0.8 * vLong;  // (it is before each place on its way for a part of the time only)
})";
// (after the plants' own functions, as kPeopleMain: a clipping is lit as the turf it was cut from)
const char* kDebrisMain = ES_CAR_BOX ES_CAR_SKY R"(
flat in float vKind, vAlpha, vSeed, vTurn, vPx, vLong; in vec2 vAt; flat in vec2 vWay;
uniform mat4 uLightVpCars; uniform float uFarCars;
float sunOne(vec3 p) {
  float s = 1.0;
  vec4 l = uLightVpNear * vec4(p, 1.0);
  vec3 q = l.xyz / l.w * 0.5 + 0.5;
  if (q.x > 0.01 && q.x < 0.99 && q.y > 0.01 && q.y < 0.99 && q.z < 1.0) s = texture(uShadowNear, vec3(q.xy, q.z - uSceneBias.x));
  l = uLightVpCar * vec4(p, 1.0);
  q = l.xyz / l.w * 0.5 + 0.5;
  if (q.x > 0.01 && q.x < 0.99 && q.y > 0.01 && q.y < 0.99 && q.z < 1.0) s = min(s, texture(uShadowCar, vec4(q.xy, 0.0, q.z - 0.002)));
  if (uFarCars > 0.0) {
    q = (uLightVpCars * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    if (q.x > 0.01 && q.x < 0.99 && q.y > 0.01 && q.y < 0.99 && q.z < 1.0) s = min(s, texture(uShadowCar, vec4(q.xy, 1.0, q.z - 0.10 * uFarCars)));
  }
  return s;
}
void main() {
  vec2 l = vec2(sign(vAt.x) * max(abs(vAt.x) - vLong, 0.0), vAt.y), d = vWay * l.x + vec2(-vWay.y, vWay.x) * l.y;
  d.y = -d.y;  // (down)
  float ca = cos(vTurn), sa = sin(vTurn);
  vec2 rd = vec2(ca * d.x - sa * d.y, sa * d.x + ca * d.y), at = rd * 2.4 + vec2(vSeed * 17.3, vSeed * 31.7);
  int k = int(vKind + 0.5);
  float a = vAlpha, sun, around = 1.0;
  vec3 alb, v = normalize(uEye - vWorld), r = normalize(cross(vec3(0.0, 0.0, 1.0), v) + vec3(1e-4, 0.0, 0.0)), u = cross(v, r);
  vec3 n = normalize(v * sqrt(max(1.0 - dot(d, d), 0.05)) + r * d.x - u * d.y);  // (as a ball's)
  if (k == 3 || k == 4) {
    // billowy dust or spray mist
    float n1 = 0.6 * vnF(at) + 0.4 * vnF(at * 2.1 + 13.1);
    float e = length(d) + 0.34 * (n1 - 0.5);
    if (e >= 1.0) discard;
    a *= pow(1.0 - max(e, 0.0), 1.65) * (0.60 + 0.65 * n1);
    alb = k == 3 ? mix(vec3(0.40, 0.335, 0.25), vec3(0.52, 0.45, 0.35), n1) : vec3(0.80, 0.82, 0.85);
    sun = 0.62;
    n = vec3(0.0, 0.0, 1.0);
  } else if (k == 9) {
    // powder snow: a cloud with an edge that breaks up, grains in it, white in the sun and blue where it is thick and turned away
    vec2 s = rd + vec2(vSeed * 41.0, vSeed * 67.0);
    float n1 = vnF(s * 1.6), n2 = vnF(s * 4.3 + 3.1), n3 = vnF(s * 13.0 + 9.7), e = length(d) + 0.5 * (n1 - 0.5) + 0.28 * (n2 - 0.5);
    a *= (1.0 - smoothstep(0.15, 0.95, e)) * (0.55 + 0.5 * n2) * (0.7 + 0.6 * n3);
    if (a < 0.006) discard;
    alb = vec3(0.86, 0.88, 0.91);
    float through = pow(max(dot(-v, sunDir), 0.0), 4.0);  // (toward the sun it glows)
    sun = 0.55 + 0.30 * clamp(-d.y + 0.8 * (n1 - 0.5), -1.0, 1.0) + 0.7 * through;
    n = vec3(0.0, 0.0, 1.0);
  } else if (k == 8) {
    // water in the air: threads and drops, finer toward its edge, brown with the ford's silt and white where it is thin
    vec2 s = d + vec2(vSeed * 37.0, vSeed * 71.0);
    float n1 = vnF(s * vec2(4.0, 2.2)), n2 = vnF(s * vec2(9.0, 5.0) + 7.3), e = length(d) + 0.45 * (n1 - 0.5);  // (threads hang)
    a *= smoothstep(0.25, 0.75, 0.5 * n1 + 0.5 * n2 + 0.25 * (0.6 - e)) * (1.0 - smoothstep(0.35, 1.0, e));
    if (a < 0.01) discard;
    alb = mix(vec3(0.17, 0.145, 0.105), vec3(0.50, 0.48, 0.44), n2 * n2);
    sun = 0.7;
    n = vec3(0.0, 0.0, 1.0);
  } else if (k == 0) {
    // a cut blade, seen now flat and now on edge as it tumbles; thinner than a pixel, it fades instead
    float face = cos(vTurn * 1.7 + vSeed * 40.0);
    float w = 0.17 * (0.25 + 0.75 * abs(face)) * (1.0 - rd.x * rd.x), seen = max(w, 0.9 / vPx);
    float y = abs(rd.y - (vSeed - 0.5) * 0.7 * (rd.x * rd.x - 0.3));
    a *= clamp((seen - y) * vPx * 0.5 + 0.5, 0.0, 1.0) * w / max(seen, 1e-4);
    if (a < 0.02) discard;
    // (as the turf: green, some straw; the underside paler)
    alb = mix(vec3(0.075, 0.125, 0.026), vec3(0.150, 0.130, 0.060), step(0.82, fract(vSeed * 7.31))) * (face > 0.0 ? 1.0 : 1.25);
    sun = 0.35 + 0.5 * abs(dot(normalize(v * face + r * (1.0 - abs(face))), sunDir));
  } else {
    // a clod, a stone, or a clump of turf: roots and soil with its grass still on
    float n1 = vnF(at * 1.6);
    float e = dot(d, d) + 0.9 * (n1 - 0.5);
    if (e > 0.62) discard;
    alb = k == 2 ? vec3(0.400, 0.335, 0.250) : vec3(0.200, 0.145, 0.098);  // (a stone as pale as the road or trap it came off, dry soil)
    if (k == 6) alb = vec3(0.86, 0.88, 0.91);  // (snow)
    if (k == 7) alb = vec3(0.105, 0.074, 0.048);  // (the bog's own mud)
    if (k == 5 && rd.y + 0.5 * (vnF(vec2(rd.x * 9.0, vSeed * 50.0)) - 0.5) > 0.05) alb = vec3(0.075, 0.125, 0.026) * (0.6 + 0.8 * vnF(vec2(rd.x * 14.0, vSeed * 90.0)));
    alb *= 0.65 + 0.7 * vSeed * n1 + 0.2 * n1;
    sun = k == 2 ? clamp(dot(n, sunDir) * 0.4 + 0.6, 0.0, 1.0)  // (its shaded side lit off the pale stone it lies on or flies over)
                 : clamp(dot(n, sunDir) * 0.6 + 0.4, 0.0, 1.0);  // (crumbly: its lit side shows past its edge)
    around = 0.9;
  }
  alb *= k == 4 || k == 6 || k >= 8 ? 1.0 : mix(1.0, 0.55, uWet);
  float lamp = floodLight(vWorld, vec3(0.0, 0.0, 1.0)) + 0.6 * headLight(vWorld, v);
  vec3 c = alb * (around * mix(0.68, 0.92, uRain) * skyPastCar(vWorld) * skyAmbF(n) + 0.92 * sun * sunOne(vWorld) * uSunCol + lamp);
  frag = vec4(toDispF(c), a);
})";

// The dust plumes (DustPlume.h): a soft square facing the eye for each puff, its lumps from the
// baked noise, lit by the sun where the scenery's shadow lets it, and fading into the ground
// rather than cut by it.
const char* kDustVs = R"(#version 330 core
)" ES_CLOUD_SHADE ES_CAR_NEAR R"(out float vSunHere;
layout(location=0) in vec4 aAt;    // the middle, half its size
layout(location=1) in vec4 aLook;  // opacity, seed (2 more: tyre smoke, 4: steam, 6: oil smoke), the ground's height, age
uniform mat4 uVp, uLightVpNear; uniform vec3 uEye, uRight, uUp;
out vec2 vQ; out vec3 vAt; flat out vec4 vLook; out vec3 vL; flat out float vHalf; flat out vec3 vDeep;
void main() {
  vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
  vec3 p = aAt.xyz + (uRight * q.x + uUp * q.y) * aAt.w;
  vSunHere = cloudShade(aAt.xy);
  vQ = q; vAt = p; vLook = aLook; vHalf = aAt.w;
  vNearCar = nearCar(aAt.xyz);
  // thin round the lens, so a plume is driven into and not flashed past; a car's own does not fill the chase view
  vLook.x *= vLook.y > 3.5 ? smoothstep(0.8, 1.8, length(aAt.xyz - uEye)) : smoothstep(1.2, 6.0, length(aAt.xyz - uEye));
  vec4 l = uLightVpNear * vec4(p, 1.0);
  vL = l.xyz / l.w * 0.5 + 0.5;
  vDeep = 0.5 * (uLightVpNear * vec4(normalize(aAt.xyz - uEye) * aAt.w, 0.0)).xyz;
  gl_Position = uVp * vec4(p, 1.0);
})";
const char* kDustFs = "#version 330 core\n" ES_CAR_BOX ES_CAR_SKY R"(uniform sampler2DArrayShadow uShadowCar; uniform mat4 uLightVpCar, uLightVpCars; uniform float uFarCars;
in vec2 vQ; in vec3 vAt; flat in vec4 vLook; in vec3 vL; flat in float vHalf; flat in vec3 vDeep; out vec4 frag;
uniform sampler2D uNoise; uniform sampler2DShadow uShadowNear;
uniform vec3 uEye, uSunCol, sunDir; uniform float uExposure, uSkyLevel; uniform int uCover; uniform vec3 uDust;
in float vSunHere;  // the clouds' shade
#define uSunCol (uSunCol * vSunHere)
void main() {
  float r2 = dot(vQ, vQ);
  if (r2 >= 1.0) discard;
  bool oil = vLook.y > 5.5, steam = vLook.y > 3.5 && !oil, smoke = vLook.y > 1.5 && !steam && !oil;
  float seed = vLook.y - (oil ? 6.0 : steam ? 4.0 : smoke ? 2.0 : 0.0), ang = seed * 6.2831853 + (seed - 0.5) * 0.5 * vLook.w, c = cos(ang), s = sin(ang);  // (each turns slowly)
  vec2 q = mat2(c, s, -s, c) * vQ;
  float n = texture(uNoise, (q * 1.7 + vec2(seed * 37.0, seed * 91.0)) / 64.0).r;
  n = clamp(0.5 + 2.2 * (n - 0.5), 0.0, 1.0);
  float a = vLook.x * smoothstep(1.0, 0.15, sqrt(r2) + 0.55 * (n - 0.5)) * (0.55 + 0.75 * n);
  a *= smoothstep(-0.05, 0.5, vAt.z - vLook.z);
  if (!steam && !oil) a *= smoothstep(0.0, 0.3, outOfCar(vAt));  // (steam comes out of the car)
  if (a < 0.003) discard;
  float lit = 1.0, past = 1.0;
  if (vL.x > 0.01 && vL.x < 0.99 && vL.y > 0.01 && vL.y < 0.99 && vL.z < 1.0) {
    // (a cloud has depth: the sun is let in at four places through it, and at one sheet the trees' shadows cut a plume into bright
    // balls; and the lit dust lights what is beside it in the shade, a fifth: a prior)
    lit = 0.0;
    for (int i = 0; i < 4; ++i) { vec3 at = vL + vDeep * (float(i) * 0.6 - 0.9 + 0.5 * (n - 0.5)); lit += 0.25 * texture(uShadowNear, vec3(at.xy, at.z - 0.001)); }
  }
  // (the other cars' map, by day: its texels are 5 cm)
  if (!steam && !oil && uFarCars > 0.0) {
    vec3 fL = (uLightVpCars * vec4(vAt, 1.0)).xyz * 0.5 + 0.5, fDeep = 0.5 * (uLightVpCars * vec4(normalize(vAt - uEye) * vHalf, 0.0)).xyz;
    if (all(greaterThan(fL, vec3(0.01))) && all(lessThan(fL, vec3(0.99)))) {
      past = 0.0;
      for (int i = 0; i < 4; ++i) { vec3 at = fL + fDeep * (float(i) * 0.6 - 0.9 + 0.5 * (n - 0.5)); past += 0.25 * texture(uShadowCar, vec4(at.xy, 1.0, at.z - 0.10 * uFarCars)); }
    }
  }
  // (and past the player's own car, whose shadow is a map of its own: what its wheels throw up shone under it)
  vec3 cL = (uLightVpCar * vec4(vAt, 1.0)).xyz * 0.5 + 0.5, cDeep = 0.5 * (uLightVpCar * vec4(normalize(vAt - uEye) * vHalf, 0.0)).xyz;
  if (!steam && !oil && all(greaterThan(cL, vec3(0.01))) && all(lessThan(cL, vec3(0.99)))) {
    float own = 0.0;
    for (int i = 0; i < 4; ++i) { vec3 at = cL + cDeep * (float(i) * 0.6 - 0.9 + 0.5 * (n - 0.5)); own += 0.25 * texture(uShadowCar, vec4(at.xy, 0.0, at.z - 0.002)); }
    past = min(past, own);
  }
  // (under it there is little lit dust to light the rest: a twentieth, a prior)
  lit = min(mix(0.2, 1.0, lit), mix(0.05, 1.0, past));
  float sky = steam || oil ? 1.0 : skyPastCar(vAt);
  // brighter toward the sun (dust throws light forward) and on the side of the cloud that faces it
  vec3 v = normalize(vAt - uEye);
  float ahead = pow(max(dot(v, sunDir), 0.0), 5.0);
  float side = 0.72 + 0.28 * clamp(vQ.y * 0.8 + 1.2 * (n - 0.5), -1.0, 1.0);
  vec3 alb = oil ? mix(vec3(0.07, 0.072, 0.078), vec3(0.17, 0.173, 0.18), n) : steam ? vec3(0.93) : smoke ? mix(vec3(0.66, 0.67, 0.69), vec3(0.88, 0.89, 0.90), n) : uCover == 2 ? mix(vec3(0.78, 0.80, 0.83), vec3(0.90, 0.91, 0.93), n) : mix(uDust, uDust + 0.12, n);
  vec3 col = alb * (0.62 * uSunCol * lit * side * (1.0 + 1.3 * ahead) + 0.42 * uSkyLevel * sky * (0.8 + 0.2 * vQ.y) + uFloodOn * 650.0 * (0.85 / 1.01e5));
  col *= 0.9 * uExposure * ES_WB;
  col = ES_CONTRAST(col);
  col = clamp((col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(col, vec3(1.0 / 2.2)), min(a, 0.95));
})";

// Rain: streaks of 2 mm drops falling at 6.5 m/s (their terminal speed, Gunn &
// Kinzer 1949), each drawn as the path it moves relative to the eye in 1/60 s.
// The drops sit in a 36 m box that wraps round the eye, made from the vertex
// id alone. How many show is a prior (a steady moderate rain, set by eye).
const char* kRainVs = "#version 330 core\n" ES_CAR_BOX R"(uniform mat4 uVp; uniform vec3 uEye, uCamVel; uniform float uClock;
out float vA;
vec3 hash3(uint n) {
  n = (n << 13u) ^ n; n = n * (n * n * 15731u + 789221u) + 1376312589u;
  uvec3 k = n * uvec3(n, n * 16807u, n * 48271u);
  return vec3((k >> 8u) & uvec3(0x7fffffu)) / float(0x7fffff);
}
void main() {
  const float B = 36.0;
  int id = gl_VertexID >> 1;
  vec3 h = hash3(uint(id));
  vec3 fall = vec3(0.6, 0.3, -6.5);  // a light wind
  vec3 p = h * B + fall * uClock;
  p = uEye + mod(p - uEye, B) - 0.5 * B;
  vec3 rel = fall - uCamVel;
  float l = length(rel) / 60.0;
  vec3 trail = rel / max(length(rel), 1e-3) * min(l, 2.0);
  bool dry = min(outOfCar(p), min(outOfCar(p - 0.5 * trail), outOfCar(p - trail))) < 0.0;  // (under the car's roof)
  if ((gl_VertexID & 1) == 1) p -= trail;
  float d = length(p - uEye);
  vA = smoothstep(0.6, 2.0, d) * (1.0 - smoothstep(0.3 * B, 0.5 * B, d)) * 0.35 / max(1.0, l / 0.3);
  if (dry) vA = 0.0;
  gl_Position = uVp * vec4(p, 1.0);
})";
const char* kRainFs = R"(#version 330 core
in float vA; out vec4 frag;
uniform float uExposure, uSkyLevel;
void main() {
  // each drop shows the sky and lamps it refracts: about the sky's light
  vec3 c = vec3(0.75, 0.78, 0.82) * (0.22 * uSkyLevel + uFloodOn * 900.0 * (0.85 / 1.01e5));
  c *= 0.9 * uExposure * ES_WB;
  c = ES_CONTRAST(c);
  c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(c, vec3(1.0 / 2.2)), vA);
})";

// Falling snow: flakes in a 16 m box (30 by a car's lamps) that wraps round the eye as the rain's does. Aggregates fall at 0.4 to 1.2 m/s whatever their
// size (measured: acp.copernicus.org/articles/25/16729/2025) and swing as they go; each is drawn as the path it moves relative to
// the eye in 1/60 s, thinned as it is drawn out. Sizes and how many show: priors (what is not drawn is in the haze, snowSight).
const char* kSnowVs = "#version 330 core\n" ES_CAR_BOX R"(uniform mat4 uVp; uniform vec3 uEye, uCamVel, uAhead; uniform float uBox; uniform float uClock, uPixel;
out float vA; out vec2 vQ; out vec3 vAt;
vec3 hash3(uint n) {
  n = (n << 13u) ^ n; n = n * (n * n * 15731u + 789221u) + 1376312589u;
  uvec3 k = n * uvec3(n, n * 16807u, n * 48271u);
  return vec3((k >> 8u) & uvec3(0x7fffffu)) / float(0x7fffff);
}
void main() {
  float B = uBox;
  int id = gl_VertexID / 6, c = gl_VertexID % 6;
  vec3 h = hash3(uint(id)), g = hash3(uint(id) + 77777u);
  vec3 fall = vec3(0.9, 0.5, -0.4 - 0.8 * g.x);
  float t = uClock * (0.8 + g.y) * 2.0 + 6.28 * g.z;
  vec3 p = h * B + fall * uClock + 0.10 * vec3(sin(t), cos(1.3 * t), 0.0);
  vec3 mid = uEye + 0.38 * B * uAhead;  // (the box lies ahead of the eye, where the lamps shine)
  p = mid + mod(p - mid, B) - 0.5 * B;
  vec3 rel = fall - uCamVel;
  float s = length(rel), l = min(s / 60.0, 1.2);
  vec3 trail = rel / max(s, 1e-3) * l;
  bool dry = min(outOfCar(p), min(outOfCar(p - 0.5 * trail), outOfCar(p - trail))) < 0.0;  // (under the car's roof)
  float d = length(p - 0.5 * trail - uEye);
  float r = 0.0018 + 0.0042 * g.y * g.y, wide = max(r, 0.75 * uPixel * d);  // (no thinner than a pixel, and fainter for it)
  vec2 q = vec2(c == 1 || c == 2 || c == 4 ? 1.0 : -1.0, c >= 2 && c != 3 ? 1.0 : -1.0);
  vec3 v = normalize(p - 0.5 * trail - uEye), along = l > 1e-4 ? trail / l : vec3(0.0, 0.0, -1.0);
  vec3 side = cross(along, v);
  side = length(side) > 0.02 ? normalize(side) : normalize(cross(vec3(0.0, 0.0, 1.0), v));
  vec3 up = normalize(cross(v, side));
  p += -0.5 * trail + side * (q.x * wide) + 0.5 * trail * q.y + up * (wide * q.y * sign(dot(up, along) + 1e-4));
  float apparent = length(cross(trail, v));
  vA = smoothstep(0.4, 1.2, d) * (1.0 - smoothstep(0.38 * B, 0.5 * B, length(p - mid))) * min(1.0, (r * r) / (wide * wide)) * min(1.0, 5.0 * wide / (apparent + wide));
  if (dry) vA = 0.0;
  vQ = q; vAt = p;
  gl_Position = vA > 0.0 ? uVp * vec4(p, 1.0) : vec4(0.0, 0.0, 2.0, 1.0);
})";
const char* kSnowFs = R"(#version 330 core
in float vA; in vec2 vQ; in vec3 vAt; out vec4 frag;
uniform vec3 uEye, uAround; uniform float uExposure;
void main() {
  // lit by the whole sky, the lamps over a circuit, and the car's own, which it throws back
  float lamp = headLight(vAt, -normalize(vAt - uHeadPos[0]));
  vec3 c = 0.85 * (uAround + uFloodOn * 900.0 * (0.85 / 1.01e5) + min(lamp, 0.35));
  c *= 0.9 * uExposure * ES_WB;
  float glare = clamp(max(c.r, c.g) - 0.6, 0.0, 6.0);  // (what is brighter than the exposure takes in spreads: a prior)
  c = ES_CONTRAST(c);
  c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(c, vec3(1.0 / 2.2)), min(vA * (1.0 + glare), 1.0) * (1.0 - smoothstep(0.3, 1.0, length(vQ))));
})";

// The headlamps' light back off falling snow: what each line of sight gathers of it from the lamps on, along 60 m or as far as what is seen there,
// scattered alike every way (a prior; flakes throw a little less back). Added up at the corners of a coarse net, a step at a time, and
// each point of the picture takes it as far as its own depth: the car is seen before the light ahead of it. (With no depth picture
// the net hangs 7 m from the eye among the rest, and ends at the ground.)
const char* kVeilVs = R"(#version 330 core
uniform mat4 uVp; uniform vec3 uEye, uAhead, uRight, uUp, uSize; uniform float uBack, uFloor;
out vec4 vC0, vC1, vC2, vC3, vC4; out float vFrom; out vec2 vQ;
void main() {
  int cell = gl_VertexID / 6, c = gl_VertexID % 6;
  vec2 q = vec2(float(cell % 64 + (c == 1 || c == 2 || c == 4 ? 1 : 0)) / 64.0, float(cell / 64 + (c >= 2 && c != 3 ? 1 : 0)) / 36.0) * 2.0 - 1.0;
  vec3 d = normalize(uAhead + q.x * uRight + q.y * uUp);
  float far = uSize.z < 0.5 && d.z < -0.001 ? min(60.0, (uFloor - uEye.z) / d.z) : 60.0, sum = 0.0;
  // (nothing is lit behind the lamps: from there on, if they are ahead)
  float on = dot(d, uHeadF), from = on > 0.05 ? max(dot(uHeadPos[0] - uEye, uHeadF) / on, 0.0) : 0.0, a = 0.5, to[20];
  for (int i = 0; i < 20; ++i) {  // (steps that grow)
    float b = a * 1.27, s = from + 0.5 * (a + b) - 0.5;
    vec3 p = uEye + d * s;
    sum += clamp(far - from - (a - 0.5), 0.0, b - a) * headLight(p, -normalize(p - uHeadPos[0])) * exp(-2.0 * uBack * s);
    to[i] = 0.25 * uBack * sum;
    a = b;
  }
  vC0 = vec4(to[0], to[1], to[2], to[3]); vC1 = vec4(to[4], to[5], to[6], to[7]); vC2 = vec4(to[8], to[9], to[10], to[11]);
  vC3 = vec4(to[12], to[13], to[14], to[15]); vC4 = vec4(to[16], to[17], to[18], to[19]);
  vFrom = from; vQ = q;
  gl_Position = uSize.z > 0.5 ? vec4(q, 0.0, 1.0) : uVp * vec4(uEye + d * 7.0, 1.0);
})";
const char* kVeilFs = R"(#version 330 core
in vec4 vC0, vC1, vC2, vC3, vC4; in float vFrom; in vec2 vQ; out vec4 frag;
uniform float uExposure; uniform sampler2D uDepth; uniform vec3 uAhead, uRight, uUp, uSize;
float gathered(float dist) {
  float at = min(log(max(dist - vFrom, 0.0) / 0.5 + 1.0) / log(1.27), 20.0);
  float to[21] = float[21](0.0, vC0.x, vC0.y, vC0.z, vC0.w, vC1.x, vC1.y, vC1.z, vC1.w, vC2.x, vC2.y, vC2.z, vC2.w, vC3.x, vC3.y, vC3.z, vC3.w, vC4.x, vC4.y, vC4.z, vC4.w);
  int k = min(int(at), 19);
  return mix(to[k], to[k + 1], at - float(k));
}
void main() {
  float l = vC4.w;
  if (uSize.z > 0.5) {
    float along = length(uAhead + vQ.x * uRight + vQ.y * uUp);
    vec2 at = (vQ * 0.5 + 0.5) * uSize.xy - 0.5, w = fract(at);
    ivec2 px = ivec2(floor(at)), last = ivec2(uSize.xy) - 1;
    vec4 g;
    for (int i = 0; i < 4; ++i) g[i] = gathered(along * texelFetch(uDepth, clamp(px + ivec2(i & 1, i >> 1), ivec2(0), last), 0).r);
    l = mix(mix(g.x, g.y, w.x), mix(g.z, g.w, w.x), w.y);
  }
  vec3 c = vec3(l) * 0.9 * uExposure * ES_WB;
  c = ES_CONTRAST(c);
  c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
})";

// Contact shadows (ContactShadow.h): quads on the ground that darken what is
// under them by multiplying (blend DST_COLOR, ZERO). aOcc is the fraction of
// the light taken away at that corner; the soft edge fades it out to the
// quad's rim. The scene is already in display gamma, so the linear factor is
// taken to the display's power.
const char* kShadowVs = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUv; layout(location=2) in float aOcc;
layout(location=3) in vec4 aEdge;
uniform mat4 uVp; out vec2 vUv; out float vOcc; out vec4 vEdge; out vec3 vAt;
void main() { vUv = aUv; vOcc = aOcc; vEdge = aEdge; vAt = aPos; gl_Position = uVp * vec4(aPos, 1.0); })";
const char* kShadowFs = R"(#version 330 core
in vec2 vUv; in float vOcc; in vec4 vEdge; in vec3 vAt; out vec4 frag;
uniform sampler2DArrayShadow uShadowCar; uniform sampler2DShadow uShadowNear;
uniform mat4 uLightVpCar, uLightVpNear, uLightVpCars;
uniform float uFarCars;  // (as the ground's own: the map of the other cars, its depth's share of a metre; 0: none)
uniform vec2 uSkySun;  // what the sky and the sun give level ground
uniform float uTall;   // how high what hides the sky stands (m)
bool on(vec3 p) { return all(greaterThan(p, vec3(0.01))) && all(lessThan(p, vec3(0.99))); }
// the sun's share here: past the car itself, and what stands near
float litHere() {
  if (uSkySun.y <= 0.0) return 1.0;
  float lit = 1.0;
  vec3 p = (uLightVpCar * vec4(vAt, 1.0)).xyz * 0.5 + 0.5;
  if (on(p) && p.z > 0.2) lit = texture(uShadowCar, vec4(p.xy, 0.0, p.z - 0.001));
  else if (uFarCars > 0.0) {
    p = (uLightVpCars * vec4(vAt, 1.0)).xyz * 0.5 + 0.5;
    if (on(p)) lit = texture(uShadowCar, vec4(p.xy, 1.0, p.z - 0.10 * uFarCars));
  }
  p = (uLightVpNear * vec4(vAt, 1.0)).xyz * 0.5 + 0.5;
  if (on(p)) lit = min(lit, texture(uShadowNear, vec3(p.xy, p.z - 0.0008)));
  return lit;
}
// clear for vEdge.xy in from each edge, then fading in over vEdge.zw
float ramp(float t, float a, float w) { return smoothstep(a, a + w, t) * smoothstep(a, a + w, 1.0 - t); }
void main() {
  if (vEdge.z < 0.0) {
    // the share of the sky a body or a tyre hides (ContactShadow.h skyHidden, contactShade). vEdge: its half length and width, minus its height off the ground, the quad's margin
    vec2 p = (vUv - 0.5) * 2.0 * (vEdge.xy + vEdge.w), a = vEdge.xy - p, b = vEdge.xy + p;
    vec2 ta = mix(vec2(uTall), vec2(-vEdge.z), step(vec2(0.0), a)), tb = mix(vec2(uTall), vec2(-vEdge.z), step(vec2(0.0), b));
    vec2 hid = max(0.5 * (a / sqrt(a * a + ta * ta) + b / sqrt(b * b + tb * tb)), 0.0);
    vec2 past = max(-min(a, b), 0.0);
    float hides = vOcc * hid.x * hid.y * smoothstep(vEdge.w, vEdge.w - min(0.6, 0.8 * vEdge.w), length(past));
    if (hides < 0.012) discard;  // (a hundredth of the light: nobody sees it, and the shadow maps need not be read)
    frag = vec4(pow(1.0 - hides * uSkySun.x / max(uSkySun.x + litHere() * uSkySun.y, 1e-6), 1.0 / 2.2));
    return;
  }
  float e = ramp(vUv.x, vEdge.x, vEdge.z) * ramp(vUv.y, vEdge.y, vEdge.w);
  frag = vec4(pow(1.0 - vOcc * e, 1.0 / 2.2));
})";

// value noise for the generated surface textures
struct Noise {
  uint32_t seed;
  float hash(int x, int y) const {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float(h ^ (h >> 16)) / 4294967295.f;
  }
  // tileable over `period` cells
  float smoothAt(float x, float y, int period) const {
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    auto H = [&](int a, int b) { return hash(((a % period) + period) % period, ((b % period) + period) % period); };
    const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const float a = H(x0, y0) + (H(x0 + 1, y0) - H(x0, y0)) * sx;
    const float b = H(x0, y0 + 1) + (H(x0 + 1, y0 + 1) - H(x0, y0 + 1)) * sx;
    return a + (b - a) * sy;
  }
  float fbm(float u, float v, int base, int octaves) const {
    float s = 0, amp = 0.5f, tot = 0;
    for (int o = 0; o < octaves; ++o) {
      const int p = base << o;
      s += amp * smoothAt(u * p, v * p, p);
      tot += amp;
      amp *= 0.5f;
    }
    return s / tot;
  }
};

// The camera's white balance, fixed at daylight: under the model's noon sun and sky a grey
// surface comes out grey, as a photograph balanced for daylight shows it, and dawn and dusk
// keep their own colours. Measured from the tarmac in a noon picture.
// Below it, the lamps' light, for the ground, the cars and the plants alike.
const char* kShared = R"(
#define ES_WB vec3(1.025, 1.0, 0.933)
#define ES_CONTRAST(c) (0.141 * pow(max(c, vec3(0.0)) / 0.141, vec3(1.20 - 0.20 * smoothstep(3.0, 6.0, uExposure))))
uniform vec3 uHeadPos[3]; uniform int uLampN; uniform vec3 uHeadF, uHeadL, uHeadU; uniform float uHeadOn, uHeadMain;
uniform sampler2D uFlood; uniform vec4 uFloodBox; uniform float uFloodOn;
// Dipped headlamps (the pattern of ECE R112's dipped beam): ~20,000 cd per lamp
// in the hot spot just under a sharp cut-off 0.57 degrees down, the kerb side
// (left: left-hand traffic) raised at 15 degrees from the elbow, ~12 degrees of
// spread that widens toward the foreground, and a weak broad fill below (the
// regulation limits the light thrown just ahead, against glare off the road).
// The candela figures are typical of the regulation's ranges (a prior).
// Returns the illuminance on a surface at p facing n, in the units the sun's
// light has here (its ~101 klux at the default hour gives 0.85).
float beam(vec3 d) {
  float x = dot(d, uHeadF);
  if (x < 0.05) return 0.0;
  float h = degrees(atan(dot(d, uHeadL), x)), vv = degrees(atan(dot(d, uHeadU), x));
  float cut = -0.57 + min(max(h, 0.0) * 0.268, 2.0);
  float below = 1.0 - smoothstep(cut - 0.15, cut + 0.35, vv);
  float spread = 9.0 + 9.0 * clamp(-vv / 6.0, 0.0, 1.0);
  float hot = 20000.0 * exp(-pow(h / spread, 2.0)) * (0.03 + 0.97 * exp(-pow((vv + 1.3) / 1.8, 2.0)));
  float fill = 600.0 * exp(-pow(h / 35.0, 2.0)) * (1.0 - smoothstep(-8.0, -2.0, vv));
  // (gone by 40 degrees down, where a lamp's own housing hides it: the road at the bumper's foot is dark)
  float dipped = (hot + fill) * mix(0.02, 1.0, below) * smoothstep(-40.0, -12.0, vv);
  // the main beam, added to it: R112 (6.3.3) asks at least 40,500 cd at the middle, half of that 2.5 degrees to
  // either side and an eighth at 5, and allows 215,000. Within that a good modern lamp, 105,000 cd, and the wide
  // skirt that lights a road's edges (the shape a prior)
  if (uHeadMain < 0.5) return dipped;
  return dipped + 78000.0 * exp(-pow(h / 5.0, 2.0) - pow(vv / 2.4, 2.0)) + 27000.0 * exp(-pow(h / 18.0, 2.0) - pow(vv / 6.0, 2.0));
}
// A night stage's four lamps over the bonnet, taken as one at their middle: two spots and two driving lamps, each
// pair's intensity from what a maker gives for one (Lazer Carbon-4: 1 lux at 675 m and at 374 m, so 455,000 and
// 140,000 cd; spread over 32 and 60 degrees; 6,240 raw lumens, of which these shapes use about 5,000: the shapes
// are priors). Aimed half a degree down.
float podBeam(vec3 d) {
  float x = dot(d, uHeadF);
  if (x < 0.05) return 0.0;
  float h = degrees(atan(dot(d, uHeadL), x)), v = degrees(atan(dot(d, uHeadU), x)) + 0.5;
  float h2 = h * h, v2 = v * v;
  return 2.0 * (430000.0 * exp(-h2 / 17.6 - v2 / 3.6) + 25000.0 * exp(-h2 / 196.0 - v2 / 16.0)
              + 122000.0 * exp(-h2 / 81.0 - v2 / 9.0) + 18000.0 * exp(-h2 / 676.0 - v2 / 20.0));
}
float headLight(vec3 p, vec3 n) {
  if (uHeadOn < 0.5) return 0.0;
  float e = 0.0;
  for (int i = 0; i < uLampN; ++i) {
    vec3 dv = p - uHeadPos[i];
    if (dot(dv, uHeadF) < 0.25 || dot(n, dv) >= 0.0) continue;  // not the car itself, nor a face turned away
    float r2 = dot(dv, dv);
    vec3 d = dv * inversesqrt(r2);
    e += (i < 2 ? beam(d) : podBeam(d)) * max(dot(n, -d), 0.0) / max(r2, 0.25);
  }
  return e * (0.85 / 1.01e5);
}
// The same on rough ground, whose stones and blades turn faces to a lamp that only grazes the ground as a
// whole, and are seen from beside it. The share of the light square to the beam that it answers to is fitted to
// worn asphalt as measured under a car's headlamp (Table 1 of "Reflective properties of selected road surfaces for
// an automobile headlamp", seen from 2 degrees off: 39 mcd/m2 per lux at 83 degrees from upright, 19 at 87, 12 at
// 89), for an albedo of 0.12 (a prior). `rough` 1 dry; wet roads give 0 to 10 for a dry one's 5 to 30 (COST 331).
float headLightRough(vec3 p, vec3 n, float rough) {
  if (uHeadOn < 0.5) return 0.0;
  float e = 0.0;
  for (int i = 0; i < uLampN; ++i) {
    vec3 dv = p - uHeadPos[i];
    float r2 = dot(dv, dv);
    if (dot(dv, uHeadF) < 0.25) continue;
    vec3 d = dv * inversesqrt(r2);
    float c = dot(n, -d);
    if (c <= -0.15) continue;
    e += (i < 2 ? beam(d) : podBeam(d)) * mix(max(c, 0.0), 0.2 + 0.8 * (1.0 - exp(-10.0 * max(c, 0.0))), rough * smoothstep(-0.15, 0.0, c)) / max(r2, 0.25);
  }
  return e * (0.85 / 1.01e5);
}
// the floodlights (Floodlights.h): their baked horizontal illuminance (kilolux)
// here, in the sun's units; faces that are not level get less from masts 18 m
// up (a third on a wall: a prior near sports lighting's vertical/horizontal ratios)
float floodLux(vec3 p) {
  return uFloodOn < 0.5 ? 0.0 : texture(uFlood, (p.xy - uFloodBox.xy) * uFloodBox.zw).r * 1000.0;
}
float floodLight(vec3 p, vec3 n) {
  if (uFloodOn < 0.5) return 0.0;
  // (the key lights, near the car, give it its direction)
  return floodLux(p) * (0.35 + 0.65 * max(n.z, 0.0)) * (0.85 / 1.01e5);
}
)";

// The stars (race/assets/stars.txt), each a point as bright as its magnitude makes it: a star of magnitude 0 gives
// 2.54e-6 lux, here spread over the pixels it covers.
const char* kStarVs = R"(#version 330 core
layout(location=0) in vec3 aDir; layout(location=1) in vec2 aMagBv;
uniform mat4 uVp; uniform vec3 uEye; uniform float uPixel, uTime, uSkyLevel, uExposure; out vec3 vC; out float vR;
// (the sky's own noise, for its clouds to hide them)
float hash(ivec2 p) {
  uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float(h ^ (h >> 16)) / 4294967295.0;
}
float vnoise(vec2 x) {
  vec2 f = fract(x), u = f * f * (3.0 - 2.0 * f);
  ivec2 i = ivec2(floor(x));
  return mix(mix(hash(i), hash(i + ivec2(1, 0)), u.x), mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), u.x), u.y);
}
float fbm(vec2 x) {
  float s = 0.0, a = 0.5;
  for (int o = 0; o < 6; ++o) { s += a * vnoise(x); x = mat2(1.6, 1.2, -1.2, 1.6) * x; a *= 0.5; }
  return s / 0.984;
}
void main() {
  float away = 1500.0 / max(aDir.z, 0.004);
  float clear = 1.0 - smoothstep(0.53, 0.68, fbm(aDir.xy * away / 2600.0 + vec2(0.0042, 0.0018) * uTime)) * exp(-away / 30000.0);
  gl_Position = uVp * vec4(uEye + 1000.0 * aDir, 1.0);
  // through the air: 0.25 magnitudes for each thickness of it
  float lost = 0.25 / max(aDir.z, 0.05);
  float lux = 2.54e-6 * pow(10.0, -0.4 * (aMagBv.x + lost)) * smoothstep(0.0, 0.03, aDir.z);
  float t = clamp(aMagBv.y, -0.3, 1.8);  // blue-white to orange
  vec3 col = t < 0.4 ? mix(vec3(0.72, 0.82, 1.10), vec3(1.0, 1.0, 1.0), (t + 0.3) / 0.7) : mix(vec3(1.0), vec3(1.18, 0.92, 0.62), (t - 0.4) / 1.4);
  vR = 1.25;
  gl_PointSize = 2.0 * vR + 2.0;
  // (a sum of 1 over the pixels of exp(-1.6 r2))
  // (40 times over, for the eye beats a camera exposed for lamps: as nightGlow, a prior)
  vC = 40.0 * col * lux / (uPixel * uPixel) / 37900.0 * 0.51 * clear * (1.0 - smoothstep(0.0004, 0.004, uSkyLevel));
  if (max(vC.r, vC.b) * uExposure < 0.0015) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // (too faint to print)
})";
const char* kStarFs = R"(#version 330 core
in vec3 vC; in float vR; uniform float uExposure; out vec4 frag;
void main() {
  vec2 p = (gl_PointCoord - 0.5) * (2.0 * vR + 2.0);
  vec3 t = vC * exp(-1.6 * dot(p, p)) * 0.9 * uExposure * ES_WB;
  t = ES_CONTRAST(t);
  t = clamp((t * (2.51 * t + 0.03)) / (t * (2.43 * t + 0.59) + 0.14), 0.0, 1.0);
  frag = vec4(pow(t, vec3(1.0 / 2.2)), 1.0);
})";

// a shader's text as WebGL 2 takes it: its own version line, precisions said, no multisampled samplers (Gl.h)
std::string forWeb(std::string s) {
  auto swap = [&](std::string_view a, std::string_view b) { for (size_t i = 0; (i = s.find(a, i)) != std::string::npos; i += b.size()) s.replace(i, a.size(), b); };
  swap("#version 330 core\n", "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp samplerCube;\nprecision highp sampler2DArray;\nprecision highp sampler2DShadow;\nprecision highp sampler2DArrayShadow;\nprecision highp sampler3D;\n");
  swap("sampler2DMS", "sampler2D");
  swap("textureSize(uDepth)", "textureSize(uDepth, 0)");
  return s;
}

// Compiling is the graphics driver's work, some of it side by side with ours: so a program is started, and asked after only when it is
// wanted (compile). The large ones are started before all else (startShaders): in a browser they took 3.7 s of its waiting.
struct Started { GLuint program = 0, part[2] = {0, 0}; };
std::map<std::string, Started>& startedShaders() { static std::map<std::string, Started> m; return m; }

Started startProgram(const char* vs, const char* fs) {
  auto sh = [](GLenum t, const char* src) {
    const GLuint s = glCreateShader(t);
    // what every shader shares goes in after its #version line
    const char* nl = std::strchr(src, '\n');
    const std::string head(src, size_t(nl + 1 - src)), text = ES_WEB ? forWeb(head + kShared + (nl + 1)) : head + kShared + (nl + 1);
    const char* full = text.c_str();
    if (static const char* to = std::getenv("ES_WEB_SHADERS"); to) {  // checks: every shader's browser text into this folder (tools/check-web-shaders)
      static int n = 0;
      const std::string path = std::string(to) + "/" + std::to_string(n++) + (t == GL_VERTEX_SHADER ? ".vert" : ".frag");
      if (FILE* f = std::fopen(path.c_str(), "wb")) { const std::string w = forWeb(text); std::fwrite(w.data(), 1, w.size(), f); std::fclose(f); }
    }
    glShaderSource(s, 1, &full, nullptr);
    glCompileShader(s);
    return s;
  };
  Started b;
  b.program = glCreateProgram();
  glAttachShader(b.program, b.part[0] = sh(GL_VERTEX_SHADER, vs));
  glAttachShader(b.program, b.part[1] = sh(GL_FRAGMENT_SHADER, fs));
  glLinkProgram(b.program);
  return b;
}

unsigned compile(const char* vs, const char* fs) {
  Started b;
  if (const auto it = startedShaders().find(std::string(vs) + '\1' + fs); it != startedShaders().end()) { b = it->second; startedShaders().erase(it); }
  else b = startProgram(vs, fs);
  GLint ok = 0;
  for (GLuint s : b.part) {
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, sizeof log, nullptr, log); std::fprintf(stderr, "shader: %s\n", log); }
  }
  const GLuint p = b.program;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[2048]; glGetProgramInfoLog(p, sizeof log, nullptr, log); std::fprintf(stderr, "link: %s\n(the program that starts \"%.60s\")\n", log, std::strstr(fs, "#define") ? std::strstr(fs, "#define") : fs); return 0; }
  static const bool say = std::getenv("ES_SAMPLERS") != nullptr;
  if (say) {
    GLint n = 0, used = 0;
    glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &n);
    for (GLint i = 0; i < n; ++i) {
      char name[128]; GLint size = 0; GLenum type = 0;
      glGetActiveUniform(p, GLuint(i), sizeof name, nullptr, &size, &type, name);
      if (type != GL_FLOAT && type != GL_INT && !(type >= GL_FLOAT_VEC2 && type <= GL_FLOAT_MAT4)) used += size;
    }
    std::fprintf(stderr, "shader: %d textures, vertex and fragment together\n", used);
  }
  return p;
}

constexpr int kStride = 12;  // pos3 nrm3 col3 uv2 material1
// rows 0 .. n of a mesh made four lots at a time and put after each other in `v`, as if one after the other. some(from, to, into)
template <class F> void sideBySide(size_t n, std::vector<float>& v, F some) {
  constexpr size_t kLots = ES_WEB ? 1 : 4;
  std::vector<float> lot[kLots];
  std::vector<Worker> at;
  for (size_t k = 0; k < kLots; ++k) at.emplace_back([&, k]() { some(n * k / kLots, n * (k + 1) / kLots, lot[k]); });
  for (Worker& w : at) if (w.joinable()) w.join();
  for (const auto& l : lot) v.insert(v.end(), l.begin(), l.end());
}
void push(std::vector<float>& v, V3 p, V3 n, V3 c, float u = 0, float w = 0, float mat = -1) {
  v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, c.x, c.y, c.z, u, w, mat});
}
void quad(std::vector<float>& v, V3 a, V3 b, V3 c, V3 d, V3 n, V3 col) {
  push(v, a, n, col); push(v, b, n, col); push(v, c, n, col);
  push(v, a, n, col); push(v, c, n, col); push(v, d, n, col);
}
// unit cube centred on the origin
std::vector<float> cubeVerts() {
  std::vector<float> v;
  const V3 c{1, 1, 1};
  for (int ax = 0; ax < 3; ++ax)
    for (int sg = -1; sg <= 1; sg += 2) {
      V3 n{0, 0, 0};
      (ax == 0 ? n.x : ax == 1 ? n.y : n.z) = float(sg);
      const V3 u = ax == 0 ? V3{0, 1, 0} : ax == 1 ? V3{0, 0, 1} : V3{1, 0, 0};
      V3 w = cross(n, u);
      const V3 o = n * 0.5f;
      quad(v, o - u * 0.5f - w * 0.5f, o + u * 0.5f - w * 0.5f, o + u * 0.5f + w * 0.5f, o - u * 0.5f + w * 0.5f, n, c);
    }
  return v;
}
// wheel: radius 1, width 1, axis along Y; tread striped so spin shows
std::vector<float> wheelVerts() {
  std::vector<float> v;
  const int n = 24;
  for (int i = 0; i < n; ++i) {
    const float a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
    const V3 p0{std::cos(a0), 0, std::sin(a0)}, p1{std::cos(a1), 0, std::sin(a1)};
    const V3 tread = (i % 2) ? V3{0.10f, 0.10f, 0.10f} : V3{0.16f, 0.16f, 0.16f};
    const V3 hub{0.55f, 0.55f, 0.58f};
    const V3 nm = norm(p0 + p1);
    quad(v, p0 + V3{0, -0.5f, 0}, p1 + V3{0, -0.5f, 0}, p1 + V3{0, 0.5f, 0}, p0 + V3{0, 0.5f, 0}, nm, tread);
    for (float sy : {-0.5f, 0.5f}) {
      const V3 nn{0, sy * 2, 0};
      const V3 c{0, sy, 0};
      const V3 col = (i % 6 < 3) ? hub : V3{0.25f, 0.25f, 0.27f};
      push(v, c, nn, col); push(v, p0 * 0.65f + c, nn, col); push(v, p1 * 0.65f + c, nn, col);
      push(v, p0 * 0.65f + c, nn, tread); push(v, p0 + c, nn, tread); push(v, p1 + c, nn, tread);
      push(v, p0 * 0.65f + c, nn, tread); push(v, p1 + c, nn, tread); push(v, p1 * 0.65f + c, nn, tread);
    }
  }
  return v;
}

float surfaceMaterial(SurfaceType t) {
  switch (t) {
    case SurfaceType::Tarmac: case SurfaceType::Painted: return 0;
    case SurfaceType::Grass: case SurfaceType::Wall: return 1;
    case SurfaceType::Gravel: case SurfaceType::Bonded: return 2;  // (the shader tells them apart by the distance)
    case SurfaceType::Kerb: return 3;
    case SurfaceType::Dirt: case SurfaceType::Snow: case SurfaceType::DeepSnow: case SurfaceType::Sand: case SurfaceType::Mud: case SurfaceType::Rock: return 9;
  }
  return -1;
}

V3 surfaceColour(SurfaceType t, int row) {
  switch (t) {
    case SurfaceType::Tarmac: case SurfaceType::Painted: return {0.20f, 0.20f, 0.21f};
    case SurfaceType::Kerb: (void)row; return {1, 1, 1};  // painted in the shader
    case SurfaceType::Grass: return {0.20f, 0.42f, 0.14f};
    case SurfaceType::Gravel: return {0.66f, 0.58f, 0.42f};
    case SurfaceType::Bonded: return {0.34f, 0.29f, 0.20f};
    case SurfaceType::Wall: return {0.17f, 0.36f, 0.12f};
    case SurfaceType::Dirt: return {0.45f, 0.40f, 0.33f};
    case SurfaceType::Sand: return {0.68f, 0.60f, 0.48f};
    case SurfaceType::Mud: return {0.32f, 0.27f, 0.22f};
    case SurfaceType::Rock: return {0.55f, 0.53f, 0.50f};
    case SurfaceType::Snow: case SurfaceType::DeepSnow: return {0.8f, 0.82f, 0.85f};
  }
  return {1, 0, 1};
}

}  // namespace

Mat4 Mat4::perspective(float fovY, float aspect, float zn, float zf) {
  Mat4 r;
  const float f = 1.f / std::tan(0.5f * fovY);
  for (float& x : r.m) x = 0;
  r.m[0] = f / aspect; r.m[5] = f;
  r.m[10] = (zf + zn) / (zn - zf); r.m[11] = -1;
  r.m[14] = 2 * zf * zn / (zn - zf);
  return r;
}
Mat4 Mat4::lookAt(V3 eye, V3 at, V3 up) {
  const V3 f = norm(at - eye), s = norm(cross(f, up)), u = cross(s, f);
  Mat4 r;
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
  r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -dot(s, eye); r.m[13] = -dot(u, eye); r.m[14] = dot(f, eye);
  return r;
}
Mat4 Mat4::translate(V3 t) { Mat4 r; r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
Mat4 Mat4::scale(V3 s) { Mat4 r; r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
Mat4 Mat4::fromRot(const M3& R) {
  Mat4 r;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) r.m[j * 4 + i] = R.m[i][j];
  return r;
}
Mat4 Mat4::operator*(const Mat4& o) const {
  Mat4 r;
  for (int c = 0; c < 4; ++c)
    for (int rr = 0; rr < 4; ++rr) {
      float s = 0;
      for (int k = 0; k < 4; ++k) s += m[k * 4 + rr] * o.m[c * 4 + k];
      r.m[c * 4 + rr] = s;
    }
  return r;
}

namespace {
// general 4x4 inverse (for the sky's view rays)
Mat4 inverse(const Mat4& a) {
  const float* m = a.m;
  float inv[16];
  inv[0] = m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
  inv[4] = -m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
  inv[8] = m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
  inv[12] = -m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
  inv[1] = -m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
  inv[5] = m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
  inv[9] = -m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
  inv[13] = m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
  inv[2] = m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
  inv[6] = -m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
  inv[10] = m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
  inv[14] = -m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
  inv[3] = -m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
  inv[7] = m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
  inv[11] = -m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
  inv[15] = m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
  const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
  Mat4 r;
  for (int i = 0; i < 16; ++i) r.m[i] = inv[i] / det;
  return r;
}
}  // namespace

Renderer::Mesh Renderer::upload(const std::vector<float>& v) {
  Mesh m;
  glGenVertexArrays(1, &m.vao);
  glGenBuffers(1, &m.vbo);
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
  const int size[5] = {3, 3, 3, 2, 1}, off[5] = {0, 3, 6, 9, 11};
  for (int i = 0; i < 5; ++i) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, kStride * sizeof(float), (void*)(uintptr_t(off[i] * sizeof(float))));
  }
  glDisableVertexAttribArray(5);
  m.count = int(v.size() / kStride);
  glBindVertexArray(0);
  return m;
}

// a dented car's part, its long edges split: a few parts a frame, the coarse ones drawn until then
const Renderer::Mesh& Renderer::bent(const Mesh& coarse) {
  const auto it = bends_.find(coarse.vao);
  if (it == bends_.end()) return coarse;
  Bend& b = it->second;
  if (b.fine.vao) return b.fine;
  if (bendLeft_ <= 0) return coarse;
  bendLeft_ -= int(b.index.size() / 3);
  constexpr size_t N = kStride + 1;
  std::vector<float> all, only, occ;
  all.reserve(b.index.size() * N);
  for (unsigned i : b.index) all.insert(all.end(), b.corners.begin() + long(i * N), b.corners.begin() + long((i + 1) * N));
  splitLongEdges(all, b.edge, N);
  only.reserve(all.size());
  occ.reserve(all.size() / N);
  for (size_t i = 0; i + N <= all.size(); i += N) {
    only.insert(only.end(), all.begin() + long(i), all.begin() + long(i + kStride));
    occ.push_back(all[i + kStride]);
  }
  b.fine = uploadCar(only, occ);
  b.corners = {};
  b.index = {};
  return b.fine;
}

// A part's coarse form for the far cars' shadow map, whose texels are 5 cm: its corners gathered by the 3 cm, triangles that vanish or
// come twice left out, positions alone
static void castOf(const std::vector<float>& corners, size_t stride, const std::vector<unsigned>& index, unsigned& vao, int& count) {
  constexpr float kCell = 0.03f;
  std::map<std::array<int, 3>, unsigned> cells;
  std::vector<unsigned> to(corners.size() / stride);
  std::vector<V3> sum;
  std::vector<int> n;
  for (size_t i = 0; i < to.size(); ++i) {
    const V3 p{corners[i * stride], corners[i * stride + 1], corners[i * stride + 2]};
    const auto [it, fresh] = cells.try_emplace({int(std::floor(p.x / kCell)), int(std::floor(p.y / kCell)), int(std::floor(p.z / kCell))}, unsigned(sum.size()));
    if (fresh) { sum.push_back({0, 0, 0}); n.push_back(0); }
    sum[it->second] = sum[it->second] + p;
    ++n[it->second];
    to[i] = it->second;
  }
  if (sum.empty() || sum.size() > 65535) return;
  for (size_t i = 0; i < sum.size(); ++i) sum[i] = sum[i] * (1.f / float(n[i]));
  std::set<std::array<unsigned, 3>> had;
  std::vector<unsigned short> tri;
  for (size_t i = 0; i + 2 < index.size(); i += 3) {
    std::array<unsigned, 3> t{to[index[i]], to[index[i + 1]], to[index[i + 2]]};
    std::sort(t.begin(), t.end());
    if (t[0] == t[1] || t[1] == t[2] || !had.insert(t).second) continue;
    for (unsigned k : t) tri.push_back(static_cast<unsigned short>(k));
  }
  if (tri.empty()) return;
  unsigned buf[2];
  glGenVertexArrays(1, &vao);
  glGenBuffers(2, buf);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, buf[0]);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(sum.size() * sizeof(V3)), sum.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V3), nullptr);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buf[1]);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(tri.size() * sizeof(unsigned short)), tri.data(), GL_STATIC_DRAW);
  glBindVertexArray(0);
  count = int(tri.size());
}

// how far apart the corners of a car's parts are gathered, m, and how many pixels that may be (a prior: under one, what goes could not be seen)
constexpr float kGrains[2] = {0.012f, 0.030f}, kGrainPixels = 1.f;

// which of a car's forms does for one `far` metres off: 0 as built, or 1 + one of kGrains
int Renderer::carGrain(float far, float fovYDeg) const {
  const float pixel = 2.f * std::max(far - 2.5f, 0.f) * std::tan(0.5f * fovYDeg * 0.0174533f) / float(std::max(sceneH_, 1));
  return pixel * kGrainPixels >= kGrains[1] ? 2 : pixel * kGrainPixels >= kGrains[0] ? 1 : 0;
}

// a mesh whole, or a car's part in the form in use
void Renderer::drawCorners(const Mesh& m) const {
  glBindVertexArray(m.vao);
  if (grain_ > 0 && m.coarse[0].count > 0) {
    const auto& c = m.coarse[size_t(grain_ - 1)];
    glDrawElements(GL_TRIANGLES, c.count, GL_UNSIGNED_INT, (void*)(uintptr_t(c.first) * sizeof(unsigned)));
  } else if (m.indexed) glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr);
  else glDrawArrays(GL_TRIANGLES, 0, m.count);
}

Renderer::Mesh Renderer::uploadCar(const std::vector<float>& v, const std::vector<float>& occ, Bend* keep, const std::vector<float>* cabin, bool layered) {
  const size_t nv = v.size() / kStride;
  std::vector<float> buf(nv * (kStride + 1));
  for (size_t i = 0; i < nv; ++i) {
    std::memcpy(buf.data() + i * (kStride + 1), v.data() + i * kStride, kStride * sizeof(float));
    buf[i * (kStride + 1) + kStride] = i < occ.size() ? occ[i] : 1.0f;
  }
  // corners shared by several triangles are sent once: a car is ~72,000 triangles, drawn several times a frame
  constexpr size_t kBytes = (kStride + 1) * sizeof(float);
  std::vector<unsigned> index(nv);
  std::unordered_map<std::string_view, unsigned> seen;
  std::vector<float> once, light;
  once.reserve(buf.size());
  seen.reserve(nv);
  for (size_t i = 0; i < nv; ++i) {
    const float* p = buf.data() + i * (kStride + 1);
    const auto [it, fresh] = seen.try_emplace(std::string_view(reinterpret_cast<const char*>(p), kBytes), unsigned(once.size() / (kStride + 1)));
    if (fresh) once.insert(once.end(), p, p + kStride + 1);
    if (fresh && cabin) { light.push_back((*cabin)[2 * i]); light.push_back((*cabin)[2 * i + 1]); }
    index[i] = it->second;
  }
  Mesh m;
  m.indexed = true;
  V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
  for (size_t i = 0; i + 2 < v.size(); i += kStride) {
    lo = {std::min(lo.x, v[i]), std::min(lo.y, v[i + 1]), std::min(lo.z, v[i + 2])};
    hi = {std::max(hi.x, v[i]), std::max(hi.y, v[i + 1]), std::max(hi.z, v[i + 2])};
  }
  if (!v.empty()) { m.mid = (lo + hi) * 0.5f; m.reach = 0.5f * len(hi - lo); m.halfX = 0.5f * (hi.x - lo.x); m.half = (hi - lo) * 0.5f; }
  glGenVertexArrays(1, &m.vao);
  glGenBuffers(1, &m.vbo);
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  // and after it the same part with its corners gathered, for a car some way off (carGrain)
  std::vector<float> all = once;
  std::vector<unsigned> order = index;
  for (int k = 0; k < 2 && !layered; ++k) {
    const CoarseMesh c = coarseMesh(once, kStride + 1, index, kGrains[k]);
    const unsigned at = unsigned(all.size() / (kStride + 1));
    m.coarse[k] = {int(order.size()), int(c.index.size())};
    all.insert(all.end(), c.corners.begin(), c.corners.end());
    for (unsigned i : c.index) order.push_back(at + i);
    if (cabin) for (unsigned i : c.from) { const float a = light[2 * i], b = light[2 * i + 1]; light.push_back(a); light.push_back(b); }
  }
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all.size() * sizeof(float)), all.data(), GL_STATIC_DRAW);
  unsigned ebo = 0;
  glGenBuffers(1, &ebo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);  // (kept by the vertex array)
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(order.size() * sizeof(unsigned)), order.data(), GL_STATIC_DRAW);
  const int size[6] = {3, 3, 3, 2, 1, 1}, off[6] = {0, 3, 6, 9, 11, 12};
  for (int i = 0; i < 6; ++i) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, (kStride + 1) * sizeof(float), (void*)(uintptr_t(off[i] * sizeof(float))));
  }
  if (cabin) {
    unsigned lit = 0;
    glGenBuffers(1, &lit);
    glBindBuffer(GL_ARRAY_BUFFER, lit);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(light.size() * sizeof(float)), light.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  }
  m.count = int(nv);
  glBindVertexArray(0);
  castOf(once, kStride + 1, index, m.cast, m.castCount);
  if (keep) { keep->corners = std::move(once); keep->index = std::move(index); }
  return m;
}

const std::vector<Quality>& qualities() {
  static const std::vector<Quality> q = {
      {"performance", 0.75f, 1024, 25.f, 45.f, 0.f, 0.f, 0, 128, 1, 2, false, 60.f, 0.7f},
      {"normal", 1.f, 2048, 60.f, 90.f, 24.f, 44.f, 9, 160, 1, 2, true, 60.f, 1.f},
      {"high", 1.f, 4096, 140.f, 180.f, 40.f, 60.f, 16, 256, 2, 4, true, 30.f, 0.93f},
  };
  return q;
}

void Renderer::setQuality(int index) {
  q_ = qualities()[size_t(std::clamp(index, 0, int(qualities().size()) - 1))];
  // (checks: ES_AA=samples, ES_SCALE=size, instead of the quality's)
  if (const char* v = std::getenv("ES_AA")) q_.samples = std::atoi(v);
  if (const char* v = std::getenv("ES_SCALE")) q_.scale = float(std::atof(v));
  blurOrNot();
  grassCells_.clear();
  if (near_.tex && near_.size != q_.nearShadow) {
    glBindTexture(GL_TEXTURE_2D, near_.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, q_.nearShadow, q_.nearShadow, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
  }
  near_.size = q_.nearShadow;
  near_.valid = false;
}

// The graphics' own time for the scene, a few frames late (the display's rate hides it: a picture that takes 17 ms is shown every 33)
namespace {
struct FrameTime {
  static constexpr int kKept = 6;  // (none is asked for before it is done: that would wait)
  unsigned q[kKept][2] = {};
  int n = 0;
  float ms = 0.f;
  void begin() {
#if !ES_WEB
    if (!q[0][0]) glGenQueries(2 * kKept, &q[0][0]);
    unsigned* now = q[n % kKept];
    if (n >= kKept) {
      GLuint64 a = 0, b = 0;
      glGetQueryObjectui64v(now[0], GL_QUERY_RESULT, &a);
      glGetQueryObjectui64v(now[1], GL_QUERY_RESULT, &b);
      ms = b > a ? float(double(b - a) * 1e-6) : 0.f;
    }
    glQueryCounter(now[0], GL_TIMESTAMP);
#endif
  }
  void end() {
#if !ES_WEB
    glQueryCounter(q[n % kKept][1], GL_TIMESTAMP);
    ++n;
#endif
  }
} gFrameTime;
}  // namespace
float Renderer::graphicsMs() const { return gFrameTime.ms; }

// The scene is drawn into a multisampled buffer of its own, at the quality's share of
// the window's size, and put on the screen by endFrame; the HUD goes over it at full size.
void Renderer::beginFrame(int w, int h) {
  winW_ = w; winH_ = h;
  const int sw = std::max(16, int(std::lround(float(w) * q_.scale * share_))), sh = std::max(16, int(std::lround(float(h) * q_.scale * share_)));
  gFrameTime.begin();
  if (sw != msW_ || sh != msH_ || q_.samples != msN_) {
    msN_ = q_.samples;
    if (!msFbo_) { glGenFramebuffers(1, &msFbo_); glGenRenderbuffers(2, msRb_); glGenFramebuffers(1, &resFbo_); glGenTextures(2, resTex_); }
    glBindRenderbuffer(GL_RENDERBUFFER, msRb_[0]);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msN_, GL_RGBA8, sw, sh);
#if ES_WEB  // (no multisampled textures there: drawShade reads a resolved copy)
    glBindRenderbuffer(GL_RENDERBUFFER, msRb_[1]);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msN_, GL_DEPTH32F_STENCIL8, sw, sh);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msRb_[0]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, msRb_[1]);
#else
    // (the depth is a texture, so that drawShade can read it where it is: copying it out took four times as long as the shade)
    if (msDepth_) glDeleteTextures(1, &msDepth_);
    glGenTextures(1, &msDepth_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msDepth_);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, msN_, GL_DEPTH32F_STENCIL8, sw, sh, GL_TRUE);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msRb_[0]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, msDepth_, 0);
#endif
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, resTex_[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sw, sh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, resTex_[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH32F_STENCIL8, sw, sh, 0, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, nullptr);
    for (int k = 0; k < 2; ++k) {
      glBindTexture(GL_TEXTURE_2D, resTex_[k]);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, k ? GL_NEAREST : GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, k ? GL_NEAREST : GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, resFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resTex_[0], 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, resTex_[1], 0);
    if (moveTex_) { glDeleteTextures(1, &moveTex_); moveTex_ = 0; }  // (made again at this size)
    if (shadeTex_) { glDeleteTextures(1, &shadeTex_); glDeleteTextures(1, &shadeNearTex_); glDeleteFramebuffers(1, &shadeNearFbo_); shadeTex_ = shadeNearTex_ = shadeNearFbo_ = 0; }
    msW_ = sw; msH_ = sh;
  }
  glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
}

// checks: with ES_FPS set, the GPU's time for each stage of a frame (its mean, printed at the end)
namespace {
struct StageTimes {
  struct Stage { const char* name; std::vector<float> ms; double cpu = 0, cpuMost = 0; };
  std::vector<Stage> stages;
  std::vector<std::pair<const char*, unsigned>> now;  // the frame's stamps: a stage lasts to the next one
  std::vector<unsigned> spare;
  std::vector<std::vector<std::pair<const char*, unsigned>>> late;
  int frames = 0;
  const bool on = !ES_WEB && std::getenv("ES_FPS") != nullptr;
  double cpuAt = 0;
  const char* cpuIn = nullptr;
  Stage& stage(const char* n) {
    for (Stage& g : stages) if (g.name == n) return g;
    stages.push_back({n});
    return stages.back();
  }
  void mark(const char* name) {
    if (!on) return;
    // the processor's time as well (a stage lasts to the next; the last one is the rest of the program)
    const double at = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (cpuIn && frames > 60) { Stage& g = stage(cpuIn); g.cpu += at - cpuAt; g.cpuMost = std::max(g.cpuMost, at - cpuAt); }
    cpuAt = at;
    cpuIn = name ? name : "(the game)";
    unsigned q;
    if (spare.empty()) glGenQueries(1, &q);
    else { q = spare.back(); spare.pop_back(); }
#if !ES_WEB
    glQueryCounter(q, GL_TIMESTAMP);
#endif
    now.push_back({name, q});
  }
  void endFrame() {
    if (!on || now.empty()) return;
    mark(nullptr);
    // (read four frames on: waiting for this one's would keep the processor and the GPU from
    // working at the same time, and the frame rate with it)
    late.push_back(std::move(now));
    now.clear();
    if (late.size() < 5) return;
    std::vector<std::pair<const char*, unsigned>> old = std::move(late.front());
    late.erase(late.begin());
    std::vector<GLuint64> t(old.size());
    for (size_t i = 0; i < old.size(); ++i) {
#if !ES_WEB
      glGetQueryObjectui64v(old[i].second, GL_QUERY_RESULT, &t[i]);
#endif
    }
    ++frames;
    for (size_t i = 0; i + 1 < old.size(); ++i) {
      if (frames > 60) stage(old[i].first).ms.push_back(float(double(t[i + 1] - t[i]) * 1e-6));
    }
    for (auto& [n, q] : old) spare.push_back(q);
  }
  ~StageTimes() {
    if (!on || frames <= 60) return;
    // (medians: another program on the GPU lands its bursts on whichever stage is running)
    float sum = 0.f;
    for (Stage& g : stages) {
      std::sort(g.ms.begin(), g.ms.end());
      const float m = g.ms.empty() ? 0.f : g.ms[g.ms.size() / 2];
      sum += m;
      double all = 0.; for (float x : g.ms) all += x;
      std::printf("  %-14s %6.2f ms   cpu %6.2f ms   (GPU mean %.2f, worst %.1f; cpu worst %.1f)\n", g.name, m, g.cpu / (frames - 60),
                  all / double(std::max<size_t>(1, g.ms.size())), g.ms.empty() ? 0.f : g.ms.back(), g.cpuMost);
    }
    std::printf("  %-14s %6.2f ms\n", "all on the GPU", sum);
  }
} gStages;
}  // namespace

namespace {
const char* kMoveVs = R"(#version 330 core
out vec2 vUv;
void main() { vUv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(vUv * 2.0 - 1.0, 0.0, 1.0); })";
// places are taken from the eye, so kilometres of circuit cost no precision
const char* kMoveCommon = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uDepth; uniform mat4 uInv;
uniform int uCars, uWheels; uniform vec4 uBall[8], uLo[8], uHi[8], uRoad[8], uHub[32], uAxle[32]; uniform float uSpin[32], uFoot[32], uShare;
uniform mat4 uToCar[8], uWas[8], uIs[8], uStill;
vec3 place(vec2 uv) { vec4 p = uInv * vec4(vec3(uv, texture(uDepth, uv).r) * 2.0 - 1.0, 1.0); return p.xyz / p.w; }
)";
// out: the pixel's movement (of the picture's size), what it is part of (0 the world, 1 + car, 9 + wheel), its distance
const char* kMoveFs = R"(
out vec4 frag;
void main() {
  vec3 p = place(vUv);
  float id = 0.0;
  vec4 was = uStill * vec4(p, 1.0);
  for (int k = 0; k < uCars; ++k) {
    vec3 to = p - uBall[k].xyz;
    if (dot(to, to) > uBall[k].w) continue;
    vec3 b = (uToCar[k] * vec4(p, 1.0)).xyz;
    bool body = !any(lessThan(b, uLo[k].xyz)) && !any(greaterThan(b, uHi[k].xyz)) && b.z > dot(uRoad[k].xyz, vec3(1.0, b.xy));
    id = body ? 1.0 + float(k) : 0.0;
    // (a tyre reaches down past the body's box, all but to the road: its foot was taken for road, and smeared with it into a white rim)
    for (int w = 4 * k; w < min(4 * k + 4, uWheels); ++w) {
      vec3 q = b - uHub[w].xyz;
      float along = dot(q, uAxle[w].xyz);
      if (q.z > uFoot[w] && abs(along) < uAxle[w].w && dot(q, q) - along * along < uHub[w].w * uHub[w].w) { id = 9.0 + float(w); break; }
    }
    if (id < 0.5) continue;
    was = uWas[k] * vec4(b, 1.0);
    break;
  }
  vec2 v = was.w > 0.01 ? (vUv - (was.xy / was.w * 0.5 + 0.5)) * uShare : vec2(0.0);
  float l = length(v);
  if (l > 0.06) v *= 0.06 / l;
  frag = vec4(v, id, length(p));
})";
// A picture drawn smaller than the window, enlarged: its edges given back by what each place differs from those round it, never past the
// brightest or the darkest of them (so that no edge gets a line beside it). How much: a prior
constexpr float kCrispness = 0.7f;
const char* const kCrisp = R"(
uniform sampler2D uPicture; uniform vec2 uSize; uniform float uCrisp;
vec3 crisp(vec3 c, float much) {
  if (uCrisp * much < 0.01) return c;
  vec2 d = 1.0 / uSize;
  vec3 o = texture(uPicture, vUv).rgb, n = texture(uPicture, vUv + vec2(0.0, d.y)).rgb, s = texture(uPicture, vUv - vec2(0.0, d.y)).rgb,
       e = texture(uPicture, vUv + vec2(d.x, 0.0)).rgb, w = texture(uPicture, vUv - vec2(d.x, 0.0)).rgb;
  vec3 lo = min(o, min(min(n, s), min(e, w))), hi = max(o, max(max(n, s), max(e, w)));
  return clamp(c + uCrisp * much * (o - 0.25 * (n + s + e + w)), min(lo, c), max(hi, c));
}
)";
const char* kBlurFs = R"(
uniform sampler2D uMove; out vec4 frag;
uniform vec4 uReach[8], uGo[8];  // each car: the part of the picture it sweeps while the shutter is open; its movement (z: 1 if any)
const int kTaps = 8;
// a car's shade on the ground here, evened out over a few pixels where a car is near: each blade of grass has its own, and a clod in the air
// has none, and put back as they were they stood sharp in ground that is smeared
float shadeHere(float a) {
  bool near_ = false;
  for (int k = 0; k < uCars; ++k) {
    vec2 wide = 0.35 * (uReach[k].zw - uReach[k].xy);
    near_ = near_ || (all(greaterThan(vUv, uReach[k].xy - wide)) && all(lessThan(vUv, uReach[k].zw + wide)));
  }
  if (!near_) return a;
  float sum = a, n = 1.0, r = uSize.y / 1080.0;
  for (int i = 0; i < 12; ++i) {
    float t = 2.39996 * float(i);  // (a sunflower's spiral)
    vec2 uv = vUv + vec2(cos(t), sin(t)) * (2.0 + 0.5 * float(i)) * r / uSize;
    if (texture(uMove, uv).z > 0.5) continue;
    sum += min(texture(uPicture, uv).a, 1.0); n += 1.0;
  }
  return sum / n;
}
// in a photo: that shade with the shutter open, along the way of the car it belongs to (the nearest). The ground keeps still or goes its own way under it
uniform float uShadeGoes;
float shadeGone(float a, float off) {
  vec3 p = place(vUv);
  int k = -1;
  float near_ = 400.0;  // (20 m: a low sun's)
  for (int i = 0; i < uCars; ++i) { vec3 to = p - uBall[i].xyz; float d = dot(to, to); if (d < near_) { near_ = d; k = i; } }
  if (k < 0) return a;
  vec4 was = uWas[k] * vec4((uToCar[k] * vec4(p, 1.0)).xyz, 1.0);
  if (was.w < 0.01) return a;
  vec2 v = (vUv - (was.xy / was.w * 0.5 + 0.5)) * uShare;
  float l = length(v);
  if (length(v * uSize) < 0.75) return a;
  if (l > 0.06) v *= 0.06 / l;
  float sum = 0.0, n = 0.0;
  for (int i = 0; i < 16; ++i) {
    vec2 uv = vUv + v * ((float(i) + off) / 16.0 - 0.5);
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || texture(uMove, uv).z > 0.5) continue;  // (what lies under a car is not known)
    sum += min(texture(uPicture, uv).a, 1.0); n += 1.0;
  }
  return n > 0.0 ? sum / n : a;
}
bool byCar() {
  vec2 one = 1.0 / uSize;
  return texture(uMove, vUv + vec2(one.x, 0.0)).z + texture(uMove, vUv - vec2(one.x, 0.0)).z + texture(uMove, vUv + vec2(0.0, one.y)).z + texture(uMove, vUv - vec2(0.0, one.y)).z > 0.5;
}
// what is at this pixel, along its own movement
vec3 behind(vec4 m, float off) {
  vec4 px = texture(uPicture, vUv);
  vec3 own = px.rgb;
  int wheel = int(m.z + 0.5) - 9;
  bool turning = wheel >= 0 && abs(uSpin[wheel]) > 0.02;
  if (!turning && length(m.xy * uSize) < 0.75) {
    if (uShadeGoes < 0.5 || m.z > 0.5) return own;
    float gone = shadeGone(px.a, off);
    return abs(gone - px.a) < 0.004 || (px.a < 0.97 && byCar()) ? own : own * gone / max(px.a, 0.05);
  }
  // on a car's outline this pixel is part car and part the dark ground under it, its shade a mean of the two: the ground's light put back by
  // that drew a white line under the tyres. Left as it is
  if (m.z < 0.5 && px.a < 0.97 && byCar()) return own;
  vec3 q = vec3(0.0), hub = vec3(0.0), ax = vec3(0.0);
  if (turning) {
    hub = uHub[wheel].xyz; ax = uAxle[wheel].xyz;
    q = (uToCar[wheel / 4] * vec4(place(vUv), 1.0)).xyz - hub;
  }
  // (rubber is dark all round: something bright on it is a crumb of snow or a drop in front, which doesn't turn with it)
  bool rubber = turning && length(q - ax * dot(ax, q)) > 0.8 * uHub[wheel].w;
  float most = rubber ? max(own.r, max(own.g, own.b)) + 0.15 : 9.0;
  vec3 sum = vec3(0.0);
  float n = 0.0;
  for (int i = 0; i < kTaps; ++i) {
    float t = (float(i) + off) / float(kTaps) - 0.5;
    vec2 uv = vUv + m.xy * t;
    if (turning) {
      float a = uSpin[wheel] * t, c = cos(a), s = sin(a);
      vec4 at = uIs[wheel / 4] * vec4(hub + q * c + cross(ax, q) * s + ax * dot(ax, q) * (1.0 - c), 1.0);
      uv = at.xy / at.w * 0.5 + 0.5 + m.xy * t;
    }
    vec4 o = texture(uMove, uv);
    // (what stands in front, moving otherwise, is not smeared over this; a wheel only turning takes from itself alone)
    // (nor is a car over the ground, whichever is nearer: the ground just under a bumper is. Where a car does pass in front, main adds it)
    if (o.z != m.z && (m.z < 0.5 || (turning && length(m.xy * uSize) < 3.0) || o.w < 0.98 * m.w)) continue;
    // the ground is smeared as if no car shaded it, then this pixel's own shade put back: the shadow goes with the car
    vec4 cs = texture(uPicture, uv);
    vec3 c = m.z < 0.5 ? cs.rgb / max(cs.a, 0.05) : cs.rgb;
    if (max(c.r, max(c.g, c.b)) > most && m.z > 0.5) continue;
    sum += c * c; n += 1.0;  // (light adds up linearly; 2 is near enough the display's 2.2)
  }
  return n > 0.0 ? sqrt(sum / n) * (m.z > 0.5 ? 1.0 : uShadeGoes > 0.5 ? shadeGone(shadeHere(px.a), off) : shadeHere(px.a)) : own;
}
void main() {
  vec4 m = texture(uMove, vUv);
  // each pixel's samples start at a place of its own: a fine grain in place of ghosts (Jimenez 2014's gradient noise)
  float off = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  frag = vec4(behind(m, off), 1.0);
  // a car passing in front covers this pixel for part of the time: smeared past its own outline
  int mine = int(m.z + 0.5);
  mine = mine >= 9 ? (mine - 9) / 4 : mine - 1;
  for (int k = 0; k < uCars; ++k) {
    if (uGo[k].z < 0.5 || k == mine || any(lessThan(vUv, uReach[k].xy)) || any(greaterThan(vUv, uReach[k].zw))) continue;
    vec3 sum = vec3(0.0);
    float n = 0.0;
    for (int i = 0; i < kTaps; ++i) {
      vec2 uv = vUv + uGo[k].xy * ((float(i) + off) / float(kTaps) - 0.5);
      vec4 o = texture(uMove, uv);
      int id = int(o.z + 0.5);
      if (id == 0 || (id >= 9 ? (id - 9) / 4 : id - 1) != k || o.w > m.w) continue;
      vec3 c = texture(uPicture, uv).rgb;
      sum += c * c; n += 1.0;
    }
    if (n > 0.0) frag.rgb = sqrt(mix(frag.rgb * frag.rgb, sum / n, n / float(kTaps)));
  }
  frag.rgb = crisp(frag.rgb, 1.0 - smoothstep(1.0, 4.0, length(m.xy * uSize)));  // (what is smeared has no edges to give back)
})";
constexpr float kShutter = 1.f / 60.f;  // s: a 180 degree shutter at 30 pictures a second, whatever the frame rate (a prior)
}  // namespace

// what moved since the last frame, for the blur: the eye, each car, each near wheel
void Renderer::noteMovement(const Camera& cam, const Mat4& proj, const RaceCar& player, const DrawExtras& ex, double now) {
  Move& m = move_;
  if (!m.on) { m.valid = false; m.at = -1.0; m.cars.clear(); return; }
  const float dt = photo_ ? kShutter : float(now - m.at);
  const V3 fwd = norm(cam.at - cam.eye);
  const Mat4 turn = Mat4::lookAt({0, 0, 0}, cam.at - cam.eye, cam.up);
  // a cut (another camera, a car put back on the track) is not a movement
  m.valid = m.at >= 0.0 && dt > 1e-4f && dt < 0.15f && len(cam.eye - m.eye) < 150.f * dt && dot(fwd, m.fwd) > 0.9f;
  if (photo_) {
    m.valid = true;
    const V3 gone = player.vel() * dt;
    m.eye = held_ == Held::Carried ? cam.eye - gone : cam.eye;
    m.turn = held_ == Held::Turned ? Mat4::lookAt({0, 0, 0}, cam.at - gone - cam.eye, cam.up) : turn;
  }
  m.share = m.valid ? kShutter / dt : 0.f;
  m.inv = inverse(proj * turn);
  m.still = proj * m.turn * Mat4::translate(cam.eye - m.eye);
  std::map<const RaceCar*, Moving> seen;
  m.n = m.wheels = 0;
  struct One { const RaceCar* car; const CarStyle* style; float far; };
  std::vector<One> cars{{&player, &style_, -1.f}};
  for (const auto& o : ex.others) cars.push_back({o.car, o.style ? o.style : &style_, len(o.car->pos() - cam.eye)});
  std::stable_sort(cars.begin(), cars.end(), [](const One& a, const One& b) { return a.far < b.far; });
  auto put = [](float* to, const Mat4& a) { std::copy(a.m, a.m + 16, to); };
  for (const One& c : cars) {
    const Moving is{c.car->pos(), c.car->rot().toMat3()};
    seen[c.car] = is;
    if (m.n == 8 || !m.valid) continue;
    const auto it = m.cars.find(c.car);
    const Moving was = photo_ ? Moving{is.pos - c.car->vel() * dt, is.rot} : it != m.cars.end() && len(it->second.pos - is.pos) < 150.f * dt ? it->second : is;
    const int k = m.n++;
    const V3 rel = is.pos - cam.eye;
    const M3 back = is.rot.transpose();
    const ModelSet& ms = model(*c.style);
    const float cg = -c.car->spec().modelZ(), mid = 0.5f * (c.car->hardpoint(0).x + c.car->hardpoint(2).x);
    const bool open = c.style->body == "formula";
    const float x0 = open ? -2.5f : ms.footMin.x - 0.05f, x1 = open ? 2.75f : ms.footMax.x + 0.05f;
    const float y = open ? 0.95f : std::max(ms.footMax.y, 0.5f * c.style->track + 0.2f) + 0.05f;
    // (soft ground stands above the tyres' feet, which sink in: taken for the car's own it was left sharp under it, in a smeared field)
    bool soft = false;
    for (int i = 0; i < 4; ++i) soft = soft || (c.car->wheel(i).grounded && !sealed(c.car->wheel(i).surface) && c.car->wheel(i).surface != SurfaceType::Rock);
    const V3 lo{x0 + mid, -y, -0.4f - cg}, hi{x1 + mid, y, (open ? 1.15f : 1.8f) - cg};
    // the box ends just over the road the tyres stand on, not at a height on the body: a car leaning on a corner had road in its box, left sharp behind it
    V3 under[4];
    for (int i = 0; i < 4; ++i) {
      const WheelState& w = c.car->wheel(i);
      under[i] = back.mul((w.grounded ? w.contact : w.centre) - is.pos);
      if (!w.grounded) under[i].z -= ms.wheelDims[0];
    }
    const RoadUnder road = roadUnderCar(under, soft ? 0.15f : 0.04f);
    const float rd[4] = {road.at, road.along, road.across, 0.f};
    std::copy(rd, rd + 4, m.road + 4 * k);
    const float ball[4] = {rel.x, rel.y, rel.z, 12.f};
    std::copy(ball, ball + 4, m.ball + 4 * k);
    const float l[4] = {lo.x, lo.y, lo.z, 0.f}, h[4] = {hi.x, hi.y, hi.z, 0.f};
    std::copy(l, l + 4, m.lo + 4 * k);
    std::copy(h, h + 4, m.hi + 4 * k);
    put(m.toCar + 16 * k, Mat4::fromRot(back) * Mat4::translate(rel * -1.f));
    put(m.was + 16 * k, proj * m.turn * Mat4::translate(was.pos - m.eye) * Mat4::fromRot(was.rot));
    put(m.is + 16 * k, proj * turn * Mat4::translate(rel) * Mat4::fromRot(is.rot));
    // the part of the picture its box sweeps, and how far its middle goes
    {
      const float* W = m.was + 16 * k;
      const float* I = m.is + 16 * k;
      auto at = [](const float* a, V3 p, float* xy) {
        const float w = a[3] * p.x + a[7] * p.y + a[11] * p.z + a[15];
        for (int i = 0; i < 2; ++i) xy[i] = 0.5f + 0.5f * (a[i] * p.x + a[4 + i] * p.y + a[8 + i] * p.z + a[12 + i]) / std::max(w, 0.01f);
        return w > 0.1f;
      };
      float now2[2] = {}, was2[2] = {}, box[4] = {1.f, 1.f, 0.f, 0.f};
      const V3 middle = (lo + hi) * 0.5f;
      const bool seenBoth = at(I, middle, now2) && at(W, middle, was2);
      float gx = (now2[0] - was2[0]) * m.share, gy = (now2[1] - was2[1]) * m.share;
      const float g = std::hypot(gx, gy);
      if (g > 0.06f) gx *= 0.06f / g, gy *= 0.06f / g;
      bool front = true;
      for (int i = 0; i < 8; ++i) {
        float p[2];
        front = at(I, {i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z}, p) && front;
        box[0] = std::min(box[0], p[0]); box[1] = std::min(box[1], p[1]);
        box[2] = std::max(box[2], p[0]); box[3] = std::max(box[3], p[1]);
      }
      if (!front) box[0] = box[1] = 0.f, box[2] = box[3] = 1.f;  // (part of it behind the eye)
      const float ex = 0.5f * std::fabs(gx), ey = 0.5f * std::fabs(gy);
      const float reach[4] = {box[0] - ex, box[1] - ey, box[2] + ex, box[3] + ey};
      const float go[4] = {gx, gy, seenBoth && g > 0.0006f ? 1.f : 0.f, 0.f};  // (a pixel or so)
      std::copy(reach, reach + 4, m.reach + 4 * k);
      std::copy(go, go + 4, m.go + 4 * k);
    }
    if (c.far > 40.f || m.wheels != 4 * k) continue;  // (further off a wheel is a few pixels)
    for (int i = 0; i < 4; ++i) {
      const WheelState& w = c.car->wheel(i);
      const V3 hub = back.mul(w.centre - is.pos);
      const float r = i >= 2 && ms.parts.count("tyre_rear") ? ms.parts.at("tyre_rear").mid.z + 0.34f : ms.wheelDims[0] + 0.01f;
      const float half = open ? 0.21f : ms.wheelDims[2] + 0.04f;
      const V3 ax{-std::sin(w.steerAngle), std::cos(w.steerAngle), 0.f};
      const float a[4] = {hub.x, hub.y, hub.z, r}, b[4] = {ax.x, ax.y, ax.z, half};
      std::copy(a, a + 4, m.hub + 4 * m.wheels);
      std::copy(b, b + 4, m.axle + 4 * m.wheels);
      // (past the gap between five spokes it is all one blur)
      m.foot[m.wheels] = (w.grounded && !sealed(w.surface) && w.surface != SurfaceType::Rock ? 0.06f : 0.012f) - (w.grounded ? len(w.centre - w.contact) : r);  // (from the hub, the car's own way up)
      m.spin[m.wheels++] = std::clamp(w.omega * kShutter, -1.2566f, 1.2566f);
    }
  }
  m.cars.swap(seen);
  m.at = now;
  m.eye = cam.eye;
  m.fwd = fwd;
  m.turn = turn;
}

// Shade where things meet: under a barrier's foot, among leaves and seats, at a kerb's side. Each pixel looks at places around
// it in the depth buffer, within 1.4 m, and counts what stands over its surface (McGuire et al. 2012, "Scalable Ambient
// Obscurance"). Half the picture's size, then smoothed along surfaces and laid over the picture. The sun's own light is
// darkened with the sky's (the picture is already made up): so the strength is held back, a prior.
namespace {
// distance ahead in metres, a quarter of the pixels: the shade reads many scattered places, and small is quick
const char* kShadeNearFs = R"(#version 330 core
uniform sampler2DMS uDepth; uniform vec4 uP; out float dist;
// the cars already in the depths (solidFirst), each from the eye's space to its own box, -1 to 1: left out, for they bring their own shade
// (drawContactShadows), and the road beside one was darkened twice
uniform mat4 uBox[8]; uniform int uBoxN; uniform vec2 uHalf;  // (half the size of this picture)
void main() {
  dist = uP.w / (uP.z + texelFetch(uDepth, min(ivec2(gl_FragCoord.xy) * 2, textureSize(uDepth) - 1), 0).r * 2.0 - 1.0);
  if (uBoxN == 0 || dist > 160.0) return;
  vec4 p = vec4((gl_FragCoord.xy / uHalf - 1.0) * dist / uP.xy, -dist, 1.0);
  for (int i = 0; i < uBoxN; ++i) { vec3 q = abs((uBox[i] * p).xyz); if (max(q.x, max(q.y, q.z)) < 1.0) { dist = 1e4; return; } }
}
)";
const char* kShadeFs = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uDepth; uniform vec4 uP; uniform vec2 uSize; uniform int uN;  // P: proj 0, 5, 10, 14; size of the distances
out vec4 frag;
float zAt(ivec2 q) { return -texelFetch(uDepth, clamp(q, ivec2(0), ivec2(uSize) - 1), 0).r; }  // (m: < 0 ahead)
vec3 at(vec2 px) { float z = zAt(ivec2(px)); return vec3((px / uSize * 2.0 - 1.0) * -z / uP.xy, z); }
void main() {
  vec2 px = floor(vUv * uSize) + 0.5;
  vec3 p = at(px);
  float far = -p.z;
  if (far > 160.0) { frag = vec4(1.0, 1.0, 0.0, 1.0); return; }
  vec3 l = p - at(px - vec2(1, 0)), r = at(px + vec2(1, 0)) - p, d = p - at(px - vec2(0, 1)), u = at(px + vec2(0, 1)) - p;
  vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(d.z) < abs(u.z) ? d : u));
  const float R = 1.4;
  float reach = min(R * uP.y * 0.5 * uSize.y / far, 0.16 * uSize.y);
  if (reach < 1.0) { frag = vec4(1.0, far / 160.0, 0.0, 1.0); return; }
  float turn = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), sum = 0.0;
  for (int i = 0; i < uN; ++i) {
    float a = (float(i) + 0.5) / float(uN), th = turn + 6.2831853 * a * 5.0;
    vec3 v = at(px + vec2(cos(th), sin(th)) * reach * (0.06 + 0.94 * a * a)) - p;
    float vv = dot(v, v), f = max(1.0 - vv / (R * R), 0.0);
    sum += f * f * max((dot(v, n) - 0.012 - 0.0015 * far) / sqrt(vv + 0.002), 0.0);
  }
  // (scaled so that the foot of a long wall, which sees half the sky, comes out at a half)
  frag = vec4(clamp(1.0 - 3.6 * sum / float(uN), 0.0, 1.0), far / 160.0, 0.0, 1.0);
})";
const char* kShadeLayFs = R"(#version 330 core
in vec2 vUv; uniform sampler2D uShade; uniform vec2 uSize; uniform float uHard; out vec4 frag;
void main() {
  vec2 mid = textureLod(uShade, vUv, 0.0).rg;
  if (mid.y <= 0.0 || mid.x > 1.5) discard;
  float sum = 0.0, w = 0.0;
  for (int y = -1; y <= 2; ++y) for (int x = -1; x <= 2; ++x) {
    vec2 s = texelFetch(uShade, clamp(ivec2(vUv * uSize - 0.5) + ivec2(x, y), ivec2(0), ivec2(uSize) - 1), 0).rg;
    float k = max(1e-3, 1.0 - abs(s.y - mid.y) / (0.02 * mid.y + 0.0012));
    sum += k * s.x; w += k;
  }
  if (uHard > 1.5) { frag = vec4(vec3(sum / w), 1.0); return; }  // (checks: ES_SHADE_ONLY)
  float s = mix(1.0, sum / w, uHard * (1.0 - smoothstep(0.55, 1.0, mid.y)));
  if (s > 0.985) discard;  // (most of a picture is in the open: its samples are not touched)
  frag = vec4(vec3(s), 1.0);
})";
}  // namespace
// how far off everything drawn so far is, in a picture half the size: for the shade, the lamps' glare and their light in falling snow
void Renderer::drawNear(const Mat4& proj, bool noCars) {
  gStages.mark("shade");
  const int w = (msW_ + 1) / 2, h = (msH_ + 1) / 2;
  if (!shadeProg_) {
    shadeNearProg_ = compile(kMoveVs, kShadeNearFs);
    shadeProg_ = compile(kMoveVs, kShadeFs);
    shadeLayProg_ = compile(kMoveVs, kShadeLayFs);
    glGenFramebuffers(1, &shadeFbo_);
  }
  glActiveTexture(GL_TEXTURE0);
  if (!shadeTex_) {
    glGenTextures(1, &shadeTex_);
    glBindTexture(GL_TEXTURE_2D, shadeTex_);
#if ES_WEB
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, w, h, 0, GL_RG, GL_FLOAT, nullptr);
#else
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16, w, h, 0, GL_RG, GL_UNSIGNED_SHORT, nullptr);
#endif
    for (unsigned k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST);
    for (unsigned k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, shadeFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shadeTex_, 0);
    glGenTextures(1, &shadeNearTex_);
    glBindTexture(GL_TEXTURE_2D, shadeNearTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, nullptr);
    for (unsigned k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST);
    for (unsigned k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &shadeNearFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadeNearFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shadeNearTex_, 0);
  }
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(skyVao_);
  glBindFramebuffer(GL_FRAMEBUFFER, shadeNearFbo_);
  glViewport(0, 0, w, h);
  glUseProgram(shadeNearProg_);
#if ES_WEB
  glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resFbo_);
  glBlitFramebuffer(0, 0, msW_, msH_, 0, 0, msW_, msH_, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_FRAMEBUFFER, shadeNearFbo_);
  glBindTexture(GL_TEXTURE_2D, resTex_[1]);
#else
  glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msDepth_);
#endif
  glUniform1i(glGetUniformLocation(shadeNearProg_, "uDepth"), 0);
  glUniform4f(glGetUniformLocation(shadeNearProg_, "uP"), proj.m[0], proj.m[5], proj.m[10], proj.m[14]);
  const int boxes = noCars ? int(std::min<size_t>(solidBox_.size(), 8)) : 0;
  glUniform1i(glGetUniformLocation(shadeNearProg_, "uBoxN"), boxes);
  glUniform2f(glGetUniformLocation(shadeNearProg_, "uHalf"), 0.5f * float(w), 0.5f * float(h));
  if (boxes > 0) glUniformMatrix4fv(glGetUniformLocation(shadeNearProg_, "uBox"), boxes, GL_FALSE, solidBox_[0].m);
  glDrawArrays(GL_TRIANGLES, 0, 3);
#if !ES_WEB
  glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
#endif
}
void Renderer::drawShade(const Mat4& proj) {
  static const bool off = std::getenv("ES_NO_SHADE") != nullptr;
  if (off || !msFbo_) return;
  const int w = (msW_ + 1) / 2, h = (msH_ + 1) / 2;
  glActiveTexture(GL_TEXTURE0);
  GLint had = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &had);
  drawNear(proj, true);
  gStages.mark("shade look");
  glBindFramebuffer(GL_FRAMEBUFFER, shadeFbo_);
  glUseProgram(shadeProg_);
  glBindTexture(GL_TEXTURE_2D, shadeNearTex_);
  glUniform1i(glGetUniformLocation(shadeProg_, "uDepth"), 0);
  glUniform4f(glGetUniformLocation(shadeProg_, "uP"), proj.m[0], proj.m[5], proj.m[10], proj.m[14]);
  glUniform2f(glGetUniformLocation(shadeProg_, "uSize"), float(w), float(h));
  glUniform1i(glGetUniformLocation(shadeProg_, "uN"), q_.shade);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  gStages.mark("shade lay");
  glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
  glViewport(0, 0, msW_, msH_);
  glUseProgram(shadeLayProg_);
  glBindTexture(GL_TEXTURE_2D, shadeTex_);
  glUniform1i(glGetUniformLocation(shadeLayProg_, "uShade"), 0);
  glUniform2f(glGetUniformLocation(shadeLayProg_, "uSize"), float(w), float(h));
  // (a wood's pictures of leaves and their own occlusion carry much of it already)
  static const bool alone = std::getenv("ES_SHADE_ONLY") != nullptr;
  glUniform1f(glGetUniformLocation(shadeLayProg_, "uHard"), alone ? 2.f : ground_ && ground_->kind() == TrackKind::Rally ? 0.45f : 0.75f);
  if (!alone) glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glDisable(GL_BLEND);
  glBindTexture(GL_TEXTURE_2D, GLuint(had));
  glEnable(GL_DEPTH_TEST);
  glUseProgram(prog_);
}

// the resolved picture onto the screen, through the shutter
void Renderer::drawBlur() {
  gStages.mark("blur");
  if (!moveProg_) {
    moveProg_ = compile(kMoveVs, (std::string(kMoveCommon) + kMoveFs).c_str());
    blurProg_ = compile(kMoveVs, (std::string(kMoveCommon) + kCrisp + kBlurFs).c_str());
    glGenFramebuffers(1, &moveFbo_);
  }
  glActiveTexture(GL_TEXTURE0);
  if (!moveTex_) {
    glGenTextures(1, &moveTex_);
    glBindTexture(GL_TEXTURE_2D, moveTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, msW_, msH_, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, moveFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, moveTex_, 0);
  }
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(skyVao_);
  const Move& m = move_;
  auto give = [&](unsigned p) {
    glUseProgram(p);
    auto U = [&](const char* n) { return glGetUniformLocation(p, n); };
    glUniform1i(U("uPicture"), 0); glUniform1i(U("uDepth"), 1); glUniform1i(U("uMove"), 2);
    glUniform2f(U("uSize"), float(msW_), float(msH_));
    glUniformMatrix4fv(U("uInv"), 1, GL_FALSE, m.inv.m);
    glUniformMatrix4fv(U("uStill"), 1, GL_FALSE, m.still.m);
    glUniform1f(U("uShare"), m.share);
    glUniform1f(U("uCrisp"), msW_ < winW_ ? kCrispness : 0.f);
    glUniform1f(U("uShadeGoes"), photo_ ? 1.f : 0.f);
    glUniform1i(U("uCars"), m.n); glUniform1i(U("uWheels"), m.wheels);
    if (m.n) {
      glUniform4fv(U("uBall"), m.n, m.ball); glUniform4fv(U("uLo"), m.n, m.lo); glUniform4fv(U("uHi"), m.n, m.hi); glUniform4fv(U("uRoad"), m.n, m.road);
      glUniform4fv(U("uReach"), m.n, m.reach); glUniform4fv(U("uGo"), m.n, m.go);
      glUniformMatrix4fv(U("uToCar"), m.n, GL_FALSE, m.toCar);
      glUniformMatrix4fv(U("uWas"), m.n, GL_FALSE, m.was);
      glUniformMatrix4fv(U("uIs"), m.n, GL_FALSE, m.is);
    }
    if (m.wheels) {
      glUniform4fv(U("uHub"), m.wheels, m.hub); glUniform4fv(U("uAxle"), m.wheels, m.axle); glUniform1fv(U("uSpin"), m.wheels, m.spin); glUniform1fv(U("uFoot"), m.wheels, m.foot);
    }
  };
  glBindTexture(GL_TEXTURE_2D, resTex_[0]);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, resTex_[1]);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, moveFbo_);
  glViewport(0, 0, msW_, msH_);
  give(moveProg_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindTexture(GL_TEXTURE_2D, moveTex_);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, winW_, winH_);
  give(blurProg_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glEnable(GL_DEPTH_TEST);
}

// eyes that do not focus, nor quite together: each point spread over a disc, twice, side by side
const char* kDazeFs = R"(#version 330 core
in vec2 vUv; uniform sampler2D uPicture; uniform vec2 uSize; uniform float uK; out vec4 frag;
void main() {
  float r = 0.020 * uK * uSize.y, lod = max(log2(max(r, 1.0) / 2.5), 0.0);
  vec3 sum = vec3(0.0);
  float n = 0.0;
  for (int e = 0; e < 2; ++e) {
    vec2 at = vUv + vec2((float(e) - 0.35) * 0.022 * uK * uK, 0.0);
    float w = e == 0 ? 0.65 : 0.35;
    for (int i = 0; i < 14; ++i) {
      float a = 2.39996 * float(i), d = r * sqrt((float(i) + 0.5) / 14.0);
      vec3 c = textureLod(uPicture, clamp(at + d * vec2(cos(a), sin(a)) / uSize, 0.001, 0.999), lod).rgb;
      sum += w * c * c; n += w;
    }
  }
  frag = vec4(sqrt(sum / n), 1.0);
})";

// A lens open wide: each point off the distance it is focused on spread over a disc (PhotoCamera::spread). Gathered along a spiral from the middle out, a
// sample counting where its own disc reaches here; what lies behind this pixel no more than twice as far as this one's own, so that a sharp edge keeps its
// ground out (after D. Gustafsson, "Bokeh depth of field in a single pass", 2018). Light is added up before the display's curve, so lamps stand as discs.
const char* kFocusFs = R"(#version 330 core
in vec2 vUv; uniform sampler2D uPicture, uDepth; uniform vec2 uSize, uP; uniform float uSpread, uAt; uniform int uTaps; out vec4 frag;
const float kMost = 0.045;  // of the picture's height
float away(vec2 uv) { return uP.y / (uP.x + texture(uDepth, uv).r * 2.0 - 1.0); }
float disc(float d) { return min(uSpread * abs(1.0 - uAt / max(d, 0.05)), kMost) * uSize.y; }
vec3 light(vec2 uv) { vec3 c = texture(uPicture, uv).rgb; c *= c; return c / (1.08 - c); }
void main() {
  float here = away(vUv), own = disc(here), most = min(2.0 * uSpread, kMost) * uSize.y;
  float turn = 6.28318 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  vec3 sum = light(vUv);
  float n = 1.0;
  for (int i = 0; i < uTaps; ++i) {
    float a = turn + 2.39996 * float(i), r = most * sqrt((float(i) + 0.5) / float(uTaps));
    vec2 uv = vUv + r * vec2(cos(a), sin(a)) / uSize;
    float d = away(uv), its = disc(d);
    if (d > here) its = min(its, 2.0 * own);
    sum += mix(sum / n, light(uv), smoothstep(r - 0.5, r + 0.5, its));
    n += 1.0;
  }
  vec3 c = sum / n;
  frag = vec4(sqrt(1.08 * c / (1.0 + c)), 1.0);
})";

void Renderer::drawFocus() {
  gStages.mark("focus");
  if (!dazeTex_) glGenTextures(1, &dazeTex_);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, winW_, winH_);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, resTex_[1]);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, dazeTex_);
  glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, winW_, winH_, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(skyVao_);
  glUseProgram(focusProg_);
  auto U = [&](const char* n) { return glGetUniformLocation(focusProg_, n); };
  glUniform1i(U("uPicture"), 0);
  glUniform1i(U("uDepth"), 1);
  glUniform2f(U("uSize"), float(winW_), float(winH_));
  glUniform2f(U("uP"), depthP_[0], depthP_[1]);
  glUniform1f(U("uSpread"), focusSpread_);
  glUniform1f(U("uAt"), focusAt_);
  glUniform1i(U("uTaps"), focusFine_ ? 600 : 90);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0);
  glEnable(GL_DEPTH_TEST);
}

void Renderer::drawDazed() {
  if (!dazeTex_) glGenTextures(1, &dazeTex_);
  gStages.mark("dazed");
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, winW_, winH_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, dazeTex_);
  glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, winW_, winH_, 0);
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(skyVao_);
  glUseProgram(dazeProg_);
  glUniform1i(glGetUniformLocation(dazeProg_, "uPicture"), 0);
  glUniform2f(glGetUniformLocation(dazeProg_, "uSize"), float(winW_), float(winH_));
  glUniform1f(glGetUniformLocation(dazeProg_, "uK"), dazed_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindTexture(GL_TEXTURE_2D, 0);
  glEnable(GL_DEPTH_TEST);
}

void Renderer::endFrame() {
  static int first = 0;
  if (first < 5) {  // (a refused draw leaves a blank picture and no other sign)
    ++first;
    if (const GLenum e = glGetError()) std::fprintf(stderr, "es-race: OpenGL error 0x%04x in frame %d\n", e, first);
  }
  if (!msFbo_) return;
  glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resFbo_);
  gStages.mark("resolve");
  const bool blur = move_.on && move_.valid;
  glBlitFramebuffer(0, 0, msW_, msH_, 0, 0, msW_, msH_, GL_COLOR_BUFFER_BIT | (blur || focusSpread_ > 0.f ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);  // (depth read straight from its samples: no faster)
  glBindFramebuffer(GL_READ_FRAMEBUFFER, resFbo_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  if (blur) drawBlur();
  else if (msW_ < winW_) {
    static const unsigned prog = compile(kMoveVs, (std::string("#version 330 core\nin vec2 vUv; out vec4 frag;\n") + kCrisp +
                                                   "void main() { frag = vec4(texture(uPicture, vUv).rgb, 1.0); frag.rgb = crisp(frag.rgb, 1.0); }").c_str());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, winW_, winH_);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog, "uPicture"), 0);
    glUniform2f(glGetUniformLocation(prog, "uSize"), float(msW_), float(msH_));
    glUniform1f(glGetUniformLocation(prog, "uCrisp"), kCrispness);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, resTex_[0]);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
  } else glBlitFramebuffer(0, 0, msW_, msH_, 0, 0, winW_, winH_, GL_COLOR_BUFFER_BIT, msW_ == winW_ ? GL_NEAREST : GL_LINEAR);
  if (focusSpread_ > 0.f) drawFocus();
  if (dazed_ > 0.02f) drawDazed();
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, winW_, winH_);
  gFrameTime.end();
  gStages.endFrame();
}

// The shader's layered noise as a texture. Each octave is the last one's lattice turned and scaled by the whole-number
// matrix (2 1; -1 2), so it still repeats every 64 units and the octaves' rows do not line up.
namespace {
unsigned bakeNoise() {
  constexpr int kSize = 2048, kPeriod = 64;
  std::vector<float> lat(size_t(kPeriod) * kPeriod);
  uint32_t seed = 12345u;
  for (float& v : lat) { seed = seed * 1664525u + 1013904223u; v = float(seed >> 8) / float(1u << 24); }
  std::vector<uint16_t> px(size_t(kSize) * kSize);
  auto rows = [&](int from, int to) {
    for (int y = from; y < to; ++y)
      for (int x = 0; x < kSize; ++x) {
        float u = (x + 0.5f) * kPeriod / kSize, v = (y + 0.5f) * kPeriod / kSize, sum = 0.f, a = 0.5f;
        for (int o = 0; o < 4; ++o) {
          const float fu = std::floor(u), fv = std::floor(v);
          float a0 = u - fu, b0 = v - fv;
          a0 = a0 * a0 * (3.f - 2.f * a0); b0 = b0 * b0 * (3.f - 2.f * b0);
          const int i = int(fu) & (kPeriod - 1), j = int(fv) & (kPeriod - 1), i1 = (i + 1) & (kPeriod - 1), j1 = (j + 1) & (kPeriod - 1);
          const float top = lat[j * kPeriod + i] * (1 - a0) + lat[j * kPeriod + i1] * a0, low = lat[j1 * kPeriod + i] * (1 - a0) + lat[j1 * kPeriod + i1] * a0;
          sum += a * (top * (1 - b0) + low * b0);
          const float nu = 2.f * u + v, nv = -u + 2.f * v;
          u = nu; v = nv; a *= 0.5f;
        }
        px[size_t(y) * kSize + x] = uint16_t(std::lround(65535.f * std::clamp(sum / 0.9375f, 0.f, 1.f)));
      }
  };
  std::vector<Worker> work;
  for (int k = 0; k < 4; ++k) work.emplace_back(rows, k * kSize / 4, (k + 1) * kSize / 4);
  for (auto& w : work) w.join();
  unsigned tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
#if ES_WEB  // (no 16-bit whole numbers there)
  std::vector<float> half(px.size());
  for (size_t i = 0; i < px.size(); ++i) half[i] = float(px[i]) / 65535.f;
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, kSize, kSize, 0, GL_RED, GL_FLOAT, half.data());
#else
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, kSize, kSize, 0, GL_RED, GL_UNSIGNED_SHORT, px.data());
#endif
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  // (the ground is seen edge on: without this its patches average out along the view 30 m ahead)
  glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.f);
  glGetError();
  return tex;
}
}  // namespace

// (the cars, the ground, what stands beside the road)
// The ground's is written for one kind of track and one cover at a time: what the others are made of is not in it, taken or not
static std::pair<std::string, std::string> surfaceText(int k, int kind = 0, int cover = 0) {
  // (some compilers count a texture that only a path never taken reads (a browser's did, 14 for the ground where the driver here says 13):
  // so what a program has no use for is another name, from its last declaration on, for one it reads)
  const auto with = [](const char* text, const char* defines, const char* unused = nullptr) {
    std::string s = text;
    s.insert(s.find('\n') + 1, defines);
    static const std::string last = "uniform sampler2D uNoise;\n";
    if (unused) s.insert(s.find(last) + last.size(), unused);
    return s;
  };
  if (k == 0) return {kVs, with(kFs, "#define KEEP\n#define GROUND false\n#define THING (vMat < -1.5)\n#define CAR true\n",
                        "#define uWater uNoise\n#define uRubber uNoise\n#define uStand uNoise\n#define uTex uCarTex\n#define uWorldAlb uCarTex\n#define uWorldNrm uCarTex\n")};
  if (k == 1) return {with(kVs, "#define RUTS\n"), with(kFs, "#define LAND\n#define GROUND (vMat > -0.5)\n#define THING false\n#define CAR false\n",
                        ("#define uCarTex uTex\n#define uWorldTex uTex\n#define uLiveryTex uNoise\n#define uRefl uEnv\n#define uTrackKind " + std::to_string(kind) +
                         "\n#define uCover " + std::to_string(cover) + "\n").c_str())};
  return {with(kVs, "#define BELOW\n"), with(kFs, "#define BELOW\n#define GROUND false\n#define THING (vMat < -1.5)\n#define CAR false\n",
                                             "#define uWater uNoise\n#define uRubber uNoise\n#define uStand uNoise\n#define uTex uWorldTex\n#define uWorldAlb uWorldTex\n#define uWorldNrm uWorldTex\n")};
}

void startShaders(TrackKind kind, Cover cover) {
  const auto start = [](const std::string& vs, const std::string& fs) { startedShaders()[vs + '\1' + fs] = startProgram(vs.c_str(), fs.c_str()); };
  for (int k = 0; k < 3; ++k) { const auto [vs, fs] = surfaceText(k, int(kind), kind == TrackKind::Rally ? int(cover) : 0); start(vs, fs); }
  start(kFoliageVs, kFoliageFs);
  start(kSkyVs, kSkyFs);
  start(kCloudVs, kCloudFs);
  glFlush();
}

// (OpenGL 3.3 and WebGL 2 promise a fragment shader sixteen textures, but a telephone was met that allows thirteen: kMostTextures)
void Renderer::countTextures(unsigned p) const {
      GLint m = 0, used = 0;
      glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &m);
      for (GLint i = 0; i < m; ++i) {
        char name[128]; GLint size = 0; GLenum type = 0;
        glGetActiveUniform(p, GLuint(i), sizeof name, nullptr, &size, &type, name);
        if (!std::strcmp(name, "uShadeMap") || !std::strcmp(name, "uBelowMap")) continue;  // (the vertex shader's, which has sixteen of its own)
        if (type == GL_SAMPLER_2D || type == GL_SAMPLER_CUBE || type == GL_SAMPLER_2D_ARRAY || type == GL_SAMPLER_2D_SHADOW || type == GL_SAMPLER_2D_ARRAY_SHADOW) used += size;
      }
      // (and 224 uniforms of four numbers, which some telephones have and no more)
      int vectors = 0;
      for (GLint i = 0; i < m; ++i) {
        char name[128]; GLint size = 0; GLenum type = 0;
        glGetActiveUniform(p, GLuint(i), sizeof name, nullptr, &size, &type, name);
        vectors += size * (type == GL_FLOAT_MAT4 ? 4 : type == GL_FLOAT_MAT3 ? 3 : 1);
        if (std::getenv("ES_SAMPLERS") && (size > 3 || type == GL_SAMPLER_2D || type == GL_SAMPLER_2D_SHADOW || type == GL_SAMPLER_2D_ARRAY || type == GL_SAMPLER_CUBE || type == GL_SAMPLER_3D)) std::fprintf(stderr, "  %s %d\n", name, size);
      }
      if (std::getenv("ES_SAMPLERS")) std::fprintf(stderr, "shader: %d uniforms of four numbers, vertex and fragment together\n", vectors);
      static const bool say = std::getenv("ES_SAMPLERS") != nullptr;
      if (used > kMostTextures || say) std::fprintf(stderr, "shader: the %s program reads %d textures (some telephones allow 13)\n", p == prog_ ? "cars'" : p == sceneProg_ ? "scenery's" : "ground's", used);
}

// each of a program's uniforms, there and in the main one
void Renderer::shareUniforms(unsigned own, std::vector<SharedUniform>& into) {
  std::vector<SharedUniform>* shared = &into;
  countTextures(own);
    GLint n = 0;
    glGetProgramiv(own, GL_ACTIVE_UNIFORMS, &n);
    for (GLint i = 0; i < n; ++i) {
      char name[128]; GLint size = 0; GLenum type = 0;
      glGetActiveUniform(own, GLuint(i), sizeof name, nullptr, &size, &type, name);
      std::string base = name;
      if (const size_t b = base.find('['); b != std::string::npos) base.resize(b);
      for (GLint k = 0; k < size; ++k) {
        const std::string one = size > 1 ? base + "[" + std::to_string(k) + "]" : base;
        const GLint to = glGetUniformLocation(own, one.c_str());
        const GLint from = glGetUniformLocation(prog_, one.c_str());
        if (one == "uRuts" || one == "uRutsAt") {  // (setRuts)
          glUseProgram(own);
          if (one == "uRuts") glUniform1i(to, kRutUnit);
          continue;
        }
        if (one.rfind("uBelowM", 0) == 0 || one == "uBelowBox" || one == "uBelowLit") continue;  // (setBelow)
        // (textures only the ground reads: kept in the cars' program too they would be more than some telephones allow one)
        static const std::pair<const char*, GLint> unitOf[] = {{"uStand", 16}, {"uTex", 0}, {"uWorldAlb", 12}, {"uWorldNrm", 14}, {"uWater", 7}, {"uRubber", 8}};
        if (const auto it = std::find_if(std::begin(unitOf), std::end(unitOf), [&](const auto& o) { return one == o.first; }); it != std::end(unitOf) && from < 0) {
          glUseProgram(own);
          glUniform1i(to, it->second);
          continue;
        }
        if (to >= 0 && from < 0) std::fprintf(stderr, "shader: %s is not kept (KEEP in kFs)\n", one.c_str());
        if (type == GL_FLOAT_MAT3) continue;  // (uBodyR, for the drops on the car's windows: nothing drawn with these has any)
        if (to >= 0 && from >= 0) shared->push_back({type, from, to});
      }
    }
}

// the ground's program for this track: made when first wanted, and kept
bool Renderer::groundFor(const Track& t) {
  const int kind = int(t.kind()), cover = t.kind() == TrackKind::Rally ? int(t.cover()) : 0;
  Ground& g = grounds_[{kind, cover}];
  if (!g.prog) {
    const auto [vs, fs] = surfaceText(1, kind, cover);
    g.prog = compile(vs.c_str(), fs.c_str());
    if (!g.prog) return false;
    shareUniforms(g.prog, g.uniforms);
  }
  groundProg_ = g.prog;
  groundUniforms_ = g.uniforms;
  return true;
}

bool Renderer::init(const Track& t, const CarStyle& style, const LaidOut* laid) {
  style_ = style;
  // One text, three programs: what the ground is made of, the cars, and what stands beside the road. A graphics processor sets aside
  // room for the hungriest path through a program, taken or not: in one, every line added to the road slowed the cars.
  {
    const auto made = [](int k) { const auto [vs, fs] = surfaceText(k); return compile(vs.c_str(), fs.c_str()); };
    prog_ = made(0); sceneProg_ = made(2);
    if (!prog_ || !sceneProg_) return false;
    gUniforms.of = prog_;
    countTextures(prog_);
    shareUniforms(sceneProg_, sceneUniforms_);
    if (!groundFor(t)) return false;
  }
  loaded("surface shaders");
  noiseTex_ = bakeNoise();
  loaded("noise");
  skyProg_ = compile(kSkyVs, kSkyFs);
  cloudProg_ = compile(kCloudVs, kCloudFs);
  dazeProg_ = compile(kMoveVs, kDazeFs);
  focusProg_ = compile(kMoveVs, kFocusFs);
  starProg_ = compile(kStarVs, kStarFs);
  stars_ = loadStars(assetDir() + "/stars.txt");
  if (stars_.empty()) std::fprintf(stderr, "es-race: stars.txt not loaded; no stars\n");
  if (!prog_ || !skyProg_) return false;
  uMvp_ = glGetUniformLocation(prog_, "uMvp");
  uModel_ = glGetUniformLocation(prog_, "uModel");
  uNoiseLoc_ = glGetUniformLocation(prog_, "uNoise");
  uDentN_ = glGetUniformLocation(prog_, "uDentN");
  uDentA_ = glGetUniformLocation(prog_, "uDentA");
  uDentB_ = glGetUniformLocation(prog_, "uDentB");
  uTint_ = glGetUniformLocation(prog_, "uTint");
  uEye_ = glGetUniformLocation(prog_, "uEye");
  uAlpha_ = glGetUniformLocation(prog_, "uAlpha");
  uPaint_ = glGetUniformLocation(prog_, "uPaint");
  uLivery_ = glGetUniformLocation(prog_, "uLivery");
  uGlove_ = glGetUniformLocation(prog_, "uGlove");
  uBand_ = glGetUniformLocation(prog_, "uBand");
  uBandCol_ = glGetUniformLocation(prog_, "uBandCol");
  uLiveryPart_ = glGetUniformLocation(prog_, "uLiveryPart");
  uLiveryTex_ = glGetUniformLocation(prog_, "uLiveryTex");
  uBandTop_ = glGetUniformLocation(prog_, "uBandTop");
  uStrip_ = glGetUniformLocation(prog_, "uStrip");
  uUnder_ = glGetUniformLocation(prog_, "uUnder");
  uSoil_ = glGetUniformLocation(prog_, "uSoil");
  uGrime_ = glGetUniformLocation(prog_, "uGrime");
  uTide_ = glGetUniformLocation(prog_, "uTide");
  uDrops_ = glGetUniformLocation(prog_, "uDrops");
  uGone_ = glGetUniformLocation(prog_, "uGone");
  uCrack_ = glGetUniformLocation(prog_, "uCrack");
  uCrackN_ = glGetUniformLocation(prog_, "uCrackN");
  uGrit_ = glGetUniformLocation(prog_, "uGrit");
  uKeepShade_ = glGetUniformLocation(prog_, "uKeepShade");
  if (!loadGlyphSheet(assetDir() + "/textures", glyphs_)) std::fprintf(stderr, "es-race: livery.png not loaded; no numbers\n");
  {
    TextureArray s;
    std::string why;
    if (loadTextureArray(assetDir() + "/textures", {"signs"}, s, &why)) {
      glGenTextures(1, &signTex_);
      glBindTexture(GL_TEXTURE_2D, signTex_);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, s.size, s.size, 0, GL_RGBA, GL_UNSIGNED_BYTE, s.rgba.data());
      glGenerateMipmap(GL_TEXTURE_2D);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);  // (smaller, the pictures would run together)
      glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.f);
      glGetError();
      glBindTexture(GL_TEXTURE_2D, 0);
    } else {
      std::fprintf(stderr, "es-race: signs not loaded (%s)\n", why.c_str());
    }
  }
  uWheel_ = glGetUniformLocation(prog_, "uWheel");
  uTyrePaint_ = glGetUniformLocation(prog_, "uTyrePaint");
  uLamps_ = glGetUniformLocation(prog_, "uLamps");
  uPlateMid_ = glGetUniformLocation(prog_, "uPlateMid");
  uFog_ = glGetUniformLocation(prog_, "uFog");
  uSkyInvVp_ = glGetUniformLocation(skyProg_, "uInvVp");
  uSkyTime_ = glGetUniformLocation(skyProg_, "uTime");
  uSkyLinear_ = glGetUniformLocation(skyProg_, "uLinear");
  uEnvLoc_ = glGetUniformLocation(prog_, "uEnv");
  uShLoc_ = glGetUniformLocation(prog_, "uSH");
  glGenVertexArrays(1, &skyVao_);
  uLightVp_ = glGetUniformLocation(prog_, "uLightVp");
  uUnlit_ = glGetUniformLocation(prog_, "uUnlit");
  uTexLoc_ = glGetUniformLocation(prog_, "uTex");
  uShadowLoc_ = glGetUniformLocation(prog_, "uShadow");
  uCarTexLoc_ = glGetUniformLocation(prog_, "uCarTex");
  uWorldTexLoc_ = glGetUniformLocation(prog_, "uWorldTex");
  uWorldAlbLoc_ = glGetUniformLocation(prog_, "uWorldAlb");
  uWorldNrmLoc_ = glGetUniformLocation(prog_, "uWorldNrm");
  uTrackKindLoc_ = glGetUniformLocation(prog_, "uTrackKind");
  foliageProg_ = compile(kFoliageVs, kFoliageFs);
  foliageFirstProg_ = compile(kFoliageVs, kFoliageFirstFs);
  foliageDepthProg_ = compile(kFoliageDepthVs, kFoliageDepthFs);
  if (foliageProg_) {
    uFolVp_ = glGetUniformLocation(foliageProg_, "uVp");
    uFolTex_ = glGetUniformLocation(foliageProg_, "uFoliageTex");
    uFolBarkTex_ = glGetUniformLocation(foliageProg_, "uWorldAlb");
    uFolClock_ = glGetUniformLocation(foliageProg_, "uClock");
  }
  if (foliageDepthProg_) {
    uFolDepthVp_ = glGetUniformLocation(foliageDepthProg_, "uVp");
    uFolDepthTex_ = glGetUniformLocation(foliageDepthProg_, "uFoliageTex");
  }
  depthProg_ = compile(kDepthVs, kDepthFs);
  solidProg_ = compile(kSolidVs, kDepthFs);
  sceneDepthProg_ = compile(kSceneDepthVs, kSceneDepthFs);
  uSceneDepthMvp_ = glGetUniformLocation(sceneDepthProg_, "uMvp");
  uSceneDrop_ = glGetUniformLocation(sceneDepthProg_, "uDrop");
  uShadowNearLoc_ = glGetUniformLocation(prog_, "uShadowNear");
  uShadowFarLoc_ = glGetUniformLocation(prog_, "uShadowFar");
  uLightVpNear_ = glGetUniformLocation(prog_, "uLightVpNear");
  uNearAt_ = glGetUniformLocation(prog_, "uNearAt");
  uLightVpFar_ = glGetUniformLocation(prog_, "uLightVpFar");
  uSceneBias_ = glGetUniformLocation(prog_, "uSceneBias");
  shadowProg_ = compile(kShadowVs, kShadowFs);
  {
    const std::string fs(kFoliageFs);
    debrisProg_ = compile(kDebrisVs, (fs.substr(0, fs.find("void main()")) + kDebrisMain).c_str());
  }
  rainProg_ = compile(kRainVs, kRainFs);
  snowProg_ = compile(kSnowVs, kSnowFs);
  veilProg_ = compile(kVeilVs, kVeilFs);
  dustProg_ = compile(kDustVs, kDustFs);
  glGenVertexArrays(1, &dustVao_);
  glGenBuffers(1, &dustVbo_);
  glBindVertexArray(dustVao_);
  glBindBuffer(GL_ARRAY_BUFFER, dustVbo_);
  glBufferData(GL_ARRAY_BUFFER, DustPlume::kCapacity * 8 * sizeof(float), nullptr, GL_STREAM_DRAW);
  for (int a = 0; a < 2; ++a) {
    glVertexAttribPointer(GLuint(a), 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(size_t(a) * 4 * sizeof(float)));
    glEnableVertexAttribArray(GLuint(a));
    glVertexAttribDivisor(GLuint(a), 1);
  }
  sparkProg_ = compile(kSparkVs, kSparkFs);
  guideProg_ = compile(kGuideVs, kGuideFs);
  glGenVertexArrays(1, &sparkVao_);
  glGenBuffers(1, &sparkVbo_);
  glBindVertexArray(sparkVao_);
  glBindBuffer(GL_ARRAY_BUFFER, sparkVbo_);
  glBufferData(GL_ARRAY_BUFFER, Sparks::kCapacity * 7 * sizeof(float), nullptr, GL_STREAM_DRAW);
  for (int k = 0; k < 3; ++k) {
    glEnableVertexAttribArray(GLuint(k));
    glVertexAttribPointer(GLuint(k), k == 2 ? 1 : 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(uintptr_t(k * 3 * sizeof(float))));
    glVertexAttribDivisor(GLuint(k), 1);
  }
  glareProg_ = compile(kGlareVs, kGlareFs);
  glGenVertexArrays(1, &glareVao_);
  glGenBuffers(1, &glareVbo_);
  glBindVertexArray(glareVao_);
  glBindBuffer(GL_ARRAY_BUFFER, glareVbo_);
  glBufferData(GL_ARRAY_BUFFER, 64 * 7 * sizeof(float), nullptr, GL_STREAM_DRAW);
  for (int k = 0; k < 2; ++k) {
    glEnableVertexAttribArray(GLuint(k));
    glVertexAttribPointer(GLuint(k), k ? 3 : 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(uintptr_t(k * 4 * sizeof(float))));
    glVertexAttribDivisor(GLuint(k), 1);
  }
  crumbProg_ = compile(kCrumbVs, kCrumbFs);
  glGenVertexArrays(1, &crumbVao_);
  glGenBuffers(1, &crumbVbo_);
  glBindVertexArray(crumbVao_);
  glBindBuffer(GL_ARRAY_BUFFER, crumbVbo_);
  glBufferData(GL_ARRAY_BUFFER, GlassCrumbs::kCapacity * 4 * sizeof(float), nullptr, GL_STREAM_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
  glVertexAttribDivisor(0, 1);
  glGenVertexArrays(1, &debrisVao_);
  glGenBuffers(1, &debrisVbo_);
  glBindVertexArray(debrisVao_);
  glBindBuffer(GL_ARRAY_BUFFER, debrisVbo_);
  glBufferData(GL_ARRAY_BUFFER, (Debris::kCapacity + Strewn::kCapacity) * 11 * sizeof(float), nullptr, GL_STREAM_DRAW);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)0);
  glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(3 * sizeof(float)));
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(4 * sizeof(float)));
  glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(5 * sizeof(float)));
  glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(6 * sizeof(float)));
  glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(7 * sizeof(float)));
  glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(8 * sizeof(float)));
  for (int a = 0; a < 7; ++a) { glEnableVertexAttribArray(a); glVertexAttribDivisor(GLuint(a), 1); }
  glBindVertexArray(0);
  uShadowVp_ = glGetUniformLocation(shadowProg_, "uVp");
  glGenVertexArrays(1, &shadowVao_);
  glGenBuffers(1, &shadowVbo_);
  glBindVertexArray(shadowVao_);
  glBindBuffer(GL_ARRAY_BUFFER, shadowVbo_);
  glBufferData(GL_ARRAY_BUFFER, 6 * 6 * 10 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(5 * sizeof(float)));
  glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
  for (int a = 0; a < 4; ++a) glEnableVertexAttribArray(a);
  glBindVertexArray(0);
  if (!depthProg_) return false;
  uDepthMvp_ = glGetUniformLocation(depthProg_, "uMvp");
  glVertexAttrib1f(5, 1.f);
  loaded("other shaders, signs");
  makeTextures();
  loaded("textures");
  initFoliage();
  loaded("plants' textures");
  cube_ = upload(cubeVerts());
  wheel_ = upload(wheelVerts());
  setTrack(t, laid);
  loaded("the circuit's last");
  setCar(style);
  loaded("the car");
  return true;
}

// the circuit's meshes: tarmac and verges, the ground, marker posts, scenery
// (rebuilt when the menu changes circuit)
// a kind of circuit not met before wants a program of its own for the ground: started ahead, for the driver to make while the rest is worked out
void Renderer::expect(TrackKind kind, Cover cover) {
  const int k = int(kind), c = kind == TrackKind::Rally ? int(cover) : 0;
  if (const auto it = grounds_.find({k, c}); it != grounds_.end() && it->second.prog) return;
  const auto [vs, fs] = surfaceText(1, k, c);
  if (Started& b = startedShaders()[vs + '\1' + fs]; !b.program) b = startProgram(vs.c_str(), fs.c_str());
  glFlush();
}

void Renderer::setTrack(const Track& t, const LaidOut* laid) {
  // what is only worked out goes through here, so that the window can be kept alive meanwhile (no GL in it)
  const auto worked = [&](const std::function<void()>& f) { if (meanwhile) meanwhile(f); else f(); };
  trackKind_ = int(t.kind());
  roadHalf_ = t.tarmacHalf();
  outer_ = t.outerSide();
  apron_[0] = t.pavedHalf(outer_) - roadHalf_;
  apron_[1] = t.pavedHalf(-outer_) - roadHalf_;
  groundFor(t);
  near_.valid = far_.valid = false;
  reflReady_ = false;
  tapesOf_ = nullptr;
  for (Mesh* m : {&track_, &posts_, &scenery_, &hiders_, &reflScenery_, &verge_}) {
    if (m->vbo) glDeleteBuffers(1, &m->vbo);
    if (m->vao) glDeleteVertexArrays(1, &m->vao);
    *m = {};
  }
  std::vector<float> v;
  worked([&]() {
  terrain_ = laid ? std::make_unique<Terrain>(laid->ground) : std::make_unique<Terrain>(t);

  // track: each strip's rows become quads coloured by surface
  const auto& strips = t.meshStrips();
  for (size_t si = 0; si < strips.size(); ++si) {
    const auto& st = strips[si];
    const size_t rows = st.type.size();
    sideBySide(rows > 0 ? rows - 1 : 0, v, [&](size_t from, size_t to, std::vector<float>& v) {
    for (size_t r = from; r < to; ++r) {
      const V3 col = surfaceColour(st.type[r], int(r));
      const V3 a = st.pos[2 * r], b = st.pos[2 * r + 1], c = st.pos[2 * r + 3], d = st.pos[2 * r + 2];
      // (a trap's corners are cut in the shader, finer than these lengths: its whole rectangle goes as gravel)
      const float midLat = 0.25f * (st.lat[2 * r] + st.lat[2 * r + 1] + st.lat[2 * r + 2] + st.lat[2 * r + 3]);
      const bool trap = t.kind() == TrackKind::Circuit && std::fabs(midLat) > t.tarmacHalf() + Track::kKerbWidth && t.trapEnd(0.5f * (st.s[2 * r] + st.s[2 * r + 2]), midLat) > 0.f;
      const float mat = trap ? 2.f : surfaceMaterial(st.type[r]);
      auto tone = [&](size_t k) { return trap ? V3{t.trapEnd(st.s[k], midLat), t.runoff() - Track::kTrapFoot, 0.f} : col; };
      const size_t ia = 2 * r, ib = 2 * r + 1, ic = 2 * r + 3, id = 2 * r + 2;
      // (a stage's ground is one material, told where its road ends here, how deep a ditch it has and
      // its ruts)
      const bool stage = t.kind() == TrackKind::Rally;
      const float sd = st.lat[ia] + st.lat[ib];
      // (at each corner, so that one runs into the next)
      auto here = [&](V3 q, size_t k) { return std::fabs(st.lat[k]) < t.tarmacHalf() + 4.f ? t.query(q.x, q.y).type : SurfaceType::Dirt; };
      auto P = [&](V3 q, size_t k) {
        const V3 how{stage ? t.roadEdge(st.s[k], sd) : 0.f, !stage ? 0.f : !t.trail() ? t.ditch(st.s[k], sd) : here(q, k) == SurfaceType::Sand ? 1.f : here(q, k) == SurfaceType::Mud ? -1.f : 0.f, !stage ? 0.f : t.cover() == Cover::Tarmac ? t.dragged(st.s[k], sd) : t.trail() && here(q, k) == SurfaceType::Rock ? -1.f : t.rutShare(st.s[k])};
        push(v, q, st.nrm[k], stage ? how : tone(k), st.s[k], st.lat[k], stage ? 9.f : mat);
      };
      P(a, ia); P(b, ib); P(c, ic);
      P(a, ia); P(c, ic); P(d, id);
      if (st.wall != 0 && stage) {
        // the strip's edge goes on down to the ground beyond, which is drawn lower (Terrain::drawnNode)
        const size_t k0 = st.wall < 0 ? ia : ib, k1 = st.wall < 0 ? id : ic, j0 = st.wall < 0 ? ib : ia, j1 = st.wall < 0 ? ic : id;
        auto foot = [&](size_t k, size_t in) {
          const V3 out = norm(V3{st.pos[k].x - st.pos[in].x, st.pos[k].y - st.pos[in].y, 0.f});
          V3 q = st.pos[k] + out * 1.5f;
          q.z = std::min(terrain_->drawn(q.x, q.y) - 0.05f, st.pos[k].z);
          return q;
        };
        const V3 f0 = foot(k0, j0), f1 = foot(k1, j1);
        if (st.wall < 0) { P(f0, k0); P(a, k0); P(d, k1); P(f0, k0); P(d, k1); P(f1, k1); }
        else { P(b, k0); P(f0, k0); P(f1, k1); P(b, k0); P(f1, k1); P(c, k1); }
      }
      // a tyre barrier along the outer edge of the run-off (where the physics wall is)
      if (st.wall != 0 && t.kind() != TrackKind::Rally) {  // (a stage: the trees stop a car)
        const bool first = st.wall < 0;
        const V3 e0 = first ? a : b, e1 = first ? d : c;
        const V3 i0 = first ? b : a, i1 = first ? c : d;
        const V3 out = norm(V3{e0.x - i0.x, e0.y - i0.y, 0});
        const V3 outNext = norm(V3{e1.x - i1.x, e1.y - i1.y, 0});  // (the next length's, so their ends meet)
        const bool street = t.kind() == TrackKind::Street;
        const bool top = t.barrier(first ? -1.f : 1.f) < t.runoff(first ? -1.f : 1.f);  // (a speedway's, up on its banking: on the strip's edge)
        const float gap = top ? 0.f : t.barrier() - t.runoff();
        if (!top && !street) {
          // the ground goes on to the wall's foot (and under it), at the height it is driven at
          const float d = first ? -1.f : 1.f, on = gap + 0.3f;
          auto onGround = [&](V3 q) { q.z = t.query(q.x, q.y).height; return q; };
          const V3 g0 = onGround(e0 + out * on), g1 = onGround(e1 + outNext * on);
          const size_t k0 = first ? ia : ib, k1 = first ? id : ic;
          push(v, e0, st.nrm[k0], tone(k0), st.s[k0], st.lat[k0], mat); push(v, e1, st.nrm[k1], tone(k1), st.s[k1], st.lat[k1], mat); push(v, g1, st.nrm[k1], tone(k1), st.s[k1], st.lat[k1] + d * on, mat);
          push(v, e0, st.nrm[k0], tone(k0), st.s[k0], st.lat[k0], mat); push(v, g1, st.nrm[k1], tone(k1), st.s[k1], st.lat[k1] + d * on, mat); push(v, g0, st.nrm[k0], tone(k0), st.s[k0], st.lat[k0] + d * on, mat);
        }
        const V3 p0 = e0 + out * gap, p1 = e1 + outNext * gap, up{0, 0, street ? 1.1f : 0.9f};
        // a circuit's barrier is painted red and white; a street's concrete blocks
        const V3 bc = street ? ((r / 2) % 2 ? V3{0.62f, 0.62f, 0.60f} : V3{0.70f, 0.70f, 0.68f})
                             : ((r / 2) % 2) ? V3{0.46f, 0.085f, 0.068f} : V3{0.76f, 0.75f, 0.72f};
        const V3 wall = top ? V3{0.74f, 0.74f, 0.72f} : bc;  // (a speedway's painted white)
        // a quad with texture coordinates (metres along the track, and up or
        // across) and a surface material: 6 wall, 7 tyres, 8 belt
        const float s0 = st.s[first ? ia : ib], s1 = st.s[first ? id : ic];
        auto quadM = [&](V3 q0, V3 q1, V3 q2, V3 q3, V3 nn, V3 col, float w0, float w1, float m) {
          push(v, q0, nn, col, s0, w0, m); push(v, q1, nn, col, s1, w0, m); push(v, q2, nn, col, s1, w1, m);
          push(v, q0, nn, col, s0, w0, m); push(v, q2, nn, col, s1, w1, m); push(v, q3, nn, col, s0, w1, m);
        };
        if (street) {
          // 3D New Jersey concrete barrier profile: vertical toe, 55-deg slope, slight-batter upper wall
          const V3 z1{0, 0, 0.12f}, z2{0, 0, 0.36f}, z3{0, 0, 1.08f};
          const V3 o1 = out * 0.16f, o2 = out * 0.24f, o3 = out * 0.52f;
          const V3 nSlope = norm(-out * 0.24f + V3{0, 0, 0.16f});
          const V3 nUpper = norm(-out * 0.72f + V3{0, 0, 0.08f});
          quadM(p0, p1, p1 + z1, p0 + z1, -out, bc, 0.0f, 0.12f, 6);
          quadM(p0 + z1, p1 + z1, p1 + o1 + z2, p0 + o1 + z2, nSlope, bc, 0.12f, 0.36f, 6);
          quadM(p0 + o1 + z2, p1 + o1 + z2, p1 + o2 + z3, p0 + o2 + z3, nUpper, bc, 0.36f, 1.08f, 6);
          quadM(p0 + o2 + z3, p1 + o2 + z3, p1 + o3 + z3, p0 + o3 + z3, {0, 0, 1}, bc, 1.08f, 1.08f, 6);
          const V3 q0 = p0 + o3, q1 = p1 + o3;
          push(v, q1, out, bc * 0.6f, s1, 0.f, 6); push(v, q0, out, bc * 0.6f, s0, 0.f, 6); push(v, q0 + z3, out, bc * 0.6f, s0, 1.08f, 6);
          push(v, q1, out, bc * 0.6f, s1, 0.f, 6); push(v, q0 + z3, out, bc * 0.6f, s0, 1.08f, 6); push(v, q1 + z3, out, bc * 0.6f, s1, 1.08f, 6);
          // the pavement behind the wall: 5 m of paving slabs, a kerb's height up
          const V3 lift{0, 0, 0.12f};
          quadM(p0 + o3 + lift, p1 + o3 + lift, p1 + out * 5.5f + lift, p0 + out * 5.5f + lift, {0, 0, 1},
                {0.42f, 0.41f, 0.39f}, 0.f, 5.f, 2);
        } else if (!top) {
          // separate blocks, each 4 m (two of these lengths), as a crane left them: a few cm out of line and level with their neighbours, with a
          // gap between; a foot, a slope and a steep face, as such blocks are cast (how far out, and the profile's sizes: priors)
          const int block = int(r / 2), half_ = int(r % 2);
          auto rnd = [&](int k) { uint32_t h = uint32_t(block * 7 + k) * 2654435761u + uint32_t(si) * 40503u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return float(h & 0xffffu) / 65535.f; };
          const V3 dir = norm(p1 - p0);
          auto place = [&](V3 q, float u) {  // u: along the block
            return q + out * (0.055f * (rnd(1) * (1.f - u) + rnd(2) * u)) + V3{0, 0, 0.035f * (rnd(3) * (1.f - u) + rnd(4) * u - 0.7f)};
          };
          const V3 b0 = place(p0 + dir * (half_ == 0 ? 0.02f : 0.f), 0.5f * float(half_)), b1 = place(p1 - dir * (half_ == 1 ? 0.02f : 0.f), 0.5f * float(half_ + 1));
          struct Cut { float in, z; };
          static const Cut cut[] = {{0.f, -0.25f}, {0.f, 0.08f}, {0.10f, 0.30f}, {0.15f, 0.86f}, {0.18f, 0.90f}, {0.32f, 0.90f}, {0.35f, 0.86f}, {0.40f, 0.30f}, {0.50f, 0.08f}, {0.50f, -0.9f}};
          constexpr int kCuts = int(sizeof(cut) / sizeof(cut[0]));
          for (int k = 0; k + 1 < kCuts; ++k) {
            const V3 u0 = out * cut[k].in + V3{0, 0, cut[k].z}, u1 = out * cut[k + 1].in + V3{0, 0, cut[k + 1].z};
            const V3 nn = norm(out * -(cut[k + 1].z - cut[k].z) + V3{0, 0, cut[k + 1].in - cut[k].in});
            quadM(b0 + u0, b1 + u0, b1 + u1, b0 + u1, nn, wall, std::max(cut[k].z, 0.f), std::max(cut[k + 1].z, 0.f), 6);
          }
          // its end faces, seen through the gaps and where it stands proud of the next
          const V3 e = half_ == 0 ? b0 : b1, en = half_ == 0 ? -dir : dir;
          const float es = half_ == 0 ? s0 : s1;
          for (int k = 0; k + 1 < kCuts / 2; ++k) {
            const Cut &a0 = cut[k], &a1 = cut[k + 1], &c1 = cut[kCuts - 2 - k], &c0 = cut[kCuts - 1 - k];
            const V3 q[4] = {e + out * a0.in + V3{0, 0, a0.z}, e + out * c0.in + V3{0, 0, std::max(c0.z, -0.25f)}, e + out * c1.in + V3{0, 0, c1.z}, e + out * a1.in + V3{0, 0, a1.z}};
            for (int t3 : {0, 1, 2, 0, 2, 3}) push(v, q[t3], en, wall * 0.7f, es, std::max(q[t3].z - e.z, 0.f), 6);
          }
        } else {
          quadM(p0, p1, p1 + up, p0 + up, -out, wall, 0.f, 0.9f, 6);
          // back face half a metre behind the front (no z-fighting), down past
          // the ground's edge
          const V3 foot{0, 0, -0.9f};
          const V3 q0 = p0 + out * 0.5f + foot, q1 = p1 + out * 0.5f + foot, up2 = up - foot;
          push(v, q1, out, wall * 0.6f, s1, 0.f, 6); push(v, q0, out, wall * 0.6f, s0, 0.f, 6); push(v, q0 + up2, out, wall * 0.6f, s0, 0.9f, 6);
          push(v, q1, out, wall * 0.6f, s1, 0.f, 6); push(v, q0 + up2, out, wall * 0.6f, s0, 0.9f, 6); push(v, q1 + up2, out, wall * 0.6f, s1, 0.9f, 6);
          quadM(p0 + up, p1 + up, p1 + up + out * 0.5f, p0 + up + out * 0.5f, {0, 0, 1}, wall, 0.9f, 0.9f, 6);
        }
        // a tyre wall in front of it on the outside of the gravel corners: stacks of
        // tyres, some painted (the shader draws them round)
        const V3 mid = (e0 + e1) * 0.5f + out * 1.2f;
        if (t.query(mid.x, mid.y).tyres) {
          const float face = t.barrier() - Track::kTyreDepth - t.runoff();  // in front of the run-off's edge
          const V3 f0 = e0 + out * face, f1 = e1 + outNext * face, z{0, 0, 1};
          const V3 rubber{0.05f, 0.05f, 0.055f};
          V3 r0 = f0 + out * 0.04f, r1 = f1 + outNext * 0.04f;
          // standing on the ground, which falls away from the run-off's edge
          r0.z = std::min(r0.z, terrain_->height(r0.x, r0.y)); r1.z = std::min(r1.z, terrain_->height(r1.x, r1.y));
          quadM(r0, r1, r1 + z * 1.05f, r0 + z * 1.05f, -out, rubber, 0.f, 1.05f, 7);
          // the top: across from the front of the stacks (0) to the wall
          quadM(r0 + z * 1.05f, r1 + z * 1.05f, V3{p1.x, p1.y, r1.z + 1.05f}, V3{p0.x, p0.y, r0.z + 1.05f}, z, rubber * 1.6f, 0.f, len(p0 - r0), 7);
        }
      }
    }
    });
  }
  // terrain: the shared ground grid (sim/Terrain)
  {
    const Terrain& g = *terrain_;
    const bool stage = t.kind() == TrackKind::Rally;
    auto P = [&](int i, int j) {
      const float x = g.x0() + i * g.cell(), y = g.y0() + j * g.cell();
      return V3{x, y, g.drawnNode(i, j)};
    };
    sideBySide(size_t(g.ny()), v, [&](size_t from, size_t to, std::vector<float>& v) {
    for (int j = int(from); j < int(to); ++j)
      for (int i = 0; i < g.nx(); ++i) {
        const V3 a = P(i, j), b = P(i + 1, j), c = P(i + 1, j + 1), d = P(i, j + 1);
        const V3 n = norm(cross(b - a, d - a));
        const float shade = 0.9f + 0.1f * float((i * 7 + j * 13) % 5) / 4.f;
        // (a town: paved as far as its blocks stand, 1 there, 0 from 60 m on)
        const bool town = t.kind() == TrackKind::Street;
        // (a circuit: its own turf, and from kCountryFrom on the fields')
        auto fields = [&](V3 q) {
          const float far = std::clamp((std::fabs(t.query(q.x, q.y).lateral) - kCountryFrom + 40.f) / 40.f, 0.f, 1.f);
          const Field land = fieldAt(q.x, q.y);
          return V3{1, 1, 1} + (cropTint(land) - V3{1, 1, 1}) * (land.crop == Crop::Wood ? 1.f : far);
        };
        auto colAt = [&](V3 q) {
          return town ? V3{std::clamp((60.f - std::fabs(t.query(q.x, q.y).lateral)) / 20.f, 0.f, 1.f), 0.f, 0.f} : stage ? V3{0.19f, 0.38f, 0.13f} * shade : fields(q);
        };
        const V3 ca = colAt(a), cb = colAt(b), cc = colAt(c), cd = colAt(d);
        push(v, a, n, ca, a.x, a.y, 4); push(v, b, n, cb, b.x, b.y, 4); push(v, c, n, cc, c.x, c.y, 4);
        push(v, a, n, ca, a.x, a.y, 4); push(v, c, n, cc, c.x, c.y, 4); push(v, d, n, cd, d.x, d.y, 4);
      }
    });
  }
  // start/finish line (circuits & streets only — no white slab across gravel rally stages)
  if (t.kind() != TrackKind::Rally) {
    const V3 c = t.centre(0.f);
    const float hd = t.heading(0.f);
    const V3 f{std::cos(hd), std::sin(hd), 0}, l{-std::sin(hd), std::cos(hd), 0};
    // (laid on the road, whatever its cross-fall)
    auto on = [&](float along, float lat) {
      V3 q = c + f * along + l * lat;
      q.z = t.query(q.x, q.y).height + 0.02f;
      return q;
    };
    const float w = 2.f * t.tarmacHalf() / 8.f;
    for (int k = 0; k < 8; ++k) {
      const float a = -t.tarmacHalf() + w * float(k), b = a + w;
      quad(v, on(-0.6f, a), on(0.6f, a), on(0.6f, b), on(-0.6f, b), t.query(c.x, c.y).normal, {0.95f, 0.95f, 0.95f});
    }
  }
  // (old coarse verge_ replaced by GPU-instanced grassClump & fern cards)
  });
  loaded("terrain and ground");
  track_ = upload(v);
  layPools(t);
  auto chunked = [](const std::vector<float>& v, int all, int size, std::vector<Chunk>& out) {
  out.clear();
  for (int at = 0; at < all; at += size) {
    Chunk c{at, std::min(size, all - at), {}, 0.f};
    V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (int i = at; i < at + c.count; ++i) {
      const float* q = v.data() + size_t(i) * kStride;
      lo = {std::min(lo.x, q[0]), std::min(lo.y, q[1]), std::min(lo.z, q[2])};
      hi = {std::max(hi.x, q[0]), std::max(hi.y, q[1]), std::max(hi.z, q[2])};
    }
    c.mid = (lo + hi) * 0.5f;
    c.reach = 0.5f * len(hi - lo) + 0.1f;
    // how thick its broadest triangle is: the height over the longest side
    for (int i = at; i + 2 < at + c.count; i += 3) {
      const float* q = v.data() + size_t(i) * kStride;
      const V3 a{q[0], q[1], q[2]}, b{q[kStride], q[kStride + 1], q[kStride + 2]}, e{q[2 * kStride], q[2 * kStride + 1], q[2 * kStride + 2]};
      const float longest = std::max({len(b - a), len(e - b), len(a - e), 1e-6f});
      c.thick = std::max(c.thick, len(cross(b - a, e - a)) / longest);
    }
    out.push_back(c);
  }
  };
  chunked(v, track_.count, 1536, trackChunks_);
  sceneChunks_.clear();
  hiderChunks_.clear();

  // marker posts every 50 m, both sides: slender 5-band white/red delineator stakes
  std::vector<float> p;
  const std::vector<float> cube = cubeVerts();
  for (float s = 0; s < t.length(); s += 50.f) {
    const V3 c = t.centre(s);
    const float hd = t.heading(s);
    const V3 f{std::cos(hd), std::sin(hd), 0}, l{-std::sin(hd), std::cos(hd), 0};
    for (float side : {-1.f, 1.f}) {
      V3 base = c + l * (side * (t.runoff(side) + 1.f));
      base.z = 0.f;  // (their height is the ground's, h below)
      if (t.query(base.x, base.y).tyres) continue;  // the tyre wall stands there
      const float h = t.query(base.x, base.y).height;
      for (int bi = 0; bi < 5; ++bi) {
        const float z0 = h + float(bi) * 0.29f, zh = 0.29f;
        const V3 col = (bi % 2 == 1) ? V3{0.82f, 0.08f, 0.06f} : V3{0.92f, 0.92f, 0.90f};
        for (size_t i = 0; i < cube.size(); i += kStride) {
          const float lx = cube[i] * 0.08f, ly = cube[i + 1] * 0.13f, lz = (cube[i + 2] + 0.5f) * zh;
          const V3 q = base + f * lx + l * ly + V3{0, 0, z0 + lz};
          const V3 nn = f * cube[i + 3] + l * cube[i + 4] + V3{0, 0, cube[i + 5]};
          push(p, q, nn, col);
        }
      }
    }
  }
  posts_ = upload(p);
  // scenery (sculta, race/assets/scenery.sculta): placed and baked once
  {
    std::map<std::string, CarPart> parts;
    std::string err;
    bool read = false;
    std::vector<SceneryInstance> placed, fixed, strike;
    std::vector<float> light, lit, v, walled, kl, sv;
    std::vector<uint8_t> px;
    std::vector<unsigned> which;
    std::vector<std::vector<float>> standLevels;
    worked([&]() {
      if (!(read = loadScenery(assetDir(), parts, &err))) return;
      static const std::map<std::string, std::vector<DayShare>> shares = buildingsLight(assetDir(), parts);
      loaded("the buildings' light");
      placed = laid ? laid->things : placeScenery(t, *terrain_);
      buildFoliageInstances(t, *terrain_, placed, laid);
      pitBays_ = 0.f;
      for (const SceneryInstance& in : placed)
        if (in.part == "pits" && t.pitLane().exists) pitBays_ = std::remainder(t.query(in.pos.x, in.pos.y).s - t.pitLane().from, t.length());
      // what a car can knock down goes last, each in its own range (setKnocked);
      // trees/bushes are drawn via GPU-instanced alpha cards instead of the static VBO
      for (const SceneryInstance& in : placed) {
        if (in.part == "pine" || in.part == "pine_lo" || in.part == "broad" || in.part == "birch" || in.part == "bush")
          continue;
        (strikable(t, in) ? strike : fixed).push_back(in);
      }
      v = bakeScenery(fixed, parts, &shares, &light);
      // the walls of the big buildings, for their depth alone: drawn first, so that nothing behind one is shaded
      {
        std::map<std::string, CarPart> walls;
        for (const char* name : {"block_a", "block_b", "block_c", "block_d", "block_e", "pit_building", "hotel", "hangar"})
          if (parts.count(name)) walls[name] = parts[name];
        std::vector<SceneryInstance> big;
        for (const SceneryInstance& in : fixed)
          if (in.part.rfind("block_", 0) == 0 || in.part == "pits" || in.part == "hotel" || in.part == "hangar") big.push_back(in);
        walled = bakeScenery(big, walls);
      }
      boardRange_.clear();
      boardFoot_.clear();
      boardFace_.clear();
      for (const SceneryInstance& in : strike) {
        const std::vector<float> b = bakeScenery({in}, parts, &shares, &lit);
        light.insert(light.end(), lit.begin(), lit.end());
        boardRange_.push_back({v.size(), b.size()});
        boardFoot_.push_back(in.pos);
        boardFace_.push_back(in.yaw);
        v.insert(v.end(), b.begin(), b.end());
      }
      boardState_.assign(boardRange_.size(), 0);
      // the floodlights' light on the ground, from the poles just placed
      const std::vector<FloodLamp> lamps = floodLamps(t, placed);
      loaded("scenery");
      floodMap_ = bakeFloodlights(t, *terrain_, lamps);
      const FloodMap& fm = floodMap_;
      floodLamps_.clear();
      for (const FloodLamp& L : lamps) floodLamps_.push_back(L.pos);
      floodAims_ = lamps;
      floodK_ = fm.k;
      kl.resize(fm.lux.size());
      for (size_t i = 0; i < kl.size(); ++i) kl[i] = fm.lux[i] * 1e-3f;
      // texel centres: (x0, y0) is texel (0,0)'s centre
      const float w = fm.nx * fm.cell, hgt = fm.ny * fm.cell;
      floodBox_[0] = fm.x0 - 0.5f * fm.cell; floodBox_[1] = fm.y0 - 0.5f * fm.cell;
      floodBox_[2] = w > 0 ? 1.f / w : 0.f; floodBox_[3] = hgt > 0 ? 1.f / hgt : 0.f;
      for (size_t i = 11; i < v.size(); i += 12) v[i] = -2.f - v[i];
      sceneMin_ = {1e9f, 1e9f, 1e9f};
      sceneMax_ = {-1e9f, -1e9f, -1e9f};
      for (size_t i = 0; i + 2 < v.size(); i += 12) {
        sceneMin_ = {std::min(sceneMin_.x, v[i]), std::min(sceneMin_.y, v[i + 1]), std::min(sceneMin_.z, v[i + 2])};
        sceneMax_ = {std::max(sceneMax_.x, v[i]), std::max(sceneMax_.y, v[i + 1]), std::max(sceneMax_.z, v[i + 2])};
      }
      if (t.kind() == TrackKind::Rally && terrain_) {
        sceneMin_.x = std::min(sceneMin_.x, terrain_->x0());
        sceneMin_.y = std::min(sceneMin_.y, terrain_->y0());
        sceneMax_.x = std::max(sceneMax_.x, terrain_->x0() + terrain_->nx() * terrain_->cell());
        sceneMax_.y = std::max(sceneMax_.y, terrain_->y0() + terrain_->ny() * terrain_->cell());
      }
      loaded("floodlights");
      {  // (the shares ride beside it: sky + 1 and ground, and the building's own; 0 where there are none, whose occlusion is 1)
        px.resize(light.size() / 3 * 4);
        for (size_t i = 0; i * 3 < light.size(); ++i) {
          auto b8 = [](float x) { return uint8_t(std::lround(255.f * std::clamp(0.5f * x, 0.f, 1.f))); };
          const bool known = light[3 * i] > 0.5f;
          px[4 * i] = b8(light[3 * i]); px[4 * i + 1] = b8(light[3 * i + 1]); px[4 * i + 2] = known ? b8(light[3 * i + 2]) : 255;
        }
        // corners that triangles near each other share are worked out once. (Each stays where it was, for setKnocked: only who draws it changes, and
        // not in what can be knocked down)
        const size_t nv = v.size() / 12, still = boardRange_.empty() ? nv : boardRange_.front().first / 12;
        which.resize(nv);
        std::unordered_map<std::string_view, unsigned> seen;
        for (size_t i = 0; i < nv; ++i) {
          which[i] = unsigned(i);
          if (i % 384 == 0) seen.clear();
          if (i >= still) continue;
          const auto [it, fresh] = seen.try_emplace(std::string_view(reinterpret_cast<const char*>(&v[i * 12]), 48), unsigned(i));
          if (!fresh && std::memcmp(&px[4 * size_t(it->second)], &px[4 * i], 3) == 0) which[i] = it->second;
        }
      }
      chunked(walled, int(walled.size() / kStride), 192, hiderChunks_);
      chunked(v, int(v.size() / kStride), 384, sceneChunks_);
      // what stands round the track, seen from above, for the wet road to mirror
      {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (float s = 0; s < t.length(); s += 20.f) {
          const V3 q = t.centre(s);
          x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x); y1 = std::max(y1, q.y);
        }
        const float side = std::max(x1 - x0, y1 - y0) + 560.f;
        stands_ = std::make_unique<Standing>(1024, 0.5f * (x0 + x1 - side), 0.5f * (y0 + y1 - side), side, [&](float x, float y) { return terrain_->height(x, y); }, V3{0.06f, 0.075f, 0.035f});
        Standing& st = *stands_;
        // (what spans the road is mirrored by itself, as a beam: on this map it would stand solid to the ground)
        spans_.clear();
        for (const SceneryInstance& in : placed) {
          if (!spansRoad(in.part)) continue;
          const bool bridge = in.part == "bridge", gantry = in.part == "gantry";
          spans_.push_back({{in.pos.x, in.pos.y, in.pos.z}, {-std::sin(in.yaw), std::cos(in.yaw), 0.f}, bridge ? 5.9f : gantry ? 5.9f : 6.4f, bridge ? 9.2f : gantry ? 8.3f : 8.1f,
                            bridge ? 18.5f : gantry ? 10.9f * in.stretchX : 17.3f, bridge ? 0.30f : gantry ? 1.16f : 2.16f});
        }
        std::vector<float> rest;
        rest.reserve(v.size());
        for (size_t k = 0; k + 36 <= v.size(); k += 36) {
          const float mx = (v[k] + v[k + 12] + v[k + 24]) / 3.f, my = (v[k + 1] + v[k + 13] + v[k + 25]) / 3.f, mz = (v[k + 2] + v[k + 14] + v[k + 26]) / 3.f;
          const bool of = std::any_of(spans_.begin(), spans_.end(), [&](const Span& b) {
            const float dx = mx - b.at.x, dy = my - b.at.y;
            return std::fabs(dx * b.through.x + dy * b.through.y) < 1.8f && std::fabs(dx * b.through.y - dy * b.through.x) < b.half + 0.5f && mz > b.at.z + 1.2f && mz < b.at.z + b.hi + 1.f;
          });
          if (!of) rest.insert(rest.end(), v.begin() + long(k), v.begin() + long(k + 36));
        }
        st.mesh(rest);
        for (const auto& [key, c] : plantCells_)
          for (size_t i = 0; i < c.plants.size() && i < foliage_.size(); ++i) {
            if ((i >= 5 && i <= 8) || i == 16) continue;
            for (const FoliageInstance& f : c.plants[i])
              st.crown({f.px, f.py, f.pz}, 0.75f * foliage_[i].wide * f.scale, 0.95f * foliage_[i].top * f.scale * f.hScale, V3{0.045f, 0.058f, 0.018f});
          }
        standLevels.push_back(st.rgbz);
        for (int m = st.n; m > 8; m /= 2) standLevels.push_back(Standing::halved(standLevels.back(), m));
        belowMap_ = std::make_unique<GroundMap>(t, 512, st.x0, st.y0, side);
        belowMap_->open(st);
        belowSun_ = {0, 0, 0};
        belowRow_ = 0;
        standBox_[0] = st.x0; standBox_[1] = st.y0; standBox_[2] = 1.f / side; standBox_[3] = 1.f;
      }
      // a copy for the reflection cube, its triangles sorted into 40 m cells
      // so the pass draws only those near the car
      {
        const size_t tri = 36, nt = v.size() / tri;
        std::vector<std::pair<long long, size_t>> key(nt);
        for (size_t t = 0; t < nt; ++t) {
          const float* q = &v[t * tri];
          const float cx = (q[0] + q[12] + q[24]) / 3.f, cy = (q[1] + q[13] + q[25]) / 3.f;
          const long long gx = (long long)std::floor(cx / kReflCell), gy = (long long)std::floor(cy / kReflCell);
          key[t] = {(gx * (1LL << 32)) ^ (gy & 0xffffffffLL), t};
        }
        std::sort(key.begin(), key.end());
        sv.reserve(v.size());
        reflCells_.clear();
        for (size_t i = 0; i < nt; ++i) {
          if (i == 0 || key[i].first != key[i - 1].first) reflCells_[key[i].first] = {int(sv.size() / 12), 0};
          sv.insert(sv.end(), v.begin() + long(key[i].second * tri), v.begin() + long(key[i].second * tri + tri));
          reflCells_[key[i].first].second += 3;
        }
      }
      boardVerts_.clear();
      for (const auto& [at, n] : boardRange_) boardVerts_.emplace_back(v.begin() + long(at), v.begin() + long(at + n));
    });
    if (read) {
      seatCrowd(placed, kSitters);
      if (!walled.empty()) hiders_ = upload(walled);
      if (!floodTex_) glGenTextures(1, &floodTex_);
      glBindTexture(GL_TEXTURE_2D, floodTex_);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, std::max(floodMap_.nx, 1), std::max(floodMap_.ny, 1), 0, GL_RED, GL_FLOAT, kl.empty() ? nullptr : kl.data());
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      scenery_ = upload(v);
      {  // the shares of daylight, beside it
        if (!shareVbo_) glGenBuffers(1, &shareVbo_);
        glBindVertexArray(scenery_.vao);
        glBindBuffer(GL_ARRAY_BUFFER, shareVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(px.size()), px.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 1, GL_UNSIGNED_BYTE, GL_TRUE, 4, (void*)2);
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 2, GL_UNSIGNED_BYTE, GL_TRUE, 4, (void*)0);
        if (!sceneIbo_) glGenBuffers(1, &sceneIbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sceneIbo_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(which.size() * sizeof(unsigned)), which.data(), GL_STATIC_DRAW);
        scenery_.indexed = true;
        glBindVertexArray(0);
      }
      {
        if (!standTex_) glGenTextures(1, &standTex_);
        glBindTexture(GL_TEXTURE_2D, standTex_);
        for (size_t k = 0; k < standLevels.size(); ++k) {
          const int n = stands_->n >> k;
          glTexImage2D(GL_TEXTURE_2D, int(k), GL_RGBA16F, n, n, 0, GL_RGBA, GL_FLOAT, standLevels[k].data());
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, int(standLevels.size()) - 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_CLAMP_TO_EDGE);
      }
      reflScenery_ = upload(sv);
      loaded("the scenery sent");
    } else {
      std::fprintf(stderr, "es-race: scenery not loaded (%s)\n", err.c_str());
    }
  }
}

// the car model (sculta, race/assets/<body>.sculta); without it, the grey box
void Renderer::setPaint(int index) {
  const auto& p = paints();
  const Paint& c = p[size_t(std::clamp(index, 0, int(p.size()) - 1))];
  paint_ = c.colour;
  paintName_ = c.name;
  paintMetal_ = c.metal;
}

namespace {
std::string liveryKey(const CarStyle& style, const Paint& paint, int number) {
  return style.model + "/" + paint.name + "/" + std::to_string(number);
}
}  // namespace

void Renderer::setAdverts(int level) {
  if (level == adverts_) return;
  adverts_ = level;
  for (auto& [k, v] : liveries_) glDeleteTextures(1, &v.tex);
  liveries_.clear();
}

void Renderer::setBareNumbers(bool on) {
  if (on == bare_) return;
  bare_ = on;
  for (auto& [k, v] : liveries_) glDeleteTextures(1, &v.tex);
  liveries_.clear();
}

// paints those not made yet, four at a time (some 50 ms each)
void Renderer::makeLiveries(const std::vector<LiveryWant>& all) {
  struct Job { std::string key; const LiveryWant* w; const LiveryPanels* panels; V3 base; Livery livery; LiveryPicture pic; float strip; };
  std::vector<Job> jobs;
  for (const LiveryWant& w : all) {
    if (w.number <= 0 || glyphs_.size == 0 || !modelHere(*w.style)) continue;
    std::string key = liveryKey(*w.style, w.paint, w.number);
    if (liveries_.count(key) || std::any_of(jobs.begin(), jobs.end(), [&](const Job& j) { return j.key == key; })) continue;
    const ModelSet& ms = model(*w.style);
    V3 base = w.paint.colour;
    if (w.paint.metal < 0.f) {
      const auto own = ownPaint_.find(w.style->model);
      base = own != ownPaint_.end() ? own->second : V3{0.3f, 0.3f, 0.3f};
    }
    jobs.push_back({std::move(key), &w, &ms.panels, base, {}, {}, ms.screen.fitted() ? ms.screen.at(0.f, ms.screen.tall).z - 0.16f * ms.screen.up.z : 1e3f});
  }
  if (jobs.empty()) return;
  if (liveries_.size() + jobs.size() > 24) {  // (three races' worth: old ones go, and those wanted now are made again)
    for (auto& [k, v] : liveries_) glDeleteTextures(1, &v.tex);
    liveries_.clear();
    makeLiveries(all);
    return;
  }
  const auto began = std::chrono::steady_clock::now();
  std::atomic<size_t> next{0};
  auto work = [&]() {
    for (size_t i; (i = next++) < jobs.size();) {
      Job& j = jobs[i];
      j.livery = makeLivery(*j.w->style, j.w->number, j.base, bare_, j.w->number == number_ ? adverts_ : -1);
      j.pic = paintLivery(j.livery, *j.w->style, *j.panels, glyphs_, 2048);
    }
  };
  std::vector<Worker> crew;
  for (size_t i = 1; i < std::min<size_t>(4, jobs.size()); ++i) crew.emplace_back(work);
  work();
  for (auto& t : crew) t.join();
  glActiveTexture(GL_TEXTURE13);  // (the plants' atlas is this unit's array texture; this is its 2D one)
  for (Job& j : jobs) {
    LiveryLook look;
    look.livery = j.livery;
    look.base = j.base;
    look.strip = j.strip;
    if (j.livery.belowGlass) {
      look.behind = j.panels->bonnet.any() ? j.panels->bonnet.lo.x : 0.5f;
      look.top = (j.panels->door.any() ? j.panels->door.hi.z : 0.9f) + 0.02f;
    }
    glGenTextures(1, &look.tex);
    glBindTexture(GL_TEXTURE_2D, look.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, j.pic.size, j.pic.size, 0, GL_RGBA, GL_UNSIGNED_BYTE, j.pic.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 4.f);
    glGetError();
    liveries_.emplace(std::move(j.key), std::move(look));
  }
  glActiveTexture(GL_TEXTURE0);
  if (gStages.on)
    std::printf("%d liveries painted in %.0f ms\n", int(jobs.size()),
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
}

// (the liveries' unit: whichever car is next binds its own)
void Renderer::useSigns() {
  glActiveTexture(GL_TEXTURE13);
  glBindTexture(GL_TEXTURE_2D, signTex_);
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::useLivery(const CarStyle& style, const Paint& paint, int number) {
  liveried_ = false;
  plateKey_ = number > 0 ? uint32_t(number) : 1000u + uint32_t(std::lround(paint.colour.x * 97.f + paint.colour.y * 9409.f + paint.colour.z * 912673.f));
  if (number <= 0) return;
  const auto it = liveries_.find(liveryKey(style, paint, number));
  if (it == liveries_.end()) return;
  liveried_ = true;
  float band[12], col[12];
  for (int i = 0; i < 3; ++i) {
    const Livery::Band& b = it->second.livery.bands[i];
    band[4 * i] = b.n.x; band[4 * i + 1] = b.n.y; band[4 * i + 2] = b.n.z; band[4 * i + 3] = b.d;
    col[4 * i] = b.colour.x; col[4 * i + 1] = b.colour.y; col[4 * i + 2] = b.colour.z; col[4 * i + 3] = b.w;
  }
  glUniform4fv(uBand_, 3, band);
  glUniform4fv(uBandCol_, 3, col);
  glUniform2f(uBandTop_, it->second.behind, it->second.top);
  const V3 strip = it->second.livery.bare ? V3{0.02f, 0.02f, 0.022f} : it->second.livery.second;
  glUniform4f(uStrip_, strip.x, strip.y, strip.z, it->second.strip);
  const V3 u = it->second.base;
  glUniform4f(uUnder_, u.x, u.y, u.z, 0.25f);  // (the models' own paint: common metalness 0.25)
  bandTop_[0] = it->second.behind; bandTop_[1] = it->second.top;
  glActiveTexture(GL_TEXTURE13);
  glBindTexture(GL_TEXTURE_2D, it->second.tex);
  glActiveTexture(GL_TEXTURE0);
}

Renderer::ModelSet Renderer::buildModel(const CarStyle& style) {
  ModelSet ms;
  ms.style = style;
  std::map<std::string, CarPart> parts;
  std::string err;
  if (loadCarModel(carDir() + "/" + style.model, parts, &err)) {
    if (!style.make.empty()) addBadges(parts, style.make, style.badge);
    if (parts.count("needle") && parts.count("gauges") && parts.count("gauge_marks")) {
      V3 at[2];
      float r[2];
      dialPlaces(parts["gauges"], at, r);
      clearDials(parts["gauge_marks"], at, r);  // (each car's own scales are printed instead: dialFacesOf)
      if (style.body == "fastback") for (auto& [name, part] : parts) clearScreen(part);  // (and what its middle screen shows: drawScreen)
    }
    for (auto& [name, part] : parts) {
      // metallic, roughness in the uv slot
      // material slot: -2 - kind (CarMaterial)
      for (size_t i = 11; i < part.verts.size(); i += 12) {
        if (int(part.verts[i] + 0.5f) == kMatPaint && !ownPaint_.count(style.model))
          ownPaint_[style.model] = {part.verts[i - 5], part.verts[i - 4], part.verts[i - 3]};
        part.verts[i] = -2.f - part.verts[i];
      }
    }
    // each door mirror by itself, "mirrors" the left one: they can be knocked off
    if (auto both = parts.find("mirrors"); both != parts.end()) {
      CarPart& left = both->second;
      CarPart right = left;
      right.verts.clear();
      std::vector<float> stay;
      for (size_t i = 0; i + 36 <= left.verts.size(); i += 36) {
        const float* v = &left.verts[i];
        std::vector<float>& to = v[1] + v[13] + v[25] > 0.f ? stay : right.verts;
        to.insert(to.end(), v, v + 36);
      }
      left.verts = std::move(stay);
      left.minY = 0.f; right.maxY = 0.f;
      parts["mirrors_r"] = std::move(right);
    }
    if (parts.count("plate_text")) ms.plate = plateText(parts["plate_text"]);
    // reflectors carry the tail lamps' material without a lamp: told by a metalness of 1. And where on its glass each point of a fog lamp
    // is, across and up from -1 to 1 (in place of metalness and roughness, about 4)
    for (auto& [name, part] : parts) {
      if (name.find("reflectors") != std::string::npos)
        for (size_t i = 0; i + 12 <= part.verts.size(); i += 12) part.verts[i + 9] = 1.f;
      if (name == "lights_front" || name == "reflectors") {
        // the headlamps' lenses and bowls the same, each piece by itself (pieces: triangles that share a corner)
        const size_t n = part.verts.size() / 12;
        std::map<std::array<int, 3>, size_t> corner;
        std::vector<size_t> of(n);
        for (size_t i = 0; i < n; ++i) of[i] = i;
        const auto root = [&](size_t i) { while (of[i] != i) i = of[i] = of[of[i]]; return i; };
        for (size_t i = 0; i < n; ++i) {
          const float* v = &part.verts[i * 12];
          const auto at = corner.emplace(std::array<int, 3>{int(std::lround(v[0] * 2000.f)), int(std::lround(v[1] * 2000.f)), int(std::lround(v[2] * 2000.f))}, i).first;
          of[root(i)] = root(at->second);
          if (i % 3) of[root(i)] = root(i - i % 3);
        }
        std::map<size_t, std::array<float, 4>> box;
        for (size_t i = 0; i < n; ++i) {
          const float* v = &part.verts[i * 12];
          auto& b = box.emplace(root(i), std::array<float, 4>{v[1], v[1], v[2], v[2]}).first->second;
          b = {std::min(b[0], v[1]), std::max(b[1], v[1]), std::min(b[2], v[2]), std::max(b[3], v[2])};
        }
        for (size_t i = 0; i < n; ++i) {
          float* v = &part.verts[i * 12];
          const auto& b = box[root(i)];
          const float w = b[1] - b[0], h = b[3] - b[2];
          const int kind = int(std::lround(-2.f - v[11]));
          // (a strip of light is no lens)
          if (v[0] > 0.f && name == "reflectors" && kind == int(kMatAlloy) && h >= 0.015f && w > 4.5f * h && w < 0.8f) {
            // (one wide bowl behind several lamps: told by 20 and more, its place across in tenths of a metre)
            v[9] = 20.f + 10.f * std::fabs(v[1]);
            v[10] = 4.f + (2.f * v[2] - b[2] - b[3]) / h;
            continue;
          }
          if (v[0] < 0.f || w < 0.015f || h < 0.015f || std::max(w, h) > 4.5f * std::min(w, h) || (kind != int(kMatHeadlamp) && kind != int(kMatAlloy) && kind != int(kMatPlain))) continue;
          v[9] = 4.f + (2.f * v[1] - b[0] - b[1]) / w;
          v[10] = 4.f + (2.f * v[2] - b[2] - b[3]) / h;
        }
      }
      if (name == "lights_rear" && style.body != "fastback") {
        // the tail lamps the same, each side's as one, along it outwards and up (about 4; about 12 for a round or square one, which has no
        // sections; one that stands upright runs up). Not an electric car's strip of small lamps, nor the high one between them
        for (int side = 0; side < 2; ++side) {
          float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
          const auto mine = [&](const float* v) {
            return int(std::lround(-2.f - v[11])) == int(kMatTaillamp) && v[0] < -1.f && v[7] < 0.1f * v[6] && (v[1] > 0.f) == (side == 0) && std::fabs(v[1]) > 0.30f;
          };
          for (size_t i = 0; i + 12 <= part.verts.size(); i += 12)
            if (const float* v = &part.verts[i]; mine(v)) {
              const float q[2] = {std::fabs(v[1]), v[2]};
              for (int a = 0; a < 2; ++a) { lo[a] = std::min(lo[a], q[a]); hi[a] = std::max(hi[a], q[a]); }
            }
          if (hi[0] <= lo[0] || hi[1] <= lo[1]) continue;
          const float w = hi[0] - lo[0], h = hi[1] - lo[1], mid = std::max(w, h) > 1.4f * std::min(w, h) ? 4.f : 12.f;
          for (size_t i = 0; i + 36 <= part.verts.size(); i += 36) {
            if (!mine(&part.verts[i]) || !mine(&part.verts[i + 12]) || !mine(&part.verts[i + 24])) continue;
            for (size_t k = i; k < i + 36; k += 12) {
              float* v = &part.verts[k];
              const float y = (2.f * std::fabs(v[1]) - lo[0] - hi[0]) / w, z = (2.f * v[2] - lo[1] - hi[1]) / h;
              v[9] = mid + (h > w && mid < 5.f ? z : y);
              v[10] = mid + (h > w && mid < 5.f ? y : z);
            }
          }
        }
      }
      if (name != "fog_lights") continue;
      for (int side = 0; side < 2; ++side) {
        float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        auto mine = [&](size_t i) { return int(std::lround(-2.f - part.verts[i + 11])) == int(kMatLamp) && (part.verts[i + 1] > 0.f) == (side == 0); };
        for (size_t i = 0; i + 12 <= part.verts.size(); i += 12)
          if (mine(i)) for (int a = 0; a < 2; ++a) { lo[a] = std::min(lo[a], part.verts[i + 1 + a]); hi[a] = std::max(hi[a], part.verts[i + 1 + a]); }
        for (size_t i = 0; i + 12 <= part.verts.size(); i += 12)
          if (mine(i)) for (int a = 0; a < 2; ++a) part.verts[i + 9 + a] = 4.f + (2.f * part.verts[i + 1 + a] - lo[a] - hi[a]) / std::max(hi[a] - lo[a], 1e-3f);
      }
    }
    // the windscreen, for its wipers (WetGlass.h); a rear window's own stays where it is
    if (style.body != "formula") ms.screen = Windscreen(parts["glass"]);  // (whose little screen has no wipers)
    labelPanes(parts["glass"]);
    // what kind of glass each is, for the shader, in place of a roughness it has no use for: windows, lamps' lenses, the single-seater's screen
    for (const auto& [name, kind] : {std::pair<const char*, float>{"glass", style.body == "formula" ? 0.3f : 0.05f}, {"lamp_glass", 0.5f}})
      if (parts.count(name)) for (size_t i = 0; i + 12 <= parts[name].verts.size(); i += 12) parts[name].verts[i + 10] = kind;
    if (parts["glass"].verts.empty()) parts.erase("glass");
    if (ms.screen.fitted() && parts.count("wipers")) {
      const std::vector<float> all = parts["wipers"].verts;
      std::vector<float> front, back;
      for (size_t i = 0; i + 35 < all.size(); i += 36) {
        std::vector<float>& to = all[i] > 0.f ? front : back;
        to.insert(to.end(), all.begin() + long(i), all.begin() + long(i) + 36);
      }
      parts["wipers"].verts = front;
      if (!back.empty()) { parts["wiper_rear"] = parts["wipers"]; parts["wiper_rear"].verts = back; }
    }
    static const std::set<std::string> posed = {"tyre", "rim", "tyre_rear", "rim_rear", "disc", "caliper", "upright",
                                                "arm_lower", "arm_upper", "spring", "damper", "wheel_steer",
                                                "axle_front", "axle_rear", "leaf", "needle"};
    // parts of the cabin: daylight comes in through the windows and off the trim, which
    // the occlusion rays (0.5 m) take for a closed box
    static const std::set<std::string> cabin = {"dash", "dash_roll", "seats", "seat_inserts", "headliner", "gauges", "gauge_marks",
                                                "cabin_gloss", "cabin_metal", "cabin_soft", "cabin_strip", "mirror_int", "pillar_lining", "window_ring"};
    auto isGlassPart = [](const std::string& n) { return n == "glass" || n == "lamp_glass"; };
    // Fast 3D voxel occupancy cavity AO for car parts (128x64x48 grid)
    V3 bmin{1e9f, 1e9f, 1e9f}, bmax{-1e9f, -1e9f, -1e9f};
    for (const auto& [name, part] : parts) {
      if (posed.count(name) || isGlassPart(name)) continue;
      bmin.x = std::min(bmin.x, part.minX); bmax.x = std::max(bmax.x, part.maxX);
      bmin.y = std::min(bmin.y, part.minY); bmax.y = std::max(bmax.y, part.maxY);
      bmin.z = std::min(bmin.z, part.minZ); bmax.z = std::max(bmax.z, part.maxZ);
    }
    if (bmin.x > bmax.x) { bmin = {-2.5f, -1.0f, 0.0f}; bmax = {2.5f, 1.0f, 1.5f}; }
    bmin.x -= 0.15f; bmin.y -= 0.15f; bmin.z = std::max(0.0f, bmin.z - 0.15f);
    bmax.x += 0.15f; bmax.y += 0.15f; bmax.z += 0.15f;
    constexpr int kNx = 128, kNy = 64, kNz = 48;
    const float sx = std::max(bmax.x - bmin.x, 0.5f), sy = std::max(bmax.y - bmin.y, 0.5f), sz = std::max(bmax.z - bmin.z, 0.5f);
    const float dx = sx / kNx, dy = sy / kNy, dz = sz / kNz;
    const float invDx = kNx / sx, invDy = kNy / sy, invDz = kNz / sz;
    const float minCell = std::min({dx, dy, dz});
    std::vector<uint8_t> grid(kNx * kNy * kNz, 0);
    auto setVox = [&](float x, float y, float z) {
      const int ix = int((x - bmin.x) * invDx), iy = int((y - bmin.y) * invDy), iz = int((z - bmin.z) * invDz);
      if (ix >= 0 && ix < kNx && iy >= 0 && iy < kNy && iz >= 0 && iz < kNz)
        grid[size_t(iz * kNy + iy) * kNx + size_t(ix)] = 1;
    };
    auto getVox = [&](float x, float y, float z) -> bool {
      const int ix = int((x - bmin.x) * invDx), iy = int((y - bmin.y) * invDy), iz = int((z - bmin.z) * invDz);
      if (ix < 0 || ix >= kNx || iy < 0 || iy >= kNy || iz < 0 || iz >= kNz) return false;
      return grid[size_t(iz * kNy + iy) * kNx + size_t(ix)] != 0;
    };
    // Rasterize fixed non-glass triangles at half-voxel spacing
    for (const auto& [name, part] : parts) {
      if (posed.count(name) || isGlassPart(name)) continue;
      const auto& v = part.verts;
      for (size_t i = 0; i + 35 < v.size(); i += 36) {
        const V3 a{v[i], v[i + 1], v[i + 2]};
        const V3 b{v[i + 12], v[i + 13], v[i + 14]};
        const V3 c{v[i + 24], v[i + 25], v[i + 26]};
        const float maxE = std::max({len(b - a), len(c - a), len(c - b)});
        const int steps = std::clamp(int(std::ceil(maxE / (0.5f * minCell))), 1, 64);
        const float invS = 1.0f / float(steps);
        for (int s = 0; s <= steps; ++s) {
          const float u = float(s) * invS;
          const int tMax = steps - s;
          for (int t = 0; t <= tMax; ++t) {
            const float w = float(t) * invS;
            const V3 p = a + (b - a) * u + (c - a) * w;
            setVox(p.x, p.y, p.z);
          }
        }
      }
    }
    // Rasterize static-ride wheel cylinders so arches darken naturally
    const float tyreR = parts.count("tyre") ? std::clamp(parts["tyre"].maxZ, 0.25f, 0.42f) : 0.32f;
    const float hwF = parts.count("tyre") ? 0.5f * (parts["tyre"].maxY - parts["tyre"].minY) : 0.11f;
    const float hwR = parts.count("tyre_rear") ? 0.5f * (parts["tyre_rear"].maxY - parts["tyre_rear"].minY) : hwF;
    const float trF = style.track, trR = (style.body == "formula") ? 1.42f : style.track;
    for (int wi = 0; wi < 4; ++wi) {
      const bool front = wi < 2;
      const float cx = (front ? 0.5f : -0.5f) * style.wheelbase;
      const float cy = (wi % 2 ? -0.5f : 0.5f) * (front ? trF : trR);
      const float hw = front ? hwF : hwR;
      const float rCyl = tyreR * 0.97f;
      const int ix0 = std::max(0, int((cx - rCyl - bmin.x) * invDx));
      const int ix1 = std::min(kNx - 1, int((cx + rCyl - bmin.x) * invDx));
      const int iy0 = std::max(0, int((cy - hw - bmin.y) * invDy));
      const int iy1 = std::min(kNy - 1, int((cy + hw - bmin.y) * invDy));
      const int iz0 = std::max(0, int((tyreR - rCyl - bmin.z) * invDz));
      const int iz1 = std::min(kNz - 1, int((tyreR + rCyl - bmin.z) * invDz));
      for (int iz = iz0; iz <= iz1; ++iz) {
        const float pz = bmin.z + (iz + 0.5f) * dz - tyreR;
        for (int ix = ix0; ix <= ix1; ++ix) {
          const float px = bmin.x + (ix + 0.5f) * dx - cx;
          if (px * px + pz * pz <= rCyl * rCyl)
            for (int iy = iy0; iy <= iy1; ++iy) grid[size_t(iz * kNy + iy) * kNx + size_t(ix)] = 1;
        }
      }
    }
    // Precompute 16 cosine-weighted Fibonacci hemisphere directions
    constexpr int kRays = 16;
    V3 hemi[kRays];
    for (int k = 0; k < kRays; ++k) {
      const float z = std::sqrt((float(k) + 0.5f) / float(kRays));
      const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
      const float phi = float(k) * 2.39996323f;
      hemi[k] = {r * std::cos(phi), r * std::sin(phi), z};
    }
    static const float kSteps[6] = {0.05f, 0.10f, 0.17f, 0.26f, 0.38f, 0.52f};
    std::unordered_map<uint64_t, float> aoCache;
    aoCache.reserve(16384);
    auto queryAo = [&](V3 p, V3 n) -> float {
      const float nl = len(n);
      if (nl < 1e-4f) return 1.0f;
      n = n * (1.0f / nl);
      const int64_t qx = std::clamp<int64_t>(std::llround(p.x * 100.f), -1023, 1023) + 1024;
      const int64_t qy = std::clamp<int64_t>(std::llround(p.y * 100.f), -1023, 1023) + 1024;
      const int64_t qz = std::clamp<int64_t>(std::llround(p.z * 100.f), -1023, 1023) + 1024;
      const int64_t nx = std::clamp<int64_t>(std::llround(n.x * 10.f), -15, 15) + 16;
      const int64_t ny = std::clamp<int64_t>(std::llround(n.y * 10.f), -15, 15) + 16;
      const int64_t nz = std::clamp<int64_t>(std::llround(n.z * 10.f), -15, 15) + 16;
      const uint64_t key = (uint64_t(qx) << 40) | (uint64_t(qy) << 28) | (uint64_t(qz) << 16) |
                           (uint64_t(nx) << 10) | (uint64_t(ny) << 5) | uint64_t(nz);
      auto it = aoCache.find(key);
      if (it != aoCache.end()) return it->second;
      const V3 up = std::fabs(n.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0};
      const V3 t = norm(cross(up, n)), b = cross(n, t);
      const V3 p0 = p + n * 0.055f;  // clear of the surface's own voxels (3.5 cm)
      float hitSum = 0.0f;
      for (int k = 0; k < kRays; ++k) {
        const V3 dir = t * hemi[k].x + b * hemi[k].y + n * hemi[k].z;
        for (float d : kSteps) {
          const V3 q = p0 + dir * d;
          if ((q.z < 0.02f && d <= 0.18f) || getVox(q.x, q.y, q.z)) {
            hitSum += (1.0f - d / 0.60f);
            break;
          }
        }
      }
      const float occ = std::clamp(1.0f - (hitSum / float(kRays)) * 0.92f, 0.14f, 1.0f);
      aoCache.emplace(key, occ);
      return occ;
    };
    // the daylight that comes in through the windows: rays from a cabin's surface out over the same grid, till they strike something or
    // are out of the car, up to the sky or down to the ground
    constexpr int kFar = 40;
    V3 wide[kFar];
    for (int k = 0; k < kFar; ++k) {
      const float z = std::sqrt((float(k) + 0.5f) / float(kFar)), r = std::sqrt(1.f - z * z), phi = float(k) * 2.39996323f;
      wide[k] = {r * std::cos(phi), r * std::sin(phi), z};
    }
    // (struck: the places the other rays end, as cells of 12.5 cm and which of six ways the surface there faces)
    struct Out { float sky = 0.f, ground = 0.f; std::vector<uint32_t> struck; };
    constexpr float kCell = 0.125f;
    const int cellsX = int((bmax.x - bmin.x) / kCell) + 1, cellsY = int((bmax.y - bmin.y) / kCell) + 1, cellsZ = int((bmax.z - bmin.z) / kCell) + 1;
    auto cellOf = [&](V3 p, V3 n) {
      const int x = std::clamp(int((p.x - bmin.x) / kCell), 0, cellsX - 1), y = std::clamp(int((p.y - bmin.y) / kCell), 0, cellsY - 1), z = std::clamp(int((p.z - bmin.z) / kCell), 0, cellsZ - 1);
      const float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
      const int way = ax >= ay && ax >= az ? (n.x > 0.f ? 0 : 1) : ay >= az ? (n.y > 0.f ? 2 : 3) : n.z > 0.f ? 4 : 5;
      return uint32_t(((z * cellsY + y) * cellsX + x) * 6 + way);
    };
    std::unordered_map<uint64_t, Out> seenOut;
    const Out nowhere;
    auto seesOut = [&](V3 p, V3 n) -> const Out& {
      const float nl = len(n);
      if (nl < 1e-4f) return nowhere;
      n = n * (1.f / nl);
      auto q10 = [](float x, float per, int64_t most) { return uint64_t(std::clamp<int64_t>(std::llround(x * per), -most, most) + most); };
      const uint64_t key = (q10(p.x, 50.f, 511) << 40) | (q10(p.y, 50.f, 511) << 28) | (q10(p.z, 50.f, 511) << 16) | (q10(n.x, 8.f, 15) << 10) | (q10(n.y, 8.f, 15) << 5) | q10(n.z, 8.f, 15);
      const auto it = seenOut.find(key);
      if (it != seenOut.end()) return it->second;
      const V3 t = norm(cross(std::fabs(n.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0}, n)), b = cross(n, t), p0 = p + n * 0.055f;
      Out& o = seenOut[key];
      for (const V3& h : wide) {
        const V3 dir = t * h.x + b * h.y + n * h.z;
        for (float d = 0.03f; ; d += 0.03f) {
          const V3 q = p0 + dir * d;
          if (q.x < bmin.x || q.x > bmax.x || q.y < bmin.y || q.y > bmax.y || q.z > bmax.z || q.z < bmin.z + 0.01f) { (dir.z > 0.f ? o.sky : o.ground) += 1.f / kFar; break; }
          if (getVox(q.x, q.y, q.z)) { o.struck.push_back(cellOf(q, dir * -1.f)); break; }
        }
      }
      return o;
    };
    const float pane = style.closed ? 0.75f : 1.f;  // what a car's glass lets through (70% is the least the rules allow in front)
    // What does not see out sees the cabin: each ray that strikes it brings what the surface there gives back, by its colour, of the light that
    // comes in to it. The sun's patches move with the hour and the car's heading; they are taken as lying where the sky is seen from,
    // on the mean. The ground outside, of albedo 0.15, gives back 0.15 of the sun and sky on the level, so 1/0.15 times it is both.
    // Nothing in a cabin that is not metal is darker than 0.035: a prior (no published figure was found for trim; a black car's paint
    // gives back 0.05 of sunlight, Berkeley Lab). The models' blacks were 0.001 to 0.007, a hole and not a plastic.
    for (auto& [name, part] : parts)
      if (cabin.count(name))
        for (size_t i = 0; i + 12 <= part.verts.size(); i += 12)
          if (part.verts[i + 9] < 0.5f) for (size_t k = i + 6; k < i + 9; ++k) part.verts[k] = 0.035f + 0.965f * part.verts[k];
    struct Lit { float area = 0.f, gives = 0.f; };
    std::vector<Lit> cells(size_t(cellsX * cellsY * cellsZ) * 6);
    struct Corner { const Out* out; uint32_t cell; float area, albedo, more; };
    std::map<std::string, std::vector<Corner>> outOf;
    for (auto& [name, part] : parts) {
      if (!cabin.count(name)) continue;
      auto& to = outOf[name];
      const auto& v = part.verts;
      to.reserve(v.size() / 12);
      for (size_t t = 0; t + 36 <= v.size(); t += 36) {
        const V3 a{v[t], v[t + 1], v[t + 2]}, b{v[t + 12], v[t + 13], v[t + 14]}, c{v[t + 24], v[t + 25], v[t + 26]};
        const float third = len(cross(b - a, c - a)) / 6.f;
        for (size_t i = t; i < t + 36; i += 12) {
          const V3 q{v[i], v[i + 1], v[i + 2]}, n{v[i + 3], v[i + 4], v[i + 5]};
          to.push_back({&seesOut(q, n), cellOf(q + n * 0.02f, n), third, std::clamp(0.2126f * v[i + 6] + 0.7152f * v[i + 7] + 0.0722f * v[i + 8], 0.f, 0.9f), 0.f});
        }
      }
    }
    // (in shares of the light off the ground outside)
    auto brought = [&](const Out& o) {
      float sum = 0.f;
      int known = 0;
      for (uint32_t c : o.struck) if (cells[c].area > 0.f) { sum += cells[c].gives / cells[c].area; ++known; }
      return known ? sum / float(known) * float(o.struck.size()) / kFar : 0.f;
    };
    for (int bounce = 0; bounce < 3; ++bounce) {
      for (Lit& l : cells) l = {};
      for (const auto& [name, to] : outOf)
        for (const Corner& c : to) { Lit& l = cells[c.cell]; l.area += c.area; l.gives += c.area * c.albedo * (c.out->ground + c.out->sky / 0.15f + c.more); }
      for (auto& [name, to] : outOf) for (Corner& c : to) c.more = brought(*c.out);
    }
    if (std::getenv("ES_CABIN_LIGHT")) {  // (a check aid)
      std::fprintf(stderr, "%s: a cabin's corners: sky, ground, off the cabin; albedo\n", style.model.c_str());
      for (const auto& [name, to] : outOf) {
        float a = 1e-9f, sky = 0, ground = 0, more = 0, albedo = 0;
        for (const Corner& c : to) { a += c.area; sky += c.area * c.out->sky; ground += c.area * c.out->ground; more += c.area * c.more; albedo += c.area * c.albedo; }
        std::fprintf(stderr, "  %-14s %.3f %.3f %.3f  %.3f\n", name.c_str(), sky / a, ground / a, more / a, albedo / a);
      }
    }
    {
      const V3 chest = style.eye + V3{0.25f, 0.f, -0.28f};
      auto& cube = cabinCube_[style.model];
      const V3 ways[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
      for (int k = 0; k < 6; ++k) {
        const Out& o = seesOut(chest, ways[k]);
        cube[size_t(2 * k)] = pane * o.sky; cube[size_t(2 * k + 1)] = pane * (o.ground + brought(o));
      }
    }
    const bool isFormula = (style.body == "formula");
    // the wheels' own shade, front and rear (WheelShade)
    std::optional<WheelShade> shadeOf[2];
    for (int k = 0; k < 2; ++k) {
      const char *rim = k ? "rim_rear" : "rim", *tyre = k ? "tyre_rear" : "tyre";
      if (!parts.count(rim) || !parts.count("tyre")) continue;
      const CarPart& t = parts.count(tyre) ? parts[tyre] : parts["tyre"];
      const CarPart& r = parts[rim];
      if (t.verts.empty() || r.verts.empty()) continue;
      shadeOf[k].emplace(t.maxZ, std::max(r.maxZ, 0.1f), std::max(0.5f * (t.maxY - t.minY), r.maxY + 0.002f));
      shadeOf[k]->add(r.verts, 12);
      if (parts.count("disc")) shadeOf[k]->add(parts["disc"].verts, 12);
    }
    for (auto& [name, part] : parts) {
      const auto& v = part.verts;
      const size_t nv = v.size() / 12;
      std::vector<float> occ(nv, 1.0f);
      if (isGlassPart(name)) {
        // leave at 1.0f
      } else if (name == "disc" || name == "caliper" || name == "upright" || name == "spring" || name == "damper" ||
                 name == "axle_front" || name == "axle_rear" || name == "leaf") {
        std::fill(occ.begin(), occ.end(), 0.55f);
      } else if (name == "arm_lower" || name == "arm_upper") {
        std::fill(occ.begin(), occ.end(), isFormula ? 0.90f : 0.65f);
      } else if (name == "rim" || name == "rim_rear") {
        std::map<std::array<int, 6>, float> seen;
        for (size_t i = 0; i < nv; ++i) {
          // (corners shared by several triangles are asked for once: by place and way, to half a millimetre)
          const float* c = &v[i * 12];
          std::array<int, 6> key;
          for (size_t j = 0; j < 6; ++j) key[j] = int(std::lround(c[j] * (j < 3 ? 2000.f : 20.f)));
          const auto [it, fresh] = seen.try_emplace(key, 0.f);
          const auto& w = shadeOf[name == "rim_rear" ? 1 : 0];
          if (fresh) it->second = w ? manyBounces(w->open({c[0], c[1], c[2]}, {c[3], c[4], c[5]}), 0.4f) : 0.8f;  // (what a wheel gives back: a prior)
          occ[i] = std::max(it->second, 0.05f);
        }
      } else if (name == "tyre" || name == "tyre_rear" || name == "wheel_steer") {
        for (size_t i = 0; i < nv; ++i) {
          const float ny = v[i * 12 + 4];
          occ[i] = (name != "wheel_steer" && ny < -0.3f) ? 0.55f : 0.95f;
        }
      } else if (!posed.count(name)) {
        for (size_t i = 0; i < nv; ++i) {
          occ[i] = queryAo({v[i * 12], v[i * 12 + 1], v[i * 12 + 2]},
                           {v[i * 12 + 3], v[i * 12 + 4], v[i * 12 + 5]});
          if (cabin.count(name)) occ[i] = 1.0f + 0.5f * occ[i];
          // (the paint round a badge's foot: its normal is as long as its share of the sky. Badges.cpp)
          else if (const float l = len({v[i * 12 + 3], v[i * 12 + 4], v[i * 12 + 5]}); l > 0.2f && l < 0.97f && int(std::lround(-2.f - v[i * 12 + 11])) == int(kMatPaint)) occ[i] *= l;
        }
      }
      if (cabin.count(name)) {
        std::vector<float> lit;
        lit.reserve(2 * nv);
        const std::vector<Corner>& at = outOf[name];
        // (the linings are cut from one piece into long slivers, whose corners a hand apart may see quite different things: each takes the
        // middle one of what the lining sees that faces its way within 20 cm)
        const bool lining = name == "headliner" || name == "pillar_lining";
        std::map<uint32_t, std::vector<size_t>> near_;
        if (lining) for (size_t i = 0; i < at.size(); ++i) near_[at[i].cell].push_back(i);
        std::map<uint32_t, std::pair<float, float>> middle;
        for (size_t i = 0; i < at.size(); ++i) {
          const Corner& c = at[i];
          std::pair<float, float> e{c.out->sky, c.out->ground + c.more};
          if (lining) {
            const auto known = middle.find(c.cell);
            if (known != middle.end()) e = known->second;
            else {
              std::vector<float> sky, rest;
              const int way = int(c.cell % 6), x = int(c.cell / 6) % cellsX, y = int(c.cell / 6) / cellsX % cellsY, z = int(c.cell / 6) / (cellsX * cellsY);
              for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int h = -1; h <= 1; ++h) {
                if (x + h < 0 || x + h >= cellsX || y + j < 0 || y + j >= cellsY || z + k < 0 || z + k >= cellsZ) continue;
                const auto in = near_.find(uint32_t((((z + k) * cellsY + y + j) * cellsX + x + h) * 6 + way));
                if (in != near_.end()) for (size_t q : in->second) { sky.push_back(at[q].out->sky); rest.push_back(at[q].out->ground + at[q].more); }
              }
              for (auto* v : {&sky, &rest}) std::nth_element(v->begin(), v->begin() + std::ptrdiff_t(v->size() / 2), v->end());
              e = middle[c.cell] = {sky[sky.size() / 2], rest[rest.size() / 2]};
            }
          }
          lit.push_back(1.f + pane * e.first); lit.push_back(1.f + pane * e.second);
        }
        ms.parts[name] = uploadCar(part.verts, occ, nullptr, &lit);
        continue;
      }
      if (posed.count(name)) { ms.parts[name] = uploadCar(part.verts, occ); continue; }
      Bend bend;
      bend.edge = name.rfind("plate", 0) == 0 ? 0.05f : 0.12f;  // (a plate's letters lie a hair before it)
      const Mesh m = ms.parts[name] = uploadCar(part.verts, occ, &bend, nullptr, name.rfind("plate", 0) == 0);
      bends_.emplace(m.vao, std::move(bend));
    }
    // the wheel's sizes, for the tread, sidewall and disc maps
    if (parts.count("tyre")) { ms.wheelDims[0] = parts["tyre"].maxZ; ms.wheelDims[2] = parts["tyre"].maxY; }
    if (parts.count("rim")) ms.wheelDims[1] = parts["rim"].maxZ;
    if (parts.count("disc")) ms.wheelDims[3] = parts["disc"].maxZ;
    // the two dials (tachometer on the left), for the needles
    if (parts.count("needle") && parts.count("gauges")) {
      dialPlaces(parts["gauges"], ms.dials, ms.dialSize);
    }
    // the headlamps: the centre of each side's lens
    ms.headlamps.clear();
    V3 sum[2] = {{0, 0, 0}, {0, 0, 0}};
    int cnt[2] = {0, 0};
    for (const auto& [name, part] : parts)
      for (size_t i = 0; i + 11 < part.verts.size(); i += 12)
        if (int(std::lround(-2.f - part.verts[i + 11])) == int(kMatHeadlamp)) {
          const int side = part.verts[i + 1] > 0.f ? 0 : 1;
          sum[side] = sum[side] + V3{part.verts[i], part.verts[i + 1], part.verts[i + 2]};
          ++cnt[side];
        }
    if (cnt[0] && cnt[1])
      for (int k = 0; k < 2; ++k) ms.headlamps.push_back(sum[k] * (1.f / float(cnt[k])));
    // and its tail lamps': one in the middle, or a pair, each at the middle of its lens by area (a third stop lamp, high up, aside)
    {
      V3 all[3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
      float area[3] = {0, 0, 0}, low = 1e9f;
      auto lens = [&](auto&& each) {
        for (const auto& [name, part] : parts) {
          if (name.find("reflectors") != std::string::npos) continue;
          const std::vector<float>& v = part.verts;
          auto tri = [&](size_t a, size_t b, size_t c) {
            // (red ones at the back: amber ones signal, and some are at the front)
            if (int(std::lround(-2.f - v[a * 12 + 11])) != int(kMatTaillamp) || v[a * 12] > 0.f || v[a * 12 + 7] > 0.1f * v[a * 12 + 6]) return;
            const V3 p{v[a * 12], v[a * 12 + 1], v[a * 12 + 2]}, q{v[b * 12], v[b * 12 + 1], v[b * 12 + 2]}, s{v[c * 12], v[c * 12 + 1], v[c * 12 + 2]};
            each((p + q + s) * (1.f / 3.f), 0.5f * len(cross(q - p, s - p)));
          };
          for (size_t k = 0; (k + 3) * 12 <= v.size(); k += 3) tri(k, k + 1, k + 2);
        }
      };
      lens([&](V3 m, float) { low = std::min(low, m.z); });
      lens([&](V3 m, float a) {
        if (m.z > low + 0.40f) return;
        const int side = m.y > 0.3f ? 0 : m.y < -0.3f ? 1 : 2;
        all[side] = all[side] + m * a;
        area[side] += a;
      });
      if (area[0] > 0.f && area[1] > 0.f) for (int k = 0; k < 2; ++k) ms.taillamps.push_back(all[k] * (1.f / area[k]));
      else if (area[2] > 0.f) ms.taillamps.push_back(all[2] * (1.f / area[2]));
    }
    // the person at the wheel, the same in every car
    static const bool noDriver = std::getenv("ES_NO_DRIVER") != nullptr;  // (a check aid)
    if (driver_.empty() && !noDriver) {
      std::map<std::string, CarPart> who;
      if (loadCarModel(assetDir() + "/driver.glb", who, &err))
        for (auto& [name, part] : who) {
          for (size_t i = 11; i < part.verts.size(); i += 12) part.verts[i] = -2.f - part.verts[i];
          driver_[name] = uploadCar(part.verts, std::vector<float>(part.verts.size() / 12, 1.4f));  // (over 1: lit as a cabin's parts are)
        }
      else std::fprintf(stderr, "no driver: %s\n", err.c_str());
    }
    for (const auto& [name, mesh] : driver_) ms.parts[name] = mesh;
    // (the furthest any car's wheel is turned, and a little)
    const bool grips = style.body == "formula";
    arms_[style.model].make(style.eye, style.steeringWheel, kWheelTilt, parts.count("wheel_steer") ? parts["wheel_steer"].maxY - 0.0172f : 0.18f, grips, grips ? kGripsLock : 500.f * kDeg, hardParts(parts, style.eye));
    // the lamps for a night stage, over the bonnet
    {
      LampPod pod = makeLampPod(parts, style.body);
      for (size_t i = 11; i < pod.part.verts.size(); i += 12) pod.part.verts[i] = -2.f - pod.part.verts[i];
      if (!pod.lamps.empty()) ms.parts["lamp_pod"] = uploadCar(pod.part.verts, {});
      ms.pod = pod.lamps;
    }
    {
      CarPart cage = makeRollCage(parts, style.body);
      for (size_t i = 11; i < cage.verts.size(); i += 12) cage.verts[i] = -2.f - cage.verts[i];
      if (!cage.verts.empty()) ms.parts["race_cage"] = uploadCar(cage.verts, std::vector<float>(cage.verts.size() / 12, 1.4f));  // (lit as a cabin's parts are)
    }
    {
      CarPart plate = makeSkidPlate(parts, style.body, 0.5f * style.wheelbase);
      for (size_t i = 11; i < plate.verts.size(); i += 12) plate.verts[i] = -2.f - plate.verts[i];
      if (!plate.verts.empty()) ms.parts["skid_plate"] = uploadCar(plate.verts, {});
    }
    // the mirrors' extents: the interior one's, and the outer half of the left door one's head (clear of its stalk)
    for (const auto& [name, part] : parts) {
      if (name != "mirror_int" && name != "mirrors") continue;
      const bool in = name == "mirror_int";
      Box3& b = in ? ms.mirrorIn : ms.mirrorDoor;
      const float from = in ? -1e9f : part.maxY - std::max(mirrorHead(style.body).half, mirrorHead(style.body).reach), under = in ? 0.f : mirrorHead(style.body).under;
      for (size_t i = 0; i + 2 < part.verts.size(); i += 12) {
        const V3 q{part.verts[i], part.verts[i + 1], part.verts[i + 2]};
        if (q.y < from || q.z < under) continue;
        b.lo = {std::min(b.lo.x, q.x), std::min(b.lo.y, q.y), std::min(b.lo.z, q.z)};
        b.hi = {std::max(b.hi.x, q.x), std::max(b.hi.y, q.y), std::max(b.hi.z, q.z)};
      }
    }
    // the panels a livery goes on
    for (const auto& [name, part] : parts) {
      const Box3 b{{part.minX, part.minY, part.minZ}, {part.maxX, part.maxY, part.maxZ}};
      if (name == "door_l" || name == "door_fl") ms.panels.door = b;
      if (name == "bonnet") ms.panels.bonnet = b;
      if (name == "boot") ms.panels.boot = b;
      if (name == "glass") ms.panels.glass = b;
      if (name == "lights_rear")
        for (size_t i = 0; i + 12 <= part.verts.size(); i += 12)
          if (const float* v = &part.verts[i]; v[0] < -1.f && v[1] > 0.30f && v[7] < 0.1f * v[6]) {
            Box3& l = ms.panels.lamp;
            l.lo = {std::min(l.lo.x, v[0]), std::min(l.lo.y, v[1]), std::min(l.lo.z, v[2])};
            l.hi = {std::max(l.hi.x, v[0]), std::max(l.hi.y, v[1]), std::max(l.hi.z, v[2])};
          }
      if (name == "sunroof" || style.body == "fastback") ms.panels.roofGlass = true;
    }
    // the footprint, for the contact shadow: every part fixed to the body,
    // and the underside's height (the body shell's lowest point)
    ms.footMin = {1e9f, 1e9f, 1e9f};
    ms.footMax = {-1e9f, -1e9f, -1e9f};
    for (const auto& [name, part] : parts) {
      if (posed.count(name)) continue;
      for (size_t i = 0; i + 2 < part.verts.size(); i += 12) {
        ms.footMin.x = std::min(ms.footMin.x, part.verts[i]); ms.footMax.x = std::max(ms.footMax.x, part.verts[i]);
        ms.footMin.y = std::min(ms.footMin.y, part.verts[i + 1]); ms.footMax.y = std::max(ms.footMax.y, part.verts[i + 1]);
        if (name == "body") ms.footMin.z = std::min(ms.footMin.z, part.verts[i + 2]);
      }
    }
    if (ms.footMin.z > 1e8f) ms.footMin.z = 0.15f;
    // an open-wheel car: the occlusion is under its floor, not its wings
    if (auto f = parts.find("floor"); f != parts.end()) {
      const CarPart& fl = f->second;
      ms.footMin = {fl.minX, fl.minY, fl.minZ};
      ms.footMax = {fl.maxX, fl.maxY, fl.maxZ};
    }
  } else {
    std::fprintf(stderr, "es-race: car model not loaded (%s); drawing the grey box\n", err.c_str());
  }
  if (ms.screen.fitted()) {
    ms.panels.stripZ = ms.screen.at(0.f, ms.screen.tall - 0.102f).z;
    ms.panels.stripRise = ms.screen.up.z;
    ms.panels.stripWide = ms.screen.wide;
  }
  return ms;
}

// the car models are kept once loaded (several in a mixed race); the player's
// is the active set
const Renderer::ModelSet& Renderer::model(const CarStyle& style) {
  auto it = models_.find(style.dressed());
  // (in the browser one may still be on its way: the player's stands in for it)
  if (it == models_.end() && !modelHere(style))
    if (const auto own = models_.find(style_.dressed()); own != models_.end()) return own->second;
  if (it == models_.end()) it = models_.emplace(style.dressed(), buildModel(style)).first;
  return it->second;
}

void Renderer::useModel(const ModelSet& m) {
  car_ = m.parts;
  style_ = m.style;
  footMin_ = m.footMin;
  footMax_ = m.footMax;
  headlamps_ = m.headlamps;
  wheelDims_[0] = m.wheelDims[0]; wheelDims_[1] = m.wheelDims[1];
  wheelDims_[2] = m.wheelDims[2]; wheelDims_[3] = m.wheelDims[3];
  dials_[0] = m.dials[0]; dials_[1] = m.dials[1]; dialSize_[0] = m.dialSize[0]; dialSize_[1] = m.dialSize[1];
}

bool Renderer::modelHere(const CarStyle& style) const {
  return models_.count(style.dressed()) || fetched(carDir() + "/" + style.model);
}

void Renderer::setCar(const CarStyle& style) {
  // (one still on its way: the last car's shape until it is here; draw() asks)
  carComing_ = models_.count(style_.dressed()) && !modelHere(style);
  coming_ = style;
  if (carComing_) return;
  useModel(model(style));
  style_ = style;
  screen_ = &model(style).screen;  // (the player's: a rival's model is only borrowed to draw it)
}

Renderer::ViewSides::ViewSides(const Mat4& vp) {
  for (int k = 0; k < 5; ++k) {
    const int row = k / 2;
    const float g = k == 4 ? 0.f : k % 2 ? -1.f : 1.f;
    n[k] = {vp.m[3] + g * vp.m[row], vp.m[7] + g * vp.m[4 + row], vp.m[11] + g * vp.m[8 + row]};
    d[k] = vp.m[15] + g * vp.m[12 + row];
    const float l = std::max(len(n[k]), 1e-9f);
    n[k] = n[k] * (1.f / l);
    d[k] /= l;
  }
}

bool Renderer::ViewSides::sees(V3 c, float r) const {
  for (int k = 0; k < 5; ++k)
    if (dot(n[k], c) + d[k] < -r) return false;
  return true;
}

void Renderer::setGuide(const std::vector<float>& paint) {
  guideCount_ = int(paint.size() / Guide::kFloats);
  if (guideCount_ == 0) return;
  if (!guideVao_) {
    glGenVertexArrays(1, &guideVao_); glGenBuffers(1, &guideVbo_);
    glBindVertexArray(guideVao_);
    glBindBuffer(GL_ARRAY_BUFFER, guideVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, Guide::kFloats * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, Guide::kFloats * sizeof(float), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);
  }
  glBindBuffer(GL_ARRAY_BUFFER, guideVbo_);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(paint.size() * sizeof(float)), paint.data(), GL_DYNAMIC_DRAW);
}

void Renderer::setZones(const std::vector<float>& paint) {
  zoneCount_ = int(paint.size() / 6);
  if (zoneCount_ == 0) return;
  if (!zoneVao_) { glGenVertexArrays(1, &zoneVao_); glGenBuffers(1, &zoneVbo_); }
  glBindVertexArray(zoneVao_);
  glBindBuffer(GL_ARRAY_BUFFER, zoneVbo_);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(paint.size() * sizeof(float)), paint.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
  glBindVertexArray(0);
}

void Renderer::drawTrack(const Mat4& vp) {
  const Mat4 I;
  const ViewSides view(vp);
  static std::vector<GLint> first;
  static std::vector<GLsizei> count;
  first.clear();
  count.clear();
  for (const Chunk& c : trackChunks_) {
    if (!view.sees(c.mid, c.reach) || (trackWithin_ > 0.f && len(c.mid - carPos_) - c.reach > trackWithin_)) continue;
    if (!first.empty() && first.back() + count.back() == c.first) count.back() += c.count;
    else { first.push_back(c.first); count.push_back(c.count); }
  }
  glUniformMatrix4fv(uMvp_, 1, GL_FALSE, vp.m);
  glUniformMatrix4fv(uModel_, 1, GL_FALSE, I.m);
  glUniform3f(uTint_, 1.f, 1.f, 1.f);
  glUniform1f(uAlpha_, 1.f);
  glBindVertexArray(track_.vao);
  useGround();
  if (!first.empty()) glMultiDrawArrays(GL_TRIANGLES, first.data(), count.data(), GLsizei(first.size()));
  for (const Pool& p : pools_)
    if (p.mesh.count > 0 && view.sees(p.mesh.mid, p.mesh.reach)) { glBindVertexArray(p.mesh.vao); glDrawArrays(GL_TRIANGLES, 0, p.mesh.count); }
  if (wakePool_ >= 0 && wake_.count > 0) { glBindVertexArray(wake_.vao); glDrawElements(GL_TRIANGLES, wake_.count, GL_UNSIGNED_SHORT, nullptr); }
  glUseProgram(prog_);
}

// a 4x4 course's fords and bogs: still water, or liquid mud, level from bank to bank (the ground hides what is beyond them), in squares
// of a metre; those in the window round the player's car (sim/Wake) are drawn with its waves instead
void Renderer::layPools(const Track& t) {
  for (Pool& p : pools_) { glDeleteBuffers(1, &p.mesh.vbo); glDeleteVertexArrays(1, &p.mesh.vao); }
  pools_.clear();
  wakePool_ = -1;
  if (!t.trail()) return;
  for (size_t k = 0; k < t.trailParts().size(); ++k) {
    const TrailPart& part = t.trailParts()[k];
    if (!part.pool()) continue;
    Pool p;
    p.part = int(k);
    p.level = t.fordLevel(part);
    p.kind = part.kind == TrailPart::Ford ? 2.f : 3.f;
    const float wide = t.tarmacHalf() + 6.f;
    for (float s = part.s0 + 1.f; s < part.s1 - 0.5f; s += 0.4f) {
      const V3 c = t.centre(s);
      const float h = t.heading(s);
      for (float lat = -wide; lat <= wide; lat += 0.4f) p.squares.insert({int(std::floor(c.x - std::sin(h) * lat)), int(std::floor(c.y + std::cos(h) * lat))});
    }
    for (const auto& [x, y] : p.squares)
      for (int c = 0; c < 4; ++c) {
        const std::pair<int, int> at{x + (c & 1), y + (c >> 1)};
        if (p.uv.count(at)) continue;
        const TrackHit q = t.query(float(at.first), float(at.second));
        p.uv[at] = {q.s, q.lateral};
      }
    pools_.push_back(std::move(p));
    fillPool(pools_.back(), 1 << 30, 0);
  }
}

void Renderer::fillPool(Pool& p, int x0, int y0) {
  static std::vector<float> v;
  v.clear();
  constexpr int side = int(Wake::kN * Wake::kCell);
  V3 lo{1e9f, 1e9f, p.level}, hi{-1e9f, -1e9f, p.level};
  for (const auto& [x, y] : p.squares) {
    lo = {std::min(lo.x, float(x)), std::min(lo.y, float(y)), p.level};
    hi = {std::max(hi.x, float(x + 1)), std::max(hi.y, float(y + 1)), p.level};
    if (x >= x0 && x < x0 + side && y >= y0 && y < y0 + side) continue;
    auto P = [&](int i, int j) { const auto& q = p.uv[{x + i, y + j}]; push(v, {float(x + i), float(y + j), p.level}, {0, 0, 1}, {99.f, p.kind, 0.f}, q.first, q.second, 9.f); };
    P(0, 0); P(1, 0); P(1, 1); P(0, 0); P(1, 1); P(0, 1);
  }
  if (!p.mesh.vao) p.mesh = upload(v);
  else {
    glBindBuffer(GL_ARRAY_BUFFER, p.mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_DYNAMIC_DRAW);
    p.mesh.count = int(v.size() / kStride);
  }
  p.mesh.mid = (lo + hi) * 0.5f;
  p.mesh.reach = 0.5f * len(hi - lo) + 1.f;
}

void Renderer::setWake(const Wake& w) {
  Pool* p = nullptr;
  for (Pool& q : pools_) if (q.part == w.pool()) p = &q;
  if (wakePool_ >= 0 && (!p || p->part != wakePool_))
    for (Pool& q : pools_) if (q.part == wakePool_) fillPool(q, 1 << 30, 0);
  if (!p) { wakePool_ = -1; return; }
  constexpr int n = Wake::kN, m = n + 1, per = int(1.f / Wake::kCell + 0.5f);
  if (!wake_.vao) { wake_ = upload(std::vector<float>(size_t(m * m) * kStride, 0.f)); glGenBuffers(1, &wakeEbo_); }
  if (wakePool_ != p->part || wakeAt_[0] != w.x0() || wakeAt_[1] != w.y0()) {
    wakePool_ = p->part; wakeAt_[0] = w.x0(); wakeAt_[1] = w.y0();
    fillPool(*p, w.x0(), w.y0());
    static std::vector<unsigned short> ix;
    ix.clear();
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) {
        if (!p->squares.count({w.x0() + i / per, w.y0() + j / per})) continue;
        const unsigned short a = (unsigned short)(j * m + i), b = a + 1, c = (unsigned short)(b + m), d = (unsigned short)(a + m);
        ix.insert(ix.end(), {a, b, c, a, c, d});
      }
    glBindVertexArray(wake_.vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, wakeEbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(ix.size() * 2), ix.data(), GL_DYNAMIC_DRAW);
    glBindVertexArray(0);
    wake_.count = int(ix.size());
  }
  static std::vector<float> v;
  v.clear();
  auto H = [&](int i, int j) { return i < 0 || j < 0 || i >= n || j >= n ? 0.f : w.height(i, j); };
  auto F = [&](int i, int j) { return i < 0 || j < 0 || i >= n || j >= n ? 0.f : w.foam(i, j); };
  auto uv = [&](int x, int y) { const auto it = p->uv.find({x, y}); return it == p->uv.end() ? std::pair<float, float>{0.f, 0.f} : it->second; };
  for (int j = 0; j < m; ++j)
    for (int i = 0; i < m; ++i) {
      const float a = H(i - 1, j - 1), b = H(i, j - 1), c = H(i - 1, j), d = H(i, j);
      const bool edge = i == 0 || j == 0 || i == n || j == n;
      const V3 nrm = edge ? V3{0, 0, 1} : norm(V3{(a + c - b - d) * 0.5f / Wake::kCell, (a + b - c - d) * 0.5f / Wake::kCell, 1.f});
      const int cx = std::min(i / per, n / per - 1), cy = std::min(j / per, n / per - 1);
      const float fx = float(i - cx * per) / float(per), fy = float(j - cy * per) / float(per);
      const auto q0 = uv(w.x0() + cx, w.y0() + cy), q1 = uv(w.x0() + cx + 1, w.y0() + cy), q2 = uv(w.x0() + cx, w.y0() + cy + 1), q3 = uv(w.x0() + cx + 1, w.y0() + cy + 1);
      auto mixed = [&](float a, float b, float c, float d) { return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy; };
      const std::pair<float, float> q{mixed(q0.first, q1.first, q2.first, q3.first), mixed(q0.second, q1.second, q2.second, q3.second)};
      push(v, {float(w.x0()) + float(i) * Wake::kCell, float(w.y0()) + float(j) * Wake::kCell, p->level + (edge ? 0.f : 0.25f * (a + b + c + d))}, nrm,
           {99.f + 0.25f * (F(i - 1, j - 1) + F(i, j - 1) + F(i - 1, j) + F(i, j)), p->kind, 0.f}, q.first, q.second, 9.f);
    }
  glBindBuffer(GL_ARRAY_BUFFER, wake_.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_DYNAMIC_DRAW);
}

void Renderer::drawChunks(const std::vector<Chunk>& chunks, const Mat4& vp, V3 eye, bool indexed) {
  const ViewSides view(vp);
  static std::vector<std::pair<float, const Chunk*>> seen;
  static std::vector<GLint> first;
  static std::vector<GLsizei> count;
  seen.clear();
  first.clear();
  count.clear();
  // rails, wires and the like are left out once their faces are under a seventh of a pixel wide
  const float px = 0.5f * float(std::max(sceneH_, 1)) * len(V3{vp.m[1], vp.m[5], vp.m[9]});
  for (const Chunk& c : chunks) {
    if (!view.sees(c.mid, c.reach)) continue;
    const float d = std::max(len(c.mid - eye) - c.reach, 0.f);
    if (c.thick * px >= 0.15f * d) seen.push_back({d, &c});
  }
  std::sort(seen.begin(), seen.end());
  for (const auto& [d, c] : seen) {
    if (!first.empty() && first.back() + count.back() == c->first) count.back() += c->count;
    else { first.push_back(c->first); count.push_back(c->count); }
  }
  if (indexed)
    for (size_t k = 0; k < first.size(); ++k) glDrawElements(GL_TRIANGLES, count[k], GL_UNSIGNED_INT, (void*)(uintptr_t(first[k]) * sizeof(unsigned)));
  else if (!first.empty()) glMultiDrawArrays(GL_TRIANGLES, first.data(), count.data(), GLsizei(first.size()));
}

void Renderer::drawScenery(const Mat4& vp, V3 eye) {
  const Mat4 I;
  glUniformMatrix4fv(uMvp_, 1, GL_FALSE, vp.m);
  glUniformMatrix4fv(uModel_, 1, GL_FALSE, I.m);
  glUniform3f(uTint_, 1.f, 1.f, 1.f);
  glUniform1f(uAlpha_, 1.f);
  const bool winter = ground_ && ground_->kind() == TrackKind::Rally && ground_->cover() == Cover::Snow;
  static const GLint lying = glGetUniformLocation(prog_, "uLying");
  if (winter) glUniform1f(lying, 1.f);
  glBindVertexArray(scenery_.vao);
  useScene();
  drawChunks(sceneChunks_, vp, eye, scenery_.indexed);
  glUseProgram(prog_);
  if (winter) glUniform1f(lying, 0.f);
}

// the ground's own program, with everything set as it is in the main one
void Renderer::useShared(unsigned prog, const std::vector<SharedUniform>& shared) {
  glUseProgram(prog);
  gUniforms.copy(shared);
}

void Renderer::useGround() { useShared(groundProg_, groundUniforms_); }
void Renderer::useScene() {
  lightBelow();
  useShared(sceneProg_, sceneUniforms_);
  setBelow(sceneProg_);
}

void Renderer::drawMesh(const Mesh& m, const Mat4& vp, const Mat4& model, V3 tint, float alpha) {
  const Mat4 mvp = vp * model;
  glUniformMatrix4fv(uMvp_, 1, GL_FALSE, mvp.m);
  glUniformMatrix4fv(uModel_, 1, GL_FALSE, model.m);
  glUniform3f(uTint_, tint.x, tint.y, tint.z);
  glUniform1f(uAlpha_, alpha);
  drawCorners(m);
}

// The ground scans' smaller mips, with their contrast kept. Each mip averages four texels, and a road went plain grey some 15 m off.
// In a photograph stones still show there, since each hides and shades its neighbours as it is seen edge on, which a flat picture's
// average leaves out. So each mip's departure from the layer's mean is drawn 1.32 times stronger than the last one's, up to 3 times; the
// slopes of the normals up to 2 (priors). Done once at the start: in the shader it cost 1.4 ms a frame. ES_FLAT_MIPS leaves them plain.
namespace {
enum class Keep { None, Colour, Normal };
void keepDetail(const std::vector<uint8_t>& rgba, int size, int layers, bool colour) {
  static const bool plain = std::getenv("ES_FLAT_MIPS") != nullptr;
  if (plain) return;
  float lin[256];
  std::vector<uint8_t> back(4097);
  for (int i = 0; i < 256; ++i) { const float c = float(i) / 255.f; lin[i] = !colour ? c : c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
  // (by the square root, so that the dark end has steps enough)
  for (int i = 0; i <= 4096; ++i) {
    const float q = float(i) / 4096.f, c = q * q;
    back[size_t(i)] = uint8_t(std::lround(255.f * (!colour ? c : c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.f / 2.4f) - 0.055f)));
  }
  auto code = [&](float c) { return back[size_t(std::sqrt(std::clamp(c, 0.f, 1.f)) * 4096.f + 0.5f)]; };
  for (int l = 0; l < layers; ++l) {
    const uint8_t* src = rgba.data() + size_t(l) * size_t(size) * size_t(size) * 4;
    std::vector<float> at(size_t(size) * size_t(size) * 4);
    double sum[4] = {};
    for (size_t i = 0; i < at.size(); ++i) { at[i] = (i & 3) == 3 ? float(src[i]) / 255.f : lin[src[i]]; sum[i & 3] += at[i]; }
    float mean[4];
    for (int c = 0; c < 4; ++c) mean[c] = float(sum[c] / (double(size) * size));
    float k = 1.f;
    for (int n = size / 2, level = 1; n >= 1; n /= 2, ++level) {
      k = std::min(k * 1.32f, 3.f);
      std::vector<float> half(size_t(n) * size_t(n) * 4);
      std::vector<uint8_t> out(half.size());
      for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
          for (int c = 0; c < 4; ++c) {
            const size_t a = (size_t(2 * y) * size_t(2 * n) + size_t(2 * x)) * 4 + size_t(c), b = a + size_t(2 * n) * 4, o = (size_t(y) * size_t(n) + size_t(x)) * 4 + size_t(c);
            const float v = half[o] = 0.25f * (at[a] + at[a + 4] + at[b] + at[b + 4]);
            if (colour && c < 3) out[o] = code(std::clamp(mean[c] + (v - mean[c]) * k, 0.25f * mean[c], 3.f * mean[c]));
            else out[o] = uint8_t(std::lround(255.f * std::clamp(!colour && c >= 2 ? 0.5f + (v - 0.5f) * std::min(k, 2.f) : v, 0.f, 1.f)));
          }
      glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, l, n, n, 1, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
      at.swap(half);
    }
  }
}
}  // namespace

void Renderer::makeTextures() {
  // four 512² layers, generated and tileable: 0 tarmac (aggregate speckle and
  // patches), 1 grass (blades), 2 gravel (stones), 3 kerb (worn paint). Alpha
  // holds each one's height (0-1), for the shader's bumps.
  const int N = 512;
  std::vector<unsigned char> px(size_t(N) * N * 4 * 4);
  for (int layer = 0; layer < 4; ++layer) {
    const Noise nz{uint32_t(11 + layer * 7)}, fine{uint32_t(97 + layer)};
    for (int y = 0; y < N; ++y)
      for (int x = 0; x < N; ++x) {
        const float u = float(x) / N, v = float(y) / N;
        float r = 0.5f, g = 0.5f, b = 0.5f, h = 0.5f;
        if (layer == 0) {
          // aggregate ~12 mm across (two texels of a 3 m tile) standing proud
          // of the binder between
          const float patch = nz.fbm(u, v, 4, 4), grain = fine.hash(x, y);
          const float stone = nz.smoothAt(u * 256, v * 256, 256), stone2 = fine.smoothAt(u * 128 + 0.5f, v * 128 + 0.5f, 128);
          float l = 0.42f + 0.12f * (patch - 0.5f) + 0.10f * (grain - 0.5f) + 0.05f * (stone - 0.5f);
          if (grain > 0.985f) l += 0.25f;        // bright aggregate
          if (grain < 0.01f) l -= 0.15f;         // pits
          r = g = l; b = l * 1.03f;
          h = 0.15f + 0.45f * stone + 0.3f * stone2 + 0.1f * grain - (grain < 0.01f ? 0.3f : 0.f);
        } else if (layer == 1) {
          const float blade = fine.hash(x, y / 3), clump = nz.fbm(u, v, 8, 4);
          const float l = 0.38f + 0.18f * (clump - 0.5f) + 0.14f * (blade - 0.5f);
          r = l * 0.92f; g = l * 1.1f; b = l * 0.8f;
          h = 0.55f * clump + 0.45f * blade;
        } else if (layer == 2) {
          const float stones = nz.fbm(u, v, 32, 3), grain = fine.hash(x, y);
          const float l = 0.40f + 0.25f * (stones - 0.5f) + 0.12f * (grain - 0.5f);
          r = l * 1.05f; g = l; b = l * 0.9f;
          h = 0.8f * stones + 0.2f * grain;
        } else {
          const float wear = nz.fbm(u, v, 8, 4), grain = fine.hash(x, y);
          const float l = 0.5f - 0.10f * std::max(wear - 0.55f, 0.f) * 4.f + 0.05f * (grain - 0.5f);
          r = g = b = l;
          // the paint's surface, lower where it has worn through
          h = 0.7f - 0.6f * std::clamp((wear - 0.55f) * 4.f, 0.f, 1.f) + 0.1f * grain;
        }
        unsigned char* p = &px[((size_t(layer) * N + y) * N + x) * 4];
        p[0] = (unsigned char)std::clamp(r * 255.f, 0.f, 255.f);
        p[1] = (unsigned char)std::clamp(g * 255.f, 0.f, 255.f);
        p[2] = (unsigned char)std::clamp(b * 255.f, 0.f, 255.f);
        p[3] = (unsigned char)std::clamp(h * 255.f, 0.f, 255.f);
      }
  }
  glGenTextures(1, &surfTex_);
  glBindTexture(GL_TEXTURE_2D_ARRAY, surfTex_);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, N, N, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.f);
  glGetError();  // anisotropy is an extension on some drivers; ignore if refused

  // the cars' detail textures (race/assets/textures, made by make_textures.py):
  // linear RGBA, mipmapped, repeating; without them, flat neutral layers
  {
    TextureArray t;
    std::string err;
    if (!loadTextureArray(assetDir() + "/textures", carDetailLayers(), t, &err)) {
      std::fprintf(stderr, "es-race: car textures not loaded (%s); surfaces plain\n", err.c_str());
      t.size = 1;
      t.layers = int(carDetailLayers().size());
      t.rgba.assign(size_t(t.layers) * 4, 128);
    }
    glGenTextures(1, &carTex_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, carTex_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, t.size, t.size, t.layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.f);
    glGetError();
  }

  // the world's detail textures (w_asphalt, w_gravel, w_grass, w_concrete,
  // w_masonry, w_cladding, w_bark): linear RGBA, mipmapped, repeating
  {
    TextureArray t;
    std::string err;
    if (!loadTextureArray(assetDir() + "/textures", worldDetailLayers(), t, &err)) {
      std::fprintf(stderr, "es-race: world textures not loaded (%s); surfaces plain\n", err.c_str());
      t.size = 1;
      t.layers = int(worldDetailLayers().size());
      t.rgba.assign(size_t(t.layers) * 4, 128);
    }
    glGenTextures(1, &worldTex_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, worldTex_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, t.size, t.size, t.layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.f);
    glGetError();
  }

  // paired full-colour ground maps (wa_* sRGB + height, wn_* linear AO/rough/normal)
  // and RGBA alpha-cutout foliage atlas (f_* sRGB+A, clamp-to-edge)
  auto loadArrayTex = [](unsigned& tex, const std::vector<std::string>& layers, GLint internalFmt, GLint wrap, Keep keep = Keep::None,
                         std::vector<std::vector<CardCorner>>* shapes = nullptr) {
    TextureArray t;
    std::string err;
    if (!loadTextureArray(assetDir() + "/textures", layers, t, &err)) {
      std::fprintf(stderr, "es-race: env texture array not loaded (%s)\n", err.c_str());
      t.size = 1;
      t.layers = int(layers.size());
      t.rgba.assign(size_t(t.layers) * 4, 128);
    }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, internalFmt, t.size, t.size, t.layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    if (shapes) {
      shapes->clear();
      for (int l = 0; l < t.layers; ++l) shapes->push_back(cardOutline(t.rgba.data() + size_t(l) * size_t(t.size) * size_t(t.size) * 4, t.size, cardFlips(l)));
    }
    if (keep != Keep::None && t.size > 1) keepDetail(t.rgba, t.size, t.layers, keep == Keep::Colour);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, wrap);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.f);
    glGetError();
  };
  loadArrayTex(worldAlbTex_, worldAlbedoLayers(), GL_SRGB8_ALPHA8, GL_REPEAT, Keep::Colour);
  loadArrayTex(worldNrmTex_, worldNormalLayers(), GL_RGBA8, GL_REPEAT, Keep::Normal);
  loadArrayTex(foliageTex_, foliageAtlasLayers(), GL_SRGB8_ALPHA8, GL_CLAMP_TO_EDGE, Keep::None, &cardShapes_);
  loadArrayTex(foliageLitTex_, foliageLightLayers(), GL_RGBA8, GL_CLAMP_TO_EDGE);
  // the cars' shadow maps: the sun's or the first key floodlight's, and the second's (Render.h keyS_), a layer each
  glGenTextures(1, &shadowTex_);
  glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex_);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, 2048, 2048, 2, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  for (int k = 0; k < 2; ++k) {
    unsigned& fbo = k ? shadowFbo2_ : shadowFbo_;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex_, 0, k);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  // the scenery's: near the camera and the whole circuit, re-rendered only
  // when the camera moves on or the circuit changes
  for (SceneShadow* m : {&near_, &far_}) {
    glGenTextures(1, &m->tex);
    glBindTexture(GL_TEXTURE_2D, m->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, m->size, m->size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &m->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m->tex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  // the sky's environment cube map: 128 px faces, linear half floats, mips
  // for rough reflections
  glEnableSeamless();
  glGenTextures(1, &envTex_);
  glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
  for (int f = 0; f < 6; ++f)
    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, kFloat3, kEnvSize, kEnvSize, 0, kFloat3Format, GL_FLOAT, nullptr);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_CUBE_MAP, w, GL_CLAMP_TO_EDGE);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
  glGenFramebuffers(1, &envFbo_);
  renderEnvironment(0.f, true);
  // the reflection cube round the player's car: the same format, its size the quality's
  sizeReflections();
  glGenFramebuffers(1, &reflFbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, reflFbo_);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, reflDepth_);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  // skid marks: a dynamic buffer of (pos, colour) vertices
  glGenVertexArrays(1, &skidVao_);
  glGenBuffers(1, &skidVbo_);
  glBindVertexArray(skidVao_);
  glBindBuffer(GL_ARRAY_BUFFER, skidVbo_);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(size_t(SkidMarks::kCapacity) * SkidMarks::kFloats * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
  glVertexAttrib3f(1, 0, 0, 1);
  glVertexAttrib2f(3, 0, 0);
  glVertexAttrib1f(4, -1);
  glVertexAttrib1f(5, 1.f);
  glBindVertexArray(0);
}

namespace {
Mat4 rotAxis(V3 axis, float a) { return Mat4::fromRot(Quat::axisAngle(axis, a).toMat3()); }
Mat4 fromCols(V3 x, V3 y, V3 z) {
  M3 r;
  const V3 c[3] = {x, y, z};
  for (int j = 0; j < 3; ++j) { r.m[0][j] = c[j].x; r.m[1][j] = c[j].y; r.m[2][j] = c[j].z; }
  return Mat4::fromRot(r);
}
const float kSpringOnArm = 0.7f;  // share of the lower arm out from its pivot
}  // namespace

// the sculta car: body parts in the model frame (origin on the ground at the
// middle of the wheelbase), corner parts posed from each wheel's state
// the dents of a car whose model stands at `origin` in its body's frame, for ES_DENTS
static void sendDents(const Damage& dmg, V3 origin, GLint a, GLint b, GLint count) {
  float A[48], Bv[48];
  const int n = dmg.dentCount();
  for (int i = 0; i < n; ++i) {
    const Dent& d = dmg.dents()[size_t(i)];
    const V3 c = d.at - origin;
    A[4 * i] = c.x; A[4 * i + 1] = c.y; A[4 * i + 2] = c.z; A[4 * i + 3] = d.radius;
    Bv[4 * i] = d.dir.x; Bv[4 * i + 1] = d.dir.y; Bv[4 * i + 2] = d.dir.z; Bv[4 * i + 3] = d.depth;
  }
  glUniform4fv(a, n, A);
  glUniform4fv(b, n, Bv);
  glUniform1i(count, n);
}

// a car's place, its model's origin at 0
static V3 modelOrigin(const RaceCar& car) { return {0.5f * (car.hardpoint(0).x + car.hardpoint(2).x), 0, car.spec().modelZ()}; }

// not drawn of a car far off (farCar_): the small parts unseen from there (interior, suspension, brakes)
static bool nearOnly(const char* name) {
  static const char* const kNear[] = {"dash", "dash_roll", "gauges", "headliner", "seats", "wheel_steer", "seals", "handles", "wing_bolts",
                                      "arm_lower", "arm_upper", "spring", "damper", "upright", "caliper", "disc", "leaf",
                                      "seat_inserts", "gauge_marks", "cabin_gloss", "cabin_metal", "cabin_soft",
                                      "cabin_strip", "needle", "pillar_lining", "window_ring"};
  return std::any_of(std::begin(kNear), std::end(kNear), [&](const char* n) { return std::strcmp(n, name) == 0; });
}

// The depth of a car (the model in use), a little back so that it passes itself: what it hides, of the car as of the world behind it, is not
// lit. Only what is solid, stands fixed to the body and is drawn whenever this is (drawModelCar)
void Renderer::solidFirst(const RaceCar& car, const Mat4& vp) {
  static const char* const kSolid[] = {"body", "bonnet", "roof", "boot", "door_l", "door_r", "wing_l", "wing_r", "bumper_front", "bumper_rear",
                                       "door_fl", "door_fr", "door_rl", "door_rr", "tailgate", "cowl", "engine_cover", "front_lid", "rear_fascia", "bumpers",
                                       "dash", "seats", "headliner", "cabin_metal", "cabin_soft", "cabin_gloss", "window_ring", "pillar_trim", "pillar_lining", "arch_lips",
                                      "arch_liners", "lower_trim", "housings", "underbody", "diffuser", "grille_trim", "seat_inserts", "cabin_strip", "splitter", "engine", "gearbox", "frame", "bed_liner"};
  const V3 origin = modelOrigin(car);
  const Mat4 at = Mat4::translate(car.pos()) * Mat4::fromRot(car.rot().toMat3()) * Mat4::translate(origin);
  const ViewSides sides(vp * at);
  static const GLint uMvp = glGetUniformLocation(solidProg_, "uMvp"), uA = glGetUniformLocation(solidProg_, "uDentA"),
                     uB = glGetUniformLocation(solidProg_, "uDentB"), uN = glGetUniformLocation(solidProg_, "uDentN");
  const Mat4 mvp = vp * at;
  glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m);
  const bool dented = car.damage().dentCount() > 0;
  if (dented) sendDents(car.damage(), origin, uA, uB, uN);
  else glUniform1i(uN, 0);
  V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
  auto draw = [&](const char* name) {
    const auto it = car_.find(name);
    if (it == car_.end() || (farCar_ && nearOnly(name))) return;  // (what is not drawn after this would leave a hole)
    const V3 a = it->second.mid - it->second.half, b = it->second.mid + it->second.half;
    lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)};
    hi = {std::max(hi.x, b.x), std::max(hi.y, b.y), std::max(hi.z, b.z)};
    if (it->second.reach > 0.f && !sides.sees(it->second.mid, it->second.reach + 0.3f)) return;
    drawCorners(dented && !farCar_ && !grain_ ? bent(it->second) : it->second);
  };
  for (const char* n : kSolid) draw(n);
  if (hi.x < lo.x) return;
  const V3 mid = (lo + hi) * 0.5f, half = (hi - lo) * 0.5f + V3{0.25f, 0.25f, 0.15f};  // (to spare: set back, a steep edge lies further off than it is)
  solidBox_.push_back(inverse(at * Mat4::translate(mid) * Mat4::scale(half)));  // (drawNear)
}

void Renderer::drawModelCar(const RaceCar& car, const Mat4& vp, bool depthOnly, const CarPose* ghost, float alpha) {
  // what a mirror's picture (some 20 pixels a degree) can't show of a car over 20 m off
  static const char* const kFine[] = {"plate_text", "reflectors", "proj_cups", "spring", "damper", "pillar_trim", "arch_liners",
                                      "seals", "exhaust", "exhaust_core", "diffuser", "plate_rear", "wipers", "mirror_int",
                                      "struts", "lights_reverse", "boot_pocket", "grille_trim", "handles", "headliner",
                                      "lamp_pod", "race_cage", "cockpit_liner", "pod_exits", "radiators", "harness", "underbody", "crash_box"};
  auto draw = [&](const char* name, const Mat4& model) {
    if (mirrorPicture_)
      for (const char* n : kFine)
        if (std::strcmp(n, name) == 0) return;
    if (farCar_ && nearOnly(name)) return;
    auto it = car_.find(name);
    if (it == car_.end()) return;
    // out of the picture: the part's sphere, seen in its own space (0.3 m for dents)
    if (it->second.reach > 0.f && !ViewSides(vp * model).sees(it->second.mid, it->second.reach + 0.3f)) return;
    if (depthOnly) {
      const Mat4 mvp = vp * model;
      glUniformMatrix4fv(uDepthMvp_, 1, GL_FALSE, mvp.m);
      if (castPass_) {
        if (it->second.castCount == 0) return;  // (too small to throw one there)
        glBindVertexArray(it->second.cast);
        glDrawElements(GL_TRIANGLES, it->second.castCount, GL_UNSIGNED_SHORT, nullptr);
        return;
      }
      glBindVertexArray(it->second.vao);
      if (it->second.indexed) glDrawElements(GL_TRIANGLES, it->second.count, GL_UNSIGNED_INT, nullptr);
      else glDrawArrays(GL_TRIANGLES, 0, it->second.count);
    } else {
      const bool plate = std::strncmp(name, "plate_", 6) == 0;
      // in race paint on a circuit a car carries no number plate, only a black panel in its place (a rally car, on roads between its
      // stages, keeps it). With them, a whole grid of one model had one number
      const bool blank = plate && liveried_ && trackKind_ != int(TrackKind::Rally);
      if (blank && std::strcmp(name, "plate_text") == 0) return;
      if (std::strcmp(name, "plate_text") == 0) {
        ModelSet& own = models_.at(style_.dressed());
        const auto [reg, fresh] = own.plates.try_emplace(plateKey_);
        if (fresh) reg->second = upload(plateStrokes(own.plate, registration(plateKey_ + 131u * uint32_t(own.plate.at.empty() ? 0.f : 1000.f * own.plate.at[0].mid.z))));
        drawMesh(reg->second, vp, model, {1, 1, 1}, alpha);
        return;
      }
      // and its trim is black: tan hides shone through the side windows, where a race car's are dark (as far as black: a prior)
      const bool trim = liveried_ && (std::strcmp(name, "seats") == 0 || std::strcmp(name, "seat_inserts") == 0 || std::strcmp(name, "cabin_soft") == 0);
      const auto rear = plate ? car_.find("plate_rear") : car_.end();
      if (rear != car_.end()) glUniform1f(uPlateMid_, rear->second.mid.z);
      drawMesh(!ghost && !farCar_ && !grain_ && !mirrorPicture_ && car.damage().dentCount() > 0 ? bent(it->second) : it->second, vp, model, blank ? V3{0.03f, 0.03f, 0.033f} : trim ? V3{0.10f, 0.15f, 0.25f} : V3{1, 1, 1}, alpha);
      if (rear != car_.end()) glUniform1f(uPlateMid_, 0.f);
    }
  };
  if (!depthOnly) glUniform4fv(uWheel_, 1, wheelDims_);
  const RaceCarSpec& s = car.spec();
  if (!depthOnly) glUniform3f(uTyrePaint_, s.paintedTyres ? 0.62f : 0.f, s.paintedTyres ? (s.slicks ? 0.42f : 0.60f) : 0.f, s.paintedTyres ? (s.slicks ? 0.03f : 0.56f) : 0.f);  // (a single-seater's yellow, else white)
  const M3 R = ghost ? ghost->rot.toMat3() : car.rot().toMat3();
  const V3 origin = modelOrigin(car);
  const float xmid = origin.x;
  const Mat4 B = Mat4::translate(ghost ? ghost->pos : car.pos()) * Mat4::fromRot(R) * Mat4::translate(origin);
  // the dents, for the parts fixed to the body (not the wheels, not the ghost)
  if (!depthOnly && !ghost) groundLight(car, R);
  const Damage& dmg = car.damage();
  const bool dented = !depthOnly && !ghost && dmg.dentCount() > 0;
  if (dented) sendDents(dmg, origin, uDentA_, uDentB_, uDentN_);
  // a broken wing is gone (an open-wheel car's: Damage::frontAero, rearAero)
  const bool noFront = !ghost && dmg.frontAero() < 0.25f, noRear = !ghost && dmg.rearAero() < 0.25f;
  auto isGlass = [](const std::string& n) { return n == "glass" || n == "lamp_glass"; };
  const bool deferGlass = !depthOnly && !ghost;
  const bool wetNow = !depthOnly && !ghost && &car == wetCar_ && !farCar_;
  const bool lively = liveried_ && !depthOnly;
  if (lively) glUniform1f(uLivery_, 1.f);
  if (lively) glUniform4f(uGrime_, car.hardpoint(0).x - xmid, car.hardpoint(2).x - xmid, 0.f, 0.f);  // (where the wheels are, for what they throw up)
  const CarDirt& dirt = car.dirt();
  const bool dirty = !depthOnly && !ghost && dirt.any();
  auto soiled = [&](bool on) {
    if (!dirty) return;
    glUniform4f(uSoil_, on ? dirt.soil[0] : 0.f, on ? dirt.soil[1] : 0.f, on ? dirt.soil[2] : 0.f, on ? dirt.soil[3] : 0.f);
    glUniform4f(uGrime_, car.hardpoint(0).x - xmid, car.hardpoint(2).x - xmid, on ? dirt.dust : 0.f, dirt.washed);
    glUniform3f(uTide_, dirt.tide, on ? dirt.caked : 0.f, std::clamp(4.f * (car.spec().tyre.radius - 0.33f), 0.f, 0.45f));  // (4: a prior)
  };
  static const char* const kInside[] = {"dash", "dash_roll", "gauges", "headliner", "seats", "seat_inserts", "gauge_marks", "cabin_gloss", "cabin_metal",
                                        "cabin_soft", "cabin_strip", "pillar_lining", "window_ring", "cockpit_liner", "harness", "mirror_int"};
  if (!depthOnly) {  // the daylight in its cabin, and which way it points
    static const GLint uCube = glGetUniformLocation(prog_, "uCabinCube");
    const auto cube = cabinCube_.find(style_.model);
    if (cube != cabinCube_.end()) glUniform2fv(uCube, 6, cube->second.data());
    if (farCar_ || mirrorPicture_ || !ground_) glUniform4f(glGetUniformLocation(prog_, "uBelowOn"), R.col(0).x, R.col(0).y, 0.f, 0.f);
  }
  soiled(true);
  draw("body", B);
  // (light that comes in by the windows is stopped by seats and floor. Those are left out of the far cars' shadow map or too near the
  // ground for it, and a low sun came out under the car: a sheet at the height of the seats stands for them)
  if (castPass_ && style_.body != "formula") {
    if (!castSheet_.vao) {
      const float v[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
      glGenVertexArrays(1, &castSheet_.vao);
      glGenBuffers(1, &castSheet_.vbo);
      glBindVertexArray(castSheet_.vao);
      glBindBuffer(GL_ARRAY_BUFFER, castSheet_.vbo);
      glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STATIC_DRAW);
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    }
    constexpr float kIn = 0.18f, kUp = 0.30f;  // in from the outline, up from the underside: priors
    const Mat4 mvp = vp * B * Mat4::translate({footMin_.x + kIn, footMin_.y + kIn, footMin_.z + kUp}) *
                     Mat4::scale({footMax_.x - footMin_.x - 2.f * kIn, footMax_.y - footMin_.y - 2.f * kIn, 1.f});
    glUniformMatrix4fv(uDepthMvp_, 1, GL_FALSE, mvp.m);
    glBindVertexArray(castSheet_.vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  // every other part that is not posed per corner is fixed to the body
  static const char* const kPosed[] = {"body", "tyre", "rim", "tyre_rear", "rim_rear", "disc", "caliper", "upright",
                                       "arm_lower", "arm_upper", "spring", "damper", "wheel_steer",
                                       "axle_front", "axle_rear", "leaf", "needle",
                                       "driver_head", "driver_body", "driver_upper", "driver_fore", "driver_hand_l", "driver_hand_r",
                                       "driver_head_far", "driver_body_far", "driver_upper_far", "driver_fore_far", "driver_hand_l_far", "driver_hand_r_far"};
  // a body may give its rear wheels their own (wider) tyre and rim
  const bool rearOwn = car_.count("tyre_rear") && car_.count("rim_rear");
  auto tyreOf = [&](int i) { return rearOwn && i >= 2 ? "tyre_rear" : "tyre"; };
  auto rimOf = [&](int i) { return rearOwn && i >= 2 ? "rim_rear" : "rim"; };
  for (const auto& [name, mesh] : car_) {
    bool posed = false;
    for (const char* p : kPosed) posed = posed || name == p;
    if (noFront && name == "wing_front") continue;
    const bool pod = name == "lamp_pod";
    if (pod && (ghost || !podFitted(car))) continue;
    if (name == "skid_plate" && !s.plates) continue;
    if (name == "race_cage" && !lively) continue;
    if (noRear && (name == "wing" || name == "wing_paint" || name == "wing_bolts" || name == "number_board")) continue;
    if (depthOnly && style_.body != "formula" && isGlass(name)) continue;
    if (deferGlass && isGlass(name)) continue;
    if (wetNow && screen_ && screen_->fitted() && name == "wipers") continue;  // (they move: below)
    if (mirrorsUp_ && !ghost && !shadowPass_ && name == "mirror_int") continue;  // (drawMirrors gives it a housing that turns with its glass)
    if (posed) continue;
    if (name == "number_board" && !lively) continue;
    const bool whole = lively && name.compare(0, 6, "livery") == 0;  // (the single-seater's own painted panels)
    const bool inlaid = lively && !bare_ && name == "stripes";  // (the muscle car's own stripes give way to the livery's)
    if (!ghost && ((name == "mirrors" && dmg.mirrorOff(0)) || (name == "mirrors_r" && dmg.mirrorOff(1)))) continue;
    const bool plain = lively && (name == "mirrors" || name == "mirrors_r");
    if (plain) glUniform2f(uBandTop_, 1e3f, -1e3f);  // (no bands)
    if (whole || inlaid) glUniform1f(uLiveryPart_, whole ? 1.f : 2.f);
    const bool inside = dirty && std::any_of(std::begin(kInside), std::end(kInside), [&](const char* k) { return name == k; });
    if (inside) soiled(false);
    // (dipped, the pod goes out: only what the main beam's switch lights)
    if (pod && !depthOnly && dipped_) glUniform3f(uLamps_, 0.f, 0.f, 0.f);
    draw(name.c_str(), B);
    if (pod && !depthOnly && dipped_) glUniform3fv(uLamps_, 1, lampsNow_);
    if (inside) soiled(true);
    if (whole || inlaid) glUniform1f(uLiveryPart_, 0.f);
    if (plain) glUniform2f(uBandTop_, bandTop_[0], bandTop_[1]);
  }
  if (lively) glUniform1f(uLivery_, 0.f);
  soiled(false);
  if (dented) glUniform1i(uDentN_, 0);
  // steering wheel: ahead of the driver's seat, tilted 20 degrees
  // (the airbag, once it has fired, hangs from its hub and does not turn with it)
  if (airbag_.count > 0 && !ghost && &car == airbagIn_ && !farCar_ && !depthOnly)
    drawMesh(airbag_, vp, B * Mat4::translate(style_.steeringWheel) * rotAxis({0, 1, 0}, kWheelTilt), {1, 1, 1}, alpha);
  if (wetNow && wipers_.count > 0) drawMesh(wipers_, vp, B, {1, 1, 1}, alpha);
  if (!depthOnly) {
    const auto cube = cabinCube_.find(style_.model);
    if (cube != cabinCube_.end()) glVertexAttrib2f(6, 3.f, 0.f);
  }
  const bool wood = !depthOnly && !farCar_ && (style_.body == "roadster" || style_.body == "muscle");
  static const GLint uWoodRim = glGetUniformLocation(prog_, "uWoodRim");
  if (wood) glUniform1f(uWoodRim, 1.f);
  const bool yoke = !depthOnly && style_.body == "formula";
  if (yoke) glUniform1f(uWoodRim, 2.f);
  draw("wheel_steer", B * Mat4::translate(style_.steeringWheel) * rotAxis({0, 1, 0}, kWheelTilt) *
                          rotAxis({1, 0, 0}, -(ghost ? handwheelRatio(car.spec()) * ghost->steer : handwheelTurn(car))));
  if (wood || yoke) glUniform1f(uWoodRim, 0.f);
  // the driver, their hands on the rim; whoever looks out from under the helmet does not see it
  if (!ghost) {
    const V3 looks = R.transpose().mul(eye_ - car.pos()) - origin;
    const V3 at = style_.eye;
    // (every small triangle of the near ones costs: eight cars with them everywhere were 4 ms a frame. A few metres off, twice that
    // at the best quality, a coarse triangle is some three pixels)
    const float off = len(looks - at);
    const bool within = off < 0.35f, close = !shadowPass_ && !mirrorPicture_ && off < (q_.grass > 30.f ? 9.f : 4.5f);
    auto part = [&](const char* near, const char* far, const Mat4& m, bool fine) { draw(fine ? near : far, m); };
    if (shadowPass_ || !within) part("driver_head", "driver_head_far", B * Mat4::translate(at), close);
    part("driver_body", "driver_body_far", B * Mat4::translate(at), close && !within);
    if (!farCar_ && !mirrorPicture_ && car_.count("driver_fore")) {
      const float turn = handwheelTurn(car), hurry = std::min(0.4f * handwheelRatio(car.spec()) * std::fabs(car.rackSpeed()), 1.f);
      const Mat4 wheel = B * Mat4::translate(style_.steeringWheel) * rotAxis({0, 1, 0}, kWheelTilt);
      auto limb = [&](const char* near, const char* far, V3 top, V3 low) {  // (modelled down -z, its own length)
        const V3 z = norm(top - low), y = norm(cross(z, {1, 0, 0})), x = cross(y, z);
        part(near, far, B * Mat4::translate(top) * fromCols(x, y, z), close);
      };
      const auto plan = arms_.find(style_.model);
      if (plan != arms_.end()) for (int side : {1, -1}) {
        const ArmPose a = plan->second.at(turn, hurry)[side > 0 ? 0 : 1];
        limb("driver_upper", "driver_upper_far", a.shoulder, a.elbow);
        limb("driver_fore", "driver_fore_far", a.elbow, a.wrist);
        if (!depthOnly) glUniform1f(uGlove_, style_.body != "formula" ? 0.f : side > 0 ? 1.f : 2.f);
        part(side > 0 ? "driver_hand_l" : "driver_hand_r", side > 0 ? "driver_hand_l_far" : "driver_hand_r_far",
             wheel * Mat4::translate(a.held) * rotAxis({1, 0, 0}, a.grip) * rotAxis({0, 0, 1}, a.roll), close);
        if (!depthOnly) glUniform1f(uGlove_, 0.f);
      }
    }
  }
  if (!depthOnly) glVertexAttrib2f(6, 0.f, 0.f);
  if (style_.body == "formula" && !ghost && !farCar_ && !depthOnly) {
    wheelScreenVerts_.clear();
    wheelScreen(car.gear(), speedRead(std::fabs(car.speedMs()), kmh_), std::max(car.engineRpm(), 0.f), car.redlineRpm(), wheelScreenVerts_, kmh_ ? "km/h" : "mph");
    uploadLive(wheelScreen_, wheelScreenVerts_, 1.3f);  // (lit as the cabin's parts are)
    drawMesh(wheelScreen_, vp, B * Mat4::translate(style_.steeringWheel) * rotAxis({0, 1, 0}, kWheelTilt) * rotAxis({1, 0, 0}, -handwheelTurn(car)), {1, 1, 1}, alpha);
  }
  // the dials' print, and the needles over its 250 degrees (an electric car's left one is power)
  if (car_.count("needle") && dials_[0].z > 0.f && !depthOnly) {
    if (!farCar_) drawMesh(dialFacesOf(car), vp, B, {1, 1, 1}, alpha);
    if (!farCar_ && !ghost && style_.body == "fastback") drawScreen(car, vp, B, alpha);
    const bool ev = car.electric();
    const DialScale left = ev ? powerScaleKw(car.peakPowerW()) : rpmScale(car.redlineRpm());
    const float reads = ghost ? 0.f : ev ? car.battery().powerW() / 1000.f : std::max(car.engineRpm(), 0.f) / 1000.f;
    const float deg[2] = {dialAngle(left, reads), dialAngle(speedScale(car.topSpeedMs(), kmh_), ghost ? 0.f : speedRead(std::fabs(car.speedMs()), kmh_))};
    for (int i = 0; i < 2; ++i)
      draw("needle", B * Mat4::translate(dials_[i]) * rotAxis({1, 0, 0}, std::clamp(deg[i], -128.f, 132.f) * 0.0174533f) *
                         Mat4::scale({1.f, dialSize_[i] / 0.055f, dialSize_[i] / 0.055f}));  // (the needle is drawn for a 55 mm dial)
  }
  auto drawDeferredGlass = [&]() {
    if (!deferGlass) return;
    if (!car_.count("lamp_glass") && !car_.count("glass")) return;
    if (dented) glUniform1i(uDentN_, dmg.dentCount());
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);
    if (car_.count("lamp_glass")) draw("lamp_glass", B);
    soiled(true);
    // the rain on it: from outside with the glass; from the driver's seat, where the glass itself is not drawn, on its outer
    // face seen from behind
    const V3 lies = R.transpose().mul(eye_ - (ghost ? ghost->pos : car.pos())) - origin;
    const bool within = wetNow && screen_ && screen_->fitted() && len(lies - screen_->org) < 1.6f && dot(lies - screen_->org, screen_->out) < 0.f;
    if (wetNow && !within) wetGlass(R);
    int nCracks = 0;
    if (dmg.goneMask()) glUniform1i(uGone_, dmg.goneMask());
    if (screen_ && screen_->fitted()) {
      float at[8];
      for (const Crack& c : dmg.crack()) {
        if (c.much <= 0.f) continue;
        const V3 q = screen_->at(0.9f * c.u * screen_->wide, c.v * screen_->tall);
        at[4 * nCracks] = q.x; at[4 * nCracks + 1] = q.y; at[4 * nCracks + 2] = q.z; at[4 * nCracks + 3] = c.much;
        ++nCracks;
      }
      if (nCracks > 0) {
        glUniform4fv(uCrack_, nCracks, at);
        glUniform1i(uCrackN_, nCracks);
        glUniform3f(glGetUniformLocation(prog_, "uPaneUp"), screen_->up.x, screen_->up.y, screen_->up.z);
      }
    }
    const bool net = car.spec().windowNet && style_.body != "roadster";
    static const GLint uNet = glGetUniformLocation(prog_, "uNet");
    if (net) glUniform1f(uNet, 1.f);
    if (lively) glUniform1f(uLivery_, 1.f);  // (the strip across the windscreen)
    if (car_.count("glass")) draw("glass", B);
    if (lively) glUniform1f(uLivery_, 0.f);
    if (net) glUniform1f(uNet, 0.f);
    if (within) {
      wetGlass(R);
      glUniform1f(uDrops_, glass_.drying() > 0.f || nCracks > 0 ? 1.001f + glass_.drying() : 0.f);
      glEnable(GL_CULL_FACE);
      glCullFace(GL_FRONT);
      if ((glass_.drying() > 0.f || nCracks > 0) && car_.count("glass")) draw("glass", B);
      glCullFace(GL_BACK);
    }
    if (wetNow) glUniform1f(uDrops_, 0.f);
    if (dmg.goneMask()) glUniform1i(uGone_, 0);
    if (nCracks > 0) glUniform1i(uCrackN_, 0);
    soiled(false);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    if (dented) glUniform1i(uDentN_, 0);
  };
  if (ghost) {
    // the ghost's wheels at static ride, steered and turning
    for (int i = 0; i < 4; ++i) {
      const Mat4 side = rotAxis({0, 0, 1}, (i % 2) ? 3.14159265f : 0.f);
      const V3 hp = car.hardpoint(i) - origin;
      const Mat4 at = B * Mat4::translate({hp.x, hp.y, s.tyre.radius - s.bodyUp}) * rotAxis({0, 0, 1}, i < 2 ? ghost->steer : 0.f);
      const Mat4 spin = rotAxis({0, 1, 0}, i < 2 ? ghost->spinF : ghost->spinR);
      draw(tyreOf(i), at * spin * side);
      draw(rimOf(i), at * spin * side);
      draw("disc", at * spin * side);
      draw("caliper", at * side);
    }
    return;
  }

  const M3 Rt = R.transpose();
  // a truck's solid axles: each follows its two wheels, on leaf springs whose eyes
  // are fixed to the frame and whose middles are clamped to the axle
  const bool solidAxles = car_.count("axle_front") && car_.count("axle_rear");
  auto between = [&](const char* name, V3 top, V3 low) {  // modelled down -z from its top, length 1
    const V3 d = low - top, z = norm(d) * -1.f, y = norm(cross(z, {1, 0, 0})), x = cross(y, z);
    draw(name, B * Mat4::translate(top) * fromCols(x, y, z) * Mat4::scale({1, 1, len(d)}));
  };
  if (solidAxles)
    for (int a = 0; a < 2; ++a) {
      const V3 l = Rt.mul(car.wheel(2 * a).centre - car.pos()) - origin;
      const V3 r = Rt.mul(car.wheel(2 * a + 1).centre - car.pos()) - origin;
      const V3 mid = (l + r) * 0.5f;
      const float roll = std::atan2(l.z - r.z, l.y - r.y);
      draw(a == 0 ? "axle_front" : "axle_rear", B * Mat4::translate(mid) * rotAxis({1, 0, 0}, roll));
      for (float sy : {1.f, -1.f}) {
        const float y = sy * style_.leafY, axleZ = mid.z + y * std::tan(roll);
        const float drop = std::fmax(style_.leafEyeZ - axleZ - 0.055f, 0.02f);
        draw("leaf", B * Mat4::translate({mid.x, y, style_.leafEyeZ}) * Mat4::scale({1, 1, drop}));
        between("damper", {mid.x - 0.14f, y - sy * 0.10f, style_.leafEyeZ + style_.leafDamper}, {mid.x - 0.09f, y + sy * 0.06f, axleZ - 0.02f});
      }
    }
  for (int i = 0; i < 4; ++i) {
    const WheelState& w = car.wheel(i);
    const bool right = (i % 2) == 1;
    const float sideSign = right ? -1.f : 1.f;
    auto flip = [&](V3 v) { return right ? V3{-v.x, -v.y, v.z} : v; };
    const Mat4 side = rotAxis({0, 0, 1}, right ? 3.14159265f : 0.f);
    // wheel centre now and at static ride, in the model frame
    const V3 wc = Rt.mul(w.centre - car.pos()) - origin;
    const V3 hp = car.hardpoint(i) - origin;
    const V3 wc0{hp.x, hp.y, s.tyre.radius};
    const Mat4 steer = rotAxis({0, 0, 1}, w.steerAngle);
    // a bent corner leans its wheel by the camber it was given; a broken one
    // hangs (~17 deg: a look, not a measure)
    const float lean = car.damage().broken(i) ? 0.3f : std::fabs(car.damage().camber(i));
    const Mat4 atWheel = B * Mat4::translate(wc) * steer * rotAxis({1, 0, 0}, right ? -lean : lean);
    const float onRim = depthOnly ? 0.f : std::max({0.8f * dirt.soil[i], 0.6f * dirt.dust, 0.95f * dirt.caked}), onTyre = depthOnly ? 0.f : std::max({0.8f * w.tyreDirt, 0.7f * onRim, std::min(1.5f * dirt.dust, 0.6f)});  // (dust takes to rubber first: a prior)
    if (onTyre > 0.f) glUniform1f(uGrit_, onTyre);
    static const GLint uFoot = glGetUniformLocation(prog_, "uTyreFoot");
    const bool stands = !depthOnly && w.grounded;
    if (stands) {
      const V3 up = R.col(2) * (1.f / s.tyre.radius);
      glUniform4f(uFoot, up.x, up.y, up.z, dot(eye_ - w.contact, up));
    }
    draw(tyreOf(i), atWheel * rotAxis({0, 1, 0}, w.spinAngle) * side);
    if (stands) glUniform4f(uFoot, 0.f, 0.f, 0.f, 0.f);
    if (onTyre > 0.f) glUniform1f(uGrit_, onRim);
    if (lively) glUniform1f(uLivery_, 0.4f);  // (under a half: no race paint, but a raced car's brake dust)
    draw(rimOf(i), atWheel * rotAxis({0, 1, 0}, w.spinAngle) * side);
    if (lively) glUniform1f(uLivery_, 0.f);
    if (onTyre > 0.f) glUniform1f(uGrit_, 0.f);
    draw("disc", atWheel * rotAxis({0, 1, 0}, w.spinAngle) * side);
    draw("caliper", atWheel * side);
    if (solidAxles) continue;
    draw("upright", atWheel * side);
    // arms: from the fixed inner pivot to the ball joint on the upright
    auto arm = [&](const char* name, V3 inner0, V3 ball0, float len0) {
      const V3 inner = wc0 + flip(inner0), ball = wc + flip(ball0), v = ball - inner;
      const float a = std::atan2(sideSign * v.z, sideSign * v.y);
      draw(name, B * Mat4::translate(inner) * rotAxis({1, 0, 0}, a) * side * Mat4::scale({1, len(v) / len0, 1}));
      return inner + v * kSpringOnArm;
    };
    const V3 springLow = arm("arm_lower", style_.lowerInner, style_.lowerBall, style_.lowerLen);
    arm("arm_upper", style_.upperInner, style_.upperBall, style_.upperLen);
    // spring and damper: modelled down -z from the top mount, length 1
    const V3 top = wc0 + flip(style_.springTop), d = springLow - top;
    const V3 z = norm(d) * -1.f, y = norm(cross(z, {1, 0, 0})), x = cross(y, z);
    const Mat4 coil = B * Mat4::translate(top) * fromCols(x, y, z) * Mat4::scale({1, 1, len(d)});
    draw("spring", coil);
    draw("damper", coil);
  }
  drawDeferredGlass();
}

void Renderer::setLamps(float running, float brake, float reverse) {
  lampsNow_[0] = running; lampsNow_[1] = brake; lampsNow_[2] = reverse;
  glUniform3fv(uLamps_, 1, lampsNow_);
}

void Renderer::drawCar(const RaceCar& car, const Mat4& vp, bool depthOnly) {
  if (!car_.empty()) {
    drawModelCar(car, vp, depthOnly);
    if (!depthOnly) glUniform4f(glGetUniformLocation(prog_, "uBelowOn"), 0.f, 0.f, 0.f, 0.f);
    return;
  }
  auto draw = [&](const Mesh& m, const Mat4& model, V3 tint) {
    if (depthOnly) {
      const Mat4 mvp = vp * model;
      glUniformMatrix4fv(uDepthMvp_, 1, GL_FALSE, mvp.m);
      glBindVertexArray(m.vao);
      glDrawArrays(GL_TRIANGLES, 0, m.count);
    } else {
      drawMesh(m, vp, model, tint);
    }
  };
  const M3 R = car.rot().toMat3();
  const Mat4 body = Mat4::translate(car.pos()) * Mat4::fromRot(R);
  const RaceCarSpec& s = car.spec();
  const float cg = -s.modelZ();
  // lower body and cabin (narrower than the track and riding above the wheel
  // centres, so the wheels show)
  draw(cube_, body * Mat4::translate({0, 0, 0.36f + 0.25f - cg}) * Mat4::scale({4.3f, 1.42f, 0.5f}), {0.75f, 0.12f, 0.10f});
  draw(cube_, body * Mat4::translate({-0.35f, 0, 0.86f + 0.22f - cg}) * Mat4::scale({2.0f, 1.3f, 0.44f}), {0.12f, 0.14f, 0.18f});
  for (int i = 0; i < 4; ++i) {
    const WheelState& wh = car.wheel(i);
    const Quat q = car.rot().mul(Quat::axisAngle({0, 0, 1}, wh.steerAngle)).mul(Quat::axisAngle({0, 1, 0}, wh.spinAngle));
    const float r = s.tyre.radius;
    draw(wheel_, Mat4::translate(wh.centre) * Mat4::fromRot(q.toMat3()) * Mat4::scale({r, 0.25f, r}), {1, 1, 1});
  }
}

// the sky into the cube map's six faces (GL face order and orientation), then
// its mips; with projectLight, also the sky light on matte surfaces (read back
// from a 16 px mip: a one-off stall)

void Renderer::setWeather(float wetness, bool raining, float soak, float snow) {
  soak_ = soak;
  const bool cloud = raining || snow > 0.f;
  if (cloud != rain_) envDirty_ = true;
  wet_ = wetness;
  rain_ = cloud;
  snow_ = snow;
}

void Renderer::setTurf(PressedTurf& t, V3 eye) {
  if (!t.window(eye.x, eye.y, turfBytes_)) return;
  glActiveTexture(GL_TEXTURE0 + kTurfUnit);
  const bool made = !turfTex_;
  if (made) glGenTextures(1, &turfTex_);
  glBindTexture(GL_TEXTURE_2D, turfTex_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (made) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8_SNORM, PressedTurf::kWindow, PressedTurf::kWindow, 0, GL_RG, GL_BYTE, turfBytes_.data());
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_REPEAT);
    for (GLenum f : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, f, GL_LINEAR);
  } else {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PressedTurf::kWindow, PressedTurf::kWindow, GL_RG, GL_BYTE, turfBytes_.data());
  }
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::setRuts(Ruts* r, V3 eye) {
  const float on = r && !r->empty() ? 1.f : 0.f;
  if (on > 0.f || rutOn_ > 0.f) {
    glUseProgram(groundProg_);
    glUniform3f(glGetUniformLocation(groundProg_, "uRutsAt"), eye.x, eye.y, on > 0.f ? (r->coarse ? 2.f : 1.f) : 0.f);
    glUseProgram(prog_);
  }
  rutOn_ = on;
  if (on <= 0.f || !r->window(eye.x, eye.y, rutBytes_)) return;
  glActiveTexture(GL_TEXTURE0 + kRutUnit);
  const bool made = !rutTex_;
  if (made) glGenTextures(1, &rutTex_);
  glBindTexture(GL_TEXTURE_2D, rutTex_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (made) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8_SNORM, Ruts::kWindow, Ruts::kWindow, 0, GL_RED, GL_BYTE, rutBytes_.data());
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_REPEAT);
    for (GLenum f : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, f, GL_LINEAR);
  } else {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Ruts::kWindow, Ruts::kWindow, GL_RED, GL_BYTE, rutBytes_.data());
  }
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::setRubber(const TrackRubber& r, bool grimy) {
  grimy_ = grimy;
  if (!r.on()) { rubberNs_ = 0; return; }
  if (r.version() == rubberSeen_ && r.across() == rubberNl_ && r.along() == rubberNs_) return;
  const bool fresh = !rubberTex_ || r.across() != rubberNl_ || r.along() != rubberNs_;
  rubberNl_ = r.across(); rubberNs_ = r.along(); rubberSeen_ = r.version();
  if (!rubberTex_) glGenTextures(1, &rubberTex_);
  glBindTexture(GL_TEXTURE_2D, rubberTex_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (fresh) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, rubberNl_, rubberNs_, 0, GL_RGB, GL_UNSIGNED_BYTE, r.bytes().data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  } else {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rubberNl_, rubberNs_, GL_RGB, GL_UNSIGNED_BYTE, r.bytes().data());
  }
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

// (the ground's mean colour round a car; a tarmac stage: half road, half wood's floor; snow: a prior)
static V3 liesRound(const Track* g) {
  if (!g || g->kind() != TrackKind::Rally) return {0.11f, 0.12f, 0.11f};
  return g->cover() == Cover::Snow ? V3{0.66f, 0.68f, 0.71f} : g->cover() == Cover::Tarmac ? V3{0.12f, 0.11f, 0.08f} : V3{0.19f, 0.16f, 0.11f};
}

void Renderer::groundLight(const RaceCar& car, const M3& R) {
  auto U = [&](const char* n) { return glGetUniformLocation(prog_, n); };
  const V3 f = R.col(0), sun = lightDir_;
  const bool on = ground_ && !farCar_ && !mirrorPicture_;
  glUniform4f(U("uBelowOn"), f.x, f.y, on ? 1.f : 0.f, 0.f);
  if (!on) return;
  // (as the sky's shader lights its mean ground)
  const float sunLit = 0.8f * lightCol_.y * std::max(sun.z, 0.f) / 0.84f, skyLit = 0.2f * day_.skyLevel, wet = std::max(wet_, rain_ && snow_ <= 0.f ? 1.f : 0.f);
  const V3 box = car.spec().boxSize;
  GroundLight now = GroundLight::at(*ground_, stands_.get(), car.pos(), f, 0.5f * box.x, 0.5f * box.y, 1.3f, sun, sunLit, skyLit, wet);
  const auto it = below_.find(&car);
  if (it == below_.end()) {
    if (below_.size() > 64) below_.clear();
    below_[&car] = now;
  } else {
    for (size_t k = 0; k < 4; ++k) now.side[k] = it->second.side[k] = it->second.side[k] + (now.side[k] - it->second.side[k]) * 0.12f;
  }
  const V3 mean = liesRound(ground_.get()) * ((rain_ && snow_ <= 0.f ? 0.67f : 1.f) * (sunLit + skyLit));
  float d[12];
  for (size_t k = 0; k < 4; ++k) { const V3 q = now.side[k] - mean; d[3 * k] = q.x; d[3 * k + 1] = q.y; d[3 * k + 2] = q.z; }
  glUniform3fv(U("uBelow"), 4, d);
}

void Renderer::lightBelow() {
  if (!belowMap_) return;
  GroundMap& g = *belowMap_;
  const bool fresh = belowSun_.x == 0.f && belowSun_.y == 0.f && belowSun_.z == 0.f;
  if (belowSun_.x != lightDir_.x || belowSun_.y != lightDir_.y || belowSun_.z != lightDir_.z) {
    if (fresh || belowRow_ >= g.n) belowRow_ = 0;  // (one begun is finished first: the hour may be turning under the player's finger)
    if (belowRow_ == 0) belowSun_ = lightDir_;
  }
  if (belowRow_ >= g.n) return;
  const int to = fresh ? g.n : belowRow_ + 8;
  g.light(stands_.get(), belowSun_, belowRow_, to);
  belowRow_ = to;
  if (belowRow_ < g.n) return;
  g.bounce(belowSun_);
  const size_t all = size_t(g.n) * size_t(g.n);
  std::vector<float> px(all * 12);
  for (size_t k = 0; k < all; ++k) {
    px[4 * k] = g.colour[k].x; px[4 * k + 1] = g.colour[k].y; px[4 * k + 2] = g.colour[k].z; px[4 * k + 3] = g.sun[k];
    px[4 * (all + k)] = g.height[k];
    const V3 at = g.at(int(k) % g.n, int(k) / g.n);
    px[4 * (all + k) + 1] = 0.001f * floodMap_.at(at.x, at.y);
    px[4 * (all + k) + 2] = g.sky[k]; px[4 * (all + k) + 3] = g.skyUp[k];
    px[4 * (2 * all + k)] = g.round[k].x; px[4 * (2 * all + k) + 1] = g.round[k].y; px[4 * (2 * all + k) + 2] = g.round[k].z;
    px[4 * (2 * all + k) + 3] = g.roundSun[k];
  }
  if (!belowTex_) glGenTextures(1, &belowTex_);
  glActiveTexture(GL_TEXTURE0 + kBelowUnit);
  glBindTexture(GL_TEXTURE_2D_ARRAY, belowTex_);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA16F, g.n, g.n, 3, 0, GL_RGBA, GL_FLOAT, px.data());
  glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D_ARRAY, w, GL_CLAMP_TO_EDGE);
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::setBelow(unsigned p) {
  auto U = [&](const char* n) { return glGetUniformLocation(p, n); };
  // (a sampler always has its own unit: two kinds on one is an error)
  glUniform1i(U("uBelowMap"), kBelowUnit);
  static const bool off = std::getenv("ES_NO_BELOW") != nullptr;
  if (!belowMap_ || !belowTex_ || off) { glUniform4f(U("uBelowBox"), 0.f, 0.f, 1.f, 0.f); return; }
  const GroundMap& g = *belowMap_;
  glUniform4f(U("uBelowBox"), g.x0, g.y0, 1.f / g.side, float(g.n));
  const float sunLit = 0.8f * lightCol_.y * std::max(lightDir_.z, 0.f) / 0.84f, skyLit = 0.2f * day_.skyLevel, wet = std::max(wet_, rain_ && snow_ <= 0.f ? 1.f : 0.f);
  const V3 mean = liesRound(ground_.get()) * ((rain_ && snow_ <= 0.f ? 0.67f : 1.f) * (sunLit + skyLit));
  glUniform3f(U("uBelowMean"), mean.x, mean.y, mean.z);
  glUniform4f(U("uBelowLit"), sunLit, skyLit, 1.f - 0.33f * wet, floodOn_ ? 1000.f * 0.85f / 1.01e5f : 0.f);  // (kFs floodLight's units)
}

void Renderer::swapWet(WetOn& w) {
  std::swap(screen_, w.screen);
  std::swap(wipersOf_, w.wipersOf);
  std::swap(wetCar_, w.car);
  std::swap(glass_, w.glass);
  std::swap(wipers_, w.wipers);
  std::swap(wipersAt_, w.at);
}

void Renderer::setGlass(const RaceCar& car, const WetGlass& g) {
  wetCar_ = &car;
  glass_ = g;
  if (!screen_ || !screen_->fitted()) { wipers_.count = 0; return; }
  if (wipers_.count > 0 && wipersOf_ == screen_ && wipersAt_ == g.swept()) return;
  wipersOf_ = screen_;
  wipersAt_ = g.swept();
  screen_->blades(wipersAt_, wiperVerts_);
  uploadLive(wipers_, wiperVerts_, 0.9f);
}

// the glass's rain, for the pane about to be drawn (R: the car's)
void Renderer::wetGlass(const M3& R) {
  const float wet = glass_.drying();
  glUniform1f(uDrops_, wet);
  if (wet <= 0.f || !screen_) return;
  auto U = [&](const char* n) { return glGetUniformLocation(prog_, n); };
  const Windscreen& w = *screen_;
  const bool any = w.fitted();
  glUniform4f(U("uPaneO"), w.org.x, w.org.y, w.org.z, any ? w.at(0.f, w.tall).x - 0.25f : -1e3f);
  const V3 up = any ? w.up : V3{-0.7f, 0.f, 0.7f};
  glUniform3f(U("uPaneUp"), up.x, up.y, up.z);
  float m[9];
  for (int c = 0; c < 3; ++c) { const V3 k = R.col(c); m[3 * c] = k.x; m[3 * c + 1] = k.y; m[3 * c + 2] = k.z; }
  glUniformMatrix3fv(U("uBodyR"), 1, GL_FALSE, m);
  using G = WetGlass;
  auto three = [&](const char* n, auto of) { glUniform3f(U(n), of(G::Front), of(G::Side), of(G::Rear)); };
  three("uCaught", [&](G::Pane p) { return glass_.caught(p); });
  three("uCatch", [&](G::Pane p) { return glass_.rate(p); });
  three("uRanDown", [&](G::Pane p) { return glass_.ran(p, false); });
  three("uRanAir", [&](G::Pane p) { return glass_.ran(p, true); });
  float a[8];
  for (int i = 0; i < 2; ++i) { a[4 * i] = w.wiper[i].u; a[4 * i + 1] = w.wiper[i].v; a[4 * i + 2] = w.wiper[i].inner; a[4 * i + 3] = w.wiper[i].reach; }
  glUniform4fv(U("uWipA"), 2, a);
  glUniform4f(U("uWipB"), w.wiper[0].rest, w.wiper[0].top, w.wiper[1].rest, w.wiper[1].top);
  glUniform3f(U("uWipT"), glass_.phase(), glass_.turning(), glass_.idle());
}

// a mesh made afresh as it moves, from a CarPart's vertices; lit: how open to the sky (past 1: as the cabin's parts are)
void Renderer::uploadLive(Mesh& m, const std::vector<float>& verts, float lit) {
  constexpr size_t kCar = 13;
  const size_t n = verts.size() / 12;
  std::vector<float> buf(n * kCar);
  for (size_t i = 0; i < n; ++i) {
    std::copy_n(&verts[12 * i], 12, &buf[kCar * i]);
    buf[kCar * i + 11] = -2.f - verts[12 * i + 11];
    buf[kCar * i + 12] = lit;
  }
  if (!m.vao) {
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    const int size[6] = {3, 3, 3, 2, 1, 1}, off[6] = {0, 3, 6, 9, 11, 12};
    for (int i = 0; i < 6; ++i) {
      glEnableVertexAttribArray(GLuint(i));
      glVertexAttribPointer(GLuint(i), size[i], GL_FLOAT, GL_FALSE, kCar * sizeof(float), (void*)(uintptr_t(size_t(off[i]) * sizeof(float))));
    }
  }
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(buf.size() * sizeof(float)), buf.data(), GL_DYNAMIC_DRAW);
  glBindVertexArray(0);
  m.count = int(n);
}

// the electric car's middle screen: the circuit, the car on it, the battery
void Renderer::drawScreen(const RaceCar& car, const Mat4& vp, const Mat4& B, float alpha) {
  if (!ground_) return;
  if (!screenMapMade_) {
    screenMapMade_ = true;
    const int n = 160;
    std::vector<V3> places;
    for (int i = 0; i < n; ++i) places.push_back(ground_->centre(ground_->length() * float(i) / float(n)));
    std::vector<float> v;
    screenMapOf_ = circuitMap(places, ground_->kind() != TrackKind::Rally, v);
    uploadLive(screenMap_, v, 1.3f);  // (lit as the cabin's parts are)
    v.clear();
    circuitDot(v);
    uploadLive(screenDot_, v, 1.3f);
  }
  const int percent = car.electric() ? int(std::lround(100.f * car.battery().soc())) : 100;
  const auto [it, fresh] = screenCharge_.try_emplace(percent);
  if (fresh) {
    std::vector<float> v;
    batteryFace(0.01f * float(percent), v);
    uploadLive(it->second, v, 1.3f);
  }
  drawMesh(screenMap_, vp, B, {1, 1, 1}, alpha);
  drawMesh(screenDot_, vp, B * Mat4::translate(screenMapOf_.on(car.pos())), {1, 1, 1}, alpha);
  drawMesh(it->second, vp, B, {1, 1, 1}, alpha);
}

const Renderer::Mesh& Renderer::dialFacesOf(const RaceCar& car) {
  const bool ev = car.electric();
  const DialScale speed = speedScale(car.topSpeedMs(), kmh_), left = ev ? powerScaleKw(car.peakPowerW()) : rpmScale(car.redlineRpm());
  char key[96];
  std::snprintf(key, sizeof key, "%s %d %d %.2f %.0f %.0f", style_.model.c_str(), int(ev), int(kmh_), ev ? 0.f : car.redlineRpm() / 1000.f, left.hi, speed.hi);
  const auto [it, fresh] = dialFaces_.try_emplace(key);
  if (fresh) {
    std::vector<float> v;
    dialFace(left, ev ? 1e9f : car.redlineRpm() / 1000.f, ev ? "kW" : "x1000", dials_[0], dialSize_[0], v);
    dialFace(speed, 1e9f, kmh_ ? "km/h" : "mph", dials_[1], dialSize_[1], v);
    uploadLive(it->second, v, 1.3f);  // (lit as the cabin's parts are)
  }
  return it->second;
}

void Renderer::setAirbag(const RaceCar& car, float t, V3 eye) {
  airbagIn_ = &car;
  if (t < 0.f) { airbag_.count = 0; airbagAt_ = t; return; }
  // (slack, and nobody near it: as it was)
  if (airbag_.count > 0 && airbagAt_ > 1.2f && t >= airbagAt_ && len(eye - airbagEye_) < 0.004f) return;
  airbagAt_ = t;
  airbagEye_ = eye;
  const float c = std::cos(kWheelTilt), s = std::sin(kWheelTilt);
  Airbag::cloth(t, {c * eye.x - s * eye.z, eye.y, s * eye.x + c * eye.z}, airbagCloth_);
  uploadLive(airbag_, airbagCloth_, 1.45f);  // (lit as the cabin's parts are)
}

void Renderer::setKnocked(const std::vector<FallenBoard>& knocked) {
  if (!scenery_.vbo) return;
  std::vector<const FallenBoard*> want(boardRange_.size(), nullptr);
  for (const FallenBoard& b : knocked)
    if (b.index >= 0 && size_t(b.index) < want.size()) want[size_t(b.index)] = &b;
  for (size_t i = 0; i < want.size(); ++i) {
    // (as it was drawn last: standing, lying still, or on its way)
    const int state = !want[i] ? 0 : want[i]->still() ? 2 : 1;
    if (state == boardState_[i] && state != 1) continue;
    boardState_[i] = state;
    std::vector<float> v = boardVerts_[i];
    if (want[i]) {
      const FallenBoard& b = *want[i];
      const V3 foot = boardFoot_[i], face{std::cos(boardFace_[i]), std::sin(boardFace_[i]), 0.f};
      for (size_t k = 0; k + 12 <= v.size(); k += 12) {
        const V3 p = foot + b.move(V3{v[k], v[k + 1], v[k + 2]} - foot, face), n = b.move({v[k + 3], v[k + 4], v[k + 5]}, face, true);
        v[k] = p.x; v[k + 1] = p.y; v[k + 2] = p.z;
        v[k + 3] = n.x; v[k + 4] = n.y; v[k + 5] = n.z;
      }
    }
    // the chunks it is in reach as far as it has flown
    const int from = int(boardRange_[i].first / 12), to = from + int(v.size() / 12);
    for (Chunk& c : sceneChunks_) {
      if (c.first >= to || c.first + c.count <= from) continue;
      for (size_t k = 0; k + 12 <= v.size(); k += 12) c.reach = std::max(c.reach, len(V3{v[k], v[k + 1], v[k + 2]} - c.mid) + 0.1f);
    }
    glBindBuffer(GL_ARRAY_BUFFER, scenery_.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, GLintptr(boardRange_[i].first * sizeof(float)), GLsizeiptr(v.size() * sizeof(float)), v.data());
  }
}

void Renderer::setWater(const TrackWater& tw) {
  waterHalf_ = tw.halfWidth();
  // every eighth frame: the water changes over seconds
  const bool resized = tw.across() != waterNl_ || tw.along() != waterNs_;
  if (!resized && (waterFrame_++ & 7) != 0) return;
  if (!waterTex_) glGenTextures(1, &waterTex_);
  glBindTexture(GL_TEXTURE_2D, waterTex_);
  if (resized) {
    waterNl_ = tw.across();
    waterNs_ = tw.along();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, waterNl_, waterNs_, 0, GL_RED, GL_FLOAT, tw.cells().data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  } else {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, waterNl_, waterNs_, GL_RED, GL_FLOAT, tw.cells().data());
  }
  waterInvT_ = 1.f / tw.params().textureMm;
  waterAny_ = tw.mean() > 0.f;
}

void Renderer::setDaylight(const Daylight& dIn, float artificialLux, bool lampPod) {
  Daylight d = dIn;
  if (rain_) {
    // overcast: no direct sun, the light on the ground a fifth of a clear
    // sky's (overcast daylight 10-20 klux against ~100 klux clear; a prior
    // within that) and the sky's own glow nearly what it was
    d.sunColour = d.sunColour * 0.03f;
    d.moonColour = d.moonColour * 0.03f;
    d.lux *= 0.2f;
  }
  if (d.hour != day_.hour) envDirty_ = true;
  day_ = d;
  // the moon takes over once the sun has set. Forty times over and a little blue, for an eye used to the dark makes out what a
  // picture exposed for lamps does not (priors, as for the stars)
  const bool night = d.elevation < -1.f;
  lightDir_ = night ? d.moonDir : d.sunDir;
  lightCol_ = night ? V3{d.moonColour.x * 0.80f, d.moonColour.y * 0.97f, d.moonColour.z * 1.45f} * 40.f : d.sunColour;
  // the floodlights come on as the sun sets; then the eye adapts to the lit
  // track (~350 lux of its ~800: night stays darker than day; a prior)
  floodOn_ = !floodLamps_.empty() && d.elevation < 3.f;  // (a forest stage has none: headlamps alone)
  // (beside them the moon's light is a thousandth part, and its shadows cost 2 ms of a frame)
  if (night && floodOn_) lightCol_ = {0.f, 0.f, 0.f};
  // (and to a rally car's extra lamps, more again: a prior, as the others are)
  const bool extra = d.lux < 1000.f && !dipped_ && lampPod && car_.count("lamp_pod");
  // (snow sends back some four times what a gravel road does, 0.8 of the light against 0.2, and the lamps light it in the middle of the picture: burnt out
  // white, if the eye did not adapt to it. Three times: a prior)
  const float back = ground_ && ground_->kind() == TrackKind::Rally && ground_->cover() == Cover::Snow ? 3.f : 1.f;
  const float lux = d.lux + (floodOn_ ? 350.f : back * (extra ? 2.2f * artificialLux : artificialLux));
  exposure_ = exposureFor(lux);
  // the eye makes up for cloud by day almost wholly; exposureFor holds back, for the sake of evenings and nights
  // (nor by a clear evening: photographs of one had what the sun still lit 1.3 to 1.5 times as bright as ours, 2026-12-27; by midday it is 1)
  exposure_ *= overcastLift(lux);
  dark_ = d.lux < 1000.f;
  // full daylight a third of a stop up: at 1 the brightest twentieth of the noon stills began at 146 of 255, race photographs' at 133 to 253, 187 in
  // the middle (DESIGN 16.58)
  if (!rain_) { const float t = std::clamp((lux - 15e3f) / 50e3f, 0.f, 1.f); exposure_ *= 1.f + (ground_ && ground_->cover() == Cover::Snow ? 0.13f : 0.28f) * t * t * (3.f - 2.f * t); }  // (half of it over snow, which lies at the top of the camera's range and lost its relief: a prior, after picture 08)
  dayExposure_ = exposure_;
}

// the hour's light, for whichever program is in use (names it lacks are ignored)
void Renderer::setLightUniforms(unsigned p) {
  // (locations looked up once per program and name: by the literal's address)
  auto U = [&](const char* name) {
    auto it = lightLocs_.find({p, name});
    if (it != lightLocs_.end()) return it->second;
    const int l = glGetUniformLocation(p, name);
    lightLocs_[{p, name}] = l;
    return l;
  };
  // (the sky knows the sun itself; everything under it, whichever of sun and moon lights it)
  const V3 ld = p == skyProg_ ? day_.sunDir : lightDir_, lc = p == skyProg_ ? day_.sunColour : lightCol_;
  glUniform3f(U("sunDir"), ld.x, ld.y, ld.z);
  glUniform3f(U("uSunCol"), lc.x, lc.y, lc.z);
  glUniform1i(U("uShadeMap"), kShadeUnit);
  const float blown = float(domeClock_ - shadeMade_);
  glUniform4f(U("uShadeBox"), shadeFrom_.x + kCloudWind[0] * blown, shadeFrom_.y + kCloudWind[1] * blown, 1.f / kShadeSide, cloudShadeTex_ && !rain_ ? 1.f : 0.f);
  glActiveTexture(GL_TEXTURE0 + kShadeUnit);
  glBindTexture(GL_TEXTURE_2D, cloudShadeTex_);
  glActiveTexture(GL_TEXTURE0);
  glUniform1f(U("uExposure"), exposure_);
  glUniform1f(U("uSkyLevel"), day_.skyLevel);
  glUniform1f(U("uDusk"), day_.dusk);
  glUniform1i(U("uCover"), ground_ && ground_->kind() == TrackKind::Rally ? int(ground_->cover()) : 0);
  // what lies round a car: a road and its verge, or a stage's gravel with the wood's floor beside it (two parts to one, the
  // scans' own mean colours: make_ground.py); a third darker wet
  const V3 lies = liesRound(ground_.get()) * (rain_ && snow_ <= 0.f ? 0.67f : 1.f);
  glUniform3f(U("uGround"), lies.x, lies.y, lies.z);
  const V3 moon = moonDirection(day_.hour);
  glUniform3f(U("uMoon"), moon.x, moon.y, moon.z);
  const float hp[9] = {headWorld_[0].x, headWorld_[0].y, headWorld_[0].z, headWorld_[1].x, headWorld_[1].y, headWorld_[1].z, podWorld_.x, podWorld_.y, podWorld_.z};
  glUniform3fv(U("uHeadPos"), 3, hp);
  glUniform1i(U("uLampN"), podOn_ ? 3 : 2);
  glUniform3f(U("uHeadF"), headF_.x, headF_.y, headF_.z);
  glUniform3f(U("uHeadL"), headL_.x, headL_.y, headL_.z);
  glUniform3f(U("uHeadU"), headU_.x, headU_.y, headU_.z);
  glUniform1f(U("uHeadOn"), headOn_ ? 1.f : 0.f);
  glUniform1f(U("uHeadMain"), mainBeam() ? 1.f : 0.f);
  glUniform1f(U("uFloodOn"), floodOn_ ? 1.f : 0.f);
  glUniform1f(U("uWet"), wet_);
  glUniform1f(U("uSoak"), soak_);
  glUniform1f(U("uRain"), rain_ ? 1.f : 0.f);
  glUniform1f(U("uClock"), clock_);
  glUniform3f(U("uTufts"), grassAt_.x, grassAt_.y, q_.grass > 0.f ? q_.grass : 1.f);
  glUniform1f(U("uWaterHalf"), waterHalf_);
  glUniform1f(U("uRoadHalf"), roadHalf_);
  glUniform1f(U("uLapLen"), ground_ ? ground_->length() : 0.f);
  glUniform1f(U("uOuter"), outer_);
  glUniform2f(U("uApron"), apron_[0], apron_[1]);
  if (ground_ && ground_->pitLane().exists) {
    const Track::PitLane& pl = ground_->pitLane();
    const float len = std::fmod(pl.to - pl.from + ground_->length(), ground_->length());
    glUniform4f(U("uPit"), pl.side, pl.inner, pl.outer, pl.paved);
    glUniform4f(U("uPitS"), pl.from, len, pitBays_, std::fmod(pl.limit - pl.from + ground_->length(), ground_->length()));
  } else {
    glUniform4f(U("uPit"), 1.f, 0.f, 0.f, 0.f);
  }
  glUniform4f(U("uWaterDim"), float(waterNl_), float(waterNs_), waterInvT_, waterTex_ && waterNs_ > 0 && waterAny_ ? 1.f : 0.f);
  glUniform1i(U("uWater"), 7);
  glUniform4fv(U("uStandBox"), 1, standBox_);
  if (wet_ > 0.f) {
    std::vector<const Span*> near;
    for (const Span& b : spans_) if (len(b.at - eye_) < 260.f) near.push_back(&b);
    std::sort(near.begin(), near.end(), [&](const Span* a, const Span* b) { return len(a->at - eye_) < len(b->at - eye_); });
    float A[12] = {}, Bv[12] = {};
    for (size_t i = 0; i < std::min(near.size(), size_t(3)); ++i) {
      const Span& b = *near[i];
      A[4 * i] = b.at.x; A[4 * i + 1] = b.at.y; A[4 * i + 2] = b.at.z + b.lo; A[4 * i + 3] = b.at.z + b.hi;
      Bv[4 * i] = b.through.x; Bv[4 * i + 1] = b.through.y; Bv[4 * i + 2] = b.half; Bv[4 * i + 3] = b.tone;
    }
    glUniform4fv(U("uSpanA"), 3, A);
    glUniform4fv(U("uSpanB"), 3, Bv);
  }
  glActiveTexture(GL_TEXTURE16);
  glBindTexture(GL_TEXTURE_2D, standTex_);
  glUniform4f(U("uRubberDim"), float(rubberNl_), float(rubberNs_), grimy_ ? 1.f : 0.f, rubberTex_ && rubberNs_ > 0 ? 1.f : 0.f);
  glUniform1i(U("uRubber"), 8);
  glActiveTexture(GL_TEXTURE8);
  glBindTexture(GL_TEXTURE_2D, rubberTex_);
  glActiveTexture(GL_TEXTURE7);
  glBindTexture(GL_TEXTURE_2D, waterTex_);
  glActiveTexture(GL_TEXTURE0);
  float kp[16], ka[16];
  for (int k = 0; k < 4; ++k) {
    kp[4 * k] = key_[k].pos.x; kp[4 * k + 1] = key_[k].pos.y; kp[4 * k + 2] = key_[k].pos.z; kp[4 * k + 3] = 0.f;
    ka[4 * k] = key_[k].aim.x; ka[4 * k + 1] = key_[k].aim.y; ka[4 * k + 2] = key_[k].aim.z; ka[4 * k + 3] = floodK_;
  }
  glUniform4fv(U("uKeyPos"), 4, kp);
  glUniform4fv(U("uKeyAim"), 4, ka);
  glUniform4fv(U("uReflPts"), 16, reflPts_);
  glUniform4fv(U("uCarLamps"), 10, carLamps_);
  glUniform4fv(U("uBodyAt"), 5, bodyAt_);
  glUniform4fv(U("uBodyTo"), 5, bodyTo_);
  glUniform4fv(U("uBodyCol"), 15, bodyCol_);
  glUniform3f(U("uCarPos"), carPos_.x, carPos_.y, carPos_.z);
  auto keyW = [&](int i) { return floodOn_ && i < keyN_ ? keyW_[i] : 0.f; };
  glUniform4f(U("uKeyW"), keyW(0), keyW(1), keyW(2), keyW(3));
  glUniform2f(U("uKeyS"), keyS_[0], keyS_[1]);
  glUniformMatrix4fv(U("uLightVp2"), 1, GL_FALSE, lightVp2_.m);
  glUniform1i(U("uKeyN"), floodOn_ ? keyN_ : 0);
  glUniform1f(U("uKeyShadow"), keyShadow_ ? 1.f : 0.f);
  glUniform1f(U("uFarCars"), farCars_);
  glUniform4fv(U("uFarBox"), 1, farBox_);
  glUniform1i(U("uOilN"), int(std::min<size_t>(oil_.size(), 8)));
  glUniform4fv(U("uOilA"), 8, oilA_);
  glUniform4fv(U("uOilB"), 8, oilB_);
  glUniform4f(U("uFloodBox"), floodBox_[0], floodBox_[1], floodBox_[2], floodBox_[3]);
  glUniform1i(U("uFlood"), 6);
  glActiveTexture(GL_TEXTURE6);
  glBindTexture(GL_TEXTURE_2D, floodTex_);
  glActiveTexture(GL_TEXTURE0);
}

constexpr float kDomeIn = 2.f;  // s a new dome takes to come in
// how far the eye has gone over the clouds since a dome was made
V3 Renderer::domeOff(int k, double now, V3 eye) const {
  const float ago = float(now - domeMade_[k]);
  return {eye.x - domeEye_[k].x - kCloudWind[0] * ago, eye.y - domeEye_[k].y - kCloudWind[1] * ago, 0.f};
}

// The dome of clouds: whole at once for a new hour, then made again behind the scenes, a strip a frame, as they
// drift and the car goes on beneath them; the new one comes in over 2 s.
void Renderer::growClouds(double now, V3 eye) {
  constexpr int kStrips = 256;
  if (!cloudProg_ || rain_) return;
  const bool turned = dot(lightDir_, domeSun_) < 0.99999f || domeGround_ != ground_.get();
  if (!domeTex_[0]) {
    const std::vector<uint8_t> px = cloudShape();
    glActiveTexture(GL_TEXTURE0 + kDomeUnit);
    glGenTextures(1, &shapeTex_);
    glBindTexture(GL_TEXTURE_3D, shapeTex_);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 64, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, w, GL_REPEAT);
    glGenTextures(2, domeTex_);
    for (unsigned d : domeTex_) {
      glBindTexture(GL_TEXTURE_2D, d);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, kDomeSize, kDomeSize, 0, GL_RGBA, GL_FLOAT, nullptr);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glGenFramebuffers(1, &domeFbo_);
    const std::vector<uint8_t> thin = cirrusShape();
    glGenTextures(1, &fibreTex_);
    glBindTexture(GL_TEXTURE_2D, fibreTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 512, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, thin.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_REPEAT);
    glGenTextures(1, &cloudShadeTex_);
    glBindTexture(GL_TEXTURE_2D, cloudShadeTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, kShadeSize, kShadeSize, 0, GL_RGBA, GL_FLOAT, nullptr);
    for (GLenum w : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, w, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_CLAMP_TO_EDGE);
  }
  int strips = 1;
  if (turned) {
    domeSun_ = lightDir_;
    domeGround_ = ground_.get();
    domeStrip_ = 0; strips = kStrips;
  } else if (domeStrip_ >= kStrips) {
    if (domeComing_ && now - domeDone_ > kDomeIn) { domeNow_ = 1 - domeNow_; domeComing_ = false; }
    // (made anew as soon as what it shows is stale: the clouds a fifth of their height from where they were seen, or 40 s of growing old)
    static const double every = std::getenv("ES_DOME_EVERY") ? std::atof(std::getenv("ES_DOME_EVERY")) : 40.0;  // (checks)
    const V3 off = domeOff(domeNow_, now, eye);
    if (domeComing_ || (now - domeMade_[domeNow_] < every && std::hypot(off.x, off.y) < 250.f)) strips = 0;
    else domeStrip_ = 0;
  }
  // the ground's shade holds as it drifts, until the wind or the road has taken the car toward its edge
  const float sx = shadeFrom_.x + kCloudWind[0] * float(now - shadeMade_), sy = shadeFrom_.y + kCloudWind[1] * float(now - shadeMade_);
  const bool shade = turned || std::max(std::fabs(sx + 0.5f * kShadeSide - eye.x), std::fabs(sy + 0.5f * kShadeSide - eye.y)) > 0.25f * kShadeSide;
  if (strips == 0 && !shade) return;
  if (strips > 0 && domeStrip_ == 0) { domeMade_[1 - domeNow_] = now; domeEye_[1 - domeNow_] = eye; }
  const int into = 1 - domeNow_;
  GLint fbo = 0, vp[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
  glGetIntegerv(GL_VIEWPORT, vp);
  glBindFramebuffer(GL_FRAMEBUFFER, domeFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, domeTex_[into], 0);
  glViewport(0, 0, kDomeSize, kDomeSize);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_SCISSOR_TEST);
  glUseProgram(cloudProg_);
  glActiveTexture(GL_TEXTURE0 + kDomeUnit);
  glBindTexture(GL_TEXTURE_3D, shapeTex_);
  glUniform1i(glGetUniformLocation(cloudProg_, "uShape"), kDomeUnit);
  static const float much = std::getenv("ES_CUMULUS") ? float(std::atof(std::getenv("ES_CUMULUS"))) : 1.f;  // (checks)
  glUniform1f(glGetUniformLocation(cloudProg_, "uMuch"), much);
  glUniform3f(glGetUniformLocation(cloudProg_, "uTo"), domeSun_.x, domeSun_.y, domeSun_.z);
  // (each place and hour its own sky)
  const float place = ground_ ? ground_->length() : 0.f;
  const float px = std::fmod(place * 37.f + day_.hour * 5100.f, 60000.f), py = std::fmod(place * 91.f + day_.hour * 2900.f, 60000.f);
  glBindVertexArray(skyVao_);
  if (shade) {
    shadeFrom_ = {eye.x - 0.5f * kShadeSide, eye.y - 0.5f * kShadeSide, 0.f};
    shadeMade_ = now;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, cloudShadeTex_, 0);
    glViewport(0, 0, kShadeSize, kShadeSize);
    glScissor(0, 0, kShadeSize, kShadeSize);
    glUniform3f(glGetUniformLocation(cloudProg_, "uWhen"), px, py, float(now));
    glUniform3f(glGetUniformLocation(cloudProg_, "uShadeFrom"), shadeFrom_.x, shadeFrom_.y, kShadeSide);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    std::vector<float> back(size_t(kShadeSize) * kShadeSize * 4);
    glReadPixels(0, 0, kShadeSize, kShadeSize, GL_RGBA, GL_FLOAT, back.data());
    shadeHere_.resize(back.size() / 4);
    for (size_t k = 0; k < shadeHere_.size(); ++k) shadeHere_[k] = back[4 * k];
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, domeTex_[into], 0);
    glViewport(0, 0, kDomeSize, kDomeSize);
  }
  glUniform3f(glGetUniformLocation(cloudProg_, "uShadeFrom"), 0.f, 0.f, 0.f);
  glUniform3f(glGetUniformLocation(cloudProg_, "uWhen"), px + domeEye_[into].x, py + domeEye_[into].y, float(domeMade_[into]));
  const int high = kDomeSize / kStrips;
  // (in pieces even when it is all wanted: a graphics processor held too long by one draw is taken for hung)
  for (int k = 0; k < strips; k += 32) {
    glScissor(0, (domeStrip_ + k) * high, kDomeSize, std::min(32, strips - k) * high);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (strips > 32) glFlush();
  }
  if (strips > 0 && (domeStrip_ += strips) >= kStrips) { domeDone_ = now; domeComing_ = !turned; }
  if (turned) domeNow_ = into;
#if !ES_WEB
  if (static const char* to = std::getenv("ES_DOME"); to && turned) {  // (checks: the dome as floats)
    std::vector<float> px(size_t(kDomeSize) * kDomeSize * 4);
    const auto a = std::chrono::steady_clock::now();
    glFinish();
    std::fprintf(stderr, "dome: %.0f ms left to wait\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    glReadPixels(0, 0, kDomeSize, kDomeSize, GL_RGBA, GL_FLOAT, px.data());
    if (FILE* f = std::fopen(to, "wb")) { std::fwrite(px.data(), 4, px.size(), f); std::fclose(f); }
  }
#endif
  glDisable(GL_SCISSOR_TEST);
  glEnable(GL_DEPTH_TEST);
  glBindTexture(GL_TEXTURE_3D, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(fbo));
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  glUseProgram(prog_);
}

// how much of the sun gets past the clouds to a place (the shaders' cloudShade)
float Renderer::cloudShadeAt(V3 p) const {
  if (rain_ || shadeHere_.empty()) return 1.f;
  const float blown = float(domeClock_ - shadeMade_), u = (p.x - shadeFrom_.x - kCloudWind[0] * blown) / kShadeSide * kShadeSize - 0.5f,
              v = (p.y - shadeFrom_.y - kCloudWind[1] * blown) / kShadeSide * kShadeSize - 0.5f;
  const int i = std::clamp(int(u), 0, kShadeSize - 2), j = std::clamp(int(v), 0, kShadeSize - 2);
  const float a = std::clamp(u - float(i), 0.f, 1.f), b = std::clamp(v - float(j), 0.f, 1.f);
  auto at = [&](int x, int y) { return shadeHere_[size_t(y) * kShadeSize + size_t(x)]; };
  return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b;
}

// the eye makes up for a cloud's shade as it does for an overcast (overcastLift), held back to the power 0.75 as exposureFor is, since what lies beyond is
// still sunlit, and not at once: 1.5 s (both priors; at a half, a car parked under a cloud was printed at half the brightness of one in the sun)
void Renderer::adaptToShade(V3 at) {
  if (rain_ || dark_) { exposure_ = dayExposure_; return; }
  const float direct = 0.85f * 3.14159f * 37900.f * lightCol_.y * std::max(lightDir_.z, 0.f), share = std::clamp(direct / std::max(day_.lux, 1.f), 0.f, 0.95f);
  const float lux = day_.lux * (1.f - share * (1.f - cloudShadeAt(at))), want = std::pow(std::max(overcastLift(lux) * exposureFor(lux) / (overcastLift(day_.lux) * exposureFor(day_.lux)), 1.f), 0.75f);
  const double dt = domeClock_ - adaptedAt_;
  adaptedAt_ = domeClock_;
  if (dt < 0.0 || dt > 1.0) lift_ = want;
  else lift_ += (want - lift_) * (1.f - std::exp(-float(dt) / 1.5f));
  exposure_ = dayExposure_ * lift_;
}

// (for the sky's program, in use)
void Renderer::setClouds(double now, V3 eye) {
  auto U = [&](const char* n) { return glGetUniformLocation(skyProg_, n); };
  const int next = 1 - domeNow_;
  if (!skyTex_ || skyHour_ != day_.hour) {  // (32-bit numbers handed over, half floats kept)
    skyHour_ = day_.hour;
    const SkyTable t = skyTable(std::max(day_.elevation, 0.5f));
    std::vector<float> px;
    px.reserve(t.at.size() * 4);
    for (const V3& v : t.at) for (float c : {v.x / 37.9f, v.y / 37.9f, v.z / 37.9f, 1.f}) px.push_back(c);
    if (!skyTex_) glGenTextures(1, &skyTex_);
    glActiveTexture(GL_TEXTURE0 + kSkyUnit);
    glBindTexture(GL_TEXTURE_2D, skyTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, SkyTable::kAcross, SkyTable::kUp, 0, GL_RGBA, GL_FLOAT, px.data());
    for (GLenum w : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, w, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_CLAMP_TO_EDGE);
  }
  glUniform1i(U("uSkyTable"), kSkyUnit);
  glUniform1i(U("uDome"), kDomeUnit);
  glUniform1i(U("uDomeNext"), kDomeUnit + 1);
  const V3 a = domeOff(domeNow_, now, eye), b = domeOff(next, now, eye);
  glUniform4f(U("uDomeOff"), a.x, a.y, b.x, b.y);
  glUniform2f(U("uDomeAt"), domeComing_ ? std::clamp(float(now - domeDone_) / kDomeIn, 0.f, 1.f) : 0.f, domeTex_[0] && !rain_ ? 1.f : 0.f);
  // (each place and hour has its own share of it, from none to over half the sky: a prior)
  const float some = std::sin((ground_ ? ground_->length() : 0.f) * 0.37f + day_.hour * 1.7f);
  const char* set = std::getenv("ES_CIRRUS");  // (checks)
  glUniform1i(U("uFibres"), kFibreUnit);
  glUniform2f(U("uHigh"), !fibreTex_ || rain_ ? 0.f : set ? float(std::atof(set)) : std::clamp(0.30f + 0.45f * some, 0.f, 0.75f), float(std::fmod(now, 36000.0)));
  glActiveTexture(GL_TEXTURE0 + kFibreUnit);
  glBindTexture(GL_TEXTURE_2D, fibreTex_);
  glUniform3f(U("uCloudSun"), lightCol_.x, lightCol_.y, lightCol_.z);
  for (int k = 0; k < 2; ++k) {
    glActiveTexture(GL_TEXTURE0 + kDomeUnit + unsigned(k));
    glBindTexture(GL_TEXTURE_2D, domeTex_[k == 0 ? domeNow_ : next]);
  }
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::renderEnvironment(float time, bool projectLight) {
  static const V3 fwd[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  static const V3 up[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
  GLint prevFbo = 0, vp[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  glGetIntegerv(GL_VIEWPORT, vp);
  glBindFramebuffer(GL_FRAMEBUFFER, envFbo_);
  glViewport(0, 0, kEnvSize, kEnvSize);
  glDisable(GL_DEPTH_TEST);
  glUseProgram(skyProg_);
  setLightUniforms(skyProg_);
  glUniform1f(uSkyTime_, time);
  setClouds(domeClock_, domeAt_);
  glUniform1f(uSkyLinear_, 1.f);
  glBindVertexArray(skyVao_);
  const Mat4 proj = Mat4::perspective(kPi / 2.f, 1.f, 0.1f, 10.f);
  for (int f = 0; f < 6; ++f) {
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, envTex_, 0);
    const Mat4 inv = inverse(proj * Mat4::lookAt({0, 0, 0}, fwd[f], up[f]));
    glUniformMatrix4fv(uSkyInvVp_, 1, GL_FALSE, inv.m);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(prevFbo));
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
  if (projectLight) {
    const int level = 3, n = kEnvSize >> level;
    std::vector<float> px(size_t(n) * n * 3);
    SH9 sh;
    for (int f = 0; f < 6; ++f) {
#if ES_WEB
      // (a texture is read there through a framebuffer, four numbers a pixel)
      static std::vector<float> four;
      four.resize(size_t(n) * n * 4);
      GLint fbo = 0;
      glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
      glBindFramebuffer(GL_FRAMEBUFFER, envFbo_);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, envTex_, level);
      glReadPixels(0, 0, n, n, GL_RGBA, GL_FLOAT, four.data());
      glBindFramebuffer(GL_FRAMEBUFFER, GLuint(fbo));
      for (size_t i = 0; i < size_t(n) * n; ++i) for (size_t c = 0; c < 3; ++c) px[3 * i + c] = four[4 * i + c];
#else
      glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, level, GL_RGB, GL_FLOAT, px.data());
#endif
      for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
          const float u = (i + 0.5f) / n * 2.f - 1.f, v = (j + 0.5f) / n * 2.f - 1.f;
          const float* p = &px[(size_t(j) * n + i) * 3];
          const V3 d = cubeDir(f, u, v);
          sh.add(d, V3{p[0], p[1], p[2]}, cubeTexelSolidAngle(u, v, n));
        }
    }
    V3 k[9];
    sh.ambientCoeffs(k);
    // the air lights up under the moon as under the sun, and gives about as much as a moon this low does direct (a prior; the
    // picture of the sky has it in nightGlow). Cloud spreads it: what lightCol_ lost to it comes from here
    if (day_.elevation < -1.f) k[0] = k[0] + V3{0.6f, 0.95f, 1.5f} * (lightCol_.y * 0.25f / 0.282095f * (rain_ ? 20.f : 1.f));
    for (int i = 0; i < 9; ++i) { sh_[3 * i] = k[i].x; sh_[3 * i + 1] = k[i].y; sh_[3 * i + 2] = k[i].z; }
  }
}

void Renderer::drawSurround(const Mat4& vp, V3 c, V3 ahead, float reach, float time, float linearOut) {
  const Mat4 I;
  glDisable(GL_DEPTH_TEST);
  glUseProgram(skyProg_);
  glUniform1f(uSkyTime_, time);
  glUniform1f(uSkyLinear_, linearOut);
  const Mat4 inv = inverse(vp);
  glUniformMatrix4fv(uSkyInvVp_, 1, GL_FALSE, inv.m);
  glBindVertexArray(skyVao_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glEnable(GL_DEPTH_TEST);
  glUseProgram(prog_);
  static const GLint linOut = glGetUniformLocation(prog_, "uLinearOut");
  glUniform1f(linOut, linearOut);
  glUniform3f(uEye_, c.x, c.y, c.z);
  eye_ = c;
  drawTrack(vp);
  drawMesh(posts_, vp, I, {1, 1, 1});
  if (reflScenery_.count > 0) {
    useSigns();
    glUniformMatrix4fv(uMvp_, 1, GL_FALSE, vp.m);
    glUniformMatrix4fv(uModel_, 1, GL_FALSE, I.m);
    glUniform3f(uTint_, 1.f, 1.f, 1.f);
    glUniform1f(uAlpha_, 1.f);
    glBindVertexArray(reflScenery_.vao);
    useScene();
    const long long gx0 = (long long)std::floor(c.x / kReflCell), gy0 = (long long)std::floor(c.y / kReflCell);
    const long long n = std::max(1LL, std::llround(reach / kReflCell));
    for (long long gx = gx0 - n; gx <= gx0 + n; ++gx)
      for (long long gy = gy0 - n; gy <= gy0 + n; ++gy) {
        const V3 to{(gx + 0.5f) * kReflCell - c.x, (gy + 0.5f) * kReflCell - c.y, 0.f};
        if (len(ahead) > 0.f && dot(to, ahead) < 0.8f * len(to) - kReflCell) continue;  // (within ~37 degrees)
        const auto it = reflCells_.find((gx * (1LL << 32)) ^ (gy & 0xffffffffLL));
        if (it != reflCells_.end()) glDrawArrays(GL_TRIANGLES, it->second.first, it->second.second);
      }
    glUseProgram(prog_);
  }
  drawFoliage(vp, c, haze(), linearOut, clock_, true);
  if (people_) drawPeople(*people_, vp, c, haze(), linearOut, 60.f);
}

namespace {
constexpr int kMirrorW = 384, kMirrorH = 144;  // (the widest covers some 240 pixels of a 1600-wide picture)
const char* kMirrorVs = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in float aEdge;
uniform mat4 uMvp; out vec3 vPos; out vec3 vNrm; out float vEdge;
void main() { vPos = aPos; vNrm = aNrm; vEdge = aEdge; gl_Position = uMvp * vec4(aPos, 1.0); })";
// aEdge: 0 in the glass's middle to 1 at its rim; over 1, the housing's black back
const char* kMirrorFs = R"(#version 330 core
in vec3 vPos; in vec3 vNrm; in float vEdge; out vec4 frag;
uniform sampler2D uView; uniform mat4 uLook; uniform vec3 uEyeM; uniform float uAmbient;
void main() {
  if (vEdge > 1.01) { frag = vec4(vec3(0.05, 0.05, 0.055) * uAmbient, 1.0); return; }
  vec3 r = reflect(normalize(vPos - uEyeM), normalize(vNrm));
  vec4 c = uLook * vec4(r, 0.0);
  vec3 col = texture(uView, c.xy / c.w * 0.5 + 0.5).rgb * vec3(0.90, 0.92, 0.92);  // (silvered glass, a little lost)
  float w = max(fwidth(vEdge), 1e-4);
  frag = vec4(mix(col, vec3(0.05) * uAmbient, smoothstep(0.93 - w, 0.93 + w, vEdge)), 1.0);
})";
}  // namespace

void Renderer::renderMirrors(const Camera& cam, const Mat4& vp, const RaceCar& car, const DrawExtras& ex, float time) {
  for (MirrorView& m : mirrors_) m.seen = false;
  if (car_.empty() || len(cam.eye - car.pos()) > 1.3f) return;  // (only from the driver's seat)
  if (!mirrorProg_) {
    mirrorProg_ = compile(kMirrorVs, kMirrorFs);
    glGenFramebuffers(1, &mirrorFbo_);
    glGenRenderbuffers(1, &mirrorDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, mirrorDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kMirrorW, kMirrorH);
    glGenVertexArrays(1, &mirrorVao_);
    glGenBuffers(1, &mirrorVbo_);
  }
  const RaceCarSpec& s = car.spec();
  const M3 R = car.rot().toMat3();
  const V3 origin{0.5f * (car.hardpoint(0).x + car.hardpoint(2).x), 0, s.modelZ()};
  mirrorEye_ = R.transpose().mul(cam.eye - car.pos()) - origin;  // (the head moves with the car's)
  if (mirrorsOf_ != style_.model) {
    mirrorsOf_ = style_.model;
    const ModelSet& ms = model(style_);
    const auto glass = mirrorsFor(style_, ms.mirrorIn, ms.mirrorDoor);
    for (size_t i = glass.size(); i < mirrors_.size(); ++i) glDeleteTextures(1, &mirrors_[i].tex);
    mirrors_.resize(glass.size());
    for (size_t i = 0; i < glass.size(); ++i) {
      mirrors_[i].glass = glass[i];
      mirrors_[i].ready = false;
      if (mirrors_[i].tex) continue;
      glGenTextures(1, &mirrors_[i].tex);
      glBindTexture(GL_TEXTURE_2D, mirrors_[i].tex);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kMirrorW, kMirrorH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    // each glass as a fan of rings, and its back drawn in to the housing
    std::vector<float> v;
    for (const MirrorView& m : mirrors_) {
      const MirrorGlass& g = m.glass;
      constexpr int kRound = 40, kRings = 6;
      auto at = [&](int ring, int k) {
        const float a = 6.2831853f * k / kRound, c = std::cos(a), sn = std::sin(a);
        const float q = float(ring) / kRings * std::pow(std::pow(std::fabs(c), g.power) + std::pow(std::fabs(sn), g.power), -1.f / g.power);
        return std::pair<float, float>{g.hw * q * c, g.hh * q * sn};
      };
      auto put = [&](V3 p, V3 n, float e) { v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, e}); };
      auto glassAt = [&](int ring, int k) {
        const auto [a, b] = at(ring, k);
        const V3 off = g.u * a + g.v * b;
        put(g.centre + off, g.radius > 0.f ? norm(g.n + off * (1.f / g.radius)) : g.n, float(ring) / kRings);
      };
      auto rim = [&](int k, bool back) {
        const auto [a, b] = at(kRings, k);
        V3 p = g.centre + g.u * a + g.v * b;
        if (back) p = {g.back, g.centre.y + (p.y - g.centre.y) * 1.02f, g.centre.z + (p.z - g.centre.z) * 1.02f};
        put(p, {0, 0, 1}, 2.f);
      };
      for (int k = 0; k < kRound; ++k) {
        for (int ring = 0; ring < kRings; ++ring) {
          glassAt(ring, k); glassAt(ring + 1, k); glassAt(ring + 1, k + 1);
          glassAt(ring, k); glassAt(ring + 1, k + 1); glassAt(ring, k + 1);
        }
        rim(k, false); rim(k, true); rim(k + 1, true);
        rim(k, false); rim(k + 1, true); rim(k + 1, false);
      }
    }
    glBindVertexArray(mirrorVao_);
    glBindBuffer(GL_ARRAY_BUFFER, mirrorVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(6 * sizeof(float)));
    for (int k = 0; k < 3; ++k) glEnableVertexAttribArray(GLuint(k));
  }
  // which are in the picture
  std::vector<int> due;
  for (size_t i = 0; i < mirrors_.size(); ++i) {
    const V3 p = car.pos() + R.mul(mirrors_[i].glass.centre + origin);
    const float w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
    const float x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12], y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
    mirrors_[i].seen = w > 0.05f && std::fabs(x) < 1.15f * w && std::fabs(y) < 1.15f * w;
    if (mirrors_[i].glass.door && car.damage().mirrorOff(mirrors_[i].glass.centre.y > 0.f ? 0 : 1)) mirrors_[i].seen = false;
    if (mirrors_[i].seen) due.push_back(int(i));
  }
  if (due.empty()) return;
  // one a frame, in turn (all of them the first time, and at high quality)
  if (q_.hero < 100.f) {
    bool fresh = false;
    for (int i : due) fresh = fresh || !mirrors_[size_t(i)].ready;
    if (!fresh) due = {due[size_t(mirrorNext_++) % due.size()]};
  }
  GLint prevFbo = 0, vpv[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  glGetIntegerv(GL_VIEWPORT, vpv);
  glBindFramebuffer(GL_FRAMEBUFFER, mirrorFbo_);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, mirrorDepth_);
  glViewport(0, 0, kMirrorW, kMirrorH);
  for (int i : due) {
    MirrorView& m = mirrors_[size_t(i)];
    const MirrorGlass& g = m.glass;
    float across, high;
    mirrorField(g, mirrorEye_, across, high);
    const V3 c = car.pos() + R.mul(g.centre + origin), ahead = R.mul(g.view), up = R.mul(V3{0, 0, 1});
    // (the interior one sees over the tail: the cabin behind the driver is left out)
    const Mat4 proj = Mat4::perspective(2.f * std::atan(high), across / high, g.door ? 0.12f : g.centre.x + 0.5f * s.boxSize.x + 0.1f, 1500.f);
    const Mat4 view = Mat4::lookAt(c, c + ahead, up), all = proj * view;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m.tex, 0);
    glClear(GL_DEPTH_BUFFER_BIT);
    pickFoliage(c, &all, 200.f, 0.f, 0.f, 0.f);
    const bool streaks = wet_ > 0.02f;  // (the lamps ahead of this eye, not the driver's)
    auto sendLamps = [&](V3 from, V3 to) {
      wetLamps(from, to, car, ex);
      glUseProgram(prog_);
      glUniform4fv(glGetUniformLocation(prog_, "uReflPts"), 16, reflPts_);
      glUniform4fv(glGetUniformLocation(prog_, "uCarLamps"), 10, carLamps_);
      glUniform4fv(glGetUniformLocation(prog_, "uBodyAt"), 5, bodyAt_);
      glUniform4fv(glGetUniformLocation(prog_, "uBodyTo"), 5, bodyTo_);
      glUniform4fv(glGetUniformLocation(prog_, "uBodyCol"), 15, bodyCol_);
    };
    if (streaks) sendLamps(c, ahead);
    drawSurround(all, c, ahead, 240.f, time, 0.f);
    if (streaks) sendLamps(cam.eye, norm(cam.at - cam.eye));
    // the cars behind, and in a door mirror one's own flank
    glUseProgram(prog_);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    setLamps(ex.running, 0.f, 0.f);
    farCar_ = true;
    if (g.door) {
      glUniform4f(uPaint_, paint_.x, paint_.y, paint_.z, paintMetal_);
      useLivery(style_, Paint{paintName_, paint_, paintMetal_}, number_);
      drawCar(car, all, false);
    }
    const ModelSet keep{car_, style_, footMin_, footMax_, headlamps_,
                        {wheelDims_[0], wheelDims_[1], wheelDims_[2], wheelDims_[3]}, {dials_[0], dials_[1]}, {dialSize_[0], dialSize_[1]}, {}, {}, {}};
    const auto& ps = paints();
    for (const auto& o : ex.others) {
      const V3 to = o.car->pos() - c;
      const float d = len(to);
      if (d > 250.f || dot(to, ahead) < 0.8f * d - 4.f) continue;
      const Paint& pc = ps[size_t(std::clamp(o.paint, 0, int(ps.size()) - 1))];
      glUniform4f(uPaint_, pc.colour.x, pc.colour.y, pc.colour.z, pc.metal);
      useModel(o.style ? model(*o.style) : keep);
      mirrorPicture_ = d > 20.f;
      useLivery(style_, pc, o.number);
      drawCar(*o.car, all, false);
      mirrorPicture_ = false;
    }
    useModel(keep);
    farCar_ = false;
    liveried_ = false;
    glUniform4f(uPaint_, 0.f, 0.f, 0.f, -1.f);
    glDisable(GL_CULL_FACE);
    if (ex.dust && !ex.dust->puffs().empty()) {
      const V3 r = norm(cross(ahead, up));
      drawDust(*ex.dust, all, c, r, cross(r, ahead));
    }
    // a ray in the model's frame to its place in this picture (the lens is at the glass: rays have no start)
    Mat4 only = view;
    only.m[12] = only.m[13] = only.m[14] = 0.f;
    m.look = proj * (only * Mat4::fromRot(R));
    m.ready = true;
  }
  glUseProgram(prog_);
  glUniform3f(uEye_, cam.eye.x, cam.eye.y, cam.eye.z);
  eye_ = cam.eye;
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(prevFbo));
  glViewport(vpv[0], vpv[1], vpv[2], vpv[3]);
}

void Renderer::drawMirrors(const Mat4& vp, const RaceCar& car) {
  bool any = false;
  for (const MirrorView& m : mirrors_) any = any || (m.seen && m.ready);
  if (!any) return;
  const V3 origin{0.5f * (car.hardpoint(0).x + car.hardpoint(2).x), 0, car.spec().modelZ()};
  const Mat4 mvp = vp * (Mat4::translate(car.pos()) * Mat4::fromRot(car.rot().toMat3()) * Mat4::translate(origin));
  glUseProgram(mirrorProg_);
  glUniformMatrix4fv(glGetUniformLocation(mirrorProg_, "uMvp"), 1, GL_FALSE, mvp.m);
  glUniform3f(glGetUniformLocation(mirrorProg_, "uEyeM"), mirrorEye_.x, mirrorEye_.y, mirrorEye_.z);
  glUniform1f(glGetUniformLocation(mirrorProg_, "uAmbient"), 1.f);
  glUniform1i(glGetUniformLocation(mirrorProg_, "uView"), 6);
  glBindVertexArray(mirrorVao_);
  glActiveTexture(GL_TEXTURE6);
  constexpr int kEach = 40 * (6 * 6 + 6);
  for (size_t i = 0; i < mirrors_.size(); ++i) {
    if (!mirrors_[i].seen || !mirrors_[i].ready) continue;
    glBindTexture(GL_TEXTURE_2D, mirrors_[i].tex);
    glUniformMatrix4fv(glGetUniformLocation(mirrorProg_, "uLook"), 1, GL_FALSE, mirrors_[i].look.m);
    glDrawArrays(GL_TRIANGLES, GLint(i) * kEach, kEach);
  }
  glBindTexture(GL_TEXTURE_2D, floodTex_);  // (the floodlights' map lives in this unit)
  glActiveTexture(GL_TEXTURE0);
  glUseProgram(prog_);
}

void Renderer::sizeReflections() {
  if (reflSize_ == q_.reflections) return;
  reflSize_ = q_.reflections;
  if (!reflTex_) glGenTextures(1, &reflTex_);
  glBindTexture(GL_TEXTURE_CUBE_MAP, reflTex_);
  for (int f = 0; f < 6; ++f)
    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, kFloat3, reflSize_, reflSize_, 0, kFloat3Format, GL_FLOAT, nullptr);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_CUBE_MAP, w, GL_CLAMP_TO_EDGE);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
  if (!reflDepth_) glGenRenderbuffers(1, &reflDepth_);
  glBindRenderbuffer(GL_RENDERBUFFER, reflDepth_);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, reflSize_, reflSize_);
  reflReady_ = false;
}

// The scene round the player's car, for its paint and glass to mirror (the
// sky cube alone shows no trees, barriers or road): a cube 1 m above the car,
// the track, posts and scenery drawn into it in linear light over the sky (no
// cars). Two faces a frame, so it is whole every third frame. Called with the
// main pass's uniforms set; leaves them as they were.
void Renderer::renderReflections(V3 at, float time, V3 eye, V3 look) {
  static const V3 fwd[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  static const V3 up[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
  GLint prevFbo = 0, vpv[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  glGetIntegerv(GL_VIEWPORT, vpv);
  glActiveTexture(GL_TEXTURE10);
  sizeReflections();
  glBindFramebuffer(GL_FRAMEBUFFER, reflFbo_);
  glViewport(0, 0, reflSize_, reflSize_);
  // (while it is drawn, the cube's own sampler reads the sky's)
  glActiveTexture(GL_TEXTURE10);
  glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
  const GLint linOut = glGetUniformLocation(prog_, "uLinearOut");
  const Mat4 proj = Mat4::perspective(kPi / 2.f, 1.f, 0.3f, 1500.f);
  const V3 c = at + V3{0, 0, 1.f};
  // (from the driver's seat little shows it, and the mirrors want the time: Mirror.h)
  const bool seat = len(eye - at) < 1.3f;
  const int faces = !reflReady_ ? 6 : seat ? 1 : q_.faces;
  pickFoliage(c, nullptr, 80.f, 20.f, 0.f, 0.f);
  for (int k = 0; k < faces; ++k) {
    // the side that has waited longest. From the driver's seat, where it is one a frame, those ahead count for more: the bonnet and the
    // scuttle mirror them, and jumped along each sixth frame (how much more: a prior)
    int f = 0;
    float most = -1.f;
    for (int i = 0; i < 6; ++i) {
      const float ahead = std::max(dot(fwd[i], look), 0.f), due = float(++reflAge_[i]) * (seat && reflReady_ ? 1.f + 6.f * ahead * ahead : 1.f);
      if (due > most) { most = due; f = i; }
    }
    reflAge_[f] = 0;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, reflTex_, 0);
    glClear(GL_DEPTH_BUFFER_BIT);
    const Mat4 vpf = proj * Mat4::lookAt(c, c + fwd[f], up[f]);
    // (at 200 m the whole of the ground beyond is under half a degree: less than a texel)
    trackWithin_ = 200.f;
    drawSurround(vpf, c, {0, 0, 0}, 80.f, time, 1.f);
    trackWithin_ = 0.f;
  }
  glUseProgram(skyProg_);
  glUniform1f(uSkyLinear_, 0.f);
  glUseProgram(prog_);
  glUniform1f(linOut, 0.f);
  glUniform3f(uEye_, eye.x, eye.y, eye.z);
  eye_ = eye;
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(prevFbo));
  glViewport(vpv[0], vpv[1], vpv[2], vpv[3]);
  glActiveTexture(GL_TEXTURE10);  // (again: drawing the scene has chosen other units)
  glBindTexture(GL_TEXTURE_CUBE_MAP, reflTex_);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
  glActiveTexture(GL_TEXTURE0);
  reflReady_ = true;
}

V3 Renderer::bodyTone(const CarStyle& style, const Paint& paint, int number, V3 at) const {
  V3 c = paint.colour;
  const auto it = number > 0 ? liveries_.find(liveryKey(style, paint, number)) : liveries_.end();
  if (it == liveries_.end()) return c;
  for (const Livery::Band& b : it->second.livery.bands) {
    const float d = dot(b.n, {at.x, b.n.x != 0.f ? std::min(std::fabs(at.y), 0.66f) : at.y, at.z}) + b.d;  // (0.66: as the shader's bands)
    if (b.w > 0.f && d > 0.f && d < b.w && !(at.x < it->second.behind && at.z > it->second.top)) c = b.colour;
  }
  return c;
}

void Renderer::wetLamps(V3 eye, V3 look, const RaceCar& car, const DrawExtras& ex) {
  // the lamps the wet road reflects: the sixteen nearest the eye, each
  // fading out from 80% of the seventeenth's distance to it; of them only those ahead, for a lamp behind the eye throws no
  // streak toward it (each costs every wet pixel its share: the loops took 1.7 ms of a frame)
  {
    for (float& x : reflPts_) x = 0.f;
    if (floodOn_ && !floodLamps_.empty()) {
      std::vector<std::pair<float, V3>> d;
      for (const V3& q : floodLamps_) d.push_back({std::hypot(q.x - eye.x, q.y - eye.y), q});
      const size_t top = std::min<size_t>(17, d.size());
      std::partial_sort(d.begin(), d.begin() + top, d.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
      const float cut = d.size() > 16 ? d[16].first : 1e9f;
      size_t n = 0;
      for (size_t k = 0; k < std::min<size_t>(16, d.size()); ++k) {
        const float w = std::clamp((cut - d[k].first) / (0.2f * cut), 0.f, 1.f) * std::clamp(1.f + dot(d[k].second - eye, norm(V3{look.x, look.y, 0.f})) / 12.f, 0.f, 1.f);
        if (w <= 0.f) continue;
        reflPts_[4 * n] = d[k].second.x; reflPts_[4 * n + 1] = d[k].second.y; reflPts_[4 * n + 2] = d[k].second.z; reflPts_[4 * n + 3] = w;
        ++n;
      }
    }
  }
  const V3 flat = norm(V3{look.x, look.y, 0.f});
  // and the cars': this one's and the four nearest's, the pair turned toward the eye. As bright as the lenses are drawn (the
  // shader's kinds 13 and 14: radiance times some 0.02 m² of lens), so that the mirror image fits the lamp; a headlamp's: a prior
  {
    for (float& x : carLamps_) x = 0.f;
    for (float& x : bodyCol_) x = 0.f;
    if (wet_ > 0.02f) {
      // the five nearest cars' bodies
      struct Near { float d; const RaceCar* car; const CarStyle* style; Paint paint; int number; };
      std::vector<Near> cars{{len(car.pos() - eye), &car, &style_, Paint{paintName_, paint_, paintMetal_}, number_}};
      for (const auto& o : ex.others) cars.push_back({len(o.car->pos() - eye), o.car, o.style ? o.style : &style_, paints()[size_t(std::clamp(o.paint, 0, int(paints().size()) - 1))], o.number});
      std::sort(cars.begin(), cars.end(), [](const auto& a, const auto& b) { return a.d < b.d; });
      // (none behind the eye: 7 m, a car's length and more)
      cars.erase(std::remove_if(cars.begin(), cars.end(), [&](const Near& q) { return dot(q.car->pos() - eye, norm(V3{look.x, look.y, 0.f})) < -7.f; }), cars.end());
      for (size_t k = 0; k < std::min<size_t>(5, cars.size()) && cars[k].d < 100.f; ++k) {
        const RaceCar& c = *cars[k].car;
        const V3 to = norm(V3{c.rot().toMat3().col(0).x, c.rot().toMat3().col(0).y, 0.f}), box = c.spec().boxSize;
        const float at[4] = {c.pos().x, c.pos().y, c.pos().z + c.spec().modelZ(), 0.5f * box.x}, way[4] = {to.x, to.y, 0.5f * box.y, box.z};
        std::copy(at, at + 4, bodyAt_ + 4 * k); std::copy(way, way + 4, bodyTo_ + 4 * k);
        for (size_t j = 0; j < 3; ++j) {
          const V3 tone = bodyTone(*cars[k].style, cars[k].paint, cars[k].number, {(float(j) - 1.f) * 0.48f * box.x, j == 1 ? 0.5f * box.y : 0.3f * box.y, 0.55f});
          const float v[4] = {tone.x, tone.y, tone.z, 1.f};
          std::copy(v, v + 4, bodyCol_ + 12 * k + 4 * j);
        }
      }
    }
    if ((dark_ || rain_) && wet_ > 0.02f) {  // (in the rain by day they drive with their lamps on)
      std::vector<std::pair<float, const RaceCar*>> near{{0.f, &car}};
      for (const auto& o : ex.others) {
        const float d = len(o.car->pos() - eye);
        if (d < 80.f) near.push_back({d, o.car});
      }
      std::sort(near.begin() + 1, near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
      int n = 0;
      for (size_t k = 0; k < std::min<size_t>(5, near.size()); ++k) {
        const RaceCar& c = *near[k].second;
        if (dot(c.pos() - eye, flat) < -1.f) continue;
        const M3 R = c.rot().toMat3();
        const V3 to = norm(eye - c.pos());
        const float along = dot(R.col(0), to);
        const bool ahead = along > 0.f;
        if (c.spec().openWheels && ahead) continue;  // (it has no headlamps)
        const float cd = std::fabs(along) * (ahead ? 0.3f : c.brakeLight() ? -0.11f : -0.021f);
        for (float side : {-0.62f, 0.62f}) {
          const V3 p = c.pos() + R.mul(V3{(ahead ? 0.47f : -0.49f) * c.spec().boxSize.x, side, 0.72f + c.spec().modelZ()});
          carLamps_[4 * n] = p.x; carLamps_[4 * n + 1] = p.y; carLamps_[4 * n + 2] = p.z; carLamps_[4 * n + 3] = cd;
          ++n;
        }
      }
    }
  }
}

void Renderer::draw(const Camera& cam, const RaceCar& car, SkidMarks& skids, int w, int h, const DrawExtras& ex) {
  bendLeft_ = 12000;  // (some 5 ms' work)
  if (msFbo_) { w = msW_; h = msH_; }
  if (carComing_) setCar(CarStyle(coming_));
  // the clouds drift; the cube map follows every few seconds
  static const auto t0 = std::chrono::steady_clock::now();
  const double now = clock_s_ >= 0.0 ? clock_s_ : std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  const RaceCar& centre = ex.centre ? *ex.centre : car;
  carPos_ = centre.pos();
  grassAt_ = cam.fovYDeg < 35.f ? cam.at : cam.eye;
  wetLamps(cam.eye, norm(cam.at - cam.eye), car, ex);
  // The car's key lights: the four floodlights giving it the most light
  // (illuminance normal to each). Nothing switches at once as the car moves:
  // each fades in as it rises above the fifth strongest (full at 1.5x it), and
  // the two strongest cast the car's shadows, each fading out as the third
  // catches it up (gone when level). With the floodlights on the sun is
  // below 3 degrees: its light is spent.
  {
    keyN_ = 0;
    keyShadow_ = false;
    for (float& w : keyW_) w = 0.f;
    keyS_[0] = keyS_[1] = 0.f;
    if (floodOn_) {
      const KeyLights kl = keyLightsAt(floodAims_, floodK_, centre.pos() + V3{0, 0, 0.3f});
      keyN_ = kl.n;
      for (int k = 0; k < keyN_; ++k) {
        key_[k] = floodAims_[size_t(kl.lamp[k])];
        keyW_[k] = kl.weight[k];
        if (k < 2) keyS_[k] = kl.shadow[k];
      }
      keyShadow_ = keyN_ > 0;
    }
  }
  // the headlamps, where the car is now (aimed along the body, which pitches with it)
  headOn_ = headlamps_.size() == 2;
  if (headOn_) {
    const M3 R = car.rot().toMat3();
    const float xmid = 0.5f * (car.hardpoint(0).x + car.hardpoint(2).x);
    const V3 origin{xmid, 0, car.spec().modelZ()};
    for (int k = 0; k < 2; ++k) headWorld_[k] = car.pos() + R.mul(origin + headlamps_[size_t(k)]);
    headF_ = R.col(0); headL_ = R.col(1); headU_ = R.col(2);
    podOn_ = false;
    if (const auto it = models_.find(style_.dressed()); it != models_.end() && !it->second.pod.empty() && podFitted(car) && mainBeam()) {
      V3 mid{0, 0, 0};
      for (const V3& q : it->second.pod) mid = mid + q * (1.f / float(it->second.pod.size()));
      podWorld_ = car.pos() + R.mul(origin + mid);
      podOn_ = true;
    }
  } else podOn_ = false;
  // (what moves by itself, flags, leaves and rain, stands still with the game: a flag waved on in front of a photographer)
  if (still_ && lastDrawn_ >= 0.0) stoodStill_ += std::max(now - lastDrawn_, 0.0);
  lastDrawn_ = now;
  clock_ = float(std::fmod(now - stoodStill_, 3600.0));
  static const bool nobody = std::getenv("ES_NO_PEOPLE") != nullptr;  // (checks: what they cost)
  people_ = nobody ? nullptr : ex.people;
  // the eight oil patches nearest the car
  {
    std::vector<OilPatch> o = oil_;
    const V3 cp = centre.pos();
    auto d2 = [&](const OilPatch& q) { return (q.c.x - cp.x) * (q.c.x - cp.x) + (q.c.y - cp.y) * (q.c.y - cp.y); };
    std::sort(o.begin(), o.end(), [&](const OilPatch& a, const OilPatch& b) { return d2(a) < d2(b); });
    for (size_t k = 0; k < 8; ++k) {
      const bool has = k < o.size();
      oilA_[4 * k] = has ? o[k].c.x : 0.f; oilA_[4 * k + 1] = has ? o[k].c.y : 0.f;
      oilA_[4 * k + 2] = has ? o[k].along.x : 1.f; oilA_[4 * k + 3] = has ? o[k].along.y : 0.f;
      oilB_[4 * k] = has ? o[k].length : 0.f; oilB_[4 * k + 1] = has ? o[k].width : 1.f;
      oilB_[4 * k + 2] = has && o[k].dusted ? 1.f : 0.f; oilB_[4 * k + 3] = 0.f;
    }
  }
  gStages.mark("clouds");
  domeClock_ = now; domeAt_ = cam.eye;
  growClouds(now, cam.eye);
  adaptToShade(cam.eye);
  // in a closed car the dark cabin fills half the picture, and whoever exposes for the whole of it opens up: a stop, where a meter that takes the mean of these views would ask for a stop and a third
  // among trees or houses a camera opens up as well: for a place that sees half the sky, a third of a stop (a prior, between
  // none and the half stop our wood lacks of the photographs' mean, docs/COMPLETED.md)
  if (belowMap_ && !dark_) exposure_ *= 1.f + 0.55f * (1.f - belowMap_->openRound(cam.eye.x, cam.eye.y));
  if (style_.closed && !rain_ && !dark_ && !car_.empty() && len(cam.eye - car.pos()) < 1.3f) exposure_ *= 2.f;
  // (the wood's, the cabin's and the cloud's together no more than 3 times the day's: they add up to 5, and the sky outside went white. A prior)
  if (!rain_ && !dark_) exposure_ = std::min(exposure_, 3.f * dayExposure_);
  gStages.mark("sky cube");
  if (envDirty_) {
    // a new hour: the sky, its light, and the sun's shadows all change
    renderEnvironment(float(now), true);
    envAt_ = now;
    envDirty_ = false;
    near_.valid = far_.valid = false;
  }
  if (now - envAt_ > 4.0) { renderEnvironment(float(now), false); envAt_ = now; }
  gStages.mark("car shadows");
  // --- the sun's view of the car, for its shadow ---
  // (the shadows' sun kept 3 degrees up: lower, its light is gone anyway and
  // the maps would stretch across the whole circuit)
  placeCarBox(car);
  placeOthers(ex, cam.eye);
  V3 sun = lightDir_;
  if (sun.z < 0.052f) sun = norm(V3{sun.x, sun.y, 0.f}) * 0.9986f + V3{0, 0, 0.052f};
  const V3 c = centre.pos();
  // (from the strongest floodlight instead when it outshines the sun; taken
  // as parallel light over the car, the mast being 20 m and more away)
  const V3 carLight = keyShadow_ ? norm(key_[0].pos - c) : sun;
  const Mat4 lightView = Mat4::lookAt(c + carLight * 40.f, c, {0, 0, 1});
  const V3 carLight2 = keyShadow_ && keyN_ > 1 ? norm(key_[1].pos - c) : carLight;
  Mat4 lightProj;
  {
    const float e = 7.f, zn = 20.f, zf = 60.f;
    for (float& x : lightProj.m) x = 0;
    lightProj.m[0] = 1.f / e; lightProj.m[5] = 1.f / e;
    lightProj.m[10] = -2.f / (zf - zn); lightProj.m[14] = -(zf + zn) / (zf - zn); lightProj.m[15] = 1;
  }
  const Mat4 lightVp = lightProj * lightView;
  carVp_ = lightVp;
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
  glViewport(0, 0, 2048, 2048);
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(2.f, 4.f);
  glUseProgram(depthProg_);
  shadowPass_ = true;
  drawCar(car, lightVp, true);
  // (parallel light, a map 7 m each way of the car: only one that lies in it as the light sees them can throw a shadow there)
  const auto near7 = [&](V3 p) {
    const V3 q = p - c;
    return std::fabs(dot(q, V3{lightView.m[0], lightView.m[4], lightView.m[8]})) < 10.2f && std::fabs(dot(q, V3{lightView.m[1], lightView.m[5], lightView.m[9]})) < 10.2f;
  };
  for (const auto& o : ex.others)
    if (len(o.car->pos() - c) < 40.f && near7(o.car->pos())) {
      const ModelSet keep{car_, style_, footMin_, footMax_, headlamps_,
                          {wheelDims_[0], wheelDims_[1], wheelDims_[2], wheelDims_[3]}, {dials_[0], dials_[1]}, {dialSize_[0], dialSize_[1]}, {}, {}, {}};
      if (o.style) useModel(model(*o.style));
      farCar_ = true;
      drawCar(*o.car, lightVp, true);
      farCar_ = false;
      if (o.style) useModel(keep);
    }
  if (ex.cones && !ex.cones->all().empty()) {
    makeCone();
    for (const Cone& k : ex.cones->all())
      if (len(k.p - c) < 11.f) {
        const Mat4 m = lightVp * Mat4::translate(k.p) * Mat4::fromRot(k.rot.toMat3());
        glUniformMatrix4fv(uDepthMvp_, 1, GL_FALSE, m.m);
        glBindVertexArray(cone_.vao);
        glDrawArrays(GL_TRIANGLES, 0, cone_.count);
      }
  }
  // the second key floodlight's view of the car
  lightVp2_ = lightProj * Mat4::lookAt(c + carLight2 * 40.f, c, {0, 0, 1});
  if (keyShadow_ && keyN_ > 1) {
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo2_);
    glClear(GL_DEPTH_BUFFER_BIT);
    drawCar(car, lightVp2_, true);
  }
  // by day that layer is free: the other cars further off, over 96 m (texels of 5 cm). Without it a car on the grid ahead cast
  // half a shadow, or none
  farCars_ = 0.f;
  if (!keyShadow_) {
    constexpr float kHalf = 48.f, zn = 20.f, zf = 280.f;
    const V3 ahead{cam.at.x - cam.eye.x, cam.at.y - cam.eye.y, 0.f};
    // (from 8 m behind the camera on, so that cars between it and the player's have theirs: a trackside camera's nearest had none)
    const V3 way = norm(ahead + V3{1e-4f, 0, 0});
    const V3 mid = c + way * std::clamp(kHalf - 8.f - dot(c - cam.eye, way), -34.f, 34.f);
    std::vector<const std::decay_t<decltype(ex.others)>::value_type*> there;
    for (const auto& o : ex.others)
      if (len(o.car->pos() - mid) < kHalf + 10.f) there.push_back(&o);
    if (!there.empty()) {
      Mat4 wide = lightProj;
      wide.m[0] = wide.m[5] = 1.f / kHalf;
      wide.m[10] = -2.f / (zf - zn); wide.m[14] = -(zf + zn) / (zf - zn);
      lightVp2_ = wide * Mat4::lookAt(mid + sun * 150.f, mid, {0, 0, 1});
      farCars_ = 1.f / (zf - zn);
      farBox_[0] = farBox_[1] = 1e9f; farBox_[2] = farBox_[3] = -1e9f;
      auto within = [&](V3 p) {  // (parallel light: a shadow lies where its car does; 3.2 m holds one's length either way)
        const float x = lightVp2_.m[0] * p.x + lightVp2_.m[4] * p.y + lightVp2_.m[8] * p.z + lightVp2_.m[12], y = lightVp2_.m[1] * p.x + lightVp2_.m[5] * p.y + lightVp2_.m[9] * p.z + lightVp2_.m[13], r = 3.2f / kHalf;
        farBox_[0] = std::min(farBox_[0], x - r); farBox_[1] = std::min(farBox_[1], y - r);
        farBox_[2] = std::max(farBox_[2], x + r); farBox_[3] = std::max(farBox_[3], y + r);
      };
      within(c);
      for (const auto* o : there) within(o->car->pos());
      glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo2_);
      glClear(GL_DEPTH_BUFFER_BIT);
      const ModelSet keep{car_, style_, footMin_, footMax_, headlamps_,
                          {wheelDims_[0], wheelDims_[1], wheelDims_[2], wheelDims_[3]}, {dials_[0], dials_[1]}, {dialSize_[0], dialSize_[1]}, {}, {}, {}};
      farCar_ = true;
      castPass_ = true;
      drawCar(car, lightVp2_, true);
      for (const auto* o : there) {
        useModel(o->style ? model(*o->style) : keep);
        drawCar(*o->car, lightVp2_, true);
      }
      farCar_ = castPass_ = false;
      useModel(keep);
    }
  }
  shadowPass_ = false;
  glDisable(GL_POLYGON_OFFSET_FILL);
  gStages.mark("scene shadows");
  // the scenery's maps
  if (scenery_.count > 0) {
    const V3 lo = sceneMin_, hi = sceneMax_;
    if (!far_.valid) {
      const V3 mid = (lo + hi) * 0.5f;
      const float half = 0.5f * std::max(hi.x - lo.x, hi.y - lo.y) + 40.f;
      renderSceneShadow(far_, mid, sun, half);
    }
    // (round what is in the picture: past a long lens's subject, and wider, since what stands behind it is seen too; else some way ahead. Round the eye, a trackside camera's scene had only the
    // circuit's coarse map, in which no pole or sign cast a shadow)
    const V3 ahead = norm(V3{cam.at.x - cam.eye.x, cam.at.y - cam.eye.y, 0.f});
    const bool longLens = cam.fovYDeg < 35.f;
    const float half = longLens ? 140.f : 80.f;
    const V3 at = longLens ? cam.at + ahead * 60.f : cam.eye + ahead * 35.f;
    constexpr float kStep = 25.f, kFade = 15.f;  // (a new map each 25 m; what it is sure to cover until the next ends in a fade, 15 m wide: priors.
    // At 40 m and no fade, a band of trees that deep changed its shade in one frame, once a second at speed)
    if (!near_.valid || near_.half != half || std::hypot(at.x - near_.centre.x, at.y - near_.centre.y) > kStep) {
      const float z = terrain_ ? terrain_->height(at.x, at.y) : 0.f;
      renderSceneShadow(near_, {at.x, at.y, z}, sun, half);
    }
    const float* m = near_.vp.m;
    const float sure = (half - kStep) / half - 0.02f;
    nearAt_[0] = m[0] * at.x + m[4] * at.y + m[8] * near_.centre.z + m[12];
    nearAt_[1] = m[1] * at.x + m[5] * at.y + m[9] * near_.centre.z + m[13];
    nearAt_[2] = sure - kFade / half;
    nearAt_[3] = sure;
  }
  gStages.mark("sky");
  glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);  // the screen, or the frame's own multisampled buffer

  glViewport(0, 0, w, h);
  glClearColor(0.7f, 0.8f, 0.9f, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  const Mat4 proj = Mat4::perspective(cam.fovYDeg * kPi / 180.f, float(w) / float(std::max(h, 1)), cam.fog ? cam.nearPlane : 20.f, 2500.f);
  const Mat4 view = Mat4::lookAt(cam.eye, cam.at, cam.up);
  const Mat4 vp = proj * view;
  noteMovement(cam, proj, car, ex, now);
  depthP_[0] = proj.m[10]; depthP_[1] = proj.m[14];

  glDisable(GL_DEPTH_TEST);
  glUseProgram(skyProg_);
  setLightUniforms(skyProg_);
  glUniform1f(uSkyTime_, float(now));
  setClouds(now, cam.eye);
  glUniform1f(uSkyLinear_, 0.f);
  const Mat4 inv = inverse(vp);
  glUniformMatrix4fv(uSkyInvVp_, 1, GL_FALSE, inv.m);
  glBindVertexArray(skyVao_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  sceneH_ = std::max(h, 1);
  drawStars(vp, cam.eye, 2.f * std::tan(0.5f * cam.fovYDeg * kPi / 180.f) / float(std::max(h, 1)), float(now));

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_CULL_FACE);
  glUseProgram(prog_);
  setLightUniforms(prog_);
  lightBelow();
  if (groundProg_) { glUseProgram(groundProg_); setBelow(groundProg_); glUseProgram(prog_); }  // (shareUniforms leaves these out: from 12-26 to 12-28 the ground went without)
  setBelow(prog_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D_ARRAY, surfTex_);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex_);
  glUniform1i(uTexLoc_, 0);
  glUniform1i(uNoiseLoc_, 15);
  glUniform1i(uLiveryTex_, 13);  // (always: left on unit 0 its type clashes there, and nothing draws)
  {
    std::vector<LiveryWant> want{{&style_, Paint{paintName_, paint_, paintMetal_}, number_}};
    for (const auto& o : ex.others)
      want.push_back({o.style ? o.style : &style_, paints()[size_t(std::clamp(o.paint, 0, int(paints().size()) - 1))], o.number});
    makeLiveries(want);
  }
  glUniform1i(uShadowLoc_, 1);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D_ARRAY, carTex_);
  glActiveTexture(GL_TEXTURE11);
  glBindTexture(GL_TEXTURE_2D_ARRAY, worldTex_);
  glActiveTexture(GL_TEXTURE12);
  glBindTexture(GL_TEXTURE_2D_ARRAY, worldAlbTex_);
  glActiveTexture(GL_TEXTURE13);
  glBindTexture(GL_TEXTURE_2D_ARRAY, foliageTex_);
  glActiveTexture(GL_TEXTURE14);
  glBindTexture(GL_TEXTURE_2D_ARRAY, worldNrmTex_);
  glActiveTexture(GL_TEXTURE15);
  glBindTexture(GL_TEXTURE_2D, noiseTex_);
  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D, near_.tex);
  glActiveTexture(GL_TEXTURE5);
  glBindTexture(GL_TEXTURE_2D, far_.tex);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(uShadowNearLoc_, 4);
  glUniform1i(uShadowFarLoc_, 5);
  // with no scenery map built yet, matrices that put every point outside it
  {
    Mat4 off;
    for (float& x : off.m) x = 0;
    off.m[12] = 5.f; off.m[15] = 1.f;
    glUniformMatrix4fv(uLightVpNear_, 1, GL_FALSE, near_.valid ? near_.vp.m : off.m);
    glUniform4fv(uNearAt_, 1, nearAt_);
    glUniformMatrix4fv(uLightVpFar_, 1, GL_FALSE, far_.valid ? far_.vp.m : off.m);
  }
  // bias: ~1.5 texels of a 33-degree slope, in each map's depth units
  glUniform2f(uSceneBias_, 1.5f * (2.f * near_.half / near_.size) * 0.65f / near_.depth,
              1.5f * (2.f * far_.half / far_.size) * 0.65f / far_.depth);
  glUniform1i(uEnvLoc_, 2);
  glUniform1i(glGetUniformLocation(prog_, "uRefl"), 10);
  {
    const V3 up = centre.rot().toMat3().col(2), c = centre.pos() + V3{0, 0, 1.f};
    glUniform4f(glGetUniformLocation(prog_, "uReflAt"), c.x, c.y, c.z, up.z - centre.spec().modelZ());
    glUniform3f(glGetUniformLocation(prog_, "uReflUp"), up.x, up.y, up.z);
    glUniform1f(glGetUniformLocation(prog_, "uReflSize"), float(q_.reflections));
  }
  glUniform1f(glGetUniformLocation(prog_, "uLinearOut"), 0.f);
  glUniform1i(uCarTexLoc_, 3);
  glUniform1i(uWorldTexLoc_, 11);
  glUniform1i(uWorldAlbLoc_, 12);
  glUniform1i(uWorldNrmLoc_, 14);
  glUniform1i(uTrackKindLoc_, trackKind_);
  glUniform3fv(uShLoc_, 9, sh_);
  glUniformMatrix4fv(uLightVp_, 1, GL_FALSE, lightVp.m);
  glUniform1f(uUnlit_, 0.f);
  glUniform3f(uEye_, cam.eye.x, cam.eye.y, cam.eye.z);
  eye_ = cam.eye;
  // haze: extinction 3.9 / visibility, ~11 km on a hazy summer day, and what falling snow leaves of it
  glUniform1f(uFog_, cam.fog ? haze() : 0.f);
  const Mat4 I;
  static const bool noRefl = std::getenv("ES_NO_REFL") != nullptr;  // (a check aid: the sky alone)
  gStages.mark("reflections");
  if (!noRefl) renderReflections(centre.pos(), float(now), cam.eye, norm(cam.at - cam.eye));
  else {
    glActiveTexture(GL_TEXTURE10);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
    glActiveTexture(GL_TEXTURE0);
  }
  gStages.mark("mirrors");
  renderMirrors(cam, vp, car, ex, float(now));
  // from the driver's seat the cabin hides about half the view: its depth first, so nothing
  // behind it is shaded (not a dented car, whose depth pass has no dents, nor the formula
  // car, whose depth pass has its windscreen)
  gStages.mark("cars' depth");
  const bool within = !car_.empty() && style_.body != "formula" && car.damage().dentCount() == 0 && len(cam.eye - car.pos()) < 1.3f;
  if (within) {
    glUseProgram(depthProg_);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.f, 2.f);
    mirrorsUp_ = !mirrors_.empty() && mirrors_[0].seen;
    drawCar(car, vp, true);
    mirrorsUp_ = false;
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(prog_);
  }
  // from anywhere else, and every other car
  if (!car_.empty()) {
    const ModelSet keep{car_, style_, footMin_, footMax_, headlamps_,
                        {wheelDims_[0], wheelDims_[1], wheelDims_[2], wheelDims_[3]}, {dials_[0], dials_[1]}, {dialSize_[0], dialSize_[1]}, {}, {}, {}};
    glUseProgram(solidProg_);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.f, 2.f);
    solidBox_.clear();
    if (!within) solidFirst(car, vp);
    for (const auto& o : ex.others) {
      const float d = len(o.car->pos() - cam.eye);
      if (d > 600.f) continue;
      useModel(o.style ? model(*o.style) : keep);
      farCar_ = d > 40.f;  // (as they are drawn, below)
      grain_ = carGrain(d, cam.fovYDeg);
      solidFirst(*o.car, vp);
    }
    farCar_ = false;
    grain_ = 0;
    useModel(keep);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(prog_);
    const Mat4 seen = inverse(view);
    for (Mat4& b : solidBox_) b = b * seen;
  }
  // the big buildings' depth (a little back, so that their own faces pass)
  static const bool noHiders = std::getenv("ES_NO_HIDERS") != nullptr;  // (a check aid)
  if (hiders_.count > 0 && !noHiders) {
    gStages.mark("hiders");
    glUseProgram(depthProg_);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.f, 2.f);
    glUniformMatrix4fv(glGetUniformLocation(depthProg_, "uMvp"), 1, GL_FALSE, vp.m);
    glBindVertexArray(hiders_.vao);
    drawChunks(hiderChunks_, vp, cam.eye);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(prog_);
  }
  // the plants before the ground: what they hide of it is not shaded
  static const bool oldOrder = std::getenv("ES_OLD_ORDER") != nullptr;
  if (!oldOrder) {
  gStages.mark("foliage");
  pickFoliage(cam.eye, &vp, 1e9f, q_.hero, q_.small, q_.grass);
  drawFoliage(vp, cam.eye, cam.fog ? haze() : 0.f, 0.f, clock_, false);
  }
  gStages.mark("track, ground");
  glUniform1f(uKeepShade_, move_.on ? 1.f : 0.f);
  drawTrack(vp);
  glUniform1f(uKeepShade_, 0.f);
  gStages.mark("scenery");
  drawMesh(posts_, vp, I, {1, 1, 1});
  if (scenery_.count > 0 || verge_.count > 0) {
    { glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE); glAlphaToOne(true); }
    useSigns();
    if (scenery_.count > 0) drawScenery(vp, cam.eye);
    if (verge_.count > 0) drawMesh(verge_, vp, I, {1, 1, 1});
    { glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glAlphaToOne(false); }
  }
  if (oldOrder) {
  gStages.mark("foliage");
  pickFoliage(cam.eye, &vp, 1e9f, q_.hero, q_.small, q_.grass);
  drawFoliage(vp, cam.eye, cam.fog ? haze() : 0.f, 0.f, clock_, false);
  }

  gStages.mark("people");
  if (people_) drawPeople(*people_, vp, cam.eye, cam.fog ? haze() : 0.f, 0.f, 260.f);
  drawCrowd(vp, cam.eye, cam.fog ? haze() : 0.f);
  gStages.mark("marks");
  // skid marks and soil tracks, blended over the ground
  {
    int lo, hi;
    if (skids.takeDirty(lo, hi)) {
      glBindBuffer(GL_ARRAY_BUFFER, skidVbo_);
      glBufferSubData(GL_ARRAY_BUFFER, GLintptr(size_t(lo) * SkidMarks::kFloats * sizeof(float)),
                      GLsizeiptr(size_t(hi - lo) * SkidMarks::kFloats * sizeof(float)), skids.data() + size_t(lo) * SkidMarks::kFloats);
    }
    if (skids.count() > 0 || zoneCount_ > 0) {
      glEnable(GL_BLEND);
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
      glDepthMask(GL_FALSE);
      glEnable(GL_POLYGON_OFFSET_FILL);
      glPolygonOffset(-1.f, -2.f);
      glVertexAttrib3f(1, 0, 0, 1);
      glVertexAttrib2f(3, 0, 0);
      glVertexAttrib1f(4, 5);  // the mark material
      glVertexAttrib1f(5, 1.f);
      const Mat4 mvp = vp;
      glUniformMatrix4fv(uMvp_, 1, GL_FALSE, mvp.m);
      glUniformMatrix4fv(uModel_, 1, GL_FALSE, I.m);
      useGround();
      if (zoneCount_ > 0) {
        glBindVertexArray(zoneVao_);
        glDrawArrays(GL_TRIANGLES, 0, zoneCount_);
      }
      glBindVertexArray(skidVao_);
      if (skids.count() > 0) glDrawArrays(GL_TRIANGLES, 0, skids.count() * 6);
      glUseProgram(prog_);
      glDisable(GL_POLYGON_OFFSET_FILL);
      glDepthMask(GL_TRUE);
      glDisable(GL_BLEND);
    }
  }

  if (guideCount_ > 0) {
    glUseProgram(guideProg_);
    glUniformMatrix4fv(glGetUniformLocation(guideProg_, "uVp"), 1, GL_FALSE, vp.m);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2.f, -4.f);
    glBindVertexArray(guideVao_);
    glDrawArrays(GL_TRIANGLES, 0, guideCount_);
    glUseProgram(prog_);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }

  if (q_.shade > 0) drawShade(proj);
  else if (dark_ && msFbo_) {  // (the lamps' glare asks what stands before them, shade or none)
    GLint was = 0;
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
    drawNear(proj, true);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
    glViewport(0, 0, msW_, msH_);
    glBindTexture(GL_TEXTURE_2D, GLuint(was));
    glEnable(GL_DEPTH_TEST);
    glUseProgram(prog_);
  }
  drawContactShadows(car, vp);
  // is any of a car in the picture: its middle within 5 m of the inside of the view's four sides
  auto inView = [&](V3 p) {
    for (int side = 0; side < 4; ++side) {
      const int row = side / 2;
      const float sg = side % 2 ? -1.f : 1.f;
      const V3 n{vp.m[3] + sg * vp.m[row], vp.m[7] + sg * vp.m[4 + row], vp.m[11] + sg * vp.m[8 + row]};
      if (dot(n, p) + vp.m[15] + sg * vp.m[12 + row] < -5.f * len(n)) return false;
    }
    return true;
  };
  for (const auto& o : ex.others)
    if (len(o.car->pos() - cam.eye) < 300.f && inView(o.car->pos())) {
      const ModelSet keep{car_, style_, footMin_, footMax_, headlamps_,
                          {wheelDims_[0], wheelDims_[1], wheelDims_[2], wheelDims_[3]}, {dials_[0], dials_[1]}, {dialSize_[0], dialSize_[1]}, {}, {}, {}};
      if (o.style) useModel(model(*o.style));
      drawContactShadows(*o.car, vp);
      if (o.style) useModel(keep);
    }

  drawMirrors(vp, car);
  glEnable(GL_CULL_FACE);  // back faces hidden, so the cockpit view sees out
  glCullFace(GL_BACK);
  glFrontFace(GL_CCW);
  auto ownCar = [&] {
  gStages.mark("own car");
  setLamps(ex.running, ex.brake, ex.reverse);
  glUniform4f(uPaint_, paint_.x, paint_.y, paint_.z, paintMetal_);
  mirrorsUp_ = !mirrors_.empty() && mirrors_[0].seen;
  useLivery(style_, Paint{paintName_, paint_, paintMetal_}, number_);
  drawCar(car, vp, false);
  mirrorsUp_ = false;
  };
  // the field, each in its own paint (its brake lamps as its driver brakes)
  // the farthest car first and the player's in its place among them: each one's glass lies over what is seen through it (drawn after the
  // player's, a car behind their windows had neither their tint nor the rain on them)
  if (ex.others.empty()) ownCar();
  if (!ex.others.empty()) {
    std::vector<std::pair<float, const std::decay_t<decltype(ex.others[0])>*>> order;
    for (const auto& o : ex.others) {
      const float d = len(o.car->pos() - cam.eye);
      if (d <= 600.f && inView(o.car->pos())) order.push_back({d, &o});
    }
    order.push_back({len(car.pos() - cam.eye), nullptr});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    gStages.mark("field");
    const auto& ps = paints();
    const ModelSet keep{car_, style_, footMin_, footMax_, headlamps_,
                          {wheelDims_[0], wheelDims_[1], wheelDims_[2], wheelDims_[3]}, {dials_[0], dials_[1]}, {dialSize_[0], dialSize_[1]}, {}, {}, {}};
    for (const auto& [far, which_] : order) {
      if (!which_) {
        useModel(keep);
        ownCar();
        gStages.mark("field");
        continue;
      }
      const auto& o = *which_;
      const Paint& c = ps[size_t(std::clamp(o.paint, 0, int(ps.size()) - 1))];
      glUniform4f(uPaint_, c.colour.x, c.colour.y, c.colour.z, c.metal);
      useModel(o.style ? model(*o.style) : keep);
      farCar_ = len(o.car->pos() - cam.eye) > 40.f;  // (14 m saved nothing, and an open car's seats vanished)
      grain_ = carGrain(len(o.car->pos() - cam.eye), cam.fovYDeg);
      useLivery(style_, c, o.number);
      setLamps(ex.running, o.car->brakeLight() ? 1.f : 0.f, o.car->gear() < 0 ? 1.f : 0.f);
      const bool wetToo = o.glass && o.glass->drying() > 0.f && !farCar_;
      const size_t which = size_t(&o - ex.others.data());
      if (wetToo) {
        if (theirs_.size() <= which) theirs_.resize(which + 1);
        theirs_[which].screen = o.style ? &model(*o.style).screen : screen_;
        swapWet(theirs_[which]);
        setGlass(*o.car, *o.glass);
      }
      drawCar(*o.car, vp, false);
      if (wetToo) swapWet(theirs_[which]);
      farCar_ = false;
      grain_ = 0;
    }
    useModel(keep);
    glUniform4f(uPaint_, paint_.x, paint_.y, paint_.z, paintMetal_);
  }
  liveried_ = false;
  gStages.mark("rest");
  // the ghost: its nearest surfaces only (a depth pass first), see-through,
  // lamps dark
  if (ex.ghost && !car_.empty()) {
    setLamps(0.f, 0.f, 0.f);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    drawModelCar(car, vp, false, &ex.ghostPose, 1.f);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);  // (depth test LEQUAL, as for the whole scene)
    drawModelCar(car, vp, false, &ex.ghostPose, 0.35f);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }
  if (ex.parts && !ex.parts->all().empty()) drawParts(ex, vp, cam.eye);
  if (ex.cones && !ex.cones->all().empty()) drawCones(*ex.cones, vp, cam.eye);
  glUniform4f(uPaint_, 0.f, 0.f, 0.f, -1.f);
  glDisable(GL_CULL_FACE);
  gStages.mark("dust");
  // (what the wheels throw first: it flies in the dust they raise, and drawn over it the stones were a row of dark dots)
  if ((ex.debris && ex.debris->count() > 0) || (ex.strewn && !ex.strewn->all().empty())) drawDebris(ex.debris, ex.strewn, vp, proj.m[5] * 0.5f * float(h), cam.eye);
  if (ex.dust && !ex.dust->puffs().empty()) {
    const V3 f = norm(cam.at - cam.eye), r = norm(cross(f, cam.up));
    drawDust(*ex.dust, vp, cam.eye, r, cross(r, f));
  }
  if (ex.crumbs && !ex.crumbs->all().empty()) drawCrumbs(*ex.crumbs, vp, cam.eye, w, h);
  if (ex.sparks && !ex.sparks->all().empty()) drawSparks(*ex.sparks, vp, w, h);
  if (dark_) drawGlare(vp, proj, cam, car, ex);
  if (snow_ > 0.f && dark_ && headOn_ && cam.fog) {
    const bool depth = msFbo_ != 0;
    if (depth) {  // (again: drawShade's is from before any car was drawn, and the light ahead of a car lay over its roof)
      GLint was = 0;
      glActiveTexture(GL_TEXTURE0);
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
      drawNear(proj);
      glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
      glViewport(0, 0, msW_, msH_);
      glBindTexture(GL_TEXTURE_2D, GLuint(was));
      glEnable(GL_DEPTH_TEST);
    }
    glUseProgram(veilProg_);
    setLightUniforms(veilProg_);
    auto U = [&](const char* name) { return glGetUniformLocation(veilProg_, name); };
    const V3 f = norm(cam.at - cam.eye), side = norm(cross(f, cam.up)), up = cross(side, f), rt = side * (1.f / proj.m[0]), ut = up * (1.f / proj.m[5]);
    glUniformMatrix4fv(U("uVp"), 1, GL_FALSE, vp.m);
    glUniform3f(U("uEye"), cam.eye.x, cam.eye.y, cam.eye.z);
    glUniform3f(U("uAhead"), f.x, f.y, f.z);
    glUniform3f(U("uRight"), rt.x, rt.y, rt.z);
    glUniform3f(U("uUp"), ut.x, ut.y, ut.z);
    glUniform1f(U("uBack"), haze());
    glUniform1f(U("uFloor"), car.pos().z - 0.5f);
    glUniform3f(U("uSize"), float((msW_ + 1) / 2), float((msH_ + 1) / 2), depth ? 1.f : 0.f);
    glUniform1f(U("uExposure"), exposure_);
    glActiveTexture(GL_TEXTURE0);
    GLint had = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &had);
    if (depth) { glBindTexture(GL_TEXTURE_2D, shadeNearTex_); glDisable(GL_DEPTH_TEST); }
    glUniform1i(U("uDepth"), 0);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 6 * 64 * 36);
    glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, GLuint(had));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }
  if (snow_ > 0.f) {
    glUseProgram(snowProg_);
    setLightUniforms(snowProg_);
    setCarBox(snowProg_);
    auto U = [&](const char* name) { return glGetUniformLocation(snowProg_, name); };
    glUniformMatrix4fv(U("uVp"), 1, GL_FALSE, vp.m);
    glUniform3f(U("uEye"), cam.eye.x, cam.eye.y, cam.eye.z);
    const V3 cv = car.vel();
    glUniform3f(U("uCamVel"), cv.x, cv.y, cv.z);
    const V3 ahead = norm(cam.at - cam.eye);
    const bool lamps = dark_ && !floodOn_;  // (out to where the headlamps light them)
    glUniform1f(U("uBox"), lamps ? 30.f : 16.f);
    glUniform3f(U("uAround"), 0.282095f * sh_[0], 0.282095f * sh_[1], 0.282095f * sh_[2]);  // (the sky's mean light)
    glUniform3f(U("uAhead"), ahead.x, ahead.y, ahead.z);
    glUniform1f(U("uPixel"), 2.f / (proj.m[5] * float(h)));
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, move_.on ? GL_ONE : GL_ZERO, move_.on ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE);  // (alpha: uKeepShade)
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 6 * int((lamps ? 70000.f : 42000.f) * snow_));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(prog_);
    setLightUniforms(prog_);
  } else if (rain_) {
    glUseProgram(rainProg_);
    setLightUniforms(rainProg_);
    setCarBox(rainProg_);
    glUniformMatrix4fv(glGetUniformLocation(rainProg_, "uVp"), 1, GL_FALSE, vp.m);
    glUniform3f(glGetUniformLocation(rainProg_, "uEye"), cam.eye.x, cam.eye.y, cam.eye.z);
    const V3 cv = car.vel();
    glUniform3f(glGetUniformLocation(rainProg_, "uCamVel"), cv.x, cv.y, cv.z);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, move_.on ? GL_ONE : GL_ZERO, move_.on ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE);
    glDepthMask(GL_FALSE);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_LINES, 0, 2 * 9000);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(prog_);
    setLightUniforms(prog_);
  }
}

// Pieces of the cars (Parts.h): plates in the paint of the car they came off, or black plastic.
void Renderer::makeCone() {
  if (cone_.vao) return;
  {
    // (its own axes, the centre of mass at the origin)
    std::vector<float> v;
    const V3 orange{0.80f, 0.115f, 0.012f}, white{0.72f, 0.72f, 0.70f}, black{0.022f, 0.022f, 0.024f};
    auto put = [&](V3 p, V3 n, V3 c, float rough) { v.insert(v.end(), {p.x, p.y, p.z - Cones::kCentre, n.x, n.y, n.z, c.x, c.y, c.z, 0.f, rough, float(kMatPlain)}); };
    constexpr int kSides = 18;
    const float f = 0.5f * Cones::kFoot, th = Cones::kFootThick;
    auto ring = [&](float z0, float r0, float z1, float r1, V3 c, float rough) {
      const V3 lean = norm(V3{z1 - z0, 0.f, r0 - r1});
      for (int i = 0; i < kSides; ++i) {
        const float a = 6.2831853f * float(i) / kSides, b = 6.2831853f * float(i + 1) / kSides;
        auto at = [&](float t, float r, float z) { return V3{r * std::cos(t), r * std::sin(t), z}; };
        auto nn = [&](float t) { return V3{lean.x * std::cos(t), lean.x * std::sin(t), lean.z}; };
        put(at(a, r0, z0), nn(a), c, rough); put(at(b, r0, z0), nn(b), c, rough); put(at(b, r1, z1), nn(b), c, rough);
        put(at(a, r0, z0), nn(a), c, rough); put(at(b, r1, z1), nn(b), c, rough); put(at(a, r1, z1), nn(a), c, rough);
      }
    };
    const auto r = [](float z) { return Cones::kLow + (Cones::kTop - Cones::kLow) * (z - Cones::kFootThick) / (Cones::kTall - Cones::kFootThick); };
    const float cuts[6] = {th, 0.19f, 0.29f, 0.36f, 0.42f, Cones::kTall};  // (two white bands)
    for (int i = 0; i < 5; ++i) ring(cuts[i], r(cuts[i]), cuts[i + 1], r(cuts[i + 1]), i % 2 ? white : orange, i % 2 ? 0.35f : 0.45f);
    ring(Cones::kTall, Cones::kTop, Cones::kTall, 0.012f, black, 0.8f);
    auto face = [&](V3 a, V3 b, V3 c, V3 d, V3 n) { for (V3 p : {a, b, c, a, c, d}) put(p, n, black, 0.75f); };
    face({-f, -f, th}, {f, -f, th}, {f, f, th}, {-f, f, th}, {0, 0, 1});
    face({-f, f, 0}, {f, f, 0}, {f, -f, 0}, {-f, -f, 0}, {0, 0, -1});
    face({f, -f, 0}, {f, f, 0}, {f, f, th}, {f, -f, th}, {1, 0, 0});
    face({-f, f, 0}, {-f, -f, 0}, {-f, -f, th}, {-f, f, th}, {-1, 0, 0});
    face({f, f, 0}, {-f, f, 0}, {-f, f, th}, {f, f, th}, {0, 1, 0});
    face({-f, -f, 0}, {f, -f, 0}, {f, -f, th}, {-f, -f, th}, {0, -1, 0});
    cone_ = upload(v);
  }
}

void Renderer::drawCones(const Cones& cones, const Mat4& vp, V3 eye) {
  // where one stands, less of the sky reaches the ground: darkest under its foot, gone some 20 cm from it (priors, as the cars')
  float buf[5 * 6 * 10];
  int n = 0;
  auto flush = [&] {
    if (n == 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, shadowVbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(size_t(n) * 10 * sizeof(float)), buf);
    glDrawArrays(GL_TRIANGLES, 0, n);
    n = 0;
  };
  glUseProgram(shadowProg_);
  glUniformMatrix4fv(uShadowVp_, 1, GL_FALSE, vp.m);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, move_.on ? GL_DST_ALPHA : GL_ZERO, move_.on ? GL_ZERO : GL_ONE);
  glDepthMask(GL_FALSE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(-1.f, -2.f);
  glBindVertexArray(shadowVao_);
  for (const Cone& c : cones.all()) {
    if (len(c.p - eye) > 60.f || !ground_) continue;
    const TrackHit g = ground_->query(c.p.x, c.p.y);
    const float up = c.p.z - Cones::kCentre - g.height;
    if (up > 0.25f) continue;
    // (lying, it is as long as it is tall)
    const V3 z = c.rot.rotate({0, 0, 1}), x = c.rot.rotate({1, 0, 0});
    const bool lies = c.fallen();
    const V3 e = norm(lies ? V3{z.x, z.y, 0.f} : V3{x.x, x.y, 0.f}), l{-e.y, e.x, 0.f};
    const float u = lies ? 0.5f * Cones::kTall : 0.5f * Cones::kFoot, v = lies ? 0.10f : 0.5f * Cones::kFoot, soft = 0.16f, dark = 0.55f * (1.f - std::max(up, 0.f) / 0.25f);
    const V3 mid = V3{c.p.x, c.p.y, g.height + 0.012f} + (lies ? e * (u - Cones::kCentre) : V3{0, 0, 0});
    static const float uv[6][2] = {{1, 1}, {1, 0}, {0, 0}, {1, 1}, {0, 0}, {0, 1}};
    if (n + 6 > 30) flush();
    for (const auto& k : uv) {
      const float a = (2.f * k[0] - 1.f) * (u + soft), b = (2.f * k[1] - 1.f) * (v + soft);
      V3 p = mid + e * a + l * b;
      p.z -= (g.normal.x * (p.x - mid.x) + g.normal.y * (p.y - mid.y)) / std::max(g.normal.z, 0.2f);
      const float d[10] = {p.x, p.y, p.z, k[0], k[1], dark, u / (u + soft), v / (v + soft), soft / (u + soft), soft / (v + soft)};
      std::copy(d, d + 10, buf + 10 * n++);
    }
  }
  flush();
  glDisable(GL_POLYGON_OFFSET_FILL);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glUseProgram(prog_);
  setLightUniforms(prog_);
  setLamps(0.f, 0.f, 0.f);
  glVertexAttrib1f(5, 1.f);
  for (const Cone& c : cones.all())
    if (len(c.p - eye) < 220.f) drawMesh(cone_, vp, Mat4::translate(c.p) * Mat4::fromRot(c.rot.toMat3()), {1, 1, 1});
}

void Renderer::drawParts(const DrawExtras& ex, const Mat4& vp, V3 eye) {
  if (!plate_.vao) {
    // a torn outline, one unit across and thick
    static const float kEdge[7][2] = {{0.50f, -0.12f}, {0.31f, 0.38f}, {0.04f, 0.29f}, {-0.22f, 0.50f}, {-0.50f, 0.06f}, {-0.27f, -0.41f}, {0.18f, -0.50f}};
    std::vector<float> v;
    auto put = [&](float x, float y, float z, V3 n) {
      v.insert(v.end(), {x, y, z, n.x, n.y, n.z, 0.02f, 0.02f, 0.02f, 0.f, 0.5f, -2.f - float(kMatPaint)});
    };
    for (int i = 0; i < 7; ++i) {
      const float *p = kEdge[i], *q = kEdge[(i + 1) % 7];
      put(0, 0, 0.5f, {0, 0, 1}); put(p[0], p[1], 0.5f, {0, 0, 1}); put(q[0], q[1], 0.5f, {0, 0, 1});
      put(0, 0, -0.5f, {0, 0, -1}); put(q[0], q[1], -0.5f, {0, 0, -1}); put(p[0], p[1], -0.5f, {0, 0, -1});
      const V3 n = norm(V3{q[1] - p[1], p[0] - q[0], 0.f});
      put(p[0], p[1], -0.5f, n); put(q[0], q[1], -0.5f, n); put(q[0], q[1], 0.5f, n);
      put(p[0], p[1], -0.5f, n); put(q[0], q[1], 0.5f, n); put(p[0], p[1], 0.5f, n);
    }
    plate_ = upload(v);
  }
  setLamps(0.f, 0.f, 0.f);
  glVertexAttrib1f(5, 1.f);
  const auto& ps = paints();
  for (const Part& q : ex.parts->all()) {
    if (len(q.p - eye) > 150.f) continue;
    // whose paint
    V3 c = paint_;
    float metal = paintMetal_;
    std::string model = style_.model;
    if (q.car >= 0 && size_t(q.car) < ex.others.size()) {
      const auto& o = ex.others[size_t(q.car)];
      const Paint& p = ps[size_t(std::clamp(o.paint, 0, int(ps.size()) - 1))];
      c = p.colour; metal = p.metal;
      if (o.style) model = o.style->model;
    }
    if (metal < 0.f) {
      const auto own = ownPaint_.find(model);
      c = own != ownPaint_.end() ? own->second : V3{0.3f, 0.3f, 0.3f};
      metal = 0.f;
    }
    if (!q.painted) { c = {0.02f, 0.02f, 0.022f}; metal = 0.f; }
    glUniform4f(uPaint_, c.x, c.y, c.z, metal);
    drawMesh(plate_, vp, Mat4::translate(q.p) * Mat4::fromRot(q.rot.toMat3()) * Mat4::scale(q.size), {1, 1, 1});
  }
}

// the player's car as outOfCar() takes it
void Renderer::placeCarBox(const RaceCar& car) {
  toCar_ = inverse(Mat4::translate(car.pos()) * Mat4::fromRot(car.rot().toMat3()));
  bodyBox(car.spec(), carLo_, carHi_);
  const float waist = carLo_.z + 0.6f * (carHi_.z - carLo_.z), mid = 0.5f * (car.hardpoint(0).x + car.hardpoint(2).x);
  const auto g = car_.find("glass");
  // (no roof, no cabin: the rain falls in)
  cabin_ = g != car_.end() && car_.count("headliner") ? V3{mid + g->second.mid.x - g->second.halfX, mid + g->second.mid.x + g->second.halfX, waist} : V3{1.f, -1.f, waist};
}
// the eight others nearest the eye, for what their wheels throw up
void Renderer::placeOthers(const DrawExtras& ex, V3 eye) {
  std::vector<std::pair<float, const RaceCar*>> near;
  for (const auto& o : ex.others) if (const float d = len(o.car->pos() - eye); d < 120.f) near.push_back({d, o.car});
  std::sort(near.begin(), near.end());
  othersNear_ = int(std::min(near.size(), size_t(8)));
  for (int k = 0; k < othersNear_; ++k) {
    const RaceCar& c = *near[size_t(k)].second;
    const Mat4 to = inverse(Mat4::translate(c.pos()) * Mat4::fromRot(c.rot().toMat3()));
    V3 lo, hi;
    bodyBox(c.spec(), lo, hi);
    std::copy(to.m, to.m + 16, toOthers_ + 16 * k);
    const float l[3] = {lo.x, lo.y, lo.z}, h[3] = {hi.x, hi.y, hi.z};
    std::copy(l, l + 3, othersLo_ + 3 * k);
    std::copy(h, h + 3, othersHi_ + 3 * k);
  }
}
void Renderer::setOtherCars(unsigned p) {
  auto U = [&](const char* n) { return glGetUniformLocation(p, n); };
  glUniform1i(U("uOthers"), othersNear_);
  if (othersNear_) {
    glUniformMatrix4fv(U("uToCars"), othersNear_, GL_FALSE, toOthers_);
    glUniform3fv(U("uCarsLo"), othersNear_, othersLo_);
    glUniform3fv(U("uCarsHi"), othersNear_, othersHi_);
  }
  glUniformMatrix4fv(U("uLightVpCars"), 1, GL_FALSE, lightVp2_.m);
  glUniform1f(U("uFarCars"), farCars_);
}
void Renderer::setCarBox(unsigned p) {
  glUniformMatrix4fv(glGetUniformLocation(p, "uToCar"), 1, GL_FALSE, toCar_.m);
  glUniform3f(glGetUniformLocation(p, "uCarLo"), carLo_.x, carLo_.y, carLo_.z);
  glUniform3f(glGetUniformLocation(p, "uCarHi"), carHi_.x, carHi_.y, carHi_.z);
  glUniform3f(glGetUniformLocation(p, "uCabin"), cabin_.x, cabin_.y, cabin_.z);
}

void Renderer::drawDust(const DustPlume& d, const Mat4& vp, V3 eye, V3 right, V3 up) {
  static std::vector<std::pair<float, const DustPuff*>> order;
  static std::vector<float> buf;
  order.clear();
  buf.clear();
  const ViewSides view(vp);
  for (const DustPuff& q : d.puffs()) {
    const float far = len(q.p - eye);
    if (far > (q.steam || q.oil ? 0.8f : 1.5f) && far < 400.f && DustPlume::alpha(q) > 0.012f && view.sees(q.p, 0.5f * q.size)) order.push_back({far, &q});
  }
  if (order.empty()) return;
  std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });  // (the far ones first)
  for (const auto& [far, q] : order)
    buf.insert(buf.end(), {q->p.x, q->p.y, q->p.z, 0.5f * q->size, DustPlume::alpha(*q), q->seed + (q->smoke ? 2.f : q->steam ? 4.f : q->oil ? 6.f : 0.f), q->ground, q->age});
  glBindBuffer(GL_ARRAY_BUFFER, dustVbo_);
  glBufferData(GL_ARRAY_BUFFER, DustPlume::kCapacity * 8 * sizeof(float), nullptr, GL_STREAM_DRAW);
  glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(buf.size() * sizeof(float)), buf.data());
  glUseProgram(dustProg_);
  setLightUniforms(dustProg_);
  setCarBox(dustProg_);
  setOtherCars(dustProg_);
  auto U = [&](const char* n) { return glGetUniformLocation(dustProg_, n); };
  glUniformMatrix4fv(U("uVp"), 1, GL_FALSE, vp.m);
  Mat4 off;
  for (float& x : off.m) x = 0;
  off.m[12] = 5.f; off.m[15] = 1.f;
  glUniformMatrix4fv(U("uLightVpNear"), 1, GL_FALSE, near_.valid ? near_.vp.m : off.m);
  glUniform4fv(U("uNearAt"), 1, nearAt_);
  glUniform3f(U("uEye"), eye.x, eye.y, eye.z);
  glUniform3f(U("uRight"), right.x, right.y, right.z);
  glUniform3f(U("uUp"), up.x, up.y, up.z);
  // (dust is its road ground fine, paler and less coloured: a gravel stage's grey, red to green 1.01 in the picture of the road, the 4x4 courses'
  // earth 1.52. A trap's and a verge's between. Priors; one cream did for all)
  const bool stage = ground_ && ground_->kind() == TrackKind::Rally;
  if (stage && ground_->cover() == Cover::Gravel) glUniform3f(U("uDust"), 0.385f, 0.362f, 0.335f);
  else if (stage && ground_->cover() == Cover::Earth) glUniform3f(U("uDust"), 0.44f, 0.325f, 0.215f);
  else glUniform3f(U("uDust"), 0.40f, 0.335f, 0.268f);
  glUniform1i(U("uNoise"), 15);
  glUniform1i(U("uShadowNear"), 4);
  glUniform1i(U("uShadowCar"), 1);
  glUniformMatrix4fv(U("uLightVpCar"), 1, GL_FALSE, carVp_.m);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, move_.on ? GL_ONE : GL_ZERO, move_.on ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE);  // (alpha: uKeepShade. Over a car's shadow the dust
  // hides it: the motion blur took the shade out of the dust as well, and drew a white line round the shadow)
  glDepthMask(GL_FALSE);
  glBindVertexArray(dustVao_);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(order.size()));
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glUseProgram(prog_);
  setLightUniforms(prog_);
}

void Renderer::drawSparks(const Sparks& s, const Mat4& vp, int w, int h) {
  static std::vector<float> buf;
  buf.clear();
  for (const Spark& q : s.all()) buf.insert(buf.end(), {q.p.x, q.p.y, q.p.z, q.v.x, q.v.y, q.v.z, Sparks::heat(q)});
  glBindBuffer(GL_ARRAY_BUFFER, sparkVbo_);
  glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(buf.size() * sizeof(float)), buf.data());
  glUseProgram(sparkProg_);
  glUniformMatrix4fv(glGetUniformLocation(sparkProg_, "uVp"), 1, GL_FALSE, vp.m);
  glUniform2f(glGetUniformLocation(sparkProg_, "uSize"), float(w), float(h));
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE);
  glDepthMask(GL_FALSE);
  const bool cull = glIsEnabled(GL_CULL_FACE);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(sparkVao_);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(buf.size() / 7));
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  if (cull) glEnable(GL_CULL_FACE);
  glUseProgram(prog_);
}

void Renderer::drawGlare(const Mat4& vp, const Mat4& proj, const Camera& cam, const RaceCar& own, const DrawExtras& ex) {
  static const bool off = std::getenv("ES_NO_GLARE") != nullptr;
  if (off) return;
  gStages.mark("glare");
  const V3 look = norm(cam.at - cam.eye);
  // what is faint enough to leave out: a three-thousandth of what the exposure shows as white (some 37,800 cd/m2 over the exposure)
  const float least = 37800.f / exposure_ / 3000.f;
  struct Lamp { V3 at; float lux, reach, red, lens; };
  std::vector<Lamp> lamps;
  auto add = [&](V3 at, float lux, bool red, float lens) {
    if (dot(at - cam.eye, look) < 0.3f) return;
    const float reach = glareReach(lux, least);
    if (reach > 0.5f) lamps.push_back({at, lux, reach, red ? 1.f : 0.f, lens});
  };
  auto of = [&](const RaceCar& c, const ModelSet& m, bool main, bool running, bool brake) {
    if (len(c.pos() - cam.eye) > 500.f) return;
    const M3 R = c.rot().toMat3();
    const V3 origin{0.5f * (c.hardpoint(0).x + c.hardpoint(2).x), 0, c.spec().modelZ()};
    auto each = [&](const std::vector<V3>& where, bool head, bool pod = false) {
      for (const V3& q : where) {
        const V3 at = c.pos() + R.mul(q + origin), to = cam.eye - at, d = R.transpose().mul(norm(to));
        float cd = 0.f;
        if (head && d.x > 0.05f) {
          const float h = std::atan2(d.y, d.x) * 57.29578f, v = std::atan2(d.z, d.x) * 57.29578f;
          cd = pod ? podCandela(h, v) : headlampCandela(h, v, main);
        }
        if (!head && d.x < 0.f) cd = taillampCandela(std::acos(std::min(-d.x, 1.f)) * 57.29578f, brake);
        if (cd > 0.f) add(at, cd / std::max(dot(to, to), 0.5f), !head, head ? 0.06f : 0.10f);
      }
    };
    if (running) each(m.headlamps, true);
    if (running && podFitted(c) && main) each(m.pod, true, true);
    if (running || brake) each(m.taillamps, false);
  };
  of(own, model(style_), !dipped_, lampsNow_[0] > 0.f, lampsNow_[1] > 0.5f);
  for (const auto& o : ex.others) of(*o.car, model(o.style ? *o.style : style_), false, true, o.car->brakeLight());  // (dipped, among others: a prior)
  if (floodOn_)
    for (size_t i = 0; i < floodLamps_.size() && i < floodAims_.size(); ++i)
      if (len(floodLamps_[i] - cam.eye) < 600.f) add(floodLamps_[i], floodIlluminance(floodAims_[i], floodK_, cam.eye), false, 0.25f);
  if (lamps.empty()) return;
  const size_t n = std::min<size_t>(64, lamps.size());
  std::partial_sort(lamps.begin(), lamps.begin() + long(n), lamps.end(), [](const Lamp& a, const Lamp& b) { return a.lux > b.lux; });
  std::vector<float> buf;
  for (size_t i = 0; i < n; ++i) buf.insert(buf.end(), {lamps[i].at.x, lamps[i].at.y, lamps[i].at.z, lamps[i].lux, lamps[i].reach, lamps[i].red, lamps[i].lens});
  glBindBuffer(GL_ARRAY_BUFFER, glareVbo_);
  glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(buf.size() * sizeof(float)), buf.data());
  glUseProgram(glareProg_);
  auto U = [&](const char* name) { return glGetUniformLocation(glareProg_, name); };
  glUniformMatrix4fv(U("uVp"), 1, GL_FALSE, vp.m);
  glUniform4f(U("uP"), proj.m[0], proj.m[5], proj.m[10], proj.m[14]);
  glUniform1f(U("uExposure"), exposure_);
  const bool depth = msFbo_ && shadeNearTex_;
  glUniform3f(U("uSize"), float((msW_ + 1) / 2), float((msH_ + 1) / 2), depth ? 1.f : 0.f);
  glActiveTexture(GL_TEXTURE0);
  GLint had = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &had);
  if (depth) glBindTexture(GL_TEXTURE_2D, shadeNearTex_);
  glUniform1i(U("uDepth"), 0);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_ONE_MINUS_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);
  glDisable(GL_DEPTH_TEST);
  const bool cull = glIsEnabled(GL_CULL_FACE);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(glareVao_);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(n));
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  if (cull) glEnable(GL_CULL_FACE);
  glBindTexture(GL_TEXTURE_2D, GLuint(had));
  glUseProgram(prog_);
}

void Renderer::drawCrumbs(const GlassCrumbs& g, const Mat4& vp, V3 eye, int w, int h) {
  static std::vector<float> buf;
  buf.clear();
  for (const GlassCrumb& q : g.all())
    if (len(q.p - eye) < 60.f) buf.insert(buf.end(), {q.p.x, q.p.y, q.p.z, q.seed});
  if (buf.empty()) return;
  glBindBuffer(GL_ARRAY_BUFFER, crumbVbo_);
  glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(buf.size() * sizeof(float)), buf.data());
  glUseProgram(crumbProg_);
  setLightUniforms(crumbProg_);
  glUniformMatrix4fv(glGetUniformLocation(crumbProg_, "uVp"), 1, GL_FALSE, vp.m);
  glUniform2f(glGetUniformLocation(crumbProg_, "uSize"), float(w), float(h));
  glUniform3f(glGetUniformLocation(crumbProg_, "uEye"), eye.x, eye.y, eye.z);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, move_.on ? GL_ONE : GL_ZERO, move_.on ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE);
  glDepthMask(GL_FALSE);
  glBindVertexArray(crumbVao_);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(buf.size() / 4));
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glUseProgram(prog_);
  setLightUniforms(prog_);
}

void Renderer::drawDebris(const Debris* d, const Strewn* lie, const Mat4& vp, float pxPerRad, V3 eye) {
  static std::vector<float> buf;
  buf.clear();
  GLint view[4];
  glGetIntegerv(GL_VIEWPORT, view);
  const float size[2] = {float(view[2]), float(view[3])};
  if (lie)
    for (const Strewn::Piece& q : lie->all()) {
      const V3 o = q.p - eye;
      if (dot(o, o) < 60.f * 60.f) buf.insert(buf.end(), {q.p.x, q.p.y, q.p.z, q.size, float(int(q.kind)), 1.f, q.seed, 6.2831853f * q.seed, 0.f, 0.f, 0.f});
    }
  if (d) for (const DebrisParticle& q : d->particles()) {
    const float a = Debris::alpha(q);
    if (a <= 0.f) continue;
    buf.insert(buf.end(), {q.p.x, q.p.y, q.p.z, q.size, float(int(q.kind)), a, q.seed, q.turn, q.v.x, q.v.y, q.v.z});
  }
  if (buf.empty()) return;
  glBindBuffer(GL_ARRAY_BUFFER, debrisVbo_);
  glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(buf.size() * sizeof(float)), buf.data());
  glUseProgram(debrisProg_);
  setFoliageLight(debrisProg_, eye, 0.f, 0.f);
  setCarBox(debrisProg_);
  setOtherCars(debrisProg_);
  glUniformMatrix4fv(glGetUniformLocation(debrisProg_, "uVp"), 1, GL_FALSE, vp.m);
  glUniform1f(glGetUniformLocation(debrisProg_, "uScale"), pxPerRad);
  glUniform2f(glGetUniformLocation(debrisProg_, "uSize"), size[0], size[1]);
  glUniform1f(glGetUniformLocation(debrisProg_, "uShut"), move_.on ? kShutter : 0.25f * kShutter);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, move_.on ? GL_ONE : GL_ZERO, move_.on ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE);
  glDepthMask(GL_FALSE);
  const bool cull = glIsEnabled(GL_CULL_FACE);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(debrisVao_);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(buf.size() / 11));
  if (cull) glEnable(GL_CULL_FACE);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glUseProgram(prog_);
  setLightUniforms(prog_);
}

void Renderer::drawContactShadows(const RaceCar& car, const Mat4& vp) {
  if (car_.empty()) return;
  ShadowInput in;
  in.pos = car.pos();
  in.rot = car.rot().toMat3();
  const float xmid = 0.5f * (car.hardpoint(0).x + car.hardpoint(2).x);
  in.origin = {xmid, 0, car.spec().modelZ()};
  in.footMin = footMin_;
  in.footMax = footMax_;
  in.tyreRadius = car.spec().tyre.radius;
  for (int i = 0; i < 4; ++i) {
    in.hardpoint[i] = car.hardpoint(i);
    in.contact[i] = car.wheel(i).contact;
    in.centre[i] = car.wheel(i).centre;
    in.steer[i] = car.wheel(i).steerAngle;
    in.tyreHalf[i] = wheelDims_[2] * (i >= 2 && car_.count("tyre_rear") ? car.spec().rearWidthRatio : 1.f);
  }
  const ContactShadows cs = contactShadows(in);
  // by night there is no sky to hide, only lamps: a plain dark patch under the body, by eye (a prior)
  constexpr float kBodyOcc = 0.8f;
  auto lum = [](float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; };
  const float sky = 0.282095f * lum(sh_[0], sh_[1], sh_[2]) + 0.488603f * lum(sh_[6], sh_[7], sh_[8]) + 0.630784f * lum(sh_[18], sh_[19], sh_[20]);
  const float sun = lum(lightCol_.x, lightCol_.y, lightCol_.z) * std::max(lightDir_.z, 0.f);
  float buf[6 * 6 * 10];
  int n = 0;
  auto quad = [&](const ShadowQuad& q, float occ) {
    static const float uv[4][2] = {{1, 1}, {1, 0}, {0, 0}, {0, 1}};
    static const int tri[6] = {0, 1, 2, 0, 2, 3};
    for (int t : tri) {
      float* v = buf + 10 * n++;
      v[0] = q.corner[t].x; v[1] = q.corner[t].y; v[2] = q.corner[t].z;
      v[3] = uv[t][0]; v[4] = uv[t][1];
      v[5] = occ * q.alpha[t];
      v[6] = q.inU; v[7] = q.inV; v[8] = q.edgeU; v[9] = q.edgeV;
    }
  };
  if (dark_) quad(cs.body, kBodyOcc);
  else {
    ShadowQuad s = cs.sky;
    s.inU = 0.5f * (footMax_.x - footMin_.x); s.inV = 0.5f * (footMax_.y - footMin_.y); s.edgeU = -std::max(footMin_.z, 0.08f); s.edgeV = kSkyReach;
    quad(s, 0.95f);  // (the rest: light that comes in off the ground, a prior)
  }
  const int tyres = n;
  for (ShadowQuad w : cs.wheel) { w.edgeU = -kTyreGap; w.edgeV = kTyreReach; quad(w, 0.95f); }
  glBindBuffer(GL_ARRAY_BUFFER, shadowVbo_);
  glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(size_t(n) * 10 * sizeof(float)), buf);
  glUseProgram(shadowProg_);
  glUniformMatrix4fv(uShadowVp_, 1, GL_FALSE, vp.m);
  {
    auto U = [&](const char* name) { return glGetUniformLocation(shadowProg_, name); };
    Mat4 off;
    for (float& v : off.m) v = 0;
    off.m[12] = 5.f; off.m[15] = 1.f;
    glUniform1i(U("uShadowCar"), 1);
    glUniform1i(U("uShadowNear"), 4);
    glUniformMatrix4fv(U("uLightVpCar"), 1, GL_FALSE, carVp_.m);
    glUniformMatrix4fv(U("uLightVpNear"), 1, GL_FALSE, near_.valid ? near_.vp.m : off.m);
    glUniformMatrix4fv(U("uLightVpCars"), 1, GL_FALSE, lightVp2_.m);
    glUniform1f(U("uFarCars"), farCars_);
    glUniform4fv(U("uNearAt"), 1, nearAt_);
    if (dark_) glUniform2f(U("uSkySun"), 1.f, 0.f); else glUniform2f(U("uSkySun"), sky, sun);
    glUniform1f(U("uTall"), kBodyTall);
  }
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, move_.on ? GL_DST_ALPHA : GL_ZERO, move_.on ? GL_ZERO : GL_ONE);  // (alpha: uKeepShade)
  glDepthMask(GL_FALSE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(-1.f, -2.f);
  glBindVertexArray(shadowVao_);
  glDrawArrays(GL_TRIANGLES, 0, tyres);
  glUniform1f(glGetUniformLocation(shadowProg_, "uTall"), kTyreTall * in.tyreRadius);
  glDrawArrays(GL_TRIANGLES, tyres, n - tyres);
  glDisable(GL_POLYGON_OFFSET_FILL);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glUseProgram(prog_);
  setLightUniforms(prog_);
}

void Renderer::renderSceneShadow(SceneShadow& m, V3 centre, V3 sun, float half) {
  const float zn = 50.f, zf = 50.f + 2.f * half + 400.f, dist = half + 250.f;
  const Mat4 view = Mat4::lookAt(centre + sun * dist, centre, {0, 0, 1});
  Mat4 proj;
  for (float& x : proj.m) x = 0;
  proj.m[0] = 1.f / half; proj.m[5] = 1.f / half;
  proj.m[10] = -2.f / (zf - zn); proj.m[14] = -(zf + zn) / (zf - zn); proj.m[15] = 1;
  m.vp = proj * view;
  m.centre = centre;
  m.half = half;
  m.depth = zf - zn;
  m.valid = true;
  glBindFramebuffer(GL_FRAMEBUFFER, m.fbo);
  glViewport(0, 0, m.size, m.size);
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(2.f, 4.f);
  glUseProgram(sceneDepthProg_);
  glUniformMatrix4fv(uSceneDepthMvp_, 1, GL_FALSE, m.vp.m);
  for (const Mesh* mesh : {&scenery_, &posts_}) {
    if (mesh->count == 0) continue;
    glBindVertexArray(mesh->vao);
    if (mesh->indexed) glDrawElements(GL_TRIANGLES, mesh->count, GL_UNSIGNED_INT, nullptr);
    else glDrawArrays(GL_TRIANGLES, 0, mesh->count);
  }
  // the road, its banking and barriers, and the ground: dropped by what a texel or two of the map can be out
  // where the sun grazes it
  glUniform1f(uSceneDrop_, 3.f * (2.f * half / float(m.size)));
  glBindVertexArray(track_.vao);
  for (const Chunk& c : trackChunks_)
    if (std::hypot(c.mid.x - centre.x, c.mid.y - centre.y) < half * 1.5f + 30.f + c.reach) glDrawArrays(GL_TRIANGLES, c.first, c.count);
  glUniform1f(uSceneDrop_, 0.f);
  pickFoliage(centre, nullptr, half * 1.5f + 30.f, half < 200.f ? 60.f : 0.f, half * 1.5f, 0.f);
  drawFoliageDepth(m.vp);
  glDisable(GL_POLYGON_OFFSET_FILL);
}

namespace {
float folHash01(uint32_t a, uint32_t b) {
  uint32_t h = a * 374761393u + b * 668265263u + 0x9E3779B9u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xFFFFFFu) / float(0x1000000);
}
void pushFolV(std::vector<float>& out, V3 p, V3 n, float u, float v, float layer, float ao) {
  const float d[10] = {p.x, p.y, p.z, n.x, n.y, n.z, u, v, layer, ao};
  out.insert(out.end(), d, d + 10);
}
void pushFolQuad(std::vector<float>& out, V3 a, V3 b, V3 c, V3 d, V3 n,
                 float ua, float va, float ub, float vb, float uc, float vc, float ud, float vd,
                 float layer, float ao0, float ao1) {
  pushFolV(out, a, n, ua, va, layer, ao0);
  pushFolV(out, b, n, ub, vb, layer, ao0);
  pushFolV(out, c, n, uc, vc, layer, ao1);
  pushFolV(out, a, n, ua, va, layer, ao0);
  pushFolV(out, c, n, uc, vc, layer, ao1);
  pushFolV(out, d, n, ud, vd, layer, ao1);
}
void pushFolTrunk(std::vector<float>& out, V3 p0, V3 p1, float r0, float r1, int segs, float layer) {
  const V3 d = norm(p1 - p0);
  const V3 ref = std::fabs(d.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0};
  const V3 u = norm(cross(d, ref));
  const V3 w = cross(d, u);
  for (int i = 0; i < segs; ++i) {
    const float a0 = 6.2831853f * float(i) / float(segs);
    const float a1 = 6.2831853f * float(i + 1) / float(segs);
    const V3 n0 = u * std::cos(a0) + w * std::sin(a0);
    const V3 n1 = u * std::cos(a1) + w * std::sin(a1);
    const V3 q00 = p0 + n0 * r0, q01 = p0 + n1 * r0, q10 = p1 + n0 * r1, q11 = p1 + n1 * r1;
    const V3 fn = norm(n0 + n1);
    const float u0 = float(i) / float(segs), u1 = float(i + 1) / float(segs);
    // (scanned bark is laid by the metre, on from a trunk's lower piece; round, its normals are its sides')
    const bool scan = layer > -1.5f;
    const float v0 = scan ? -dot(p0, d) : 1.f, v1 = scan ? -dot(p1, d) : 0.f;
    const size_t from = out.size();
    pushFolQuad(out, q00, q01, q11, q10, fn, u0, v0, u1, v0, u1, v1, u0, v1, layer, 0.55f, 0.9f);
    for (size_t k = from; k < out.size(); k += 10) {
      const V3 n = out[k + 6] == u0 ? n0 : n1;
      out[k + 3] = n.x; out[k + 4] = n.y; out[k + 5] = n.z;
    }
  }
}
// Outward drooping branch card rooted at `root`, pointing along `dir` (xy unit), length `len`, half-width `hw`.
void pushBranchCard(std::vector<float>& out, V3 root, float yaw, float pitchDeg, float rollDeg,
                    float len, float hw, float droop, float layer, float aoRoot, float aoTip) {
  const float cy = std::cos(yaw), sy = std::sin(yaw);
  const float cp = std::cos(pitchDeg * 0.0174533f), sp = std::sin(pitchDeg * 0.0174533f);
  const float cr = std::cos(rollDeg * 0.0174533f), sr = std::sin(rollDeg * 0.0174533f);
  const V3 fwd{cy * cp, sy * cp, sp};
  const V3 side0{-sy, cy, 0};
  const V3 up0 = norm(cross(side0, fwd));
  const V3 side = side0 * cr + up0 * sr;
  const V3 nrm = norm(cross(side, fwd));
  // 2-segment drooping card for lush curved boughs
  const V3 m = root + fwd * (len * 0.52f) + V3{0, 0, -droop * 0.30f};
  const V3 tip = root + fwd * len + V3{0, 0, -droop};
  const V3 a = root - side * hw, b = root + side * hw;
  const V3 c = m + side * (hw * 0.92f), d = m - side * (hw * 0.92f);
  const V3 e = tip + side * (hw * 0.58f), f = tip - side * (hw * 0.58f);
  pushFolQuad(out, a, b, c, d, nrm, 0.f, 1.f, 1.f, 1.f, 1.f, 0.48f, 0.f, 0.48f, layer, aoRoot, 0.5f * (aoRoot + aoTip));
  pushFolQuad(out, d, c, e, f, nrm, 0.f, 0.48f, 1.f, 0.48f, 1.f, 0.f, 0.f, 0.f, layer, 0.5f * (aoRoot + aoTip), aoTip);
}
// (shape: the picture's outline, cardOutline; the empty corners of the square are left out)
void pushCrossedCanopyCard(std::vector<float>& out, V3 ctr, float yaw, float pitch, float w, float h, float layer, float ao0, float ao1,
                           const std::vector<CardCorner>& shape) {
  const float cy = std::cos(yaw), sy = std::sin(yaw);
  const float cp = std::cos(pitch), sp = std::sin(pitch);
  const V3 s{-sy, cy, 0};
  const V3 u{cy * sp, sy * sp, cp};
  const V3 n = norm(cross(s, u));
  auto put = [&](const CardCorner& c) {
    pushFolV(out, ctr + s * (w * (2.f * c[0] - 1.f)) + u * (h * (1.f - 2.f * c[1])), n, c[0], c[1], layer, ao1 + (ao0 - ao1) * c[1]);
  };
  for (size_t i = 1; i + 1 < shape.size(); ++i) { put(shape[0]); put(shape[i]); put(shape[i + 1]); }
}
}  // namespace

namespace {
constexpr float kPlantCell = 24.f, kGrassCell = 6.f;
constexpr float kBladePatch = 0.5f, kBladeFar = 15.f;  // a square of turf blade by blade, and how far off they are drawn
constexpr int kBlades = 420;  // in each (1,680 a square metre: real turf has some 10,000 to 30,000; the rest is painted)
}

void Renderer::initFoliage() {
  if (!foliage_.empty()) return;
  auto makeLayer = [&](const std::vector<float>& verts, bool castShadow, bool refl) {
    FoliageLayer L;
    L.castShadow = castShadow;
    L.refl = refl;
    glGenVertexArrays(1, &L.proto.vao);
    glGenBuffers(1, &L.proto.vbo);
    glGenBuffers(1, &L.instVbo);
    glBindVertexArray(L.proto.vao);
    glBindBuffer(GL_ARRAY_BUFFER, L.proto.vbo);
    // (each corner once: neighbouring triangles share theirs, and a blade of grass is worked out from five of them, not nine)
    std::vector<float> once;
    std::vector<uint16_t> index;
    std::map<std::array<float, 10>, uint16_t> seen;
    for (size_t i = 0; i + 10 <= verts.size(); i += 10) {
      std::array<float, 10> c;
      std::copy_n(verts.data() + i, 10, c.data());
      const auto [at, isNew] = seen.try_emplace(c, uint16_t(seen.size()));
      if (isNew) once.insert(once.end(), c.begin(), c.end());
      index.push_back(at->second);
    }
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(once.size() * sizeof(float)), once.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &L.proto.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, L.proto.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(index.size() * sizeof(uint16_t)), index.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(9 * sizeof(float)));
    glBindBuffer(GL_ARRAY_BUFFER, L.instVbo);
    for (int k = 0; k < 3; ++k) {
      glEnableVertexAttribArray(5 + k);
      glVertexAttribPointer(5 + k, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float), (void*)(uintptr_t(k * 4 * sizeof(float))));
      glVertexAttribDivisor(5 + k, 1);
    }
    glBindVertexArray(0);
    L.proto.vertCount = int(verts.size() / 10);
    for (size_t i = 0; i + 2 < verts.size(); i += 10) { L.top = std::max(L.top, verts[i + 2]); L.wide = std::max(L.wide, std::hypot(verts[i], verts[i + 1])); }
    foliage_.push_back(L);
  };

  // Every card shows a scanned plant (race/assets/make_plants.py) and keeps its
  // proportions: kFir.. are the pictures' width over height, printed by that script.
  constexpr float kBough = 0.530f, kCrown = 1.423f, kBirch = 2.096f, kGrass = 2.166f, kFern = 2.321f, kFirA = 0.591f,
                  kFirB = 0.551f, kTree = 0.709f, kShrub = 0.931f, kWeeds = 0.996f,
                  kOak = 0.954f, kOakLeaf = 2.016f, kBroad = 1.328f, kPineA = 0.410f, kPineB = 0.504f, kPineBough = 0.748f;
  enum : int { Bough, Crown, Birch, Grass, Fern, FirA, FirB, Tree, Shrub, Weeds, Oak, OakLeaf, BroadTree, PineA, PineB, PineBough };
  // n upright pictures of a whole plant, `h` metres tall, crossed through its stem
  auto pushPlant = [&](std::vector<float>& v, int n, float h, float aspect, int layer, float ao0, V3 at = {0, 0, 0}, float yaw = 0.f) {
    for (int k = 0; k < n; ++k) {
      const size_t from = v.size();
      const float turn = yaw + 3.14159265f * float(k) / float(n);
      pushCrossedCanopyCard(v, {at.x, at.y, at.z + 0.5f * h}, turn, 0.f, 0.5f * h * aspect, 0.5f * h,
                            float(layer), ao0, 1.0f, cardShapes_[size_t(layer)]);
      // (a tree's or shrub's normals: the way the picture's right lies; kFoliageFs lights the crown with it)
      if (layer >= FirA && layer != Weeds)
        for (size_t i = from; i < v.size(); i += 10) {
          v[i + 3] = -std::sin(turn); v[i + 4] = std::cos(turn); v[i + 5] = 0.f;
        }
    }
  };
  // 0: spruceHero: a solid trunk, three crossed pictures of the tree, and boughs that
  // stand out of them so that it has depth from the road
  {
    std::vector<float> v;
    pushFolTrunk(v, {0, 0, -0.25f}, {0, 0, 1.4f}, 0.24f, 0.17f, 9, -1.f);
    pushFolTrunk(v, {0, 0, 1.4f}, {0, 0, 11.5f}, 0.17f, 0.03f, 9, -1.f);
    pushPlant(v, 3, 13.f, kFirA, FirA, 0.8f);
    float a = 0.2f;
    const int tiers = 6;
    for (int t = 0; t < tiers; ++t) {
      const float f = float(t) / float(tiers - 1);
      const float len = 3.6f * (1.f - 0.66f * f);
      for (int k = 0; k < 3; ++k) {
        const uint32_t id = uint32_t(t * 7 + k);
        const float yaw = a + 2.0943951f * float(k) + 0.35f * (folHash01(id, 1u) - 0.5f);
        const float l = len * (0.88f + 0.24f * folHash01(id, 4u));
        pushBranchCard(v, {0, 0, 1.9f + f * 8.6f + 0.5f * (folHash01(id, 3u) - 0.5f)}, yaw, -4.f + 18.f * f,
                       (folHash01(id, 2u) - 0.5f) * 32.f, l, 0.5f * l * kBough * 1.35f, 0.24f * l, Bough, 0.7f + 0.15f * f, 1.0f);
      }
      a += 0.92f;
    }
    makeLayer(v, true, true);
  }
  // 1: spruceMid: three crossed pictures (6 triangles)
  {
    std::vector<float> v;
    pushPlant(v, 3, 13.6f, kFirB, FirB, 0.8f);
    makeLayer(v, true, false);
  }
  // 2: broadHero: three crossed pictures of the tree and leafy clumps around its crown
  {
    std::vector<float> v;
    pushPlant(v, 3, 10.2f, kTree, Tree, 0.85f);
    for (int i = 0; i < 12; ++i) {
      const float r = (i < 3 ? 0.5f : 1.3f + 1.0f * folHash01(uint32_t(i), 11u));
      const float ang = 2.39996f * float(i);
      const float z = 6.1f + 2.7f * folHash01(uint32_t(i), 12u);
      const float sz = 1.0f + 0.45f * folHash01(uint32_t(i), 13u);
      pushCrossedCanopyCard(v, {std::cos(ang) * r, std::sin(ang) * r, z}, ang + 0.7f, (folHash01(uint32_t(i), 14u) - 0.5f) * 1.1f,
                            sz * kCrown, sz, Crown, 0.85f, 1.0f, cardShapes_[Crown]);
    }
    makeLayer(v, true, true);
  }
  // 3: broadMid
  {
    std::vector<float> v;
    pushPlant(v, 3, 10.2f, kTree, Tree, 0.85f);
    makeLayer(v, true, false);
  }
  // 4: birchHero: a tall slim birch, its lower half bare: pale trunk with lenticels, a few steep limbs, small clumps hung round them
  // (shape and size by eye from photographs of a Finnish stage)
  {
    std::vector<float> v;
    pushFolTrunk(v, {0, 0, -0.2f}, {0.10f, 0.f, 7.0f}, 0.13f, 0.09f, 7, -2.f);
    pushFolTrunk(v, {0.10f, 0, 7.0f}, {0, 0.05f, 14.2f}, 0.09f, 0.02f, 6, -2.f);
    for (int i = 0; i < 5; ++i) {
      const float a = 2.39996f * float(i) + 0.4f, z = 6.0f + 1.3f * float(i), r = 1.5f - 0.16f * float(i);
      pushFolTrunk(v, {0.06f, 0, z}, {std::cos(a) * r, std::sin(a) * r, z + 1.9f}, 0.035f, 0.012f, 4, -2.f);
    }
    for (int i = 0; i < 26; ++i) {
      const float up = (float(i) + 0.5f) / 26.f, z = 5.6f + 9.0f * up, wide = 1.75f * std::sqrt(std::max(1.f - std::pow(1.6f * up - 0.6f, 2.f), 0.08f));
      const float r = wide * (0.35f + 0.65f * folHash01(uint32_t(i), 21u)), ang = 2.39996f * float(i);
      const float sz = 0.50f + 0.26f * folHash01(uint32_t(i), 23u);
      pushCrossedCanopyCard(v, {std::cos(ang) * r, std::sin(ang) * r, z}, ang, (folHash01(uint32_t(i), 24u) - 0.5f) * 0.9f,
                            sz * kBirch * 0.80f, sz * 1.25f, Birch, 0.72f + 0.25f * up, 1.0f, cardShapes_[Birch]);
    }
    makeLayer(v, true, true);
  }
  // 5: undergrowth: a shrub with a young fir beside it
  {
    std::vector<float> v;
    pushPlant(v, 3, 1.9f, kShrub, Shrub, 0.75f);
    pushPlant(v, 2, 2.7f, kFirB, FirB, 0.75f, {0.95f, 0.35f, 0.f}, 0.6f);
    makeLayer(v, true, false);
  }
  // 6: fern
  {
    std::vector<float> v;
    pushPlant(v, 3, 0.62f, kFern, Fern, 0.8f);
    makeLayer(v, false, false);
  }
  // 7: grass clump, with a few stalks in seed
  {
    std::vector<float> v;
    pushPlant(v, 2, 0.46f, kGrass, Grass, 0.8f);
    pushPlant(v, 1, 0.62f, kWeeds, Weeds, 0.8f, {0.1f, 0.f, 0.f}, 0.8f);
    makeLayer(v, false, false);
  }
  // 8: fallenLog — 5-sided horizontal bark cylinder
  {
    std::vector<float> v;
    pushFolTrunk(v, {-2.6f, 0, 0.10f}, {2.4f, 0.12f, 0.06f}, 0.17f, 0.11f, 9, -1.f);
    pushFolTrunk(v, {0.4f, 0.05f, 0.1f}, {0.75f, 0.5f, 0.42f}, 0.035f, 0.015f, 5, -1.f);  // (stubs of its boughs)
    pushFolTrunk(v, {1.3f, 0.08f, 0.1f}, {1.5f, -0.25f, 0.36f}, 0.03f, 0.012f, 5, -1.f);
    makeLayer(v, true, false);
  }
  // 9: spruceHero from further off: its pictures alone
  {
    std::vector<float> v;
    pushPlant(v, 3, 13.f, kFirA, FirA, 0.8f);
    makeLayer(v, true, true);
  }
  // 10: oakHero: a stout tree with a round crown, its pictures and leafy clumps through the crown
  {
    std::vector<float> v;
    pushPlant(v, 3, 12.5f, kOak, Oak, 0.85f);
    for (int i = 0; i < 12; ++i) {
      const float r = i < 3 ? 0.8f : 2.0f + 1.7f * folHash01(uint32_t(i), 31u);
      const float ang = 2.39996f * float(i);
      const float z = 6.6f + 3.6f * folHash01(uint32_t(i), 32u);
      const float sz = 1.0f + 0.4f * folHash01(uint32_t(i), 33u);
      pushCrossedCanopyCard(v, {std::cos(ang) * r, std::sin(ang) * r, z}, ang + 0.7f, (folHash01(uint32_t(i), 34u) - 0.5f) * 1.1f,
                            sz * kOakLeaf, sz, OakLeaf, 0.85f, 1.0f, cardShapes_[OakLeaf]);
    }
    makeLayer(v, true, true);
  }
  // 11: the same from further off; 12: a spreading tree on several stems
  {
    std::vector<float> v;
    pushPlant(v, 3, 12.5f, kOak, Oak, 0.85f);
    makeLayer(v, true, false);
    v.clear();
    pushPlant(v, 3, 11.f, kBroad, BroadTree, 0.85f);
    makeLayer(v, true, true);
  }
  // 13: a grown pine, 17 m, its lower trunk bare: a trunk, boughs in whorls through the crown and its pictures
  {
    std::vector<float> v;
    pushFolTrunk(v, {0, 0, -0.3f}, {0, 0, 15.f}, 0.17f, 0.04f, 10, -1.4f);
    pushPlant(v, 3, 17.f, kPineA, PineA, 0.85f);
    float a = 0.5f;
    for (int t = 0; t < 7; ++t) {
      const float f = float(t) / 6.f, len = 3.0f * (1.f - 0.45f * f);
      for (int k = 0; k < 4; ++k) {
        const uint32_t id = 200u + uint32_t(t * 7 + k);
        const float l = len * (0.75f + 0.45f * folHash01(id, 4u));
        pushBranchCard(v, {0, 0, 6.2f + f * 8.4f + 0.6f * (folHash01(id, 3u) - 0.5f)}, a + 1.5707963f * float(k) + 0.7f * (folHash01(id, 1u) - 0.5f),
                       4.f + 30.f * f, (folHash01(id, 2u) - 0.5f) * 50.f, l, 0.5f * l * kPineBough, 0.10f * l, PineBough, 0.72f + 0.13f * f, 1.0f);
      }
      a += 0.92f;
    }
    makeLayer(v, true, true);
  }
  // 16: half a metre square of mown turf, blade by blade (see kFoliageVs)
  auto turfPatch = [&] {
    std::vector<float> v;
    for (int i = 0; i < kBlades; ++i) {
      const uint32_t id = 900u + uint32_t(i);
      const V3 root{(folHash01(id, 1u) - 0.5f) * kBladePatch, (folHash01(id, 2u) - 0.5f) * kBladePatch, 0.f};
      const float a = 6.2831853f * folHash01(id, 3u), h = 0.030f + 0.030f * folHash01(id, 4u), lean = h * (0.15f + 0.75f * folHash01(id, 5u));
      const float hw = 0.0014f + 0.0012f * folHash01(id, 6u), rank = folHash01(id, 7u), tone = 0.82f + 0.36f * folHash01(id, 8u);
      const V3 dir{std::cos(a), std::sin(a), 0.f};
      const float ax = -dir.y, ay = dir.x;
      auto put = [&](float t, float side, float w) {
        const V3 p = root + dir * (lean * t * t) + V3{0, 0, h * t * (1.f - 0.18f * t)};
        const float d[10] = {p.x, p.y, p.z, ax * side, ay * side, w, rank, t, -3.f, tone};
        v.insert(v.end(), d, d + 10);
      };
      put(0.f, -1.f, hw); put(0.f, 1.f, hw); put(0.55f, 1.f, 0.85f * hw);
      put(0.f, -1.f, hw); put(0.55f, 1.f, 0.85f * hw); put(0.55f, -1.f, 0.85f * hw);
      put(0.55f, -1.f, 0.85f * hw); put(0.55f, 1.f, 0.85f * hw); put(1.f, 1.f, 0.f);
    }
    // and the stalks gone to seed that stand over it where it is not mown: a stem and a narrow head (sizes and number priors)
    for (int i = 0; i < 9; ++i) {
      const uint32_t id = 5900u + uint32_t(i);
      const float x = (folHash01(id, 1u) - 0.5f) * kBladePatch, y = (folHash01(id, 2u) - 0.5f) * kBladePatch, h = 0.20f + 0.22f * folHash01(id, 3u);
      const float lean = h * (0.10f + 0.35f * folHash01(id, 4u)), tone = 0.75f + 0.5f * folHash01(id, 5u), seed = folHash01(id, 6u), wide = 0.003f + 0.003f * folHash01(id, 7u);
      const float ts[6] = {0.f, 0.45f, 0.76f, 0.84f, 0.93f, 1.f}, ws[6] = {0.0011f, 0.0009f, 0.0008f, wide, 0.7f * wide, 0.0002f};
      auto put = [&](int k, float side) {
        const float d[10] = {x, y, h * ts[k], side, lean, ws[k], seed, ts[k], -4.f, tone};
        v.insert(v.end(), d, d + 10);
      };
      for (int k = 0; k < 5; ++k) { put(k, -1.f); put(k, 1.f); put(k + 1, 1.f); put(k, -1.f); put(k + 1, 1.f); put(k + 1, -1.f); }
    }
    return v;
  };
  // 14, 15: grown pines from further off
  {
    std::vector<float> v;
    pushPlant(v, 3, 17.f, kPineA, PineA, 0.85f);
    makeLayer(v, true, true);
    v.clear();
    pushPlant(v, 3, 17.f, kPineB, PineB, 0.85f);
    makeLayer(v, true, false);
  }
  makeLayer(turfPatch(), false, false);
}

void Renderer::buildFoliageInstances(const Track& t, const Terrain& terrain, const std::vector<SceneryInstance>& placed, const LaidOut* laid) {
  if (foliage_.size() < 17) return;
  std::vector<std::vector<FoliageInstance>> lists(16);
  auto pushInst = [&](int layer, V3 p, float yaw, float sc, float hSc, float phase, V3 tint) {
    if (t.cover() == Cover::Snow && layer != 0 && layer != 1 && layer != 8 && layer < 13) return;  // (under the snow)
    if (layer < 6 || layer > 9) {
      // no two trees are one green: from blue-green and dark to olive and yellow, neighbours of a kind (30 m or so) alike, each a
      // little its own; needles half as much (priors, within what leaves' measured red to green spans, about 0.5 to 0.9)
      const bool needles = layer == 0 || layer == 1 || layer >= 13;
      const uint32_t gx = uint32_t(int(std::floor(p.x / 30.f))), gy = uint32_t(int(std::floor(p.y / 30.f))), ix = uint32_t(int(p.x * 8.f)), iy = uint32_t(int(p.y * 8.f));
      const float w = (needles ? 0.5f : 1.f) * (1.1f * (folHash01(gx, gy + 77u) - 0.5f) + 1.1f * (folHash01(ix, iy + 78u) - 0.5f));
      const float dark = 1.f - (needles ? 0.15f : 0.30f) * folHash01(ix, iy + 79u) * (1.f - 0.6f * w);
      tint = {tint.x * dark * (1.f + 0.24f * w), tint.y * dark * (1.f + 0.03f * w), tint.z * dark * (1.f - 0.18f * w)};
    }
    lists[size_t(layer)].push_back({p.x, p.y, p.z, sc, std::cos(yaw), std::sin(yaw), hSc, phase, tint.x, tint.y, tint.z, 0.f});
  };
  // nothing grows up through a parked car or a gazebo
  std::vector<V3> under;
  for (const SceneryInstance& in : placed)
    if (in.part.rfind("parked", 0) == 0 || in.part == "gazebo") under.push_back(in.pos);
  auto covered = [&](float x, float y) {
    for (const V3& c : under)
      if (std::hypot(c.x - x, c.y - y) < 2.7f) return true;
    return false;
  };
  // Bounding box of track centreline
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (float s = 0.f; s < t.length(); s += 10.f) {
    const V3 q = t.centre(s);
    x0 = std::min(x0, q.x); y0 = std::min(y0, q.y);
    x1 = std::max(x1, q.x); y1 = std::max(y1, q.y);
  }
  if (t.kind() == TrackKind::Rally) {
    auto floorAt = [&](float px, float py) { return forestFloor(t, terrain, px, py); };
    // the trees (Scenery.h: the trackside cameras look between the same ones)
    const std::vector<Clearing> open = clearings(t);
    uint32_t gi = laid ? laid->seeds : 0;
    const std::vector<ForestTree> own = laid ? std::vector<ForestTree>{} : forestTrees(t, terrain, &gi);
    for (const ForestTree& f : laid ? laid->wood : own) {
      const int layer = f.kind == ForestTree::Fir ? 0 : f.kind == ForestTree::Birch ? 4 : f.kind == ForestTree::Shrub ? 5
                        : f.kind == ForestTree::TallFir ? 13
                        : f.scale < 0.82f || f.phase < 2.8f ? 1  // (the thicket's young firs, and some of the wood's)
                        : f.phase < 4.5f ? 14 : 15;
      pushInst(layer, f.p, f.yaw, f.scale, f.tall, f.phase, f.tint);
    }
    // 3. Understory: arching ferns, shrubs, occasional fallen mossy logs
    for (float y = y0 - 40.f; y < y1 + 40.f; y += 3.0f)
      for (float x = x0 - 40.f; x < x1 + 40.f; x += 3.0f) {
        ++gi;
        const float px = x + (folHash01(gi, 41u) - 0.5f) * 3.0f;
        const float py = y + (folHash01(gi, 42u) - 0.5f) * 3.0f;
        const float d = std::fabs(t.query(px, py).lateral);
        if (d < 5.4f || d > 26.f) continue;
        const float r = folHash01(gi, 43u);
        if (r > 0.55f || covered(px, py)) continue;
        if (r > 0.10f && inClearing(t, open, px, py)) continue;  // (trodden: a few ferns)
        const float pz = floorAt(px, py);
        const float v = 0.78f + 0.34f * folHash01(gi, 44u);
        const V3 tint{v, v, v * 0.92f};
        if (r < 0.32f)
          pushInst(6, {px, py, pz}, 6.2831853f * folHash01(gi, 45u), 0.75f + 0.65f * folHash01(gi, 46u), 1.f,
                   folHash01(gi, 47u) * 6.28f, tint);
        else if (r < 0.52f)
          pushInst(5, {px, py, pz}, 6.2831853f * folHash01(gi, 45u), 0.55f + 0.50f * folHash01(gi, 46u), 0.85f,
                   folHash01(gi, 47u) * 6.28f, tint);
        else if (d > 7.2f && d < 18.f)
          pushInst(8, {px, py, pz}, 6.2831853f * folHash01(gi, 45u), 0.8f + 0.5f * folHash01(gi, 46u), 1.f, 0.f, {v, v, v});
      }
    // the dwarf shrubs of a conifer wood's floor, bilberry and heather, knee high in patches some 6 m across that run together
    // (the oak's crown drawn 0.3 to 0.7 m tall; how much of the floor they cover, a third or so, a prior)
    {
      auto lattice = [&](float x, float y, uint32_t salt) {
        const float fx = std::floor(x), fy = std::floor(y), u = x - fx, v = y - fy, su = u * u * (3 - 2 * u), sv = v * v * (3 - 2 * v);
        auto h = [&](int i, int j) { return folHash01(uint32_t(int(fx) + i) * 73856093u ^ uint32_t(int(fy) + j) * 19349663u, salt); };
        return (h(0, 0) * (1 - su) + h(1, 0) * su) * (1 - sv) + (h(0, 1) * (1 - su) + h(1, 1) * su) * sv;
      };
      for (float s = 0.f; s < t.length(); s += 0.62f)
        for (float side : {-1.f, 1.f})
          for (int k = 0; k < 13; ++k) {
            ++gi;
            const float edge = t.roadEdge(s, side), lat = edge + 1.9f + (float(k) + folHash01(gi, 81u)) * (0.62f + 0.03f * float(k));
            const V3 c = t.centre(s);
            const float hd = t.heading(s), al = (folHash01(gi, 82u) - 0.5f) * 0.9f;
            const V3 q = c + V3{std::cos(hd), std::sin(hd), 0} * al + V3{-std::sin(hd), std::cos(hd), 0} * (side * lat);
            const float grown = 0.65f * lattice(q.x / 6.f, q.y / 6.f, 83u) + 0.35f * lattice(q.x / 1.7f, q.y / 1.7f, 84u);
            if (grown < 0.50f + 0.10f * std::exp(-(lat - edge - 1.9f) / 1.2f) || covered(q.x, q.y) || inClearing(t, open, q.x, q.y)) continue;
            if (std::fabs(t.query(q.x, q.y).lateral) < lat - 0.8f) continue;  // (another stretch of road runs here)
            const bool heather = lattice(q.x / 23.f, q.y / 23.f, 85u) > 0.58f;
            const float v = 0.70f + 0.35f * folHash01(gi, 86u), sc = (0.030f + 0.024f * folHash01(gi, 87u)) * std::clamp((grown - 0.44f) / 0.12f, 0.6f, 1.15f);
            pushInst(11, {q.x, q.y, floorAt(q.x, q.y) - 0.06f - 2.4f * sc}, 6.2831853f * folHash01(gi, 88u), sc, heather ? 0.75f : 1.f, 0.f,
                     heather ? V3{v * 0.80f, v * 0.82f, v * 0.86f} : V3{v * 0.92f, v, v * 0.80f});
          }
    }
    // 4. Dense wild roadside grass verges blending gravel seamlessly into the ditch & trees
    for (float s = 0.f; s < t.length(); s += 0.55f) {
      const V3 c = t.centre(s);
      const float hd = t.heading(s);
      const V3 f{std::cos(hd), std::sin(hd), 0}, l{-std::sin(hd), std::cos(hd), 0};
      for (float side : {-1.f, 1.f}) {
        // (from where the road ends here, thick in some places and bare in others)
        const float edge = t.roadEdge(s, side) - 0.15f;
        const int patch = int(s / 7.f) * 2 + (side > 0.f);
        const float grown = folHash01(uint32_t(patch), 58u) * (1.f - std::fmod(s, 7.f) / 7.f) + folHash01(uint32_t(patch + 2), 58u) * std::fmod(s, 7.f) / 7.f;
        for (int k = 0; k < 2; ++k) {
          ++gi;
          const float r = folHash01(gi, 51u), latAbs = edge + (k == 0 ? 1.5f * r : 1.1f + 2.6f * r);
          if (folHash01(gi, 59u) > 0.35f + 1.1f * grown) continue;
          const V3 gp = c + f * ((folHash01(gi, 52u) - 0.5f) * 0.55f) + l * (side * latAbs);
          const float gz = t.query(gp.x, gp.y).height - 0.02f;
          const float edgeK = std::clamp((latAbs - edge) / 1.6f, 0.f, 1.f);
          const float sc = (0.45f + 0.34f * edgeK) * (0.75f + 0.55f * folHash01(gi, 53u));
          const float hSc = (0.65f + 0.62f * edgeK) * (0.80f + 0.45f * folHash01(gi, 54u));
          const float v = 0.80f + 0.34f * folHash01(gi, 55u);
          pushInst(7, {gp.x, gp.y, gz}, 6.2831853f * folHash01(gi, 56u), sc, hSc,
                   folHash01(gi, 57u) * 6.28f, {v * 1.02f, v, v * 0.90f});
        }
      }
    }
  } else {
    // Circuits & Streets: convert placeScenery trees to lush instanced hero alpha-card trees
    std::vector<std::pair<V3, float>> busy;
    // which species stands where: by its place, so that it is the same one every time
    int gt = 0;
    auto mix = [&](V3 p) { return folHash01(uint32_t(int(p.x * 8.f)), uint32_t(int(p.y * 8.f))); };
    for (const SceneryInstance& in : placed) {
      ++gt;
      if (in.part == "pine" || in.part == "pine_lo")
        pushInst(mix(in.pos) < 0.45f ? 13 : 0, in.pos, in.yaw, in.scale * 0.95f, 0.88f + 0.3f * folHash01(uint32_t(gt), 92u), in.yaw, in.tint);
      else if (in.part == "broad" || in.part == "birch") {
        const float k = mix(in.pos);
        pushInst(in.part == "birch" ? 4 : k < 0.74f ? 10 : k < 0.83f ? 12 : 2, in.pos, in.yaw, in.scale * 0.95f,
                 0.88f + 0.3f * folHash01(uint32_t(gt), 92u), in.yaw, in.tint);
        // a tree left in a field has seeded others round it, and brambles and saplings stand where no mower goes (numbers priors)
        if (in.part == "broad" && t.kind() != TrackKind::Street) {
          const uint32_t id = uint32_t(int(in.pos.x * 8.f)) * 73856093u ^ uint32_t(int(in.pos.y * 8.f)) * 19349663u;
          auto beside = [&](uint32_t j, float r0, float r1, V3& at) {
            const float a = 6.2831853f * folHash01(id, 100u + j), r = r0 + (r1 - r0) * folHash01(id, 120u + j);
            at = in.pos + V3{r * std::cos(a), r * std::sin(a), 0.f};
            at.z = terrain.height(at.x, at.y);
            return std::fabs(t.query(at.x, at.y).lateral) > t.runoff() + 14.f;
          };
          V3 at;
          const int more = int(3.6f * folHash01(id, 98u) * folHash01(id, 99u)), scrub = 3 + int(5.f * folHash01(id, 97u));
          for (int j = 0; j < more; ++j)
            if (beside(uint32_t(j), 5.f, 10.f, at))
              pushInst(folHash01(id, 140u + uint32_t(j)) < 0.6f ? 10 : 2, at, 6.2831853f * folHash01(id, 160u + uint32_t(j)), in.scale * (0.55f + 0.4f * folHash01(id, 180u + uint32_t(j))),
                       0.9f + 0.25f * folHash01(id, 200u + uint32_t(j)), in.yaw, in.tint);
          for (int j = 0; j < scrub; ++j)
            if (beside(8u + uint32_t(j), 0.8f, 4.5f + 2.5f * float(more), at))
              pushInst(11, at, 6.2831853f * folHash01(id, 168u + uint32_t(j)), 0.13f + 0.15f * folHash01(id, 188u + uint32_t(j)), 0.8f, 0.f, in.tint * 0.92f);
        }
      }
      else if (in.part == "bush")
        pushInst(5, in.pos, in.yaw, in.scale * 0.95f, 1.0f, in.yaw, in.tint);
      else {
        const Footprint fp = sceneryFootprint(in.part);
        if (fp.halfX > 0.f) busy.push_back({in.pos, std::hypot(fp.halfX, fp.halfY) + 5.f});
      }
    }
    // Dense continuous background treeline behind the catch fences (circuits & streets)
    uint32_t gi = 0;
    const float mgn = 190.f;
    for (float y = y0 - mgn; y < y1 + mgn; y += 14.f)
      for (float x = x0 - mgn; x < x1 + mgn; x += 14.f) {
        ++gi;
        const float px = x + (folHash01(gi, 61u) - 0.5f) * 14.f;
        const float py = y + (folHash01(gi, 62u) - 0.5f) * 14.f;
        const float d = std::fabs(t.query(px, py).lateral);
        if (d < t.runoff() + 18.f || d > 190.f) continue;
        // (gathered in the country's woods, few between them; a wood's outer trees leafy to the ground)
        const Field land = fieldAt(px, py);
        const bool wood = land.crop == Crop::Wood;
        if (folHash01(gi, 63u) > (wood ? 0.95f : 0.16f)) continue;
        bool ok = true;
        for (const auto& [bp, br] : busy) {
          if ((px - bp.x) * (px - bp.x) + (py - bp.y) * (py - bp.y) < br * br) { ok = false; break; }
        }
        if (!ok) continue;
        const float pz = terrain.height(px, py);
        const float k = folHash01(gi, 64u);
        const float v = 0.78f + 0.30f * folHash01(gi, 65u);
        const V3 tint{v, v, v * 0.94f};
        // (a wood of one sort, with a few of the other)
        const float other = folHash01(gi, 90u);
        const bool fir = firWood(land) ? other < 0.88f : wood && other < 0.06f;
        const int layer = fir ? (k < 0.30f ? 1 : k < 0.65f ? 14 : 15) : k < 0.16f ? 3 : k < 0.80f ? 11 : k < 0.88f ? 12 : 5;
        pushInst(layer, {px, py, pz}, 6.2831853f * folHash01(gi, 66u),
                 0.82f + 0.52f * folHash01(gi, 67u), 0.90f + 0.30f * folHash01(gi, 68u),
                 folHash01(gi, 69u) * 6.28f, tint);
        if (wood)
          for (uint32_t s = 0; s < 4u; ++s) {
            if (land.edge > 30.f && s > 1u) break;
            const float qx = px + (folHash01(gi, 70u + 4u * s) - 0.5f) * 14.f, qy = py + (folHash01(gi, 71u + 4u * s) - 0.5f) * 14.f;
            if (std::fabs(t.query(qx, qy).lateral) < t.runoff() + 14.f) continue;
            pushInst(11, {qx, qy, terrain.height(qx, qy)}, 6.2831853f * folHash01(gi, 72u + 4u * s), 0.24f + 0.22f * folHash01(gi, 73u + 4u * s), 0.85f, 0.f, tint * 0.9f);
          }
      }
    // and the country beyond (a hedge is oak scrub, cut low)
    for (const CountryPlant& c : countryPlants(t, terrain)) {
      const float k = folHash01(uint32_t(int(c.p.x * 8.f)), uint32_t(int(c.p.y * 8.f)));
      const V3 tint{c.v, c.v, c.v * 0.94f};
      if (c.kind == CountryPlant::Shrub) pushInst(11, c.p, c.yaw, 0.26f * c.scale, 0.75f, c.yaw, tint);
      else pushInst(c.kind == CountryPlant::Fir ? (k < 0.5f ? 14 : 15) : k < 0.72f ? 11 : k < 0.92f ? 3 : 12, c.p, c.yaw, c.scale, c.tall, c.yaw, tint);
    }
  }
  plantCells_.clear();
  grassCells_.clear();
  turfCells_.clear();
  turfNear_.of.clear();
  screenMapMade_ = false;
  ground_ = std::make_unique<Track>(t);
  envDirty_ = true;  // (its light comes back off another ground)
  for (size_t i = 0; i < lists.size(); ++i)
    for (const FoliageInstance& f : lists[i]) {
      PlantCell& c = plantCells_[(long long)std::floor(f.px / kPlantCell) * (1LL << 32) ^ ((long long)std::floor(f.py / kPlantCell) & 0xffffffffLL)];
      c.plants.resize(lists.size());
      c.plants[i].push_back(f);
      c.lo = {std::min(c.lo.x, f.px), std::min(c.lo.y, f.py), std::min(c.lo.z, f.pz)};
      c.hi = {std::max(c.hi.x, f.px), std::max(c.hi.y, f.py), std::max(c.hi.z, f.pz)};
    }
}

constexpr float kDwarf = 0.10f;  // oak scrub smaller than this stands for bilberry and heather on a wood's floor

// drops the squares further than `keep` from (gx, gy), and those alone: all of them thrown away at once, the whole field round the car was
// worked out again in one frame, some 70 ms every 200 m
template <class Cells> static void forgetFar(Cells& cells, long long gx, long long gy, long long keep) {
  for (auto it = cells.begin(); it != cells.end();) {
    const long long ix = it->first >> 32, iy = (long long)int32_t(uint32_t(it->first & 0xffffffffLL));
    if (std::llabs(ix - gx) > keep || std::llabs(iy - gy) > keep) it = cells.erase(it);
    else ++it;
  }
}

void Renderer::pickFoliage(V3 eye, const Mat4* vp, float reach, float hero, float small, float grass) {
  picked_.resize(foliage_.size());
  for (auto& p : picked_) p.clear();
  // the view's side planes (from its matrix), as left, right, bottom, top, near
  float pl[5][4];
  if (vp)
    for (int k = 0; k < 5; ++k)
      for (int j = 0; j < 4; ++j) {
        const float w = vp->m[4 * j + 3], a = vp->m[4 * j + (k < 2 ? 0 : k < 4 ? 1 : 2)];
        pl[k][j] = (k & 1) ? w - a : w + a;
      }
  float plLen[5] = {};
  if (vp) for (int k = 0; k < 5; ++k) plLen[k] = std::sqrt(pl[k][0] * pl[k][0] + pl[k][1] * pl[k][1] + pl[k][2] * pl[k][2]);
  auto seen = [&](V3 c, float r) {
    if (!vp) return true;
    for (int k = 0; k < 5; ++k)
      if (pl[k][0] * c.x + pl[k][1] * c.y + pl[k][2] * c.z + pl[k][3] < -r * plLen[k]) return false;
    return true;
  };
  auto flat = [](float x, float y) { return float(std::sqrt(double(x) * x + double(y) * y)); };
  // nearest cells first, so that what they hide is not shaded
  std::vector<std::pair<float, const PlantCell*>> cells;
  for (const auto& [k, c] : plantCells_) {
    const V3 mid = (c.lo + c.hi) * 0.5f + V3{0, 0, 11.f};
    const float r = 0.5f * len(c.hi - c.lo) + 21.f, d = std::hypot(mid.x - eye.x, mid.y - eye.y);
    if (d - r < reach && seen(mid, r)) cells.push_back({d, &c});
  }
  std::sort(cells.begin(), cells.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  const float whole = (vp ? 0.5f : 0.8f) * small;  // (the small ones nearer than this are full size)
  for (const auto& [dc, c] : cells) {
    // (a square all on one side of every distance that matters is taken as it stands, or left: most are)
    const float dx = std::max({c->lo.x - eye.x, eye.x - c->hi.x, 0.f}), dy = std::max({c->lo.y - eye.y, eye.y - c->hi.y, 0.f});
    const float ax = std::max(std::fabs(c->lo.x - eye.x), std::fabs(c->hi.x - eye.x)), ay = std::max(std::fabs(c->lo.y - eye.y), std::fabs(c->hi.y - eye.y));
    const float least = flat(dx, dy) - 0.01f, most = flat(ax, ay) + 0.01f;
    for (size_t i = 0; i < c->plants.size(); ++i) {
      const std::vector<FoliageInstance>& all = c->plants[i];
      const size_t simple = i == 0 ? 9 : i == 2 ? 3 : i == 10 ? 11 : i == 13 ? 14 : i;
      const bool little = i >= 5 && i <= 8;
      if (little && least > small) continue;
      const bool full = little || i == 11 ? most < whole : simple == i || (hero > 0.f ? most < 0.95f * hero : false);
      if (full || (!little && i != 11 && (hero <= 0.f || least > hero))) {
        std::vector<FoliageInstance>& to = picked_[full ? i : simple];
        to.insert(to.end(), all.begin(), all.end());
        continue;
      }
      for (const FoliageInstance& f : all) {
        const float d = flat(f.px - eye.x, f.py - eye.y);
        if ((i >= 5 && i <= 8) || (i == 11 && f.scale < kDwarf)) {  // the small ones shrink away over the last half of their reach
          const float k = vp ? std::clamp((small - d) / (0.5f * small), 0.f, 1.f) : std::clamp((small - d) / (0.2f * small), 0.f, 1.f);
          if (k <= 0.f) continue;
          picked_[i].push_back(f);
          picked_[i].back().scale *= k;
        } else {
          const size_t plain = i == 0 ? 9 : i == 2 ? 3 : i == 10 ? 11 : i == 13 ? 14 : i;
          // (over the last twentieth of their reach, 0.15 s of driving, the boughs give way to the simple form pixel by pixel: it had popped)
          const float k = vp && hero > 0.f && plain != i ? std::clamp((hero - d) / (0.05f * hero), 0.f, 1.f) : d <= hero ? 1.f : 0.f;
          if (k > 0.f) { picked_[i].push_back(f); if (k < 1.f) picked_[i].back().pad = -k; }
          if (k < 1.f) { picked_[plain].push_back(f); if (k > 0.f) picked_[plain].back().pad = -1.f - k; }
        }
      }
    }
  }
  // the verges' grass, round the eye or what a long lens looks at
  const V3 g = grassAt_;
  if (grass > 0.f && ground_ && vp) {
    const bool stage = ground_->kind() == TrackKind::Rally, snowed = ground_->cover() == Cover::Snow;
    // the turf close by: squares of blades on their own grid, found once and kept
    const int gx = int(std::floor(g.x / kBladePatch)), gy = int(std::floor(g.y / kBladePatch)), n = int(std::ceil(kBladeFar / kBladePatch));
    if (turfCells_.size() > std::max<size_t>(20000, 3 * size_t(2 * n + 1) * size_t(2 * n + 1))) { forgetFar(turfCells_, gx, gy, n + 8); turfNear_.of.clear(); }
    turfNear_.about(gx, gy, n);
    size_t place = 0;
    for (int ix = gx - n; ix <= gx + n; ++ix)
      for (int iy = gy - n; iy <= gy + n; ++iy) {
        const FoliageInstance*& here_ = turfNear_.of[place++];
        const float x = (float(ix) + 0.5f) * kBladePatch, y = (float(iy) + 0.5f) * kBladePatch;
        if (flat(x - g.x, y - g.y) > kBladeFar) continue;
        const long long key = (long long)ix * (1LL << 32) ^ (iy & 0xffffffffLL);
        if (!here_) if (const auto it = turfCells_.find(key); it != turfCells_.end()) here_ = &it->second;
        if (!here_) {
          FoliageInstance f{x, y, 0.f, 0.f, 1.f, 0.f, 0.f, kBladeFar, 1.f, 0.f, 0.f, 0.f};
          const TrackHit h = ground_->query(x, y);
          const float al = std::fabs(h.lateral), wall = ground_->barrier(h.lateral);
          const uint32_t id = uint32_t(ix * 73856093LL ^ iy * 19349663LL);
          // (a stage's verge: rough grass from the road's edge to where the wood's floor takes over, thinning out into it: priors)
          const float off = stage ? al - ground_->roadEdge(h.s, h.lateral > 0.f ? 1.f : -1.f) : 0.f;
          const bool here = snowed ? false : stage ? off > 0.15f && off < 3.4f && folHash01(id, 91u) > 0.12f + 0.24f * off
                                  : h.type == SurfaceType::Grass && !h.tyres && al < wall - 0.4f && !ground_->besidePitLane(h.s, h.lateral, 0.7f * kBladePatch) && al - ground_->tarmacHalf() > 0.42f + 0.9f * folHash01(id, 91u) * folHash01(id, 92u);
          if (here) {
            const float e = 0.2f;
            f.pz = h.height;
            f.g = (ground_->query(x + e, y).height - ground_->query(x - e, y).height) / (2.f * e);
            f.b = (ground_->query(x, y + e).height - ground_->query(x, y - e).height) / (2.f * e);
            const float turned = 6.2831853f * folHash01(id, 93u);
            f.cy = std::cos(turned); f.sy = std::sin(turned);
            f.scale = 1.f;
            f.hScale = stage ? 1.5f + 2.0f * folHash01(id, 94u) : 0.85f + 0.35f * folHash01(id, 94u);
            if (stage) f.r = 0.72f + 0.25f * folHash01(id, 95u);
            if (stage) {  // seed stalks, in patches a few metres across, as the seed fell
              const float u = x / 2.6f, w = y / 2.6f, fu = u - std::floor(u), fw = w - std::floor(w);
              const float su = fu * fu * (3.f - 2.f * fu), sw = fw * fw * (3.f - 2.f * fw);
              auto at = [&](int i, int j) { return folHash01(uint32_t((int(std::floor(u)) + i) * 73856093LL ^ (int(std::floor(w)) + j) * 19349663LL), 96u); };
              const float here01 = (at(0, 0) * (1 - su) + at(1, 0) * su) * (1 - sw) + (at(0, 1) * (1 - su) + at(1, 1) * su) * sw;
              f.pad = std::clamp((here01 - 0.42f) / 0.30f, 0.f, 1.f);
            }
          }
          here_ = &turfCells_.emplace(key, f).first->second;
        }
        if (here_->scale > 0.f && seen({x, y, here_->pz}, 0.5f)) picked_[16].push_back(*here_);
      }
  }
  if (grass > 0.f && ground_ && ground_->kind() != TrackKind::Rally) {
    const long long gx = (long long)std::floor(g.x / kGrassCell), gy = (long long)std::floor(g.y / kGrassCell);
    const long long n = (long long)std::ceil(grass / kGrassCell);
    if (grassCells_.size() > size_t(2 * (2 * n + 1) * (2 * n + 1))) forgetFar(grassCells_, gx, gy, n + 2);
    for (long long ix = gx - n; ix <= gx + n; ++ix)
      for (long long iy = gy - n; iy <= gy + n; ++iy) {
        const V3 mid{(float(ix) + 0.5f) * kGrassCell, (float(iy) + 0.5f) * kGrassCell, g.z};
        if (std::hypot(mid.x - g.x, mid.y - g.y) > grass + kGrassCell) continue;
        const long long key = ix * (1LL << 32) ^ (iy & 0xffffffffLL);
        auto it = grassCells_.find(key);
        if (it == grassCells_.end()) {
          it = grassCells_.emplace(key, std::vector<FoliageInstance>()).first;
          const int count = int(q_.perM2 * kGrassCell * kGrassCell);
          for (int k = 0; k < count; ++k) {
            const uint32_t id = uint32_t(ix * 73856093LL ^ iy * 19349663LL) + uint32_t(k) * 83492791u;
            const float x = (float(ix) + folHash01(id, 81u)) * kGrassCell, y = (float(iy) + folHash01(id, 82u)) * kGrassCell;
            const TrackHit h = ground_->query(x, y);
            const float al = std::fabs(h.lateral), wall = ground_->barrier(h.lateral);
            if ((h.type != SurfaceType::Grass && h.type != SurfaceType::Wall) || h.tyres || al > wall - 0.10f) continue;
            // (mown, but for the half metre a mower leaves along the barrier, and where a clump has got away)
            const float left = std::clamp((al - wall + 0.75f) / 0.45f, 0.f, 1.f);
            if (h.type == SurfaceType::Wall && left <= 0.f) continue;
            if (h.type == SurfaceType::Grass && ground_->besidePitLane(h.s, h.lateral, 0.2f)) continue;  // (a clump's width off its line)
            // (none on the soil the tyres have bared along the tarmac, fewer beside it)
            if (al - ground_->pavedHalf(h.lateral) < 0.30f + 0.9f * folHash01(id, 89u) * folHash01(id, 90u)) continue;
            const float yaw = 6.2831853f * folHash01(id, 83u), v = 0.95f + 0.35f * folHash01(id, 84u);
            const float tall = (folHash01(id, 86u) > 0.94f ? 1.5f : 0.75f + 0.45f * folHash01(id, 88u)) * (1.f + 2.2f * left);
            const float wide = 0.17f + 0.12f * folHash01(id, 85u);
            // (the card stands 0.46 m high at scale 1; mown turf 5 cm, as turf trials cut it: 3.8 to 7.6)
            it->second.push_back({x, y, h.height - 0.012f, wide, std::cos(yaw), std::sin(yaw), tall * 0.062f / (0.46f * wide),
                                  6.28f * folHash01(id, 87u), v, v, v, left > 0.f ? 1.25f : 1.f});
          }
        }
        if (vp && !seen({mid.x, mid.y, g.z - 1.f}, 2.f + kGrassCell)) continue;
        for (const FoliageInstance& f : it->second) {
          // (fewer of them with distance, as they close up edge on; the last ones sink into the ground)
          const float d = flat(f.px - g.x, f.py - g.y);
          if (d >= grass) continue;
          const float rank = f.phase / 6.28f, keep = std::clamp(1.15f - 0.75f * d / grass, 0.f, 1.f);
          const float k = std::min(std::clamp((grass - d) / (0.35f * grass), 0.f, 1.f), std::clamp((keep - rank) / 0.12f, 0.f, 1.f));
          // (near by the turf stands blade by blade, and these painted tufts would show for what they are; the long ones stay)
          const float in = f.pad > 1.1f ? 1.f : std::clamp((d - 0.55f * kBladeFar) / (0.35f * kBladeFar), 0.f, 1.f);
          if (k * in <= 0.f) continue;
          picked_[7].push_back(f);
          picked_[7].back().hScale *= k * in;
        }
      }
  }
  for (size_t i = 0; i < foliage_.size(); ++i) {
    foliage_[i].instCount = int(picked_[i].size());
    if (picked_[i].empty()) continue;
    glBindBuffer(GL_ARRAY_BUFFER, foliage_[i].instVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(picked_[i].size() * sizeof(FoliageInstance)), picked_[i].data(), GL_STREAM_DRAW);
  }
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Renderer::setFoliageLight(unsigned p, V3 eye, float fog, float linearOut) {
  auto U = [&](const char* name) { return glGetUniformLocation(p, name); };
  setLightUniforms(p);
  glUniform3f(U("uEye"), eye.x, eye.y, eye.z);
  glUniform1f(U("uFog"), fog);
  glUniform1f(U("uLinearOut"), linearOut);
  glUniform1f(U("uWet"), wet_);
  glUniform1f(U("uRain"), rain_ ? 1.f : 0.f);
  const float flat_ = std::hypot(lightDir_.x, lightDir_.y), slope = lightDir_.z / std::max(flat_, 1e-3f);
  glUniform1f(U("uSunSlope"), trackKind_ == 2 && !rain_ && slope > 0.01f && slope < 0.6f ? slope : 0.f);
  glUniform1i(U("uEnv"), 2);
  glUniform1i(U("uShadowNear"), 4);
  glUniform1i(U("uShadowFar"), 5);
  glUniform1i(U("uShadowCar"), 1);
  glUniformMatrix4fv(U("uLightVpCar"), 1, GL_FALSE, carVp_.m);
  glUniform3fv(U("uSH"), 9, sh_);
  Mat4 off;
  for (float& x : off.m) x = 0;
  off.m[12] = 5.f; off.m[15] = 1.f;
  glUniformMatrix4fv(U("uLightVpNear"), 1, GL_FALSE, near_.valid ? near_.vp.m : off.m);
  glUniform4fv(U("uNearAt"), 1, nearAt_);
  glUniformMatrix4fv(U("uLightVpFar"), 1, GL_FALSE, far_.valid ? far_.vp.m : off.m);
  glUniform2f(U("uSceneBias"), 1.5f * (2.f * near_.half / near_.size) * 0.65f / near_.depth,
              1.5f * (2.f * far_.half / far_.size) * 0.65f / far_.depth);
}

void Renderer::drawFoliage(const Mat4& vp, V3 eye, float fog, float linearOut, float clock, bool reflOnly) {
  if (!foliageProg_ || foliage_.empty()) return;
  glUseProgram(foliageProg_);
  setFoliageLight(foliageProg_, eye, fog, linearOut);
  setBelow(foliageProg_);
  glUniformMatrix4fv(uFolVp_, 1, GL_FALSE, vp.m);
  glUniform1f(uFolClock_, clock);
  glUniform1i(uFolTex_, 13);
  glUniform1i(uFolBarkTex_, 12);
  glUniform1i(glGetUniformLocation(foliageProg_, "uFoliageLit"), 11);  // (in the cars' world detail's place, which no leaf reads)
  glActiveTexture(GL_TEXTURE11);
  glBindTexture(GL_TEXTURE_2D_ARRAY, foliageLitTex_);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(glGetUniformLocation(foliageProg_, "uWorldNrm"), 14);
  glUniform1i(glGetUniformLocation(foliageProg_, "uNoise"), 15);
  glUniform1i(glGetUniformLocation(foliageProg_, "uPressed"), kTurfUnit);
  glDisable(GL_CULL_FACE);
  auto draw = [&] {
    for (const FoliageLayer& L : foliage_) {
      if (L.instCount == 0 || L.proto.vertCount == 0) continue;
      if (reflOnly && !L.refl) continue;
      glBindVertexArray(L.proto.vao);
      glDrawElementsInstanced(GL_TRIANGLES, L.proto.vertCount, GL_UNSIGNED_SHORT, nullptr, L.instCount);
    }
  };
  // depth first, then light only what is seen: a wood is many leaves deep, and each was lit
  static const bool first = !std::getenv("ES_NO_FIRST");
  const bool twice = first && linearOut < 0.5f && !reflOnly && foliageFirstProg_;
  if (linearOut < 0.5f) { glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE); glAlphaToOne(true); }
  if (twice) {
    glUseProgram(foliageFirstProg_);
    glUniformMatrix4fv(glGetUniformLocation(foliageFirstProg_, "uVp"), 1, GL_FALSE, vp.m);
    glUniform3f(glGetUniformLocation(foliageFirstProg_, "uEye"), eye.x, eye.y, eye.z);
    glUniform1f(glGetUniformLocation(foliageFirstProg_, "uClock"), clock);
    glUniform1i(glGetUniformLocation(foliageFirstProg_, "uFoliageTex"), 13);
    glUniform1i(glGetUniformLocation(foliageFirstProg_, "uPressed"), kTurfUnit);
    glUniform1i(glGetUniformLocation(foliageFirstProg_, "uBelowMap"), kBelowUnit);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    draw();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(foliageProg_);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glDepthFunc(GL_EQUAL);
    glDepthMask(GL_FALSE);
  }
  draw();
  if (twice) { glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); }
  glActiveTexture(GL_TEXTURE11);
  glBindTexture(GL_TEXTURE_2D_ARRAY, worldTex_);
  glActiveTexture(GL_TEXTURE0);
  if (linearOut < 0.5f) { glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glAlphaToOne(false); }
  glUseProgram(prog_);
}

// (over the sky just drawn; pixel: its angle, radians. Not under a rain's cloud)
void Renderer::drawStars(const Mat4& vp, V3 eye, float pixel, float time) {
  if (stars_.empty() || !starProg_ || rain_ || day_.skyLevel > 0.004f) return;
  if (!starVao_) {
    glGenVertexArrays(1, &starVao_);
    glGenBuffers(1, &starVbo_);
    glBindVertexArray(starVao_);
    glBindBuffer(GL_ARRAY_BUFFER, starVbo_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
  }
  if (starsAt_ != day_.hour) {
    starsAt_ = day_.hour;
    std::vector<float> v;
    for (const Star& s : stars_) {
      const V3 d = skyDirection(s.dir.x, s.dir.y, day_.hour);
      if (d.z > 0.f) v.insert(v.end(), {d.x, d.y, d.z, s.mag, s.bv});
    }
    starCount_ = int(v.size() / 5);
    glBindBuffer(GL_ARRAY_BUFFER, starVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
  }
  glUseProgram(starProg_);
  setLightUniforms(starProg_);
  glUniformMatrix4fv(glGetUniformLocation(starProg_, "uVp"), 1, GL_FALSE, vp.m);
  glUniform3f(glGetUniformLocation(starProg_, "uEye"), eye.x, eye.y, eye.z);
  glUniform1f(glGetUniformLocation(starProg_, "uPixel"), pixel);
  glUniform1f(glGetUniformLocation(starProg_, "uTime"), time);
  glEnablePointSize(true);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE);
  glBindVertexArray(starVao_);
  glDrawArrays(GL_POINTS, 0, starCount_);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_BLEND);
  glEnablePointSize(false);
}

// Who sits in the stands (Scenery.h standSeats): each block of 10 m its own run of figures, which never change
void Renderer::seatCrowd(const std::vector<SceneryInstance>& placed, const std::array<DayShare, 10>& rows) {
  std::vector<PersonInstance> all;
  blocks_.clear();
  auto rnd = [](uint32_t a, uint32_t b) { return folHash01(a, b); };
  // (summer clothes: a third white or pale, few near black: a prior, after the pictures 01 and 12)
  static const V3 tops[] = {{0.62f, 0.61f, 0.58f}, {0.022f, 0.032f, 0.075f}, {0.42f, 0.43f, 0.45f}, {0.24f, 0.28f, 0.17f}, {0.24f, 0.23f, 0.21f}, {0.52f, 0.51f, 0.48f}, {0.52f, 0.51f, 0.48f},
                            {0.33f, 0.035f, 0.03f}, {0.035f, 0.13f, 0.32f}, {0.42f, 0.27f, 0.03f}, {0.34f, 0.24f, 0.15f}, {0.05f, 0.18f, 0.12f}, {0.040f, 0.042f, 0.046f},
                            {0.60f, 0.59f, 0.57f}, {0.30f, 0.42f, 0.58f}, {0.36f, 0.36f, 0.37f}, {0.58f, 0.36f, 0.34f}, {0.45f, 0.50f, 0.56f}, {0.52f, 0.46f, 0.30f}, {0.40f, 0.05f, 0.04f}};
  static const V3 legs[] = {{0.05f, 0.075f, 0.14f}, {0.03f, 0.045f, 0.09f}, {0.022f, 0.023f, 0.026f}, {0.21f, 0.17f, 0.115f}, {0.075f, 0.075f, 0.075f}, {0.06f, 0.065f, 0.04f}};
  uint32_t id = 7;
  for (const SceneryInstance& in : placed) {
    if (in.part != "stand") continue;
    const std::vector<StandSeat> seats = standSeats(in);
    const V3 along{std::cos(in.yaw), std::sin(in.yaw), 0.f};
    for (int b = 0; b < 6; ++b) {
      CrowdBlock block{{0, 0, 0}, all.size(), 0};
      for (const StandSeat& q : seats) {
        if (!q.taken || std::clamp(int((dot(q.pos - in.pos, along) + 30.f) / 10.f), 0, 5) != b) continue;
        ++id;
        const float yaw = q.yaw + 0.35f * (rnd(id, 51) - 0.5f), size = rnd(id, 62) < 0.12f ? 0.70f + 0.14f * rnd(id, 52) : 0.88f + 0.20f * rnd(id, 52);  // (one in eight a child)
        const float aside = 0.16f * (rnd(id, 63) - 0.5f), on = 0.14f * rnd(id, 64);  // (nobody sits quite in the middle of a seat; some to its edge: priors)
        // (the figure's thighs, 0.80 m up it, on the seat)
        const DayShare& day = rows[size_t(q.row)];
        const float shade = std::floor(100.f * day.sky + 0.5f) + day.ground;  // (both shares in one number: kPeopleVs takes them apart)
        PersonInstance p{{q.pos.x + on * std::cos(q.yaw) - aside * std::sin(q.yaw), q.pos.y + on * std::sin(q.yaw) + aside * std::cos(q.yaw), q.pos.z + kSeatHigh - 0.80f * size, size}, {std::cos(yaw), std::sin(yaw), shade, 0.f}, {0.45f, 1.05f, 0.45f, 1.05f},
                         {1.2f * (rnd(id, 53) - 0.5f), 0.3f, 0.42f * rnd(id, 54) - 0.10f, rnd(id, 55)}, {}, {}};
        if (rnd(id, 56) < 0.25f) { p.arms[0] = 0.42f; p.arms[1] = 1.45f; p.arms[2] = 0.36f; p.arms[3] = 1.55f; p.pose[1] = 1.25f; }  // (folded)
        const V3 top = tops[size_t(19.99f * rnd(id, 57))] * (0.8f + 0.4f * rnd(id, 58)), leg = legs[size_t(5.99f * rnd(id, 59))];
        p.top[0] = top.x; p.top[1] = top.y; p.top[2] = top.z; p.top[3] = 8.f + (rnd(id, 60) < 0.4f ? 1.f : 0.f);
        p.legs[0] = leg.x; p.legs[1] = leg.y; p.legs[2] = leg.z; p.legs[3] = rnd(id, 61);
        block.mid = block.mid + q.pos;
        all.push_back(p);
      }
      block.n = all.size() - block.from;
      if (block.n == 0) continue;
      block.mid = block.mid * (1.f / float(block.n));
      blocks_.push_back(block);
    }
  }
  if (!crowdInst_) glGenBuffers(1, &crowdInst_);
  glBindBuffer(GL_ARRAY_BUFFER, crowdInst_);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all.size() * sizeof(PersonInstance)), all.data(), GL_STATIC_DRAW);
}

void Renderer::drawCrowd(const Mat4& vp, V3 eye, float fog) {
  if (blocks_.empty()) return;
  makePeople();
  if (!peopleProg_) return;
  bool begun = false;
  const bool fine = q_.grass > 30.f;  // (the nearest form is 4000 triangles a head, the next 550)
  const float near = fine ? 70.f : 32.f, nearest = fine ? 35.f : 8.f;
  for (const CrowdBlock& b : blocks_) {
    bool seen = true;
    for (int side = 0; side < 4 && seen; ++side) {
      const int row = side / 2;
      const float sg = side % 2 ? -1.f : 1.f;
      const V3 n{vp.m[3] + sg * vp.m[row], vp.m[7] + sg * vp.m[4 + row], vp.m[11] + sg * vp.m[8 + row]};
      seen = dot(n, b.mid) + vp.m[15] + sg * vp.m[12 + row] > -10.f * len(n);
    }
    if (!seen) continue;
    if (!begun) {
      begun = true;
      glUseProgram(peopleProg_);
      setFoliageLight(peopleProg_, eye, fog, 0.f);
      setBelow(peopleProg_);
      glUniformMatrix4fv(glGetUniformLocation(peopleProg_, "uVp"), 1, GL_FALSE, vp.m);
      glUniform1f(glGetUniformLocation(peopleProg_, "uWarm"), warm());
  glUniform3f(glGetUniformLocation(peopleProg_, "uSunTo"), lightDir_.x, lightDir_.y, lightDir_.z);
      glUniform1f(glGetUniformLocation(peopleProg_, "uFlat"), 0.f);
      glDisable(GL_CULL_FACE);
    }
    // (as large in the picture as at d with the driver's 55 degrees)
    const float d = len(b.mid - eye) * 1.92f / len(V3{vp.m[1], vp.m[5], vp.m[9]});
    const int form = d < nearest ? 5 : d < near ? 2 : d < 90.f ? 3 : 4;
    glBindVertexArray(peopleVao_[form]);
    glBindBuffer(GL_ARRAY_BUFFER, crowdInst_);
    for (GLuint k = 0; k < 6; ++k)
      glVertexAttribPointer(4 + k, 4, GL_FLOAT, GL_FALSE, sizeof(PersonInstance), (void*)(b.from * sizeof(PersonInstance) + k * 4 * sizeof(float)));
    glDrawElementsInstanced(GL_TRIANGLES, peopleCount_[form], GL_UNSIGNED_SHORT, nullptr, GLsizei(b.n));
  }
  if (begun) glUseProgram(prog_);
}

void Renderer::makePeople() {
  if (peopleInst_) return;
  constexpr int kV = 12 * int(sizeof(float));
  {
    const std::string fs(kFoliageFs);
    peopleProg_ = compile(kPeopleVs, (fs.substr(0, fs.find("void main()")) + kPeopleMain).c_str());
    glGenBuffers(1, &peopleInst_);
    glGenVertexArrays(6, peopleVao_);
    glGenBuffers(6, peopleVbo_);
    glGenBuffers(6, peopleIbo_);
    for (int i = 0; i < 6; ++i) {
      // (each corner once, and which three make each triangle: a full stand's 130,000 triangles had 390,000 corners to place)
      const std::vector<float> each = i < 2 ? personMesh(i == 0) : seatedMesh(i == 5 ? 3 : 4 - i);
      std::vector<float> v;
      std::vector<uint16_t> which;
      std::map<std::array<float, 12>, uint16_t> known;
      for (size_t k = 0; k + 12 <= each.size(); k += 12) {
        std::array<float, 12> q;
        std::copy_n(each.begin() + std::ptrdiff_t(k), 12, q.begin());
        const auto [it, fresh] = known.emplace(q, uint16_t(v.size() / 12));
        if (fresh) v.insert(v.end(), q.begin(), q.end());
        which.push_back(it->second);
      }
      peopleCount_[i] = int(which.size());
      glBindVertexArray(peopleVao_[i]);
      glBindBuffer(GL_ARRAY_BUFFER, peopleVbo_[i]);
      glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, peopleIbo_[i]);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(which.size() * sizeof(uint16_t)), which.data(), GL_STATIC_DRAW);
      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, kV, (void*)0);
      glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, kV, (void*)(3 * sizeof(float)));
      glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, kV, (void*)(6 * sizeof(float)));
      glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, kV, (void*)(8 * sizeof(float)));
      for (GLuint k = 0; k < 4; ++k) glEnableVertexAttribArray(k);
      for (GLuint k = 4; k < 10; ++k) { glEnableVertexAttribArray(k); glVertexAttribDivisor(k, 1); }
    }
  }
}

void Renderer::drawPeople(const People& people, const Mat4& vp, V3 eye, float fog, float linearOut, float reach) {
  if (people.all().empty()) return;
  constexpr int kV = 12 * int(sizeof(float));
  auto layout = [&] {
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, kV, (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, kV, (void*)(3 * sizeof(float)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, kV, (void*)(6 * sizeof(float)));
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, kV, (void*)(8 * sizeof(float)));
    for (GLuint k = 0; k < 4; ++k) glEnableVertexAttribArray(k);
  };
  makePeople();
  if (!tapeVao_) {
    glGenVertexArrays(1, &tapeVao_);
    glGenBuffers(1, &tapeVbo_);
    glBindVertexArray(tapeVao_);
    glBindBuffer(GL_ARRAY_BUFFER, tapeVbo_);
    layout();
  }
  if (!peopleProg_) return;
  // the tape: built again when a car has taken some down
  if (tapesOf_ != &people || tapesDown_ != people.tapesDown()) {
    tapesOf_ = &people;
    tapesDown_ = people.tapesDown();
    std::vector<float> v;
    auto quad = [&](V3 a, V3 b, V3 c, V3 d, float region, float u0, float u1) {
      const V3 n = norm(cross(b - a, d - a));
      auto put = [&](V3 p, float u, float w) { v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, region, float(kWorld), u, w, 1, 0}); };
      put(a, u0, 0); put(b, u1, 0); put(c, u1, 1); put(a, u0, 0); put(c, u1, 1); put(d, u0, 1);
    };
    for (const Tape& t : people.tapes())
      for (size_t i = 0; i < t.canes.size(); ++i) {
        const V3 a = t.canes[i];
        const V3 along = norm(t.canes[std::min(i + 1, t.canes.size() - 1)] - t.canes[i ? i - 1 : 0]), across{-along.y, along.x, 0.f};
        const V3 up = t.down ? across : V3{0, 0, 1};
        const V3 foot = a + V3{0, 0, t.down ? 0.03f : -0.1f};
        for (V3 w : {along, V3{-along.y, along.x, 0.f}}) quad(foot - w * 0.012f, foot + w * 0.012f, foot + w * 0.012f + up * 1.2f, foot - w * 0.012f + up * 1.2f, kCane, 0, 0);
        if (i + 1 == t.canes.size()) continue;
        const V3 b = t.canes[i + 1];
        constexpr int kBits = 6;
        for (int k = 0; k < kBits; ++k) {
          auto at = [&](int j) {
            const float u = float(j) / float(kBits), sag = 4.f * u * (1.f - u);
            return a * (1.f - u) + b * u + (t.down ? across * (0.5f + 0.35f * sag) + V3{0, 0, 0.04f} : V3{0, 0, 0.98f - 0.07f * sag});
          };
          const V3 w = t.down ? across * 0.07f : V3{0, 0, 0.07f};
          quad(at(k), at(k + 1), at(k + 1) + w, at(k) + w, kTapeBand, len(b - a) * float(k) / kBits, len(b - a) * float(k + 1) / kBits);
        }
      }
    for (const Flag& f : people.flags()) {
      constexpr int kBits = 18;
      const V3 along{std::cos(f.yaw), std::sin(f.yaw), 0.f}, n{-along.y, along.x, 0.f};
      auto put = [&](int i, float w) {
        const float u = float(i) / float(kBits);
        const V3 p = f.top + along * (1.5f * u) - V3{0, 0, 0.95f * w + 0.18f * u * u};
        v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, float(kCloth + f.design), float(kWorld), u, w, 1.f, std::fmod(f.top.x * 0.37f + f.top.y * 0.61f, 6.28f)});
      };
      for (int i = 0; i < kBits; ++i) { put(i, 0); put(i + 1, 0); put(i + 1, 1); put(i, 0); put(i + 1, 1); put(i, 1); }
    }
    gearFrom_ = int(v.size() / 12);
    for (const Belonging& b : people.belongings()) {
      const V3 up = b.up, x = norm(V3{std::cos(b.yaw), std::sin(b.yaw), 0.f} - up * (std::cos(b.yaw) * up.x + std::sin(b.yaw) * up.y)), y = cross(up, x);
      auto face = [&](V3 p0, V3 p1, V3 p2, V3 p3, float colour) {
        const V3 q[4] = {p0, p1, p2, p3}, n0 = norm(cross(p1 - p0, p3 - p0)), n = x * n0.x + y * n0.y + up * n0.z;
        for (int i : {0, 1, 2, 0, 2, 3}) {
          const V3 at = b.pos + x * q[i].x + y * q[i].y + up * q[i].z;
          // (a rug's place across it: 64ths of its depth, and its width as the fraction)
          const float w = colour >= 10.f ? std::floor((q[i].x / 1.3f + 0.5f) * 63.9f) + 0.999f * (q[i].y / 1.3f + 0.5f) : 0.f;
          v.insert(v.end(), {at.x, at.y, at.z, n.x, n.y, n.z, float(kGear), float(kWorld), colour, w, q[i].z < 0.05f ? 0.7f : 0.95f, q[i].z});
        }
      };
      auto box = [&](V3 lo, V3 hi, float colour, float top) {
        face({hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {hi.x, lo.y, hi.z}, colour);
        face({lo.x, hi.y, lo.z}, {lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {lo.x, hi.y, hi.z}, colour);
        face({hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, {lo.x, hi.y, hi.z}, {hi.x, hi.y, hi.z}, colour);
        face({lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}, colour);
        face({lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}, top);
      };
      auto rod = [&](V3 a, V3 c) {  // (three-sided, 16 mm)
        const V3 d = norm(c - a), e = norm(cross(d, std::fabs(d.z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0})), f = cross(d, e);
        V3 o[3];
        for (int k = 0; k < 3; ++k) o[k] = e * (0.009f * std::cos(2.0944f * float(k))) + f * (0.009f * std::sin(2.0944f * float(k)));
        for (int k = 0; k < 3; ++k) face(a + o[k], a + o[(k + 1) % 3], c + o[(k + 1) % 3], c + o[k], 6.f);
      };
      const float colour = float(b.colour);
      if (b.kind == Belonging::FoldingChair) {
        // a camp chair: cloth slung between crossed steel legs, its back leaning, arms of webbing (its sizes: priors)
        const V3 fl{0.20f, 0.27f, 0.43f}, bl{-0.24f, 0.25f, 0.37f}, tl{-0.38f, 0.27f, 0.86f}, al{0.22f, 0.30f, 0.62f}, cl{-0.30f, 0.29f, 0.60f};
        auto r = [](V3 q) { return V3{q.x, -q.y, q.z}; };
        const V3 fm{0.19f, 0.f, 0.39f}, bm{-0.23f, 0.f, 0.33f}, tm{-0.41f, 0.f, 0.84f};
        face(r(fl), fm, bm, r(bl), colour); face(fm, fl, bl, bm, colour);
        face(r(bl), bm, tm, r(tl), colour); face(bm, bl, tl, tm, colour);
        for (int s = 0; s < 2; ++s) {
          auto m = [&](V3 q) { return s ? r(q) : q; };
          face(m(al), m(al + V3{0, -0.05f, 0}), m(cl + V3{0, -0.05f, 0}), m(cl), colour);
          rod(m({0.24f, 0.28f, 0.f}), m(cl)); rod(m({-0.30f, 0.28f, 0.f}), m(al)); rod(m({-0.24f, 0.27f, 0.36f}), m(tl));
          rod(m({0.26f, 0.26f, 0.f}), m({0.20f, -0.26f, 0.42f})); rod(m({-0.30f, 0.26f, 0.f}), m({-0.24f, -0.25f, 0.36f}));
        }
      } else if (b.kind == Belonging::CoolBox) {
        box({-0.15f, -0.21f, 0.f}, {0.15f, 0.21f, 0.27f}, colour, 7.f);
        box({-0.16f, -0.22f, 0.27f}, {0.16f, 0.22f, 0.33f}, 7.f, 7.f);
      } else {
        constexpr int kBits = 4;  // (it lies on the grass, a little uneven)
        auto at = [&](int i, int j) { return V3{1.3f * (float(i) / kBits - 0.5f), 1.3f * (float(j) / kBits - 0.5f), 0.03f + 0.018f * float((i * 7 + j * 5) % 3) / 2.f}; };
        for (int i = 0; i < kBits; ++i)
          for (int j = 0; j < kBits; ++j) face(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), 10.f + colour);
      }
    }
    tapeCount_ = int(v.size() / 12);
    glBindBuffer(GL_ARRAY_BUFFER, tapeVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
  }
  // who is in the picture
  std::vector<PersonInstance> in[2];
  // umbrellas, by colour: eight ribs, 1.0 m across and 0.22 m deep, over the head of whoever holds one
  static const V3 kBrolly[] = {{0.020f, 0.021f, 0.025f}, {0.018f, 0.028f, 0.075f}, {0.30f, 0.025f, 0.03f}, {0.03f, 0.10f, 0.055f}, {0.46f, 0.45f, 0.42f}, {0.40f, 0.26f, 0.03f}};
  static std::vector<float> brolly[6], shafts;
  for (auto& v : brolly) v.clear();
  shafts.clear();
  auto umbrella = [&](const Person& p, float colour, float how) {
    const float k = p.height / 1.75f, c = std::cos(p.yaw), sn = std::sin(p.yaw), lean = 0.10f + 0.16f * how;
    auto out = [&](V3 q) { return p.pos + V3{c * q.x - sn * q.y, sn * q.x + c * q.y, q.z}; };  // (ahead, left, up: from the feet)
    const V3 hand{0.30f * k, -0.17f * k, 1.24f * k}, top{0.10f * k + 0.3f * lean, -0.06f, 1.75f * k + 0.36f};
    const V3 axis = norm(top - hand), e = norm(cross(axis, V3{0, 1, 0})), f = cross(axis, e);
    const int which = colour < 0.45f ? 0 : colour < 0.62f ? 1 : colour < 0.74f ? 2 : colour < 0.84f ? 3 : colour < 0.93f ? 4 : 5;
    std::vector<float>& v = brolly[which];
    auto put = [&](std::vector<float>& to, V3 q, V3 n, float region, float u, float w, float open) {
      const V3 at = out(q), m = V3{c * n.x - sn * n.y, sn * n.x + c * n.y, n.z};
      to.insert(to.end(), {at.x, at.y, at.z, m.x, m.y, m.z, region, float(kWorld), u, w, open, 0});
    };
    constexpr float kR[4] = {0.f, 0.20f, 0.38f, 0.50f}, kDrop[4] = {0.f, 0.030f, 0.110f, 0.220f};
    constexpr int kAround = 16;  // (the ribs, and the cloth's hollow between two)
    auto spot = [&](int i, int ring, V3& q, V3& n) {
      const float a = 6.2831853f * float(i) / float(kAround), hollow = i % 2 ? 1.f - 0.07f * float(ring) / 3.f : 1.f, rr = kR[ring] * hollow;
      const V3 away = e * std::cos(a) + f * std::sin(a);
      q = top + away * rr - axis * (kDrop[ring] * (i % 2 ? 0.93f : 1.f));
      n = norm(axis * 0.55f + away * (1.6f * kR[ring]));
    };
    V3 qs[kAround + 1][4], ns[kAround + 1][4];
    for (int i = 0; i <= kAround; ++i)
      for (int ring = 0; ring < 4; ++ring) spot(i, ring, qs[i][ring], ns[i][ring]);
    v.reserve(v.size() + 300 * 12);
    for (int i = 0; i < kAround; ++i)
      for (int ring = 0; ring < 3; ++ring) {
        const V3 q[4] = {qs[i][ring], qs[i][ring + 1], qs[i + 1][ring + 1], qs[i + 1][ring]}, n[4] = {ns[i][ring], ns[i][ring + 1], ns[i + 1][ring + 1], ns[i + 1][ring]};
        for (int j : {0, 1, 2, 0, 2, 3}) {
          if (ring == 0 && j == 3) break;
          put(v, q[j], n[j], float(kUmbrella), float(i + (j == 2 || j == 3)) / float(kAround), kR[ring + (j == 1 || j == 2)], 1.f);
        }
        if (ring == 0) v.resize(v.size() - v.size() % 36);
      }
    for (V3 w : {e * 0.005f, f * 0.005f}) {
      const V3 a = hand - axis * 0.10f, b = top + axis * 0.05f, n = norm(cross(b - a, w));
      for (V3 q : {a - w, b - w, b + w, a - w, b + w, a + w}) put(shafts, q, n, 5.f, 0, 0, 1.f);
    }
  };
  // a cup or a can in the right hand: 8 cm across and 11 high, or 6.6 and 12, eight-sided (sizes as sold; its colours: priors)
  auto drink = [&](const Person& p, float low, float which) {
    const float k = p.height / 1.75f, c = std::cos(p.yaw), sn = std::sin(p.yaw);
    const bool can = which > 0.6f;
    const float r0 = can ? 0.033f : 0.029f, r1 = can ? 0.033f : 0.040f, high = can ? 0.12f : 0.11f;
    const float colour = can ? (which > 0.87f ? 6.f : which > 0.73f ? 2.f : 4.f) : which < 0.4f ? 7.f : 5.f;
    const float lean = low * (p.seat == Seat::Grass ? 0.12f : -0.20f);  // (forward, as kPeopleVs has them sit)
    const V3 foot{(0.350f - 0.08f * low + 0.30f * lean) * k, -0.135f * k, (1.205f - 0.08f * lean - low * (p.seat == Seat::Grass ? 0.775f : 0.375f)) * k};
    auto put = [&](V3 q, V3 n, float col) {
      shafts.insert(shafts.end(), {p.pos.x + c * q.x - sn * q.y, p.pos.y + sn * q.x + c * q.y, p.pos.z + q.z, c * n.x - sn * n.y, sn * n.x + c * n.y, n.z, float(kGear), float(kWorld), col, 0.f, 1.f, 0.f});
    };
    for (int i = 0; i < 8; ++i) {
      const float a0 = 0.7853982f * float(i), a1 = a0 + 0.7853982f;
      const V3 u{std::cos(a0), std::sin(a0), 0.f}, w{std::cos(a1), std::sin(a1), 0.f}, top{0, 0, high};
      put(foot + u * r0, u, colour); put(foot + w * r0, w, colour); put(foot + w * r1 + top, w, colour);
      put(foot + u * r0, u, colour); put(foot + w * r1 + top, w, colour); put(foot + u * r1 + top, u, colour);
      put(foot + top, {0, 0, 1}, can ? 6.f : 3.f); put(foot + u * r1 + top, {0, 0, 1}, can ? 6.f : 3.f); put(foot + w * r1 + top, {0, 0, 1}, can ? 6.f : 3.f);
    }
  };
  auto rnd = [](uint32_t a, uint32_t b) { return folHash01(a, b); };
  for (const Person& p : people.all()) {
    const V3 mid = p.pos + V3{0, 0, 0.9f};
    const float d = len(mid - eye);
    if (d > reach) continue;
    bool seen = true;
    for (int side = 0; side < 4 && seen; ++side) {
      const int row = side / 2;
      const float sg = side % 2 ? -1.f : 1.f;
      const V3 n{vp.m[3] + sg * vp.m[row], vp.m[7] + sg * vp.m[4 + row], vp.m[11] + sg * vp.m[8 + row]};
      seen = dot(n, mid) + vp.m[15] + sg * vp.m[12 + row] > -3.f * len(n);
    }
    if (!seen) continue;
    const float pace = std::hypot(p.vel.x, p.vel.y), a = std::min(pace / 5.f, 1.f) * 0.75f + std::min(pace / 1.2f, 1.f) * 0.35f;
    const float still = 1.f - std::min(pace / 0.8f, 1.f);
    const float low = p.down * p.down * (3.f - 2.f * p.down);
    PersonInstance q{{p.pos.x, p.pos.y, p.pos.z, p.height / 1.75f}, {std::cos(p.yaw), std::sin(p.yaw), p.gait, a}, {0.06f, 0.22f, 0.03f, 0.18f}, {p.head, 0.f, 0.16f * a, rnd(p.look, 31)}, {}, {}};
    auto arms = [&](float s, const float (&to)[4], float across) {
      for (int i = 0; i < 4; ++i) q.arms[i] += (to[i] - q.arms[i]) * s;
      q.pose[1] = across * s;
    };
    const float pose = rnd(p.look, 33);
    // in the rain most of those with a hand free hold an umbrella (six in ten, how it is held, its size: priors); one running lets it hang back
    const bool sheltered = rain_ && !snow_ && !p.marshal && p.height > 1.45f && (p.habit == Habit::Idle || p.habit == Habit::Folded) && rnd(p.look, 41) < 0.75f;
    if (sheltered) {
      arms(1.f, {0.45f, 1.75f, 0.03f, 0.18f}, 0.25f);
      Person under = p;
      under.pos.z -= low * (p.seat == Seat::Grass ? 0.775f : 0.375f) * p.height / 1.75f;
      umbrella(under, rnd(p.look, 42), rnd(p.look, 43));
    } else if (p.habit == Habit::Folded) arms(still, {0.42f, 1.45f, 0.36f, 1.55f}, 1.25f);
    else if (p.habit == Habit::Films) arms(still * p.raised, {1.05f, 0.95f, 0.10f, 0.3f}, 0.25f);
    else if (p.habit == Habit::Waves) arms(still * p.raised, {2.65f + 0.2f * std::sin(9.f * clock_ + 6.f * rnd(p.look, 32)), 0.35f, 2.3f, 0.5f}, 0.f);
    else if (p.habit == Habit::Flag) arms(1.f, {1.75f + (0.12f + 0.3f * p.raised) * std::sin((2.f + 3.f * rnd(p.look, 39)) * clock_ + 6.f * rnd(p.look, 32)), 1.05f, 0.03f, 0.18f}, 0.f);
    else if (p.marshal) {}
    else if (p.habit == Habit::Idle && still > 0.95f && ((pose >= 0.46f && pose < 0.60f) || (low > 0.9f && rnd(p.look, 48) < 0.4f))) {
      arms(1.f, {0.30f, 1.62f, 0.03f, 0.18f}, 0.35f);  // (a drink in one hand; more of those sitting: shares are priors)
      if (d < 60.f) drink(p, low, rnd(p.look, 49));
    } else if (pose < 0.34f) arms(still, {-0.12f, 0.75f, -0.12f, 0.75f}, 0.55f);  // (hands in pockets)
    else if (pose < 0.46f) arms(still, {-0.35f, 1.35f, -0.35f, 1.35f}, 0.75f);  // (on the hips)
    else if (pose < 0.70f) arms(still, {-0.10f, 0.75f, 0.03f, 0.18f}, 0.40f);   // (one pocket)
    else if (pose < 0.76f) arms(still, {1.55f, 2.0f, 0.03f, 0.18f}, 0.60f);     // (shading the eyes)
    // clothes: mostly dark or neutral outdoors, a few bright ones (as the race photographs have them)
    // (black cloth out of doors is no blacker than 0.04 to 0.05: priors)
    static const V3 tops[] = {{0.045f, 0.047f, 0.053f}, {0.032f, 0.045f, 0.095f}, {0.10f, 0.10f, 0.105f}, {0.05f, 0.065f, 0.035f}, {0.24f, 0.23f, 0.21f}, {0.52f, 0.51f, 0.48f},
                              {0.33f, 0.035f, 0.03f}, {0.035f, 0.13f, 0.32f}, {0.42f, 0.27f, 0.03f}, {0.16f, 0.11f, 0.065f}, {0.05f, 0.18f, 0.12f}, {0.040f, 0.042f, 0.047f}};
    static const V3 legs[] = {{0.05f, 0.075f, 0.14f}, {0.04f, 0.058f, 0.11f}, {0.040f, 0.041f, 0.045f}, {0.21f, 0.17f, 0.115f}, {0.075f, 0.075f, 0.075f}, {0.06f, 0.065f, 0.04f}};
    const V3 top = p.marshal ? V3{0.75f, 0.20f, 0.02f} : tops[size_t(11.99f * rnd(p.look, 34))] * (0.8f + 0.4f * rnd(p.look, 35));
    const V3 leg = p.marshal ? V3{0.035f, 0.04f, 0.06f} : legs[size_t(5.99f * rnd(p.look, 36))];
    q.top[0] = top.x; q.top[1] = top.y; q.top[2] = top.z;
    q.top[3] = (rnd(p.look, 37) < 0.35f ? 1.f : 0.f) + (p.marshal ? 2.f : 0.f) + (p.habit == Habit::Flag ? 4.f : 0.f) + (!p.marshal && rnd(p.look, 47) < 0.17f ? 16.f : 0.f) + (p.seat != Seat::None ? 32.f : 0.f);  // (16: in a yellow waistcoat)
    if (low > 0.f) q.turn[3] = -low - (p.seat == Seat::Grass ? 2.f : 0.f);
    q.legs[0] = leg.x; q.legs[1] = leg.y; q.legs[2] = leg.z; q.legs[3] = rnd(p.look, 38);
    in[d < 32.f && linearOut < 0.5f ? 0 : 1].push_back(q);
  }
  glUseProgram(peopleProg_);
  setFoliageLight(peopleProg_, eye, fog, linearOut);
  setBelow(peopleProg_);
  glUniformMatrix4fv(glGetUniformLocation(peopleProg_, "uVp"), 1, GL_FALSE, vp.m);
  glUniform1f(glGetUniformLocation(peopleProg_, "uWarm"), warm());
  glUniform3f(glGetUniformLocation(peopleProg_, "uSunTo"), lightDir_.x, lightDir_.y, lightDir_.z);
  const GLint flat = glGetUniformLocation(peopleProg_, "uFlat");
  glUniform1f(flat, 0.f);
  glDisable(GL_CULL_FACE);
  std::vector<PersonInstance> all = in[0];
  all.insert(all.end(), in[1].begin(), in[1].end());
  glBindBuffer(GL_ARRAY_BUFFER, peopleInst_);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all.size() * sizeof(PersonInstance)), all.data(), GL_STREAM_DRAW);
  auto draw = [&](int form, size_t from, size_t n) {
    if (n == 0) return;
    glBindVertexArray(peopleVao_[form]);
    glBindBuffer(GL_ARRAY_BUFFER, peopleInst_);
    for (GLuint k = 0; k < 6; ++k)
      glVertexAttribPointer(4 + k, 4, GL_FLOAT, GL_FALSE, sizeof(PersonInstance), (void*)(from * sizeof(PersonInstance) + k * 4 * sizeof(float)));
    glDrawElementsInstanced(GL_TRIANGLES, peopleCount_[form], GL_UNSIGNED_SHORT, nullptr, GLsizei(n));
  };
  draw(0, 0, in[0].size());
  draw(1, in[0].size(), in[1].size());
  if (tapeCount_ > 0) {
    for (GLuint k = 4; k < 10; ++k) glVertexAttrib4f(k, 0, 0, 0, 0);
    glBindVertexArray(tapeVao_);
    glDrawArrays(GL_TRIANGLES, 0, tapeCount_);
    glVertexAttrib1f(5, 1.f);  // (what the scenery and the marks count on: no occlusion of their own)
  }
  if (!shafts.empty()) {
    if (!brollyVao_) {
      glGenVertexArrays(1, &brollyVao_);
      glGenBuffers(1, &brollyVbo_);
      glBindVertexArray(brollyVao_);
      glBindBuffer(GL_ARRAY_BUFFER, brollyVbo_);
      layout();
    }
    std::vector<float>& all_ = shafts;  // (the shafts first, then each colour's)
    GLint from = GLint(all_.size() / 12);
    for (const auto& v : brolly) all_.insert(all_.end(), v.begin(), v.end());
    for (GLuint k = 4; k < 10; ++k) glVertexAttrib4f(k, 0, 0, 0, 0);
    glBindVertexArray(brollyVao_);
    glBindBuffer(GL_ARRAY_BUFFER, brollyVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all_.size() * sizeof(float)), all_.data(), GL_STREAM_DRAW);
    glVertexAttrib4f(8, 0, 0, 0, 1);  // (a brim's colour is a hat's: dark)
    glDrawArrays(GL_TRIANGLES, 0, from);
    for (int k = 0; k < 6; ++k) {
      const GLsizei n = GLsizei(brolly[k].size() / 12);
      glVertexAttrib4f(8, kBrolly[k].x, kBrolly[k].y, kBrolly[k].z, 0);
      if (n) glDrawArrays(GL_TRIANGLES, from, n);
      from += n;
    }
    glVertexAttrib4f(8, 0, 0, 0, 0);
    glVertexAttrib1f(5, 1.f);
  }
  if (ropeOn_) {  // the winch's rope, hanging a little when it is slack, and its strap round the trunk
    if (!ropeVao_) {
      glGenVertexArrays(1, &ropeVao_);
      glGenBuffers(1, &ropeVbo_);
      glBindVertexArray(ropeVao_);
      glBindBuffer(GL_ARRAY_BUFFER, ropeVbo_);
      layout();
    }
    static std::vector<float> v;
    v.clear();
    constexpr int kBits = 12;
    const V3 d = ropeTo_ - ropeFrom_, side = norm(V3{-d.y, d.x, 0.f});
    const float hang = 0.35f / (1.f + ropePull_ / 1500.f);
    auto at = [&](int k) { const float u = float(k) / float(kBits); return ropeFrom_ + d * u - V3{0, 0, hang * 4.f * u * (1.f - u)}; };
    for (int k = 0; k < kBits; ++k)
      for (V3 w : {side * 0.009f, V3{0, 0, 0.009f}}) {
        const V3 a = at(k), b = at(k + 1), n = norm(cross(b - a, w));
        for (V3 p : {a - w, b - w, b + w, a - w, b + w, a + w}) v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, kCane, float(kWorld), 0, 0, 1, 0});
      }
    for (GLuint k = 4; k < 10; ++k) glVertexAttrib4f(k, 0, 0, 0, 0);
    glBindVertexArray(ropeVao_);
    glBindBuffer(GL_ARRAY_BUFFER, ropeVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(v.size() / 12));
    glVertexAttrib1f(5, 1.f);
  }
  // their shadows, each point of the ground darkened once
  if (linearOut < 0.5f && day_.sunDir.z > 0.03f && dot(day_.sunColour, V3{1, 1, 1}) > 0.02f) {
    glUniform1f(flat, 1.f);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xff);
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilFunc(GL_EQUAL, 0, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2.f, -4.f);
    draw(1, 0, all.size());
    if (tapeCount_ > gearFrom_) {
      for (GLuint k = 4; k < 10; ++k) glVertexAttrib4f(k, 0, 0, 0, 0);
      glBindVertexArray(tapeVao_);
      glDrawArrays(GL_TRIANGLES, gearFrom_, tapeCount_ - gearFrom_);
      glVertexAttrib1f(5, 1.f);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
  }
  glUseProgram(prog_);
}

void Renderer::drawFoliageDepth(const Mat4& vp) {
  if (!foliageDepthProg_ || foliage_.empty()) return;
  glUseProgram(foliageDepthProg_);
  glUniformMatrix4fv(uFolDepthVp_, 1, GL_FALSE, vp.m);
  glActiveTexture(GL_TEXTURE13);
  glBindTexture(GL_TEXTURE_2D_ARRAY, foliageTex_);
  glUniform1i(uFolDepthTex_, 13);
  glActiveTexture(GL_TEXTURE0);
  glDisable(GL_CULL_FACE);
  for (const FoliageLayer& L : foliage_) {
    if (!L.castShadow || L.instCount == 0 || L.proto.vertCount == 0) continue;
    glBindVertexArray(L.proto.vao);
    glDrawElementsInstanced(GL_TRIANGLES, L.proto.vertCount, GL_UNSIGNED_SHORT, nullptr, L.instCount);
  }
  glUseProgram(sceneDepthProg_);
}

void Renderer::shutdown() {
  for (Mesh* m : {&track_, &cube_, &wheel_, &posts_, &reflScenery_, &verge_}) {
    glDeleteBuffers(1, &m->vbo);
    glDeleteVertexArrays(1, &m->vao);
  }
  if (guideVao_) { glDeleteBuffers(1, &guideVbo_); glDeleteVertexArrays(1, &guideVao_); }
  if (zoneVao_) { glDeleteBuffers(1, &zoneVbo_); glDeleteVertexArrays(1, &zoneVao_); }
  glDeleteBuffers(1, &skidVbo_);
  glDeleteVertexArrays(1, &skidVao_);
  glDeleteVertexArrays(1, &skyVao_);
  glDeleteTextures(1, &surfTex_);
  glDeleteTextures(1, &noiseTex_);
  if (floodTex_) glDeleteTextures(1, &floodTex_);
  if (waterTex_) glDeleteTextures(1, &waterTex_);
  if (rubberTex_) glDeleteTextures(1, &rubberTex_);
  glDeleteTextures(1, &carTex_);
  for (auto& [k, v] : liveries_) glDeleteTextures(1, &v.tex);
  if (worldTex_) glDeleteTextures(1, &worldTex_);
  if (worldAlbTex_) glDeleteTextures(1, &worldAlbTex_);
  if (worldNrmTex_) glDeleteTextures(1, &worldNrmTex_);
  if (foliageTex_) glDeleteTextures(1, &foliageTex_);
  if (foliageLitTex_) glDeleteTextures(1, &foliageLitTex_);
  for (FoliageLayer& L : foliage_) {
    glDeleteBuffers(1, &L.proto.vbo);
    glDeleteBuffers(1, &L.proto.ibo);
    glDeleteBuffers(1, &L.instVbo);
    glDeleteVertexArrays(1, &L.proto.vao);
  }
  foliage_.clear();
  if (peopleProg_) glDeleteProgram(peopleProg_);
  if (brollyVao_) { glDeleteBuffers(1, &brollyVbo_); glDeleteVertexArrays(1, &brollyVao_); }
  if (peopleInst_) {
    glDeleteVertexArrays(5, peopleVao_); glDeleteBuffers(5, peopleVbo_); glDeleteBuffers(5, peopleIbo_); glDeleteBuffers(1, &peopleInst_);
    glDeleteVertexArrays(1, &tapeVao_); glDeleteBuffers(1, &tapeVbo_);
  }
  if (foliageProg_) glDeleteProgram(foliageProg_);
  if (foliageFirstProg_) glDeleteProgram(foliageFirstProg_);
  if (foliageDepthProg_) glDeleteProgram(foliageDepthProg_);
  glDeleteTextures(1, &shadowTex_);
  glDeleteFramebuffers(1, &shadowFbo_);
  glDeleteFramebuffers(1, &shadowFbo2_);
  glDeleteTextures(1, &envTex_);
  glDeleteTextures(1, &reflTex_);
  glDeleteRenderbuffers(1, &reflDepth_);
  glDeleteFramebuffers(1, &reflFbo_);
  for (MirrorView& m : mirrors_) glDeleteTextures(1, &m.tex);
  glDeleteFramebuffers(1, &mirrorFbo_);
  glDeleteRenderbuffers(1, &mirrorDepth_);
  glDeleteFramebuffers(1, &envFbo_);
  glDeleteProgram(prog_);
  glDeleteProgram(skyProg_);
  if (rainProg_) glDeleteProgram(rainProg_);
  if (snowProg_) glDeleteProgram(snowProg_);
  if (veilProg_) glDeleteProgram(veilProg_);
  glDeleteProgram(depthProg_);
  glDeleteProgram(solidProg_);
}

}  // namespace race
