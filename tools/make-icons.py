#!/usr/bin/env python3
"""Makes the app's pictures (needs Pillow). The results are in the repository, so this is only needed to change them.

The unit scales the whole canvas, so what is drawn in assets/ takes up only 68 % of it, as in Homebrew and Weather: SIZES.
The other icons in qml/icons/ are Google's, in white."""
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZES = {"app_pane": (84, 56), "icon": (84, 56), "mini": (80, 54), "tile_icon": (176, 120)}      # canvas, drawing
WHITE = (255, 255, 255, 255)


def garage(n, open_):
    im = Image.new("RGBA", (n * 4, n * 4))
    d, u = ImageDraw.Draw(im), n * 4 / 24
    p = lambda *a: [(x * u, y * u) for x, y in a]
    d.polygon(p((12, 2.6), (22, 8.4), (22, 21), (19, 21), (19, 10), (5, 10), (5, 21), (2, 21), (2, 8.4)), fill=WHITE)
    for k in range(1 if open_ else 4):
        d.rectangle((6.4 * u, (11.4 + k * 2.5) * u, 17.6 * u, (13 + k * 2.5) * u), fill=WHITE)
    return im.resize((n, n), Image.LANCZOS)


def app_icon(canvas, size):
    s = size * 4
    im = Image.new("RGBA", (s, s))
    for y in range(s):
        ImageDraw.Draw(im).line((0, y, s, y), fill=tuple(int(a + (b - a) * y / s) for a, b in zip((52, 152, 219), (26, 82, 148))) + (255,))
    p = garage(int(s * .72), False); im.alpha_composite(p, (int(s * .14), int(s * .13)))
    m = Image.new("L", (s, s)); ImageDraw.Draw(m).rounded_rectangle((0, 0, s - 1, s - 1), s * .22, fill=255); im.putalpha(m)
    out = Image.new("RGBA", (canvas, canvas))
    out.alpha_composite(im.resize((size, size), Image.LANCZOS), ((canvas - size) // 2,) * 2)
    return out


for name, open_ in (("garage", False), ("garage_open", True)):
    garage(96, open_).save(os.path.join(HERE, "qml", "icons", name + ".png"), optimize=True)
for name, (canvas, size) in SIZES.items():
    app_icon(canvas, size).save(os.path.join(HERE, "assets", name + ".png"), optimize=True)
