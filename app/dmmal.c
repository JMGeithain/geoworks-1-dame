/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmmal.c  -  Bilder im Speicher zusammensetzen
 *
 *  Ein Stueck Spielfeld entsteht in einem eigenen Speicherblock, ein Byte
 *  je Punkt, und kommt dann mit einem einzigen GrDrawBitmap auf den
 *  Bildschirm. So flackert nichts.
 *
 *  Ablauf (siehe Compose in dmbild.c):
 *      CanvasOpen(l, t, r, b)      Stueck festlegen, Block sperren
 *      FillBox, DrawSprite ...     hineinmalen, Koordinaten des Fensters
 *      CanvasShow()                auf den Bildschirm, Block freigeben
 *
 *  Farben sind die 16 Standardfarben von GEOS. Ein "Paar" enthaelt zwei
 *  Farben, die sich schachbrettartig abwechseln; so entstehen Mischtoene.
 *
 *  Die Bilder liegen in eigenen Ressourcen der GEO-Datei (bilder.bin), denn
 *  neben dem Programm ist in dessen 64 KB kein Platz fuer sie.
 *
 ***********************************************************************/

#define CANVAS_MAX  40000U      /* groesstes Stueck in Bytes */
#define BM_HEAD     6           /* Bitmap-Kopf: Breite, Hoehe, Art */

/* Zwei Farben -> Paar */
#define PAIR(a, b)  ((a) | ((b) << 8))
#define PairOf(c)   PAIR((c)[0], (c)[1])

/* Das Stueck, in das gerade gemalt wird */
static word         sCanvas;            /* Handle: Bitmap-Kopf und Punkte */
static word         cvSeg;              /* sein Segment, solange gesperrt */
static byte __far  *cvP;                /* erster Punkt */
static sword        cvL, cvT, cvR, cvB; /* Rechteck, r/b ausschliesslich */
static word         cvW;                /* Bytes je Zeile */

/* Rechteck l..b fuellen; was ausserhalb liegt, wird abgeschnitten */
static void
FillBox(sword l, sword t, sword r, sword b, word pair)
{
    byte __far *d;
    word  n;

    if (l < cvL) l = cvL;
    if (t < cvT) t = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || t >= b) return;
    n = r - l;
    d = cvP + (word) (t - cvT) * cvW + (word) (l - cvL);
    if ((l + t) & 1) pair = (pair >> 8) | (pair << 8);
    for (; t < b; t++) {
        FillPair(d, pair, n);
        d += cvW;
        pair = (pair >> 8) | (pair << 8);
    }
}

/***********************************************************************
 *              Schatten und Leuchten
 ***********************************************************************/

/* Jeder zweite Punkt wird so gefaerbt */
#define TONE_DARK   C_BLACK         /* Schatten */
#define TONE_LAST   C_LIGHT_GRAY    /* letzter Zug: sanft aufgehellt */
#define TONE_GLOW   C_YELLOW        /* leuchtet golden */

/* Punkte l .. r-1 der Zeile y toenen, auf das Stueck begrenzt */
static void
ToneSpan(sword y, sword l, sword r, word tone)
{
    byte __far *d;

    if (y < cvT || y >= cvB) return;
    if (l < cvL) l = cvL;
    if (r > cvR) r = cvR;
    if (l >= r) return;
    d = cvP + (word) (y - cvT) * cvW + (word) (l - cvL);
    if ((l + y) & 1) l++, d++;
    for (; l < r; l += 2, d += 2) *d = (byte) tone;
}

static void
ToneBox(sword l, sword t, sword r, sword b, word tone)
{
    for (; t < b; t++) ToneSpan(t, l, r, tone);
}

/* Halbe Breite eines Kreises vom Radius 255 in der Hoehe 0 .. 63 (von 64) */
static const byte circle[64] = {
    255,255,255,255,255,254,254,253,253,252,252,251,250,250,249,248,
    247,246,245,244,242,241,239,238,236,235,233,231,229,227,225,223,
    221,218,216,213,211,208,205,202,199,196,192,189,185,181,177,173,
    169,164,159,154,149,143,137,130,123,116,108,99,89,77,63,45
};

/* Ellipse toenen, Mitte x, y */
static void
ToneOval(sword x, sword y, sword rx, sword ry, word tone)
{
    sword i, w;

    if (ry < 1) return;
    for (i = -ry; i <= ry; i++) {
        if (y + i < cvT || y + i >= cvB) continue;
        w = (sword) ((word) (i < 0 ? -i : i) * 63 / (word) ry);
        w = (sword) ((word) circle[w] * (word) rx / 255);
        ToneSpan(y + i, x - w, x + w + 1, tone);
    }
}

/***********************************************************************
 *              Bilder
 ***********************************************************************/

/* Zuletzt benutzter Bilderblock; er bleibt gesperrt, bis ein anderer
 * gebraucht wird oder SprDone() kommt */
static word         sprNow, sprSeg;     /* Ressource, Segment; 0 = keiner */

static void
SprDone(void)
{
    if (sprNow) KUnlock(KResource(sprNow));
    sprNow = 0;
}

/* Ressource res sperren. RUECKGABE: Segment, 0 = nicht zu haben */
static word
SprLock(word res)
{
    if (res == sprNow) return sprSeg;
    SprDone();
    sprSeg = KLock(KResource(res));
    if (sprSeg) sprNow = res;
    return sprSeg;
}

/***********************************************************************
 *              DrawRuns
 ***********************************************************************
 * ZWECK:       Eine Zeile aus Lauflaengen malen, auf das Stueck begrenzt.
 * PARAMETER:   p   die Zeile: Bytes
 *                    0           Ende
 *                    1 .. 63     so viele Punkte ueberspringen
 *                    64 .. 127   n - 63 Punkte, abwechselnd in den beiden
 *                                Farben des folgenden Bytes (oben, unten)
 *                    128 .. 255  n - 127 einzelne Farben, zwei je Byte
 *              d   Anfang der Zeile im Stueck
 *              x   wo die Zeile beginnt, ab der linken Kante des Stuecks
 ***********************************************************************/
static void
DrawRuns(const byte __far *p, byte __far *d, sword x)
{
    word  k, c;
    sword n, a, e, w = (sword) cvW;

    while (x < w && (k = *p++) != 0) {
        if (k < 64) {
            x += k;
            continue;
        }
        n = (k < 128) ? k - 63 : k - 127;
        a = (x < 0) ? 0 : x;                    /* sichtbarer Teil: a .. e */
        e = (x + n > w) ? w : x + n;
        if (k < 128) {
            c = *p++;
            if (a < e) {
                c = ((a - x) & 1) ? PAIR(c & 15, c >> 4) : PAIR(c >> 4, c & 15);
                FillPair(d + a, c, e - a);
            }
        } else {
            if (a < e) {
                c = a - x;
                if (c & 1) {                    /* faengt mitten im Byte an */
                    d[a++] = p[c / 2] & 15;
                    c++;
                }
                if (a < e) Unpack(d + a, p + c / 2, e - a);
            }
            p += (n + 1) / 2;
        }
        x += n;
    }
}

/* Bild nr so malen, dass sein Bezugspunkt auf x, y liegt */
static void
DrawSprite(word nr, sword x, sword y)
{
    const byte __far *p;
    byte __far *d;
    sword       t, b;
    word        seg;

    x -= SPR_X(nr);
    y -= SPR_Y(nr);
    t = y;
    b = y + SPR_H(nr);
    if (t < cvT) t = cvT;
    if (b > cvB) b = cvB;
    if (t >= b || x >= cvR || x + SPR_W(nr) <= cvL) return;
    seg = SprLock(sprRes[szi][nr]);
    if (!seg) return;
    p = MK_FP(seg, sprOfs[szi][nr]);
    d = cvP + (word) (t - cvT) * cvW;
    for (; t < b; t++) {
        /* am Anfang steht die Lage der Zeilen, je ein Wort */
        DrawRuns(p + ((const word __far *) p)[t - y], d, x - cvL);
        d += cvW;
    }
}

/* Rechteck, das Bild nr dabei bedeckt */
static void
SpriteBox(word nr, sword x, sword y, Box *b)
{
    b->l = x - SPR_X(nr);
    b->t = y - SPR_Y(nr);
    b->r = b->l + SPR_W(nr);
    b->b = b->t + SPR_H(nr);
}

/***********************************************************************
 *              Stueck beginnen und zeigen
 ***********************************************************************/

/* RUECKGABE: FALSE = kein Speicher */
static Boolean
CanvasOpen(sword l, sword t, sword r, sword b)
{
    cvSeg = KLock(sCanvas);
    if (!cvSeg) return FALSE;
    cvP = MK_FP(cvSeg, BM_HEAD);
    cvL = l;
    cvT = t;
    cvR = r;
    cvB = b;
    cvW = r - l;
    return TRUE;
}

/* Fertiges Stueck auf den Bildschirm bringen; seine Breite ist gerade */
static void
CanvasShow(void)
{
    word __far *head = MK_FP(cvSeg, 0);

    head[0] = cvW;
    head[1] = cvB - cvT;
    head[2] = 0x0100;                   /* ungepackt, BMF_4BIT */
    PackNibbles(cvP, cvW / 2 * (word) (cvB - cvT));
    KDrawBitmap(cvL, cvT, cvSeg);
    KUnlock(sCanvas);
}
