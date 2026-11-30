"""Generates every image needed for the MSIX package and the Microsoft Store listing.

Run:  python tools/generate_msix_assets.py      (requires Pillow + numpy)

Output (committed to the repo, so CI does not need Python):
  msix/Assets/   tile / app-list / store / splash logos in all scales and target sizes
  store/images/  Partner Center listing images (1:1 logos, box art, posters, hero art)

The artwork is the same logo as resources/icons/logo.png (see logo() in generate_icons.py), re-drawn at 2048 px
so large sizes stay sharp.
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, ".."))
ASSETS = os.path.join(ROOT, "msix", "Assets")
STORE = os.path.join(ROOT, "store", "images")
os.makedirs(ASSETS, exist_ok=True)
os.makedirs(STORE, exist_ok=True)

M = 2048            # master canvas
K = M / 512.0       # scale from the 512-px design coordinates
BG1, BG2 = "#0F1730", "#1B1450"
FONTS = [
    "/usr/share/fonts/opentype/inter/Inter-Bold.otf",
    "C:/Windows/Fonts/segoeuib.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
]


def hexc(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def gradient(w, h, c1, c2, angle=60):
    a = math.radians(angle)
    dx, dy = math.cos(a), math.sin(a)
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    span = float(max(w, h))
    t = np.clip(((xs - w / 2) * dx + (ys - h / 2) * dy) / span + 0.5, 0.0, 1.0)
    c1, c2 = np.array(hexc(c1), np.float32), np.array(hexc(c2), np.float32)
    rgb = c1[None, None, :] + (c2 - c1)[None, None, :] * t[:, :, None]
    out = np.dstack([rgb, np.full((h, w), 255, np.float32)])
    return Image.fromarray(out.astype(np.uint8), "RGBA")


def mask(size=M):
    m = Image.new("L", (size, size), 0)
    return m, ImageDraw.Draw(m)


def filled(m, c1, c2, angle=60):
    layer = Image.new("RGBA", m.size, (0, 0, 0, 0))
    layer.paste(gradient(m.size[0], m.size[1], c1, c2, angle), (0, 0), m)
    return layer


def glow(img, color, radius, alpha):
    a = img.split()[3].filter(ImageFilter.GaussianBlur(radius * K))
    g = Image.new("RGBA", img.size, hexc(color) + (0,))
    g.putalpha(a.point(lambda v: min(255, v * alpha // 255)))
    return Image.alpha_composite(g, img)


def box(*v):
    return tuple(int(round(x * K)) for x in v)


def logo_master(with_tile=True):
    """The Tavrynexo logo: update ring + chip, optionally on its rounded dark tile."""
    out = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    if with_tile:
        m, d = mask()
        d.rounded_rectangle(box(16, 16, 496, 496), int(110 * K), fill=255)
        out.paste(gradient(M, M, BG1, BG2, 60), (0, 0), m)
    ring, dr = mask()
    dr.arc(box(86, 86, 426, 426), 20, 340, fill=255, width=int(46 * K))
    ex = 256 + 170 * math.cos(math.radians(340))
    ey = 256 + 170 * math.sin(math.radians(340))
    dr.polygon([(int((ex - 62) * K), int((ey - 48) * K)), (int((ex + 64) * K), int((ey - 30) * K)),
                (int((ex + 6) * K), int((ey + 70) * K))], fill=255)
    out = Image.alpha_composite(out, glow(filled(ring, "#33D6FF", "#9B5CFF", 40), "#33D6FF", 16, 140))
    chip, dc = mask()
    dc.rounded_rectangle(box(190, 190, 322, 322), int(22 * K), fill=255)
    for i in range(3):
        o = 208 + i * 40
        for b in ((o, 164, o + 16, 190), (o, 322, o + 16, 348), (164, o, 190, o + 16), (322, o, 348, o + 16)):
            dc.rectangle(box(*b), fill=255)
    return Image.alpha_composite(out, filled(chip, "#FFFFFF", "#B7C6FF", 60))


TILE = logo_master(True)
MARK = logo_master(False)


def fit(img, w, h=None):
    h = h or w
    return img.resize((w, h), Image.LANCZOS)


def font(px):
    for p in FONTS:
        if os.path.exists(p):
            return ImageFont.truetype(p, px)
    return ImageFont.load_default()


def save(img, folder, name):
    img.save(os.path.join(folder, name), optimize=True)


def canvas(w, h):
    return gradient(w, h, BG1, BG2, 60)


def place_mark(cv, cx, cy, size):
    m = fit(MARK, size)
    cv.alpha_composite(m, (int(cx - size / 2), int(cy - size / 2)))


def text_center(cv, text, cx, cy, px, fill=(255, 255, 255, 255)):
    d = ImageDraw.Draw(cv)
    f = font(px)
    bb = d.textbbox((0, 0), text, font=f)
    d.text((cx - (bb[2] - bb[0]) / 2 - bb[0], cy - (bb[3] - bb[1]) / 2 - bb[1]), text, font=f, fill=fill)


def branded(w, h, vertical=True, title="Tavrynexo Driver Updater"):
    cv = canvas(w, h)
    if vertical:
        s = int(min(w * 0.72, h * 0.5))
        place_mark(cv, w / 2, h * 0.42, s)
        text_center(cv, "Tavrynexo", w / 2, h * 0.42 + s / 2 + h * 0.07, int(w * 0.105))
        text_center(cv, "Driver Updater", w / 2, h * 0.42 + s / 2 + h * 0.07 + w * 0.13, int(w * 0.075), (183, 198, 255, 255))
    else:
        s = int(h * 0.62)
        place_mark(cv, w * 0.27, h / 2, s)
        text_center(cv, "Tavrynexo", w * 0.66, h * 0.44, int(h * 0.13))
        text_center(cv, "Driver Updater", w * 0.66, h * 0.58, int(h * 0.085), (183, 198, 255, 255))
    return cv


count = 0

# ---- MSIX assets ---------------------------------------------------------------------------------------------
SCALES = [100, 125, 150, 200, 400]


def scaled(name, bw, bh, maker):
    global count
    for sc in SCALES:
        w, h = round(bw * sc / 100), round(bh * sc / 100)
        save(maker(w, h), ASSETS, f"{name}.scale-{sc}.png")
        count += 1
    save(maker(bw, bh), ASSETS, f"{name}.png")      # unqualified fallback
    count += 1


def square_tile(w, h):
    return fit(TILE, w, h)


def wide_tile(w, h):
    cv = canvas(w, h)
    place_mark(cv, w / 2, h / 2, int(h * 0.74))
    return cv


scaled("Square44x44Logo", 44, 44, square_tile)
scaled("Square71x71Logo", 71, 71, square_tile)
scaled("Square150x150Logo", 150, 150, square_tile)
scaled("Square310x310Logo", 310, 310, square_tile)
scaled("Wide310x150Logo", 310, 150, wide_tile)
scaled("StoreLogo", 50, 50, square_tile)
scaled("SplashScreen", 620, 300, wide_tile)

for ts in (16, 24, 32, 48, 256):      # taskbar / title bar / Start list / Alt+Tab
    for alt in ("", "_altform-unplated", "_altform-lightunplated"):
        suffix = alt   # Microsoft naming: ..._altform-unplated
        save(fit(TILE, ts), ASSETS, f"Square44x44Logo.targetsize-{ts}{suffix}.png")
        count += 1

# ---- Partner Center listing images ---------------------------------------------------------------------------
store = [
    ("logo_1x1_300.png", fit(TILE, 300)),
    ("logo_1x1_150.png", fit(TILE, 150)),
    ("logo_1x1_71.png", fit(TILE, 71)),
    ("box_art_1x1_1080x1080.png", branded(1080, 1080)),
    ("poster_2x3_720x1080.png", branded(720, 1080)),
    ("poster_9x16_1440x2560.png", branded(1440, 2560)),
    ("hero_16x9_1920x1080.png", branded(1920, 1080, vertical=False)),
]
for name, img in store:
    save(img, STORE, name)

print(f"MSIX assets: {count} files -> {ASSETS}")
print(f"Store images: {len(store)} files -> {STORE}")
