#!/usr/bin/env python3
"""Side windows for a car body, as Sculta source.

A real car's side glass is one smooth pane a few millimetres inside a slim frame, and
its outline runs parallel to the roof. block() takes the outline of the whole window band
in side view, corners (x, z, radius), and the pillars that divide it, and returns the
definitions a body needs:

  _dloP     the band, both sides, frame included (what the paint is cut by)
  _panesP   the glass openings, both sides (what the interior is cut by)
  _panesIn  the same, 4 mm smaller all round (what the surround inside, `window_ring`, is cut by)
  _sideGlassL, _sideFrame   panes (glass) and frames (gloss black), to go in `glass`
            and `pillar_trim`

Each pane is a low-order surface (of the third degree, the fourth along the car) y(x, z) fitted to the body's side over the band, so its
reflections run clean; the largest misfit is returned (keep it under ~12 mm).
"""
import json
import math
import os
import struct
import tempfile

import numpy as np

from sculta_eval import HERE, evaluate


def offset(poly, d):
    """The polygon (anticlockwise) moved in by d, corner by corner."""
    n, out = len(poly), []
    for i in range(n):
        p, q, r = np.array(poly[i - 1]), np.array(poly[i]), np.array(poly[(i + 1) % n])
        a, b = (q - p) / np.linalg.norm(q - p), (r - q) / np.linalg.norm(r - q)
        na, nb = np.array([-a[1], a[0]]), np.array([-b[1], b[0]])
        out.append(tuple(q + d * (na + nb) / (1 + na @ nb)))
    return out


def clip(poly, rad, p, q, r):
    """The part of poly left of the line p -> q; new corners get radius r."""
    f = lambda v: (q[0] - p[0]) * (v[1] - p[1]) - (q[1] - p[1]) * (v[0] - p[0])
    o, ro = [], []
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        fa, fb = f(a), f(b)
        if fa >= 0:
            o.append(a); ro.append(rad[i])
        if fa * fb < 0:
            t = fa / (fa - fb)
            o.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]))); ro.append(r)
    return o, ro


def rounded(poly, rad, n=6):
    out = []
    for i, r in enumerate(rad):
        steps = max(n, int(r / 0.06))  # (a long sweep needs more points)
        p, q, s = (np.array(poly[k % len(poly)]) for k in (i - 1, i, i + 1))
        a, b = p - q, s - q
        la, lb = np.linalg.norm(a), np.linalg.norm(b)
        ang = math.acos(max(-1, min(1, a @ b / la / lb)))
        t = min(r / math.tan(ang / 2), 0.48 * la, 0.48 * lb)
        if t < 1e-4 or ang > 3.12:
            out.append(tuple(q)); continue
        A, B = q + a / la * t, q + b / lb * t
        for k in range(steps + 1):  # a quadratic Bezier: tighter in the middle than an arc
            u = k / steps
            out.append(tuple((1 - u) ** 2 * A + 2 * u * (1 - u) * q + u * u * B))
    return out


def side_points(src, xs, zs):
    """y of the body's left side at each (x, z), nan where a ray misses."""
    out = tempfile.mktemp(suffix=".glb")
    ok, rep = evaluate(src, out)
    if not ok:
        raise SystemExit(rep[:400])
    b = open(out, "rb").read(); os.unlink(out)
    n, = struct.unpack("<I", b[12:16]); j = json.loads(b[20:20 + n]); B = b[28 + n:]
    def acc(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]
        ty = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]]; k = {"VEC3": 3, "SCALAR": 1}[a["type"]]
        return np.frombuffer(B, ty, a["count"] * k, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, k)
    node = [x for x in j["nodes"] if x.get("name") == "probe_skin"][0]
    T = []
    for p in j["meshes"][node["mesh"]]["primitives"]:
        v, i = acc(p["attributes"]["POSITION"]), acc(p["indices"]).ravel()
        T.append(np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1)[i].reshape(-1, 3, 3))
    T = np.concatenate(T).astype(float) + np.array([node.get("translation", [0, 0, 0])[k] for k in (0, 2, 1)]) * [1, -1, 1]
    a, b_, c = T[:, 0], T[:, 1], T[:, 2]
    den = (b_[:, 2] - c[:, 2]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b_[:, 0]) * (a[:, 2] - c[:, 2])
    good = abs(den) > 1e-12
    a, b_, c, den = a[good], b_[good], c[good], den[good]
    Y = []
    for x, z in zip(xs, zs):
        u = ((b_[:, 2] - c[:, 2]) * (x - c[:, 0]) + (c[:, 0] - b_[:, 0]) * (z - c[:, 2])) / den
        v = ((c[:, 2] - a[:, 2]) * (x - c[:, 0]) + (a[:, 0] - c[:, 0]) * (z - c[:, 2])) / den
        h = (u >= -1e-9) & (v >= -1e-9) & (u + v <= 1 + 1e-9)
        Y.append((u * a[:, 1] + v * b_[:, 1] + (1 - u - v) * c[:, 1])[h].max() if h.any() else np.nan)
    return np.array(Y)


def inside(poly, x, z):
    c = False
    for i in range(len(poly)):
        (x0, z0), (x1, z1) = poly[i - 1], poly[i]
        if (z0 > z) != (z1 > z) and x < (x1 - x0) * (z - z0) / (z1 - z0) + x0:
            c = not c
    return c


def rail(skin_src, x0, x1, z0, lean=2.0):
    """The edge where the body's side turns over into its roof and pillars, in side view: at each x the highest point that leans in by
    `lean` (2: 63 degrees from upright), evened out along the car (the skin is in facets)."""
    from scipy.ndimage import gaussian_filter1d
    xs, zs = np.arange(x0, x1, 0.012), np.arange(z0 - 0.03, z0 + 0.62, 0.004)
    gx, gz = np.meshgrid(xs, zs)
    Y = side_points(skin_src + "\nprobe_skin = _skin\n", gx.ravel(), gz.ravel()).reshape(gx.shape)
    pts = []
    for i, x in enumerate(xs):
        k = np.where(~np.isnan(Y[:, i]))[0]
        if len(k) < 8:
            continue
        k = k[: k.max() - k.min() + 1]; y = Y[k, i]
        steep = np.where((y[:-3] - y[3:]) / 0.012 < lean)[0]
        if len(steep):
            pts.append((x, zs[k[steep.max()]] + 0.006))
    q = np.array(pts)
    return np.stack([q[:, 0], gaussian_filter1d(2 * q[:, 1] - gaussian_filter1d(q[:, 1], 5, mode="nearest"), 5, mode="nearest")], 1)


FRAME = "_sideFrame = pair(_dloP | intersect(_paneO | move(0, 0.006, 0)) | cut(_paneO | move(0, -0.012, 0))) | cut(_panesP)"


class Shape:
    """An outline in side view as its signed distance on a grid (negative inside): moved in or out, rounded and cut exactly enough."""
    H = 0.004
    def __init__(self, f, box_):
        self.f, self.box = f, box_
    @staticmethod
    def grid(box_):
        return np.meshgrid(np.arange(box_[0], box_[2], Shape.H), np.arange(box_[1], box_[3], Shape.H))
    @staticmethod
    def of(poly, box_):
        gx, gz = Shape.grid(box_); x, z = gx.ravel(), gz.ravel()
        d, c = np.full(len(x), 1e9), np.zeros(len(x), bool)
        up = z + 1.7e-7  # (an outline's points lie on the grid's own rows: which side of one is told a hair above it)
        poly = np.asarray(poly, float)
        poly = thin(poly, 0.00004) if len(poly) > 60 else poly
        for a, b in zip(poly, np.roll(poly, -1, 0)):
            e = b - a; L = e @ e
            if L < 1e-14:
                continue
            t = np.clip(((x - a[0]) * e[0] + (z - a[1]) * e[1]) / L, 0, 1)
            d = np.minimum(d, (x - a[0] - t * e[0]) ** 2 + (z - a[1] - t * e[1]) ** 2)
            if a[1] != b[1]:
                c ^= ((a[1] > up) != (b[1] > up)) & (x < e[0] * (up - a[1]) / e[1] + a[0])
        return Shape((np.sqrt(d) * np.where(c, -1, 1)).reshape(gx.shape), box_)
    def rings(self, level=0.0, least=0.002):
        import contourpy
        gx, gz = Shape.grid(self.box)
        out = []
        for q in contourpy.contour_generator(gx, gz, self.f).lines(level):
            area = 0.5 * np.sum(q[:-1, 0] * q[1:, 1] - q[1:, 0] * q[:-1, 1])
            if abs(area) > least:
                out.append(q[:-1] if area > 0 else q[:-1][::-1])
        return sorted(out, key=lambda q: -q[:, 0].mean())  # from the front back
    def ring(self, level=0.0):
        return max(self.rings(level), key=lambda q: np.ptp(q[:, 0]) * np.ptp(q[:, 1]))
    def soft(self, r):  # corners rounded to r
        return Shape(Shape.of(self.ring(-r), self.box).f - r, self.box)
    def both(self, f):
        return Shape(np.maximum(self.f, f), self.box)


def thin(q, tol=0.0003):
    """The fewest of a closed outline's points that keep it within tol."""
    def go(a, b):
        if b - a < 2:
            return []
        e = q[b % len(q)] - q[a]; L = np.hypot(*e)
        m = q[a + 1:b]
        d = np.abs((m[:, 0] - q[a, 0]) * e[1] - (m[:, 1] - q[a, 1]) * e[0]) / L if L > 1e-9 else np.hypot(*(m - q[a]).T)
        k = int(d.argmax())
        return [] if d[k] < tol else go(a, a + 1 + k) + [a + 1 + k] + go(a + 1 + k, b)
    h = len(q) // 2
    return q[[0] + go(0, h) + [h] + go(h, len(q))]


def follow(path, common, cut=None, band=None, grow=None, r=0.035, post=0.0, foot=0.012, back=0.0, plot=None):
    """Redraws a body's side windows so that the paint round them is one even band: `band` m wide from the foot of the windscreen
    pillar over the roof, then wider by degrees, by `grow` at the rear end (both, left out, as near what was there as one curve
    comes: they are the car's looks). The belt, the pillars and the rear end stay where they were. cut: (x at the belt, x a metre up) of the rear edge. post: where
    the roof's edge and the windscreen's part company, the front edge stays as it is (even with the windscreen) and meets the roof in a sweep this big (m).
    foot: the front corner's radius. back: how far that edge is set back at the belt (m)."""
    import re
    s = open(path).read()
    i = s.index("# side windows (glaze.py)"); j = s.index("def gloss_black", i); old = s[i:j]
    k_ = s.find("_dloIn = ", j); chromed = 0 < k_ < s.index("_frameParts", j)
    rx = re.compile(r"side\(\[([^\]]*)\], ([\d.]+), ([\d.]+)\)")
    end = r" = .*?(?=^\w|^#|\Z)"
    def polys(name, text):
        t = re.search("^" + name + end, text, re.M | re.S)
        return [np.array([tuple(map(float, q)) for q in re.findall(r"\((-?[\d.]+), (-?[\d.]+)\)", m[1])]) for m in rx.finditer(t[0])]
    outer, panes, gaps = polys("_dloP", old)[0], polys("_panesL", old), [g for g in polys("_sideFrame", old) if len(g) == 4]
    def away(pts, poly):  # how near points come to an outline
        return min(min(np.hypot(*(np.asarray(p) - a - np.clip((np.asarray(p) - a) @ (b - a) / max((b - a) @ (b - a), 1e-12), 0, 1) * (b - a)))
                       for a, b in zip(poly, np.roll(poly, -1, 0))) for p in pts)
    frame = min(away(p, outer) for p in panes)
    chrome = away(polys("_dloIn", s[k_:])[0], outer) if chromed else 0.0
    # the pillars: their middles, and how far the glass stands off them
    lines = [((g[:2, 0].mean(), g[0, 1]), (g[2:, 0].mean(), g[2, 1])) for g in gaps]
    def off(L, x, z):
        (xa, za), (xb, zb) = L
        return ((x - xa) * (zb - za) - (z - za) * (xb - xa)) / math.hypot(xb - xa, zb - za)
    half = [min(abs(off(L, *p.T)).min() for p in panes) for L in lines]
    front, tail, belt0 = outer[:, 0].max(), outer[:, 0].min(), outer[:, 1].min()
    area = (tail - 0.12, belt0 - 0.08, front + 0.15, outer[:, 1].max() + 0.14)
    edge = rail(open(common).read() + "\n" + s[: s.index("_wall = _skin")], tail - 0.25, front + 0.30, belt0)
    way = np.gradient(edge, axis=0); way /= np.linalg.norm(way, axis=1)[:, None]
    down = np.stack([way[:, 1], -way[:, 0]], 1)
    # how far in the old outline stood, along the edge
    was = np.array([next((t for t in np.arange(0, 0.3, 0.002) if inside(outer, *(p + t * d))), np.nan) for p, d in zip(edge, down)])
    x = edge[:, 0]; ok = ~np.isnan(was)
    mid = front - 0.45 * (front - tail); u = np.clip((mid - x) / (mid - tail), 0, 1.3) ** 2
    if band is None:
        band = float(np.median(was[ok & (x > mid) & (x < front - 0.08)]))
    if grow is None:
        k = ok & (u > 0.15) & (x > tail + 0.06)
        grow = float(max(np.median((was[k] - band) / u[k]), 0)) if k.any() else 0.0
    top = edge + down * (band + grow * u)[:, None]
    # the belt: the old outline's lower edge, carried on straight past its ends
    low = lambda v: min(a[1] + (v - a[0]) / (b[0] - a[0]) * (b[1] - a[1]) for a, b in zip(outer, np.roll(outer, -1, 0)) if min(a[0], b[0]) <= v <= max(a[0], b[0]) and a[0] != b[0])
    vs = np.linspace(tail + 0.15 * (front - tail), front - 0.12 * (front - tail), 24); belt = np.array([low(v) for v in vs])
    def at(v):
        v = np.asarray(v, float); m0, m1 = (belt[3] - belt[0]) / (vs[3] - vs[0]), (belt[-1] - belt[-4]) / (vs[-1] - vs[-4])
        return np.where(v < vs[0], belt[0] + m0 * (v - vs[0]), np.where(v > vs[-1], belt[-1] + m1 * (v - vs[-1]), np.interp(v, vs, belt)))
    gx, gz = Shape.grid(area)
    under = lambda: Shape.of([*map(tuple, top), (top[-1][0] + 0.2, -1.0), (top[0][0] - 0.2, -1.0)], area)
    if not post:
        new = under()
    else:
        # the windscreen pillar's edge stays as it was, one curve through it; over it the roof's band goes straight on, and the two meet in a sweep
        h0, h1 = belt0 + 0.03, outer[:, 1].max() - 0.07
        hs = np.linspace(h0, h1, 30)
        c = np.polyfit(hs, [max(a[0] + (z - a[1]) / (b[1] - a[1]) * (b[0] - a[0]) for a, b in zip(outer, np.roll(outer, -1, 0)) if (a[1] > z) != (b[1] > z)) for z in hs], 3)
        top = top[top[:, 0] < np.polyval(c, h1) - 0.05]; go = top[-1] - top[-6]
        top = np.vstack([top, top[-1] + go / np.linalg.norm(go) * 0.9])
        new = under()
        slope = np.polyder(c); zc = np.clip(gz, h0, h1)
        px = np.polyval(c, zc) + np.polyval(slope, zc) * (gz - zc)
        px = px - back * np.clip((h1 - gz) / (h1 - h0), 0, 1.2)
        behind = (gx - px) / np.sqrt(1 + np.polyval(slope, zc) ** 2)
        near = np.clip(1 - np.abs(new.f - behind) / post, 0, None)
        new = Shape(np.maximum(new.f, behind) + 0.25 * post * near ** 2, area)
    c0, c1 = cut or (tail, tail)
    n = math.hypot(1, c1 - c0)
    new = new.both(at(gx) - gz).both((c0 + (c1 - c0) * (gz - float(at(c0))) - gx) / n)
    # (the rear corners soft, the front one, at the mirror, tight)
    a_, b_ = new.soft(r).f, new.soft(foot).f
    w = np.clip((gx - (front - 0.45)) / 0.10, 0, 1)
    new = Shape.of(Shape(a_ * (1 - w) + b_ * w, area).ring(), area)
    def openings(d):
        g = new.f + frame + d
        for L, h in zip(lines, half):
            g = np.maximum(g, h + d - abs(off(L, gx, gz)))
        return [Shape.of(q, area).soft(0.014).ring() for q in Shape(g, area).rings()]
    y = rx.search(old)
    e = lambda q: "side([" + ", ".join(f"({px:.4f}, {pz:.4f})" for px, pz in thin(q)) + f"], {y[2]}, {y[3]})"
    union = lambda gs: "\n  | add(".join(map(e, gs)) + ")" * (len(gs) - 1)
    glass = openings(0.0)
    if len(glass) != len(panes):
        raise SystemExit(f"{path}: {len(glass)} panes for {len(panes)}")
    t = s
    def fill(name, v):
        nonlocal t
        t, n = re.subn("^" + name + end, lambda m: name + " = " + v + "\n", t, count=1, flags=re.M | re.S)
        if n != 1:
            raise SystemExit(f"{path}: no {name}")
    fill("_dloP", f"pair({e(new.ring())})"); fill("_panesL", union(glass)); fill("_panesIn", f"pair({union(openings(0.004))})")
    if chromed:
        fill("_dloIn", f"pair({e(new.ring(-chrome))})")
    t = t.replace("_sideFrame = _wall | intersect(_dloP) | cut(_panesP)", FRAME)
    open(path, "w").write(t)
    print(f"{os.path.basename(path)}: band {1000 * band:.0f} mm, {1000 * grow:.0f} more at the rear; frame {1000 * frame:.0f}, chrome {1000 * chrome:.0f}, pillars {[round(2000 * h) for h in half]}")
    if plot is not None:
        plot.plot(*edge.T, "r", lw=1); plot.plot(*np.vstack([outer, outer[:1]]).T, "0.5", lw=1.2); plot.plot(*new.ring().T, "b", lw=1.8)
        for g in glass:
            plot.fill(*g.T, color="c", alpha=0.3)
        plot.set_aspect("equal"); plot.invert_xaxis(); plot.set_title(os.path.basename(path) + ": grey was, blue is, red the roof's edge")


def block(skin_src, corners, pillars, frame=0.020, inset=0.004, y0=0.45, y1=1.15, chrome=0.0):
    """skin_src: common + body source up to and including _skin. corners: (x, z, radius)
    anticlockwise in (x, z). pillars: (x at the belt, x at the top, glass-to-glass width),
    from the front back; each carries a 4 mm door gap down its middle. chrome: width of a
    bright strip round the band's edge."""
    P, R = [c[:2] for c in corners], [c[2] for c in corners]
    area = sum(P[i - 1][0] * P[i][1] - P[i][0] * P[i - 1][1] for i in range(len(P)))
    if area < 0:
        P, R = P[::-1], R[::-1]
    z0, z1 = min(p[1] for p in P), max(p[1] for p in P)
    outer = rounded(P, R)
    def openings(d):
        """The glass openings with their edges d further in than the frame's."""
        rest, rr = offset(P, frame + d), [max(r - 0.6 * (frame + d), 0.008) for r in R]
        out = []
        for xb, xt, w in pillars:
            s = (xt - xb) / (z1 - z0)
            h = w / 2 + d
            at = lambda z, k: (xb + s * (z - z0) + k, z)
            f, fr = clip(rest, rr, at(z1, h), at(z0, h), 0.012)   # ahead of the pillar
            rest, rr = clip(rest, rr, at(z0, -h), at(z1, -h), 0.012)
            out.append(rounded(f, fr))
        return out + [rounded(rest, rr)]
    panes, gaps = openings(0.0), []
    for xb, xt, w in pillars:
        s = (xt - xb) / (z1 - z0)
        at = lambda z, d: (xb + s * (z - z0) + d, z)
        gaps.append([at(z0 - 0.05, -0.002), at(z0 - 0.05, 0.002), at(z1 + 0.05, 0.002), at(z1 + 0.05, -0.002)])
    # the pane's surface
    gx, gz = np.meshgrid(np.linspace(min(p[0] for p in P), max(p[0] for p in P), 40), np.linspace(z0, z1, 16))
    pts = [(x, z) for x, z in zip(gx.ravel(), gz.ravel()) if inside(outer, x, z)]
    xs, zs = np.array(pts).T
    Y = side_points(skin_src + "\nprobe_skin = _skin\n", xs, zs); ok = ~np.isnan(Y)
    xs, zs, Y = xs[ok], zs[ok], Y[ok]
    basis = lambda x, z: np.stack([np.ones_like(x), x, z, x * x, x * z, z * z, x ** 3, x * x * z, x * z * z, z ** 3, x ** 4, x ** 3 * z], 1)
    k, *_ = np.linalg.lstsq(basis(xs, zs), Y, rcond=None)
    err = basis(xs, zs) @ k - Y
    w = int(abs(err).argmax()); print("worst at x %.2f z %.2f" % (xs[w], zs[w]))
    e = lambda pts: "[" + ", ".join(f"({x:.4f}, {z:.4f})" for x, z in pts) + "]"
    X = np.linspace(min(p[0] for p in P) - 0.02, max(p[0] for p in P) + 0.02, 9)
    Z = np.linspace(z0 - 0.02, z1 + 0.02, 7)
    def solid(d):
        rows = []
        for x in X:
            y = basis(np.full_like(Z, x), Z) @ k - d
            rows.append(f"  ({x:.4f}, [(0.10, {Z[0]:.4f}), " + ", ".join(f"({a:.4f}, {b:.4f})" for a, b in zip(y, Z)) + f", (0.10, {Z[-1]:.4f})])")
        return "loft([\n" + ",\n".join(rows) + "], segs=2) | rot(90, 0, 90)"
    s = lambda pts: f"side({e(pts)}, {y0}, {y1})"
    src = "# side windows (glaze.py): one smooth pane each, a few mm inside a slim gloss frame\n"
    src += f"_dloP = pair({s(outer)})\n"
    union = lambda ps: "\n  | add(".join(s(p) for p in ps) + ")" * (len(ps) - 1)
    src += "_panesL = " + union(panes) + "\n_panesP = pair(_panesL)\n"
    src += f"_panesIn = pair({union(openings(0.004))})\n"
    src += f"_paneO = {solid(inset)}\n_paneI = {solid(inset + 0.004)}\n"
    gap = "".join(f" | cut(pair({s(g)}))" for g in gaps)
    src += f"_sideGlassLL = _panesL | intersect(_paneO) | cut(_paneI)\n".replace("_sideGlassLL", "_sideGlassL")
    src += FRAME + gap + "\n"
    src += "def gloss_black(m) = m | mat(\"lacquer\", color=(0.010, 0.010, 0.012), metallic=0.0, roughness=0.12)\n"
    if chrome:
        src += f"_dloIn = pair({s(rounded(offset(P, chrome), R))})\n"
        src += "_frameParts = gloss_black(_sideFrame | intersect(_dloIn)) | add(_sideFrame | cut(_dloIn) | mat(\"chrome\", color=(0.82, 0.83, 0.85), metallic=1.0, roughness=0.14))\n"
    else:
        src += "_frameParts = gloss_black(_sideFrame)\n"
    return src, float(abs(err).max()), float(np.sqrt((err ** 2).mean())), err.min(), err.max()


# the rear edge of each body's side windows (x at the belt, x a metre up: it leans with the rear pillar), and what else was chosen (priors)
LOOKS = {
    "muscle": dict(cut=(-1.035, -0.68)), "fastback": dict(cut=(-1.70, -1.25), post=0.02, foot=0.030, band=0.022, back=0.034), "supercar": dict(cut=(-0.65, -0.30), band=0.0632),
    "hatch": dict(cut=(-1.52, -0.98), r=0.045, post=0.03, foot=0.022), "saloon": dict(cut=(-1.455, -1.05)), "truck": dict(cut=(-0.625, -0.46), r=0.03),
    "coupe": dict(cut=(-1.25, -0.95), post=0.03, foot=0.028, band=0.036), "gt": dict(), "rally": dict(cut=(-1.10, -0.52)),
}

if __name__ == "__main__":  # glaze.py BODY ...: after changing a body's roof or pillars (_skin), its windows drawn again to follow them
    # (then build.sh BODY, check_panels.py BODY, and es_tests -tc=a_pillars_are_even)
    # Run again on an unchanged body it moves the outline a few mm; with `post` (coupe, fastback, hatch) the front edge is measured from the outline
    # already there, so many runs creep: start those from the committed .sculta.
    import sys
    for b in sys.argv[1:]:
        follow(os.path.join(HERE, b + ".sculta"), os.path.join(HERE, "common.sculta"), **LOOKS.get(b, {}))
