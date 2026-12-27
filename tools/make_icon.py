#!/usr/bin/env python3
"""Programmsymbol von Dame: ein weisser Stein und eine rote Dame mit Krone
auf dem Brett. Zeichnet icon/icon_dame.pcx (64 x 40) und icon_dame48.pcx
(48 x 30), 8-Bit-PCX; Index 0 = durchsichtig, 1..16 = GEOS-Farbe + 1.
Benutzt die Zeichenfunktionen aus make_sprites.py.
Copyright 2026 Johannes Moeller, Syhra - Apache License 2.0"""
from pathlib import Path
import struct
import numpy as np
import make_sprites as m

E = [tuple(v/255 for v in c) for c in m.EGA]
BLACK, RED, LRED, BROWN, LGREY, DGREY, YEL, WHITE, LBLUE = (E[i] for i in (0, 4, 12, 6, 7, 8, 14, 15, 9))

def disc(g, x, y, s, top, side, ring):
    """dicke Scheibe, Radius s"""
    t = s*.42; ry = s*.62
    g.ell(x, y+t, s, ry, side, BLACK, 1.1); g.poly([(x-s,y),(x+s,y),(x+s,y+t),(x-s,y+t)], side, BLACK, 1.1)
    g.ell(x, y+t-.4, s-.2, ry, side, None); g.ell(x, y, s, ry, top, BLACK, 1.1)
    g.c.new_path(); g.ell(x, y, s*.62, ry*.6, None, ring, 1.3)
def crown(g, x, y, s):
    g.poly([(x-s,y),(x-s*1.15,y-s*1.05),(x-s*.5,y-s*.5),(x,y-s*1.35),(x+s*.5,y-s*.5),(x+s*1.15,y-s*1.05),(x+s,y)], YEL, BLACK, 1.1)
    g.poly([(x-s*.8,y-s*.2),(x+s*.8,y-s*.2)], None, LRED, 1.2, False)

def icon(w, h):
    if True:
        g = m.C(64, 40, 0, 0, h/5)
        for r in range(2):                          # vier Felder in Schraegsicht
            for c in range(4):
                x = lambda v, q: 32+(v-2)*(13+q*2.2)
                y0, y1 = 14+r*11, 25+r*11
                g.poly([(x(c,r),y0),(x(c+1,r),y0),(x(c+1,r+1),y1),(x(c,r+1),y1)], BROWN if (r+c) & 1 else YEL, None)
        g.poly([(32-26,14),(32+26,14),(32+34.8*.89,36),(32-34.8*.89,36)], None, BLACK, 1.2)
        g.poly([(32-31,36),(32+31,36),(32+31,39),(32-31,39)], BROWN, BLACK, .8)
        disc(g, 18, 25, 10.5, WHITE, LGREY, DGREY); disc(g, 44, 21, 11.5, LRED, RED, YEL); crown(g, 44, 17.5, 7)
    rgb, al = g.rgba(); d = ((rgb[..., None, :]-np.array(m.EGA, float)[None, None])**2).sum(3)
    return np.where(al >= .5, d.argmin(2), -1)

def rle(row):
    out, i = bytearray(), 0
    while i < len(row):
        n = 1
        while i+n < len(row) and row[i+n] == row[i] and n < 63: n += 1
        out += bytes((0xC0|n, row[i])) if n > 1 or row[i] >= 0xC0 else bytes((row[i],)); i += n
    return out

root = Path(__file__).resolve().parent.parent
pal = bytearray(768)
for i, rgb in enumerate(m.EGA): pal[3*i+3:3*i+6] = bytes(rgb)
for W, H, name in ((64, 40, 'icon_dame'), (48, 30, 'icon_dame48')):
    img = (icon(W, H)+1).tolist(); assert (len(img[0]), len(img)) == (W, H)
    hdr = struct.pack('<BBBBHHHHHH', 10, 5, 1, 8, 0, 0, W-1, H-1, 72, 72)+b'\0'*48+bytes((0, 1))+struct.pack('<HH', W, 1)+b'\0'*58
    (root/'icon'/(name+'.pcx')).write_bytes(hdr+b''.join(rle(x) for x in img)+b'\x0c'+pal)
