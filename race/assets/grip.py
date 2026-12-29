#!/usr/bin/env python3
"""Solves how the driver's left hand lies on the steering wheel's rim, for make_driver.py (which holds what this prints).

Usage: race/assets/grip.py      (some seconds; needs scipy)

A relaxed hand's own curve is the start: every joint wants to be bent about as much as in a hand that hangs or holds something lightly. The
hand's place, its turn, each joint's bend and the thumb are then found together so that flesh lies on the rim, pressed in by PRESS,
none goes through it, and the rim crosses the hand from the index finger's last joint to the little finger's knuckle (the owner's words).
"""
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

RIM, WHEEL = 0.0172, 0.180  # the rim's own radius, the wheel's to its middle
PRESS = 0.0022              # m of flesh and glove pressed flat (a prior)
# (u to the knuckles, r to the thumb's side, v out of the palm): knuckle, bones, thickness. As make_driver.py's
FINGERS = [((0.000, 0.0330, 0.000), (0.046, 0.026, 0.019), 0.0112), ((0.005, 0.0110, -0.003), (0.050, 0.030, 0.020), 0.0116),
           ((0.000, -0.0108, -0.002), (0.046, 0.028, 0.020), 0.0110), ((-0.009, -0.0315, 0.002), (0.037, 0.021, 0.017), 0.0098)]
# degrees at the knuckle, the middle joint and the last, of a hand at rest round something (priors: fingers bend more towards the little one)
REST = np.radians([[34, 42, 24], [42, 48, 27], [48, 52, 29], [52, 52, 30]])
THUMB = (0.046, 0.034, 0.027)
THUMB_R = (0.0170, 0.0142, 0.0116)
ROOT = np.array([-0.064, 0.016, 0.013])
# which way the forearm comes, seen from the rim where it is held: it rises 50 degrees, the wheel leans 20, the hold is 18 above level (DriverPose.h)
FOREARM = np.array([0.34, 0.24, 0.91]) / np.linalg.norm([0.34, 0.24, 0.91])
SLANT0, ROLL0 = np.radians(43.0), np.radians(20.0)


def axes(turn):
    e, z = np.array([np.cos(ROLL0), np.sin(ROLL0), 0]), np.array([0, 0, 1.0])
    a = np.stack([np.cos(SLANT0) * e + np.sin(SLANT0) * z, -np.sin(SLANT0) * e + np.cos(SLANT0) * z, np.array([np.sin(ROLL0), -np.cos(ROLL0), 0])])
    return Rotation.from_rotvec(turn).apply(a)


def off(p):  # from the rim's middle line
    return np.hypot(p[..., 0], np.hypot(p[..., 1] + WHEEL, p[..., 2]) - WHEEL)


def joints(x):
    U, R, V = axes(x[:3])
    O = x[3:6]
    out = []
    for k, (kn, bones, r) in enumerate(FINGERS):
        q, a = O + kn[0] * U + kn[1] * R + kn[2] * V, 0.0
        side = x[18 + k]
        u = np.cos(side) * U + np.sin(side) * R
        path = [q]
        for b, bend in zip(bones, x[6 + 3 * k:9 + 3 * k]):
            a += bend
            q = q + b * (np.cos(a) * u + np.sin(a) * V)
            path.append(q)
        out.append(np.array(path))
    thumb = [O + ROOT[0] * U + ROOT[1] * R + ROOT[2] * V]
    for i, b in enumerate(THUMB):
        t, f = x[22 + 2 * i:24 + 2 * i]
        thumb.append(thumb[-1] + b * np.array([np.cos(f) * np.cos(t), np.cos(f) * np.sin(t), np.sin(f)]))
    return (U, R, V, O), out, np.array(thumb)


T = np.linspace(0, 1, 13)[:, None]


def cost(x):
    (U, R, V, O), fingers, th = joints(x)
    c = [x[:3] / np.radians(40), [np.arccos(np.clip(U @ FOREARM, -1, 1)) / np.radians(7)]]
    mm = 0.001
    for k, (kn, bones, r) in enumerate(FINGERS):
        c.append((x[6 + 3 * k:9 + 3 * k] - REST[k]) / np.radians(6.5 if k == 0 else 11))  # (the index finger: held straight it looked stiff)
        c.append([(x[18 + k] - np.radians((3, 0, -3, -7)[k])) / np.radians(4)])
        p = fingers[k]
        for i in range(3):
            gap = off(p[i] + T * (p[i + 1] - p[i])) - (RIM + r * (1.03 - 0.05 * i) - PRESS)
            low = gap.min()
            c.append(np.minimum(gap, 0) / (0.5 * mm))
            c.append([low / ((3.0 if i == 0 else 1.0) * mm)])
            if i:
                c.append([gap.mean() / (4 * mm)])  # (along it, not at one point)
        palm = O + (kn[0] - 0.012 - 0.05 * T) * U + kn[1] * R + (kn[2] + 0.001) * V
        c.append(np.minimum(off(palm) - (RIM + 0.0140 - PRESS), 0) / (0.5 * mm))
    c.append([(off(fingers[0][2]) - (RIM + 0.0095)) / (1.5 * mm), (off(fingers[3][0]) - (RIM + 0.0115)) / (1.5 * mm)])  # the diagonal
    for i in range(3):
        gap = off(th[i] + T * (th[i + 1] - th[i])) - (RIM + THUMB_R[i] - PRESS)
        c.append(np.minimum(gap, 0) / (0.5 * mm))
        c.append([gap.min() / (1.0 * mm)] if i else [(off(th[1]) - (RIM + THUMB_R[0] - PRESS)) / (1.0 * mm)])
    d = [(b - a) / np.linalg.norm(b - a) for a, b in zip(th, th[1:])]
    for a, b, want in ((d[0], d[1], 24), (d[1], d[2], 24)):
        c.append([(np.arccos(np.clip(a @ b, -1, 1)) - np.radians(want)) / np.radians(8)])
    c.append([(np.linalg.norm(th[3] - fingers[1][3]) - 0.030) / (5 * mm)])
    inner = lambda q: np.hypot(q[1] + WHEEL, q[2]) - WHEEL
    c.append([max(inner(th[3]) + 0.024, 0) / (2 * mm), max(inner(th[2]) + 0.012, 0) / (2 * mm), max(inner(th[1]), 0) / (3 * mm)])  # round the inner side
    c.append([(fingers[1][1][2] - 0.012) / (4 * mm)])  # (where on the rim)
    return np.concatenate([np.ravel(q) for q in c])


def solve():
    best = None
    rng = np.random.default_rng(3)
    for k in range(12):
        x = np.zeros(28)
        U, R, V = axes(x[:3])
        x[3:6] = np.array([0, 0, -0.043]) - (-0.018 * U - 0.033 * R + 0.036 * V)
        x[6:18] = REST.ravel()
        x[22:28] = [np.radians(-15), np.radians(45), np.radians(-40), np.radians(35), np.radians(-10), np.radians(30)]
        x += rng.normal(size=28) * (0.0 if k == 0 else 1.0) * np.r_[np.full(3, 0.15), np.full(3, 0.006), np.full(12, 0.2), np.full(4, 0.03), np.full(6, 0.35)]
        s = least_squares(cost, x, method="trf", x_scale=np.r_[np.full(3, 0.1), np.full(3, 0.005), np.full(12, 0.2), np.full(4, 0.05), np.full(6, 0.3)], max_nfev=250)
        if best is None or s.cost < best.cost:
            best = s
    return best


if __name__ == "__main__":
    s = solve()
    (U, R, V, O), fingers, th = joints(s.x)
    f = lambda a: "(" + ", ".join(f"{v:.4f}" for v in a) + ")"
    print("# cost %.1f" % s.cost)
    print(f"_U, _R, _V, _O = (np.array(q) for q in ({f(U)}, {f(R)}, {f(V)}, {f(O)}))")
    print("PATHS = [" + ",\n         ".join("[" + ", ".join(f(q) for q in p) + "]" for p in fingers) + "]")
    print("THUMB = [" + ", ".join(f(q) for q in th) + "]")
    for k, p in enumerate(fingers):
        gaps = [1000 * ((off(p[i] + T * (p[i + 1] - p[i]))).min() - RIM - FINGERS[k][2] * (1.03 - 0.05 * i)) for i in range(3)]
        print("#", ("index", "middle", "ring", "little")[k], "bends", np.degrees(s.x[6 + 3 * k:9 + 3 * k]).round(), "clear of the rim, mm", np.round(gaps, 1), "last joint", (1000 * off(p[2])).round(1))
    d = [(b - a) / np.linalg.norm(b - a) for a, b in zip(th, th[1:])]
    print("# thumb bends", [round(float(np.degrees(np.arccos(a @ b)))) for a, b in zip(d, d[1:])], "clear", [round(float(1000 * (off(th[i] + T * (th[i + 1] - th[i])).min() - RIM - THUMB_R[i])), 1) for i in range(3)], "tip to middle's", round(1000 * float(np.linalg.norm(th[3] - fingers[1][3]))), "turned", np.degrees(s.x[:3]).round(), "hand to forearm", round(float(np.degrees(np.arccos(U @ FOREARM)))))
