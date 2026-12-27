/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmregel.c  -  Spielregeln und Computergegner
 *
 *  Hier steht, welche Zuege es gibt und wie der Computer einen davon
 *  aussucht. Nichts in dieser Datei zeichnet oder kennt Fenster.
 *
 *  Das Brett ist ein Feld von 32 Bytes, eins je dunklem Feld, Zeile fuer
 *  Zeile von oben links:
 *          . 0 . 1 . 2 . 3         Rot steht am Anfang auf 0 .. 11 und
 *          4 . 5 . 6 . 7 .         zieht nach unten, Weiss steht auf
 *          . 8 . 9 .10 .11         20 .. 31 und zieht nach oben.
 *              ...
 *
 *  Das Spielfeld sucht damit die erlaubten Zuege, der Computer denkt
 *  damit nach, und beides abwechselnd. Darum steckt alles Veraenderliche
 *  in einem Gen, von dem jeder sein eigenes hat.
 *
 ***********************************************************************/

/***********************************************************************
 *              Zufall
 ***********************************************************************/

static dword sSeed;             /* Zustand; der Start kommt von der Uhr */

/* Zufallszahl 0 .. n-1 (n hoechstens 32768). Von der Kongruenz-Folge
 * werden nur die oberen Bits benutzt, die unteren sind nicht zufaellig
 * genug. */
static word
Rnd(word n)
{
    sSeed = sSeed * 1664525L + 1013904223L;
    return (word) (((sSeed >> 17) * n) >> 15);
}

/***********************************************************************
 *              Das Brett
 ***********************************************************************/

/* Inhalt eines Feldes: Farbe und Bit fuer die Dame */
#define EMPTY       0
#define WHITE       1
#define RED         2
#define KING        4
#define SIDE(p)     ((p) & 3)
#define OTHER(s)    ((s) ^ 3)

#define ROW(q)      ((q) >> 2)
#define COL(q)      ((((q) & 3) << 1) + (((q) & 4) ? 0 : 1))
#define NO_SQ       0xff

/* Nachbarfeld in den Richtungen 0 .. 3: oben links, oben rechts, unten
 * links, unten rechts. Weisse Steine ziehen nach 0 und 1, rote nach 2, 3 */
static byte nb[32][4];

static void
InitBoard(void)
{
    static const sbyte dr[4] = { -1, -1, 1, 1 }, dc[4] = { -1, 1, -1, 1 };
    word  q, d;
    sword r, c;

    for (q = 0; q < 32; q++) {
        for (d = 0; d < 4; d++) {
            r = (sword) ROW(q) + dr[d];
            c = (sword) COL(q) + dc[d];
            nb[q][d] = (r < 0 || r > 7 || c < 0 || c > 7) ? NO_SQ
                                                         : (byte) (r * 4 + c / 2);
        }
    }
}

/***********************************************************************
 *              Zuege
 ***********************************************************************/

/* Bits der Regeln */
#define R_FLY       1           /* Dame zieht beliebig weit (deutsche Regeln) */
#define R_MUST      2           /* Schlagzwang */

#define MAX_JUMPS   12
typedef struct {
    byte from, to;
    byte n;                     /* so viele Steine werden geschlagen */
    byte crown;                 /* wird dabei zur Dame */
    byte path[MAX_JUMPS];       /* Landefelder, das letzte ist to */
    byte cap[MAX_JUMPS];        /* geschlagene Felder */
} Move;

typedef struct {
    byte  bd[32];
    byte  rules;                /* R_... */
    Move *list;                 /* hierhin schreibt GenMoves */
    word  num, max;             /* so viele sind es; so viele passen */
} Gen;

/* Letzte Reihe fuer einen Stein? */
#define LASTROW(side, q)    ((side) == WHITE ? (q) < 4 : (q) >= 28)

static void
AddMove(Gen *g, const Move *m)
{
    if (g->num < g->max) g->list[g->num++] = *m;
}

/***********************************************************************
 *              Jumps
 ***********************************************************************
 * ZWECK:       Alle Schlagfolgen einer Figur suchen; ruft sich fuer jeden
 *              weiteren Sprung selbst auf.
 * PARAMETER:   m   Folge bis hierher; m->n Steine sind schon geschlagen
 *              q   dort steht die Figur jetzt (auf bd ist sie weggenommen)
 *              p   die Figur
 * RUECKGABE:   TRUE = es ging noch weiter
 * HINWEIS:     Steine schlagen nur vorwaerts, die Dame in alle Richtungen;
 *              sie landet immer direkt hinter dem geschlagenen Stein.
 *              Geschlagene Steine bleiben bis zum Ende des Zuges stehen;
 *              ueber keinen darf man zweimal springen.
 ***********************************************************************/
static Boolean
Jumps(Gen *g, Move *m, byte q, byte p)
{
    word    d, i, last;
    byte    c, t;
    Boolean any = FALSE;

    if (m->n == MAX_JUMPS) return FALSE;
    d = (p & KING || p == WHITE) ? 0 : 2;
    last = (p & KING || p == RED) ? 3 : 1;
    for (; d <= last; d++) {
        c = nb[q][d];
        if ((p & KING) && (g->rules & R_FLY)) {
            while (c != NO_SQ && !g->bd[c]) c = nb[c][d];
        }
        if (c == NO_SQ || SIDE(g->bd[c]) != OTHER(SIDE(p))) continue;
        for (i = 0; i < m->n && m->cap[i] != c; i++) ;
        if (i < m->n) continue;             /* schon geschlagen */
        t = nb[c][d];
        if (t == NO_SQ || g->bd[t]) continue;

        any = TRUE;
        m->cap[m->n] = c;
        m->path[m->n] = t;
        m->n++;
        if (!Jumps(g, m, t, p)) {           /* hier ist die Folge zu Ende */
            m->to = t;
            m->crown = !(p & KING) && LASTROW(SIDE(p), t);
            AddMove(g, m);
        }
        m->n--;
    }
    return any;
}

/***********************************************************************
 *              GenMoves
 ***********************************************************************
 * ZWECK:       Alle erlaubten Zuege einer Seite nach g->list schreiben.
 * RUECKGABE:   TRUE = darunter sind Schlagzuege; sie stehen vorn
 * HINWEIS:     Bei Schlagzwang gibt es nur Schlagzuege, sobald einer
 *              moeglich ist. bd ist danach unveraendert.
 ***********************************************************************/
static Boolean
GenMoves(Gen *g, byte side)
{
    word    q, d, first, last;
    byte    p, t;
    Boolean hits;
    static Move mv;

    g->num = 0;
    memset(&mv, 0, sizeof(mv));
    for (q = 0; q < 32; q++) {
        p = g->bd[q];
        if (SIDE(p) != side) continue;
        mv.from = (byte) q;
        mv.n = 0;
        g->bd[q] = EMPTY;       /* sie steht sich selbst nicht im Weg */
        Jumps(g, &mv, (byte) q, p);
        g->bd[q] = p;
    }
    hits = (g->num != 0);
    if (hits && (g->rules & R_MUST)) return TRUE;

    mv.n = 0;
    for (q = 0; q < 32; q++) {
        p = g->bd[q];
        if (SIDE(p) != side) continue;
        first = (p & KING || side == WHITE) ? 0 : 2;
        last = (p & KING || side == RED) ? 3 : 1;
        for (d = first; d <= last; d++) {
            for (t = nb[q][d]; t != NO_SQ && !g->bd[t]; t = nb[t][d]) {
                mv.from = (byte) q;
                mv.to = mv.path[0] = t;
                mv.crown = !(p & KING) && LASTROW(side, t);
                AddMove(g, &mv);
                if (!(p & KING) || !(g->rules & R_FLY)) break;
            }
        }
    }
    return hits;
}

/* Zug auf einem Brett ausfuehren */
static void
DoMove(byte *bd, const Move *m)
{
    word i;
    byte p = bd[m->from];

    bd[m->from] = EMPTY;
    for (i = 0; i < m->n; i++) bd[m->cap[i]] = EMPTY;
    bd[m->to] = m->crown ? (p | KING) : p;
}

/***********************************************************************
 *              Der Computer
 ***********************************************************************
 *  Er spielt alle Zuege und Antworten in Gedanken durch (Alpha-Beta-
 *  Suche), erst einen Halbzug tief, dann zwei, drei ..., bis die Tiefe
 *  seiner Spielstaerke erreicht oder die Bedenkzeit um ist. Solange noch
 *  geschlagen werden kann, sieht er auch darueber hinaus.
 *
 *  Das Programm hat hier nur einen Thread. Damit sich derweil auf
 *  dem Spielfeld alles weiter bewegt, geht das Nachdenken in kleinen
 *  Happen: ThinkBegin() legt los, ThinkSome(n) untersucht n Stellungen
 *  weiter und kehrt zurueck. Darum ruft sich die Suche nicht selbst auf;
 *  was sie sich je Halbzug merken muss, steht in ply[].
 ***********************************************************************/

#define NUM_LEVELS  5
typedef struct {
    byte depth;                 /* so viele Halbzuege im voraus */
    byte seconds;               /* hoechstens so lange */
    byte noise;                 /* so ungenau schaetzt er, 100 = ein Stein */
    byte slip;                  /* zieht in so viel Prozent irgendetwas */
} Level;
static const Level levelTab[NUM_LEVELS] = {
    { 1, 1, 90, 30 },           /* Kinderleicht */
    { 2, 2, 45, 8 },            /* Leicht */
    { 4, 3, 12, 0 },            /* Mittel */
    { 7, 5, 0, 0 },             /* Stark */
    { 16, 9, 0, 0 }             /* Meister */
};

#define MAX_PLY     26          /* tiefer rechnet er nie */
#define NUM_POOL    420         /* Platz fuer Zuege auf dem ganzen Weg */
#define WON         30000

static Gen     ai;
static Move    aiPool[NUM_POOL];
static byte    aiBoard[MAX_PLY + 1][32];
static byte    aiKill[MAX_PLY + 1][2];  /* hat zuletzt widerlegt: von, nach */

/* Ein Halbzug auf dem Weg, der gerade untersucht wird. ply[0] ist der
 * Computer selbst; dort steht in k der wievielte Zug dran ist. */
typedef struct {
    byte  side;                 /* wer am Zug ist */
    byte  kill;                 /* TRUE = Ergebnis steht fest, Rest egal */
    word  base, num, k;         /* seine Zuege in aiPool; jetziger Zug */
    sword depth;                /* so viele Halbzuege noch */
    sword lo, hi, best;         /* nur Werte dazwischen interessieren */
} Ply;
static Ply     ply[MAX_PLY + 1];

static Boolean aiOn;                    /* er denkt gerade nach */
static word    aiP;                     /* so tief steckt er */
static word    aiNum;                   /* Zuege zur Auswahl */
static word    aiTop;                   /* der beste davon in dieser Runde */
static sword   aiDepth;                 /* Tiefe dieser Runde */
static const Level *aiLv;
static word    aiSince, aiTicks;        /* Beginn, Bedenkzeit (KTicks) */

/***********************************************************************
 *              Rate
 ***********************************************************************
 * ZWECK:       Stellung schaetzen, 100 = ein Stein mehr.
 * RUECKGABE:   > 0: gut fuer side
 ***********************************************************************/
static sword
Rate(const byte *bd, byte side)
{
    static const byte ahead[8] = { 0, 1, 3, 6, 10, 16, 26, 0 };
    sword v = 0, king = (ai.rules & R_FLY) ? 300 : 160;
    word  q, r, c, men[3];
    byte  p;

    men[WHITE] = men[RED] = 0;
    for (q = 0; q < 32; q++) {
        p = bd[q];
        if (!p) continue;
        r = ROW(q);
        c = COL(q);
        men[SIDE(p)]++;
        if (p & KING) {
            /* in der Mitte sieht die Dame mehr */
            if (r > 1 && r < 6 && c > 1 && c < 6) v += (p & WHITE) ? 8 : -8;
            v += (p & WHITE) ? king : -king;
        } else if (p & WHITE) {
            v += 100 + ahead[7 - r];
            if (c > 1 && c < 6) v += 3;
            if (r == 7) v += 9;             /* haelt die Grundreihe */
        } else {
            v -= 100 + ahead[r];
            if (c > 1 && c < 6) v -= 3;
            if (r == 0) v -= 9;
        }
    }
    /* Wer vorn liegt, tauscht gern */
    r = 24 - men[WHITE] - men[RED];
    if (men[WHITE] > men[RED]) v += 2 * r;
    if (men[WHITE] < men[RED]) v -= 2 * r;
    return (side == WHITE) ? v : -v;
}

/***********************************************************************
 *              Enter
 ***********************************************************************
 * ZWECK:       Die Stellung aiBoard[p] zu untersuchen beginnen. In ply[p]
 *              stehen schon side, depth, lo, hi und base.
 * RUECKGABE:   TRUE = ihr Wert steht sofort fest, naemlich in ply[p].best
 ***********************************************************************/
static Boolean
Enter(word p)
{
    Ply    *f = &ply[p];
    Move   *list = aiPool + f->base;
    static Move tmp;
    word    i;
    Boolean hits;

    memcpy(ai.bd, aiBoard[p], 32);
    ai.list = list;
    ai.max = NUM_POOL - f->base;
    hits = GenMoves(&ai, f->side);
    f->num = ai.num;
    f->k = 0;
    f->kill = FALSE;
    f->best = -WON;
    if (!f->num) {                              /* verloren */
        f->best = -WON + (sword) p;
        return TRUE;
    }
    if (p >= MAX_PLY || f->base + f->num + 40 > NUM_POOL || (f->depth <= 0 && !hits)) {
        f->best = Rate(ai.bd, f->side);
        return TRUE;
    }
    if (f->depth <= 0 && !(ai.rules & R_MUST)) {    /* er muss ja nicht schlagen */
        f->best = Rate(ai.bd, f->side);
        if (f->best >= f->hi) return TRUE;
        if (f->best > f->lo) f->lo = f->best;
    }
    /* Was in dieser Tiefe eben gut war, zuerst versuchen */
    for (i = 1; i < f->num; i++) {
        if (list[i].from == aiKill[p][0] && list[i].to == aiKill[p][1]) {
            tmp = list[0];
            list[0] = list[i];
            list[i] = tmp;
            break;
        }
    }
    return FALSE;
}

/* Der jetzige Zug von ply[p] hat den Wert v: vergleichen und weiter */
static void
Result(word p, sword v)
{
    Ply  *f = &ply[p];
    Move *m = aiPool + f->base + f->k;

    if (!p) {                                   /* einer der eigenen Zuege */
        if (aiLv->noise && v > -WON / 2 && v < WON / 2) v += Rnd(aiLv->noise);
        if (v > f->best) {
            f->best = v;
            aiTop = f->k;
        }
    } else {
        if (v > f->best) f->best = v;
        if (v > f->lo) f->lo = v;
        if (f->lo >= f->hi) {
            aiKill[p][0] = m->from;
            aiKill[p][1] = m->to;
            f->kill = TRUE;
        }
    }
    f->k++;
}

/* Den besten Zug der Runde nach vorn: Mit ihm faengt die naechste an. Das
 * gilt auch fuer eine abgebrochene Runde, denn ihr erster Zug war der
 * beste der vorigen. */
static void
TopFirst(void)
{
    static Move tmp;
    word i;

    tmp = aiPool[aiTop];
    for (i = aiTop; i; i--) aiPool[i] = aiPool[i - 1];
    aiPool[0] = tmp;
    aiTop = 0;
}

static void
Round(void)
{
    ply[0].k = 0;
    ply[0].best = -WON;
    aiTop = 0;
    aiP = 0;
}

/***********************************************************************
 *              ThinkBegin
 ***********************************************************************
 * ZWECK:       Anfangen, den besten Zug zu suchen; weiter geht es mit
 *              ThinkSome.
 * PARAMETER:   bd, side, rules     Stellung, wer dran ist, Regeln
 *              level               Staerke: Index in levelTab
 ***********************************************************************/
static void
ThinkBegin(const byte *bd, byte side, byte rules, word level)
{
    static Move tmp;
    word i, k;

    aiLv = &levelTab[level];
    aiSince = KTicks();
    aiTicks = (word) aiLv->seconds * 18;
    memset(aiKill, NO_SQ, sizeof(aiKill));
    memcpy(aiBoard[0], bd, 32);
    memcpy(ai.bd, bd, 32);
    ai.rules = rules;
    ai.list = aiPool;
    ai.max = NUM_POOL;
    GenMoves(&ai, side);
    aiNum = ai.num;
    ply[0].side = side;
    ply[0].base = 0;
    ply[0].num = aiNum;
    aiDepth = 1;

    /* mischen, damit nicht jedes Spiel gleich verlaeuft */
    for (i = aiNum - 1; i; i--) {
        k = Rnd(i + 1);
        tmp = aiPool[i];
        aiPool[i] = aiPool[k];
        aiPool[k] = tmp;
    }
    /* nichts zu ueberlegen, oder er zieht irgendetwas */
    if (aiNum < 2 || Rnd(100) < aiLv->slip) aiDepth = 100;
    Round();
    aiOn = TRUE;
}

/***********************************************************************
 *              ThinkSome
 ***********************************************************************
 * ZWECK:       n Stellungen weiter suchen.
 * RUECKGABE:   TRUE = fertig; der Zug steht in aiPool[0]
 ***********************************************************************/
static Boolean
ThinkSome(word n)
{
    Ply  *f, *g;
    Move *m;

    if (KTicks() - aiSince > aiTicks) {         /* die Bedenkzeit ist um */
        TopFirst();
        aiOn = FALSE;
        return TRUE;
    }
    while (n) {
        f = &ply[aiP];
        if (!aiP && (f->k == f->num || aiDepth > (sword) aiLv->depth)) {
            /* Runde vorbei: eine tiefer, wenn es noch etwas bringt */
            TopFirst();
            if (++aiDepth > (sword) aiLv->depth || f->best > WON / 2 || f->best < -WON / 2) {
                aiOn = FALSE;
                return TRUE;
            }
            Round();
            continue;
        }
        m = aiPool + f->base + f->k;
        if (aiP) {
            /* tief unten zaehlen nur noch Schlagzuege */
            if (f->depth <= 0) while (f->k < f->num && !m->n) f->k++, m++;
            if (f->kill || f->k == f->num) {    /* fertig: einen Halbzug zurueck */
                aiP--;
                Result(aiP, -f->best);
                continue;
            }
        }
        /* den naechsten Zug ausprobieren */
        g = f + 1;
        memcpy(aiBoard[aiP + 1], aiBoard[aiP], 32);
        DoMove(aiBoard[aiP + 1], m);
        g->side = OTHER(f->side);
        g->base = f->base + f->num;
        if (aiP) {
            g->depth = f->depth - 1;
            g->lo = -f->hi;
            g->hi = -f->lo;
        } else {
            g->depth = aiDepth - 1;
            g->lo = -WON;
            g->hi = aiLv->noise ? WON : -f->best;
        }
        n--;
        if (Enter(aiP + 1)) Result(aiP, -g->best);
        else aiP++;
    }
    return FALSE;
}
