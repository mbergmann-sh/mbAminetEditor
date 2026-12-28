#!/usr/bin/env python3
# Erzeugt das Programmsymbol (PNG, ICO, ICNS). Benötigt numpy und Pillow.
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import numpy as np
from PIL import Image

SIZE, SS = 1024, 2                      # Kantenlänge, Kantenglättung
n = SIZE * SS
here = os.path.dirname(os.path.abspath(__file__))
y, x = np.mgrid[0:n, 0:n].astype(np.float32)
x = (x + .5) / n * 2 - 1
y = (y + .5) / n * 2 - 1

# Kachel mit abgerundeten Ecken, außen transparent
half, radius = .92, .36
dx, dy = np.abs(x) - (half - radius), np.abs(y) - (half - radius)
dist = np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - radius
inside = dist <= 0

rgb = np.empty((n, n, 3), np.float32)
rgb[:] = (174, 174, 174)
rgb *= (1.06 - .10 * (y[..., None] + 1) / 2)
# Violettes Gitter wie in der Boing-Demo
step, width = .23, .011
grid = (np.abs((x + step / 2) % step - step / 2) < width) | (np.abs((y + step / 2) % step - step / 2) < width)
rgb[grid] = (150, 40, 160)

R, cx, cy = .62, -.03, -.02
shadow = np.hypot(x - cx - .13, y - cy - .06) < R
rgb[shadow] *= .55

# Kugel: Schachbrett aus Längen- und Breitengraden, Achse geneigt
u, v = (x - cx) / R, (y - cy) / R
r2 = u * u + v * v
ball = r2 < 1
z = np.sqrt(np.clip(1 - r2, 0, 1))
t = np.radians(-17)
a = u * np.cos(t) + v * np.sin(t)
b = -u * np.sin(t) + v * np.cos(t)
lon = np.arctan2(a, z) + np.radians(9)
lat = np.arcsin(np.clip(b, -1, 1))
check = (np.floor(lon / (np.pi / 8)) + np.floor(lat / (np.pi / 8))) % 2 == 0
color = np.where(check[..., None], np.float32((226, 24, 20)), np.float32((250, 250, 250)))
light = np.clip(-.45 * u - .55 * v + .70 * z, 0, 1)
color = color * (.62 + .42 * light)[..., None] + 90 * (light ** 24)[..., None]
rgb[ball] = np.clip(color, 0, 255)[ball]

rgba = np.dstack([np.clip(rgb, 0, 255), inside * 255.0]).astype(np.uint8)
rgba[~inside] = 0
# Vormultipliziert verkleinern, damit an den Rändern kein dunkler Saum entsteht.
big = Image.fromarray(rgba, "RGBA")
icon = big.convert("RGBa").resize((SIZE, SIZE), Image.LANCZOS).convert("RGBA")


def scaled(s):
    return icon.convert("RGBa").resize((s, s), Image.LANCZOS).convert("RGBA")


scaled(256).save(os.path.join(here, "mbamineteditor.png"))
icon.save(os.path.join(here, "mbAminetEditor-1024.png"))
sizes = [16, 24, 32, 48, 64, 128, 256]
scaled(256).save(os.path.join(here, "mbAminetEditor.ico"), sizes=[(s, s) for s in sizes], bitmap_format="bmp",
                 append_images=[scaled(s) for s in sizes[:-1]])
icon.save(os.path.join(here, "mbAminetEditor.icns"), append_images=[scaled(s) for s in (16, 32, 64, 128, 256, 512)])
