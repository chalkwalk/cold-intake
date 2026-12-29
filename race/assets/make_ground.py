#!/usr/bin/env python3
"""The ground's photographic textures (wa_*, wn_*), packed from CC0 scans.

    python3 -I race/assets/make_ground.py DOWNLOAD_DIR [NAME ...]

Downloads the scans listed in SOURCES (Poly Haven and ambientCG, both CC0 1.0) into
DOWNLOAD_DIR, once each, and writes race/assets/textures/wa_<name>.png (sRGB colour, height
in alpha) and wn_<name>.png (occlusion, roughness/2, tangent normal x and y): the layout
Render.cpp's noTilePbr reads. `tone` keeps each surface's mean colour where the game's light
was set for it. `metres` is the scan's real width, which the shader's scales use.
"""
import io
import json
import os
import sys
import urllib.request
import zipfile

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 1024
UA = {"User-Agent": "texture-fetch/1.0"}
# name: (site, asset, metres, mean linear colour to bring it to, share of that correction, normal strength)
SOURCES = {
    "asphalt": ("ph", "asphalt_track", 2.0, (0.118, 0.116, 0.113), 1.0, 1.6),
    "gravel": ("ph", "gravel_ground_01", 3.0, (0.215, 0.185, 0.145), 0.7, 1.0),
    "grass": ("acg", "Grass004", 1.4, (0.078, 0.102, 0.036), 1.0, 1.0),
    "forest": ("ph", "forrest_ground_01", 2.0, (0.105, 0.088, 0.048), 0.8, 1.0),
    "concrete": ("ph", "concrete_wall_008", 2.7, (0.33, 0.31, 0.275), 0.8, 2.0),
    "gravel_trap": ("ph", "floor_pebbles_01", 3.0, (0.30, 0.25, 0.18), 0.8, 1.0),
    # bark, its height up the picture (Render.cpp kFoliageFs); the tones are priors: the scans' own hue, darker, as trunks stand in shade
    "bark_pine": ("ph", "pine_bark", 2.0, (0.165, 0.130, 0.100), 0.6, 1.0),
}


def get(url: str, path: str) -> bytes:
    if not os.path.exists(path):
        with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60) as r, open(path, "wb") as f:
            f.write(r.read())
    return open(path, "rb").read()


def image(data: bytes, mode: str) -> np.ndarray:
    im = Image.open(io.BytesIO(data))
    a = np.asarray(im)
    if a.dtype == np.uint16 or im.mode.startswith("I"):  # 16-bit heights
        a = a.astype(np.float32)
        a = a / max(float(a.max()), 1.0)
        return np.asarray(Image.fromarray(a).resize((SIZE, SIZE), Image.LANCZOS))
    return np.asarray(im.convert(mode).resize((SIZE, SIZE), Image.LANCZOS)).astype(np.float32) / 255.0


def maps(site: str, asset: str, d: str) -> dict[str, np.ndarray]:
    if site == "ph":
        files = json.loads(get(f"https://api.polyhaven.com/files/{asset}", f"{d}/{asset}.json"))
        def one(kind: str, mode: str, ext: str = "jpg") -> np.ndarray:
            return image(get(files[kind]["2k"][ext]["url"], f"{d}/{asset}_{kind}.{ext}"), mode)
        return {"col": one("Diffuse", "RGB"), "nor": one("nor_gl", "RGB"), "rough": one("Rough", "L"),
                "ao": one("AO", "L"), "h": one("Displacement", "L", "png")}
    z = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={asset}_2K-JPG.zip", f"{d}/{asset}.zip")))
    names = {n.rsplit("_", 1)[-1].split(".")[0]: n for n in z.namelist() if n.endswith(".jpg")}
    one2 = lambda k, mode: image(z.read(names[k]), mode)
    ao = one2("AmbientOcclusion", "L") if "AmbientOcclusion" in names else np.ones((SIZE, SIZE), np.float32)
    return {"col": one2("Color", "RGB"), "nor": one2("NormalGL", "RGB"), "rough": one2("Roughness", "L"), "ao": ao, "h": one2("Displacement", "L")}


def low(g: np.ndarray, tiles: float) -> np.ndarray:
    """what is wider than 1/tiles of the scan (it wraps)"""
    f = np.hypot(*np.meshgrid(np.fft.fftfreq(SIZE) * SIZE, np.fft.fftfreq(SIZE) * SIZE))
    return np.real(np.fft.ifft2(np.fft.fft2(g) * np.exp(-0.5 * (f / tiles) ** 2)))


def even(a: np.ndarray, tiles: float) -> np.ndarray:
    """a's blotches wider than 1/tiles of the scan divided out (they are what the eye
    finds repeating down a road; the shader lays its own, which don't). Wraps."""
    g = a.mean(2)
    return a * (g.mean() / np.maximum(low(g, tiles), 0.2 * g.mean()))[..., None]


def one_hue(a: np.ndarray, tiles: float) -> np.ndarray:
    """a's stains brought to its own mean hue: each colour's blotches wider than 1/tiles divided
    out against the brightness's. (gravel_ground_01's rusty patches repeated every pace.)"""
    g = a.mean(2)
    lg, mean = np.maximum(low(g, tiles), 0.2 * g.mean()), a.reshape(-1, 3).mean(0) / g.mean()
    return np.dstack([a[..., i] * mean[i] * lg / np.maximum(low(a[..., i], tiles), 0.1 * g.mean()) for i in range(3)])


def main() -> None:
    d = sys.argv[1]
    os.makedirs(d, exist_ok=True)
    for name, (site, asset, _, tone, share, strength) in SOURCES.items():
        if len(sys.argv) > 2 and name not in sys.argv[2:]:
            continue
        m = maps(site, asset, d)
        lin = even(m["col"] ** 2.2, 6.0)
        if name == "gravel":
            lin = even(one_hue(lin, 90.0), 24.0)
        mean = lin.reshape(-1, 3).mean(0)
        lin = lin * (1 - share + share * np.array(tone) / np.maximum(mean, 1e-4))
        if name == "asphalt":  # its stones in dark binder, flattened by the scan's exposure
            grey = lin.mean(2, keepdims=True)
            lin = lin * np.clip(grey / grey.mean(), 0.2, 4.0) ** 0.6
            lin *= np.array(tone) / lin.reshape(-1, 3).mean(0)
        h = m["h"]
        lo, hi = np.percentile(h, 2), np.percentile(h, 98)
        h = np.clip((h - lo) / max(hi - lo, 1e-4), 0, 1)
        put = lambda f, chans: Image.fromarray((np.clip(np.dstack(chans), 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(
            f"{HERE}/textures/{f}_{name}.png", optimize=True)
        c = np.clip(lin, 0, 1) ** (1 / 2.2)
        put("wa", [c[..., 0], c[..., 1], c[..., 2], h])
        n = m["nor"][..., :2] - 0.5
        # level, and without the scan's own broad swells, which a low sun showed as ripples in
        # the road (gravel_ground_01's map leans 25 degrees as a whole)
        n = np.dstack([n[..., i] - low(n[..., i], 6.0) for i in (0, 1)]) * strength + 0.5
        n[..., 1] = 1.0 - n[..., 1]  # the maps' y points up the picture, the game's v down it
        # (a leaf litter's occlusion is baked near black: lifted to leave the shader some light)
        ao = m["ao"] ** min(1.0, np.log(0.75) / np.log(max(float(m["ao"].mean()), 1e-3)))
        put("wn", [ao, np.clip(m["rough"], 0, 1) * 0.5, n[..., 0], n[..., 1]])
        print(f"{name}: {asset}, mean {mean.round(3)} -> {lin.reshape(-1, 3).mean(0).round(3)}, roughness {m['rough'].mean():.2f}")


if __name__ == "__main__":
    main()
