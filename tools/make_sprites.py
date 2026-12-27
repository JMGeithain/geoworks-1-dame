#!/usr/bin/env python3
"""Zeichnet die Bilder von Dame (Igel, Fuchs, Spielsteine, Krone, Wiese) in
fuenf Groessen mit den 16 Standardfarben von GEOS und schreibt
  app/bilder.bin   die Bloecke; tools/pack_geo.py macht je eine Ressource daraus
  app/bilder.h     Nummern der Bilder, ihre Lage und Groesse
Die Zeichnungen sind dieselben wie in Dame fuer FreeGEOS.

Aufruf: python3 tools/make_sprites.py    (braucht numpy, pillow, cairocffi)
Copyright 2026 Johannes Moeller, Syhra - Apache License 2.0"""
from pathlib import Path
import math, struct
import numpy as np
from PIL import Image
import cairocffi as cairo

EGA = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
       (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
SCALES = (6, 8, 11, 14, 18)                # in Achteln; scales[] in app/dmlogik.c
OUT = (.17, .08, .05)                     # Umriss, dunkles Braun

# ------------------------------------------------------------- Zeichenhilfe
class C:
    """Flaeche w x h Einheiten; (ax, ay) = Bezugspunkt fuer das Programm"""
    def __init__(s, w, h, ax, ay, z):
        s.z = z/8; s.w, s.h = math.ceil(w*s.z), math.ceil(h*s.z)
        s.ax, s.ay = round(ax*s.z), round(ay*s.z)
        s.sf = cairo.ImageSurface(cairo.FORMAT_ARGB32, s.w*4, s.h*4)
        s.c = cairo.Context(s.sf); s.c.scale(4*s.z, 4*s.z)
        s.c.set_line_join(cairo.LINE_JOIN_ROUND); s.c.set_line_cap(cairo.LINE_CAP_ROUND)
        s.soft = .25                      # Anteil Rasterung
    def paint(s, fill, line=OUT, w=1.5):
        """den Pfad fuellen und umranden"""
        if line is not None:
            s.c.set_source_rgb(*line); s.c.set_line_width(2*w if fill is not None else w)
            s.c.stroke_preserve()
        if fill is not None: s.c.set_source_rgb(*fill); s.c.fill()
        else: s.c.new_path()
    def ell(s, x, y, rx, ry, fill, line=OUT, w=1.5, rot=0):
        s.c.new_path(); s.c.save(); s.c.translate(x, y); s.c.rotate(math.radians(rot)); s.c.scale(rx, ry); s.c.arc(0, 0, 1, 0, 7); s.c.restore(); s.paint(fill, line, w)
    def blob(s, pts, fill, line=OUT, w=1.5, closed=True):
        """glatte Kurve durch die Punkte (Catmull-Rom)"""
        n = len(pts); g = (lambda i: pts[i % n]) if closed else (lambda i: pts[max(0, min(n-1, i))])
        s.c.new_path(); s.c.move_to(*pts[0])
        for i in range(n if closed else n-1):
            a, b, c, d = g(i-1), g(i), g(i+1), g(i+2)
            s.c.curve_to(b[0]+(c[0]-a[0])/6, b[1]+(c[1]-a[1])/6, c[0]-(d[0]-b[0])/6, c[1]-(d[1]-b[1])/6, *c)
        if closed: s.c.close_path()
        s.paint(fill, line, w)
    def poly(s, pts, fill, line=OUT, w=1.5, closed=True):
        s.c.new_path()
        for p in pts: s.c.line_to(*p)
        if closed: s.c.close_path()
        s.paint(fill, line, w)
    def rgba(s):
        """auf Bildpunkte gemittelt: Farbe 0..255 und Deckung 0..1"""
        a = np.frombuffer(bytes(s.sf.get_data()), np.uint8).reshape(s.h*4, s.w*4, 4).astype(float)
        a = a.reshape(s.h, 4, s.w, 4, 4).mean((1, 3)); al = a[..., 3]/255
        return a[..., 2::-1]/np.maximum(al, 1e-6)[..., None], al

class R:
    """fertig gerechnetes Bild (Spielsteine)"""
    def __init__(s, rgb, al, ax, ay): s._ = rgb, al; s.h, s.w = al.shape; s.ax, s.ay = ax, ay; s.soft = .9
    def rgba(s): return s._

def hexc(v): return tuple(int(v[i:i+2], 16)/255 for i in (0, 2, 4))

# ---------------------------------------------------------------- Der Igel
FUR, FUR2, BELLY = hexc('996633'), hexc('663300'), hexc('ffcc99')
SPN, SPL, SKIN = hexc('663333'), hexc('996666'), hexc('ffcc99')

def igel(z, cheer=False):
    """sitzt, Bezugspunkt: Mitte unten"""
    g = C(104, 104, 52, 100, z)
    cx, cy = 52, 52
    # Stachelkleid: gezackter Rand, zwei Lagen
    def spikes(rx, ry, n, d, col, off, line=OUT):
        p = []
        for i in range(2*n):
            a = math.pi*(.80+1.40*(i+off)/(2*n-1)) if False else 2*math.pi*(i+off)/(2*n)
            r = 1+d if i & 1 else 1
            p.append((cx+rx*r*math.sin(a), cy-ry*r*math.cos(a)))
        g.poly(p, col, line, 1.4)
    spikes(39, 40, 19, .17, SPN, 0)
    spikes(33, 34, 16, .14, SPL, .5, None)
    spikes(29, 30, 15, .12, SPN, 0, None)
    # Fuesse
    for sx in (-1, 1): g.ell(cx+sx*15, 95, 11, 5.4, FUR)
    # Bauch
    g.ell(cx, 77, 23, 20, BELLY)
    g.ell(cx, 80, 15, 14, hexc('ffe4bd'), None)
    # Ohren und Gesicht
    for sx in (-1, 1):
        g.ell(cx+sx*22, 28, 7.5, 7.5, FUR); g.ell(cx+sx*22, 29, 4, 4, hexc('ff9999'), None)
    g.blob([(cx,24),(cx+15,27),(cx+25,40),(cx+23,54),(cx+11,63),(cx,65),(cx-11,63),(cx-23,54),(cx-25,40),(cx-15,27)], SKIN)
    # Stirnlocke aus Stacheln
    g.poly([(cx-17,29),(cx-14,33),(cx-10,27),(cx-6,34),(cx-1,27),(cx+4,34),(cx+9,27),(cx+13,33),(cx+17,29),(cx+10,20),(cx,17),(cx-10,20)], SPN, None)
    # Baeckchen, Schnauze, Nase
    for sx in (-1, 1): g.ell(cx+sx*17, 51, 4.6, 3.2, hexc('ff9999'), None)
    g.ell(cx, 50, 8, 6, hexc('ffe4bd'), None)
    g.ell(cx, 46.5, 4.4, 3.5, hexc('330000'), None); g.ell(cx-1.4, 45.4, 1.2, .9, (1,1,1), None)
    # Pfoten
    for sx in (-1, 1):
        if cheer: g.blob([(cx+sx*18,68),(cx+sx*32,50),(cx+sx*37,38),(cx+sx*44,37),(cx+sx*44,45),(cx+sx*37,60),(cx+sx*23,77)], FUR)
        else: g.blob([(cx+sx*20,66),(cx+sx*26,74),(cx+sx*19,84),(cx+sx*10,84),(cx+sx*9,79),(cx+sx*15,75)], FUR)
    # Halstuch in der Farbe der Steine
    g.blob([(cx-17,62),(cx,69),(cx+17,62),(cx+16,67),(cx,75),(cx-16,67)], hexc('3366cc'), OUT, 1.2)
    g.poly([(cx-2,71),(cx+9,72),(cx+5,82)], hexc('3366cc'), OUT, 1.2)
    return g

# --------------------------------------------------------------- Der Fuchs
FOX, FOXD, CREAM = hexc('ff6600'), hexc('cc3300'), hexc('ffffcc')

def fuchs(z, cheer=False):
    g = C(104, 104, 52, 100, z); cx = 50
    # Schwanz mit weisser Spitze
    tail = [(66,92),(82,92),(95,78),(97,58),(90,40),(84,54),(80,68),(70,78)]
    g.blob(tail, FOX)
    g.blob([(97,58),(90,40),(84,54),(87,60),(90,57),(93,62)], CREAM, None)
    # Koerper, Brust
    g.blob([(cx,50),(cx+18,62),(cx+24,82),(cx+20,96),(cx,98),(cx-20,96),(cx-24,82),(cx-18,62)], FOX)
    g.blob([(cx,58),(cx+11,68),(cx+13,84),(cx,93),(cx-13,84),(cx-11,68)], CREAM, None)
    for sx in (-1, 1): g.ell(cx+sx*13, 95, 11, 5, hexc('663300'))
    # Ohren
    for sx in (-1, 1):
        g.blob([(cx+sx*10,20),(cx+sx*22,2),(cx+sx*28,3),(cx+sx*33,20),(cx+sx*30,34)], FOX)
        g.blob([(cx+sx*16,19),(cx+sx*24,7),(cx+sx*28,20),(cx+sx*26,28)], hexc('663300'), None)
    # Kopf: breite Wangen, spitze Schnauze
    g.blob([(cx,14),(cx+17,17),(cx+29,29),(cx+36,45),(cx+22,53),(cx+8,63),(cx,66),(cx-8,63),(cx-22,53),(cx-36,45),(cx-29,29),(cx-17,17)], FOX)
    for sx in (-1, 1):                              # helle Wangen
        g.blob([(cx+sx*34.4,45),(cx+sx*24,43),(cx+sx*12,46),(cx+sx*3,53),(cx+sx*1,64.6),(cx+sx*8,61.6),(cx+sx*22,51.8)], CREAM, None)
    g.blob([(cx-5,48),(cx,45),(cx+5,48),(cx+7,60),(cx,64.6),(cx-7,60)], CREAM, None)
    g.blob([(cx-3,15),(cx+3,15),(cx+4,28),(cx,38),(cx-4,28)], FOXD, None)
    g.ell(cx, 53, 4.8, 3.7, hexc('330000'), None); g.ell(cx-1.5, 51.8, 1.3, .9, (1,1,1), None)
    # Pfoten
    for sx in (-1, 1):
        if cheer: g.blob([(cx+sx*15,68),(cx+sx*30,54),(cx+sx*37,40),(cx+sx*44,40),(cx+sx*44,48),(cx+sx*36,63),(cx+sx*20,79)], FOX if sx < 0 or 1 else FOX)
        else: g.blob([(cx+sx*17,65),(cx+sx*24,75),(cx+sx*17,86),(cx+sx*8,86),(cx+sx*7,81),(cx+sx*13,77)], FOX)
        if cheer: g.blob([(cx+sx*37,40),(cx+sx*44,40),(cx+sx*44,48),(cx+sx*38,50)], hexc('663300'), None)
        else: g.blob([(cx+sx*17,86),(cx+sx*8,86),(cx+sx*7,81),(cx+sx*14,80)], hexc('663300'), None)
    # Halstuch
    g.blob([(cx-16,63),(cx,69),(cx+16,63),(cx+15,69),(cx,75),(cx-15,69)], hexc('339933'), OUT, 1.2)
    g.poly([(cx-9,72),(cx+2,72),(cx-5,82)], hexc('339933'), OUT, 1.2)
    return g

# ------------------------------------------- Augen und Maeuler, je Tier eigen
def eyes(z, who, kind):
    """Bezugspunkt: Mitte zwischen den Augen"""
    g = C(44, 20, 22, 10, z); d = 11.5 if who else 9.5; dark = hexc('330000')
    for sx in (-1, 1):
        x = 22+sx*d
        if kind in 'LMRD':
            g.ell(x, 10, 5.6, 6.8, (1,1,1), dark, 1.1)
            px = x+{'L':-2.1,'R':2.1}.get(kind, 0); py = 10+(2.2 if kind == 'D' else .4)
            g.ell(px, py, 3.4, 4.2, dark, None); g.ell(px-1.1, py-1.6, 1.3, 1.3, (1,1,1), None)
        elif kind == 'B':                           # zu
            g.blob([(x-5.5,10),(x-2.5,12.6),(x+2.5,12.6),(x+5.5,10)], None, dark, 2, False)
        elif kind == 'H':                           # lacht
            g.blob([(x-5.5,12.5),(x-2.8,8),(x+2.8,8),(x+5.5,12.5)], None, dark, 2.3, False)
        elif kind == 'S':                           # traurig
            g.ell(x, 11.5, 5, 5.8, (1,1,1), dark, 1.1); g.ell(x, 13.2, 3.2, 3.6, dark, None); g.ell(x-1, 12, 1.2, 1.2, (1,1,1), None)
            g.blob([(x+sx*6,5.6),(x,3.4),(x-sx*5,1.6)], None, dark, 1.8, False)
    return g

def mouth(z, who, kind):
    """Bezugspunkt: gleich unter der Nase"""
    g = C(24, 14, 12, 1, z); dark = hexc('330000')
    if kind == 'N': g.blob([(6,3),(9,5.4),(12,3.2),(15,5.4),(18,3)], None, dark, 1.5, False)
    elif kind == 'O':
        g.blob([(5,2.6),(12,4),(19,2.6),(17,9),(12,11.5),(7,9)], hexc('993333'), dark, 1)
        g.blob([(8,9.3),(12,7),(16,9.3),(12,11.4)], hexc('ff9999'), None)
    else: g.blob([(7,7.5),(10,4.6),(14,4.6),(17,7.5)], None, dark, 1.6, False)
    return g

# ------------------------------------------------------------ Kleinigkeiten
GOLD, GOLDL, GOLDD = hexc('ffcc33'), hexc('ffff99'), hexc('cc9933')
def krone(z):
    """Bezugspunkt: Mitte des unteren Rands"""
    g = C(34, 27, 17, 22, z)
    g.ell(17, 13.5, 12.5, 4, GOLDD, OUT, 1.1)       # Rueckwand
    g.poly([(4,20),(2.6,7.5),(9,12.5),(12,4.6),(17,11.5),(22,4.6),(25,12.5),(31.4,7.5),(30,20)], GOLD, OUT, 1.2)
    g.blob([(4,18.6),(10,21.2),(17,22),(24,21.2),(30,18.6),(30,21.6),(24,24.4),(17,25.2),(10,24.4),(4,21.6)], GOLDL, OUT, 1)
    g.poly([(5.6,17.6),(4.8,11.5),(9.2,15),(8.8,18.8)], GOLDL, None)
    for x, y in ((2.8,6.6),(12,3.6),(22,3.6),(31.2,6.6)): g.ell(x, y, 1.7, 1.7, hexc('ff3333'), OUT, .8)
    for x, y, k in ((10,21.6,'3399ff'),(17,22.8,'ff3333'),(24,21.6,'3399ff')): g.ell(x, y, 1.5, 1.4, hexc(k), None)
    return g
def stern(z, r):
    g = C(16, 16, 8, 8, z); p = []
    for i in range(8): a = math.pi*i/4; q = r if not i & 1 else r*.3; p.append((8+q*math.sin(a), 8-q*math.cos(a)))
    g.poly(p, hexc('ffff99') if r < 7 else (1,1,1), GOLD, .7); return g
def kaefer(z, d, step):
    """Marienkaefer, d = 0 rechts, 1 unten, 2 links, 3 oben"""
    g = C(16, 16, 8, 8, z); g.c.translate(8, 8); g.c.rotate(math.pi/2*d)
    for k, x in enumerate((-3, 0, 3)):
        o = .9 if (k+step) & 1 else -.9
        for sy in (-1, 1): g.poly([(x, sy*3), (x+o*sy, sy*6.4)], None, OUT, .9, False)
    g.ell(4.6, 0, 2.6, 2.8, (0,0,0), None); g.ell(0, 0, 5, 4.6, hexc('ff3333'), OUT, .6)
    g.poly([(-4.8,0),(4.4,0)], None, OUT, .8, False)
    for x, y in ((-2,-2.2),(-2,2.2),(1.8,-2.2),(1.8,2.2)): g.ell(x, y, 1, 1, (0,0,0), None)
    for sy in (-1, 1): g.ell(5.6, sy*1.5, .7, .7, (1,1,1), None)
    return g
def falter(z, o):
    """Schmetterling, o = wie weit die Fluegel offen sind"""
    g = C(28, 24, 14, 12, z)
    for sx in (-1, 1):
        g.ell(14+sx*6.5*o, 8, 6*o, 6.4, hexc('6699ff'), hexc('333366'), .9, sx*-20); g.ell(14+sx*5*o, 16, 4.6*o, 4.8, hexc('99ccff'), hexc('333366'), .9)
        g.ell(14+sx*7*o, 7.5, 2*o, 2.4, (1,1,1), None)
        g.blob([(14,6),(14+sx*2,3),(14+sx*4,1.6)], None, hexc('333366'), .9, False)
    g.ell(14, 12, 1.5, 6.5, hexc('333366'), None); return g
def bluete(z, k):
    """Wiesenblumen, Bezugspunkt unten"""
    if k == 3:                                      # Pilz
        g = C(30, 30, 15, 28, z)
        g.blob([(11,16),(19,16),(20,26),(15,28),(10,26)], hexc('ffffcc'), OUT, 1.1)
        g.blob([(2,16),(5,7),(15,2),(25,7),(28,16),(15,19)], hexc('cc3333'), OUT, 1.2)
        for x, y, r in ((9,10,2),(16,6.5,2.3),(22,12,1.9),(14,14,1.6)): g.ell(x, y, r, r*.85, (1,1,1), None)
        return g
    if k == 4:                                      # Klee
        g = C(20, 20, 10, 18, z)
        for a in (0, 1, 2):
            w = math.radians(-90+120*a); g.ell(10+4.4*math.cos(w), 10+4*math.sin(w), 4.2, 3.8, hexc('339933'), hexc('006633'), .8)
            g.ell(10+4*math.cos(w), 10+3.6*math.sin(w), 1.8, 1.6, hexc('66cc66'), None)
        return g
    g = C(18, 22, 9, 20, z)
    g.blob([(9,8),(8.4,14),(9.4,20)], None, hexc('006633'), 1.5, False); g.ell(12, 16, 3.2, 1.5, hexc('339933'), hexc('006633'), .5, -25)
    col = ('ffffff', 'ffcc33', 'cc99ff')[k]
    for a in range(7): w = math.tau*a/7; g.ell(9+4.2*math.cos(w), 7.6+3.7*math.sin(w), 2.5, 2.3, hexc(col), hexc('336633'), .5)
    g.ell(9, 7.6, 2.2, 1.9, hexc('ffcc00' if k != 1 else '996600'), None); return g

# ------------------------------------------------- Spielsteine, raeumlich
ELEV = math.asin(40/46)                   # so schraeg schauen wir auf das Brett
NF = 8                                    # Bilder fuer eine halbe Drehung
def disc_hi(turn):
    """Gerechnete Scheibe, um die Querachse gedreht: Normale, Muster, Deckung.
    Strahlen gegen Zylinder mit runder Kante (Abstandsfunktion)."""
    n = 210; half = 1.18; Rr, T, rd = 1.0, .235, .09
    v = np.linspace(-half, half, n); X, Y = np.meshgrid(v, v)
    se, ce = math.sin(ELEV), math.cos(ELEV)       # Blick nach unten vorn
    # Kamerasystem: Bild-x, Bild-y (nach unten), Blickrichtung; z nach oben
    up = np.array([0, -se, ce]); fw = np.array([0, -ce, -se])   # y zum Betrachter
    P = X[..., None]*np.array([1., 0, 0])-Y[..., None]*up-3*fw
    a = turn; ca, sa = math.cos(a), math.sin(a)
    M = np.array([[ca, 0, sa], [0, 1, 0], [-sa, 0, ca]])        # Welt -> Scheibe
    P = P@M.T; D = M@fw
    def prof(r):                                  # Rillen in der Oberseite
        g = np.zeros_like(r)
        for c, w in ((.80, .055), (.62, .05)): g += .035*np.exp(-((r-c)/w)**2)
        g += .05/(1+np.exp(np.clip((r-.50)/.02, -50, 50)))
        return g
    def sdf(p):
        r = np.hypot(p[..., 0], p[..., 1]); dx = r-(Rr-rd); dz = np.abs(p[..., 2])-(T-rd)+prof(r)*(r < .95)
        return np.minimum(np.maximum(dx, dz), 0)+np.hypot(np.maximum(dx, 0), np.maximum(dz, 0))-rd
    t = np.zeros_like(X)
    for _ in range(70): t += .8*sdf(P+t[..., None]*D)
    q = P+t[..., None]*D; hit = np.abs(sdf(q)) < .01
    e = 1e-3; N = np.stack([sdf(q+e*np.eye(3)[i])-sdf(q-e*np.eye(3)[i]) for i in range(3)], -1)
    N /= np.linalg.norm(N, axis=-1, keepdims=True)+1e-9
    r = np.hypot(q[..., 0], q[..., 1]); th = np.arctan2(q[..., 1], q[..., 0]); face = np.abs(N[..., 2]) > .6
    return N@M, r, th, face, hit                  # Normale wieder in der Welt

_hi = {}
def stein(z, col, f):
    """col 0 = weiss (Bluete), 1 = rot (Stern); f = Drehbild"""
    if f not in _hi: _hi[f] = disc_hi(math.pi*f/NF)
    N, r, th, face, hit = _hi[f]
    L = np.array([-.42, -.38, .82]); L /= np.linalg.norm(L); H = L+np.array([0, math.cos(ELEV), math.sin(ELEV)]); H /= np.linalg.norm(H)
    dif = np.clip(N@L, 0, 1); spec = np.clip(N@H, 0, 1)**38
    base = np.array([(250, 226, 178), (206, 40, 34)][col], float); alt = np.array([(214, 160, 92), (255, 196, 90)][col], float)
    orn = (r < (.20+.22*np.abs(np.cos(3*th)) if col == 0 else .17+.25*np.abs(np.cos(2.5*th))**1.6)) & (r > .09) & face
    alb = np.where(orn[..., None], alt, base)
    rgb = alb*(.34+.78*dif[..., None])+spec[..., None]*np.array([110, 70])[col]
    # verkleinern: Mitte der Scheibe liegt im Bild bei n/2
    s = z/8*18.6; w = math.ceil(2*s+4); w += w & 1; h = w; n = r.shape[0]
    u = 3; g = (np.arange(w*u)+.5)/u-w/2; idx = np.round((g/s/1.18+1)/2*(n-1)).astype(int); ok = (idx >= 0) & (idx < n); idx = np.clip(idx, 0, n-1)
    big = rgb[np.ix_(idx, idx)]; al = (hit[np.ix_(idx, idx)] & ok[:, None] & ok[None]).astype(float)
    box = lambda v: v.reshape(h, u, w, u, -1).mean((1, 3))
    A = box(al)[..., 0]; col_ = box(big*al[..., None])/np.maximum(A, 1e-6)[..., None]
    # dunkler Umriss
    pad = np.pad(A, 1); nb = np.minimum.reduce([pad[:-2, 1:-1], pad[2:, 1:-1], pad[1:-1, :-2], pad[1:-1, 2:]])
    k = np.clip(1-nb, 0, 1)*.75; col_ = col_*(1-k[..., None])+np.array([44, 18, 10])*k[..., None]
    rows = np.where(A.max(1) >= .5)[0]; y0, y1 = rows[0], rows[-1]+1
    # Bezugspunkt: Mittelpunkt der Scheibe, wo sie das Brett beruehrt
    return R(col_[y0:y1], A[y0:y1], w//2, round(h/2+.235*s*math.cos(ELEV))-y0)

def sprites(z):
    S = {}
    for i, t in enumerate('WR'):
        for f in range(NF): S['STONE%s%d'%(t, f)] = stein(z, i, f)
    S['CROWN'] = krone(z)
    for i, r in enumerate((3, 5, 7.4)): S['STAR%d'%i] = stern(z, r)
    S['IGEL'] = igel(z); S['IGELUP'] = igel(z, True); S['FOX'] = fuchs(z); S['FOXUP'] = fuchs(z, True)
    for w, t in enumerate('IF'):
        for k in 'LMRDBHS': S['EYE%s_%s'%(t, k)] = eyes(z, w, k)
        for k in 'NOS': S['MOUTH%s_%s'%(t, k)] = mouth(z, w, k)
    for d in range(4):
        for k in range(2): S['BUG%d%d'%(d, k)] = kaefer(z, d, k)
    for i, o in enumerate((1, .62, .25)): S['FLY%d'%i] = falter(z, o)
    for k in range(5): S['DECO%d'%k] = bluete(z, k)
    return S

# ------------------------------------------------------- Farben der Palette
_E = np.array(EGA, float); _PA = [(i, j) for i in range(16) for j in range(i, 16)]
_PM = np.array([(_E[i]+_E[j])/2 for i, j in _PA]); _PP = np.array([((_E[i]-_E[j])**2).sum() for i, j in _PA])
def to16(rgb):
    """16 Farben: bestes Paar, schachbrettartig gemischt"""
    rgb = np.where((np.abs(rgb-[255, 204, 153]).max(2) < 12)[..., None], [255, 255, 170], rgb)   # Haut heller
    rgb = np.where((np.abs(rgb-[51, 153, 51]).max(2) < 12)[..., None], [0, 85, 0], rgb)       # Blaetter dunkler
    rgb = np.where((np.abs(rgb-[102, 204, 102]).max(2) < 12)[..., None], [85, 255, 85], rgb)
    rgb = np.where((np.abs(rgb-[255, 204, 51]).max(2) < 12)[..., None], [255, 255, 85], rgb)      # Gold
    h, w = rgb.shape[:2]; v = rgb.reshape(-1, 3); wt = np.array([.9, 1.2, .7])
    d = (((v[:, None]-_PM[None])*wt)**2).sum(2)+_PP*.055; k = d.argmin(1).reshape(h, w)
    pa = np.array(_PA)[k]; c = (np.add.outer(np.arange(h), np.arange(w)) & 1)[..., None]
    return np.take_along_axis(pa, c, 2)[..., 0]

# ------------------------------------------------------------ Lauflaengen
def row_code(r):
    """eine Zeile: 1..63 = so viele Punkte frei, 64..127 = n-63 Punkte, die
    abwechselnd die beiden Farben des folgenden Bytes haben, 128..255 = n-127
    einzelne Farben folgen, zwei je Byte, 0 = Ende"""
    r = [int(v) for v in r]; out, i, n = [], 0, len(r)
    while n and r[n-1] < 0: n -= 1
    def run(i):
        j = i+1
        if r[i] < 0:
            while j < n and r[j] < 0: j += 1
        elif j < n and r[j] >= 0:
            while j < n and r[j] >= 0 and (j < i+2 or r[j] == r[j-2]): j += 1
        return j-i
    while i < n:
        k = run(i)
        if r[i] < 0: k = min(k, 63); out.append(k); i += k; continue
        if k >= 5: k = min(k, 64); out += [63+k, r[i] << 4 | r[i+1]]; i += k; continue
        j = i
        while j < n and j-i < 128 and r[j] >= 0 and run(j) < 5: j += 1
        v = r[i:j]+[0]; out += [127+j-i]+[v[q] << 4 | v[q+1] for q in range(0, j-i, 2)]; i = j
    return out+[0]
def packed(pix):
    """-> Tabelle der Zeilenanfaenge (je 2 Byte, ab Bildanfang), dann die
    Zeilen; gleiche Zeilen nur einmal"""
    h = pix.shape[0]; tab, dat, seen = [], [], {}
    for r in pix:
        c = tuple(row_code(r))
        if c not in seen: seen[c] = 2*h+len(dat); dat += c
        o = seen[c]; tab += [o & 255, o >> 8]
    return bytes(tab+dat)

# -------------------------------------------------- Maserung und Gras, 128 x 64
def grain():
    """Holz: Stufen 0..15, setzt sich an allen Raendern nahtlos fort"""
    rng = np.random.default_rng(7); f = np.zeros((64, 128)); y, x = np.mgrid[0:64, 0:128]
    warp = 2.2*np.sin(math.tau*(x/128+.1))+1.3*np.sin(math.tau*(2*x/128+.6))+.9*np.sin(math.tau*(x/128+2*y/64))
    for k, a in ((3, 1.), (7, .8), (13, .6), (21, .45)): f += a*np.sin(math.tau*(k*(y+warp)/64)+rng.uniform(0, 6)+.8*np.sin(math.tau*x/128+k))
    for _ in range(230):                          # Poren
        px, py, l = rng.integers(128), rng.integers(64), rng.integers(4, 15)
        f[py, (px+np.arange(l)) % 128] -= rng.uniform(.4, 1.6)
    f = (f-f.mean())/f.std(); return np.clip(np.round(8.5+3.1*f), 0, 15).astype(int)
def grass():
    rng = np.random.default_rng(3); y, x = np.mgrid[0:64, 0:128]
    f = 6.2+1.1*np.sin(math.tau*(x/128+2*y/64))+1.0*np.sin(math.tau*(3*x/128-y/64+.3))+rng.normal(0, .45, (64, 128))
    for _ in range(330):                          # Halme: unten dunkel, oben hell
        px, py, l, s = rng.integers(128), rng.integers(64), rng.integers(4, 9), rng.uniform(-.45, .45); hi = rng.uniform(2, 6.5)
        for i in range(l): f[(py-i) % 64, int(px+s*i) % 128] = 4+hi*(i+1)/l+1.2; f[(py-i) % 64, int(px+s*i+1) % 128] -= .8
    return np.clip(np.round(f), 0, 15).astype(int)

FIRST = 12                                # erste Ressource, siehe pack_geo.py
LIMIT = 16000                             # so gross darf ein Block werden

def main():
    root = Path(__file__).resolve().parent.parent
    sets = [sprites(z) for z in SCALES]; names = list(sets[0]); blocks = [b'']; pos = []; prev = []
    for v in (grain().reshape(-1), grass().reshape(-1)):    # Block 0: Holz, Gras
        blocks[0] += bytes(int(a) << 4 | int(b) for a, b in zip(v[::2], v[1::2]))
    for S in sets:
        blocks.append(b''); q = []; pv = []
        for n in names:
            rgb, al = S[n].rgba(); pix = np.where(al >= .5, to16(rgb), -1); d = packed(pix); pv.append(pix)
            if len(blocks[-1])+len(d) > LIMIT and blocks[-1]: blocks.append(b'')
            q.append((FIRST+len(blocks)-1, len(blocks[-1]))); blocks[-1] += d
        pos.append(q); prev.append(pv)
    (root/'app/bilder.bin').write_bytes(struct.pack('<%dH' % (len(blocks)+1), len(blocks), *map(len, blocks))+b''.join(blocks))
    o = ['/* ERZEUGT von tools/make_sprites.py - nicht von Hand aendern.\n * Nummern der Bilder und wo sie liegen; Aufbau eines Bildes: DrawSprite in\n * dmmal.c */\n\n']
    o += ['#define SP_%-10s %d\n' % (n, i) for i, n in enumerate(names)]
    o.append('#define SP_NUM        %d\n#define NUM_SPIN      %d         /* Bilder je halbe Drehung eines Steins */\n#define NUM_SCALES    %d\n#define RES_TEX       %d        /* Maserung und Gras */\n\n' % (len(names), NF, len(SCALES), FIRST))
    def table(typ, name, size, rows, com):
        o.append('/* %s */\nstatic const %s %s[NUM_SCALES][SP_NUM]%s = {\n' % (com, typ, name, size)+',\n'.join('  {\n'+',\n'.join('    '+', '.join(r[k:k+6]) for k in range(0, len(r), 6))+'\n  }' for r in rows)+'\n};\n\n')
    table('byte', 'sprRes', '', [['%d' % r for r, _ in q] for q in pos], 'Ressource')
    table('word', 'sprOfs', '', [['%d' % f for _, f in q] for q in pos], 'Stelle darin')
    table('byte', 'sprSize', '[4]', [['{%d,%d,%d,%d}' % (S[n].w, S[n].h, S[n].ax, S[n].ay) for n in names] for S in sets], 'Breite, Hoehe, Bezugspunkt')
    (root/'app/bilder.h').write_text(''.join(o))
    print(len(names), 'Bilder,', len(blocks), 'Bloecke,', sum(map(len, blocks)), 'Bytes')
    out = root/'out'; out.mkdir(exist_ok=True)
    for z, pv in zip(SCALES, prev):                         # Uebersicht zum Ansehen
        im = np.full((900, 1100, 3), (0, 170, 0), np.uint8); x = y = m = 0
        for p in pv:
            h, w = p.shape
            if x+w > 1100: x = 0; y += m+2; m = 0
            t = im[y:y+h, x:x+w]; t[:] = np.where(p[..., None] < 0, t, np.array(EGA, np.uint8)[np.maximum(p, 0)]); x += w+3; m = max(m, h)
        Image.fromarray(im[:y+m]).save(out/('figuren%d.png' % z))
if __name__ == '__main__': main()
