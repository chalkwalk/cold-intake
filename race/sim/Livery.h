#pragma once
// Racing liveries: bands of colour (worked out in the shader from the place on the car, so they meet across
// panels) and a small picture of what is stuck on (numbers and invented sponsors). No GL here.
#include "CarStyle.h"
#include "vehicle/Math.h"
#include "Mirror.h"
#include <cstdint>
#include <string>
#include <vector>

namespace race {

// where the panels are, from the model's parts (model frame)
struct LiveryPanels {
  Box3 door, bonnet, glass, boot;  // the left front door; the bonnet; the windows; the boot lid. any() false: none
  Box3 lamp;                       // the left tail lamp
  bool roofGlass = false;          // a sunroof: nothing on the roof
  float stripZ = 0.f, stripRise = 1.f, stripWide = 0.f;  // the strip across the windscreen: its middle's height, how steeply it stands (sine), its half width; 0: none
};

struct Livery {
  int number = 0;  // 0: none, plain paint
  // coloured where 0 < n . (x, |y|, z) + d < w
  struct Band { V3 n{0, 0, 1}; float d = -1e3f, w = 0.f; V3 colour; };
  Band bands[3];
  bool belowGlass = false;  // no bands on the roof and its pillars
  V3 second, third;     // the band colours
  V3 plate, ink;        // the number's
  V3 word{0.80f, 0.80f, 0.78f};  // names put straight on the paint: white, on a pale one black
  bool round = false;   // its plate a disc
  bool bare = false;    // the number alone: no bands, no names
  int sponsors[4] = {0, 1, 2, 3};
  int adverts = 1;      // 0 a few, 1 some, 2 nearly covered in them
};

constexpr int kSponsors = 16;

// one car's, settled by its number and its paint (linear RGB)
// (adverts: as Livery's; below 0, by the number: a field has all sorts)
Livery makeLivery(const CarStyle&, int number, V3 base, bool bare = false, int adverts = -1);
// n numbers from 2 to 99, all different, none `taken`
std::vector<int> raceNumbers(int n, uint32_t seed, int taken);

// The glyph sheet (race/assets/make_livery.py): one 8-bit channel
struct GlyphSheet { int size = 0; std::vector<uint8_t> ink; };
bool loadGlyphSheet(const std::string& textureDir, GlyphSheet& out);

// The picture's four strips, a quarter of its height each, from its first row: the left side (seen from the left), the
// right side, from above (forward is to the right, the car's left up), the ends (left half the front's, right half the rear's).
// They span kLiveryLong metres of the car's length, kLiveryTall upwards from kLiveryFoot, and kLiveryWide across.
constexpr float kLiveryLong = 5.4f, kLiveryTall = 1.35f, kLiveryFoot = 0.12f, kLiveryWide = 2.1f;
struct LiveryPicture { int size = 0; std::vector<uint8_t> rgba; };  // sRGB of the colour times alpha; alpha 0: the paint shows
LiveryPicture paintLivery(const Livery&, const CarStyle&, const LiveryPanels&, const GlyphSheet&, int size);

}  // namespace race
