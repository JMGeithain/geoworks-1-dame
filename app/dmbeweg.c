/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmbeweg.c  -  alles, was sich bewegt
 *
 *  Steine, Krone, Igel und Fuchs, Marienkaefer, Schmetterling, Sterne und
 *  Konfetti. Die Funktionen Step... rechnen jeweils 1/30 Sekunde weiter;
 *  gezeichnet wird in dmbild.c. Orte sind in 1/16 Bildpunkt.
 *
 ***********************************************************************/

/***********************************************************************
 *              Winkel
 ***********************************************************************/

#define EINS        16384

/* Viertelkreis in 16 Schritten, mal EINS */
static const sword quarter[17] = {
    0,1606,3196,4756,6270,7723,9102,10394,11585,12665,13623,14449,15137,15679,
    16069,16305,16384
};

/* Sinus; der volle Kreis hat 65536 Schritte */
static sword
Sin(word a)
{
    word  i;
    sword v;

    i = a & 0x7fff;
    if (i > 0x4000) i = 0x8000 - i;
    v = quarter[i >> 10];
    if (i & 1023) {             /* zwischen zwei Stuetzstellen */
        v += (sword) (((sdword) (quarter[(i >> 10) + 1] - v) * (sword) (i & 1023)) >> 10);
    }
    return (a & 0x8000) ? -v : v;
}

/***********************************************************************
 *              Orte
 ***********************************************************************/

/* Wo steht eine Figur in Ruhe? (1/16 Punkt) */
static void
HomePos(const Piece *p, sword *x, sword *y, sword *z)
{
    static Box b;
    word t;

    if (p->sq != NO_SQ) {
        SquareBox(p->sq, &b);
        *x = FIX((b.l + b.r) / 2);
        *y = FIX((b.t + b.b) / 2 + Z(2));
        *z = 0;
        return;
    }
    /* geschlagen: auf einem der vier Stapel des Gegners */
    t = OTHER(p->side) - 1;
    *x = FIX(trayX + Z(19) + (sword) (p->tray & 3) * Z(39));
    *y = FIX(trayY[t]);
    *z = FIX((sword) (p->tray >> 2) * Z(5));
}

/* Figur ruhig hinstellen */
static void
PlacePiece(Piece *p)
{
    HomePos(p, &p->x, &p->y, &p->z);
    p->anim = AN_NONE;
    p->spin = 0;
    p->vis = p->moved = TRUE;
}

/***********************************************************************
 *              Sterne, Konfetti
 ***********************************************************************/

/* n Sterne spruehen von x, y weg (1/16 Punkt) */
static void
Sparkle(sword x, sword y, word n)
{
    Star *s;

    for (s = stars; s < stars + NUM_STARS && n; s++) {
        if (s->on) continue;
        s->on = TRUE;
        s->size = 2;
        s->t = 10 + Rnd(10);
        s->x = x;
        s->y = y;
        s->vx = Z((sword) Rnd(101) - 50);
        s->vy = Z(-(sword) Rnd(56) - 10);
        n--;
    }
}

static void
Confetti(word count)
{
    Bit *c;

    for (c = bits; c < bits + NUM_BITS && count; c++) {
        if (c->on) continue;
        c->on = TRUE;
        c->col = (byte) Rnd(NUM_BITCOL);
        c->x = FIX(Z(10) + (sword) Rnd(W - Z(30)));
        c->y = FIX(hudH - (sword) Rnd(H / 3));      /* nach und nach */
        c->vx = Z((sword) Rnd(33) - 16);
        c->vy = Z(24 + Rnd(28));
        c->turn = Rnd(32768U) * 2;
        c->spin = 1800 + Rnd(4000);
        count--;
    }
}

static void
StepBits(void)
{
    Bit  *c;
    Star *s;

    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on) continue;
        c->y += c->vy;
        c->x += c->vx + Z(Sin(c->turn / 2) >> 10);  /* schaukelt */
        c->turn += c->spin;
        if (c->y > FIX(H)) c->on = FALSE;
    }
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (!s->on) continue;
        s->x += s->vx;
        s->y += s->vy;
        s->vy += Z(5);
        if (!--s->t) s->on = FALSE;
        else if (s->t < 10) s->size = s->t / 5;
    }
}

/***********************************************************************
 *              Bewegung der Steine
 ***********************************************************************/

/* Bewegung von hier nach Hause beginnen (HomePos). wait = Schritte
 * Verzoegerung */
static void
StartAnim(Piece *p, byte kind, word steps, word wait)
{
    if (sOpts & OPT_QUICK) steps = steps / 2 + 1;
    p->anim = kind;
    p->t = -(sword) wait;
    p->dur = steps;
    p->sx = p->x;
    p->sy = p->y;
    p->sz = p->z;
    HomePos(p, &p->ex, &p->ey, &p->ez);
}

/* Stein n - 1 aufnehmen: Er schwebt ueber seinem Feld. */
static void
Lift(word n)
{
    Piece *p = &pieces[n - 1];

    PlacePiece(p);
    p->anim = AN_HOLD;
    p->t = 0;
}

/* Hoehe beim Fallen, 0 .. EINS; p = 0 .. EINS: faellt und huepft noch
 * zweimal */
static sword
Fall(word p)
{
    word q;

    if (p < 9800) return EINS - (sword) ((dword) p * p / 5862);
    if (p < 13800) {
        q = p - 9800;
        return (sword) ((dword) q * (4000 - q) / 3000);
    }
    q = p - 13800;
    return (sword) ((dword) q * (2584 - q) / 4000);
}

/* Weich anfahren und bremsen: 3p^2 - 2p^3 */
static sword
Smooth(word p)
{
    sword e = Mul14(p, p);
    return e + 2 * Mul14(e, EINS - p);
}

static void
StepPiece(Piece *p)
{
    word  q;
    sword e, arc;

    if (p->anim == AN_NONE || p->anim == AN_DRAG) return;
    p->t++;
    if (p->t <= 0) return;
    p->moved = TRUE;
    if (p->anim == AN_HOLD) {                   /* schwebt auf und ab */
        e = (p->t < 5) ? p->t * Z(1) : Z(5);
        p->z = FIX(e) + Z(Sin(p->t * 1700) >> 9);
        return;
    }
    if ((word) p->t >= p->dur) {                /* angekommen */
        PlacePiece(p);
        SndSoft(SND_PLACE0 + Rnd(2));
        return;
    }
    q = (word) ((dword) (word) p->t * EINS / p->dur);   /* 0 .. EINS */
    if (p->anim == AN_DROP) {
        p->vis = TRUE;
        p->x = p->ex;
        p->y = p->ey;
        p->z = Mul14(FIX(Z(230)), Fall(q));
        p->spin = (q < 9800) ? (byte) ((9800 - q) / 900) % NUM_SPIN : 0;
        return;
    }
    e = Smooth(q);
    p->x = p->sx + Mul14(p->ex - p->sx, e);
    p->y = p->sy + Mul14(p->ey - p->sy, e);
    switch (p->anim) {                          /* Hoehe des Bogens */
    case AN_SLIDE:
        arc = 7;
        break;
    case AN_HOP:
        arc = 15;
        break;
    case AN_JUMP:                               /* mit Salto, ohne Krone */
        arc = 32;
        if (!p->crown) p->spin = (byte) (q >> 11) % NUM_SPIN;
        break;
    case AN_FLY:                                /* wirbelt auf den Stapel */
        arc = 80;
        p->spin = (byte) (q / 683) % NUM_SPIN;
        break;
    }
    arc = Mul14(Mul14(q, EINS - q), Z(arc * 16) * 4);
    p->z = p->sz + Mul14(p->ez - p->sz, e) + arc;
}

static Boolean
PiecesMoving(void)
{
    const Piece *p;
    for (p = pieces; p < pieces + NUM_PIECES; p++) {
        if (p->anim != AN_NONE && p->anim < AN_HOLD) return TRUE;
    }
    return FALSE;
}

/* Alle Steine einer Seite huepfen nacheinander */
static void
HopAll(byte side)
{
    word i, n = 0;

    for (i = 0; i < NUM_PIECES; i++) {
        if (pieces[i].side != side || pieces[i].sq == NO_SQ || pieces[i].anim) continue;
        StartAnim(&pieces[i], AN_HOP, 14, n * 3);
        n++;
    }
}

/***********************************************************************
 *              Igel und Fuchs
 ***********************************************************************/

/* Laune eines Tiers fuer so viele Schritte */
static void
SetMood(byte side, byte mood, word steps)
{
    animals[side - 1].mood = mood;
    animals[side - 1].moodT = steps;
}

/* Sprechblase fuer so viele Schritte */
static void
Say(byte side, const char *text, word steps)
{
    const Animal *a = &animals[side - 1];

    bubT = a->y - Z(66);
    bubB = bubT + Z(24);
    sBubText = text;
    sBubT = steps;
    sBubNew = TRUE;
}
static void
Hush(void)
{
    if (!sBubText) return;
    sBubText = NULL;
    sBubNew = TRUE;
}

/* Einen von drei aufeinander folgenden Spruechen */
static void
SayOne(byte side, const char *const *text, word steps)
{
    Say(side, text[Rnd(3)], steps);
}
static const char *const sayHit[3]  = { StrHapps, StrSchwupps, StrHab };
static const char *const sayOuch[3] = { StrAutsch, StrOhNein, StrHey };

/* Wohin schaut es, wenn dort etwas passiert? */
static byte
EyesTo(const Animal *a, sword x, sword y)
{
    if (x < a->x - Z(50)) return EY_LEFT;
    if (x > a->x + Z(40)) return EY_RIGHT;
    return (y > a->y - Z(40)) ? EY_DOWN : EY_FRONT;
}

/***********************************************************************
 *              StepAnimal
 ***********************************************************************
 * ZWECK:       Gesicht und Haltung eines Tiers fuer diesen Schritt
 *              bestimmen. Neu gezeichnet wird nur, was sich aendert.
 ***********************************************************************/
static void
StepAnimal(Animal *a)
{
    byte    eye, mouth = MO_NORMAL;
    Boolean up = FALSE;
    sword   hop = 0, q;

    if (a->moodT && !--a->moodT) a->mood = MD_NONE;
    a->t++;
    if (!a->glanceT--) {                        /* mal hierhin, mal dorthin */
        a->glanceT = 50 + Rnd(110);
        a->glance = (Rnd(4) == 0);
    }
    if (!a->blinkT--) a->blinkT = 60 + Rnd(120);

    eye = a->glance ? EY_FRONT : EyesTo(a, sFocusX, sFocusY);
    switch (a->mood) {
    case MD_CHEER:                              /* huepft und winkt */
        up = TRUE;
        q = a->t & 15;
        hop = Z(q * (16 - q)) / 5;
        eye = EY_HAPPY;
        mouth = MO_OPEN;
        break;
    case MD_HAPPY:
        eye = EY_HAPPY;
        mouth = MO_OPEN;
        break;
    case MD_SAD:
        eye = EY_SAD;
        mouth = MO_SAD;
        break;
    case MD_THINK:
        eye = ((a->t / 28) & 1) ? EY_LEFT : EY_DOWN;
        break;
    case MD_SLEEP:
        eye = EY_CLOSED;
        break;
    }
    if (a->blinkT < 4 && eye < EY_CLOSED) eye = EY_CLOSED;
    if (up != a->up || hop != a->hop) a->moved = TRUE;
    if (eye != a->eye || mouth != a->mouth) a->face = TRUE;
    a->up = up;
    a->hop = hop;
    a->eye = eye;
    a->mouth = mouth;
}

/***********************************************************************
 *              Marienkaefer und Schmetterling
 ***********************************************************************/

/* Der Kaefer krabbelt links am Rahmen hoch, oben entlang und rechts wieder
 * hinunter; manchmal bleibt er kurz sitzen. */
static void
StepBug(void)
{
    sword l = FIX(brdX - Z(9)), t = FIX(brdY - Z(9));
    sword r = FIX(brdX + 8 * cellW + Z(9)), v = Z(12);

    if (!bug.on) {
        if (bug.wait) {
            bug.wait--;
            return;
        }
        bug.on = TRUE;
        bug.t = 0;
        bug.dir = 3;
        bug.x = l;
        bug.y = FIX(H + Z(8));
    }
    if (bug.wait) {                             /* ruht sich aus */
        bug.wait--;
        return;
    }
    if (!Rnd(150)) bug.wait = 20 + Rnd(50);
    bug.t++;
    switch (bug.dir) {
    case 3:
        bug.y -= v;
        if (bug.y <= t) bug.dir = 0;
        break;
    case 0:
        bug.x += v;
        if (bug.x >= r) bug.dir = 1;
        break;
    case 1:
        bug.y += v;
        if (bug.y > FIX(H + Z(8))) {
            bug.on = FALSE;
            bug.wait = 900 + Rnd(1800);
        }
        break;
    }
}

/* Der Falter flattert in Schlangenlinien von rechts nach links */
static void
StepFly(void)
{
    static const byte wing[4] = { 0, 1, 2, 1 };

    if (!fly.on) {
        if (fly.wait) {
            fly.wait--;
            return;
        }
        fly.on = TRUE;
        fly.t = 0;
        fly.x = FIX(W + Z(12));
        fly.ground = hudH + Z(60) + (sword) Rnd(H - hudH - Z(120));
    }
    fly.t++;
    fly.x -= Z(24) + Z(Sin(fly.t * 900) >> 10);
    fly.y = FIX(fly.ground) + Z(Sin(fly.t * 1300) >> 4) / 2 + Z(Sin(fly.t * 4100) >> 6);
    fly.dir = wing[(fly.t >> 1) & 3];
    if (fly.x < -FIX(Z(14))) {
        fly.on = FALSE;
        fly.wait = 700 + Rnd(1500);
    }
}

/***********************************************************************
 *              Die Krone
 ***********************************************************************/

/* Sie faellt auf den Stein n - 1 (land) oder huepft von x, y davon */
static void
StepCrown(void)
{
    word   q;
    Piece *p;

    if (!crown.on) return;
    crown.t++;
    if (crown.piece) {
        p = &pieces[crown.piece - 1];
        q = (word) ((dword) (word) crown.t * EINS / 26);
        if (q >= EINS) {
            crown.on = FALSE;
            p->crown = p->moved = TRUE;
            return;
        }
        crown.x = p->x;
        crown.y = p->y;
        crown.z = Mul14(FIX(Z(150)), Fall(q)) + FIX(Z(2));
        if (crown.t == 16) {                    /* sitzt */
            Sparkle(crown.x, crown.y - FIX(Z(12)), 9);
            Snd(SND_CROWN);
        }
    } else {
        crown.x += Z(28);
        crown.z += Z(90 - 11 * (sword) crown.t);
        if (crown.t > 22) crown.on = FALSE;
    }
}
