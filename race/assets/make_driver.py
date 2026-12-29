#!/usr/bin/env python3
"""Makes driver.glb: the person at the wheel of every car (race/sim/DriverPose.h puts the parts in their places).

Usage: race/assets/make_driver.py [OUT.glb]      (some 10 s)

Limbs and cloth are rounded shapes that run into each other, which the cars' solid modeller makes with hard creases: so each part is
a distance field here (capsules joined smoothly, folds added), and its surface is taken off that on a grid.

Frames: x ahead, y left, z up, metres.
  driver_head, driver_body   from the eye
  driver_upper, driver_fore  a joint at the origin, the next one down -z
  driver_hand_l, driver_hand_r  from the steering wheel's rim where it is held: z along the rim (up), +y (left hand) outwards
The hand on the rim is grip.py's. Lengths are a 1.75 m person's: segments as shares of the height, Drillis and Contini's (Winter, Biomechanics and Motor Control of
Human Movement, table 4.1): upper arm 0.186, forearm 0.146. The thicknesses over a suit and gloves, the folds and the colours are priors.
"""
import json
import os
import struct
import sys

import numpy as np

UPPER, FORE = 0.186 * 1.75, 0.146 * 1.75
RIM = 0.0172

MATS = {  # name (which picks the shader's surface), colour (linear), metal, rough
    "suit": ("headliner", (0.034, 0.042, 0.066), 0.0, 0.85),
    "panel": ("headliner", (0.55, 0.55, 0.53), 0.0, 0.85),
    "belt": ("headliner", (0.42, 0.030, 0.025), 0.0, 0.70),
    "hood": ("headliner", (0.60, 0.59, 0.56), 0.0, 0.90),
    "glove": ("seat", (0.022, 0.022, 0.024), 0.0, 0.62),
    "gloveback": ("headliner", (0.34, 0.030, 0.028), 0.0, 0.80),
    "shell": ("lacquer", (0.72, 0.72, 0.70), 0.0, 0.12),
    "band": ("lacquer", (0.035, 0.080, 0.30), 0.0, 0.12),
    "visor": ("lacquer", (0.010, 0.011, 0.014), 0.0, 0.05),
    "boot": ("seat", (0.025, 0.025, 0.027), 0.0, 0.60),
    "buckle": ("steel", (0.45, 0.45, 0.46), 0.9, 0.35),
}


def capsule(p, a, b, ra, rb=None):
    rb = ra if rb is None else rb
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    t = np.clip(((p - a) @ d) / (d @ d), 0, 1)
    return np.linalg.norm(p - a - t[..., None] * d, axis=-1) - (ra + (rb - ra) * t)


def join(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def carve(a, b, k):  # a without b
    return -join(-a, b, k)


def ellipsoid(p, c, r):
    q = (p - np.asarray(c)) / np.asarray(r)
    n = np.linalg.norm(q, axis=-1)
    g = np.linalg.norm(q / np.asarray(r), axis=-1)
    return n * (n - 1) / np.maximum(g, 1e-6)


_rng = np.random.default_rng(7)
_waves = [(_rng.normal(size=3), _rng.uniform(0, 6.28)) for _ in range(24)]


def folds(p, along, size, n=9, seed=0):
    """Creases: ridges some `size` m apart, mostly across `along`; about -1 to 1."""
    along = np.asarray(along, float) / np.linalg.norm(along)
    out = 0
    for i in range(n):
        d, ph = _waves[(i + seed) % len(_waves)]
        d = d / np.linalg.norm(d)
        d = along * (0.85 if i % 2 else -0.85) + d * 0.62
        bent = 0.9 * np.sin(p @ _waves[(i * 7 + 1 + seed) % 24][0] * 21 + ph)  # (no crease runs straight)
        s = np.sin(p @ d * (3.1416 / size) * (0.7 + 0.1 * i) + ph + bent)
        out = out + (1 - 2 * np.sqrt(s * s + 0.02)) * (0.5 + 0.5 * np.sin(p @ _waves[(i * 5 + 3 + seed) % 24][0] * 14 + ph * 2))
    return out / n * 2.2


def fore(p):
    d = capsule(p, (0, 0, 0), (0, 0, -0.08), 0.048, 0.050)
    d = join(d, capsule(p, (0, 0, -0.08), (0, 0, -FORE - 0.01), 0.050, 0.0295), 0.02)
    # the glove's cuff goes over the sleeve
    cuff = capsule(p, (0, 0, -FORE + 0.040), (0, 0, -FORE + 0.004), 0.0345, 0.0310) - 0.0009 * folds(p, (0.2, 0.3, 1), 0.040, seed=9)
    cuff = np.maximum(cuff, p[..., 2] + FORE - 0.058)
    near = np.exp(-((p[..., 2] + 0.02) / 0.09) ** 2) + 0.5 * np.exp(-((p[..., 2] + FORE - 0.03) / 0.04) ** 2)
    d = d - (0.0019 + 0.0032 * near) * folds(p, (0.25, 0, 1), 0.060) - 0.0024 * folds(p, (0.8, 0.5, 0.6), 0.16, seed=14)
    return join(d, cuff, 0.002)


def fore_mat(p):
    up = p[..., 2] + FORE
    return np.where(np.abs(up - 0.022) < 0.0085, "panel", np.where(up < 0.0585, "glove", "suit"))


def upper(p):
    d = join(capsule(p, (0, 0, 0), (0, 0, -0.16), 0.070, 0.061), capsule(p, (0, 0, -0.16), (0, 0, -UPPER), 0.061, 0.053), 0.02)
    near = np.exp(-((p[..., 2] + UPPER) / 0.09) ** 2)
    return d - (0.0026 + 0.0042 * near) * folds(p, (0.3, 0.1, 1), 0.085, seed=5)


def upper_mat(p):
    return np.where(np.abs(p[..., 2] + 0.115) < 0.016, "panel", "suit")


# The left hand on the rim, as the owner described and marked it (2026-12-27): the palm rests against the wheel, and the rim crosses the
# hand on a diagonal, from the index finger's last joint to the little finger's knuckle; the fingers keep a relaxed hand's curve, and the
# thumb closes the grip. grip.py solved it and printed these: the hand's own axes (u along it to the knuckles, r to the thumb's side,
# v out of the palm), each finger's joints from the index on, the thumb's from its root.
_U, _R, _V, _O = (np.array(q) for q in ((0.6784, 0.4701, 0.5646), (-0.6302, -0.0228, 0.7761), (0.3778, -0.8823, 0.2808), (-0.0167, 0.0291, -0.0277)))
PATHS = [[(-0.0375, 0.0283, -0.0021), (-0.0014, 0.0293, 0.0264), (0.0165, 0.0165, 0.0402), (0.0259, 0.0016, 0.0473)],
         [(-0.0214, 0.0338, -0.0172), (0.0175, 0.0280, 0.0136), (0.0273, 0.0006, 0.0208), (0.0238, -0.0189, 0.0176)],
         [(-0.0107, 0.0311, -0.0367), (0.0254, 0.0195, -0.0106), (0.0258, -0.0085, -0.0100), (0.0153, -0.0238, -0.0174)],
         [(-0.0022, 0.0238, -0.0567), (0.0260, 0.0091, -0.0379), (0.0244, -0.0119, -0.0380), (0.0156, -0.0255, -0.0431)]]
THUMB = [(-0.0653, -0.0129, -0.0478), (-0.0279, -0.0170, -0.0213), (-0.0095, -0.0285, 0.0049), (-0.0010, -0.0296, 0.0305)]
THICK = (0.0112, 0.0116, 0.0110, 0.0098)  # the fingers, gloved


def at(u, r, v):
    return _O + u * _U + r * _R + v * _V


WRIST = at(-0.088, 0.000, 0.002)  # from the rim (DriverPose.h has it too)


def hand(p):
    d = None
    for path, r in zip(np.array(PATHS), THICK):
        f = None
        for i in range(3):
            c = capsule(p, path[i], path[i + 1], r * (1.06 - 0.05 * i), r * (1.01 - 0.05 * i))
            f = c if f is None else join(f, c, 0.006)
        # a glove's creases over the joints
        for q in path[1:3]:
            f = f + 0.0004 * np.exp(-((np.linalg.norm(p - q, axis=-1) - r) / 0.004) ** 2) * np.cos(np.linalg.norm(p - q, axis=-1) * 900)
        d = f if d is None else join(d, f, 0.0022)
    back = None
    for k, path in enumerate(np.array(PATHS)):
        c = capsule(p, path[0] - 0.002 * _U + 0.001 * _V, at(-0.080, 0.014 - 0.0095 * k, 0.001), 0.0128, 0.0170)
        back = c if back is None else join(back, c, 0.012)
    d = join(d, back, 0.007)
    # the thumb (the owner's marks, 2026-12-27): its root bone comes forward and inwards, so that the ball of it rests on the rim's near
    # face; then it bends gently round the rim's inner side, its tip almost at the middle finger's last joint
    root, knuckle, joint, tip = np.array(THUMB)
    d = join(d, capsule(p, root, knuckle, 0.0205, 0.0165), 0.014)
    d = join(d, capsule(p, 0.6 * knuckle + 0.4 * root - 0.004 * _V, at(-0.016, 0.026, 0.005), 0.0125, 0.0110), 0.014)  # the web to the index finger
    d = join(d, capsule(p, knuckle, joint, 0.0152, 0.0128), 0.009)
    d = join(d, capsule(p, joint, tip, 0.0126, 0.0108), 0.005)
    d = join(d, capsule(p, at(-0.070, -0.016, 0.009), at(-0.030, -0.028, 0.010), 0.0170, 0.0140), 0.012)  # the heel
    d = join(d, np.linalg.norm(p - WRIST, axis=-1) - 0.0305, 0.010)
    d = d - 0.0010 * folds(p, (1, 0.3, 0.2), 0.040, seed=9)
    round_ = np.hypot(p[..., 1] + 0.18, p[..., 2]) - 0.18  # (the rim curves away)
    return np.maximum(d, -(np.hypot(p[..., 0], round_) - RIM))


def hand_mat(p):
    m = np.full(p.shape[:-1], "glove", object)
    q = p - _O
    u, r, v = q @ _U, q @ _R, q @ _V
    m[(v < -0.0055) & (u > -0.062) & (u < -0.004) & (np.abs(r) < 0.034)] = "gloveback"
    return m



def body(p):
    s = p * np.array([1, 0.70, 1])
    d = capsule(s, (-0.075, 0, -0.335), (-0.005, 0, -0.62), 0.118, 0.118) / 0.9
    y = np.abs(p[..., 1])
    m = np.stack([p[..., 0], y, p[..., 2]], -1)
    d = join(d, capsule(m, (-0.080, 0.03, -0.215), (-0.050, 0.185, -0.240), 0.070, 0.071), 0.05)
    d = d - 0.0045 * folds(p, (0.3, 0.2, 1), 0.13, seed=3)
    # the belts lie on it
    lap = np.abs(p[..., 2] + 0.600 + 0.10 * y) < 0.024
    chest = (np.abs(y - 0.070 - 0.10 * np.maximum(p[..., 2] + 0.30, 0)) < 0.026) & (p[..., 2] > -0.585)
    d = d - np.where((chest | lap) & (p[..., 0] > -0.12), 0.0045, 0)
    d = join(d, capsule(p, (0.112, 0, -0.565), (0.118, 0, -0.565), 0.032), 0.004)
    legs = join(capsule(m, (0.02, 0.085, -0.655), (0.41, 0.135, -0.585), 0.092, 0.068), capsule(m, (0.41, 0.135, -0.585), (0.68, 0.105, -0.85), 0.066, 0.050), 0.03)
    legs = legs - 0.0055 * folds(p, (1, 0, 0.1), 0.12, seed=12)
    legs = join(legs, capsule(m, (0.68, 0.105, -0.87), (0.80, 0.105, -0.79), 0.044, 0.038), 0.02)
    d = join(d, legs, 0.04)
    return join(d, capsule(p, (-0.100, 0, -0.20), (-0.092, 0, -0.08), 0.060), 0.03)


def body_mat(p):
    y = np.abs(p[..., 1])
    m = np.full(p.shape[:-1], "suit", object)
    on = p[..., 0] > -0.12
    m[on & (p[..., 0] < 0.17) & (np.abs(p[..., 2] + 0.600 + 0.10 * y) < 0.022)] = "belt"
    m[on & (p[..., 0] < 0.17) & (np.abs(y - 0.070 - 0.10 * np.maximum(p[..., 2] + 0.30, 0)) < 0.024) & (p[..., 2] > -0.585)] = "belt"
    m[np.linalg.norm(p - np.array([0.118, 0, -0.565]), axis=-1) < 0.037] = "buckle"
    m[(p[..., 2] > -0.165) & (y < 0.08)] = "hood"
    m[(p[..., 0] > 0.64)] = "boot"
    return m


def visor_at(p):
    x, y, z = p[..., 0], np.abs(p[..., 1]), p[..., 2]
    a = np.arctan2(y, x + 0.11)
    return np.maximum(np.maximum(z - (0.052 - 0.010 * a), -0.040 + 0.008 * a - z), (a - 1.38) * 0.12)


def head(p):
    d = ellipsoid(p, (-0.098, 0, 0.018), (0.150, 0.124, 0.142))
    d = join(d, ellipsoid(p, (-0.018, 0, -0.060), (0.092, 0.088, 0.066)), 0.045)
    d = join(d, np.maximum(capsule(p, (-0.10, 0, -0.03), (-0.10, 0, -0.10), 0.118, 0.108), -p[..., 2] - 0.125), 0.03)
    # the visor stands proud; a vent in the chin bar
    v = visor_at(p)
    d = d - 0.0030 * np.clip(0.5 - v / 0.010, 0, 1)
    d = carve(d, capsule(p, (0.077, -0.028, -0.080), (0.077, 0.028, -0.080), 0.0075), 0.003)
    return carve(d, capsule(p, (-0.10, 0, -0.20), (-0.10, 0, -0.06), 0.085), 0.008)


def head_mat(p):
    m = np.full(p.shape[:-1], "shell", object)
    y, z = np.abs(p[..., 1]), p[..., 2]
    m[(y < 0.030) & (z > 0.05)] = "band"
    m[(np.abs(z + 0.072 + 0.25 * (p[..., 0] + 0.10)) < 0.014)] = "band"
    m[visor_at(p) < 0.0022] = "boot"  # (its seal)
    m[visor_at(p) < 0] = "visor"
    m[(np.linalg.norm((p - np.array([0.077, 0, -0.080])) * np.array([1, 0.25, 1]), axis=-1) < 0.011)] = "visor"
    m[np.hypot(p[..., 0] + 0.10, p[..., 1]) < 0.088 * (z < -0.05)] = "visor"
    return m


def grad(f, p, h):
    g = np.empty_like(p)
    for i in range(3):
        e = np.zeros(3); e[i] = h
        g[:, i] = f(p + e) - f(p - e)
    return g / (2 * h)


def surface(f, lo, hi, h):
    """Surface nets: a point in each cell the surface passes through, drawn on to it; a square over each edge that crosses it."""
    ax = [np.arange(a, b + h, h) for a, b in zip(lo, hi)]
    n = [len(a) for a in ax]
    v = np.empty(n)
    Y, Z = np.meshgrid(ax[1], ax[2], indexing="ij")
    for i, x in enumerate(ax[0]):
        v[i] = f(np.stack([np.full_like(Y, x), Y, Z], -1))
    inside = v < 0
    assert not (inside[0].any() or inside[-1].any() or inside[:, 0].any() or inside[:, -1].any() or inside[:, :, 0].any() or inside[:, :, -1].any()), "the box is too small"
    cnt = np.zeros([k - 1 for k in n], int)
    for a in (0, 1):
        for b in (0, 1):
            for c in (0, 1):
                cnt += inside[a:n[0] - 1 + a, b:n[1] - 1 + b, c:n[2] - 1 + c]
    cells = np.argwhere((cnt > 0) & (cnt < 8))
    idx = np.full(cnt.shape, -1)
    idx[tuple(cells.T)] = np.arange(len(cells))
    p = np.array(lo) + (cells + 0.5) * h
    mid = p.copy()
    for _ in range(6):
        g = grad(f, p, h * 0.25)
        step = f(p)[:, None] * g / np.maximum((g * g).sum(1), 0.05)[:, None]
        p = np.clip(p - step, mid - 0.75 * h, mid + 0.75 * h)
    tris = []
    for a in range(3):
        b, c = (a + 1) % 3, (a + 2) % 3
        s = [slice(None)] * 3; t = [slice(None)] * 3
        s[a] = slice(0, -1); t[a] = slice(1, None)
        A, B = inside[tuple(s)], inside[tuple(t)]
        e = np.argwhere(A != B)
        e = e[(e[:, b] > 0) & (e[:, c] > 0)]
        out = A[tuple(e.T)]
        q = []
        for db, dc in ((1, 1), (0, 1), (0, 0), (1, 0)):
            k = e.copy(); k[:, b] -= db; k[:, c] -= dc
            q.append(idx[tuple(k.T)])
        q = np.stack(q, 1)
        q[~out] = q[~out][:, ::-1]
        tris += [q[:, [0, 1, 2]], q[:, [0, 2, 3]]]
    tris = np.concatenate(tris)
    g = grad(f, p, h * 0.35)
    return p, g / np.maximum(np.linalg.norm(g, axis=1), 1e-9)[:, None], tris


def sharpen(p, n, t, mat, levels=2):
    """Where a triangle's corners are not all one colour, splits it in four, and again: so the colours part along a clean line."""
    done = []
    for k in range(levels):
        c = np.stack([mat(p[t[:, i]]) for i in range(3)] + [mat(p[t].mean(1))])
        mixed = (c != c[0]).any(0)
        done.append(t[~mixed])
        t = t[mixed]
        if not len(t):
            break
        new = []
        for i in range(3):
            a, b = t[:, i], t[:, (i + 1) % 3]
            new.append(len(p) + np.arange(len(t)))
            p = np.concatenate([p, (p[a] + p[b]) / 2])
            m = n[a] + n[b]
            n = np.concatenate([n, m / np.maximum(np.linalg.norm(m, axis=1), 1e-9)[:, None]])
        ab, bc, ca = new
        t = np.concatenate([np.stack(q, 1) for q in ((t[:, 0], ab, ca), (ab, t[:, 1], bc), (ca, bc, t[:, 2]), (ab, bc, ca))])
    if len(t):
        # the last of them are cut along the line itself, found by halving each edge that crosses it
        c = np.stack([mat(p[t[:, i]]) for i in range(3)], 1)
        lone = np.where(c[:, 1] == c[:, 2], 0, np.where(c[:, 0] == c[:, 2], 1, 2))
        two = ((c[:, 0] == c[:, 1]) | (c[:, 1] == c[:, 2]) | (c[:, 0] == c[:, 2])) & ~((c[:, 0] == c[:, 1]) & (c[:, 1] == c[:, 2]))
        done.append(t[~two])
        t, lone = t[two], lone[two]
        r = np.arange(len(t))
        a, b, d = (t[r, (lone + k) % 3] for k in range(3))

        def cut(i, j):
            i, j = np.minimum(i, j), np.maximum(i, j)  # (both triangles at an edge find the same place)
            lo, hi, first = np.zeros(len(i)), np.ones(len(i)), mat(p[i])
            for _ in range(10):
                m = (lo + hi) / 2
                same = mat(p[i] + (p[j] - p[i]) * m[:, None]) == first
                lo, hi = np.where(same, m, lo), np.where(same, hi, m)
            m = ((lo + hi) / 2)[:, None]
            q = n[i] + (n[j] - n[i]) * m
            return p[i] + (p[j] - p[i]) * m, q / np.maximum(np.linalg.norm(q, axis=1), 1e-9)[:, None]

        (p1, n1), (p2, n2) = cut(a, b), cut(a, d)
        i1 = len(p) + r; i2 = i1 + len(t)
        p, n = np.concatenate([p, p1, p2]), np.concatenate([n, n1, n2])
        t = np.concatenate([np.stack(q, 1) for q in ((a, i1, i2), (i1, b, d), (i1, d, i2))])
    return p, n, np.concatenate(done + [t])


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "driver.glb")
    parts = [("driver_head", head, head_mat, (-0.27, -0.15, -0.15), (0.10, 0.15, 0.19), 0.0065),
             ("driver_body", body, body_mat, (-0.24, -0.30, -0.98), (0.90, 0.30, -0.02), 0.0120),
             ("driver_upper", upper, upper_mat, (-0.09, -0.09, -UPPER - 0.08), (0.09, 0.09, 0.09), 0.0065),
             ("driver_fore", fore, fore_mat, (-0.08, -0.08, -FORE - 0.07), (0.08, 0.08, 0.08), 0.0055),
             ("driver_hand_l", hand, hand_mat, (-0.150, -0.055, -0.145), (0.075, 0.105, 0.115), 0.0028)]
    binary = bytearray()
    js = {"asset": {"version": "2.0", "generator": "make_driver.py"}, "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [],
          "materials": [{"name": n, "pbrMetallicRoughness": {"baseColorFactor": [*c, 1], "metallicFactor": m, "roughnessFactor": r}} for n, c, m, r in MATS.values()],
          "accessors": [], "bufferViews": []}

    def put(a, kind, comp, target):
        a = np.ascontiguousarray(a)
        js["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": a.nbytes, "target": target})
        binary.extend(a.tobytes())
        acc = {"bufferView": len(js["bufferViews"]) - 1, "componentType": comp, "count": len(a) if kind == "VEC3" else a.size, "type": kind}
        if kind == "VEC3" and target == 34962:
            acc["min"], acc["max"] = a.min(0).tolist(), a.max(0).tolist()
        js["accessors"].append(acc)
        return len(js["accessors"]) - 1

    def add(name, p, n, t, m):
        prims = []
        turn = lambda a: np.stack([a[:, 0], a[:, 2], -a[:, 1]], 1).astype("<f4")  # (glTF: y up)
        for k, key in enumerate(MATS):
            tk = t[m == key]
            if not len(tk):
                continue
            used, inv = np.unique(tk, return_inverse=True)
            prims.append({"attributes": {"POSITION": put(turn(p[used]), "VEC3", 5126, 34962), "NORMAL": put(turn(n[used]), "VEC3", 5126, 34962)},
                          "indices": put(inv.reshape(-1).astype("<u4"), "SCALAR", 5125, 34963), "material": k})
        js["meshes"].append({"name": name, "primitives": prims})
        js["nodes"].append({"name": name, "mesh": len(js["meshes"]) - 1})
        js["scenes"][0]["nodes"].append(len(js["nodes"]) - 1)
        print(f"{name}: {len(t)} triangles")

    flip = np.array([1, -1, 1])
    for coarse in (False, True):  # (from a few metres off, and for shadows: "..._far")
        for name, f, mat, lo, hi, h in parts:
            if coarse:
                h *= 2.6
                lo, hi = np.array(lo) - h, np.array(hi) + h
            p, n, t = sharpen(*surface(f, lo, hi, h), mat, 1)
            m = mat(p[t].mean(1))
            end = "_far" if coarse else ""
            add(name + end, p, n, t, m)
            if name == "driver_hand_l":
                add("driver_hand_r" + end, p * flip, n * flip, t[:, ::-1], m)
    js["buffers"] = [{"byteLength": len(binary)}]
    j = json.dumps(js, separators=(",", ":")).encode()
    j += b" " * (-len(j) % 4)
    binary.extend(b"\0" * (-len(binary) % 4))
    with open(out, "wb") as o:
        o.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(binary)))
        o.write(struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(binary), 0x004E4942) + bytes(binary))
    print(out, os.path.getsize(out) // 1024, "KB")


if __name__ == "__main__":
    print("kWrist", WRIST.round(4), "kHandWay", _U.round(4))
    main()
