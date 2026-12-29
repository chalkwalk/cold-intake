#include "SkidPlate.h"
#include "PartMesh.h"

namespace race {

CarPart makeSkidPlate(const std::map<std::string, CarPart>& car, const std::string& body, float axle) {
  CarPart p;
  if (body == "formula" || body == "trail" || !car.count("body")) return p;  // (the 4x4's is modelled)
  const Skin skin(car, axle - 0.6f);
  const float nose = car.at("body").maxX;
  // the underside's lowest across the plate, from just behind the bumper's lip to behind the front axle
  constexpr float kHalf = 0.40f, kThick = 0.006f, kGap = 0.010f;
  std::vector<V3> low;
  for (float x = nose - 0.10f; x > axle - 0.45f; x -= 0.08f) {
    float z = 1e9f;
    for (float y = 0.f; y <= kHalf + 1e-3f; y += 0.1f) z = std::min({z, skin.low(x, y), skin.low(x, -y)});
    if (z < 0.6f) low.push_back({x, 0.f, z - kGap});
  }
  if (low.size() < 3) return p;
  // pulled tight under it, as a sheet is: the lower hull of that line
  std::vector<V3> run;
  for (const V3& q : low) {
    while (run.size() > 1) {
      const V3 a = run[run.size() - 2], b = run.back();
      if ((b.z - a.z) * (a.x - q.x) < (q.z - a.z) * (a.x - b.x)) break;
      run.pop_back();
    }
    run.push_back(q);
  }
  const Look sheet{{0.50f, 0.51f, 0.52f}, 0.9f, 0.42f, kMatAlloy};
  for (size_t i = 0; i + 1 < run.size(); ++i) {
    const V3 a = run[i], b = run[i + 1], down = norm(V3{a.z - b.z, 0.f, b.x - a.x});  // (a is ahead: b.x - a.x < 0)
    for (float s : {1.f, -1.f}) {
      const V3 n = down * s, off = s > 0.f ? V3{0, 0, -kThick} : V3{0, 0, 0};
      const V3 q[4] = {a + off + V3{0, kHalf, 0}, a + off - V3{0, kHalf, 0}, b + off - V3{0, kHalf, 0}, b + off + V3{0, kHalf, 0}};
      tri(p, {q[0], q[1], q[2]}, {n, n, n}, sheet);
      tri(p, {q[0], q[2], q[3]}, {n, n, n}, sheet);
      // its side edge
      const V3 y{0, s, 0}, e{0, s * kHalf, 0}, t{0, 0, -kThick};
      tri(p, {a + e, b + e, b + e + t}, {y, y, y}, sheet);
      tri(p, {a + e, b + e + t, a + e + t}, {y, y, y}, sheet);
    }
  }
  const V3 f = run.front();
  box(p, {f.x - 0.004f, -kHalf, f.z - kThick}, {f.x + 0.002f, kHalf, f.z + 0.03f}, sheet);  // (its front edge, turned up)
  return p;
}

}  // namespace race
