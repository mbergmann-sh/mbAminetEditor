#!/usr/bin/env python3
# Erzeugt drawer.info, das Schubladen-Icon für Verzeichnisse ohne eigenes Icon.
# Klassisches Planar-Icon in vier Farben, lesbar ab AmigaOS 2.0.
# Aufbau nach workbench/workbench.h und intuition/intuition.h (NDK).
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import struct
import sys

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


here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "drawer.info"), "wb") as f:
    f.write(info())
if len(sys.argv) > 1:                                  # Vorschau: make_drawer_icon.py vorschau.png
    from PIL import Image
    colors = [(170, 170, 170), (0, 0, 0), (255, 255, 255), (102, 136, 187)]
    im = Image.new("RGB", (W * 2 + 12, H + 8), colors[0])
    for i, state in enumerate((False, True)):
        for y, row in enumerate(drawer(state)):
            for x, c in enumerate(row):
                im.putpixel((4 + i * (W + 4) + x, 4 + y), colors[c])
    im.resize((im.width * 6, im.height * 6), Image.NEAREST).save(sys.argv[1])
