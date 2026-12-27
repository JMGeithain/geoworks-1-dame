/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmtafel.c  -  Leiste, Knoepfe, Schilder und Tafel
 *
 *  Alles mit Schrift zeichnet GEOS direkt. Die Leiste oben sagt, wer am
 *  Zug ist; die Tafel liegt ueber dem Brett: Titel und Spielende.
 *
 ***********************************************************************/

/***********************************************************************
 *              Farben
 ***********************************************************************/

/* Farbnamen: Index in colTab */
#define CL_BLACK    0
#define CL_WHITE    1
#define CL_BAR      2           /* GEOS-Grau */
#define CL_BARD     3           /* Schattenkante */
#define CL_TITLE    4           /* Kopfzeilen */
#define CL_ACCENT   5           /* hervorgehobener Text */
#define CL_BROWN    6           /* Schrift auf Holz */
#define CL_HOVER    7           /* Zeile, in der getippt wird */
#define CL_GRASS    8
#define NUM_CL      9

static const byte colTab[NUM_CL] = {
    C_BLACK, C_WHITE, C_LIGHT_GRAY, C_DARK_GRAY, C_BLUE, C_RED, C_BLACK,
    C_YELLOW, C_GREEN
};

static void
TextColor(word c)
{
    KTextColor(colTab[c]);
}
static void
Fill(word c, sword l, sword t, sword r, sword b)
{
    if (l >= r || t >= b) return;
    KAreaColor(colTab[c]);
    KFillRect(l, t, r - 1, b - 1);      /* GeoWorks 1 zaehlt den Rand mit */
}

/* Was vom Fenster neben dem Spielfeld uebrig ist, meist nur ein Streifen
 * rechts, weil W durch 8 teilbar sein muss */
static void
PaintRest(void)
{
    Fill(CL_GRASS, W, hudH, sWinW, sWinH);
    Fill(CL_GRASS, 0, H, W, sWinH);
}

/***********************************************************************
 *              Text
 ***********************************************************************/

static char  tBuf[80];                  /* hier werden Texte zusammengesetzt */
static word  tLen;

static void
TNew(void)
{
    tLen = 0;
    tBuf[0] = 0;
}

/* Text anhaengen */
static void
TStr(const char *s)
{
    while (*s && tLen < sizeof(tBuf) - 1) tBuf[tLen++] = *s++;
    tBuf[tLen] = 0;
}

/* Zahl anhaengen */
static void
TNum(word v)
{
    static char d[6];
    word n = 5;

    d[5] = 0;
    do {
        d[--n] = (char) ('0' + v % 10);
        v /= 10;
    } while (v);
    TStr(d + n);
}

/***********************************************************************
 *              Font
 ***********************************************************************
 * ZWECK:       Schrift Berkeley einstellen; sie waechst mit dem Fenster.
 *              PFont ist dasselbe fuer die Tafeln.
 * PARAMETER:   size    Punktgroesse beim Massstab 8
 * HINWEIS:     Berkeley gibt es nur fertig gezeichnet, hoechstens mit 18
 *              Punkt. Genommen wird die groesste, die passt; fontDy rueckt
 *              den Text dann in die Mitte seiner Zeile. Die Breiten der
 *              Zeichen stehen in berkwidth.inc.
 ***********************************************************************/
static const byte *fontW;               /* Breiten der Zeichen ab ' ' */
static word        fontN;               /* Index in points */
static sword       fontDy;

static const byte points[4] = { 10, 12, 14, 18 };

static void
SetFont(word n)
{
    static const byte *const widths[4] = { bw10, bw12, bw14, bw18 };

    fontN = n;
    fontW = widths[n];
    KSetFont(points[n]);
}

static void
FontFor(word want)
{
    word n;

    for (n = 3; n && points[n] > want; n--) ;
    fontDy = ((sword) want - (sword) points[n]) / 2;
    SetFont(n);
}
#define Font(size)  FontFor(Z(size))
#define PFont(size) FontFor(Q(size))

/* Breite von tBuf */
static sword
TWidth(void)
{
    word i, w = 0;
    for (i = 0; i < tLen; i++) w += fontW[(byte) tBuf[i] - ' '];
    return (sword) w;
}

/* tBuf zeichnen: ab x, um x zentriert oder bis x */
#define AT_LEFT     0
#define AT_MID      1
#define AT_RIGHT    2
static void
TDraw(word how, sword x, sword y)
{
    sword w = TWidth();

    if (how == AT_MID) x -= w / 2;
    if (how == AT_RIGHT) x -= w;
    if (tLen) KDrawText(x, y + fontDy, tBuf, tLen);
}

/* tBuf in die Breite einpassen: erst kleiner schreiben, dann kuerzen */
static void
TFit(sword width)
{
    while (fontN && TWidth() > width) {
        fontDy += (points[fontN] - points[fontN - 1]) / 2;
        SetFont(fontN - 1);
    }
    while (tLen > 1 && TWidth() > width) tBuf[--tLen] = 0;
}

/* Einen festen Text zeichnen */
static void
TLine(word how, sword x, sword y, word col, const char *text)
{
    TextColor(col);
    TNew();
    TStr(text);
    TDraw(how, x, y);
}

/***********************************************************************
 *              Leiste oben und Knoepfe
 ***********************************************************************/

/* Kasten mit Kante wie die GEOS-Bedienelemente: raised = erhaben,
 * sonst eingelassen; fill = Farbe innen */
static void
Bevel(sword l, sword t, sword r, sword b, Boolean raised, word fill)
{
    Fill(raised ? CL_WHITE : CL_BARD, l, t, r, b);
    Fill(raised ? CL_BARD : CL_WHITE, l + 1, t + 1, r, b);
    Fill(fill, l + 1, t + 1, r - 1, b - 1);
}

static void
PaintButton(word n)
{
    const Box *b = &solid[n];
    Boolean can = (n == BTN_UNDO) ? CanUndo() : HumanTurn();
    const char *   text = (n == BTN_UNDO) ? StrZurueck : StrTipp;
    sword   x = (b->l + b->r) / 2, y = (b->t + b->b) / 2 - Z(6);
    sword   i = (sBtnDown == n + 1) ? 1 : 0;

    Fill(CL_BLACK, b->l, b->t, b->r, b->b);
    Bevel(b->l + 1, b->t + 1, b->r - 1, b->b - 1, !i, CL_BAR);
    Font(10);
    if (!can) TLine(AT_MID, x + 1, y + 1, CL_WHITE, text);  /* nicht waehlbar */
    TLine(AT_MID, x + i, y + i, can ? CL_BLACK : CL_BARD, text);
}

/* Teile von HUD_... neu zeichnen */
static void
PaintHud(word parts)
{
    sword x = W - Z(8);

    if (parts & HUD_MSG) {
        Fill(CL_BAR, 0, 0, sWinW, hudH - 1);
        Fill(CL_WHITE, 0, 0, sWinW, 1);
        Fill(CL_BLACK, 0, hudH - 1, sWinW, hudH);
        Font(12);
        if (sMode != M_TITLE) {                 /* rechts der wievielte Zug */
            TNew();
            TStr(StrZug);
            TNum(sGame.moves / 2 + 1);
            TextColor(CL_TITLE);
            TDraw(AT_RIGHT, x, Z(3));
            x -= Z(70);
        }
        TNew();
        if (sNoteT) {                           /* kurzer Hinweis */
            TextColor(CL_TITLE);
            TStr(sNote);
        } else {
            if (sMsgSide) TStr(sGame.name[sMsgSide - 1]);
            TStr(sMsg);
            TextColor(sMsgLoud ? CL_ACCENT : CL_BLACK);
        }
        TFit(x - Z(10));
        TDraw(AT_LEFT, Z(8), Z(3));
    }
    if (parts & HUD_BUTTON) {
        PaintButton(BTN_UNDO);
        PaintButton(BTN_TIP);
    }
}

/***********************************************************************
 *              Schilder und Sprechblase beschriften
 ***********************************************************************/

/* where = nur, was dieses Rechteck beruehrt; NULL = alles */
static void
PaintSigns(const Box *where)
{
    word       i;
    const Box *s;

    for (i = 0; i < 2; i++) {
        s = &signs[i];
        if (where && !OVERLAP(where->l, where->t, where->r, where->b,
                              s->l, s->t, s->r, s->b)) continue;
        Font(10);
        TNew();
        TStr(sGame.name[i]);
        TFit(s->r - s->l - Z(6));
        TextColor(CL_BROWN);
        TDraw(AT_MID, (s->l + s->r) / 2, (s->t + s->b) / 2 - Z(6));
    }
    if (!sBubText) return;
    if (where && !OVERLAP(where->l, where->t, where->r, where->b,
                          bubL, bubT, bubR, bubB)) return;
    Font(10);
    TNew();
    TStr(sBubText);
    TFit(bubR - bubL - Z(6));
    TextColor(CL_BLACK);
    TDraw(AT_MID, (bubL + bubR) / 2, (bubT + bubB) / 2 - Z(6));
}

/***********************************************************************
 *              Tafel: Titel und Spielende
 ***********************************************************************/

/* Grundplatte wie ein GEOS-Dialog: erhabene graue Flaeche mit Kopfzeile */
static void
PanelFrame(const char *head)
{
    const Box *p = &solid[SOLID_PANEL];

    Fill(CL_BLACK, p->l, p->t, p->r, p->b);
    Bevel(p->l + 1, p->t + 1, p->r - 1, p->b - 1, TRUE, CL_BAR);
    Bevel(p->l + 5, p->t + 5, p->r - 5, p->b - 5, FALSE, CL_BAR);
    Fill(CL_TITLE, p->l + 6, p->t + 6, p->r - 6, p->t + Q(25));
    PFont(12);
    TLine(AT_MID, (p->l + p->r) / 2, p->t + Q(9), CL_WHITE, head);
}

static void
PaintPanel(void)
{
    const Box *p = &solid[SOLID_PANEL];
    sword mid = (p->l + p->r) / 2, y = p->t + Q(32);

    if (sPanel == PN_SETUP) {
        PaintSetup();
        return;
    }
    if (sPanel == PN_TITLE) {
        PanelFrame(StrWillkommen);
        PFont(18);
        TLine(AT_MID, mid + 1, y + 1, CL_WHITE, StrName);
        TLine(AT_MID, mid, y, CL_TITLE, StrName);
        PFont(10);
        TLine(AT_MID, mid, y + Q(24), CL_BLACK, StrTitel1);
        TLine(AT_MID, mid, y + Q(37), CL_BLACK, StrTitel2);
        PFont(10);
        TLine(AT_MID, mid, y + Q(56), CL_ACCENT, StrTitel3);
        return;
    }
    /* Spielende: wer hat gewonnen, wie steht es insgesamt? */
    PanelFrame(StrEnde);
    PFont(14);
    TNew();
    if (sWinner) {
        TStr(sGame.name[sWinner - 1]);
        TStr(StrGewinnt);
    } else TStr(StrRemis);
    TFit(p->r - p->l - Q(24));
    TextColor(CL_ACCENT);
    TDraw(AT_MID, mid, y);
    PFont(10);
    TNew();
    TStr(sGame.name[0]);
    TStr("  ");
    TNum(sGame.wins[0]);
    TStr(" : ");
    TNum(sGame.wins[1]);
    TStr("  ");
    TStr(sGame.name[1]);
    TFit(p->r - p->l - Q(24));
    TextColor(CL_BLACK);
    TDraw(AT_MID, mid, y + Q(28));
    PFont(10);
    TLine(AT_MID, mid, y + Q(56), CL_ACCENT, StrNochmal);
}
