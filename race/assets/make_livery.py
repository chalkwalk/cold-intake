#!/usr/bin/env python3
"""The liveries' glyph sheet (race/sim/Livery): textures/livery.png, 2048x2048, white on black.

Digits 0-9 in cells of 200x288 along the top, then sponsors' names in two columns of 1024x140 from y 320.
The names are invented (GOALS N4: no real liveries). Set in Noto Sans (SIL Open Font License 1.1)."""
import os
from PIL import Image, ImageDraw, ImageFont

D = "/usr/share/fonts/truetype/noto/"
NAMES = ["TARNWICK TYRES", "VELMOR OILS", "HALVIC BRAKES", "OSTERLO TOOLS", "QUIRREL FUELS", "PELLOW RADIO",
         "BRASKET & SON", "ZANDRIL", "MORVEL", "KETTRICK", "ORLUND", "FENNOWAY",
         "SPARROWGATE", "TIVOLEX", "GRUNDLE BEARINGS", "NIMBRO"]
FACES = ["NotoSans-CondensedBlack.ttf", "NotoSans-BlackItalic.ttf", "NotoSans-ExtraCondensedBlack.ttf", "NotoSans-Black.ttf"]


def fitted(text, face, w, h):
    """text drawn as large as fits w x h, trimmed to its ink"""
    f = ImageFont.truetype(D + face, 400)
    x0, y0, x1, y1 = f.getbbox(text)
    im = Image.new("L", (x1 - x0 + 8, y1 - y0 + 8))
    ImageDraw.Draw(im).text((4 - x0, 4 - y0), text, font=f, fill=255)
    im = im.crop(im.getbbox())
    s = min(w / im.width, h / im.height)
    return im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)


sheet = Image.new("L", (2048, 2048))
for d in range(10):
    g = fitted(str(d), "NotoSans-CondensedBlack.ttf", 188, 272)
    sheet.paste(g, (d * 200 + (200 - g.width) // 2, (288 - g.height) // 2))
for i, name in enumerate(NAMES):
    g = fitted(name, FACES[i % len(FACES)], 1000, 116)
    sheet.paste(g, ((i % 2) * 1024 + (1024 - g.width) // 2, 320 + (i // 2) * 140 + (140 - g.height) // 2))
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures", "livery.png")
sheet.save(out, optimize=True)
print(out, os.path.getsize(out))
