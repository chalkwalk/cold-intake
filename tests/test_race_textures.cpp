#include <sstream>
#include <fstream>
#include <doctest/doctest.h>
#include <cstdlib>
#include <filesystem>
#include "CarModel.h"
#include "Textures.h"
#include <map>
#include <cmath>
#include <random>
#include <string>

using namespace race;

// The cars' detail textures load as one array, and each one keeps the colour it
// is laid on (albedo detail averaging ~1) and has a real normal map in it (the
// normals tilt, but average upright).
TEST_CASE("car_detail_textures_load_and_are_sane") {
  TextureArray t;
  std::string err;
  REQUIRE_MESSAGE(loadTextureArray(std::string(ES_SOURCE_DIR) + "/race/assets/textures", carDetailLayers(), t, &err), err);
  CHECK(t.layers == int(carDetailLayers().size()));
  CHECK(t.size == 1024);
  const size_t px = size_t(t.size) * t.size;
  for (int l = 0; l < t.layers; ++l) {
    double alb = 0, nx = 0, ny = 0, tilt = 0;
    for (size_t i = 0; i < px; ++i) {
      const uint8_t* p = &t.rgba[(size_t(l) * px + i) * 4];
      alb += p[0] / 127.5;
      const double x = p[2] / 127.5 - 1.0, y = p[3] / 127.5 - 1.0;
      nx += x; ny += y; tilt += x * x + y * y;
    }
    alb /= px; nx /= px; ny /= px; tilt = std::sqrt(tilt / px);
    INFO(carDetailLayers()[l] << ": albedo " << alb << ", mean normal " << nx << " " << ny << ", rms tilt " << tilt);
    CHECK(alb > 0.6); CHECK(alb < 1.4);
    CHECK(std::fabs(nx) < 0.05); CHECK(std::fabs(ny) < 0.05);
    CHECK(tilt > 0.01);
  }
}

TEST_CASE("world_detail_textures_load_and_are_sane") {
  TextureArray t;
  std::string err;
  REQUIRE_MESSAGE(loadTextureArray(std::string(ES_SOURCE_DIR) + "/race/assets/textures", worldDetailLayers(), t, &err), err);
  CHECK(t.layers == int(worldDetailLayers().size()));
  CHECK(t.size == 1024);
  const size_t px = size_t(t.size) * t.size;
  for (int l = 0; l < t.layers; ++l) {
    double alb = 0, nx = 0, ny = 0, tilt = 0;
    for (size_t i = 0; i < px; ++i) {
      const uint8_t* p = &t.rgba[(size_t(l) * px + i) * 4];
      alb += p[0] / 127.5;
      const double x = p[2] / 127.5 - 1.0, y = p[3] / 127.5 - 1.0;
      nx += x; ny += y; tilt += x * x + y * y;
    }
    alb /= px; nx /= px; ny /= px; tilt = std::sqrt(tilt / px);
    INFO(worldDetailLayers()[l] << ": albedo " << alb << ", mean normal " << nx << " " << ny << ", rms tilt " << tilt);
    CHECK(alb > 0.6); CHECK(alb < 1.4);
    CHECK(std::fabs(nx) < 0.05); CHECK(std::fabs(ny) < 0.05);
    CHECK(tilt > 0.01);
  }
}

TEST_CASE("env_albedo_normal_and_foliage_textures_load") {
  const std::string dir = std::string(ES_SOURCE_DIR) + "/race/assets/textures";
  TextureArray wa, wn, ft;
  std::string err;
  REQUIRE_MESSAGE(loadTextureArray(dir, worldAlbedoLayers(), wa, &err), err);
  REQUIRE_MESSAGE(loadTextureArray(dir, worldNormalLayers(), wn, &err), err);
  REQUIRE_MESSAGE(loadTextureArray(dir, foliageAtlasLayers(), ft, &err), err);
  CHECK(wa.size == 1024);
  CHECK(wn.size == 1024);
  CHECK(ft.size == 1024);
  CHECK(wa.layers == int(worldAlbedoLayers().size()));
  CHECK(wn.layers == int(worldNormalLayers().size()));
  CHECK(ft.layers == int(foliageAtlasLayers().size()));
  const size_t px = size_t(wn.size) * wn.size;
  for (int l = 0; l < wn.layers; ++l) {
    double nx = 0, ny = 0, tilt = 0;
    for (size_t i = 0; i < px; ++i) {
      const uint8_t* p = &wn.rgba[(size_t(l) * px + i) * 4];
      const double x = p[2] / 127.5 - 1.0, y = p[3] / 127.5 - 1.0;
      nx += x; ny += y; tilt += x * x + y * y;
    }
    nx /= px; ny /= px; tilt = std::sqrt(tilt / px);
    INFO(worldNormalLayers()[l] << ": mean normal " << nx << " " << ny << ", rms tilt " << tilt);
    CHECK(std::fabs(nx) < 0.05);
    CHECK(std::fabs(ny) < 0.05);
    CHECK(tilt > 0.05);
  }
  for (int l = 0; l < ft.layers; ++l) {
    double cov = 0;
    for (size_t i = 0; i < px; ++i) cov += ft.rgba[(size_t(l) * px + i) * 4 + 3] / 255.0;
    cov /= px;
    INFO(foliageAtlasLayers()[l] << ": alpha coverage " << cov);
    CHECK(cov > 0.12);
    CHECK(cov < 0.85);
  }
}

TEST_CASE("whole_trees_are_lit_from_the_sides_their_pictures_say") {
  const std::string dir = std::string(ES_SOURCE_DIR) + "/race/assets/textures";
  TextureArray lit, seen;
  std::string err;
  REQUIRE_MESSAGE(loadTextureArray(dir, foliageLightLayers(), lit, &err), err);
  std::vector<std::string> same;  // the trees' own pictures
  for (const std::string& n : foliageLightLayers()) same.push_back("f" + n.substr(1));
  REQUIRE_MESSAGE(loadTextureArray(dir, same, seen, &err), err);
  REQUIRE(seen.size == 2 * lit.size);
  const int n = lit.size;
  for (int l = 0; l < lit.layers; ++l) {
    // each light's mean over the leaves of the left and right half, and those with nothing just above and just below them
    // (not the upper and lower half: a fir's low boughs reach out from under the rest)
    const auto leaf = [&](int x, int y) { return y >= 0 && y < n && seen.rgba[((size_t(l) * seen.size + 2 * y) * seen.size + 2 * x) * 4 + 3] >= 128; };
    double sum[4][4] = {}, count[4] = {};
    for (int y = 0; y < n; ++y)
      for (int x = 0; x < n; ++x) {
        if (!leaf(x, y)) continue;
        const uint8_t* p = &lit.rgba[((size_t(l) * n + y) * n + x) * 4];
        const bool over = leaf(x, y - 6), under = leaf(x, y + 6);
        for (int half : {x < n / 2 ? 0 : 1, over == under ? -1 : under ? 2 : 3}) {
          if (half < 0) continue;
          ++count[half];
          for (int k = 0; k < 4; ++k) sum[half][k] += double(p[k]) * p[k];
        }
      }
    INFO(same[l]);
    CHECK(sum[0][0] / count[0] > 1.15 * sum[1][0] / count[1]);  // from the left: the left half
    CHECK(sum[1][1] / count[1] > 1.15 * sum[0][1] / count[0]);  // from the right: the right half
    CHECK(sum[2][2] / count[2] > 1.15 * sum[3][2] / count[3]);  // from above: a clump's top, not its underside
  }
}

TEST_CASE("missing_texture_is_reported") {
  TextureArray t;
  std::string err;
  CHECK_FALSE(loadTextureArray(std::string(ES_SOURCE_DIR) + "/race/assets/textures", {"no_such_texture"}, t, &err));
  CHECK(err.find("no_such_texture") != std::string::npos);
}

TEST_CASE("the_ground_scans_normals_lean_the_way_their_heights_do") {
  // a normal leans away from the uphill side; the map's y once pointed the other way, so
  // every bump was lit as a hollow along one axis
  TextureArray alb, nrm;
  std::string err;
  const std::string dir = std::string(ES_SOURCE_DIR) + "/race/assets/textures";
  REQUIRE(loadTextureArray(dir, worldAlbedoLayers(), alb, &err));
  REQUIRE(loadTextureArray(dir, worldNormalLayers(), nrm, &err));
  const int N = alb.size;
  REQUIRE(nrm.size == N);
  for (int L = 0; L < alb.layers; ++L) {
    auto h = [&](int x, int y) { return float(alb.rgba[(size_t(L) * N * N + size_t((y + N) % N) * N + size_t((x + N) % N)) * 4 + 3]); };
    double cx = 0, cy = 0, hx = 0, hy = 0, nx = 0, ny = 0;
    for (int y = 0; y < N; y += 3)
      for (int x = 0; x < N; x += 3) {
        const uint8_t* q = &nrm.rgba[(size_t(L) * N * N + size_t(y) * N + size_t(x)) * 4];
        const double dx = h(x - 1, y) - h(x + 1, y), dy = h(x, y - 1) - h(x, y + 1), a = q[2] - 127.5, b = q[3] - 127.5;
        cx += dx * a; cy += dy * b; hx += dx * dx; hy += dy * dy; nx += a * a; ny += b * b;
      }
    CAPTURE(L);
    CHECK(cx / std::sqrt(hx * nx) > 0.4);
    CHECK(cy / std::sqrt(hy * ny) > 0.4);
  }
}

TEST_CASE("the_browsers_textures_come_out_as_the_games_do") {
  // tools/web-textures: a pair of JPEGs for each PNG
  const std::string out = (std::filesystem::temp_directory_path() / ("es-web-textures-test-" + std::to_string(std::random_device{}()))).string(), src = std::string(ES_SOURCE_DIR) + "/race/assets/textures";
  std::filesystem::remove_all(out + "-in");
  std::filesystem::create_directories(out + "-in");
  for (const char* n : {"wa_grass", "wn_grass"}) std::filesystem::copy_file(src + "/" + n + ".png", out + "-in/" + n + ".png");
  REQUIRE(std::system(("python3 " ES_SOURCE_DIR "/tools/web-textures " + out + "-in " + out + "-pack " + out + " > /dev/null").c_str()) == 0);
  CHECK(std::filesystem::exists(out + "/wa_grass.a.jpg"));
  CHECK(std::filesystem::exists(out + "/list.json"));
  CHECK(std::filesystem::is_empty(out + "-pack"));  // (fetched by the page, not packed with the game)
  TextureArray a, b;
  std::string err;
  REQUIRE_MESSAGE(loadTextureArray(src, {"wa_grass", "wn_grass"}, a, &err), err);
  REQUIRE_MESSAGE(loadTextureArray(out, {"wa_grass", "wn_grass"}, b, &err), err);
  REQUIRE(a.rgba.size() == b.rgba.size());
  for (int c = 0; c < 4; ++c) {
    double sum = 0;
    for (size_t i = size_t(c); i < a.rgba.size(); i += 4) sum += double(a.rgba[i] - b.rgba[i]) * (a.rgba[i] - b.rgba[i]);
    CHECK(std::sqrt(sum / double(a.rgba.size() / 4)) < 9.0);  // of 255; grass is the worst of them
  }
  // a telephone's: half the size each way, the means of four
  REQUIRE_MESSAGE(loadTextureArray(out + "/small", {"wa_grass", "wn_grass"}, b, &err), err);
  REQUIRE(2 * b.size == a.size);
  const size_t N = size_t(a.size), H = N / 2;
  double sum = 0;
  for (size_t L = 0; L < 2; ++L)
    for (size_t y = 0; y < H; ++y)
      for (size_t x = 0; x < H; ++x)
        for (size_t c = 0; c < 4; ++c) {
          auto q = [&](size_t i, size_t j) { return int(a.rgba[(L * N * N + (2 * y + j) * N + 2 * x + i) * 4 + c]); };
          const double d = 0.25 * (q(0, 0) + q(1, 0) + q(0, 1) + q(1, 1)) - b.rgba[(L * H * H + y * H + x) * 4 + c];
          sum += d * d;
        }
  CHECK(std::sqrt(sum / double(b.rgba.size())) < 9.0);
  std::filesystem::remove_all(out + "-pack");
  std::filesystem::remove_all(out);
  std::filesystem::remove_all(out + "-in");
}

TEST_CASE("the_browsers_models_unzip_to_the_games_own") {
  const std::string out = (std::filesystem::temp_directory_path() / ("es-web-models-test-" + std::to_string(std::random_device{}()))).string(), src = std::string(ES_SOURCE_DIR) + "/libs/cars/models";
  std::filesystem::create_directories(out + "-in");
  std::filesystem::copy_file(src + "/car_formula.glb", out + "-in/car_formula.glb");
  REQUIRE(std::system(("python3 " ES_SOURCE_DIR "/tools/web-models " + out + "-in " + out + " > /dev/null").c_str()) == 0);
  CHECK(std::filesystem::file_size(out + "/car_formula.glb") < std::filesystem::file_size(src + "/car_formula.glb") / 2);
  std::map<std::string, CarPart> a, b;
  std::string err;
  REQUIRE_MESSAGE(loadCarModel(src + "/car_formula.glb", a, &err), err);
  REQUIRE_MESSAGE(loadCarModel(out + "/car_formula.glb", b, &err), err);
  REQUIRE(a.size() == b.size());
  for (const auto& [name, part] : a) {
    REQUIRE(b.count(name) == 1);
    CHECK(part.verts == b.at(name).verts);
  }
  // one cut short is refused, not half read
  std::filesystem::resize_file(out + "/car_formula.glb", 5000);
  CHECK_FALSE(loadCarModel(out + "/car_formula.glb", b, &err));
  std::filesystem::remove_all(out);
  std::filesystem::remove_all(out + "-in");
}

TEST_CASE("the_browser_packs_no_sound_that_only_a_race_or_a_stage_wants") {
  namespace fs = std::filesystem;
  const std::string out = (fs::temp_directory_path() / ("es-web-late-test-" + std::to_string(std::random_device{}()))).string(), src = ES_SOURCE_DIR, sound = ES_SOUND_DIR;
  // a pack as the build has it, with an older build's voice still in it
  fs::create_directories(out + "/pack/assets");
  fs::create_directories(out + "/pack/presets/direct");
  fs::copy_file(src + "/race/assets/codriver.voice", out + "/pack/assets/codriver.voice");
  fs::copy_file(sound + "/presets/direct/i6.esd", out + "/pack/presets/direct/i6.esd");
  fs::copy_file(src + "/race/assets/stars.txt", out + "/pack/assets/stars.txt");
  REQUIRE(std::system(("python3 " + src + "/tools/web-late " + sound + "/presets " + out + "/pack " + out + "/late").c_str()) == 0);
  CHECK_FALSE(fs::exists(out + "/pack/assets/codriver.voice"));
  CHECK_FALSE(fs::exists(out + "/pack/presets/direct/i6.esd"));
  CHECK(fs::exists(out + "/pack/assets/stars.txt"));
  CHECK(fs::file_size(out + "/late/codriver.voice") == fs::file_size(src + "/race/assets/codriver.voice"));
  CHECK(fs::file_size(out + "/late/i6.esd") == fs::file_size(sound + "/presets/direct/i6.esd"));
  std::ifstream f(out + "/late/list.json");
  std::stringstream s;
  s << f.rdbuf();
  CHECK(s.str().find("\"codriver.voice\": \"/assets/codriver.voice\"") != std::string::npos);
  CHECK(s.str().find("\"i6.esd\": \"/presets/direct/i6.esd\"") != std::string::npos);
  fs::remove_all(out);
}
