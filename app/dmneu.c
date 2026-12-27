/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmneu.c  -  die Tafel "Neues Spiel"
 *
 *  Fuenf Zeilen: fuer Weiss und Rot je ein Name zum Eintippen und ein
 *  Knopf, der zwischen Mensch und Computer wechselt, dann Spielstaerke und
 *  Regeln; darunter zwei Knoepfe. Das Programm zeichnet die Tafel selbst
 *  und wertet Klicks und Tasten selbst aus. Geaendert wird sEdit; erst
 *  SetupDone uebernimmt es.
 *
 ***********************************************************************/

static struct {
    char  name[2][NAME_LEN + 1];
    byte  kind[2];                      /* PL_... */
    byte  level;
    byte  rules;                        /* R_... */
} sEdit;
static word    sEditRow;                /* Zeile, fuer die die Tasten gelten */
static Boolean sEditNew;                /* noch nichts getippt: das erste Zeichen
                                         * ersetzt den alten Namen */

/* Zeilen: 0 Weiss, 1 Rot, dann diese */
#define ROW_LEVEL   2
#define ROW_FLY     3
#define ROW_MUST    4
#define NUM_ROWS    5

/* Alles, was sich anklicken laesst. Die ersten fuenf Nummern sind die
 * Beschriftungen der Zeilen und nur zum Zeichnen da. */
#define SU_LABEL    0                   /* + Zeile */
#define SU_NAME     5                   /* + Seite: Name */
#define SU_KIND     7                   /* + Seite: Mensch, Computer */
#define SU_LEVEL    9                   /* + Staerke 0 .. 4 */
#define SU_FLY      14                  /* 14 weit, 15 ein Feld */
#define SU_MUST     16                  /* 16 ja, 17 nein */
#define SU_START    18
#define SU_CANCEL   19
#define NUM_SU      20
#define SU_WORD     20                  /* Wort zur Staerke */
#define ALL_SU      21                  /* so viele Teile hat die Tafel */

/* Lage der Teile auf der Tafel: links, rechts, oben */
static const word suPlace[ALL_SU][3] = {
    { 12, 54, 30 },  { 12, 54, 53 },  { 12, 70, 79 }, { 12, 116, 102 }, { 12, 116, 125 },
    { 56, 176, 30 }, { 56, 176, 53 }, { 184, 276, 30 }, { 184, 276, 53 },
    { 72, 90, 79 },  { 93, 111, 79 }, { 114, 132, 79 }, { 135, 153, 79 }, { 156, 174, 79 },
    { 118, 194, 102 }, { 200, 276, 102 }, { 118, 194, 125 }, { 200, 276, 125 },
    { 12, 141, 154 }, { 147, 276, 154 }, { 184, 276, 79 }
};

/* Rechteck eines Teils */
static void
SetupBox(word n, Box *b)
{
    const Box *p = &solid[SOLID_PANEL];

    b->l = p->l + Q(suPlace[n][0]);
    b->r = p->l + Q(suPlace[n][1]);
    b->t = p->t + Q(suPlace[n][2]);
    b->b = b->t + Q(19);
}

static void
Touch(word n)
{
    sSetupDirty |= 1L << n;
}

/* Ist dieser Knopf der gewaehlte von mehreren? */
static Boolean
Chosen(word n)
{
    switch (n) {
    case SU_FLY:        return (sEdit.rules & R_FLY) != 0;
    case SU_FLY + 1:    return !(sEdit.rules & R_FLY);
    case SU_MUST:       return (sEdit.rules & R_MUST) != 0;
    case SU_MUST + 1:   return !(sEdit.rules & R_MUST);
    }
    return n == SU_LEVEL + sEdit.level;
}

/* Den Teil n der Tafel zeichnen */
static void
PaintSetupPart(word n)
{
    static const char *const label[NUM_ROWS] = {
        StrWeiss, StrRot, StrStaerke, StrDameZieht, StrSchlagzwang
    };
    static const char *const level[NUM_LEVELS] = {
        StrLevel0, StrLevel1, StrLevel2, StrLevel3, StrLevel4
    };
    static const char *const choice[4] = { StrWeit, StrEinFeld, StrJa, StrNein };
    static Box b;
    sword   x, y;
    Boolean on;

    SetupBox(n, &b);
    x = (b.l + b.r) / 2;
    y = (b.t + b.b - Q(15)) / 2;
    PFont(12);
    TNew();
    TextColor(CL_BLACK);
    if (n < SU_NAME) {                          /* rot: hier gelten die Tasten */
        Fill(CL_BAR, b.l, b.t, b.r, b.b);
        TStr(label[n]);
        TFit(b.r - b.l);
        TextColor(n == sEditRow ? CL_ACCENT : CL_BLACK);
        TDraw(AT_LEFT, b.l, y);
    } else if (n < SU_KIND) {                   /* Name, mit Schreibmarke */
        n -= SU_NAME;
        Bevel(b.l, b.t, b.r, b.b, FALSE, n == sEditRow ? CL_HOVER : CL_WHITE);
        TStr(sEdit.name[n]);
        TFit(b.r - b.l - Q(16));
        if (n == sEditRow) TStr("_");
        TDraw(AT_LEFT, b.l + Q(5), y);
    } else if (n < SU_LEVEL) {
        Bevel(b.l, b.t, b.r, b.b, TRUE, CL_BAR);
        TStr(sEdit.kind[n - SU_KIND] == PL_HUMAN ? StrMensch : StrComputer);
        TDraw(AT_MID, x, y);
    } else if (n < SU_START) {                  /* gewaehlt: blau, eingedrueckt */
        on = Chosen(n);
        Bevel(b.l, b.t, b.r, b.b, !on, on ? CL_TITLE : CL_BAR);
        if (n < SU_FLY) TNum(n - SU_LEVEL + 1);
        else TStr(choice[n - SU_FLY]);
        TFit(b.r - b.l - Q(4));
        TextColor(on ? CL_WHITE : CL_BLACK);
        TDraw(AT_MID, x, y);
    } else if (n == SU_WORD) {
        Fill(CL_BAR, b.l, b.t, b.r, b.b);
        TStr(level[sEdit.level]);
        TFit(b.r - b.l);
        TextColor(CL_TITLE);
        TDraw(AT_LEFT, b.l, y);
    } else {
        Bevel(b.l, b.t, b.r, b.b, TRUE, CL_BAR);
        TLine(AT_MID, x, y, n == SU_START ? CL_ACCENT : CL_BLACK,
              n == SU_START ? StrStart : StrAbbruch);
    }
}

/* Die ganze Tafel; ruft PaintPanel auf */
static void
PaintSetup(void)
{
    word n;

    PanelFrame(StrNeu);
    for (n = 0; n < ALL_SU; n++) PaintSetupPart(n);
    sSetupDirty = 0;
}

/* Nur die geaenderten Teile; ruft GamePaint auf */
static void
SetupChanges(void)
{
    word n;

    for (n = 0; n < ALL_SU; n++) if (sSetupDirty & (1L << n)) PaintSetupPart(n);
    sSetupDirty = 0;
}

/***********************************************************************
 *              AskNew
 ***********************************************************************
 * ZWECK:       Tafel mit den letzten Einstellungen zeigen. Das laufende
 *              Spiel wartet so lange.
 ***********************************************************************/
static void
AskNew(void)
{
    if (sPanel == PN_SETUP) return;
    if (sSel && !sStep && sPhase == PH_IDLE) Drop();
    sPress = sDrag = FALSE;
    memcpy(sEdit.name, sGame.name, sizeof(sEdit.name));
    sEdit.kind[0] = sGame.kind[0];
    sEdit.kind[1] = sGame.kind[1];
    sEdit.level = sGame.level;
    sEdit.rules = sGame.rules;
    sEditRow = 0;
    sEditNew = TRUE;
    sPanelOld = sPanel;
    SetPanel(PN_SETUP);
    RefreshMarks();
}

/* Abbrechen: zurueck zu dem, was vorher da war */
static void
SetupCancel(void)
{
    SetPanel(sPanelOld);
    RefreshMarks();
}

/***********************************************************************
 *              SetupDone
 ***********************************************************************
 * ZWECK:       "Los geht's!": Einstellungen uebernehmen und ein neues
 *              Spiel anfangen.
 * HINWEIS:     Ein leerer Name wird durch "Igel" oder "Fuchs" ersetzt.
 *              Spielt jemand anders mit, zaehlen die Siege von vorn.
 ***********************************************************************/
static void
SetupDone(void)
{
    if (!sEdit.name[0][0]) strcpy(sEdit.name[0], StrIgel);
    if (!sEdit.name[1][0]) strcpy(sEdit.name[1], StrFuchs);
    if (!SameText(sEdit.name[0], sGame.name[0]) || !SameText(sEdit.name[1], sGame.name[1])) {
        sGame.wins[0] = sGame.wins[1] = 0;
    }
    memcpy(sGame.name, sEdit.name, sizeof(sEdit.name));
    sGame.kind[0] = sEdit.kind[0];
    sGame.kind[1] = sEdit.kind[1];
    sGame.level = sEdit.level;
    sGame.rules = sEdit.rules;
    NewGame();
}

/***********************************************************************
 *              Aendern
 ***********************************************************************/

static void
SetEditRow(word r)
{
    if (sEditRow < 2) Touch(SU_NAME + sEditRow);
    Touch(SU_LABEL + sEditRow);
    sEditRow = r;
    if (r < 2) Touch(SU_NAME + r);
    Touch(SU_LABEL + r);
    sEditNew = TRUE;
}

static void
SetLevel(word level)
{
    Touch(SU_LEVEL + sEdit.level);
    sEdit.level = (byte) level;
    Touch(SU_LEVEL + level);
    Touch(SU_WORD);
}

/* Regel R_... ein- oder ausschalten */
static void
SetRule(byte bit, Boolean on)
{
    word n = (bit == R_FLY) ? SU_FLY : SU_MUST;

    sEdit.rules &= ~bit;
    if (on) sEdit.rules |= bit;
    Touch(n);
    Touch(n + 1);
}

/* Den Wert der Zeile r weiterschalten, dir = 1 oder -1 */
static void
Change(word r, sword dir)
{
    if (r < 2) {
        sEdit.kind[r] = (sEdit.kind[r] == PL_HUMAN) ? PL_COMP : PL_HUMAN;
        Touch(SU_KIND + r);
    } else if (r == ROW_LEVEL) {
        SetLevel((sEdit.level + NUM_LEVELS + dir) % NUM_LEVELS);
    } else if (r == ROW_FLY) SetRule(R_FLY, !(sEdit.rules & R_FLY));
    else SetRule(R_MUST, !(sEdit.rules & R_MUST));
}

static void
SetupClick(sword x, sword y)
{
    static Box b;
    word n;

    for (n = SU_NAME; n < NUM_SU; n++) {
        SetupBox(n, &b);
        if (x < b.l || x >= b.r || y < b.t || y >= b.b) continue;
        if (n < SU_KIND) SetEditRow(n - SU_NAME);
        else if (n < SU_LEVEL) {
            SetEditRow(n - SU_KIND);
            Change(n - SU_KIND, 1);
        } else if (n < SU_FLY) {
            SetEditRow(ROW_LEVEL);
            SetLevel(n - SU_LEVEL);
        } else if (n < SU_MUST) {
            SetEditRow(ROW_FLY);
            SetRule(R_FLY, n == SU_FLY);
        } else if (n < SU_START) {
            SetEditRow(ROW_MUST);
            SetRule(R_MUST, n == SU_MUST);
        } else if (n == SU_START) SetupDone();
        else SetupCancel();
        return;
    }
}

/* Taste, solange die Tafel steht. RUECKGABE: TRUE = verbraucht */
static Boolean
SetupKey(word key)
{
    char *s;
    word  n;

    switch (key) {
    case KEY_ENTER:     SetupDone(); return TRUE;
    case KEY_ESC:       SetupCancel(); return TRUE;
    case KEY_UP:        SetEditRow((sEditRow + NUM_ROWS - 1) % NUM_ROWS); return TRUE;
    case KEY_TAB:
    case KEY_DOWN:      SetEditRow((sEditRow + 1) % NUM_ROWS); return TRUE;
    case KEY_LEFT:      Change(sEditRow, -1); return TRUE;
    case KEY_RIGHT:     Change(sEditRow, 1); return TRUE;
    }
    if (sEditRow >= 2) {                        /* kein Name: Ziffer, Leertaste */
        if (key == ' ') Change(sEditRow, 1);
        else if (sEditRow == ROW_LEVEL && key >= '1' && key <= '5') SetLevel(key - '1');
        else return FALSE;
        return TRUE;
    }
    s = sEdit.name[sEditRow];
    for (n = 0; s[n]; n++) ;
    if (key == KEY_BACK) {
        if (n) s[n - 1] = 0;
    } else {
        if (key < ' ' || key > 0xff || key == 0x7f) return FALSE;
        if (sEditNew) n = 0;
        if (n < NAME_LEN) {
            s[n] = (char) key;
            s[n + 1] = 0;
        }
    }
    sEditNew = FALSE;
    Touch(SU_NAME + sEditRow);
    return TRUE;
}
