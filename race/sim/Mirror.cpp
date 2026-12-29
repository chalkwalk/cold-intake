#include "Mirror.h"
#include <algorithm>
#include <cmath>

namespace race {

MirrorHead mirrorHead(const std::string& body) {
  if (body == "fastback") return {0.095f, true};
  if (body == "saloon") return {0.092f, true};
  if (body == "supercar") return {0.085f, true};
  if (body == "muscle") return {0.067f, true};
  if (body == "roadster") return {0.064f, true};
  if (body == "truck") return {0.090f, false};
  if (body == "trail") return {0.076f, false};
  if (body == "formula") return {0.080f, false, 0.671f, 0.091f};
  return {0.078f, false};
}

std::vector<MirrorGlass> mirrorsFor(const CarStyle& st, const Box3& in, const Box3& door) {
  std::vector<MirrorGlass> out;
  auto turn = [&](MirrorGlass& g) {
    // set as a driver sets it: the glass's normal halves the angle between the eye and the view
    g.n = norm(norm(st.eye - g.centre) + g.view);
    g.u = norm(cross(V3{0, 0, 1}, g.n));
    g.v = cross(g.n, g.u);
  };
  auto add = [&](MirrorGlass g, float face) {
    turn(g);
    // turned, its rim still clears the housing
    g.centre.x = face - 0.003f - g.hw * std::fabs(g.u.x) - g.hh * std::fabs(g.v.x);
    out.push_back(g);
  };
  if (in.any()) {
    MirrorGlass g{};
    g.centre = {in.lo.x, 0.5f * (in.lo.y + in.hi.y), 0.5f * (in.lo.z + in.hi.z)};
    g.hw = 0.47f * (in.hi.y - in.lo.y); g.hh = 0.44f * (in.hi.z - in.lo.z);
    g.power = 6.f; g.radius = 0.f; g.door = false; g.back = in.lo.x + 0.012f;
    g.view = norm(V3{-1.f, 0.f, -0.012f});
    add(g, in.lo.x);
  }
  if (door.any()) {
    const MirrorHead h = mirrorHead(st.body);
    for (float side : {1.f, -1.f}) {
      MirrorGlass g{};
      g.centre = {door.lo.x, side * (door.hi.y - std::max(h.half, h.reach)), 0.5f * (door.lo.z + door.hi.z)};
      g.hw = 0.90f * h.half; g.hh = 0.45f * (door.hi.z - door.lo.z);
      g.power = h.round ? 2.2f : 5.f; g.door = true;
      // convex, as road cars' are: the radius is a prior (no figure found)
      g.radius = 1.4f;
      g.back = door.lo.x + 0.35f * (door.hi.x - door.lo.x);
      // a sliver of the car's own side in the inner edge (a prior)
      g.view = norm(V3{-1.f, side * 0.13f, -0.02f});
      add(g, door.lo.x);
      if (st.body == "formula") {
        // set by the car's own bodywork (the owner, 2026-12-22): the rear tyre's top a quarter of the way up the
        // glass, and the inner edge just catching the engine cover (its widest, as seen from here, about x -1.2)
        // (measured on the glass inside its black rim: Render.cpp kMirrorFs)
        MirrorGlass& m = out.back();
        const float r = 0.33f, seen = 0.93f, inner = side * seen * m.hw;  // (u points to the car's right)
        const V3 cover{-1.2f, side * 0.030f, 0.66f}, axle{-0.5f * st.wheelbase, side * 0.71f, r};
        auto yaw = [](V3 d) { return std::atan2(d.y, -d.x); };
        auto pitch = [](V3 d) { return std::atan2(d.z, std::hypot(d.x, d.y)); };
        const V3 to = axle - m.centre;
        const float far = len(to), top = pitch(to) + std::asin(r / far);  // the sight line grazing the tyre
        float y = yaw(m.view), p = pitch(m.view);
        for (int k = 0; k < 30; ++k) {
          y += yaw(cover - m.centre) - yaw(mirrorRay(m, st.eye, inner, 0.f));
          // where along the glass the tyre is seen
          float a = 0.f, best = 1e9f;
          for (int i = -20; i <= 20; ++i) {
            const float e = std::fabs(yaw(mirrorRay(m, st.eye, m.hw * i / 20.f, -0.5f * seen * m.hh)) - yaw(to));
            if (e < best) best = e, a = m.hw * i / 20.f;
          }
          p += 0.7f * (top - pitch(mirrorRay(m, st.eye, a, -0.5f * seen * m.hh)));
          m.view = {-std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)};
          turn(m);
          m.centre.x = door.lo.x + h.half * std::fabs(m.u.x) - 0.010f;  // (its housing is turned with it)
          m.centre.y = side * (door.hi.y - h.reach - 0.015f);           // (the middle of the housing's turned face)
        }
        m.back = door.lo.x + 0.6f * (door.hi.x - door.lo.x);
      }
    }
  }
  return out;
}

V3 mirrorRay(const MirrorGlass& g, V3 eye, float a, float b) {
  const V3 p = g.centre + g.u * a + g.v * b;
  const V3 n = g.radius > 0.f ? norm(g.n + (g.u * a + g.v * b) * (1.f / g.radius)) : g.n;
  const V3 d = norm(p - eye);
  return d - n * (2.f * dot(d, n));
}

void mirrorField(const MirrorGlass& g, V3 eye, float& across, float& up) {
  const V3 right = norm(cross(g.view, V3{0, 0, 1})), top = cross(right, g.view);
  across = up = 0.02f;
  for (int i = -4; i <= 4; ++i)
    for (int j = -4; j <= 4; ++j) {
      const V3 r = mirrorRay(g, eye, g.hw * i / 4.f, g.hh * j / 4.f);
      const float f = std::max(dot(r, g.view), 0.2f);
      across = std::max(across, std::fabs(dot(r, right)) / f);
      up = std::max(up, std::fabs(dot(r, top)) / f);
    }
  across *= 1.04f;
  up *= 1.04f;
}

}  // namespace race
