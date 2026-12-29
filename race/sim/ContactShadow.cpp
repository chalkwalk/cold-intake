#include "ContactShadow.h"
#include <cmath>

namespace race {

namespace {
// the ground's height under a body-frame point (x, y): bilinear between the
// four wheels' contact heights, extrapolated beyond them
struct Ground {
  float xf, xr, yl, yr, z[4];
  explicit Ground(const ShadowInput& in) {
    xf = 0.5f * (in.hardpoint[0].x + in.hardpoint[1].x);
    xr = 0.5f * (in.hardpoint[2].x + in.hardpoint[3].x);
    yl = 0.5f * (in.hardpoint[0].y + in.hardpoint[2].y);
    yr = 0.5f * (in.hardpoint[1].y + in.hardpoint[3].y);
    for (int i = 0; i < 4; ++i) z[i] = in.contact[i].z;
  }
  float at(float x, float y) const {
    const float u = (x - xr) / (xf - xr), v = (y - yr) / (yl - yr);  // 1 at the front, 1 on the left
    const float front = z[1] + v * (z[0] - z[1]), rear = z[3] + v * (z[2] - z[3]);
    return rear + u * (front - rear);
  }
};
constexpr float kLift = 0.02f;  // above the ground, clear of its own small bumps
}  // namespace

ContactShadows contactShadows(const ShadowInput& in) {
  ContactShadows out;
  const Ground g(in);
  auto world = [&](V3 body) { return in.pos + in.rot.mul(body); };
  // body: the quad is the footprint; its corners' heights above the ground give the opacity
  {
    const float xs[4] = {in.footMax.x, in.footMax.x, in.footMin.x, in.footMin.x};
    const float ys[4] = {in.footMax.y, in.footMin.y, in.footMin.y, in.footMax.y};
    for (int k = 0; k < 4; ++k) {
      const V3 under = world(V3{xs[k], ys[k], in.footMin.z} + in.origin);
      const V3 b = in.rot.transpose().mul(under - in.pos);
      out.body.alpha[k] = shadowAlpha(under.z - g.at(b.x, b.y), kBodyShadowFull, kBodyShadowClear);
      V3 c = under;
      const V3 cb = in.rot.transpose().mul(c - in.pos);
      c.z = g.at(cb.x, cb.y) + kLift;
      out.body.corner[k] = c;
    }
    const float gx[4] = {1, 1, -1, -1}, gy[4] = {1, -1, -1, 1};
    for (int k = 0; k < 4; ++k) {
      V3 c = world(V3{xs[k] + gx[k] * kSkyReach, ys[k] + gy[k] * kSkyReach, in.footMin.z} + in.origin);
      const V3 cb = in.rot.transpose().mul(c - in.pos);
      c.z = g.at(cb.x, cb.y) + kLift;
      out.sky.corner[k] = c;
      out.sky.alpha[k] = out.body.alpha[k];
    }
    out.sky.inU = out.sky.inV = 0.f;
    const float L = in.footMax.x - in.footMin.x, W = in.footMax.y - in.footMin.y;
    out.body.inU = kBodyShadowClearRim / L;
    out.body.inV = kBodyShadowClearRim / W;
    out.body.edgeU = kBodyShadowFade / L;
    out.body.edgeV = kBodyShadowFade / W;
  }
  // wheels: a quad round each contact, along the wheel's heading
  const V3 up = in.rot.col(2);
  for (int i = 0; i < 4; ++i) {
    const float gap = dot(in.centre[i] - in.contact[i], up) - in.tyreRadius;
    const float a = shadowAlpha(gap, kWheelShadowFull, kWheelShadowClear);
    const float cs = std::cos(in.steer[i]), sn = std::sin(in.steer[i]);
    const V3 fwd = in.rot.mul(V3{cs, sn, 0}), left = in.rot.mul(V3{-sn, cs, 0});
    const float lu = kTyreLong * in.tyreRadius, lv = in.tyreHalf[i], hl = lu + kTyreReach, hw = lv + kTyreReach;
    const float fs[4] = {1, 1, -1, -1}, ls[4] = {1, -1, -1, 1};
    ShadowQuad& q = out.wheel[i];
    for (int k = 0; k < 4; ++k) {
      V3 c = in.contact[i] + fwd * (fs[k] * hl) + left * (ls[k] * hw);
      const V3 cb = in.rot.transpose().mul(c - in.pos);
      c.z = g.at(cb.x, cb.y) + kLift;
      q.corner[k] = c;
      q.alpha[k] = a;
    }
    q.inU = lu;
    q.inV = lv;
    q.edgeU = q.edgeV = 0.f;
  }
  return out;
}

}  // namespace race
