#!/usr/bin/env python3
"""Detail textures for the cars' materials, made from scratch (numpy + PIL).

Each texture is one 1024x1024 RGBA PNG, tileable, linear (not sRGB), packed as:
  R  albedo detail: the material's colour is multiplied by 2R (0.5 leaves it)
  G  roughness detail: roughness is multiplied by 2G
  B, A  tangent-space normal x and y, 0..1 for -1..1 (z follows)
The renderer loads them as one texture array in the order of LAYERS and projects
each by its material (race/Render.cpp): flat ones triplanar in the part's own
frame at the physical size given here, the wheel ones in polar coordinates.

    python3 race/assets/make_textures.py      # writes race/assets/textures/*.png

Names on the tyres are invented (GOALS N4: no real brands).
"""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

N = 1024
OUT = Path(__file__).resolve().parent / "textures"
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

# layer name -> physical size of one tile, metres (polar layers: see the shader)
LAYERS = ["carbon", "plastic", "brushed", "leather", "fabric", "peel", "sidewall", "tread", "disc"]
WORLD_LAYERS = ["w_asphalt", "w_gravel", "w_grass", "w_concrete", "w_masonry", "w_cladding", "w_bark"]
TILE_M = {"carbon": 0.048, "plastic": 0.04, "brushed": 0.10, "leather": 0.06, "fabric": 0.02, "peel": 0.06}

rng = np.random.default_rng(7)
y, x = np.mgrid[0:N, 0:N] / N  # 0..1, tileable when every term has an integer period


def tile_noise(cells: int, octaves: int = 4, seed: int = 0) -> np.ndarray:
    """Tileable value noise (bilinear on a periodic lattice), summed over octaves; 0..1."""
    r = np.random.default_rng(seed)
    out = np.zeros((N, N))
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        c = cells * 2 ** o
        lat = r.random((c, c))
        gx, gy = x * c, y * c
        ix, iy = np.floor(gx).astype(int), np.floor(gy).astype(int)
        fx, fy = gx - ix, gy - iy
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        a = lat[iy % c, ix % c]; b = lat[iy % c, (ix + 1) % c]
        cc = lat[(iy + 1) % c, ix % c]; d = lat[(iy + 1) % c, (ix + 1) % c]
        out += amp * ((a * (1 - fx) + b * fx) * (1 - fy) + (cc * (1 - fx) + d * fx) * fy)
        tot += amp
        amp *= 0.5
    return out / tot


def normals(h: np.ndarray, tilt: float) -> tuple[np.ndarray, np.ndarray]:
    """Tangent-space normal x, y from a periodic height field, scaled to an RMS slope `tilt`."""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5
    k = tilt / max(float(np.sqrt(np.mean(dx * dx + dy * dy))), 1e-9)
    nx, ny, nz = -dx * k, -dy * k, np.ones_like(h)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    return nx / ln, ny / ln


def save(name: str, albedo: np.ndarray, rough: np.ndarray, h: np.ndarray, tilt: float) -> None:
    nx, ny = normals(h, tilt)
    rgba = np.stack([albedo * 0.5, rough * 0.5, nx * 0.5 + 0.5, ny * 0.5 + 0.5], axis=-1)
    Image.fromarray((np.clip(rgba, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(OUT / f"{name}.png")


def carbon() -> None:
    # 2x2 twill of 6 mm tows, 8 across the tile; each tow a lens in section with
    # fibres along it; the lacquer over it (clear coat in the shader) is smooth
    t = 8
    gx, gy = x * t, y * t
    cx, cy = np.floor(gx), np.floor(gy)
    fx, fy = gx - cx, gy - cy
    warp = ((cx + cy) % 4) < 2
    across = np.where(warp, fy, fx)
    along = np.where(warp, fx, fy)
    lens = np.sin(np.pi * across) ** 0.6
    fibre = 0.04 * np.sin(2 * np.pi * across * 22) * lens
    h = 0.6 * lens * (0.9 + 0.1 * np.sin(np.pi * along)) + fibre
    # the weave's sheen: tows lying one way catch the light, the other not
    albedo = np.where(warp, 1.15, 0.80) * (0.85 + 0.15 * lens) + 0.08 * (tile_noise(32, 2, 1) - 0.5)
    rough = np.where(warp, 0.85, 1.15) + 0.2 * (1 - lens)
    save("carbon", albedo, rough, h, 0.15)


def plastic() -> None:
    # moulded grain on black trim: a fine stipple over a slower ripple
    st = tile_noise(96, 3, 2)
    h = 0.7 * (st > 0.55) * (st - 0.55) * 4 + 0.3 * tile_noise(16, 3, 3)
    albedo = 0.95 + 0.1 * (tile_noise(64, 2, 4) - 0.5)
    rough = 1.0 + 0.25 * (st - 0.5)
    save("plastic", albedo, rough, h, 0.12)


def brushed() -> None:
    # straight brushing along u: streaks constant along x, random across y
    r = np.random.default_rng(5)
    line = np.repeat(r.random((N, 1)), N, axis=1)
    line = 0.6 * line + 0.4 * np.roll(line, 1, 0)
    wav = 0.2 * tile_noise(4, 2, 6)
    h = line * 0.3 + wav
    albedo = 0.93 + 0.14 * (line - 0.5)
    rough = 0.9 + 0.3 * (line - 0.5)
    save("brushed", albedo, rough, h, 0.05)


def voronoi(cells: int, seed: int) -> tuple[np.ndarray, np.ndarray]:
    """Tileable distances to the nearest and second-nearest of `cells`² jittered points."""
    r = np.random.default_rng(seed)
    pts = (np.stack(np.mgrid[0:cells, 0:cells], -1).reshape(-1, 2) + r.random((cells * cells, 2))) / cells
    d1 = np.full((N, N), 9.0); d2 = np.full((N, N), 9.0)
    for py, px in pts:
        dx = np.abs(x - px); dx = np.minimum(dx, 1 - dx)
        dy = np.abs(y - py); dy = np.minimum(dy, 1 - dy)
        d = np.sqrt(dx * dx + dy * dy)
        d2 = np.where(d < d1, d1, np.minimum(d2, d)); d1 = np.minimum(d1, d)
    return d1, d2


def leather() -> None:
    # pebble grain: rounded cells separated by creases
    d1, d2 = voronoi(40, 8)
    crease = np.clip((d2 - d1) * 40 * 2, 0, 1)
    h = crease ** 0.5 + 0.15 * tile_noise(64, 2, 9)
    albedo = 0.9 + 0.2 * crease
    rough = 1.1 - 0.2 * crease
    save("leather", albedo, rough, h, 0.2)


def fabric() -> None:
    # fine woven cloth (headliner, door cards): a plain weave with fuzz
    t = 64
    wx, wy = np.sin(2 * np.pi * x * t), np.sin(2 * np.pi * y * t)
    over = (np.floor(x * t) + np.floor(y * t)) % 2
    h = np.where(over > 0, wx * wx, wy * wy) * 0.6 + 0.4 * tile_noise(128, 2, 10)
    albedo = 0.9 + 0.2 * (h - 0.5)
    rough = np.full_like(h, 1.2)
    save("fabric", albedo, rough, h, 0.2)


def peel() -> None:
    # orange peel in a clear coat: soft dimples a few mm across, seen only in
    # reflections (a tilt of a few milliradians). Stored ten times steeper, as an
    # 8-bit normal steps by ~0.008, and scaled down by the shader.
    h = tile_noise(24, 3, 11)
    save("peel", np.ones_like(h), np.ones_like(h), h, 0.04)


def text_mask(lines: list[tuple[str, float, float, float]], u_mm: float, v_mm: float) -> np.ndarray:
    """White text on black: each (text, u centre 0..1, v centre 0..1, letter height mm),
    drawn at its true shape on a map whose pixels are u_mm wide and v_mm tall, wrapping in u."""
    out = np.zeros((N, N))
    for text, u, v, mm in lines:
        px = int(mm / v_mm)
        f = ImageFont.truetype(FONT, px)
        w = int(ImageDraw.Draw(Image.new("L", (1, 1))).textlength(text, font=f)) + 4
        img = Image.new("L", (w, int(px * 1.3)), 0)
        ImageDraw.Draw(img).text((2, 0), text, fill=255, font=f)
        sw = max(1, int(w * v_mm / u_mm))  # the letters' width in u pixels
        a = np.asarray(img.resize((sw, img.height), Image.LANCZOS), dtype=float) / 255.0
        y0 = int(v * N - img.height / 2)
        x0 = int(u * N - sw / 2)
        for i in range(sw):
            col = (x0 + i) % N
            out[y0:y0 + img.height, col] = np.maximum(out[y0:y0 + img.height, col], a[:, i])
    return out


def sidewall() -> None:
    # u: angle round the wheel (half a turn per tile), v: radius from the rim (v 0, r 0.23 m)
    # to the shoulder (v 1, r 0.32 m).
    # Raised lettering, a size code, the radial ribs of the mould near the rim.
    # the map covers half the circumference (the shader repeats it twice round):
    # a pixel is 1/N of that at the lettering's radius (0.275 m) in u, and 1/N of
    # the 90 mm sidewall in v
    u_mm, v_mm = np.pi * 275.0 / N, 90.0 / N
    m = text_mask([("TARNWELL", 0.25, 0.55, 22), ("245/40 R18  94Y   RADIAL TUBELESS", 0.75, 0.28, 8)], u_mm, v_mm)
    ribs = 0.5 + 0.5 * np.sin(2 * np.pi * x * 180)
    ring = np.exp(-((y - 0.12) / 0.02) ** 2) + np.exp(-((y - 0.85) / 0.02) ** 2)
    h = 0.8 * m + 0.15 * ribs * (y < 0.10) + 0.3 * ring
    albedo = 1.0 + 0.35 * m          # raised letters stay cleaner and greyer
    rough = 1.0 - 0.25 * m
    save("sidewall", albedo, rough, h, 0.3)


def tread() -> None:
    # u: angle (the tile repeats 8 times round), v: across the face, -0.115..0.115 m.
    # Two circumferential grooves, a centre rib groove, angled lateral grooves outboard.
    v = y
    g = np.zeros((N, N))
    for c in (0.30, 0.70):
        g = np.maximum(g, np.exp(-((v - c) / 0.025) ** 6))
    g = np.maximum(g, np.exp(-((v - 0.5) / 0.012) ** 6))
    lat = np.abs(((x * 12 + 0.6 * (v - 0.5)) % 1) - 0.5) < 0.04
    g = np.maximum(g, lat * ((v < 0.24) | (v > 0.76)))
    sipe = (np.abs(((x * 24 + 1.5 * (v - 0.5)) % 1) - 0.5) < 0.012) * ((v > 0.34) & (v < 0.66)) * (np.abs(v - 0.5) > 0.03)
    h = 1.0 - g - 0.6 * sipe
    albedo = 1.0 - 0.55 * np.maximum(g, sipe)
    rough = 1.05 - 0.1 * h
    save("tread", albedo, rough, h, 0.4)


def disc() -> None:
    # u: angle (repeats 6 times round), v: radius 0.07..0.165 m. Cross-drilled holes
    # in three staggered rings, curved slots, concentric scoring from the pads.
    h = np.zeros((N, N))
    for ring, (vr, du) in enumerate([(0.55, 0.0), (0.70, 1 / 12), (0.85, 0.0)]):
        for k in range(6):
            u0 = (k + 0.5) / 6 + du
            dx = np.abs(x - u0 % 1); dx = np.minimum(dx, 1 - dx) * 6.0  # roughly isotropic in mm
            dy = (y - vr)
            h -= (np.sqrt(dx * dx * 0.12 + dy * dy) < 0.035) * 1.0
    slot = np.abs(((x * 6 + 0.8 * y) % 1) - 0.25) < 0.025
    h -= 0.5 * slot * (y > 0.45)
    score = 0.08 * np.sin(2 * np.pi * y * 140) * (y > 0.40) + 0.05 * tile_noise(8, 3, 12)
    h += score
    holes = h < -0.4
    albedo = np.where(holes, 0.15, 1.0 + 0.6 * score) * (1.0 + 0.15 * (y > 0.40))
    rough = np.where(y > 0.40, 0.7, 1.3) + 0.3 * holes
    save("disc", albedo, rough, h, 0.3)


def voronoi_fast(cells: int, seed: int) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Fast periodic 3x3 Voronoi over a cells x cells grid: (d1, d2, cell_id_01)."""
    r = np.random.default_rng(seed)
    px = r.random((cells, cells))
    py = r.random((cells, cells))
    cid = r.random((cells, cells))
    gx, gy = x * cells, y * cells
    ix = np.floor(gx).astype(np.int32)
    iy = np.floor(gy).astype(np.int32)
    fx, fy = gx - ix, gy - iy
    d1 = np.full((N, N), 9.0, dtype=np.float32)
    d2 = np.full((N, N), 9.0, dtype=np.float32)
    best_id = np.zeros((N, N), dtype=np.float32)
    for oy in (-1, 0, 1):
        ny = (iy + oy) % cells
        for ox in (-1, 0, 1):
            nx = (ix + ox) % cells
            dx = (ox + px[ny, nx]) - fx
            dy = (oy + py[ny, nx]) - fy
            d = np.sqrt(dx * dx + dy * dy).astype(np.float32)
            closer = d < d1
            d2 = np.where(closer, d1, np.minimum(d2, d))
            best_id = np.where(closer, cid[ny, nx], best_id)
            d1 = np.where(closer, d, d1)
    return d1, d2, best_id


def w_asphalt() -> None:
    d1a, d2a, ida = voronoi_fast(56, 101)
    d1b, d2b, idb = voronoi_fast(96, 102)
    edge_a = np.clip((d2a - d1a) * 5.0, 0, 1)
    edge_b = np.clip((d2b - d1b) * 5.5, 0, 1)
    stone_a = (edge_a ** 0.45) * (0.78 + 0.44 * ida)
    stone_b = (edge_b ** 0.45) * (0.80 + 0.40 * idb)
    grit = tile_noise(128, 2, 103)
    patch = tile_noise(8, 3, 104)
    h = 0.50 * stone_a + 0.34 * stone_b + 0.16 * grit
    binder = (edge_a < 0.28) | (edge_b < 0.22)
    albedo = 0.88 + 0.28 * (0.62 * ida + 0.38 * idb - 0.5) + 0.18 * (stone_a - 0.7) + 0.10 * (grit - 0.5) + 0.08 * (patch - 0.5)
    albedo = np.where(binder, albedo * 0.78, albedo)
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(0.95 - 0.16 * stone_a + 0.22 * binder + 0.14 * (grit - 0.5), 0.78, 1.25)
    save("w_asphalt", albedo, rough, h, 0.34)


def w_gravel() -> None:
    d1a, d2a, ida = voronoi_fast(32, 111)
    d1b, d2b, idb = voronoi_fast(68, 112)
    edge_a = np.clip((d2a - d1a) * 4.5, 0, 1)
    edge_b = np.clip((d2b - d1b) * 5.0, 0, 1)
    peb_a = edge_a ** 0.55
    peb_b = edge_b ** 0.55
    silt = tile_noise(96, 3, 113)
    h = 0.54 * peb_a * (0.6 + 0.8 * ida) + 0.30 * peb_b * (0.6 + 0.8 * idb) + 0.16 * silt
    gap = (edge_a < 0.25) & (edge_b < 0.30)
    albedo = 0.74 + 0.52 * (0.62 * ida + 0.38 * idb) + 0.18 * (peb_a - 0.5) + 0.14 * (silt - 0.5)
    albedo = np.where(gap, albedo * 0.68, albedo)
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(1.0 + 0.22 * (1.0 - peb_a) + 0.18 * (silt - 0.5), 0.82, 1.28)
    save("w_gravel", albedo, rough, h, 0.48)


def w_grass() -> None:
    # Three crossing anisotropic blade patterns + clump noise + dry thatch flecks
    b1 = tile_noise(64, 2, 121)
    def shear_streaks(kx: int, ky: int, seed: int) -> np.ndarray:
        r = np.random.default_rng(seed)
        c = 128
        grid = r.random((c, c))
        u = (x * kx + y * ky) * c
        v = (y * kx - x * ky) * (c // 4)
        iu = np.floor(u).astype(np.int32) % c
        iv = np.floor(v).astype(np.int32) % (c // 4)
        return grid[iv, iu]
    s1 = shear_streaks(1, 0, 122)
    s2 = shear_streaks(1, 1, 123)
    s3 = shear_streaks(1, -1, 124)
    blades = 0.40 * s1 + 0.30 * s2 + 0.30 * s3
    blades = 0.5 * blades + 0.25 * np.roll(blades, 1, 0) + 0.25 * np.roll(blades, 1, 1)
    clump = tile_noise(12, 4, 125)
    thatch = (b1 > 0.72).astype(np.float32) * (b1 - 0.72) * 3.0
    h = 0.48 * blades + 0.36 * clump + 0.16 * b1
    albedo = 0.78 + 0.44 * (0.55 * blades + 0.45 * clump) + 0.14 * thatch
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(1.0 + 0.22 * (clump - 0.5) + 0.18 * (0.5 - blades), 0.80, 1.25)
    save("w_grass", albedo, rough, h, 0.40)


def w_concrete() -> None:
    blotch = tile_noise(8, 4, 131)
    grain = tile_noise(64, 3, 132)
    boards = 0.5 + 0.5 * np.sin(2 * np.pi * y * 8.0)
    board_step = (np.floor(y * 8.0) % 2) * 0.04
    pores = (tile_noise(96, 2, 133) > 0.88).astype(np.float32)
    h = 0.45 * grain + 0.30 * blotch + 0.15 * boards - 0.35 * pores
    albedo = 0.86 + 0.20 * blotch + 0.10 * (grain - 0.5) - 0.05 * board_step - 0.14 * pores
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(1.0 + 0.18 * (grain - 0.5) + 0.18 * pores, 0.84, 1.22)
    save("w_concrete", albedo, rough, h, 0.24)


def w_masonry() -> None:
    rows, cols = 8, 4
    ry = y * rows
    ri = np.floor(ry).astype(np.int32)
    fy = ry - ri
    rx = x * cols + 0.5 * (ri % 2)
    ci = np.floor(rx).astype(np.int32) % cols
    fx = rx - np.floor(rx)
    r = np.random.default_rng(141)
    tones = r.random((rows, cols))
    bt = tones[ri % rows, ci]
    my = np.clip(np.minimum(fy, 1.0 - fy) * 18.0, 0, 1)
    mx = np.clip(np.minimum(fx, 1.0 - fx) * 28.0, 0, 1)
    mortar = np.minimum(my, mx)
    pit = tile_noise(64, 3, 142)
    h = 0.72 * mortar + 0.28 * pit * mortar
    albedo = (0.86 + 0.26 * bt) * (0.74 + 0.26 * mortar) * (0.90 + 0.20 * pit)
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(1.08 - 0.14 * mortar + 0.16 * (pit - 0.5), 0.84, 1.22)
    save("w_masonry", albedo, rough, h, 0.30)


def w_cladding() -> None:
    # 16 vertical trapezoidal corrugated metal ribs + horizontal sheet seam
    phase = (x * 16.0) % 1.0
    rib = np.clip((0.5 - np.abs(phase - 0.5)) * 4.5, 0, 1)
    seam = np.exp(-((y - 0.5) / 0.008) ** 2)
    brush = tile_noise(32, 2, 151)
    weath = tile_noise(8, 3, 152)
    h = 0.82 * rib - 0.25 * seam + 0.08 * brush
    albedo = 0.90 + 0.18 * rib - 0.16 * seam + 0.08 * (weath - 0.5)
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(0.98 - 0.14 * rib + 0.18 * (weath - 0.5) + 0.16 * seam, 0.76, 1.22)
    save("w_cladding", albedo, rough, h, 0.36)


def w_bark() -> None:
    warp = tile_noise(8, 3, 161) * 1.8
    furrow = 0.5 + 0.5 * np.sin(2 * np.pi * (x * 18.0 + warp))
    furrow = furrow ** 0.7
    plates = tile_noise(12, 3, 162)
    crack_h = (np.abs(((y * 10.0 + 0.6 * warp) % 1.0) - 0.5) > 0.45).astype(np.float32)
    fine = tile_noise(64, 2, 163)
    h = 0.62 * furrow + 0.24 * plates - 0.22 * crack_h + 0.14 * fine
    albedo = (0.72 + 0.48 * furrow) * (0.86 + 0.28 * plates) * (1.0 - 0.22 * crack_h)
    albedo *= 1.0 / max(float(np.mean(albedo)), 1e-6)
    rough = np.clip(1.06 - 0.12 * furrow + 0.14 * (fine - 0.5), 0.88, 1.22)
    save("w_bark", albedo, rough, h, 0.46)


def main() -> None:
    OUT.mkdir(exist_ok=True)
    for f in (carbon, plastic, brushed, leather, fabric, peel, sidewall, tread, disc,
              w_asphalt, w_gravel, w_grass, w_concrete, w_masonry, w_cladding, w_bark):
        f()
    print("wrote", ", ".join(LAYERS + WORLD_LAYERS), "to", OUT)


if __name__ == "__main__":
    main()
