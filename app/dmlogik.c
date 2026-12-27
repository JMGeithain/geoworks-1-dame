/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmlogik.c  -  Spielablauf und Eingaben
 *
 *  Step() rechnet 1/30 Sekunde weiter. Nichts hier zeichnet: Geaenderte
 *  Teile der Leiste bekommen ein Bit in sHudDirty, leuchtende Felder
 *  stehen in sqMark, und was sich bewegt, regelt dmbeweg.c.
 *
 *  Ein Zug laeuft durch diese Abschnitte (sPhase):
 *      PH_SETUP    die Steine fallen auf das Brett
 *      PH_IDLE     der Spieler ist am Zug (oder der Computer ueberlegt)
 *      PH_HOP      ein Stein zieht, bei mehreren Spruengen einer nach dem
 *                  anderen
 *      PH_WAIT     geschlagene Steine und Krone kommen an; dann NextTurn
 *      PH_UNDO     ein Zug wird zurueckgenommen
 *
 ***********************************************************************/

/***********************************************************************
 *              Auskuenfte ueber das Spiel
 ***********************************************************************/

/* Ist ein Mensch am Zug und darf etwas tun? */
static Boolean
HumanTurn(void)
{
    return sMode == M_GAME && sPhase == PH_IDLE && !sPanel &&
           sGame.kind[sGame.turn - 1] == PL_HUMAN;
}

/* Zuruecknehmen geht, wenn schon ein Mensch gezogen hat und gerade nichts
 * mitten in der Bewegung ist */
static Boolean
CanUndo(void)
{
    if (!sHistN || sStep) return FALSE;
    if (sMode == M_OVER) return TRUE;
    if (sMode != M_GAME || sPhase != PH_IDLE) return FALSE;
    return !(sHistN == 1 && sGame.kind[sGame.turn - 1] == PL_HUMAN &&
             sGame.kind[OTHER(sGame.turn) - 1] == PL_COMP);
}

/* Text fuer die Leiste. side = 0: ohne Spielernamen */
static void
SetMsg(byte side, const char *text, Boolean loud)
{
    sMsgSide = side;
    sMsg = text;
    sMsgLoud = loud;
    sHudDirty |= HUD_ALL;
}

/* Die Tafel mitten auf das Brett setzen. Links und rechts durch 8 teilbar:
 * Das Spielfeld wird in ganzen Bytes des Bildschirms gezeichnet. */
static void
PlacePanel(void)
{
    Box  *b = &solid[SOLID_PANEL];
    sword w = Q(sPanel == PN_SETUP ? SETUP_W : PANEL_W);
    sword h = Q(sPanel == PN_SETUP ? SETUP_H : PANEL_H);

    b->l = (brdX + 4 * cellW - w / 2) & ~7;
    if (b->l < 0) b->l = 0;
    b->r = (b->l + w) & ~7;
    b->t = brdY + 4 * cellH - h / 2;
    if (b->t < hudH) b->t = hudH;
    b->b = b->t + h;
}

/* Tafel PN_... zeigen, PN_NONE nimmt sie weg */
static void
SetPanel(byte kind)
{
    /* Eine Tafel anderer Groesse stand da: alles darunter erneuern */
    if (sPanel && kind != sPanel) sFull = TRUE;
    sPanel = kind;
    if (sLaidW) PlacePanel();
    sPanelNew = TRUE;
    sHudDirty |= HUD_ALL;
}

/* Figur auf Feld q, NULL = leer */
static Piece *
PieceAt(byte q)
{
    Piece *p;
    for (p = pieces; p < pieces + NUM_PIECES; p++) if (p->sq == q) return p;
    return NULL;
}

/***********************************************************************
 *              Decorate
 ***********************************************************************
 * ZWECK:       Blumen, Klee und Pilze auf der freien Wiese verteilen:
 *              zufaellige Stellen ausprobieren und die nehmen, die nichts
 *              verdecken. Bei gleicher Fenstergroesse immer gleich.
 ***********************************************************************/
static void
Decorate(void)
{
    static const byte kinds[8] = { 0, 4, 1, 0, 2, 4, 3, 0 };
    dword keep = sSeed;
    word  i, k, tries, n = 0;
    static Box  b, o[7];            /* o: hier nicht */
    static Deco d;

    sSeed = 4711;
    o[0].l = brdX - Z(FRAME) - Z(2);            /* das Brett */
    o[0].t = brdY - Z(FRAME) - Z(2);
    o[0].r = brdX + 8 * cellW + Z(FRAME + 8);
    o[0].b = brdY + 8 * cellH + Z(FRAME + FRONT + 6);
    for (i = 0; i < 2; i++) {
        AnimalBox(&animals[i], &o[1 + i]);
        o[3 + i] = signs[i];
        o[5 + i] = solid[i];
    }
    for (tries = 0; tries < 160 && n < NUM_DECO; tries++) {
        d.kind = kinds[Rnd(8)];
        d.x = Rnd(W);
        d.y = hudH + Z(24) + (sword) Rnd(H - hudH - Z(26));
        SpriteBox(SP_DECO0 + d.kind, d.x, d.y, &b);
        if (b.l < 0 || b.r > W) continue;
        for (i = 0; i < 7; i++) {
            if (OVERLAP(b.l, b.t, b.r, b.b, o[i].l, o[i].t, o[i].r, o[i].b)) break;
        }
        if (i < 7) continue;
        for (i = 0; i < n; i++) {               /* nicht dicht an dicht */
            if (OVERLAP(b.l - Z(8), b.t - Z(4), b.r + Z(8), b.b + Z(4), deco[i].x - Z(8),
                        deco[i].y - Z(16), deco[i].x + Z(8), deco[i].y)) break;
        }
        if (i < n) continue;
        for (k = n++; k && deco[k - 1].y > d.y; k--) deco[k] = deco[k - 1];
        deco[k] = d;                            /* hintere zuerst */
    }
    sDecoN = n;
    sSeed = keep;
}

/***********************************************************************
 *              Layout
 ***********************************************************************
 * ZWECK:       Alles nach der Fenstergroesse W x H einteilen: Massstab,
 *              Brett links, Tiere und Stapel rechts. Laufende Bewegungen
 *              springen dabei an ihr Ziel.
 * AUFGERUFEN:  TakeSize, NewGame, wenn sich Groesse oder Blickrichtung
 *              aendern
 ***********************************************************************/
static void
Layout(void)
{
    static const byte scales[NUM_SCALES] = { 6, 8, 11, 14, 18 };
    word  i;
    sword bw, bh, side, l, r, y;
    Box  *b;

    sLaidW = W;
    sLaidH = H;
    /* der groesste Massstab, der passt */
    for (szi = NUM_SCALES - 1; ; szi--) {
        sz = scales[szi];
        hudH = Z(20);
        cellW = Z(46);
        cellH = Z(40);
        bw = 8 * cellW + 2 * Z(FRAME);
        bh = 8 * cellH + 2 * Z(FRAME) + Z(FRONT);
        if (!szi || (bw + Z(SIDE_W + 8) <= W && bh + hudH + Z(6) <= H)) break;
    }
    pz = (sz < 8) ? 8 : sz;             /* Tafeln: kleiner ist nicht lesbar */
    side = W - bw - Z(8);
    i = Q(230);
    if (side > (sword) i) side = i;
    l = (W - bw - side - Z(8)) / 2;
    brdX = l + Z(2) + Z(FRAME);
    brdY = hudH + (H - hudH - bh) / 2 + Z(FRAME);

    /* rechts daneben: oben das eine Tier, unten das andere */
    l = brdX + 8 * cellW + Z(FRAME + 6);
    r = l + side;
    farSide = sFlip ? 0 : 1;
    for (i = 0; i < 2; i++) {
        animals[i].who = (byte) i;
        animals[i].x = r - Z(54);
        animals[i].y = (i == farSide) ? hudH + Z(106) : H - Z(5);
        animals[i].hop = 0;
        animals[i].shown.on = FALSE;
        animals[i].moved = TRUE;
    }
    trayX = l + (side - 4 * Z(39)) / 2;
    trayY[farSide] = animals[farSide].y + Z(34);
    trayY[farSide ^ 1] = animals[farSide ^ 1].y - Z(126);

    /* zwischen den Stapeln die beiden Knoepfe. Links und rechts durch 8
     * teilbar: es wird in ganzen Bytes kopiert. */
    y = (trayY[farSide] + Z(18) + trayY[farSide ^ 1] - Z(30)) / 2;
    for (i = 0; i < 2; i++) {
        b = &solid[i];
        b->l = (l + (sword) i * (side / 2) + Z(3) + 7) & ~7;
        b->r = (l + (sword) (i + 1) * (side / 2) - Z(3)) & ~7;
        b->t = y - Z(10);
        b->b = y + Z(10);
    }

    /* Schilder und Sprechblase links von den Tieren */
    bubL = l + Z(2);
    bubR = r - Z(54 + 52 + 14);
    for (i = 0; i < 2; i++) {
        signs[i].l = bubL;
        signs[i].r = r - Z(54 + 46);
        signs[i].t = animals[i].y - Z(26);
        signs[i].b = signs[i].t + Z(20);
    }

    PlacePanel();

    for (i = 0; i < NUM_BITS; i++) bits[i].on = bits[i].shown.on = FALSE;
    for (i = 0; i < NUM_STARS; i++) stars[i].on = stars[i].shown.on = FALSE;
    bug.on = bug.shown.on = fly.on = fly.shown.on = FALSE;
    crown.on = crown.shown.on = FALSE;
    sBubText = NULL;
    sBubShown.on = FALSE;
    for (i = 0; i < NUM_PIECES; i++) {
        PlacePiece(&pieces[i]);
        pieces[i].shown.on = FALSE;
        pieces[i].crown = (pieces[i].king && pieces[i].sq != NO_SQ);
    }
    if (sStep) {                        /* mitten in einer Schlagfolge */
        Piece *p = &pieces[sSel - 1];
        byte   from = p->sq;

        p->sq = sPath[sStep - 1];
        PlacePiece(p);
        p->sq = from;
    } else if (sSel) Lift(sSel);
    Decorate();
    sFull = TRUE;
}

/***********************************************************************
 *              Spielstand in DAME.SAV
 ***********************************************************************/

/* Stellung merken, so wie sie zwischen zwei Zuegen ist */
static void
Snapshot(void)
{
    word i;

    for (i = 0; i < NUM_PIECES; i++) {
        sGame.pc[i].sq = pieces[i].sq;
        sGame.pc[i].king = pieces[i].king;
        sGame.pc[i].tray = pieces[i].tray;
    }
    sGame.flip = sFlip;
    sSave = sGame;
}

/* Das Brett fuer die Regeln aus den Figuren bilden */
static void
BuildBoard(void)
{
    const Piece *p;

    memset(sBoard, EMPTY, sizeof(sBoard));
    for (p = pieces; p < pieces + NUM_PIECES; p++) {
        if (p->sq != NO_SQ) sBoard[p->sq] = p->king ? (p->side | KING) : p->side;
    }
}

/***********************************************************************
 *              Leuchtende Felder
 ***********************************************************************/

/* Passt der erlaubte Zug i zum aufgenommenen Stein und zu dem, was er
 * schon gesprungen ist? */
static Boolean
Candidate(word i)
{
    const Move *m = &legal[i];
    word k;

    if (!sSel || m->from != pieces[sSel - 1].sq) return FALSE;
    for (k = 0; k < sStep; k++) if (m->path[k] != sPath[k]) return FALSE;
    return TRUE;
}

static void
RefreshMarks(void)
{
    word i;

    memset(sqMark, 0, sizeof(sqMark));
    if (sLast[0] != NO_SQ) {
        sqMark[sLast[0]] |= MK_LAST;
        sqMark[sLast[1]] |= MK_LAST;
    }
    if (!HumanTurn()) return;
    if (sTip[0] != NO_SQ) {
        sqMark[sTip[0]] |= MK_CAN;
        sqMark[sTip[1]] |= MK_TIP;
    }
    if (sCursor != NO_SQ) sqMark[sCursor] |= MK_CURSOR;
    if (!(sOpts & OPT_HINTS)) return;
    for (i = 0; i < sLegalN; i++) {
        if (!sSel) sqMark[legal[i].from] |= MK_CAN;
        else if (Candidate(i)) sqMark[legal[i].path[sStep]] |= MK_TARGET;
    }
}

/***********************************************************************
 *              Der Computer
 ***********************************************************************/

/* Mit dem Nachdenken anfangen; GameStep macht damit weiter und setzt am
 * Ende sHave und sAnswer. */
static void
AskComputer(word level)
{
    sHave = FALSE;
    ThinkBegin(sBoard, sGame.turn, sGame.rules, level);
}

/* Was gerade ueberlegt wird, hat sich erledigt */
static void
Forget(void)
{
    aiOn = FALSE;
    sHave = FALSE;
    sAsked = FALSE;
    sTipWait = FALSE;
    sTip[0] = NO_SQ;
}

/***********************************************************************
 *              Ein Zug
 ***********************************************************************/

/* Aufgenommenen Stein wieder absetzen */
static void
Drop(void)
{
    if (!sSel) return;
    StartAnim(&pieces[sSel - 1], AN_SLIDE, 5, 0);
    sSel = 0;
    sDrag = FALSE;
    RefreshMarks();
}

/* Naechsten Sprung von sMove beginnen: von da, wo der Stein gerade ist */
static void
StartHop(void)
{
    Piece *p = &pieces[sMover - 1];
    byte   sq = p->sq;
    sword  d;
    word   steps;

    sHitDone = FALSE;
    p->sq = sMove.path[sHopI];          /* nur fuer HomePos */
    StartAnim(p, sMove.n ? AN_JUMP : AN_SLIDE, 12, 0);
    p->sq = sq;
    d = (p->ex > p->sx) ? p->ex - p->sx : p->sx - p->ex;
    steps = 8 + d / (word) FIX(Z(14));  /* weite Wege dauern laenger */
    if (sDropped) {                     /* mit der Maus hingezogen */
        steps = 6;
        if (d < FIX(cellW)) p->anim = AN_SLIDE;
    }
    if (sOpts & OPT_QUICK) steps = steps / 2 + 2;
    p->dur = steps;
    sDropped = FALSE;
    if (sMove.n) SndSoft(SND_PICK);
}

/* sMove ausfuehren, ab Sprung sHopI bis vor sHopEnd */
static void
StartMove(word end)
{
    Piece *p = PieceAt(sMove.from);

    Forget();
    sMover = (word) (p - pieces) + 1;
    if (p->anim != AN_DRAG && p->anim != AN_HOLD && !sStep) PlacePiece(p);
    sHopI = sStep;
    sHopEnd = end;
    sPhase = PH_HOP;
    sHudDirty |= HUD_BUTTON;
    RefreshMarks();
    StartHop();
}

/* Den uebersprungenen Stein auf den Stapel fliegen lassen */
static void
Capture(byte q)
{
    Piece *p = PieceAt(q), *o;
    byte   n = 0, winner;

    sHitDone = TRUE;
    if (!p) return;
    winner = OTHER(p->side);
    for (o = pieces; o < pieces + NUM_PIECES; o++) {
        if (o->side == p->side && o->sq == NO_SQ) n++;
    }
    p->sq = NO_SQ;
    p->tray = n;
    Sparkle(p->x, p->y - FIX(Z(4)), 5);
    if (p->crown) {                     /* die Krone kullert davon */
        p->crown = FALSE;
        crown.on = TRUE;
        crown.piece = 0;
        crown.t = 0;
        crown.x = p->x;
        crown.y = p->y;
        crown.z = p->z + FIX(Z(4));
    }
    StartAnim(p, AN_FLY, 26, 0);
    Snd(SND_HIT);
    SetMood(winner, sHopI ? MD_CHEER : MD_HAPPY, 45);
    SetMood(p->side, MD_SAD, 60);
    if (sHopI) Say(winner, StrJuhu, 45);
    else if (Rnd(2)) SayOne(winner, sayHit, 40);
    else SayOne(p->side, sayOuch, 40);
}

/***********************************************************************
 *              FinishMove
 ***********************************************************************
 * ZWECK:       Der Stein ist am Ziel: Brett, Verlauf und Krone nachfuehren
 *              und weitergeben.
 ***********************************************************************/
static void
FinishMove(void)
{
    Piece *p = &pieces[sMover - 1];
    Hist  *h;

    if (sHistN == NUM_HIST) {           /* voll: den aeltesten vergessen */
        memcpy(hist, hist + 1, (NUM_HIST - 1) * sizeof(Hist));
        sHistN--;
    }
    h = &hist[sHistN++];
    h->m = sMove;
    h->quiet = sGame.quiet;
    h->last[0] = sLast[0];
    h->last[1] = sLast[1];

    sGame.quiet = (sMove.n || !p->king) ? 0 : sGame.quiet + 1;
    DoMove(sBoard, &sMove);
    p->sq = sMove.to;
    PlacePiece(p);
    if (sMove.crown) {
        p->king = TRUE;
        crown.on = TRUE;
        crown.piece = (byte) sMover;
        crown.t = 0;
        crown.x = p->x;
        crown.y = p->y;
        crown.z = FIX(Z(150));
        SetMood(p->side, MD_CHEER, 70);
        Say(p->side, StrEineDame, 60);
    }
    sLast[0] = sMove.from;
    sLast[1] = sMove.to;
    sGame.turn = OTHER(sGame.turn);
    sGame.moves++;
    sHudDirty |= HUD_ALL;
    sSel = 0;
    sStep = 0;
    sPhase = PH_WAIT;
}

/***********************************************************************
 *              Undo
 ***********************************************************************
 * ZWECK:       Den letzten Zug rueckwaerts laufen lassen. Gegen den
 *              Computer geht es weiter, bis wieder ein Mensch dran ist
 *              (siehe PH_UNDO in Step).
 ***********************************************************************/
static void
Undo(void)
{
    const Hist *h = &hist[--sHistN];
    Piece *p = PieceAt(h->m.to), *o, *best;
    word   i;

    p->sq = h->m.from;
    if (h->m.crown) {
        p->king = p->crown = FALSE;
        Sparkle(p->x, p->y - FIX(Z(10)), 6);
    }
    StartAnim(p, h->m.n ? AN_JUMP : AN_SLIDE, 14, 0);
    for (i = h->m.n; i; i--) {          /* den obersten vom Stapel zuerst */
        best = NULL;
        for (o = pieces; o < pieces + NUM_PIECES; o++) {
            if (o->side != p->side && o->sq == NO_SQ &&
                (!best || o->tray > best->tray)) best = o;
        }
        if (!best) break;
        best->sq = h->m.cap[i - 1];
        best->crown = best->king;
        StartAnim(best, AN_FLY, 22, 0);
    }
    sGame.turn = p->side;
    sGame.quiet = h->quiet;
    sGame.moves--;
    sHudDirty |= HUD_ALL;
    sLast[0] = h->last[0];
    sLast[1] = h->last[1];
    BuildBoard();
    sPhase = PH_UNDO;
}

static void
TryUndo(void)
{
    if (!CanUndo()) return;
    if (sMode == M_OVER) {              /* das Ende zaehlt dann nicht */
        if (sWinner && sGame.wins[sWinner - 1]) sGame.wins[sWinner - 1]--;
        sGame.running = TRUE;
        sMode = M_GAME;
        SetPanel(PN_NONE);
        SetMood(WHITE, MD_NONE, 0);
        SetMood(RED, MD_NONE, 0);
    }
    if (sSel) PlacePiece(&pieces[sSel - 1]);
    sSel = 0;
    Forget();
    Hush();
    Undo();
    SetMsg(0, StrZurueckMsg, FALSE);
    RefreshMarks();
}

/***********************************************************************
 *              GameOver
 ***********************************************************************
 * PARAMETER:   winner  WHITE, RED oder 0 = unentschieden
 ***********************************************************************/
static void
GameOver(byte winner)
{
    byte loser = OTHER(winner);

    sMode = M_OVER;
    sWinner = winner;
    sEndT = 0;
    sGame.running = FALSE;
    sStep = 0;
    RefreshMarks();
    if (!winner) {
        SetMsg(0, StrRemis, TRUE);
        SetMood(WHITE, MD_HAPPY, 150);
        SetMood(RED, MD_HAPPY, 150);
        Say(WHITE, StrRemis2, 120);
        Snd(SND_TIP);
        return;
    }
    sGame.wins[winner - 1]++;
    SetMsg(winner, StrGewinnt, TRUE);
    SetMood(winner, MD_CHEER, 600);
    SetMood(loser, MD_SAD, 110);
    Say(winner, StrHurra, 80);
    Confetti(NUM_BITS);
    HopAll(winner);
    Snd(sGame.kind[winner - 1] == PL_COMP && sGame.kind[loser - 1] == PL_HUMAN
        ? SND_LOSE : SND_WIN);
}

/***********************************************************************
 *              NextTurn
 ***********************************************************************
 * ZWECK:       Der naechste ist dran: erlaubte Zuege suchen, Spielende
 *              erkennen, Leiste und leuchtende Felder setzen.
 ***********************************************************************/
static void
NextTurn(void)
{
    byte side = sGame.turn;
    static Gen g;

    sPhase = PH_IDLE;
    sPhaseT = 0;
    sSel = 0;
    sStep = 0;
    Forget();
    Snapshot();

    memcpy(g.bd, sBoard, sizeof(sBoard));
    g.rules = sGame.rules;
    g.list = legal;
    g.max = MAX_LEGAL;
    sHits = GenMoves(&g, side);
    sLegalN = g.num;
    if (!sLegalN) {
        GameOver(OTHER(side));
        return;
    }
    if (sGame.quiet >= MAX_QUIET) {
        GameOver(0);
        return;
    }
    if (sGame.kind[side - 1] == PL_COMP) SetMsg(side, StrDenkt, FALSE);
    else if (sHits && (sGame.rules & R_MUST)) SetMsg(side, StrMuss, TRUE);
    else SetMsg(side, StrDran, FALSE);
    RefreshMarks();
}

/***********************************************************************
 *              Spielbeginn
 ***********************************************************************/

/* Alle Steine auf ihre Anfangsfelder, noch ohne Bewegung */
static void
SetPieces(void)
{
    word   i;
    Piece *p;

    for (i = 0, p = pieces; i < NUM_PIECES; i++, p++) {
        p->side = (i < 12) ? RED : WHITE;
        p->sq = (byte) ((i < 12) ? i : i + 8);
        p->king = p->crown = FALSE;
        p->tray = 0;
    }
}

/* Neues Spiel mit den Einstellungen, die in sGame stehen */
static void
NewGame(void)
{
    word i;

    sMode = M_GAME;
    sPhase = PH_SETUP;
    sPhaseT = 0;
    sGame.version = GAME_VERSION;
    sGame.running = TRUE;
    sGame.turn = WHITE;
    sGame.quiet = 0;
    sGame.moves = 0;
    sHistN = 0;
    sSel = 0;
    sStep = 0;
    sLast[0] = NO_SQ;
    Forget();
    /* Der Mensch sitzt unten; spielen zwei oder keiner, sitzt dort Weiss */
    sFlip = (sGame.kind[0] == PL_COMP && sGame.kind[1] == PL_HUMAN);
    SetPieces();
    BuildBoard();
    if (sLaidW) Layout();
    for (i = 0; i < NUM_PIECES; i++) {          /* einer nach dem anderen */
        StartAnim(&pieces[i], AN_DROP, 22, 6 + ((i < 12) ? i : 23 - i + 12) * 2);
        pieces[i].vis = FALSE;
    }
    SetPanel(PN_NONE);
    sFull = TRUE;
    SetMood(WHITE, MD_HAPPY, 60);
    SetMood(RED, MD_HAPPY, 60);
    SetMsg(0, StrLos, FALSE);
    RefreshMarks();
}

/* Gesichertes Spiel fortsetzen. RUECKGABE: FALSE = keins da oder kaputt */
static Boolean
ResumeGame(void)
{
    word   i;
    Piece *p;

    if (!sGame.running || (sGame.turn != WHITE && sGame.turn != RED)) return FALSE;
    SetPieces();
    for (i = 0, p = pieces; i < NUM_PIECES; i++, p++) {
        if (sGame.pc[i].sq != NO_SQ && sGame.pc[i].sq > 31) return FALSE;
        p->sq = sGame.pc[i].sq;
        p->king = (sGame.pc[i].king != 0);
        p->tray = sGame.pc[i].tray % 12;
        p->crown = (p->king && p->sq != NO_SQ);
    }
    sFlip = (sGame.flip != 0);
    BuildBoard();
    sLast[0] = NO_SQ;
    sMode = M_GAME;
    sPanel = PN_NONE;
    NextTurn();
    return TRUE;
}

/***********************************************************************
 *              Step
 ***********************************************************************
 * ZWECK:       Alles 1/30 Sekunde weiter bewegen und den Spielablauf
 *              vorantreiben.
 ***********************************************************************/
static void
Step(void)
{
    word    i;
    Piece  *p;
    byte    side = sGame.turn;
    Boolean moving;

    if (sQuiet) sQuiet--;
    if (sNoteT && !--sNoteT) sHudDirty |= HUD_MSG;
    sClock++;
    sPulse = (byte) ((sClock >> 3) & 3);
    if (sPulse == 3) sPulse = 1;                /* 0 1 2 1 0 1 ... */
    for (i = 0; i < NUM_PIECES; i++) StepPiece(&pieces[i]);
    StepCrown();
    StepBits();
    if (sOpts & OPT_GUESTS) {
        StepBug();
        StepFly();
    }
    if (sBubText && !--sBubT) Hush();

    /* Die Tiere schauen dem Stein nach, der sich bewegt */
    if (sPhase == PH_HOP) {
        sFocusX = PIX(pieces[sMover - 1].x);
        sFocusY = PIX(pieces[sMover - 1].y);
    }
    StepAnimal(&animals[0]);
    StepAnimal(&animals[1]);

    if (sMode == M_OVER) {
        sEndT++;
        if (sWinner && sEndT < 400 && sEndT % 70 == 0) HopAll(sWinner);
        if (sEndT == 85 && sWinner) Say(OTHER(sWinner), StrGutGespielt, 90);
        if (sEndT == 110) {
            if (sPanel == PN_SETUP) sPanelOld = PN_OVER;
            else SetPanel(PN_OVER);
        }
        return;
    }
    if (sMode != M_GAME) return;

    moving = PiecesMoving();
    if (sPhaseT < 60000U) sPhaseT++;
    switch (sPhase) {
    case PH_SETUP:
        if (moving) break;
        NextTurn();
        Say((byte) (animals[farSide].who + 1), StrVielGlueck, 60);
        break;

    case PH_IDLE:
        if (sPanel) break;
        if (sGame.kind[side - 1] == PL_COMP) {
            if (sPhaseT == 6 && !sAsked) {
                sAsked = TRUE;
                AskComputer(sGame.level);
            }
            if (sPhaseT == 26) SetMood(side, MD_THINK, 60000U);
            if (sPhaseT == 40) Say(side, StrHmm, 60);
            if (sHave && sPhaseT >= ((sOpts & OPT_QUICK) ? 8 : 24)) {
                if (animals[side - 1].mood == MD_THINK) SetMood(side, MD_NONE, 0);
                if (sBubText == StrHmm) Hush();
                sMove = sAnswer;
                StartMove(sMove.n ? sMove.n : 1);
            }
        } else {
            if (sTipWait && sHave) {            /* der Tipp ist fertig */
                sTipWait = FALSE;
                sHave = FALSE;
                sTip[0] = sAnswer.from;
                sTip[1] = sAnswer.path[0];
                p = PieceAt(sTip[0]);
                if (p && !p->anim) StartAnim(p, AN_HOP, 16, 0);
                Say(side, StrVielleicht, 60);
                Snd(SND_TIP);
                RefreshMarks();
            }
            if (sPhaseT == SLEEP_AFTER && sGame.kind[OTHER(side) - 1] == PL_COMP) {
                SetMood(OTHER(side), MD_SLEEP, 0);
                Say(OTHER(side), StrZzz, 120);
            }
        }
        break;

    case PH_HOP:
        p = &pieces[sMover - 1];
        if (sMove.n && !sHitDone && (!p->anim || (p->t > 0 && (word) p->t * 3 > p->dur * 2))) {
            Capture(sMove.cap[sHopI]);
        }
        if (p->anim) break;
        /* angekommen: PlacePiece hat ihn an seinen alten Platz gestellt */
        p->sq = sMove.path[sHopI];
        PlacePiece(p);
        p->sq = sMove.from;
        sPath[sHopI] = sMove.path[sHopI];
        sHopI++;
        if (sHopI < sHopEnd) {
            StartHop();
        } else if (sHopEnd < sMove.n) {         /* der Mensch waehlt weiter */
            sStep = sHopEnd;
            sPhase = PH_IDLE;
            sSel = sMover;
            SetMsg(side, StrWeiter, TRUE);
            RefreshMarks();
        } else FinishMove();
        break;

    case PH_WAIT:
        if (!moving && !crown.on) NextTurn();
        break;

    case PH_UNDO:
        if (moving) break;
        if (sGame.kind[side - 1] == PL_COMP && sGame.kind[OTHER(side) - 1] == PL_HUMAN &&
            sHistN) Undo();
        else NextTurn();
        break;
    }
}

/***********************************************************************
 *              Eingaben, von Maus und Tastatur
 ***********************************************************************/

/* Dunkles Feld unter dem Punkt x, y */
static byte
SquareAt(sword x, sword y)
{
    word r, c;

    if (x < brdX || y < brdY) return NO_SQ;
    c = (x - brdX) / cellW;
    r = (y - brdY) / cellH;
    if (r > 7 || c > 7 || !((r + c) & 1)) return NO_SQ;
    if (sFlip) {
        r = 7 - r;
        c = 7 - c;
    }
    return (byte) (r * 4 + c / 2);
}

/***********************************************************************
 *              TryTarget
 ***********************************************************************
 * ZWECK:       Mit dem aufgenommenen Stein nach q ziehen. q darf auch erst
 *              das zweite oder dritte Feld einer Schlagfolge sein.
 * RUECKGABE:   FALSE = dorthin geht es nicht
 ***********************************************************************/
static Boolean
TryTarget(byte q)
{
    word i, j, len, n = 0, hit = 0;

    for (j = sStep; j < MAX_JUMPS && !n; j++) {
        for (i = 0; i < sLegalN; i++) {
            len = legal[i].n ? legal[i].n : 1;
            if (j >= len || legal[i].path[j] != q || !Candidate(i)) continue;
            if (!n++) {
                sMove = legal[i];
                hit = j;
            }
        }
    }
    if (!n) return FALSE;
    len = sMove.n ? sMove.n : 1;
    /* Danach nur noch eine Moeglichkeit? Dann gleich bis zum Ende. */
    sSel = (word) (PieceAt(sMove.from) - pieces) + 1;
    StartMove(n == 1 ? len : hit + 1);
    return TRUE;
}

/***********************************************************************
 *              PressSquare
 ***********************************************************************
 * ZWECK:       Feld q wurde angeklickt oder mit der Tastatur gewaehlt:
 *              ziehen, Stein aufnehmen oder erklaeren, warum es nicht geht.
 ***********************************************************************/
static void
PressSquare(byte q)
{
    Piece *p;
    word   i;
    byte   side = sGame.turn;

    if (!HumanTurn()) return;
    if (animals[OTHER(side) - 1].mood == MD_SLEEP) {    /* aufwachen! */
        SetMood(OTHER(side), MD_NONE, 0);
        Hush();
    }
    sPhaseT = 1;
    if (q != NO_SQ && sSel && TryTarget(q)) return;
    if (sStep) {                        /* erst zu Ende schlagen */
        Say(side, StrWeiterSag, 45);
        Snd(SND_NO);
        return;
    }
    p = (q == NO_SQ) ? NULL : PieceAt(q);
    if (!p || p->side != side) {
        Drop();
        return;
    }
    for (i = 0; i < sLegalN && legal[i].from != q; i++) ;
    if (i == sLegalN) {                 /* dieser Stein kann nicht ziehen */
        Drop();
        if (!p->anim) StartAnim(p, AN_HOP, 8, 0);
        Say(side, sHits && (sGame.rules & R_MUST) ? StrZwang : StrGehtNicht, 50);
        Snd(SND_NO);
        return;
    }
    i = (word) (p - pieces) + 1;
    if (sSel == i) return;
    Drop();
    sTip[0] = NO_SQ;
    sSel = i;
    Lift(i);
    Snd(SND_PICK);
    RefreshMarks();
}

static void
TryTip(void)
{
    if (!HumanTurn() || sStep || sTipWait) return;
    Drop();
    sTip[0] = NO_SQ;
    sTipWait = TRUE;
    SetMood(sGame.turn, MD_THINK, 60);
    AskComputer(TIP_LEVEL);
    RefreshMarks();
}

/* Auswahl mit den Pfeiltasten verschieben: um d Felder, 4 = eine Zeile */
static void
MoveCursor(sword d)
{
    if (!HumanTurn()) return;
    if (sFlip) d = -d;
    if (sCursor == NO_SQ) sCursor = sFlip ? 9 : 22;
    else sCursor = (byte) ((sCursor + d) & 31);
    RefreshMarks();
}

/* Die Tafel wegnehmen: weiter zum naechsten Spiel */
static void
ClosePanel(void)
{
    NewGame();
}

static void
TurnBoard(void)
{
    if (sPhase == PH_HOP || sPhase == PH_SETUP || sPhase == PH_UNDO) return;
    sFlip = !sFlip;
    Layout();
}

/* Maustaste gedrueckt */
static void
ClickAt(sword x, sword y)
{
    word i, was = sSel;
    const Box *b;

    if (sPanel == PN_SETUP) {
        SetupClick(x, y);
        return;
    }
    sCursor = NO_SQ;
    for (i = BTN_UNDO; i <= BTN_TIP; i++) {
        b = &solid[i];
        if (x < b->l || x >= b->r || y < b->t || y >= b->b) continue;
        if ((i == BTN_UNDO) ? CanUndo() : HumanTurn()) {
            sBtnDown = i + 1;
            sHudDirty |= HUD_BUTTON;
        }
        if (sBtnDown || !sPanel) return;
    }
    if (sPanel) {
        ClosePanel();
        return;
    }
    for (i = 0; i < 2; i++) {           /* ein Tier streicheln */
        if (x > animals[i].x - Z(40) && x < animals[i].x + Z(40) &&
            y > animals[i].y - Z(90) && y < animals[i].y) {
            SetMood((byte) (i + 1), MD_CHEER, 32);
            if (!sBubText) Say((byte) (i + 1), i ? StrKicher : StrHihi, 35);
            return;
        }
    }
    PressSquare(SquareAt(x, y));
    if (sSel && sPhase == PH_IDLE && !sStep && pieces[sSel - 1].sq == SquareAt(x, y)) {
        sPress = TRUE;                  /* vielleicht wird er gezogen */
        sAgain = (was == sSel);
        sPressX = x;
        sPressY = y;
    }
}

/* Zeiger bewegt */
static void
PointAt(sword x, sword y)
{
    Piece *p;

    if (sPhase != PH_HOP) {
        sFocusX = x;
        sFocusY = y;
    }
    if (!sPress || !sSel || sPhase != PH_IDLE) return;
    if (!sDrag && x - sPressX < Z(5) && sPressX - x < Z(5) &&
        y - sPressY < Z(5) && sPressY - y < Z(5)) return;
    sDrag = TRUE;
    p = &pieces[sSel - 1];
    p->anim = AN_DRAG;
    if (x < 0) x = 0;
    if (x > W) x = W;
    if (y < hudH) y = hudH;
    if (y > H) y = H;
    p->z = FIX(Z(8));
    p->x = FIX(x);
    p->y = FIX(y + Z(8));
    p->moved = TRUE;
}

/* ... und losgelassen */
static void
ReleaseAt(sword x, sword y)
{
    const Box *b;
    word  n = sBtnDown;

    if (sBtnDown) {                     /* Knopf: wirkt erst jetzt */
        b = &solid[n - 1];
        sBtnDown = 0;
        sHudDirty |= HUD_BUTTON;
        if (x >= b->l && x < b->r && y >= b->t && y < b->b) {
            if (n == BTN_UNDO + 1) TryUndo();
            else TryTip();
        }
    }
    if (sPress && sSel && sPhase == PH_IDLE) {
        if (sDrag) {
            sDropped = TRUE;
            if (!TryTarget(SquareAt(x, y))) {
                sDropped = FALSE;
                Drop();
            }
        } else if (sAgain) Drop();      /* zweiter Klick setzt ihn ab */
    }
    sPress = sDrag = FALSE;
}
