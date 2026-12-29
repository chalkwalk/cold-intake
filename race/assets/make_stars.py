#!/usr/bin/env python3
"""The night sky's stars: race/assets/stars.txt, one a line: right ascension and declination (degrees, J2000), visual
magnitude, B-V colour, down to magnitude 5.6: about what the eye sees from the edge of a town. From Wikidata, whose
data are given to the public domain (CC0 1.0), found there by their HR numbers (every star the eye can see has one)."""
import json
import math
import os
import statistics
import sys
import time
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor

FAINTEST = 5.6
V, B, J, K = "Q4892529", "Q6746395", "Q15991308", "Q2520419"
# numbers given to what is no star, or was one for a season: novae, clusters, a galaxy
NOT_STARS = {92, 95, 182, 1057, 1841, 2472, 2496, 3515, 3671, 6309, 6515, 7189, 7539, 8296}
# B-V of a dwarf by its class, where no blue magnitude is given (rounded textbook values)
BY_CLASS = {"O": -0.3, "B": -0.15, "A": 0.1, "F": 0.42, "G": 0.68, "K": 1.1, "M": 1.6}


def ask(query):
    req = urllib.request.Request("https://query.wikidata.org/sparql", data=urllib.parse.urlencode({"query": query}).encode(),
                                 headers={"User-Agent": "star-table-script/1.0", "Accept": "application/sparql-results+json"})
    for left in (2, 1, 0):
        try:
            rows = json.load(urllib.request.urlopen(req, timeout=60))["results"]["bindings"]
            return [{k: v["value"] for k, v in r.items()} for r in rows]
        except (OSError, ValueError):
            if not left:
                raise
            time.sleep(4)


def some(first):
    codes = " ".join('"HR %d"' % i for i in range(first, first + 300) if i not in NOT_STARS)
    return ask("""SELECT ?s ?ra ?dec ?m ?rank ?band ?type WHERE { VALUES ?hr { %s } ?s wdt:P528 ?hr ; wdt:P6257 ?ra ; wdt:P6258 ?dec ; p:P1215 ?st .
      ?st ps:P1215 ?m ; wikibase:rank ?rank . OPTIONAL { ?st pq:P1227 ?band } OPTIONAL { ?s wdt:P215 ?type } }""" % codes)


with ThreadPoolExecutor(2) as pool:
    rows = [r for part in pool.map(some, range(1, 9111, 300)) for r in part]
stars = {}
for r in rows:
    s = stars.setdefault(r["s"], {"at": (float(r["ra"]), float(r["dec"])), "type": r.get("type", ""), "mags": {}})
    band = r.get("band", "").rsplit("/", 1)[-1]
    s["mags"].setdefault(band, {}).setdefault(r["rank"].endswith("PreferredRank"), []).append(float(r["m"]))


def mag(s, band):
    q = s["mags"].get(band)
    return statistics.median(q.get(True) or q[False]) if q and (True in q or False in q) else None


out = []
for s in stars.values():
    v, b = mag(s, V), mag(s, B)
    v = mag(s, "") if v is None else v  # (a magnitude of no said band is the visual one)
    if v is None:  # (some have none, double stars mostly: reckoned from the blue and infrared ones, to 0.2 or so)
        j, k = mag(s, J), mag(s, K)
        if j is not None and b is not None:
            v = j + 0.6 * (b - j)
        elif j is not None and k is not None:
            v = j + 2.2 * (j - k)
    if s["at"][0] == s["at"][1]:  # (a slip in one entry: the one number twice)
        continue
    if v is None or not -1.5 < v <= FAINTEST:
        continue
    bv = b - v if b is not None and -0.5 < b - v < 4.0 else BY_CLASS.get(s["type"][:1], 0.6)
    out.append((*s["at"], v, bv))
out.sort(key=lambda r: r[2])
# the parts of a double star, at one place to the eye, are listed apart: the brightest stands for them
kept = []
for r in out:
    if not any(abs(r[1] - k[1]) < 0.01 and abs((r[0] - k[0] + 180) % 360 - 180) * math.cos(math.radians(r[1])) < 0.01 for k in kept):
        kept.append(r)
if len(kept) < 3000 or not -1.5 < kept[0][2] < -1.4:
    sys.exit("not the sky: %d stars, the brightest %s" % (len(kept), kept[:1]))
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stars.txt")
with open(path, "w") as f:
    for r in kept:
        f.write("%.3f %.3f %.2f %.2f\n" % r)
print(path, len(kept))
