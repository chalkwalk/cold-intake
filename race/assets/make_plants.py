#!/usr/bin/env python3
"""The foliage atlas (f_*.png): cut-out pictures of CC0 scanned plant models.

    python3 -I race/assets/make_plants.py DOWNLOAD_DIR [MODEL ...]

Fetches the Poly Haven models below (CC0 1.0) into DOWNLOAD_DIR once, renders them with
Blender (render_plants.py; whole trees once more under four lamps, render_plants_light.py), and packs each to a 1024 square, straight alpha, its colour
bled outwards so that the edges don't darken in the mip levels. A picture fills its square,
so a card must have the plant's own proportions: ASPECT (width / height) is printed, and
Renderer::initFoliage uses it. Stems are centred; a bough's root is at the bottom.
"""
import json
import os
import subprocess
import sys
import urllib.request

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 1024
UA = {"User-Agent": "texture-fetch/1.0"}
# model: (alpha map, material it belongs to, shots)
MODELS = {
    "fir_sapling_medium": ("twigs_alpha", "fir_sapling_medium_twigs",
                           ["fir_a:medium_a:side", "fir_b:medium_b:side", "bough:medium_c:top:0.12,0.24:150,210"]),
    "tree_small_02": ("leaves_alpha", "tree_small_02_leaves",
                      ["tree:tree_small:side", "crown:tree_small:side:0.55,1.0", "crown2:tree_small:side:0.55,1.0:0,360"]),
    "searsia_lucida": ("Alpha", "searsia_lucida_leaves", ["shrub:lucida_c:side"]),
    "grass_medium_01": ("Alpha", "grass_medium_01", ["grass:large_a:side", "weeds:mid_a:side"]),
    "fern_02": ("Alpha", "fern_02", ["fern:02_b:side"]),
    "island_tree_01": ("leaves_alpha", "island_tree_01_leaves",
                       ["oak:island_tree_01:side", "oakleaf:island_tree_01:side:0.55,1.0:20,200"]),
    "jacaranda_tree": ("leaves_alpha", "jacaranda_tree_leaves", ["broad:jacaranda_tree:side"]),
    "pine_tree_01": ("twig_alpha", "pine_tree_01_twig", ["pine_a:pine_tree_01_a:side", "pine_c:pine_tree_01_c:side",
                                                         "pinebough:pine_tree_01_a:top:0.60,0.68:20,75"]),
}
# The gains bring the pictures (about 0.05, the leaf less its own shade) to grass and leaves
# in daylight, 0.08-0.12 in green.
# layer: (shot, colour gain, centre on the stem, crop as shares, turn in degrees)
LAYERS = {
    "f_bough": ("bough", (1.45, 1.4, 1.3), True, (0.0, 0.0, 0.62, 0.54), -8.0),
    "f_crown": ("crown", (1.35, 1.45, 1.1), False, None, 0.0),
    "f_birch": ("crown2", (1.75, 1.75, 1.2), False, None, 0.0),
    "f_grass": ("grass", (1.9, 2.0, 2.6), False, None, 0.0),
    "f_fern": ("fern", (1.5, 1.4, 2.0), False, None, 0.0),
    "f_fir_a": ("fir_a", (1.45, 1.4, 1.3), True, None, 0.0),
    "f_fir_b": ("fir_b", (1.45, 1.4, 1.3), True, None, 0.0),
    "f_tree": ("tree", (1.35, 1.45, 1.1), True, None, 0.0),
    "f_shrub": ("shrub", (1.15, 1.2, 1.0), True, None, 0.0),
    "f_oak": ("oak", (1.35, 1.5, 1.2), True, None, 0.0),
    "f_oakleaf": ("oakleaf", (1.35, 1.5, 1.2), False, None, 0.0),
    "f_broad": ("broad", (2.0, 1.9, 1.5), True, None, 0.0),
    "f_pine_a": ("pine_a", (1.5, 2.0, 1.7), True, None, 0.0),
    "f_pine_b": ("pine_c", (1.5, 2.0, 1.7), True, None, 0.0),
    "f_pinebough": ("pinebough", (1.25, 1.7, 1.45), True, (0.0, 0.0, 0.49, 0.655), 14.0),
    "f_weeds": ("weeds", (1.7, 1.9, 1.7), False, None, 0.0),
}


def fetch(url: str, path: str) -> None:
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=100) as r:
            data = r.read()
        with open(path, "wb") as f:
            f.write(data)


WHOLE = ("fir_a", "fir_b", "tree", "oak", "broad", "pine_a", "pine_c")  # trees shown whole: lit from four sides too


def render(model: str, d: str) -> None:
    alpha, material, shots = MODELS[model]
    root = os.path.join(d, model)
    names = [s.split(":")[0] for s in shots]
    if all(os.path.exists(f"{d}/raw_{n}.png") and (n not in WHOLE or os.path.exists(f"{d}/light_{n}_f.png")) for n in names):
        return
    fetch(f"https://api.polyhaven.com/files/{model}", f"{root}/files.json")
    files = json.load(open(f"{root}/files.json"))
    g = files["gltf"]["1k"]["gltf"]
    for name, x in [(f"{model}.gltf", g), *g["include"].items()]:
        p = os.path.normpath(os.path.join(root, name))
        assert p.startswith(root + os.sep), name
        fetch(x["url"], p)
    fetch(files[alpha]["1k"]["png"]["url"], f"{root}/{alpha}.png")
    subprocess.run(["blender", "-b", "--factory-startup", "-P", f"{HERE}/render_plants.py", "--", f"{root}/{model}.gltf",
                    f"{root}/{alpha}.png", material, f"{d}/raw_", *shots], check=True, stdout=subprocess.DEVNULL)
    whole = [s for s in shots if s.split(":")[0] in WHOLE]
    if whole:
        subprocess.run(["blender", "-b", "--factory-startup", "-P", f"{HERE}/render_plants_light.py", "--", f"{root}/{model}.gltf",
                        f"{root}/{alpha}.png", material, f"{d}/light_", *whole], check=True, stdout=subprocess.DEVNULL)


# the plate of soil the scan stands on, cut off: share of the height
SOIL = {"f_pine_a": 0.018, "f_pine_b": 0.018}


def framed(layer: str, im: Image.Image) -> np.ndarray:
    """The part of a render that fills the layer's square."""
    _, _, stem, crop, turn = LAYERS[layer]
    if crop:
        im = im.crop(tuple(int(c * s) for c, s in zip(crop, im.size * 2)))
    if turn:
        im = im.rotate(-turn, Image.BICUBIC, expand=True)
    im = im.crop(im.getchannel("A").point(lambda a: 255 * (a > 20)).getbbox())
    if layer in SOIL:
        im = im.crop((0, 0, im.width, int(im.height * (1 - SOIL[layer]))))
        im = im.crop(im.getchannel("A").point(lambda a: 255 * (a > 20)).getbbox())
    a = np.asarray(im).astype(np.float32) / 255.0
    if stem:  # equal room either side of the foot
        foot = a[int(0.985 * a.shape[0]):, :, 3].sum(0)
        x = float((foot * np.arange(len(foot))).sum() / foot.sum())
        half = int(max(x, a.shape[1] - x)) + 2
        out = np.zeros((a.shape[0], 2 * half, 4), np.float32)
        x0 = half - int(x)
        out[:, x0:x0 + a.shape[1]] = a[:, : 2 * half - x0]
        a = out
    if layer in ("f_crown", "f_birch", "f_oakleaf"):  # a clump: an uneven round piece, not the picture's straight cut
        yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]].astype(np.float32)
        rad = np.hypot(xx / a.shape[1] * 2 - 1, yy / a.shape[0] * 2 - 1)
        rng = np.random.default_rng(7)
        edge = np.zeros_like(rad)
        for cells, amp in ((5, 0.30), (14, 0.22), (60, 0.16)):
            n = Image.fromarray(rng.uniform(-1, 1, (cells, cells)).astype(np.float32))
            edge += amp * np.asarray(n.resize((a.shape[1], a.shape[0]), Image.BICUBIC))
        a = a * np.clip((0.86 + edge - rad) / 0.02, 0, 1)[..., None] ** np.array([0, 0, 0, 1], np.float32)
    return a


def filled(p: np.ndarray) -> np.ndarray:
    """Premultiplied colour (the last channel its cover) spread under the holes: the average of ever wider surroundings."""
    col, have = p[..., :-1].copy(), p[..., -1].copy()
    n = size = p.shape[0]
    level = p
    while n > 1:
        n //= 2
        level = level.reshape(n, 2, n, 2, -1).mean((1, 3))
        up = np.repeat(np.repeat(level, size // n, 0), size // n, 1)
        w = np.clip(1 - have / 0.5, 0, 1) * (up[..., -1] > 1e-4)
        k = w / np.maximum(up[..., -1], 1e-4)
        col += up[..., :-1] * k[..., None]
        have += w
    return col / np.maximum(have, 1e-4)[..., None]


def pack_light(layer: str, d: str) -> None:
    """s_*.png beside a whole tree's f_*.png: how it is lit from the left, the right, above and the viewer's side (R, G, B, A;
    the square root of 3 v, v the light a white leaf there sends on, 0.5 for one that faces the lamp in the open)."""
    shot = LAYERS[layer][0]
    lit = [framed(layer, Image.open(f"{d}/light_{shot}_{k}.png").convert("RGBA")) for k in "lruf"]
    n, pad = SIZE // 2, 3
    pre = [(a[..., :3].mean(-1) ** 2.2) * lit[0][..., 3] for a in lit] + [lit[0][..., 3]]
    p = np.zeros((n, n, 5), np.float32)
    p[pad:-pad, pad:-pad] = np.clip(np.dstack([np.asarray(Image.fromarray(x).resize((n - 2 * pad, n - 2 * pad), Image.LANCZOS)) for x in pre]), 0, 1)
    v = np.clip(filled(p), 0, 1)
    Image.fromarray((np.sqrt(v) * 255 + 0.5).astype(np.uint8), "RGBA").save(f"{HERE}/textures/s{layer[1:]}.png", optimize=True)
    print(f"s{layer[1:]}: means {(v[p[..., 4] > 0.5].mean(0) / 3).round(3)}")


def pack(layer: str, d: str) -> None:
    shot, gain, *_ = LAYERS[layer]
    a = framed(layer, Image.open(f"{d}/raw_{shot}.png").convert("RGBA"))
    aspect = a.shape[1] / a.shape[0]
    pad = 6  # nothing touches the picture's edge
    pre = np.dstack([(a[..., :3] ** 2.2) * np.array(gain) * a[..., 3:], a[..., 3]])
    inner = np.dstack([np.asarray(Image.fromarray(pre[..., i]).resize((SIZE - 2 * pad, SIZE - 2 * pad), Image.LANCZOS)) for i in range(4)])
    p = np.zeros((SIZE, SIZE, 4), np.float32)
    p[pad:-pad, pad:-pad] = np.clip(inner, 0, 1)
    rgb = np.clip(filled(p), 0, 1) ** (1 / 2.2)
    q = np.dstack([rgb, p[..., 3]])
    Image.fromarray((q * 255 + 0.5).astype(np.uint8), "RGBA").save(f"{HERE}/textures/{layer}.png", optimize=True)
    solid = p[..., 3] > 0.5
    print(f"{layer}: aspect {aspect:.3f}, {solid.mean():.0%} covered, mean colour {(rgb[solid] ** 2.2).mean(0).round(3)}")


def main() -> None:
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    for m in sys.argv[2:] or MODELS:
        render(m, d)
    made = {s.split(":")[0] for m in sys.argv[2:] or MODELS for s in MODELS[m][2]}
    for layer in LAYERS:
        if LAYERS[layer][0] in made:
            pack(layer, d)
            if LAYERS[layer][0] in WHOLE:
                pack_light(layer, d)


if __name__ == "__main__":
    main()
