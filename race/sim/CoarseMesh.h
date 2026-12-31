#pragma once
// A car's part with its corners gathered where they lie closer together than a pixel would show: from some way off, tens of thousands of a
// car's triangles are smaller than a pixel, and each is lit as if it were one. No GL here.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace race {

struct CoarseMesh {
  std::vector<float> corners;    // laid out as those it was made from
  std::vector<unsigned> from;    // for each, the corner whose colours and light it has
  std::vector<unsigned> index;   // into `corners`
};

// `stride` floats a corner: place, normal, then what must agree for two corners to become one (colour, uv, material ...). Corners in one cube
// `cell` on a side move to one place, but for those that face other ways (by the axis they face most): so a thin tube stays a tube.
inline CoarseMesh coarseMesh(const std::vector<float>& corners, size_t stride, const std::vector<unsigned>& index, float cell) {
  struct Hash {
    size_t operator()(const std::array<int32_t, 8>& k) const {
      uint64_t h = 1469598103934665603ull;
      for (int32_t v : k) { h ^= uint32_t(v); h *= 1099511628211ull; h ^= h >> 29; }
      return size_t(h);
    }
  };
  CoarseMesh out;
  const size_t n = corners.size() / stride;
  std::vector<unsigned> to(n);
  std::unordered_map<std::array<int32_t, 8>, unsigned, Hash> places, kinds;
  places.reserve(n); kinds.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    const float* c = corners.data() + i * stride;
    int axis = 0;
    for (int k = 1; k < 3; ++k) if (std::fabs(c[3 + k]) > std::fabs(c[3 + axis]) + 1e-4f) axis = k;
    std::array<int32_t, 8> key{int32_t(std::floor(c[0] / cell)), int32_t(std::floor(c[1] / cell)), int32_t(std::floor(c[2] / cell)), 2 * axis + (c[3 + axis] < 0.f), 0, 0, 0, 0};
    const unsigned place = places.try_emplace(key, unsigned(i)).first->second;  // (the first corner there)
    // the rest of it to a tenth or so; the normal to some 30 degrees
    uint32_t rest = 2166136261u;
    for (size_t k = 6; k < stride; ++k) { const int32_t q = int32_t(std::lround(c[k] * 10.f)); rest = (rest ^ uint32_t(q)) * 16777619u; rest ^= rest >> 13; }
    key[4] = int32_t(place); key[5] = int32_t(rest);
    key[6] = int32_t(std::lround(c[3] * 2.f)) * 16 + int32_t(std::lround(c[4] * 2.f)); key[7] = int32_t(std::lround(c[5] * 2.f));
    const auto [it, fresh] = kinds.try_emplace(key, unsigned(out.from.size()));
    if (fresh) {
      out.from.push_back(unsigned(i));
      out.corners.insert(out.corners.end(), c, c + stride);
      std::memcpy(out.corners.data() + out.corners.size() - stride, corners.data() + size_t(place) * stride, 3 * sizeof(float));
    } else {
      float* o = out.corners.data() + size_t(it->second) * stride;
      for (int k = 3; k < 6; ++k) o[k] += c[k];  // (their mean, below)
    }
    to[i] = it->second;
  }
  for (size_t i = 0; i < out.from.size(); ++i) {
    float* o = out.corners.data() + i * stride + 3;
    const float l = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
    if (l > 1e-6f) for (int k = 0; k < 3; ++k) o[k] /= l;
  }
  auto same = [&](unsigned a, unsigned b) { return std::memcmp(out.corners.data() + size_t(a) * stride, out.corners.data() + size_t(b) * stride, 3 * sizeof(float)) == 0; };
  out.index.reserve(index.size());
  for (size_t i = 0; i + 2 < index.size(); i += 3) {
    const unsigned a = to[index[i]], b = to[index[i + 1]], c = to[index[i + 2]];
    if (same(a, b) || same(b, c) || same(a, c)) continue;  // (nothing left of it)
    out.index.insert(out.index.end(), {a, b, c});
  }
  return out;
}

}  // namespace race
