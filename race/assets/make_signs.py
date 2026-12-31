#!/usr/bin/env python3
"""The boards' and banners' pictures: textures/signs.png, 2048x2048 (race/sim/Scenery.cpp signCell has the same places).

Twelve adverts of 1024x256 in two columns from the top; from y 1536 the lines over the road, 1024x102: SECTOR 2 and 3,
SPLIT 1 and 2; from y 1740 two strips of 2048x109 for a footbridge; at y 1960 the start's, 1024x64.
Most names are the liveries' (make_livery.py); four are car makers, with the marks their cars carry (race/sim/BrandMark.h). All invented (GOALS N4). Set in Noto Sans (SIL Open Font License 1.1)."""
import math
import os
import re
from PIL import Image, ImageDraw, ImageFont

D = "/usr/share/fonts/truetype/noto/"
BLACK, ITALIC, COND, XCOND = ("NotoSans-Black.ttf", "NotoSans-BlackItalic.ttf", "NotoSans-CondensedBlack.ttf", "NotoSans-ExtraCondensedBlack.ttf")
S = 2  # drawn at twice the size


def text(im, s, face, box, col, align="c"):
    x, y, w, h = [v * S for v in box]
    f = ImageFont.truetype(D + face, 300)
    b = f.getbbox(s)
    t = Image.new("L", (b[2] - b[0], b[3] - b[1]))
    ImageDraw.Draw(t).text((-b[0], -b[1]), s, font=f, fill=255)
    k = min(w / t.width, h / t.height)
    t = t.resize((max(1, int(t.width * k)), max(1, int(t.height * k))), Image.LANCZOS)
    px = x + {"l": 0, "c": (w - t.width) // 2, "r": w - t.width}[align]
    im.paste(Image.new("RGB", t.size, col), (int(px), int(y + (h - t.height) // 2)), t)


MARKS = {make: [[tuple(map(float, c.split(","))) for c in p.split()] for p in shapes.split(";")] for make, shapes in re.findall(
    r'\{"(\w+)", "([^"]+)"\}', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../sim/BrandMark.h")).read())}


def advert(i, W=1024, H=256):
    """name, small line, ground, ink, second colour, face, badge"""
    A = [("TARNWICK TYRES", "GRIP, WET OR DRY", (20, 20, 22), (245, 190, 20), (245, 190, 20), ITALIC, "ring"),
         ("VELMOR OILS", "", (178, 22, 28), (245, 243, 238), (250, 205, 40), BLACK, "drop"),
         ("HALVIC BRAKES", "LATER. EVERY TIME.", (238, 238, 234), (24, 26, 30), (208, 30, 34), COND, "disc"),
         ("OSTERLO TOOLS", "", (12, 60, 128), (244, 244, 240), (238, 120, 24), XCOND, "bars"),
         ("QUIRREL FUELS", "", (10, 98, 62), (246, 246, 240), (240, 212, 50), ITALIC, "slash"),
         ("PELLOW RADIO", "TRACKSIDE ON 97.4", (246, 208, 28), (22, 24, 34), (200, 34, 60), BLACK, "waves"),
         ("BRANNOCK", "BUILT TO CARRY ON", (28, 34, 40), (240, 238, 230), (236, 150, 34), BLACK, "Brannock"),
         ("TAVORI", "", (242, 242, 238), (200, 26, 32), (200, 26, 32), ITALIC, "Tavori"),
         ("HALDEN", "QUIETLY SURE", (18, 48, 92), (240, 242, 244), (176, 200, 222), COND, "Halden"),
         ("MERROW", "GRAND TOURERS", (16, 58, 50), (232, 220, 188), (214, 176, 96), COND, "Merrow"),
         ("SPARROWGATE", "BUILDING SOCIETY", (44, 24, 84), (246, 244, 250), (250, 120, 90), COND, "wedge"),
         ("GRUNDLE BEARINGS", "", (206, 210, 212), (176, 24, 30), (40, 44, 50), COND, "disc")]
    name, small, bg, ink, two, face, badge = A[i]
    im = Image.new("RGB", (W * S, H * S), bg)
    d = ImageDraw.Draw(im)
    c, r = (128 * S, 128 * S), 84 * S
    left = 236
    if badge == "ring":
        d.ellipse([c[0] - r, c[1] - r, c[0] + r, c[1] + r], outline=two, width=26 * S)
        d.ellipse([c[0] - r // 3, c[1] - r // 3, c[0] + r // 3, c[1] + r // 3], fill=two)
    elif badge == "disc":
        d.ellipse([c[0] - r, c[1] - r, c[0] + r, c[1] + r], fill=two)
        d.ellipse([c[0] - r // 3, c[1] - r // 3, c[0] + r // 3, c[1] + r // 3], fill=bg)
        for k in range(8):
            a = k * math.pi / 4
            p = (c[0] + 0.67 * r * math.cos(a), c[1] + 0.67 * r * math.sin(a))
            d.ellipse([p[0] - 9 * S, p[1] - 9 * S, p[0] + 9 * S, p[1] + 9 * S], fill=bg)
    elif badge == "drop":
        d.ellipse([c[0] - 58 * S, c[1] - 24 * S, c[0] + 58 * S, c[1] + 92 * S], fill=two)
        d.polygon([(c[0], c[1] - 100 * S), (c[0] - 54 * S, c[1] + 12 * S), (c[0] + 54 * S, c[1] + 12 * S)], fill=two)
    elif badge == "bars":
        for k in range(4):
            d.rectangle([(44 + 44 * k) * S, (190 - 40 * k) * S, (76 + 44 * k) * S, 212 * S], fill=two)
    elif badge == "slash":
        for k in range(3):
            x = (40 + 58 * k) * S
            d.polygon([(x, H * S), (x + 34 * S, H * S), (x + 124 * S, 0), (x + 90 * S, 0)], fill=two)
        left = 300
    elif badge == "waves":
        for k in range(1, 4):
            q = 32 * k * S
            d.arc([60 * S - q, c[1] - q, 60 * S + q, c[1] + q], -55, 55, fill=two, width=14 * S)
        d.ellipse([46 * S, c[1] - 14 * S, 74 * S, c[1] + 14 * S], fill=two)
        left = 200
    elif badge in MARKS:
        for p in MARKS[badge]:
            d.polygon([(c[0] + 88 * S * x, c[1] - 88 * S * y) for x, y in p], fill=two)
    elif badge == "wedge":
        d.polygon([(0, 0), (190 * S, 0), (110 * S, H * S), (0, H * S)], fill=two)
    elif badge == "frame":
        d.rectangle([14 * S, 14 * S, (W - 14) * S, (H - 14) * S], outline=two, width=6 * S)
        left = 50
    w = W - left - 44
    if small:
        text(im, name, face, (left, 34, w, 124), ink)
        text(im, small, COND, (left, 178, w, 40), two if badge != "wedge" else ink)
    else:
        text(im, name, face, (left, 52, w, 152), ink)
    return im.resize((W, H), Image.LANCZOS)


def line(s, bg, ink, W, H, chequer=False):
    im = Image.new("RGB", (W * S, H * S), bg)
    d = ImageDraw.Draw(im)
    edge = 0
    if chequer:
        q = H * S // 4
        edge = 8 * q // S
        for side in (0, 1):
            for i in range(8):
                for j in range(4):
                    x = i * q if side == 0 else W * S - (i + 1) * q
                    d.rectangle([x, j * q, x + q - 1, j * q + q - 1], fill=(240, 240, 236) if (i + j) % 2 else (16, 16, 18))
    text(im, s, BLACK, (edge + 20, H * 0.16, W - 2 * edge - 40, H * 0.68), ink)
    return im.resize((W, H), Image.LANCZOS)


sheet = Image.new("RGB", (2048, 2048), (128, 128, 128))
ads = [advert(i) for i in range(12)]
for i, a in enumerate(ads):
    sheet.paste(a, ((i % 2) * 1024, (i // 2) * 256))
for i, s in enumerate(["SECTOR 2", "SECTOR 3", "SPLIT 1", "SPLIT 2"]):
    sheet.paste(line(s, (244, 196, 24), (20, 20, 24), 1024, 102, True), ((i % 2) * 1024, 1536 + (i // 2) * 102))
for k, pick in enumerate(([0, 0, 1, 0, 0], [3, 3, 9, 3, 3])):
    x = 0
    for n in pick:
        a = ads[n].resize((410, 109), Image.LANCZOS)
        sheet.paste(a, (x, 1740 + k * 110))
        x += 409
sheet.paste(line("START  ·  FINISH", (18, 20, 26), (244, 244, 240), 1024, 64, True), (0, 1960))
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures", "signs.png")
sheet.save(out, optimize=True)
print(out, os.path.getsize(out))
