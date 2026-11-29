"""Generates the colored icon set (PNG) and the multi-size application icon (ICO).

Run:  python tools/generate_icons.py      (requires Pillow)
Output goes to resources/icons. The generated files are committed to the repo,
so CI does not need Python to build the application.
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

S = 512      # supersampled canvas
OUT = 128    # final PNG size
HERE = os.path.dirname(os.path.abspath(__file__))
DST = os.path.join(HERE, "..", "resources", "icons")
os.makedirs(DST, exist_ok=True)


def hexc(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def gradient(c1, c2, angle=60):
    a = math.radians(angle)
    dx, dy = math.cos(a), math.sin(a)
    g = Image.new("RGBA", (S, S))
    px = g.load()
    c1, c2 = hexc(c1), hexc(c2)
    for y in range(S):
        for x in range(S):
            t = ((x - S / 2) * dx + (y - S / 2) * dy) / S + 0.5
            t = max(0.0, min(1.0, t))
            px[x, y] = tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3)) + (255,)
    return g


def mask():
    m = Image.new("L", (S, S), 0)
    return m, ImageDraw.Draw(m)


def fill(m, c1, c2, angle=60):
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    layer.paste(gradient(c1, c2, angle), (0, 0), m)
    return layer


def solid(m, rgb):
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    layer.paste(tuple(rgb) + (255,), (0, 0), m)
    return layer


def glow(img, color, radius=18, alpha=110):
    a = img.split()[3].filter(ImageFilter.GaussianBlur(radius))
    g = Image.new("RGBA", (S, S), hexc(color) + (0,))
    g.putalpha(a.point(lambda v: min(255, v * alpha // 255)))
    return Image.alpha_composite(g, img)


def finish(img, name, glow_color=None):
    if glow_color:
        img = glow(img, glow_color)
    img.resize((OUT, OUT), Image.LANCZOS).save(os.path.join(DST, name + ".png"))
    return img


def rr(d, box, r):
    d.rounded_rectangle(box, r, fill=255)


# ---- navigation icons -----------------------------------------------------
def overview():
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    tiles = [((70, 70, 240, 240), "#4FC3FF", "#2B7BFF"), ((272, 70, 442, 240), "#B388FF", "#7C4DFF"),
             ((70, 272, 240, 442), "#3DF2C4", "#14B8A6"), ((272, 272, 442, 442), "#FFC857", "#FF8A3D")]
    for box, a, b in tiles:
        m, d = mask()
        rr(d, box, 44)
        out = Image.alpha_composite(out, fill(m, a, b))
    finish(out, "overview", "#4FC3FF")


def scan():
    m, d = mask()
    d.ellipse((60, 60, 340, 340), fill=255)
    d.ellipse((118, 118, 282, 282), fill=0)
    d.line((300, 300, 430, 430), fill=255, width=64)
    d.ellipse((398, 398, 462, 462), fill=255)
    base = fill(m, "#5CE1FF", "#3B6BFF")
    m2, d2 = mask()
    d2.ellipse((150, 150, 250, 250), fill=255)
    base = Image.alpha_composite(base, fill(m2, "#7CFFD9", "#2BD9A0"))
    finish(base, "scan", "#5CE1FF")


def backup():
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    for i, (a, b) in enumerate([("#14B88A", "#0E8F6C"), ("#1CC9A0", "#14B88A"), ("#3DF2C4", "#1CC9A0")]):
        y = 330 - i * 120
        m, d = mask()
        d.rectangle((70, y, 442, y + 90), fill=255)
        d.ellipse((70, y - 45, 442, y + 45), fill=255)
        d.ellipse((70, y + 45, 442, y + 135), fill=255)
        d.rectangle((70, y + 40, 442, y + 90), fill=255)
        out = Image.alpha_composite(out, fill(m, a, b))
        top, dt = mask()
        dt.ellipse((70, y - 45, 442, y + 45), fill=255)
        hi = Image.new("RGBA", (S, S), (255, 255, 255, 0))
        hi.putalpha(top.point(lambda v: v * 60 // 255))
        out = Image.alpha_composite(out, hi)
    finish(out, "backup", "#2BD9A0")


def restore():
    m, d = mask()
    d.arc((60, 60, 452, 452), 40, 320, fill=255, width=62)
    ex = 256 + 196 * math.cos(math.radians(320))
    ey = 256 + 196 * math.sin(math.radians(320))
    d.polygon([(ex - 80, ey - 60), (ex + 90, ey - 30), (ex - 10, ey + 100)], fill=255)
    d.line((256, 160, 256, 262), fill=255, width=40)
    d.line((256, 262, 326, 304), fill=255, width=40)
    finish(fill(m, "#FFD166", "#FF7A3D", 120), "restore", "#FFB020")


def gear(cx, cy, r_out, r_in, teeth, d):
    pts = []
    for i in range(teeth * 2):
        a = math.pi * i / teeth
        r = r_out if i % 2 == 0 else r_in
        a1, a2 = a - math.pi / teeth * 0.45, a + math.pi / teeth * 0.45
        pts += [(cx + r * math.cos(a1), cy + r * math.sin(a1)), (cx + r * math.cos(a2), cy + r * math.sin(a2))]
    d.polygon(pts, fill=255)


def settings():
    m, d = mask()
    gear(256, 256, 215, 165, 8, d)
    d.ellipse((90, 90, 422, 422), fill=255)
    d.ellipse((176, 176, 336, 336), fill=0)
    finish(fill(m, "#C77DFF", "#FF5FA2", 70), "settings", "#C77DFF")


# ---- device class icons ---------------------------------------------------
def display():
    m, d = mask()
    rr(d, (50, 80, 462, 360), 36)
    rr(d, (210, 360, 302, 420), 10)
    rr(d, (130, 410, 382, 450), 20)
    base = fill(m, "#6AA8FF", "#8B5CF6")
    m2, d2 = mask()
    rr(d2, (82, 112, 430, 328), 18)
    scr = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    scr.paste(gradient("#101A33", "#1C2E66", 80), (0, 0), m2)
    finish(Image.alpha_composite(base, scr), "display", "#6AA8FF")


def audio():
    m, d = mask()
    d.polygon([(60, 190), (160, 190), (270, 90), (270, 422), (160, 322), (60, 322)], fill=255)
    for r in (120, 190):
        d.arc((270 - r, 256 - r, 270 + r, 256 + r), -45, 45, fill=255, width=36)
    finish(fill(m, "#FF7AB6", "#FF9E4D", 40), "audio", "#FF7AB6")


def network():
    m, d = mask()
    for r in (110, 190, 270):
        d.arc((256 - r, 380 - r, 256 + r, 380 + r), 228, 312, fill=255, width=50)
    d.ellipse((216, 340, 296, 420), fill=255)
    finish(fill(m, "#4DF0C8", "#35A7FF", 80), "network", "#4DF0C8")


def usb():
    m, d = mask()
    rr(d, (130, 40, 382, 250), 30)
    rr(d, (150, 230, 362, 330), 20)
    rr(d, (206, 320, 306, 470), 16)
    base = fill(m, "#FFD166", "#FF8A3D", 80)
    m2, d2 = mask()
    rr(d2, (180, 80, 232, 160), 8)
    rr(d2, (280, 80, 332, 160), 8)
    finish(Image.alpha_composite(base, solid(m2, (40, 28, 10))), "usb", "#FFB020")


def storage():
    m, d = mask()
    rr(d, (50, 120, 462, 392), 44)
    base = fill(m, "#4FE3C1", "#2B8CFF", 70)
    m2, d2 = mask()
    rr(d2, (90, 300, 330, 340), 12)
    d2.ellipse((380, 298, 420, 338), fill=255)
    finish(Image.alpha_composite(base, solid(m2, (12, 30, 48))), "storage", "#4FE3C1")


def inputdev():
    m, d = mask()
    d.rounded_rectangle((120, 40, 392, 472), 130, fill=255)
    base = fill(m, "#B388FF", "#5C7CFF", 80)
    m2, d2 = mask()
    d2.line((256, 40, 256, 240), fill=255, width=14)
    d2.line((120, 240, 392, 240), fill=255, width=14)
    d2.rounded_rectangle((232, 110, 280, 190), 20, fill=255)
    finish(Image.alpha_composite(base, solid(m2, (20, 20, 60))), "input", "#B388FF")


def chip():
    m, d = mask()
    rr(d, (110, 110, 402, 402), 38)
    for i in range(4):
        o = 150 + i * 62
        for box in ((o, 50, o + 28, 110), (o, 402, o + 28, 462), (50, o, 110, o + 28), (402, o, 462, o + 28)):
            d.rectangle(box, fill=255)
    base = fill(m, "#7C8CFF", "#C26BFF", 60)
    m2, d2 = mask()
    rr(d2, (180, 180, 332, 332), 20)
    core = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    core.paste(gradient("#1B1F4A", "#2F2A6E", 60), (0, 0), m2)
    finish(Image.alpha_composite(base, core), "chip", "#7C8CFF")


# ---- status / hero --------------------------------------------------------
def ok():
    m, d = mask()
    d.ellipse((40, 40, 472, 472), fill=255)
    base = fill(m, "#52F2A0", "#14B86A")
    m2, d2 = mask()
    d2.line((140, 270, 225, 355), fill=255, width=58)
    d2.line((225, 355, 375, 175), fill=255, width=58)
    for p in ((140, 270), (225, 355), (375, 175)):
        d2.ellipse((p[0] - 29, p[1] - 29, p[0] + 29, p[1] + 29), fill=255)
    finish(Image.alpha_composite(base, solid(m2, (255, 255, 255))), "ok", "#52F2A0")


def warn():
    m, d = mask()
    d.polygon([(256, 40), (480, 440), (32, 440)], fill=255)
    m = m.filter(ImageFilter.GaussianBlur(5)).point(lambda v: 255 if v > 128 else 0)
    base = fill(m, "#FFD166", "#FF7A3D", 80)
    m2, d2 = mask()
    d2.rounded_rectangle((232, 160, 280, 320), 20, fill=255)
    d2.ellipse((228, 345, 284, 401), fill=255)
    finish(Image.alpha_composite(base, solid(m2, (60, 25, 5))), "warn", "#FFB020")


def shield():
    m, d = mask()
    d.polygon([(256, 30), (450, 100), (450, 270), (256, 482), (62, 270), (62, 100)], fill=255)
    base = fill(m, "#4FC3FF", "#8B5CF6", 70)
    m2, d2 = mask()
    d2.line((165, 255, 235, 325), fill=255, width=44)
    d2.line((235, 325, 350, 190), fill=255, width=44)
    for p in ((165, 255), (235, 325), (350, 190)):
        d2.ellipse((p[0] - 22, p[1] - 22, p[0] + 22, p[1] + 22), fill=255)
    finish(Image.alpha_composite(base, solid(m2, (255, 255, 255))), "shield", "#8B5CF6")


def logo():
    bg = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    m, d = mask()
    rr(d, (16, 16, 496, 496), 110)
    bg.paste(gradient("#0F1730", "#1B1450", 60), (0, 0), m)
    ring, dr = mask()
    dr.arc((86, 86, 426, 426), 20, 340, fill=255, width=46)
    ex = 256 + 170 * math.cos(math.radians(340))
    ey = 256 + 170 * math.sin(math.radians(340))
    dr.polygon([(ex - 62, ey - 48), (ex + 64, ey - 30), (ex + 6, ey + 70)], fill=255)
    lay = glow(fill(ring, "#33D6FF", "#9B5CFF", 40), "#33D6FF", 16, 140)
    out = Image.alpha_composite(bg, lay)
    m2, d2 = mask()
    rr(d2, (190, 190, 322, 322), 22)
    for i in range(3):
        o = 208 + i * 40
        for box in ((o, 164, o + 16, 190), (o, 322, o + 16, 348), (164, o, 190, o + 16), (322, o, 348, o + 16)):
            d2.rectangle(box, fill=255)
    out = Image.alpha_composite(out, fill(m2, "#FFFFFF", "#B7C6FF", 60))
    big = out.resize((256, 256), Image.LANCZOS)
    big.save(os.path.join(DST, "logo.png"))
    big.save(os.path.join(DST, "app.ico"), format="ICO",
             sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])


if __name__ == "__main__":
    for fn in (overview, scan, backup, restore, settings, display, audio, network, usb,
               storage, inputdev, chip, ok, warn, shield, logo):
        fn()
        print("generated", fn.__name__)
