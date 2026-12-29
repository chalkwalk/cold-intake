#!/usr/bin/env python3
"""make_buildings.py [OUT.glb]  -- the circuits' buildings, as plain faces divided evenly, so that each corner can carry the daylight
it gets (race/sim/SceneryLight). Frame as scenery.sculta: x along the part, +y to the track, z up, metres, standing on z = 0.

Sizes that the game counts on: the stand's steps are 1.2 m deep and 0.9 m high, the first from y 6.0 (Scenery.cpp standSeats), its aisles
at x -18.1, -6.0, 6.1, 18.2; the pits' garages are 6 m apart from x -57. What else is here is made after photographs of circuits in
general; the measures are priors."""
import json, math, os, struct, sys
import numpy as np

def lin(c): return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
# name: (the game's kind of surface, colour as seen, metalness, roughness)
MATS = {
    "concrete": ("concrete", (0.72, 0.71, 0.68), 0, 0.85), "white_wall": ("concrete", (0.86, 0.855, 0.84), 0, 0.8), "plinth": ("concrete", (0.58, 0.57, 0.55), 0, 0.9),
    "sheet": ("cladding", (0.70, 0.715, 0.72), 0.15, 0.55), "sheet_dark": ("cladding", (0.33, 0.35, 0.37), 0.15, 0.5), "roof": ("roof_white", (0.84, 0.84, 0.83), 0.1, 0.55),
    "steel": ("galvanised", (0.66, 0.67, 0.68), 0.25, 0.6), "white_steel": ("painted", (0.86, 0.86, 0.85), 0, 0.4), "dark_steel": ("painted", (0.20, 0.21, 0.22), 0, 0.5),
    "soffit": ("painted", (0.80, 0.80, 0.79), 0, 0.7), "door": ("painted", (0.74, 0.75, 0.76), 0.1, 0.45), "floor": ("painted", (0.55, 0.56, 0.57), 0, 0.35),
    "panel": ("painted", (0.82, 0.83, 0.83), 0, 0.5), "black": ("painted", (0.09, 0.09, 0.095), 0, 0.6), "rubber": ("rubber_", (0.13, 0.13, 0.13), 0, 0.85),
    "red": ("painted", (0.62, 0.07, 0.07), 0, 0.4), "blue": ("painted", (0.06, 0.17, 0.44), 0, 0.4), "yellow": ("painted", (0.85, 0.62, 0.08), 0, 0.45), "green": ("painted", (0.05, 0.30, 0.19), 0, 0.4),
    "orange": ("painted", (0.88, 0.42, 0.10), 0, 0.55), "window": ("window", (0.10, 0.14, 0.17), 0, 0.05), "dark_glass": ("painted", (0.05, 0.055, 0.06), 0, 0.06),
    "van_white": ("painted", (0.90, 0.90, 0.90), 0, 0.3), "chrome": ("painted", (0.70, 0.71, 0.72), 0.8, 0.3), "canvas": ("canvas", (0.92, 0.92, 0.90), 0, 0.8), "lamp_red": ("painted", (0.55, 0.03, 0.03), 0, 0.2),
    "cable": ("painted", (0.12, 0.12, 0.12), 0, 0.6),
}
PARTS = {}

class Part:
    """a named part of the scene: faces by material"""
    def __init__(s, name): s.f = PARTS.setdefault(name, {})
    def tris(s, mat, p, n, idx):
        P, N, I = s.f.setdefault(mat, ([], [], []))
        base = sum(len(q) for q in P)
        P.append(np.asarray(p, float)); N.append(np.asarray(n, float)); I.append(np.asarray(idx, int) + base)
    def quad(s, mat, o, u, v, cell=2.0):
        """from corner o along u and v; it faces u x v"""
        o, u, v = (np.asarray(q, float) for q in (o, u, v))
        a, b = max(1, math.ceil(np.linalg.norm(u) / cell - 1e-6)), max(1, math.ceil(np.linalg.norm(v) / cell - 1e-6))
        n = np.cross(u, v); n /= np.linalg.norm(n)
        g = [[o + u * i / a + v * j / b for i in range(a + 1)] for j in range(b + 1)]
        idx = []
        for j in range(b):
            for i in range(a):
                k = j * (a + 1) + i
                idx += [k, k + 1, k + a + 2, k, k + a + 2, k + a + 1]
        p = np.reshape(g, (-1, 3)); s.tris(mat, p, np.tile(n, (len(p), 1)), idx)
    def box(s, mat, lo, hi, cell=2.0, skip=""):
        """faces to leave out: -x x -y y -z z, as letters xXyYzZ (small: the low side)"""
        (x, y, z), (X, Y, Z) = lo, hi; dx, dy, dz = X - x, Y - y, Z - z
        q = lambda *a: s.quad(mat, *a, cell)
        if "x" not in skip: q((x, Y, z), (0, -dy, 0), (0, 0, dz))
        if "X" not in skip: q((X, y, z), (0, dy, 0), (0, 0, dz))
        if "y" not in skip: q((x, y, z), (dx, 0, 0), (0, 0, dz))
        if "Y" not in skip: q((X, Y, z), (-dx, 0, 0), (0, 0, dz))
        if "z" not in skip: q((x, Y, z), (dx, 0, 0), (0, -dy, 0))
        if "Z" not in skip: q((x, y, Z), (dx, 0, 0), (0, dy, 0))
    def tube(s, mat, a, b, r, r2=None, sides=8, cell=3.0, caps=True):
        a, b = np.asarray(a, float), np.asarray(b, float); d = b - a; L = np.linalg.norm(d); d = d / L; r2 = r if r2 is None else r2
        e = np.cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)); e /= np.linalg.norm(e); f = np.cross(d, e)
        m = max(1, math.ceil(L / cell)); p = []; n = []; idx = []
        for j in range(m + 1):
            for i in range(sides):
                t = 2 * math.pi * (i + 0.5) / sides; out = e * math.cos(t) + f * math.sin(t)
                p.append(a + d * L * j / m + out * (r + (r2 - r) * j / m)); n.append(out)
        for j in range(m):
            for i in range(sides):
                k, k1 = j * sides + i, j * sides + (i + 1) % sides
                idx += [k, k1, k1 + sides, k, k1 + sides, k + sides]
        s.tris(mat, p, n, idx)
        if caps:
            for at, way, rr, ring in ((a, -1, r, 0), (b, 1, r2, m)):
                if rr < 0.03: continue
                q = p[ring * sides:(ring + 1) * sides]; fan = [(0, i, i + 1) if way > 0 else (0, i + 1, i) for i in range(1, sides - 1)]
                s.tris(mat, q, [d * way] * sides, np.ravel(fan))
    def path(s, mat, pts, r, sides=6, cell=3.0):
        for a, b in zip(pts, pts[1:]): s.tube(mat, a, b, r, sides=sides, cell=cell, caps=False)
    def cyl_y(s, mat, x, z, y0, y1, r, sides=24): s.tube(mat, (x, y0, z), (x, y1, z), r, sides=sides)
    def prism(s, mat, ring, y0, y1, cell=3.0, ends=True):
        """a profile in x and z (anticlockwise seen from -y) drawn out along y; its corners smoothed where they turn by less than 35 degrees"""
        k = len(ring); P = [np.array(q, float) for q in ring]
        nr = []
        for i in range(k):
            e = P[(i + 1) % k] - P[i]; nr.append(np.array([e[1], -e[0]]) / np.linalg.norm(e))
        for i in range(k):
            a, b = P[i], P[(i + 1) % k]
            na = nr[i] + nr[i - 1] if nr[i] @ nr[i - 1] > 0.82 else nr[i]; nb = nr[i] + nr[(i + 1) % k] if nr[i] @ nr[(i + 1) % k] > 0.82 else nr[i]
            na, nb = na / np.linalg.norm(na), nb / np.linalg.norm(nb)
            s.tris(mat, [(a[0], y0, a[1]), (b[0], y0, b[1]), (b[0], y1, b[1]), (a[0], y1, a[1])], [(na[0], 0, na[1]), (nb[0], 0, nb[1]), (nb[0], 0, nb[1]), (na[0], 0, na[1])], [0, 2, 1, 0, 3, 2])
        if ends:
            for y, way in ((y0, -1), (y1, 1)):
                fan = [(0, i, i + 1) if way < 0 else (0, i + 1, i) for i in range(1, k - 1)]
                s.tris(mat, [(q[0], y, q[1]) for q in P], [(0, way, 0)] * k, np.ravel(fan))

def rail(p, mat, a, b, posts, high=1.05, bars=(1.05, 0.55), r=0.024):
    """a handrail from a to b (its foot), with posts"""
    a, b = np.asarray(a, float), np.asarray(b, float); up = np.array([0, 0, 1.0])
    for h in bars: p.tube(mat, a + up * h, b + up * h, r, sides=5, cell=15, caps=False)
    for i in range(posts):
        q = a + (b - a) * (i / (posts - 1)); p.tube(mat, q, q + up * high, r, sides=5, caps=False)

def stand():
    g, roof = Part("grandstand"), Part("stand_roof")
    top = lambda k: 0.9 * (k + 1)
    for k in range(10):  # treads and risers
        y1, y0 = 6 - 1.2 * k, 6 - 1.2 * (k + 1)
        g.quad("concrete", (-30, y0, top(k)), (60, 0, 0), (0, 1.2, 0), 4); g.quad("concrete", (30, y1, top(k) - 0.9), (-60, 0, 0), (0, 0, 0.9), 4)
        for x in (-30, 30):  # the ends of the steps
            a, b = 0.9 * k - 0.15, 0.9 * k + 0.75
            g.tris("concrete", [(x, y1, a), (x, y0, b), (x, y0, top(k)), (x, y1, top(k))], [(1 if x > 0 else -1, 0, 0)] * 4, [0, 2, 1, 0, 3, 2] if x > 0 else [0, 1, 2, 0, 2, 3])
        for x in (-18.1, -6.0, 6.1, 18.2):  # the aisles' half steps, each with its worn yellow edge
            if k < 9: g.box("concrete", (x - 0.5, y0, top(k)), (x + 0.5, y0 + 0.42, top(k) + 0.45), skip="yz")
            if k < 9: g.box("yellow", (x - 0.5, y0 + 0.37, top(k) + 0.45), (x + 0.5, y0 + 0.424, top(k) + 0.456), skip="zy")
            if k: g.box("yellow", (x - 0.5, y1 - 0.05, top(k)), (x + 0.5, y1 + 0.004, top(k) + 0.006), skip="zy")
    # open at the ends (after pair 04 of the third set): the steps' slab on two rows of braced steel, a block wall set back under it
    for w in (-1, 1):
        x0, x1 = sorted((w * 30.0, w * 22.0)); under = lambda y: 0.75 * (6 - y) - 0.15
        g.quad("concrete", (x0, 6, -0.15), (8, 0, 0), (0, -12, 9), 4); g.quad("sheet", (x1, -5.97, 0), (-8, 0, 0), (0, 0, 9.0), 4.5)
        for k in range(4):
            y = 4.4 - 2.6 * k; h = under(y); o, u = ((w * 22.0, y - 2.6, 0), (0, 2.6, 0)) if w > 0 else ((w * 22.0, y, 0), (0, -2.6, 0))
            g.quad("plinth", o, u, (0, 0, h), 4.5)
        for x in (w * 29.85, w * 26.2):
            g.tube("steel", (x, 5.6, under(5.6) - 0.12), (x, -5.8, under(-5.8) - 0.12), 0.13, sides=4, cell=5, caps=False)
            ys = [3.4, 1.1, -1.2, -3.5, -5.7]
            for y in ys: g.tube("steel", (x, y, 0), (x, y, under(y) - 0.12), 0.085, sides=5, cell=4.5, caps=False)
            if abs(x) < 29: continue  # (the inner row: its posts alone)
            for a_, b_ in zip(ys, ys[1:]):
                for z in (2.7, 5.4):
                    if under(a_) > z + 0.3: g.tube("steel", (x, a_, z), (x, b_, z), 0.05, sides=4, caps=False)
                    if under(a_) > z - 1.4: g.tube("steel", (x, a_, min(z, under(a_) - 0.2)), (x, b_, z - 2.6), 0.032, sides=3, caps=False)
        for y in (1.1, -3.5): g.tube("steel", (w * 29.85, y, 2.7), (w * 26.2, y, 2.7), 0.05, sides=4, cell=4, caps=False)
    for x in (-18.1, -6.0, 6.1, 18.2):  # a rail up the middle of each aisle, broken at every third row
        for k in (0, 3, 6):
            a, b = np.array((x, 6 - 1.2 * k - 0.6, top(k))), np.array((x, 6 - 1.2 * (k + 2) - 0.6, top(k + 2))); rail(g, "steel", a, b, 3, 0.95, (0.95,), 0.022)
    # in front: an upstand with a rail on it; the ends' raking rails
    g.box("concrete", (-30, 6.0, 0), (30, 6.22, 1.15)); rail(g, "steel", (-29.9, 6.11, 1.15), (29.9, 6.11, 1.15), 25, 0.5, (0.5, 0.25), 0.02)
    for x in (-29.93, 29.93):
        for h in (1.1, 0.6): g.path("steel", [(x, 6 - 0.3, top(0) + h), (x, -5.7, top(9) + h)], 0.024)
        for k in range(10): g.tube("steel", (x, 5.4 - 1.2 * k, top(k)), (x, 5.4 - 1.2 * k, top(k) + 1.1), 0.024, sides=6, caps=False)
    # behind: columns, sheet, a coloured band, shutters and doors below; a wind wall over the last row
    g.quad("plinth", (-30, -6, 0), (60, 0, 0), (0, 0, 0.6)); g.quad("sheet", (-30, -6, 0.6), (60, 0, 0), (0, 0, 9.0)); g.box("sheet", (-30, -6.06, 9), (30, -5.98, 10.7))
    g.box("blue", (-30, -6.14, 4.0), (30, -6.07, 4.7))
    for i in range(8):
        x = -26.25 + 7.5 * i
        if i % 3 == 1:
            g.box("dark_steel", (x - 0.62, -6.12, 0.02), (x + 0.62, -6.07, 2.2)); g.box("green", (x - 0.35, -6.13, 2.35), (x + 0.35, -6.07, 2.6))
        else:
            for j in range(9): g.box("door", (x - 1.7, -6.13, 0.05 + 0.33 * j), (x + 1.7, -6.07, 0.365 + 0.33 * j), 3, "xXY")
            g.box("dark_steel", (x - 1.85, -6.2, 3.03), (x + 1.85, -6.06, 3.4))
        for j in range(6): g.box("dark_steel", (x - 1.3, -6.13, 6.6 + 0.21 * j), (x + 1.3, -6.07, 6.71 + 0.21 * j), 3, "xXYZ")  # louvres
    zt = lambda y: 13.05 + (7.0 - y) * 0.045  # the sheet's underside, falling to the front
    xs = [-30 + 7.5 * i for i in range(9)]
    for x in xs:
        c = min(max(x, -29.6), 29.6)
        g.box("concrete", (c - 0.35, -7.05, 0), (c + 0.35, -6.0, 0.5))
        roof.tube("white_steel", (c, -6.6, 0.5), (c, -6.6, 13.3), 0.19, 0.16, sides=8, cell=4.5, caps=False)
        ys = [-6.6, -4.4, -2.2, 0, 2.2, 4.4, 6.8]
        low = lambda y: zt(y) - 0.25 - 1.15 * (6.8 - y) / 13.4
        roof.path("white_steel", [(c, y, zt(y) - 0.22) for y in (ys[0], ys[-1])], 0.075, 6, 4.5); roof.path("white_steel", [(c, y, low(y)) for y in (ys[0], ys[-1])], 0.075, 6, 4.5)
        for i in range(6): roof.path("white_steel", [(c, ys[i], low(ys[i])), (c, ys[i + 1], zt(ys[i + 1]) - 0.22)], 0.04, 4)
        for y in ys[1:-1]: roof.path("white_steel", [(c, y, low(y)), (c, y, zt(y) - 0.22)], 0.035, 4)
        roof.path("white_steel", [(c, -6.6, 9.6), (c, -3.3, low(-3.3))], 0.06, 5)  # a strut under the root
        roof.box("black", (c - 0.22, 5.6, low(5.6) - 0.55), (c + 0.22, 5.95, low(5.6) - 0.12))  # loudspeaker
        roof.tube("white_steel", (c + 0.45, -7.12, 0.2), (c + 0.45, -7.12, 13.4), 0.055, sides=5, cell=7, caps=False)  # downpipe
    n = 9
    for i in range(n):  # purlins
        y = -6.7 + 13.4 * i / (n - 1); roof.box("white_steel", (-31, y - 0.04, zt(y) - 0.16), (31, y + 0.04, zt(y) - 0.004), 7.75, "Z")
    for z, way in ((0.0, -1), (0.07, 1)):
        a, b = (-31, -7.2, zt(-7.2) + z), (-31, 7.2, zt(7.2) + z)
        if way > 0: roof.quad("roof", a, (62, 0, 0), (0, 14.4, b[2] - a[2]), 5)
        else: roof.quad("roof", b, (62, 0, 0), (0, -14.4, a[2] - b[2]), 2.5)
    roof.box("white_steel", (-31.05, 7.2, zt(7.2) - 0.42), (31.05, 7.3, zt(7.2) + 0.2), 4); roof.box("blue", (-31.05, 7.3, zt(7.2) - 0.42), (31.05, 7.33, zt(7.2) - 0.22), 4, "y")
    roof.box("white_steel", (-31.05, -7.36, zt(-7.2) - 0.12), (31.05, -7.2, zt(-7.2) + 0.12), 4)
    for x in (-31.05, 31.0):
        y0, y1 = -7.2, 7.2
        for side in (0, 1):
            X = x + 0.05 * side; o, u = ((X, y0, zt(y0) - 0.2), (0, 14.4, zt(y1) - zt(y0))) if side else ((X, y1, zt(y1) - 0.2), (0, -14.4, zt(y0) - zt(y1)))
            roof.quad("white_steel", o, u, (0, 0, 0.36))

def pits():
    b, doors, fit, glass, ends, band, rails, roof = (Part("pit_" + n) for n in ("building", "doors", "fit", "glass", "ends", "band", "rail", "roof"))
    tyres = Part("pit_tyres"); bay = lambda i: -57 + 6.0 * i
    shut, half = {0, 3, 4, 8, 9, 13, 16, 19}, {2, 11, 17}
    head = {k: Part("pit_head_" + k) for k in "abcd"}; team = {**{i: "a" for i in (0, 1, 8, 9, 16)}, **{i: "b" for i in (2, 3, 10, 11, 17)}, **{i: "c" for i in (4, 5, 12, 13, 18)}, **{i: "d" for i in (6, 7, 14, 15, 19)}}
    paint = {"a": "red", "b": "blue", "c": "yellow", "d": "green"}
    for i in range(20):
        c = bay(i); lo, hi = c - 2.3, c + 2.3
        for x0, x1 in ((c - 3, lo), (hi, c + 3)): b.quad("white_wall", (x1, 7, 0), (x0 - x1, 0, 0), (0, 0, 3.6))
        t = paint[team[i]]
        if i in shut:
            for j in range(6): doors.box("door", (lo, 6.72, 0.02 + 0.6 * j), (hi, 6.78, 0.60 + 0.6 * j), 2.3, "y")
            for x in (lo, hi): b.quad("white_wall", (x, 6.72 if x == lo else 7, 0), (0, 0.28 if x == lo else -0.28, 0), (0, 0, 3.6))
            b.quad("white_wall", (lo, 7, 3.6), (4.6, 0, 0), (0, -0.28, 0)); fit.box("black", (lo, 6.70, 0), (hi, 6.715, 3.6), 3)
        else:  # an open garage: floor, white panels, the team's back wall, a strip of ceiling lights, benches, cabinets, tyres
            fit.quad("floor", (lo, -0.9, 0.03), (4.6, 0, 0), (0, 8.0, 0), 1.6); fit.quad("soffit", (lo, 7, 3.6), (4.6, 0, 0), (0, -7.9, 0), 1.6)
            fit.quad("panel", (lo, -0.9, 0), (0, 7.9, 0), (0, 0, 3.6), 1.6)
            fit.quad("panel", (hi, 7, 0), (0, -7.9, 0), (0, 0, 3.6), 1.6); fit.quad("panel", (hi, -0.9, 0), (-4.6, 0, 0), (0, 0, 3.6), 1.6)
            fit.box(t, (lo + 0.02, -0.89, 2.5), (hi - 0.02, -0.84, 3.2), skip="y")
            for x in (lo + 0.012, hi - 0.052): fit.box(t, (x, -0.8, 1.0), (x + 0.04, 6.9, 1.14))
            for x in (c - 1.1, c + 1.1): fit.box("van_white", (x - 0.06, 0.2, 3.50), (x + 0.06, 6.2, 3.585), 3)
            fit.box("black", (lo + 0.1, -0.85, 0.9), (hi - 0.1, -0.25, 0.95)); fit.box("dark_steel", (lo + 0.15, -0.85, 0.03), (c - 0.3, -0.3, 0.9)); fit.box(t, (c + 0.2, -0.85, 0.03), (hi - 0.15, -0.3, 0.9))
            for j in range(3): fit.box("black", (c - 0.9 + 0.62 * j, -0.84, 1.45), (c - 0.35 + 0.62 * j, -0.8, 1.8))
            fit.box(t, (lo + 0.12, 2.2, 0.12), (lo + 0.62, 3.2, 1.05)); fit.box("chrome", (lo + 0.12, 2.2, 1.05), (lo + 0.62, 3.2, 1.08))
            fit.box("dark_steel", (lo + 0.12, 3.6, 0.03), (lo + 0.52, 4.1, 1.75))
            for y, m in ((6.0, 4), (5.25, 3)):
                for j in range(m): tyres.tube("rubber", (hi - 0.42, y, 0.04 + 0.29 * j), (hi - 0.42, y, 0.31 + 0.29 * j), 0.33, sides=12, caps=j == m - 1)
                tyres.tube("chrome", (hi - 0.42, y, 0.02 + 0.29 * m), (hi - 0.42, y, 0.025 + 0.29 * m), 0.2, sides=12)
            if i in half:
                for j in range(2): doors.box("door", (lo, 6.72, 2.4 + 0.6 * j), (hi, 6.78, 2.98 + 0.6 * j), 2.3)
            fit.quad("black", (hi, 6.9, 0.034), (-4.6, 0, 0), (0, 0.06, 0))
        head[team[i]].box(t, (c - 2.62, 7.0, 3.66), (c + 2.62, 7.09, 4.0), skip="y")
        # behind: a shutter and a door to each garage
        for j in range(5): doors.box("door", (c - 1.5, -7.08, 0.05 + 0.6 * j), (c + 0.9, -7.0, 0.63 + 0.6 * j), 3, "Y")
        doors.box("dark_steel", (c + 1.4, -7.08, 0.05), (c + 2.35, -7.0, 2.15), skip="Y"); rails.box("steel", (c + 1.3, -7.5, 2.4), (c + 2.45, -7.0, 2.46))
    b.quad("white_wall", (60, 7, 3.6), (-120, 0, 0), (0, 0, 0.45)); b.quad("white_wall", (60, 7, 4.27), (-120, 0, 0), (0, 0, 3.23)); b.quad("white_wall", (-60, -7, 0), (120, 0, 0), (0, 0, 7.5))
    b.box("plinth", (-60, -7.05, 0), (60, -7.0, 0.35), 3, "Y")
    for i in range(21):
        x = min(max(-60 + 6.0 * i, -59.82), 59.82); b.box("white_wall", (x - 0.18, 7.0, 0), (x + 0.18, 7.28, 7.5), skip="yzZ")
        rails.tube("dark_steel", (x, -7.09, 0.1), (x, -7.09, 7.4), 0.06, sides=8, caps=False) if i % 2 == 0 else None
    b.box("concrete", (-59.97, 7.0, 4.05), (59.97, 8.65, 4.27), 1.6, "y"); b.box("dark_steel", (-60, 8.65, 4.03), (60, 8.68, 4.29), 3, "y")
    # the upper floor's glass, bay by bay between the pillars, and a band of it behind
    for i in range(20): glass.quad("window", (bay(i) + 2.8, 7.06, 4.5), (-5.6, 0, 0), (0, 0, 2.65), 1.9)
    for i in range(20): glass.quad("window", (bay(i) - 2.2, -7.06, 5.0), (4.4, 0, 0), (0, 0, 1.5), 2.2)
    for w in (-1, 1): glass.quad("window", (60.13 * w, -4.5 * w, 4.95), (0, 9 * w, 0), (0, 0, 1.5), 2)
    for w in (-1, 1):
        x = 60.0 * w
        ends.quad("plinth", (x, -7 * w, 0), (0, 14 * w, 0), (0, 0, 1.1)); ends.quad("sheet_dark", (x, -7 * w, 1.1), (0, 14 * w, 0), (0, 0, 6.4))
        for y in (-4.56, 4.5): ends.box("white_steel", (min(x, x + 0.2 * w), y, 4.9), (max(x, x + 0.2 * w), y + 0.06, 6.5))
        for z in (4.89, 6.45): ends.box("white_steel", (min(x, x + 0.22 * w), -4.56, z), (max(x, x + 0.22 * w), 4.56, z + 0.06))
        band.box("red", (min(x, x + 0.1 * w), -7.0, 4.05), (max(x, x + 0.1 * w), 7.0, 4.3)); band.box("red", (min(x, x + 0.09 * w), -4.6, 0.05), (max(x, x + 0.09 * w), -3.5, 2.2))
        ends.box("dark_steel", (min(x, x + 0.8 * w), -4.8, 2.45), (max(x, x + 0.8 * w), -3.3, 2.52)); ends.box("white_steel", (min(x, x + 0.45 * w), 1.5, 2.5), (max(x, x + 0.45 * w), 2.6, 3.3))
        rails.tube("steel", (x + 0.12 * w, 6.6, 0.1), (x + 0.12 * w, 6.6, 7.4), 0.06, sides=8, caps=False)
    rail(rails, "steel", (-60, 8.55, 4.27), (60, 8.55, 4.27), 61, 1.05, (1.05, 0.70, 0.36), 0.02)
    # the roof: a deep white edge over a soffit with lights let into it, plant and a guard rail on top
    roof.quad("roof", (-62, -7.5, 7.98), (124, 0, 0), (0, 18, 0), 3); roof.quad("soffit", (-62, 10.5, 7.5), (124, 0, 0), (0, -18, 0))
    roof.box("white_steel", (-62.1, 10.5, 7.42), (62.1, 10.62, 8.1), 2.5); roof.box("dark_steel", (-62.1, 10.62, 7.42), (62.1, 10.65, 7.5), 3, "y"); roof.box("white_steel", (-62.1, -7.6, 7.45), (62.1, -7.5, 8.05), 2.5)
    for x in (-62.1, 62.0): roof.box("white_steel", (x, -7.5, 7.45), (x + 0.1, 10.5, 8.08))
    for i in range(41): roof.box("steel", (-60 + 3 * i - 0.02, 7.3, 7.488), (-60 + 3 * i + 0.02, 10.5, 7.499), 3, "Z")
    for i in range(20): roof.box("van_white", (bay(i) - 0.6, 8.6, 7.47), (bay(i) + 0.6, 8.75, 7.499), 3, "Z")
    for i in range(6):
        x, y = -44 + 18.0 * i, -2.5 + 1.5 * (i % 2); roof.box("sheet", (x - 1.6, y - 1, 8.1), (x + 1.6, y + 1, 9.3)); roof.box("dark_steel", (x - 1.2, y + 1, 8.3), (x + 1.2, y + 1.03, 9.1)); roof.tube("dark_steel", (x - 0.6, y, 9.3), (x - 0.6, y, 9.42), 0.45, sides=14); roof.tube("dark_steel", (x + 0.7, y, 9.3), (x + 0.7, y, 9.42), 0.45, sides=14)
    rail(roof, "steel", (-61, 9.6, 7.98), (61, 9.6, 7.98), 42, 1.0, (1.0, 0.5), 0.02)

def tower():
    t, cab, top = Part("tower"), Part("tower_cab"), Part("tower_top")
    t.box("white_wall", (-2.5, -2.5, 0), (2.5, 2.5, 15.6), 2, "zZ"); t.box("plinth", (-2.56, -2.56, 0), (2.56, 2.56, 0.5), 3, "z")
    for k in range(4):
        z = 3.2 + 3.1 * k; t.box("dark_glass", (-0.55, 2.5, z), (0.55, 2.55, z + 1.5), 3, "y")
        t.box("steel", (-0.66, 2.5, z - 0.1), (0.66, 2.6, z), 3, "y"); t.box("sheet_dark", (-2.55, -0.9, z - 0.6), (-2.5, 0.9, z + 1.6), 3, "X")
    t.box("dark_steel", (-0.6, 2.5, 0.05), (0.5, 2.6, 2.15), 3, "y")
    top.box("white_steel", (-4.6, -4.6, 15.6), (4.6, 4.6, 16.0)); rail(top, "steel", (-4.5, 4.5, 16.0), (4.5, 4.5, 16.0), 8); rail(top, "steel", (-4.5, -4.5, 16.0), (4.5, -4.5, 16.0), 8)
    for x in (-4.5, 4.5): rail(top, "steel", (x, -4.5, 16.0), (x, 4.5, 16.0), 8)
    # the glass leans out, as a control room's does, against reflections
    f, g = 3.35, 3.75; z0, z1 = 16.9, 19.0
    c = lambda r, z: [(-r, -r, z), (r, -r, z), (r, r, z), (-r, r, z)]
    lo, hi = c(f, z0), c(g, z1)
    for k in range(4):
        a, b2, d, e = (np.array(q) for q in (lo[k], lo[(k + 1) % 4], hi[(k + 1) % 4], hi[k])); n = np.cross(b2 - a, e - a); n /= np.linalg.norm(n); m = 4
        for i in range(m):
            q = [a + (b2 - a) * i / m, a + (b2 - a) * (i + 1) / m, e + (d - e) * (i + 1) / m, e + (d - e) * i / m]; cab.tris("window", q, [n] * 4, [0, 1, 2, 0, 2, 3])
        for i in range(m + 1): top.tube("dark_steel", a + (b2 - a) * i / m, e + (d - e) * i / m, 0.05, sides=6, caps=False)
    top.box("white_wall", (-3.4, -3.4, 16.0), (3.4, 3.4, 16.9), 2, "z"); top.box("white_steel", (-4.5, -4.5, 19.0), (4.5, 4.5, 19.35)); top.box("sheet_dark", (-1.2, -1.6, 19.35), (1.0, 0.4, 20.5))
    top.tube("steel", (2.6, -2.6, 19.35), (2.6, -2.6, 25.0), 0.05, 0.03); top.tube("steel", (1.7, 2.6, 19.35), (1.7, 2.6, 22.0), 0.03)

def lattice(p, mat, a, b, w, h, bays, r=0.04, thin=0.02):
    """a box truss from a to b, w wide (across, level) and h high (or deep, for one that stands)"""
    a, b = np.asarray(a, float), np.asarray(b, float); d = (b - a) / np.linalg.norm(b - a)
    s = np.array([0, 1.0, 0]) if abs(d[1]) < 0.9 else np.array([1.0, 0, 0]); u = np.cross(d, s); u /= np.linalg.norm(u); s, u = s * w / 2, u * h / 2
    corner = [s + u, s - u, -s - u, -s + u]
    for q in corner: p.tube(mat, a + q, b + q, r, sides=8, cell=4)
    for i in range(bays):
        p0, p1 = a + (b - a) * i / bays, a + (b - a) * (i + 1) / bays
        for k in range(4):
            m, n = corner[k], corner[(k + 1) % 4]
            if i % 2: m, n = n, m
            p.tube(mat, p0 + m, p1 + n, thin, sides=5, cell=9, caps=False); p.tube(mat, p1 + corner[k], p1 + corner[(k + 1) % 4], thin, sides=5, cell=9, caps=False)

def gantry():
    g = Part("gantry")
    for x in (-10.4, 10.4):
        lattice(g, "steel", (x, 0, 0.06), (x, 0, 7.2), 0.55, 0.7, 9, 0.045, 0.02); g.box("steel", (x - 0.55, -0.5, 0), (x + 0.55, 0.5, 0.05)); g.box("concrete", (x - 0.8, -0.75, -0.4), (x + 0.8, 0.75, 0.02))
    lattice(g, "steel", (-10.75, 0, 6.55), (10.75, 0, 6.55), 0.55, 0.95, 20, 0.045, 0.02)
    g.path("cable", [(-10.7, 0.3, 0.3), (-10.7, 0.3, 6.1), (-2.6, 0.2, 6.12), (2.6, 0.2, 6.12)], 0.016, 5)

def poles():
    p = Part("light_pole")
    p.box("concrete", (-0.45, -0.45, -0.3), (0.45, 0.45, 0.12), skip="z"); p.tube("steel", (0, 0, 0.12), (0, 0, 17.6), 0.17, 0.085, sides=8, cell=9, caps=False); p.box("steel", (-0.09, 0.14, 0.7), (0.09, 0.19, 1.3))
    for z in (17.62, 18.38): p.box("steel", (-1.15, -0.05, z), (1.15, 0.05, z + 0.08))
    for x in (-1.0, 0, 1.0): p.box("steel", (x - 0.03, -0.05, 17.6), (x + 0.03, 0.02, 18.46), 3, "zZ")
    for x in (-0.62, 0.62):  # two lamps with the sky between them
        p.box("dark_steel", (x - 0.48, 0.18, 17.62), (x + 0.48, 0.50, 18.40))

def marshal():
    m = Part("marshal")  # a steel post on a stage, waist high boards, a canopy, a board of flags
    m.box("steel", (-1.1, -1.1, 0.12), (1.1, 1.1, 0.2))
    for x in (-1.06, 1.06):
        for y in (-1.06, 1.06): m.tube("steel", (x, y, 0), (x, y, 2.5), 0.03, sides=8)
    m.box("orange", (-1.08, 1.03, 0.25), (1.08, 1.07, 1.15)); m.box("orange", (-1.08, -1.07, 0.25), (0.2, -1.03, 2.0))
    for x in (-1.08, 1.04): m.box("orange", (x, -1.03, 0.25), (x + 0.04, 1.03, 1.15))
    m.prism("canvas", [(-1.25, 2.42), (1.25, 2.42), (1.25, 2.5), (0, 2.86), (-1.25, 2.5)], -1.25, 1.25)
    m.box("white_steel", (-0.75, 1.07, 0.45), (0.75, 1.10, 0.95), skip="y")
    m.tube("red", (0.8, -0.8, 0.2), (0.8, -0.8, 0.78), 0.085, sides=12); m.tube("black", (0.8, -0.8, 0.78), (0.8, -0.8, 0.9), 0.03)
    for i, c in enumerate(("yellow", "blue", "red", "green")): m.tube("white_steel", (-0.9 + 0.12 * i, -0.95, 0.25), (-0.9 + 0.14 * i, -0.98, 1.5), 0.012, sides=5); m.tube(c, (-0.9 + 0.13 * i, -0.965, 0.95), (-0.9 + 0.14 * i, -0.98, 1.48), 0.035, 0.05)

def truck():
    t, dark, stripe = Part("truck"), Part("truck_wheels"), Part("truck_stripe")
    # a tractor (over 5.45) and its trailer
    t.prism("van_white", [(5.45, 1.0), (7.80, 1.0), (7.90, 1.15), (7.92, 1.75), (7.86, 2.35), (7.55, 3.35), (7.35, 3.55), (6.9, 3.62), (5.45, 3.62)], -1.24, 1.24)
    t.prism("van_white", [(5.5, 3.62), (6.85, 3.62), (6.3, 3.95), (5.9, 4.1), (5.5, 4.12)], -1.1, 1.1); dark.prism("dark_steel", [(7.5, 0.32), (7.93, 0.32), (7.98, 0.5), (7.93, 1.0), (7.5, 1.0)], -1.24, 1.24)
    dark.prism("dark_glass", [(7.875, 2.42), (7.885, 2.42), (7.60, 3.31), (7.59, 3.31)], -1.14, 1.14)
    for w in (-1, 1):
        y = lambda d: sorted((1.24 * w, (1.24 + d) * w))
        a, b = y(0.026); dark.prism("dark_glass", [(6.55, 2.25), (7.72, 2.25), (7.42, 3.15), (6.55, 3.15)], a, b)
        a, b = y(0.03); t.box("chrome", (6.5, a, 1.75), (6.72, b, 1.8)); dark.box("black", (6.45, a, 1.05), (6.46, b, 3.3))
        a, b = y(0.30); dark.box("black", (7.55, a, 2.35), (7.66, b, 3.0)); dark.box("dark_steel", (4.55, *(sorted((0.75 * w, 1.2 * w))[:1]), 0.45), (5.3, sorted((0.75 * w, 1.2 * w))[1], 0.95))
        a, b = sorted((0.62 * w, 1.12 * w)); t.box("chrome", (7.96, a, 0.62), (7.985, b, 0.86), 3)
        a, b = sorted((1.255 * w, 1.284 * w))
        for x in (-7.98, 4.98): t.box("chrome", (x - 0.03, a, 0.98), (x + 0.03, b, 4.0), 4)
        for z in (0.93, 3.98): t.box("chrome", (-8.0, a, z), (5.0, b, z + 0.07), 4)
        for i in range(1, 8): dark.box("dark_steel", (-8 + 1.625 * i - 0.006, a - 0.004, 1.0), (-8 + 1.625 * i + 0.006, b - 0.02 if w > 0 else b, 3.98), 9)
        dark.box("black", (-3.6, *sorted((1.1 * w, 1.2 * w))[:1], 0.35), (2.0, sorted((1.1 * w, 1.2 * w))[1], 0.93), 4)
        for x in (6.95, 3.95, -4.2, -5.45, -6.7):
            r = 0.5; y0, y1 = sorted((0.93 * w, 1.21 * w)); dark.cyl_y("rubber", x, r, y0, y1, r, 20); y0, y1 = sorted((1.15 * w, 1.237 * w)); t.cyl_y("chrome", x, r, y0, y1, 0.29, 16); y0, y1 = sorted((1.2 * w, 1.265 * w)); t.cyl_y("chrome", x, r, y0, y1, 0.11, 12)
            ring = [(x + 0.58 * math.cos(q), 0.5 + 0.58 * math.sin(q)) for q in np.linspace(0.3, math.pi - 0.3, 9)]; dark.path("black", [(c[0], 1.1 * w, c[1]) for c in ring], 0.03, 5)
        y0, y1 = sorted((0.75 * w, 1.15 * w)); dark.box("lamp_red", (-8.05, y0, 0.98), (-8.0, y1, 1.12)); 
        stripe.quad("red", (-7.95 if w < 0 else 4.95, 1.284 * w, 1.0), (12.9 if w < 0 else -12.9, 0, 0), (0, 0, 0.9), 3)
        o = [(-7.95, 1.9), (4.95, 1.9), (4.95, 3.1), (1.5, 1.9)]; p = [(x, 1.284 * w, z) for x, z in o]; stripe.tris("red", p, [(0, w, 0)] * 4, [3, 1, 2] if w < 0 else [3, 2, 1])
    t.box("van_white", (-8.0, -1.255, 0.95), (5.0, 1.255, 4.05), 3); dark.box("dark_steel", (-7.8, -0.5, 0.65), (6.8, 0.5, 0.95), 4)
    for y in (-0.02, 0.02): t.tube("chrome", (-8.03, y * 12, 1.0), (-8.03, y * 12, 3.95), 0.02, sides=6)
    dark.box("black", (-7.98, -1.2, 0.35), (-7.9, 1.2, 0.5)); dark.box("black", (7.93, -0.55, 1.05), (7.95, 0.55, 1.6)); 
    for i in range(4): t.box("chrome", (7.94, -0.5, 1.12 + 0.12 * i), (7.96, 0.5, 1.15 + 0.12 * i))

def marquee():
    m = Part("marquee")  # a frame tent: the cloth hangs in a curve from the ridge pole to the eaves
    n = 10; half = 5.0
    for k in range(4):
        c, s = math.cos(k * math.pi / 2), math.sin(k * math.pi / 2); turn = lambda x, y, z: (x * c - y * s, x * s + y * c, z)
        P = []; h = lambda q: 2.55 + 2.6 * (1 - q) ** 1.55  # q: 0 at the pole, 1 at the eaves
        for j in range(n + 1):
            q = 0.02 + 0.98 * j / n
            for i in range(n + 1): u = -1 + 2 * i / n; P.append(turn(half * q, half * q * u, h(q) - 0.10 * (1 - u * u) * q * (1 - q) * 2))
        g = np.array(P).reshape(n + 1, n + 1, 3); N = np.cross(np.gradient(g, axis=1), np.gradient(g, axis=0)); N /= np.linalg.norm(N, axis=2, keepdims=True); N *= np.where(N[..., 2:] < 0, -1, 1)
        idx = []
        for j in range(n):
            for i in range(n): a = j * (n + 1) + i; idx += [a, a + n + 1, a + n + 2, a, a + n + 2, a + 1]
        m.tris("canvas", g.reshape(-1, 3), N.reshape(-1, 3), idx)
        a, b = np.array(turn(half, -half, 2.25)), np.array(turn(half, half, 2.25)); m.quad("canvas", a, b - a, (0, 0, 0.32), 1.5)  # the valance
        pole = turn(half - 0.05, -half + 0.05, 0); m.tube("steel", pole, (pole[0], pole[1], 2.5), 0.035, sides=8)
        if k != 1:  # walls on three sides, in panels that belly a little
            for i in range(4):
                y0 = -half + 2.5 * i
                for j in range(5):
                    f = lambda q: 0.07 * math.sin(math.pi * q); q0, q1 = j / 5, (j + 1) / 5
                    a, b = np.array(turn(half - 0.06 + f(q0), y0 + 2.5 * q0, 0.02)), np.array(turn(half - 0.06 + f(q1), y0 + 2.5 * q1, 0.02)); m.quad("canvas", a, b - a, (0, 0, 2.4), 1.3); m.quad("canvas", b - np.array(turn(0.01, 0, 0)), a - b, (0, 0, 2.4), 1.3)

def write(out):
    blob = bytearray(); used = [n for n in MATS if any(n in p for p in PARTS.values())]
    g = {"asset": {"version": "2.0", "generator": "make_buildings.py"}, "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "accessors": [], "bufferViews": [],
         "materials": [{"name": MATS[n][0], "pbrMetallicRoughness": {"baseColorFactor": [*lin(MATS[n][1]), 1], "metallicFactor": MATS[n][2], "roughnessFactor": MATS[n][3]}} for n in used]}
    def put(a, comp, kind, target):
        while len(blob) % 4: blob.append(0)
        g["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes, "target": target}); acc = {"bufferView": len(g["bufferViews"]) - 1, "componentType": comp, "count": len(a), "type": kind}
        if kind == "VEC3": acc.update(min=[float(x) for x in a.min(0)], max=[float(x) for x in a.max(0)])
        blob.extend(a.tobytes()); g["accessors"].append(acc); return len(g["accessors"]) - 1
    yup = lambda a: np.stack([a[:, 0], a[:, 2], -a[:, 1]], 1).astype("<f4")
    for name, mats in PARTS.items():
        prims = []; count = 0
        for m, (P, N, I) in mats.items():
            p, n, i = np.concatenate(P), np.concatenate(N), np.concatenate(I); n = n / np.linalg.norm(n, axis=1, keepdims=True); count += len(i) // 3
            t = p[i.reshape(-1, 3)]; f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); bad = np.einsum("ij,ij->i", f, n[i.reshape(-1, 3)].sum(1)) < 0
            assert not bad.any(), f"{name}/{m}: {bad.sum()} faces wound the wrong way"
            prims.append({"attributes": {"POSITION": put(yup(p), 5126, "VEC3", 34962), "NORMAL": put(yup(n), 5126, "VEC3", 34962)}, "indices": put(i.astype("<u4"), 5125, "SCALAR", 34963), "material": used.index(m)})
        g["meshes"].append({"primitives": prims}); g["nodes"].append({"mesh": len(g["meshes"]) - 1, "name": name}); g["scenes"][0]["nodes"].append(len(g["nodes"]) - 1); print(f"{name:14s} {count:6d} triangles")
    while len(blob) % 4: blob.append(0)
    g["buffers"] = [{"byteLength": len(blob)}]; j = json.dumps(g, separators=(",", ":")).encode(); j += b" " * (-len(j) % 4)
    with open(out, "wb") as o: o.write(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(blob)) + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    print(out, os.path.getsize(out) // 1024, "KB")

if __name__ == "__main__":
    for f in (stand, pits, tower, gantry, poles, marshal, truck, marquee): f()
    write(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "buildings.glb"))
