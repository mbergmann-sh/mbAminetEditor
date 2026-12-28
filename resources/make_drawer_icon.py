#!/usr/bin/env python3
# Erzeugt drawer.info, das Schubladen-Icon für Verzeichnisse ohne eigenes Icon.
# Die Datei enthält zwei Fassungen:
# - klassisches Planar-Icon in vier Farben, lesbar ab AmigaOS 2.0,
#   Aufbau nach workbench/workbench.h und intuition/intuition.h (NDK)
# - farbiges Icon (FORM ICON) für AmigaOS 3.5 und neuer: Schublade mit Boing Ball
# Aufruf: make_drawer_icon.py [vorschau.png], braucht Pillow und NumPy.
# SPDX-License-Identifier: GPL-3.0-or-later
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

W, H = 58, 26
GREY, BLACK, WHITE, BLUE = range(4)     # Farben der Workbench ab 2.0
NO_ICON_POSITION = 0x80000000
WBDRAWER = 2


def rect(p, x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            p[y][x] = c


def bevel(p, x0, y0, x1, y1, face, light=WHITE, dark=BLACK):
    rect(p, x0, y0, x1, y1, face)
    rect(p, x0, y0, x1, y0, light)
    rect(p, x0, y0, x0, y1, light)
    rect(p, x0, y1, x1, y1, dark)
    rect(p, x1, y0, x1, y1, dark)


def drawer(is_open):
    p = [[GREY] * W for _ in range(H)]
    bevel(p, 0, 2, W - 5, H - 5, GREY)                 # Gehäuse
    if is_open:
        rect(p, 4, 5, W - 9, 13, BLACK)                # Blick in die Schublade
        for x in range(9, W - 14, 6):                  # Karteikarten
            rect(p, x, 7, x + 3, 13, WHITE)
        bevel(p, 2, 13, W - 3, H - 1, BLUE)            # herausgezogene Front
        handle = 18
    else:
        bevel(p, 4, 6, W - 9, H - 8, BLUE)             # geschlossene Front
        handle = 11
    mid = W // 2 - (0 if is_open else 2)
    bevel(p, mid - 7, handle, mid + 7, handle + 3, GREY)
    return p


def image(p):
    out = struct.pack(">hhhhhIBBI", 0, 0, W, H, 2, 1, 3, 0, 0)
    words = (W + 15) // 16
    for plane in range(2):
        for row in p:
            bits = 0
            for x in range(words * 16):
                bits = bits << 1 | ((row[x] >> plane & 1) if x < W else 0)
            out += bits.to_bytes(words * 2, "big")
    return out


def info():
    # DiskObject mit eingebettetem Gadget; Zeiger bedeuten nur "vorhanden".
    out = struct.pack(">HH", 0xE310, 1)
    out += struct.pack(">IhhhhHHHIIIiIHI", 0, 0, 0, W, H,
                       0x0006, 0x0001, 0x0001,         # zwei Bilder, RELVERIFY, BOOL
                       1, 1, 0, 0, 0, 0, 1)            # UserData 1: Icon ab OS 2.0
    out += struct.pack(">BBIIIIIIi", WBDRAWER, 0, 0, 0,
                       NO_ICON_POSITION, NO_ICON_POSITION, 1, 0, 0)
    # DrawerData: Fenster der Schublade
    out += struct.pack(">hhhhBBIIIIIIIhhHHHii", 50, 50, 400, 150, 255, 255, 0,
                       0x0200127F, 0, 0, 0, 0, 0, 90, 40, 0xFFFF, 0xFFFF, 1, 0, 0)
    out += image(drawer(False)) + image(drawer(True))
    out += struct.pack(">IH", 0, 0)                    # Anzeige wie voreingestellt
    return out


# --- Farbiges Icon -----------------------------------------------------------
# Wird in SCALE-facher Größe gezeichnet, verkleinert und auf 32 Farben gebracht.

CW, CH, SCALE = 46, 48, 12
ORIGIN_X, ORIGIN_Y = 16.0, 26.0
BOX_W, BOX_D, BOX_H = 27, 17, 17                # Breite, Tiefe, Höhe des Gehäuses
BACKGROUND = (228, 228, 228)                    # nur Palettenplatz 0, durchsichtig
TABS = [(250, 196, 60), (226, 60, 48), (80, 176, 96)]   # Kartenreiter


def project(x, y, z):
    """Schrägbild: x nach rechts, y zum Betrachter, z nach oben."""
    return ((ORIGIN_X + x * .93 - y * .52) * SCALE,
            (ORIGIN_Y + x * .20 + y * .40 - z * .98) * SCALE)


def quad(im, points, c0, c1):
    """Viereck mit Farbverlauf von der ersten zur dritten Ecke."""
    corners = [project(*p) for p in points]
    mask = Image.new("L", im.size, 0)
    ImageDraw.Draw(mask).polygon(corners, fill=255)
    start = np.array(corners[0])
    d = np.array(corners[2]) - start
    yy, xx = np.mgrid[0:im.size[1], 0:im.size[0]]
    t = np.clip(((xx - start[0]) * d[0] + (yy - start[1]) * d[1]) / (d @ d), 0, 1)[..., None]
    shade = np.array(c0) * (1 - t) + np.array(c1) * t
    im.paste(Image.fromarray(shade.astype("uint8")).convert("RGBA"), (0, 0), mask)


def line(im, points, color, width):
    ImageDraw.Draw(im).line([project(*p) for p in points], fill=color + (255,),
                            width=int(width * SCALE), joint="curve")


def box(im, x0, x1, y0, y1, z0, z1, top, front, side):
    quad(im, [(x1, y0, z1), (x1, y1, z1), (x1, y1, z0), (x1, y0, z0)], *side)
    quad(im, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], *top)
    quad(im, [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], *front)


def drawer_front(im, y):
    box(im, 1.2, BOX_W - 1.2, y, y + 2, 1.6, BOX_H - 2.6,
        ((206, 230, 252), (160, 200, 240)),
        ((128, 178, 232), (64, 114, 180)),
        ((50, 88, 146), (28, 58, 108)))
    y += 2
    left, right, top = 1.6, BOX_W - 1.6, BOX_H - 3
    line(im, [(left, y, 2), (left, y, top), (right, y, top)], (196, 224, 252), .9)
    line(im, [(left, y, 2), (right, y, 2), (right, y, top)], (36, 72, 128), .9)
    a, b, z = BOX_W * .32, BOX_W * .68, (BOX_H - 1) / 2          # Griff
    line(im, [(a, y + .5, z - .7), (b, y + .5, z - .7)], (24, 48, 92), 2.2)
    line(im, [(a, y + 1, z + .5), (b, y + 1, z + .5)], (158, 166, 182), 2.4)
    line(im, [(a, y + 1.2, z + 1.1), (b, y + 1.2, z + 1.1)], (255, 255, 255), 1.1)


def card(im, y, z, color, tab_x, tab_color):
    x0, x1 = 3.4, BOX_W - 3
    shadow = tuple(c + (s - c) * .45 for c, s in zip(color, (120, 130, 150)))
    quad(im, [(x0, y, z), (x1, y, z), (x1, y, 3), (x0, y, 3)], color, shadow)
    line(im, [(x0, y, z), (x1, y, z)], (255, 255, 255), .6)
    quad(im, [(tab_x, y, z + 2.2), (tab_x + 6, y, z + 2.2), (tab_x + 6, y, z), (tab_x, y, z)],
         tab_color, tab_color)


def boing_ball(im, cx, cy, radius):
    yy, xx = np.mgrid[0:im.size[1], 0:im.size[0]]
    u = (xx - cx * SCALE) / (radius * SCALE)
    v = (yy - cy * SCALE) / (radius * SCALE)
    q = u * u + v * v
    w = np.sqrt(np.clip(1 - q, 0, 1))
    tilt = math.radians(17)
    lat = np.arcsin(np.clip(-u * math.sin(tilt) + v * math.cos(tilt), -1, 1))
    lon = np.arctan2(u * math.cos(tilt) + v * math.sin(tilt), w) + .35
    red = (np.floor(lat / (math.pi / 4)) + np.floor(lon / (math.pi / 4))) % 2 == 0
    light = np.clip(.42 + .75 * (-u * .45 - v * .6 + w * .66), .3, 1.12)[..., None]
    color = np.where(red[..., None], np.array([232, 36, 28]), np.array([250, 250, 252])) * light
    pixels = np.array(im)
    ball = np.concatenate([np.clip(color, 0, 255), np.full(q.shape + (1,), 255)], 2)
    pixels[q < 1] = ball[q < 1].astype("uint8")
    return Image.fromarray(pixels)


def render(is_open):
    w, d, h = BOX_W, BOX_D, BOX_H
    im = Image.new("RGBA", (CW * SCALE, CH * SCALE), (0, 0, 0, 0))
    box(im, 0, w, 0, d, 0, h,
        ((178, 212, 246), (104, 154, 212)),
        ((104, 156, 216), (50, 96, 160)),
        ((62, 104, 164), (28, 58, 108)))
    line(im, [(0, d, h), (w, d, h), (w, 0, h)], (214, 234, 254), .8)
    line(im, [(w, d, h), (w, d, 0)], (92, 136, 194), .6)
    if is_open:
        out = d + 10
        quad(im, [(1.2, d, h - 2.6), (w - 1.2, d, h - 2.6), (w - 1.2, d, 1.6), (1.2, d, 1.6)],
             (18, 34, 66), (30, 54, 96))
        quad(im, [(1.8, d, h - 5), (1.8, out, h - 5), (1.8, out, 3), (1.8, d, 3)],
             (20, 40, 76), (20, 40, 76))
        card(im, d + 2, h - 1.6, (236, 238, 244), 5, TABS[0])
        card(im, d + 4.6, h - 2, (246, 246, 250), 11, TABS[1])
        card(im, d + 7.2, h - 2.4, (255, 255, 255), 17, TABS[2])
        quad(im, [(w - 1.6, d, h - 5.5), (w - 1.6, out, h - 5.5), (w - 1.6, out, 2), (w - 1.6, d, 2)],
             (74, 116, 176), (30, 62, 114))
        drawer_front(im, out)
    else:
        drawer_front(im, d)
    cx, cy = project(w * .56, d * .42, h)
    ImageDraw.Draw(im).ellipse([cx - 6.6 * SCALE, cy - 2.4 * SCALE, cx + 8 * SCALE, cy + 3 * SCALE],
                               fill=(58, 98, 156, 255))
    return boing_ball(im, cx / SCALE, cy / SCALE - 7.0, 8.0)


def shadow_pixel(solid, x, y):
    """Gerasterter Schatten rechts unterhalb der Figur, sonst durchsichtig."""
    def covered(k):
        return x >= k and y >= k and solid[y - k, x - k]

    even = (x + y) % 2 == 0
    if y > 14 and (covered(1) or covered(2)):
        if even or covered(1):
            return (70, 70, 78, 255)
    elif y > 14 and covered(3) and even:
        return (110, 110, 118, 255)
    return (0, 0, 0, 0)


def color_image(is_open):
    """RGBA-Pixel in Icon-Größe, Alpha nur 0 oder 255."""
    big = np.array(render(is_open)).astype(float)
    cells = big.reshape(CH, SCALE, CW, SCALE, 4).transpose(0, 2, 1, 3, 4).reshape(CH, CW, -1, 4)
    alpha = cells[..., 3]
    rgb = (cells[..., :3] * cells[..., 3:]).sum(2) / np.maximum(alpha.sum(2), 1)[..., None]
    solid = alpha.mean(2) / 255 >= .45
    pad = np.pad(solid, 1)
    dark = solid & ~(pad[2:, 1:-1] & pad[1:-1, 2:])              # Kante rechts und unten
    soft = solid & ~dark & ~(pad[:-2, 1:-1] & pad[1:-1, :-2])    # Kante links und oben
    rgb = np.where(dark[..., None], rgb * .38, rgb)
    rgb = np.where(soft[..., None], rgb * .72, rgb)
    out = np.zeros((CH, CW, 4), "uint8")
    for y in range(CH):
        for x in range(CW):
            if solid[y, x]:
                out[y, x] = [*np.clip(rgb[y, x], 0, 255).astype(int), 255]
            else:
                out[y, x] = shadow_pixel(solid, x, y)
    return out


def run_length(data, depth):
    """RLE der icon.library: Steuerbytes zu 8 Bit, Werte zu depth Bit, ohne Lücken."""
    def run(i):
        n = 1
        while i + n < len(data) and n < 128 and data[i + n] == data[i]:
            n += 1
        return n

    bits = ""
    i = 0
    while i < len(data):
        n = run(i)
        if n >= 3:
            bits += format(257 - n, "08b") + format(data[i], f"0{depth}b")
            i += n
        else:
            start = i
            while i < len(data) and i - start < 128 and run(i) < 3:
                i += 1
            bits += format(i - start - 1, "08b")
            bits += "".join(format(v, f"0{depth}b") for v in data[start:i])
    bits += "0" * (-len(bits) % 8)
    return int(bits, 2).to_bytes(len(bits) // 8, "big")


def chunk(name, data):
    return name + struct.pack(">I", len(data)) + data + b"\0" * (len(data) & 1)


def color_icon(images):
    """FORM ICON mit gemeinsamer Palette; gibt auch die Bilder in Palettenfarben zurück."""
    visible = np.concatenate([im[im[..., 3] > 0][:, :3] for im in images])
    reduced = Image.fromarray(visible[None]).quantize(28, method=Image.MEDIANCUT, kmeans=4)
    palette = np.vstack([[BACKGROUND], np.array(reduced.getpalette()[:84]).reshape(-1, 3), TABS])
    palette_data = run_length(palette.astype("uint8").tobytes(), 8)
    chunks, shown = b"", []
    for im in images:
        distance = ((im[..., None, :3].astype(int) - palette[None, None, 1:]) ** 2).sum(-1)
        index = distance.argmin(-1) + 1
        index[im[..., 3] == 0] = 0
        data = run_length(index.flatten().tolist(), 5)
        # Farbe 0 durchsichtig, Palette vorhanden, beides RLE, 5 Bit Tiefe
        chunks += chunk(b"IMAG", struct.pack(">BBBBBBHH", 0, len(palette) - 1, 3, 1, 1, 5,
                                             len(data) - 1, len(palette_data) - 1)
                        + data + palette_data)
        shown.append(np.dstack([palette[index], (index > 0) * 255]).astype("uint8"))
    face = chunk(b"FACE", struct.pack(">BBBBH", CW - 1, CH - 1, 1, 0x11, len(palette_data) - 1))
    body = b"ICON" + face + chunks
    return b"FORM" + struct.pack(">I", len(body)) + body, shown


def preview(images, path):
    classic = [(170, 170, 170), (0, 0, 0), (255, 255, 255), (102, 136, 187)]
    im = Image.new("RGB", (W * 2 + CW * 2 + 20, CH + 8), BACKGROUND)
    for i, state in enumerate((False, True)):
        for y, row in enumerate(drawer(state)):
            for x, c in enumerate(row):
                im.putpixel((4 + i * (W + 4) + x, 14 + y), classic[c])
        color = Image.fromarray(images[i])
        im.paste(color, (12 + W * 2 + i * (CW + 4), 4), color)
    im.resize((im.width * 6, im.height * 6), Image.NEAREST).save(path)


here = os.path.dirname(os.path.abspath(__file__))
color_data, color_images = color_icon([color_image(False), color_image(True)])
with open(os.path.join(here, "drawer.info"), "wb") as f:
    f.write(info() + color_data)
if len(sys.argv) > 1:
    preview(color_images, sys.argv[1])
