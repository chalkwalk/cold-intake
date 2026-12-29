#include "CarModel.h"
#include "Textures.h"
#include "vehicle/Damage.h"
#include <array>
#include <map>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace race {

namespace {

struct Glb {
  nlohmann::json j;
  std::vector<uint8_t> bin;
};

bool fail(std::string* e, const std::string& m) { if (e) *e = m; return false; }

// an accessor's elements as floats (VEC2/3/4 float, or scalar indices)
std::vector<float> readFloats(const Glb& g, int acc, int& comps) {
  const auto& a = g.j["accessors"][acc];
  const auto& bv = g.j["bufferViews"][a["bufferView"].get<int>()];
  const std::string type = a["type"];
  comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : 4;
  const size_t count = a["count"];
  const size_t off = bv.value("byteOffset", 0) + a.value("byteOffset", 0);
  const int ct = a["componentType"];
  const size_t csz = ct == 5126 || ct == 5125 ? 4 : ct == 5123 ? 2 : 1;
  const size_t stride = bv.value("byteStride", int(csz * comps));
  std::vector<float> out(count * comps);
  for (size_t i = 0; i < count; ++i)
    for (int c = 0; c < comps; ++c) {
      const uint8_t* p = g.bin.data() + off + i * stride + c * csz;
      float v = 0;
      if (ct == 5126) std::memcpy(&v, p, 4);
      else if (ct == 5125) { uint32_t u; std::memcpy(&u, p, 4); v = float(u); }
      else if (ct == 5123) { uint16_t u; std::memcpy(&u, p, 2); v = float(u); }
      else v = float(*p);
      out[i * comps + c] = v;
    }
  return out;
}

}  // namespace

CarMaterial carMaterialFor(const std::string& n, bool emissive) {
  if (n == "gauge_mark") return kMatGaugeMark;
  if (n == "headlight") return kMatHeadlamp;
  if (n == "taillight") return kMatTaillamp;
  if (n == "reverse_light") return kMatReverseLamp;
  if (n == "flood_lamp") return kMatFloodLamp;
  if (emissive && n != "gauge") return kMatLamp;
  if (n == "paint") return kMatPaint;
  if (n == "rubber") return kMatRubber;
  if (n == "caliper" || n == "lacquer") return kMatLacquer;
  if (n == "carbon") return kMatCarbon;
  if (n == "alloy") return kMatAlloy;
  if (n == "trim" || n == "underbody" || n == "interior") return kMatPlastic;
  if (n == "cladding" || n == "garage_door" || n == "doors" || n == "roof_white") return kMatCladding;
  if (n == "bark" || n == "birch_bark") return kMatBark;
  if (n == "block_stone" || n == "block_render") return kMatStone;
  if (n == "block_brick") return kMatBrick;
  if (n == "window") return kMatArchGlass;
  if (n == "seat" || n == "wheel_leather") return kMatLeather;
  if (n == "headliner" || n == "gazebo_canvas" || n == "canvas") return kMatFabric;
  if (n == "steel") return kMatBrushed;
  if (n == "disc") return kMatDisc;
  if (n == "grille") return kMatGrille;
  if (n == "glass") return kMatGlass;
  if (n == "fence_mesh") return kMatFence;
  if (n == "concrete" || n == "stucco") return kMatConcrete;
  if (n == "billboard") return kMatAdvert;
  if (n.rfind("foliage", 0) == 0) return kMatFoliage;
  return kMatPlain;
}

bool loadCarModel(const std::string& path, std::map<std::string, CarPart>& parts, std::string* error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return fail(error, "cannot open " + path);
  std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (b.size() > 8 && std::memcmp(b.data(), "glbz", 4) == 0) {  // (the browser version's, zipped: tools/web-models)
    const size_t size = size_t(b[4]) | size_t(b[5]) << 8 | size_t(b[6]) << 16 | size_t(b[7]) << 24;
    if (size > (size_t(1) << 28)) return fail(error, path + " says it is over 256 MB");
    std::vector<uint8_t> whole(size);
    if (!unzip(b.data() + 8, b.size() - 8, whole)) return fail(error, path + " does not unzip");
    b = std::move(whole);
  }
  auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, b.data() + o, 4); return v; };
  if (b.size() < 20 || u32(0) != 0x46546C67u) return fail(error, path + " is not a .glb");
  Glb g;
  size_t o = 12;
  while (o + 8 <= b.size()) {
    const uint32_t len = u32(o), type = u32(o + 4);
    if (o + 8 + len > b.size()) return fail(error, "truncated chunk in " + path);
    if (type == 0x4E4F534Au) g.j = nlohmann::json::parse(b.begin() + long(o + 8), b.begin() + long(o + 8 + len));
    else if (type == 0x004E4942u) g.bin.assign(b.begin() + long(o + 8), b.begin() + long(o + 8 + len));
    o += 8 + len;
  }
  if (g.j.is_null()) return fail(error, "no JSON chunk in " + path);

  for (const auto& node : g.j["nodes"]) {
    if (!node.contains("mesh") || !node.contains("name")) continue;
    // node translation (pivots) and scale: sculta gives a part that is another one stretched that one's mesh and a scale of its own
    if (node.contains("rotation") || node.contains("matrix")) return fail(error, node["name"].get<std::string>() + " is turned by its node, which is not read: " + path);
    float t[3] = {0, 0, 0}, k3[3] = {1, 1, 1};
    if (node.contains("scale")) for (int k = 0; k < 3; ++k) k3[k] = node["scale"][k];
    if (k3[0] <= 0.f || k3[1] <= 0.f || k3[2] <= 0.f) return fail(error, node["name"].get<std::string>() + " is mirrored by its node, which is not read: " + path);
    if (node.contains("translation")) for (int k = 0; k < 3; ++k) t[k] = node["translation"][k];
    CarPart& part = parts[node["name"].get<std::string>()];
    for (const auto& prim : g.j["meshes"][node["mesh"].get<int>()]["primitives"]) {
      int cp = 0, cn = 0, ci = 0;
      const auto pos = readFloats(g, prim["attributes"]["POSITION"], cp);
      const auto nrm = readFloats(g, prim["attributes"]["NORMAL"], cn);
      std::vector<float> idx;
      if (prim.contains("indices")) idx = readFloats(g, prim["indices"], ci);
      else for (size_t i = 0; i < pos.size() / 3; ++i) idx.push_back(float(i));
      float col[3] = {0.8f, 0.8f, 0.8f}, metal = 0, rough = 0.5f, kind = 0;
      if (prim.contains("material")) {
        const auto& m = g.j["materials"][prim["material"].get<int>()];
        // faces a model marks "hidden" are not drawn: the inside of the glass,
        // so the cockpit sees out through the outer face (back faces are culled)
        if (m.value("name", std::string()) == "hidden") continue;
        if (m.contains("pbrMetallicRoughness")) {
          const auto& pbr = m["pbrMetallicRoughness"];
          if (pbr.contains("baseColorFactor")) for (int k = 0; k < 3; ++k) col[k] = pbr["baseColorFactor"][k];
          metal = pbr.value("metallicFactor", 1.f);
          rough = pbr.value("roughnessFactor", 1.f);
        }
        bool emissive = false;
        if (m.contains("emissiveFactor")) {
          const auto& e = m["emissiveFactor"];
          emissive = float(e[0]) + float(e[1]) + float(e[2]) > 0.f;
        }
        kind = float(carMaterialFor(m.value("name", std::string()), emissive));
        // no rubber, plastic, hide or cloth is as black as the models' figures (sRGB: 0.036 is 0.3 % of the light). A tyre's rubber
        // gives back 2.8 % (USGS spectral library, a shredded road tyre), black plastics 1.4 to 4 % (Unity, "Dark Dielectric Materials", 2018)
        const int is = int(kind);
        if (is == kMatRubber || is == kMatPlastic || is == kMatLeather || is == kMatFabric)
          for (float& c : col) c = std::hypot(c, is == kMatRubber ? 0.028f : 0.024f);
      }
      for (float fi : idx) {
        const size_t i = size_t(fi);
        // glTF (x, y, z) with y up -> race (x, -z, y)
        const float px = k3[0] * pos[i * 3] + t[0], py = -(k3[2] * pos[i * 3 + 2] + t[2]), pz = k3[1] * pos[i * 3 + 1] + t[1];
        const float gx = nrm[i * 3] / k3[0], gy = nrm[i * 3 + 1] / k3[1], gz = nrm[i * 3 + 2] / k3[2], gl = std::max(std::sqrt(gx * gx + gy * gy + gz * gz), 1e-9f);
        const float nx = gx / gl, ny = -gz / gl, nz = gy / gl;
        const float v[12] = {px, py, pz, nx, ny, nz, col[0], col[1], col[2], metal, rough, kind};
        part.verts.insert(part.verts.end(), v, v + 12);
        part.minX = std::fmin(part.minX, px); part.maxX = std::fmax(part.maxX, px);
        part.minY = std::fmin(part.minY, py); part.maxY = std::fmax(part.maxY, py);
        part.minZ = std::fmin(part.minZ, pz); part.maxZ = std::fmax(part.maxZ, pz);
      }
    }
  }
  if (parts.empty()) return fail(error, "no named meshes in " + path);
  return true;
}

void dialPlaces(const CarPart& g, V3 at[2], float radius[2]) {
  std::vector<float> y;
  for (size_t i = 0; i + 12 <= g.verts.size(); i += 12) y.push_back(g.verts[i + 1]);
  if (y.empty()) return;
  std::sort(y.begin(), y.end());
  float gap = 0.f, split = 0.5f * (g.minY + g.maxY);  // (between them is the widest stretch with nothing in it)
  for (size_t i = 1; i < y.size(); ++i)
    if (y[i] - y[i - 1] > gap) { gap = y[i] - y[i - 1]; split = 0.5f * (y[i] + y[i - 1]); }
  for (int k = 0; k < 2; ++k) {
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i + 12 <= g.verts.size(); i += 12)
      if ((g.verts[i + 1] > split) == (k == 0))
        for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], g.verts[i + a]); hi[a] = std::max(hi[a], g.verts[i + a]); }
    radius[k] = 0.5f * (hi[2] - lo[2]);
    at[k] = {lo[0] - 0.0035f, 0.5f * (lo[1] + hi[1]), 0.5f * (lo[2] + hi[2])};
  }
}

void labelPanes(CarPart& glass) {
  std::vector<float>& v = glass.verts;
  const size_t tris = v.size() / 36;
  // the sheets: triangles that share a corner
  std::map<std::array<long, 3>, size_t> at;
  std::vector<size_t> up;
  auto root = [&](size_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
  std::vector<size_t> of(tris);
  for (size_t t = 0; t < tris; ++t)
    for (size_t k = 0; k < 3; ++k) {
      const float* p = &v[36 * t + 12 * k];
      const auto [it, fresh] = at.try_emplace({std::lround(p[0] * 5000.f), std::lround(p[1] * 5000.f), std::lround(p[2] * 5000.f)}, up.size());
      if (fresh) up.push_back(up.size());
      if (k == 0) of[t] = it->second; else up[root(it->second)] = root(of[t]);
    }
  struct Sheet { float front = -1e9f, left = -1e9f, right = 1e9f; };
  std::map<size_t, Sheet> sheets;
  for (size_t t = 0; t < tris; ++t) {
    Sheet& s = sheets[root(of[t])];
    for (size_t k = 0; k < 3; ++k) {
      const float* p = &v[36 * t + 12 * k];
      s.front = std::max(s.front, p[0]); s.left = std::max(s.left, p[1]); s.right = std::min(s.right, p[1]);
    }
  }
  // across the car: the foremost is the windscreen; down each side: the foremost is the front window
  auto kind = [](const Sheet& s) { return s.left * s.right < 0.f ? 0 : s.right > 0.f ? 1 : 2; };
  float foremost[3] = {-1e9f, -1e9f, -1e9f};
  for (const auto& [r, s] : sheets) foremost[kind(s)] = std::max(foremost[kind(s)], s.front);
  for (size_t t = 0; t < tris; ++t) {
    const Sheet& s = sheets[root(of[t])];
    const int k = kind(s);
    const bool first = s.front >= foremost[k];
    const Pane p = k == 0 ? (first ? Pane::Screen : Pane::Rear) : k == 1 ? (first ? Pane::FrontLeft : Pane::BackLeft) : (first ? Pane::FrontRight : Pane::BackRight);
    for (size_t c = 0; c < 3; ++c) v[36 * t + 12 * c + 9] = 1.f + float(int(p));
  }
}

void splitLongEdges(std::vector<float>& verts, float edge, size_t each) {
  constexpr size_t kMost = 16;
  using Corner = std::array<float, kMost>;
  if (each < 3 || each > kMost) return;
  std::vector<float> out;
  out.reserve(verts.size());
  std::vector<std::array<Corner, 3>> todo;
  auto far2 = [](const Corner& a, const Corner& b) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; };
  for (size_t v = 0; v + 3 * each <= verts.size(); v += 3 * each) {
    std::array<Corner, 3> whole{};
    for (size_t c = 0; c < 3; ++c) std::copy_n(&verts[v + c * each], each, whole[c].begin());
    todo.push_back(whole);
    while (!todo.empty()) {
      const std::array<Corner, 3> t = todo.back();
      todo.pop_back();
      // its longest edge halved: slivers stay as few as they can be
      const float l[3] = {far2(t[0], t[1]), far2(t[1], t[2]), far2(t[2], t[0])};
      size_t k = l[1] > l[0] ? 1 : 0;
      if (l[2] > l[k]) k = 2;
      if (l[k] <= edge * edge) {
        for (const Corner& c : t) out.insert(out.end(), c.begin(), c.begin() + long(each));
        continue;
      }
      const size_t next = (k + 1) % 3;
      Corner m{};
      for (size_t i = 0; i < each; ++i) m[i] = 0.5f * (t[k][i] + t[next][i]);  // (the same to the last bit from either side of the edge)
      std::array<Corner, 3> a = t, b = t;
      a[next] = m;
      b[k] = m;
      todo.push_back(b);
      todo.push_back(a);
    }
  }
  verts.swap(out);
}

}  // namespace race
