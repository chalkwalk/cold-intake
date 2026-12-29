#include "Textures.h"
#include "Threads.h"
#include <algorithm>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO_WARNINGS
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <cstdlib>
#include <cstring>
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
// a picture the page has had the browser decode (web/race.html, three times as fast as here): its size, 0 if there is none; copied out and let go when `to` is given
EM_JS(int, es_decoded, (const char* path, unsigned char* to), {
  const name = UTF8ToString(path), d = Module.pictures && Module.pictures.get(name);
  if (!d) return 0;
  if (to) { HEAPU8.set(d.px, to >>> 0); Module.pictures.delete(name); }
  return d.size;
});
#endif

namespace race {

std::vector<uint8_t> pngOf(const std::vector<unsigned char>& px, int w, int h) {
  std::vector<uint8_t> out;
  if (w <= 0 || h <= 0 || px.size() < size_t(w) * h * 3) return out;
  stbi_write_png_to_func([](void* to, void* data, int n) {
    const auto* p = static_cast<const uint8_t*>(data);
    static_cast<std::vector<uint8_t>*>(to)->assign(p, p + n);
  }, &out, w, h, 3, px.data() + size_t(h - 1) * w * 3, -w * 3);
  return out;
}

const std::vector<std::string>& carDetailLayers() {
  static const std::vector<std::string> l = {"carbon", "plastic", "brushed", "leather", "fabric",
                                             "peel", "sidewall", "tread", "disc"};
  return l;
}

const std::vector<std::string>& worldDetailLayers() {
  static const std::vector<std::string> l = {"w_asphalt", "w_gravel", "w_grass", "w_concrete",
                                             "w_masonry", "w_cladding", "w_bark"};
  return l;
}

const std::vector<std::string>& worldAlbedoLayers() {
  static const std::vector<std::string> l = {"wa_asphalt", "wa_gravel", "wa_grass", "wa_forest",
                                             "wa_concrete", "wa_gravel_trap", "wa_bark_pine"};
  return l;
}

const std::vector<std::string>& worldNormalLayers() {
  static const std::vector<std::string> l = {"wn_asphalt", "wn_gravel", "wn_grass", "wn_forest",
                                             "wn_concrete", "wn_gravel_trap", "wn_bark_pine"};
  return l;
}

const std::vector<std::string>& foliageAtlasLayers() {
  static const std::vector<std::string> l = {"f_bough", "f_crown", "f_birch", "f_grass", "f_fern",
                                             "f_fir_a", "f_fir_b", "f_tree", "f_shrub", "f_weeds",
                                             "f_oak", "f_oakleaf", "f_broad", "f_pine_a", "f_pine_b", "f_pinebough"};
  return l;
}

const std::vector<std::string>& foliageLightLayers() {
  static const std::vector<std::string> l = {"s_fir_a", "s_fir_b", "s_tree", "s_oak", "s_broad", "s_pine_a", "s_pine_b"};
  return l;
}

bool loadTextureArray(const std::string& dir, const std::vector<std::string>& names, TextureArray& out,
                      std::string* error) {
  auto fail = [&](const std::string& why) { if (error) *error = why; return false; };
  out = TextureArray{};
  // (reading a picture is slow, a tenth of a second for some: four at a time)
  struct Read { std::string path, why; int w = 0, h = 0; unsigned char* px = nullptr; };
  std::vector<Read> got(names.size());
  const auto read = [&](size_t from) {
    for (size_t k = from; k < names.size(); k += 4) {
      Read& r = got[k];
      const std::string& n = names[k];
      int comp = 0;
#if defined(__EMSCRIPTEN__)
      r.path = dir + "/" + n + ".jpg";
      if (const int s = es_decoded(r.path.c_str(), nullptr)) {
        r.w = r.h = s;
        r.px = static_cast<unsigned char*>(std::malloc(size_t(s) * size_t(s) * 4));
        if (r.px) { es_decoded(r.path.c_str(), r.px); continue; }
      }
#endif
      r.path = dir + "/" + n + ".png";
      r.px = stbi_load(r.path.c_str(), &r.w, &r.h, &comp, 4);
      if (const std::string jpg = dir + "/" + n + ".jpg"; !r.px && (r.px = stbi_load(jpg.c_str(), &r.w, &r.h, &comp, 4))) {
        // (the browser version's, tools/web-textures: the fourth channel is a picture of its own)
        r.path = jpg;
        int aw = 0, ah = 0;
        if (unsigned char* a = stbi_load((dir + "/" + n + ".a.jpg").c_str(), &aw, &ah, &comp, 1)) {
          if (aw == r.w && ah == r.h) for (size_t i = 0; i < size_t(r.w) * size_t(r.h); ++i) r.px[4 * i + 3] = a[i];
          stbi_image_free(a);
        }
      }
      if (!r.px) { r.why = stbi_failure_reason(); continue; }
      // (a telephone: a quarter of the memory. The sheets of letters and signs, 2048 across, stay)
      static const bool small = std::getenv("ES_SMALL_TEXTURES") != nullptr;
      if (small && r.w == 1024 && r.h == 1024) {
        r.w = r.h = 512;
        for (size_t y = 0; y < 512; ++y)
          for (size_t x = 0; x < 512; ++x)
            for (size_t c = 0; c < 4; ++c) {
              const unsigned char* q = r.px + ((2 * y) * 1024 + 2 * x) * 4 + c;
              r.px[(y * 512 + x) * 4 + c] = static_cast<unsigned char>((q[0] + q[4] + q[4096] + q[4100] + 2) / 4);
            }
      }
    }
  };
  {
    std::vector<Worker> crew;
    for (size_t k = 0; k < std::min<size_t>(4, names.size()); ++k) crew.emplace_back(read, k);
    for (auto& w : crew) w.join();
  }
  std::string bad;
  for (Read& r : got) {
    if (bad.empty()) {
      if (!r.px) bad = "cannot read " + r.path + ": " + r.why;
      else if (r.w != r.h || (out.size && r.w != out.size)) bad = r.path + " is " + std::to_string(r.w) + "x" + std::to_string(r.h) + ", not square and the same size as the rest";
      else {
        out.size = r.w;
        if (out.rgba.empty()) out.rgba.reserve(size_t(r.w) * size_t(r.h) * 4 * names.size());
        out.rgba.insert(out.rgba.end(), r.px, r.px + size_t(r.w) * size_t(r.h) * 4);
        ++out.layers;
      }
    }
    stbi_image_free(r.px);
    r.px = nullptr;
  }
  if (!bad.empty()) return fail(bad);
  return out.layers > 0 || fail("no textures named");
}

bool unzip(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
  return stbi_zlib_decode_buffer(reinterpret_cast<char*>(out.data()), int(out.size()), reinterpret_cast<const char*>(data), int(size)) == int(out.size());
}

std::vector<uint8_t> loadPicture(const std::string& path, int& w, int& h) {
  int n = 0;
  uint8_t* px = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!px) return {};
  std::vector<uint8_t> out(px, px + size_t(w) * size_t(h) * 4);
  stbi_image_free(px);
  return out;
}

}  // namespace race
