#!/usr/bin/env python3
"""Checks that no two parts of a car body overlap.

Usage: race/assets/check_panels.py BODY [--tol M3] [--only PART,PART]

Builds common.sculta + BODY.sculta through sculta_eval.py, then, for every pair of placed
parts whose bounding boxes meet, has sculta intersect the two and reports any
pair whose shared volume is above the tolerance (default 1 cm^3). The corner
parts (wheels, brakes, suspension, steering wheel) sit at their own pivots, not
where the renderer places them, so they are left out. --only checks just the pairs with
one of these parts in them (after changing those). Exit status 1 on overlap.
"""
import argparse
import itertools
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from sculta_eval import evaluate

HERE = os.path.dirname(os.path.abspath(__file__))
POSED = {"tyre", "tyre_rear", "rim", "rim_rear", "disc", "caliper", "upright", "arm_lower", "arm_upper", "spring", "damper", "wheel_steer",
         "axle_front", "axle_rear", "leaf", "needle"}
PART = re.compile(r"^- (\w+): .*?vol=([-\d.e]+) bbox=\[([-\d.,]+)\]\.\.\[([-\d.,]+)\]")


def run(src, fail=True, timeout=120):
    try:
        ok, text = evaluate(src, timeout=timeout)
    except subprocess.TimeoutExpired:
        ok, text = False, "sculta timed out"
    if not ok:
        if fail:
            sys.exit(text)
        return None
    parts = {}
    for line in text.splitlines():
        m = PART.match(line)
        if m:
            lo = [float(v) for v in m.group(3).split(",")]
            hi = [float(v) for v in m.group(4).split(",")]
            parts[m.group(1)] = (float(m.group(2)), lo, hi)
    return parts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("body")
    ap.add_argument("--tol", type=float, default=3e-6)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    only = set(filter(None, a.only.split(",")))
    src = open(os.path.join(HERE, "common.sculta")).read() + "\n" + open(a.body if a.body.endswith(".sculta") else os.path.join(HERE, a.body + ".sculta")).read()
    parts = {k: v for k, v in run(src).items() if k not in POSED}
    pairs = [(p, q) for p, q in itertools.combinations(sorted(parts), 2)
             if all(parts[p][1][i] <= parts[q][2][i] and parts[q][1][i] <= parts[p][2][i] for i in range(3))]
    if only - set(parts):
        sys.exit("no such part: " + ", ".join(sorted(only - set(parts))))
    if only:
        pairs = [pq for pq in pairs if only & set(pq)]
    # an empty intersection is an error in sculta, so each side carries a 10 cm
    # cube far away, offset 5 cm on every axis so that they share 125 cm^3 (and
    # no face), which comes off the result
    probe = src + "\n_ck_a = box(0.1, 0.1, 0.1, at=(50, 50, 50))\n_ck_b = box(0.1, 0.1, 0.1, at=(50.05, 50.05, 50.05))\n" + "\n".join(
        f"ck__{p}__{q} = ({p} | add(_ck_a)) | intersect({q} | add(_ck_b))" for p, q in pairs)
    head = probe.split("\nck__")[0]
    line = lambda p, q: f"ck__{p}__{q} = ({p} | add(_ck_a)) | intersect({q} | add(_ck_b))"
    got = {}

    def batch(ps):  # a boolean sculta can't resolve fails the run: split it
        r = run(head + "\n" + "\n".join(line(p, q) for p, q in ps), fail=False, timeout=30)
        if r is not None:
            got.update(r)
        elif len(ps) == 1:
            got[f"ck__{ps[0][0]}__{ps[0][1]}"] = (float("nan"),)
        else:
            batch(ps[:len(ps) // 2])
            batch(ps[len(ps) // 2:])

    with ThreadPoolExecutor(4) as pool:  # (each is its own sculta process)
        list(pool.map(batch, [pairs[i:i + 16] for i in range(0, len(pairs), 16)]))
    bad = []
    for p, q in pairs:
        v = got[f"ck__{p}__{q}"][0] - 1.25e-4
        if not v <= a.tol:  # NaN (unresolved) counts as an overlap
            bad.append((v, p, q))
    for v, p, q in sorted(bad, reverse=True):
        print(f"overlap {p} / {q}: " + ("sculta could not intersect them" if v != v else f"{v * 1e6:.1f} cm^3"))
    print(f"{a.body}: {len(parts)} parts, {len(pairs)} pairs touching, {len(bad)} overlapping")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
