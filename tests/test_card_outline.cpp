#include "CardOutline.h"
#include "Textures.h"
#include <doctest/doctest.h>

using namespace race;

static bool holds(const std::vector<CardCorner>& p, float x, float y) {
  for (size_t i = 0; i < p.size(); ++i) {
    const auto &a = p[i], &b = p[(i + 1) % p.size()];
    if ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]) < -1e-5f) return false;
  }
  return true;
}

TEST_CASE("card outline: every plant's picture lies within its own, which leaves out much of the empty square") {
  TextureArray t;
  REQUIRE(loadTextureArray(std::string(ES_SOURCE_DIR) + "/race/assets/textures", foliageAtlasLayers(), t));
  for (int l = 0; l < t.layers; ++l) {
    const uint8_t* px = t.rgba.data() + size_t(l) * size_t(t.size) * size_t(t.size) * 4;
    const auto shape = cardOutline(px, t.size, cardFlips(l));
    CAPTURE(foliageAtlasLayers()[size_t(l)]);
    CHECK(shape.size() >= 3);
    CHECK(shape.size() <= 8);
    int out = 0;
    for (int y = 0; y < t.size; ++y)
      for (int x = 0; x < t.size; ++x)
        if (px[4 * (y * t.size + x) + 3] > 12) {
          const float u = (float(x) + 0.5f) / float(t.size), v = (float(y) + 0.5f) / float(t.size);
          out += !holds(shape, u, v) || (cardFlips(l) && !holds(shape, 1.f - u, v));
        }
    CHECK(out == 0);
    for (const auto& c : shape) { CHECK(c[0] >= 0.f); CHECK(c[0] <= 1.f); CHECK(c[1] >= 0.f); CHECK(c[1] <= 1.f); }
    if (foliageAtlasLayers()[size_t(l)] == "f_fir_b" || foliageAtlasLayers()[size_t(l)] == "f_pine_b") CHECK(cardArea(shape) < 0.75f);
  }
}

TEST_CASE("card outline: a full or an empty picture keeps its square") {
  std::vector<uint8_t> full(16 * 16 * 4, 255), none(16 * 16 * 4, 0);
  CHECK(cardArea(cardOutline(full.data(), 16)) == doctest::Approx(1.f));
  CHECK(cardArea(cardOutline(none.data(), 16)) == doctest::Approx(1.f));
}
