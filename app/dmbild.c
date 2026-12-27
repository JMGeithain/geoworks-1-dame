/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmbild.c  -  Wiese, Brett und alles, was darauf ist
 *
 *  Je Bild werden zuerst alle geaenderten Rechtecke gesammelt (Dirty);
 *  sich ueberschneidende werden dabei zusammengefasst. Danach wird jedes
 *  einmal im Speicher zusammengesetzt (Compose, dmmal.c): Gras, Blumen,
 *  Brett, Schatten, Tiere, Steine, Krone, Falter und Konfetti, und dann
 *  gezeigt.
 *
 *  Schrift, Knoepfe und die Tafel zeichnet GEOS direkt (dmtafel.c).
 *
 ***********************************************************************/

/***********************************************************************
 *              Holz und Gras
 ***********************************************************************/

/* Fuenf Muster von 128 x 64 Punkten, die sich nahtlos wiederholen. Sie
 * entstehen beim Start aus der Maserung und dem Gras in RES_TEX, indem
 * jeder Helligkeit eine Farbe zugeordnet wird. */
#define TX_LIGHT    0           /* helle Felder */
#define TX_DARK     1           /* dunkle Felder */
#define TX_FRAME    2           /* Rahmen, Maserung waagerecht */
#define TX_FRAMEV   3           /* Rahmen, Maserung senkrecht */
#define TX_GRASS    4
#define NUM_TEX     5
#define TEX_W       128
#define TEX_H       64
#define TEX_SIZE    (TEX_W * TEX_H)

static word sTex;                       /* Handle: alle Muster hintereinander */
static word texSeg;                     /* gesperrt, solange gemalt wird */

/* Unter der ersten Schwelle Farbe 0, unter der zweiten ein Schachbrett aus
 * 0 und 1, sonst eins aus 1 und 2 */
static const byte tex16[NUM_TEX][5] = {
    { C_BROWN, C_YELLOW, C_WHITE, 1, 4 },
    { C_BLACK, C_BROWN, C_BROWN, 2, 8 },
    { C_BLACK, C_BROWN, C_BROWN, 3, 6 },
    { C_BLACK, C_BROWN, C_BROWN, 3, 6 },
    { C_GREEN, C_LIGHT_GREEN, C_LIGHT_GREEN, 11, 14 }
};

/* Muster t berechnen; src = Helligkeiten, zwei je Byte */
static void
MakeTexture(word t, const byte __far *src, byte __far *d)
{
    word  x, y, v, sx, sy;
    const byte *e = tex16[t];

    for (y = 0; y < TEX_H; y++) {
        for (x = 0; x < TEX_W; x++) {
            sx = x;
            sy = y;
            if (t == TX_FRAMEV) {               /* um 90 Grad gedreht */
                sx = y * 2;
                sy = x & (TEX_H - 1);
            }
            v = src[sy * (TEX_W / 2) + sx / 2];
            v = (sx & 1) ? v & 15 : v >> 4;
            if (v < e[3]) *d++ = e[0];
            else if (v < e[4]) *d++ = e[(x + y) & 1];
            else *d++ = e[1 + ((x + y) & 1)];
        }
    }
}

/* Alle Muster anlegen, beim Start. RUECKGABE: FALSE = kein Speicher */
static Boolean
TexInit(void)
{
    word t, src;

    sTex = KAlloc(NUM_TEX * TEX_SIZE);
    if (!sTex) return FALSE;
    src = SprLock(RES_TEX);
    texSeg = KLock(sTex);
    if (src && texSeg) {
        for (t = 0; t < NUM_TEX; t++) {
            MakeTexture(t, MK_FP(src, t == TX_GRASS ? TEX_SIZE / 2 : 0),
                        MK_FP(texSeg, t * TEX_SIZE));
        }
    }
    if (texSeg) KUnlock(sTex);
    SprDone();
    if (src && texSeg) return TRUE;
    KFree(sTex);
    return FALSE;
}

/* Rechteck mit Muster t fuellen, das um ox, oy verschoben ist (durch 4
 * teilbar, damit das Raster ueberall zusammenpasst) */
static void
TexBox(word t, sword l, sword top, sword r, sword b, word ox, word oy)
{
    const byte __far *row;
    byte __far *d, __far *q;
    word  x, n, k;

    if (l < cvL) l = cvL;
    if (top < cvT) top = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || top >= b) return;
    d = cvP + (word) (top - cvT) * cvW + (word) (l - cvL);
    for (; top < b; top++, d += cvW) {
        row = MK_FP(texSeg, t * TEX_SIZE + (((word) top + oy) & (TEX_H - 1)) * TEX_W);
        x = ((word) l + ox) & (TEX_W - 1);
        q = d;
        for (n = r - l; n; n -= k) {
            k = TEX_W - x;
            if (k > n) k = n;
            CopyFwd(q, row + x, k);
            q += k;
            x = 0;
        }
    }
}

/***********************************************************************
 *              Das Brett
 ***********************************************************************/

/* Fugen und Kanten: Licht, Schatten, Umriss, Goldlinie */
#define WD_LIGHT    0
#define WD_DARK     1
#define WD_GAP      2
#define WD_GOLD     3
#define WD_PAPER    4
static const byte woodCol[5][2] = {
    { C_YELLOW, C_BROWN },  { C_BROWN, C_BLACK },  { C_BLACK, C_BLACK },
    { C_YELLOW, C_YELLOW }, { C_WHITE, C_WHITE }
};
#define Wood(c)     PairOf(woodCol[c])

/* Dunkles Feld q -> Rechteck auf dem Bild */
static void
SquareBox(word q, Box *b)
{
    word r = ROW(q), c = COL(q);

    if (sFlip) {
        r = 7 - r;
        c = 7 - c;
    }
    b->l = brdX + (sword) c * cellW;
    b->t = brdY + (sword) r * cellH;
    b->r = b->l + cellW;
    b->b = b->t + cellH;
}

/* Ein Feld samt dem, was darauf leuchtet (sqMark) */
static void
PaintMarks(word q)
{
    static Box b;
    sword x, y, w;
    byte  m = sqShown[q];

    if (!m) return;
    SquareBox(q, &b);
    if (!InCanvas(&b)) return;
    if (m & MK_LAST) ToneBox(b.l, b.t, b.r, b.b, TONE_LAST);
    if (m & MK_CAN) {                   /* hier steht ein Stein, der darf */
        w = Z(3);
        ToneBox(b.l, b.t, b.r, b.t + w, TONE_GLOW);
        ToneBox(b.l, b.b - w, b.r, b.b, TONE_GLOW);
        ToneBox(b.l, b.t + w, b.l + w, b.b - w, TONE_GLOW);
        ToneBox(b.r - w, b.t + w, b.r, b.b - w, TONE_GLOW);
    }
    if (m & (MK_TARGET | MK_TIP)) {     /* Ziel: pulsierender Fleck */
        x = (b.l + b.r) / 2;
        y = (b.t + b.b) / 2;
        w = 9 + (sword) ((m >> MK_PULSE) & 3) * 2;
        ToneOval(x, y, Z(w), Z(w) * 7 / 8, TONE_GLOW);
        if (m & MK_TIP) ToneOval(x, y, Z(w - 5), Z(w - 5) * 7 / 8, TONE_LAST);
    }
    if (m & MK_CURSOR) {                /* Auswahl mit den Pfeiltasten */
        w = Z(2);
        FillBox(b.l, b.t, b.r, b.t + w, Wood(WD_PAPER));
        FillBox(b.l, b.b - w, b.r, b.b, Wood(WD_PAPER));
        FillBox(b.l, b.t, b.l + w, b.b, Wood(WD_PAPER));
        FillBox(b.r - w, b.t, b.r, b.b, Wood(WD_PAPER));
    }
}

static void
PaintBoard(void)
{
    sword l = brdX - Z(FRAME), t = brdY - Z(FRAME);
    sword r = brdX + 8 * cellW + Z(FRAME), b = brdY + 8 * cellH + Z(FRAME);
    sword e = Z(1), f = Z(FRONT), x, y, c0, c1, r0, r1, i, k;
    static Box o;

    o.l = l;
    o.t = t;
    o.r = r + Z(8);
    o.b = b + f + Z(6);
    if (!InCanvas(&o)) return;

    /* Schatten auf dem Gras, dann die Vorderkante */
    ToneBox(l + Z(6), b + f, r + Z(6), b + f + Z(5), TONE_DARK);
    ToneBox(r, t + Z(8), r + Z(6), b + f, TONE_DARK);
    FillBox(l, b, r, b + f, Wood(WD_GAP));
    TexBox(TX_FRAME, l + e, b, r - e, b + f - e, 40, 20);
    ToneBox(l + e, b, r - e, b + f - e, TONE_DARK);

    /* Rahmen: Umriss, oben und unten quer gemasert, seitlich laengs */
    FillBox(l, t, r, b, Wood(WD_GAP));
    TexBox(TX_FRAME, l + e, t + e, r - e, brdY - e, 0, 8);
    TexBox(TX_FRAME, l + e, b - Z(FRAME) + e, r - e, b, 60, 36);
    TexBox(TX_FRAMEV, l + e, brdY - e, brdX - e, b - Z(FRAME) + e, 12, 0);
    TexBox(TX_FRAMEV, r - Z(FRAME) + e, brdY - e, r - e, b - Z(FRAME) + e, 40, 16);
    FillBox(l + e, t + e, r - e, t + 2 * e, Wood(WD_LIGHT));
    FillBox(l + e, t + e, l + 2 * e, b, Wood(WD_LIGHT));
    FillBox(l + e, b - e, r - e, b, Wood(WD_LIGHT));
    /* eingelegte Goldlinie rund um das Feld */
    i = Z(4);
    x = brdX - i;
    y = brdY - i;
    FillBox(x, y, r - Z(FRAME) + i, y + e, Wood(WD_GOLD));
    FillBox(x, b - Z(FRAME) + i - e, r - Z(FRAME) + i, b - Z(FRAME) + i, Wood(WD_GOLD));
    FillBox(x, y, x + e, b - Z(FRAME) + i, Wood(WD_GOLD));
    FillBox(r - Z(FRAME) + i - e, y, r - Z(FRAME) + i, b - Z(FRAME) + i, Wood(WD_GOLD));

    /* Felder; jedes bekommt ein anderes Stueck der Maserung */
    c0 = (cvL - brdX) / cellW;
    c1 = (cvR - 1 - brdX) / cellW;
    r0 = (cvT - brdY) / cellH;
    r1 = (cvB - 1 - brdY) / cellH;
    if (c0 < 0) c0 = 0;
    if (r0 < 0) r0 = 0;
    if (c1 > 7) c1 = 7;
    if (r1 > 7) r1 = 7;
    for (i = r0; i <= r1; i++) {
        for (k = c0; k <= c1; k++) {
            x = brdX + k * cellW;
            y = brdY + i * cellH;
            TexBox(((i + k) & 1) ? TX_DARK : TX_LIGHT, x, y, x + cellW, y + cellH,
                   (word) (i * 44 + k * 76), (word) (k * 28 + i * 20));
        }
    }
    for (i = 0; i < 32; i++) PaintMarks(i);
}

/***********************************************************************
 *              Rechtecke der beweglichen Dinge
 ***********************************************************************/

/* Hoch in der Luft wirft ein Stein keinen Schatten mehr, und auf einem
 * Stapel auch nicht */
#define HAS_SHADOW(p)   ((p)->z < FIX(Z(60)) && !((p)->sq == NO_SQ && (p)->z >= FIX(Z(4)) && !(p)->anim))

static void
PieceBox(const Piece *p, Box *b)
{
    sword x = PIX(p->x), y = PIX(p->y), z = PIX(p->z);

    b->l = x - Z(21);
    b->r = x + Z(21) + 1;
    b->t = y - z - Z(p->crown ? 27 : 25);
    b->b = y - z + Z(22);
    if (HAS_SHADOW(p)) {
        if (x + z / 2 + Z(23) > b->r) b->r = x + z / 2 + Z(23);
        if (y + z / 4 + Z(20) > b->b) b->b = y + z / 4 + Z(20);
    }
}

/* Ganzes Tier und nur sein Gesicht */
static void
AnimalBox(const Animal *a, Box *b)
{
    SpriteBox(a->who ? SP_FOX : SP_IGEL, a->x, a->y - a->hop, b);
}
static void
FaceBox(const Animal *a, Box *b)
{
    b->l = a->x - Z(26);
    b->r = a->x + Z(24);
    b->t = a->y - a->hop - Z(73);
    b->b = a->y - a->hop - Z(28);
}

static void
BubbleBox(Box *b)
{
    b->l = bubL;
    b->t = bubT;
    b->r = bubR + Z(12);        /* mit der Spitze */
    b->b = bubB;
}

/***********************************************************************
 *              Alles in das Stueck malen
 ***********************************************************************/

static const byte bitCol[NUM_BITCOL] = {
    C_LIGHT_RED, C_YELLOW, C_LIGHT_CYAN, C_LIGHT_VIOLET, C_WHITE, C_LIGHT_BLUE
};

static Boolean
InCanvas(const Box *b)
{
    return OVERLAP(b->l, b->t, b->r, b->b, cvL, cvT, cvR, cvB);
}

static void
PaintAnimal(const Animal *a)
{
    word  base = a->who ? SP_FOX : SP_IGEL;
    sword x = a->x, y = a->y - a->hop;
    static Box b;

    AnimalBox(a, &b);
    b.r += Z(8);
    b.b = a->y + Z(6);
    if (!InCanvas(&b)) return;
    ToneOval(a->x + Z(3), a->y - Z(3), Z(36) - a->hop / 3, Z(8), TONE_DARK);
    DrawSprite(base + (a->up ? 1 : 0), x, y);
    if (a->who) {
        DrawSprite(SP_EYEF_L + a->eye, x - Z(2), y - Z(61));
        DrawSprite(SP_MOUTHF_N + a->mouth, x - Z(2), y - Z(43));
    } else {
        DrawSprite(SP_EYEI_L + a->eye, x, y - Z(61));
        DrawSprite(SP_MOUTHI_N + a->mouth, x, y - Z(49));
    }
}

/* Sprechblase mit runden Ecken und einer Spitze nach rechts */
static void
PaintBubble(void)
{
    static const byte cut[5] = { 5, 3, 2, 1, 1 };
    sword i, x, y, k;

    for (y = bubT; y < bubB; y++) {
        i = (y - bubT < bubB - 1 - y) ? y - bubT : bubB - 1 - y;
        i = i * 8 / sz;
        x = (i < 5) ? Z(cut[i]) : 0;
        FillBox(bubL + x, y, bubR - x, y + 1, Wood(WD_GAP));
        if (y > bubT && y < bubB - 1) {
            FillBox(bubL + x + 1, y, bubR - x - 1, y + 1, Wood(WD_PAPER));
        }
    }
    for (i = 0; i < Z(12); i++) {               /* Spitze */
        k = (Z(12) - i) / 2;
        y = (bubT + bubB) / 2 + i / 4;
        FillBox(bubR - 1 + i, y - k, bubR + i, y + k + 1, Wood(WD_GAP));
        FillBox(bubR - 1 + i, y - k + 1, bubR + i, y + k, Wood(WD_PAPER));
    }
}

/* Namensschild aus Holz; den Namen schreibt PaintSigns darauf */
static void
PaintSign(const Box *s)
{
    if (!InCanvas(s)) return;
    FillBox(s->l, s->t, s->r, s->b, Wood(WD_GAP));
    /* ohne Maserung, sonst ist der Name schwer zu lesen */
    FillBox(s->l + 1, s->t + 1, s->r - 1, s->b - 1, PAIR(C_YELLOW, C_WHITE));
    FillBox(s->l + 1, s->t + 1, s->r - 1, s->t + 2, Wood(WD_PAPER));
    FillBox(s->l + 1, s->b - 2, s->r - 1, s->b - 1, Wood(WD_LIGHT));
}

static void
PaintPiece(const Piece *p)
{
    sword x = PIX(p->x), y = PIX(p->y - p->z);

    DrawSprite((p->side == WHITE ? SP_STONEW0 : SP_STONER0) + p->spin, x, y);
    if (p->crown) DrawSprite(SP_CROWN, x, y - Z(2));
}

/* Liegt a vor b? Dann wird a spaeter gemalt. Was fliegt, kommt zuletzt. */
static Boolean
InFront(const Piece *a, const Piece *b)
{
    Boolean fa = (a->anim > AN_SLIDE), fb = (b->anim > AN_SLIDE);

    if (fa != fb) return fa;
    if (a->y != b->y) return a->y > b->y;
    return a->z > b->z;
}

static void
PaintThings(void)
{
    static const Piece *order[NUM_PIECES];
    const Piece *p;
    const Bit   *c;
    const Star  *s;
    word         i, k, n = 0;
    static Box   b;
    sword        h;

    /* Schatten der Steine, dabei die Steine nach hinten und vorn ordnen */
    for (p = pieces; p < pieces + NUM_PIECES; p++) {
        if (!p->vis) continue;
        PieceBox(p, &b);
        if (!InCanvas(&b)) continue;
        if (HAS_SHADOW(p)) {
            h = PIX(p->z);
            ToneOval(PIX(p->x) + h / 2 + Z(3), PIX(p->y) + h / 4 + Z(3),
                     Z(p->spin ? 15 : 19), Z(p->spin ? 12 : 16), TONE_DARK);
        }
        for (k = n++; k && InFront(order[k - 1], p); k--) order[k] = order[k - 1];
        order[k] = p;
    }
    /* Kaefer auf dem Rahmen */
    if (bug.on) DrawSprite(SP_BUG00 + bug.dir * 2 + ((bug.t >> 2) & 1), PIX(bug.x), PIX(bug.y));

    PaintAnimal(&animals[farSide]);
    PaintAnimal(&animals[farSide ^ 1]);
    for (i = 0; i < n; i++) PaintPiece(order[i]);

    if (crown.on) DrawSprite(SP_CROWN, PIX(crown.x), PIX(crown.y - crown.z));
    if (sBubText) PaintBubble();
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (s->on) DrawSprite(SP_STAR0 + s->size, PIX(s->x), PIX(s->y));
    }
    if (fly.on) DrawSprite(SP_FLY0 + fly.dir, PIX(fly.x), PIX(fly.y));
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on) continue;
        h = Z(4) + (Z(4) * (Sin(c->turn) >> 7)) / 128;  /* dreht sich */
        if (h < 1) h = 1;
        b.l = PIX(c->x);
        b.t = PIX(c->y) + (Z(8) - h) / 2;
        FillBox(b.l, b.t, b.l + Z(7), b.t + h, bitCol[c->col] * 0x101);
    }
}

/* Gras, Blumen und das Brett */
static void
PaintGround(void)
{
    word i;

    TexBox(TX_GRASS, cvL, cvT, cvR, cvB, 0, 0);
    for (i = 0; i < sDecoN; i++) DrawSprite(SP_DECO0 + deco[i].kind, deco[i].x, deco[i].y);
    PaintBoard();
    PaintSign(&signs[0]);
    PaintSign(&signs[1]);
}

/***********************************************************************
 *              Rechtecke zusammensetzen und zeigen
 ***********************************************************************/

/* Teil des Spielfelds neu zeichnen, in Stuecken von hoechstens CANVAS_MAX
 * Punkten */
static void
Compose(sword l, sword t, sword r, sword b)
{
    sword y;
    word  h;                    /* so viele Zeilen passen in den Block */

    l &= ~7;                    /* nur ganze Bytes des Bildschirms: das geht */
    r = (r + 7) & ~7;           /* schneller, und am Rand bleibt nichts stehen */
    if (l < 0) l = 0;
    if (t < hudH) t = hudH;
    if (r > W) r = W;           /* W ist durch 8 teilbar */
    if (b > H) b = H;
    if (l >= r || t >= b) return;
    texSeg = KLock(sTex);
    if (!texSeg) return;
    h = CANVAS_MAX / (word) (r - l);
    for (; t < b; t = y) {
        /* Vergleichen, was noch fehlt, und nicht t + h: bei einem sehr
         * schmalen Stueck passt h nicht in ein sword */
        y = ((word) (b - t) > h) ? t + (sword) h : b;
        if (!CanvasOpen(l, t, r, y)) break;
        PaintGround();
        PaintThings();
        CanvasShow();
    }
    SprDone();
    KUnlock(sTex);
}

/* Dasselbe, aber die Knoepfe und die Tafel aussparen: was darueber,
 * darunter, links und rechts von ihnen liegt. n = ab diesem Rechteck
 * pruefen; ruft sich fuer die Teile selbst auf. */
static void
ComposeAround(sword l, sword t, sword r, sword b, word n)
{
    const Box *x;

    if (l >= r || t >= b) return;
    for (; n < NUM_SOLID; n++) {
        x = &solid[n];
        if (n == SOLID_PANEL && !sPanel) continue;
        if (!OVERLAP(l, t, r, b, x->l, x->t, x->r, x->b)) continue;
        ComposeAround(l, t, r, x->t, n + 1);
        ComposeAround(l, x->b, r, b, n + 1);
        if (t < x->t) t = x->t;
        if (b > x->b) b = x->b;
        ComposeAround(l, t, x->l, b, n + 1);
        ComposeAround(x->r, t, r, b, n + 1);
        return;
    }
    Compose(l, t, r, b);
}

/* Die geaenderten Rechtecke dieses Bildes */
#define MAX_DIRTY   48
static Box  dirty[MAX_DIRTY];
static word sDirtyN;

#define AREA(l, t, r, b)    ((dword) (word) ((r) - (l)) * (word) ((b) - (t)))

/***********************************************************************
 *              Dirty
 ***********************************************************************
 * ZWECK:       Ein Rechteck zum Neuzeichnen vormerken. Es wird mit einem
 *              schon vorgemerkten vereinigt, wenn beide zusammen kaum mehr
 *              Punkte haben als einzeln und noch in ein Stueck passen. So
 *              erscheint ein Stein immer auf einmal und nicht in Teilen.
 ***********************************************************************/
static void
Dirty(const Box *n)
{
    static Box a, u;
    Box  *d;
    word  i;
    dword size;

    a = *n;
    if (a.l < 0) a.l = 0;
    if (a.t < hudH) a.t = hudH;
    if (a.r > W) a.r = W;
    if (a.b > H) a.b = H;
    if (a.l >= a.r || a.t >= a.b) return;
    for (i = 0; i < sDirtyN; ) {
        d = &dirty[i];
        u.l = (a.l < d->l) ? a.l : d->l;
        u.t = (a.t < d->t) ? a.t : d->t;
        u.r = (a.r > d->r) ? a.r : d->r;
        u.b = (a.b > d->b) ? a.b : d->b;
        size = AREA(u.l, u.t, u.r, u.b);
        if (sDirtyN < MAX_DIRTY && (size > CANVAS_MAX || size >
            AREA(a.l, a.t, a.r, a.b) + AREA(d->l, d->t, d->r, d->b) + 500)) {
            i++;
            continue;
        }
        a = u;
        *d = dirty[--sDirtyN];          /* herausnehmen und von vorn */
        i = 0;                          /* mit dem groesseren suchen */
    }
    dirty[sDirtyN++] = a;
}

/***********************************************************************
 *              Track
 ***********************************************************************
 * ZWECK:       Ein bewegliches Ding hat sich geaendert: alte und neue
 *              Stelle vormerken.
 * PARAMETER:   s   wo es auf dem Bildschirm steht
 *              on  ist es jetzt zu sehen? Dann in b.
 ***********************************************************************/
static void
Track(Shown *s, Boolean on, const Box *b)
{
    if (s->on) Dirty(&s->box);
    s->on = on;
    if (on) {
        s->box = *b;
        Dirty(b);
    }
}

/* Alles durchgehen, was sich bewegt */
static void
CheckThings(void)
{
    Piece  *p;
    Animal *a;
    Bit    *c;
    Star   *s;
    static Box b;
    word    q;
    byte    m;

    for (q = 0; q < 32; q++) {                  /* leuchtende Felder */
        m = sqMark[q];
        if (m & (MK_TARGET | MK_TIP)) m |= sPulse << MK_PULSE;
        if (m == sqShown[q]) continue;
        sqShown[q] = m;
        SquareBox(q, &b);
        Dirty(&b);
    }
    for (p = pieces; p < pieces + NUM_PIECES; p++) {
        if (!p->moved) continue;
        p->moved = FALSE;
        PieceBox(p, &b);
        Track(&p->shown, p->vis, &b);
    }
    for (a = animals; a < animals + 2; a++) {
        if (a->moved) {
            AnimalBox(a, &b);
            b.b = a->y + Z(6);
            Track(&a->shown, TRUE, &b);
        } else if (a->face) {
            FaceBox(a, &b);
            Dirty(&b);
        }
        a->moved = a->face = FALSE;
    }
    if (crown.on || crown.shown.on) {
        SpriteBox(SP_CROWN, PIX(crown.x), PIX(crown.y - crown.z), &b);
        Track(&crown.shown, crown.on, &b);
    }
    if (bug.on || bug.shown.on) {
        SpriteBox(SP_BUG00, PIX(bug.x), PIX(bug.y), &b);
        Track(&bug.shown, bug.on, &b);
    }
    if (fly.on || fly.shown.on) {
        SpriteBox(SP_FLY0, PIX(fly.x), PIX(fly.y), &b);
        Track(&fly.shown, fly.on, &b);
    }
    if (sBubNew) {
        BubbleBox(&b);
        Track(&sBubShown, sBubText != NULL, &b);
        sBubNew = FALSE;
    }
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (!s->on && !s->shown.on) continue;
        SpriteBox(SP_STAR2, PIX(s->x), PIX(s->y), &b);
        Track(&s->shown, s->on, &b);
    }
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on && !c->shown.on) continue;
        b.l = PIX(c->x);
        b.t = PIX(c->y);
        b.r = b.l + Z(7);
        b.b = b.t + Z(8);
        Track(&c->shown, c->on, &b);
    }
}

/***********************************************************************
 *              DrawChanges
 ***********************************************************************
 * ZWECK:       Alles, was sich seit dem letzten Aufruf geaendert hat, auf
 *              den Bildschirm bringen.
 * AUFGERUFEN:  GamePaint, wenn das Fenster zum Zeichnen bereit ist
 * VERAENDERT:  sFull, sPanelNew, sHudDirty, sDirtyN (danach 0)
 ***********************************************************************/
static void
DrawChanges(void)
{
    word i;

    CheckThings();
    if (sFull) {                                /* alles neu */
        sDirtyN = 0;
        sHudDirty = HUD_ALL;
    } else if (sPanelNew && !sPanel) Dirty(&solid[SOLID_PANEL]);

    if (sPanel && (sPanelNew || sFull)) PaintPanel();
    if (sFull) {
        ComposeAround(0, hudH, W, H, 0);
        PaintSigns(NULL);
        PaintRest();
    }
    for (i = 0; i < sDirtyN; i++) {
        ComposeAround(dirty[i].l, dirty[i].t, dirty[i].r, dirty[i].b, 0);
    }
    /* Schrift auf Schildern und Sprechblase, wo eben gemalt wurde */
    for (i = 0; i < sDirtyN; i++) {
        dirty[i].l &= ~7;                       /* soviel hat Compose gemalt */
        dirty[i].r = (dirty[i].r + 7) & ~7;
        PaintSigns(&dirty[i]);
    }
    if (sHudDirty) PaintHud(sHudDirty);
    sDirtyN = 0;
    sFull = FALSE;
    sHudDirty = 0;
    sPanelNew = FALSE;
}
