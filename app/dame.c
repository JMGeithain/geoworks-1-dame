/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dame.c  -  Hauptdatei: Zustand, Eingaben, Spielstand
 *
 *  Das Brettspiel Dame auf einer Waldwiese. Igel (weiss) und Fuchs (rot)
 *  sitzen am Brett und fiebern mit; jeden von beiden spielt ein Mensch
 *  oder der Computer.
 *
 *  SPDX-License-Identifier: Apache-2.0
 *  2026 (c) Johannes Moeller, Syhra
 *
 ***********************************************************************/

/* So liest sich das Programm:
 *   dame.c        diese Datei: Konstanten, Texte, globaler Zustand, ganz
 *                 unten alles, was geruest.nasm aufruft (Game...)
 *   dmlogik.c     der Spielablauf: ziehen, schlagen, kroenen, zuruecknehmen
 *   dmbeweg.c     alles, was sich bewegt: Steine, Tiere, Krone, Konfetti
 *   dmregel.c     die Spielregeln und der Computergegner
 *   dmbild.c      Wiese, Brett, Steine, Tiere und was sich geaendert hat
 *   dmtafel.c     Leiste, Knoepfe, Schilder und Tafel
 *   dmneu.c       die Tafel "Neues Spiel"
 *   dmmal.c       Bilder im Speicher zusammensetzen
 *   dmton.c       die Klaenge
 *   geruest.nasm  die Verbindung zu GEOS: Nachrichten, Kernelaufrufe,
 *                 Info-Dialog; dazu geos.h
 *   bilder.bin    alle Bilder, bilder.h ihr Verzeichnis (erzeugt)
 *
 * Ablauf: geruest.nasm schickt sich selbst immer wieder MSG_TICK. Dort
 * rechnet GameStep() weiter (Step in dmlogik.c, 30-mal je Sekunde), danach
 * zeichnet GamePaint() nur die Stellen neu, an denen sich etwas geaendert
 * hat; meistens sind das bloss ein paar Augen. Maus, Tasten und Menues
 * aendern nur den Zustand.
 *
 * Nachdenken: Ist der Computer am Zug, sucht GameStep() zwischendurch immer
 * ein Stueck weiter (ThinkSome in dmregel.c). Wie gross das Stueck ist,
 * richtet sich nach dem Rechner, damit alles fluessig bleibt.
 *
 * Speicher: Code und Daten liegen zusammen in einem Segment (hoechstens
 * 64 KB), der Stapel in einem anderen. Ein Zeiger auf eine lokale Variable
 * wuerde also ins falsche Segment zeigen. Darum ist hier alles "static",
 * wovon eine Adresse gebraucht wird, auch jedes Feld.
 *
 * Groesse: Das Spielfeld W x H ist so gross wie das Fenster. Aendert es
 * sich, teilt Layout() alles neu ein. Bilder, Schrift und Abstaende gibt
 * es in fuenf Groessen; Z(v) rechnet um.
 */

#include "geos.h"
#include "bilder.h"

/***********************************************************************
 *              Konstanten
 ***********************************************************************/

#define MIN_W       560         /* kleinstes Spielfeld */
#define MIN_H       290         /* EGA: 640 x 350 */
#define MAX_W       2000        /* groesstes: 16 * W muss in ein sword passen */
#define MAX_H       1900

/* Abstaende in Einheiten; Z() macht Bildpunkte daraus. Ein Feld des
 * Bretts ist 46 breit und 40 hoch, denn wir schauen schraeg darauf. */
#define FRAME       14          /* Rahmen des Bretts */
#define FRONT       9           /* seine Vorderkante */
#define SIDE_W      156         /* so breit ist es rechts mindestens */
#define PANEL_W     272         /* Tafel */
#define PANEL_H     112
#define SETUP_W     288         /* ... bei "Neues Spiel" */
#define SETUP_H     184

/* Zeit in Schritten zu 1/30 Sekunde */
#define SLEEP_AFTER 1500        /* wartet der Computer so lange, schlaeft er ein */

/* Spiel */
#define NUM_PIECES  24
#define NAME_LEN    12
#define MAX_LEGAL   96          /* erlaubte Zuege in einer Stellung */
#define MAX_QUIET   50          /* Damenzuege ohne Schlagen, dann remis */
#define NUM_HIST    160         /* so viele Zuege lassen sich zuruecknehmen */
#define TIP_LEVEL   3           /* Staerke fuer den Tipp */
#define GAME_VERSION 1          /* Aufbau von Game */

/* Mitspieler */
#define PL_HUMAN    1
#define PL_COMP     2

/* Spielzustand (sMode) */
#define M_TITLE     0
#define M_GAME      1
#define M_OVER      2

/* Abschnitte eines Zuges (sPhase), siehe dmlogik.c */
#define PH_IDLE     0
#define PH_SETUP    1
#define PH_HOP      2
#define PH_WAIT     3
#define PH_UNDO     4

/* Tafel (sPanel) */
#define PN_NONE     0
#define PN_TITLE    1
#define PN_OVER     2
#define PN_SETUP    3           /* Neues Spiel */

/* Optionen: Bits von sOpts */
#define OPT_SOUND   1
#define OPT_HINTS   2           /* moegliche Zuege zeigen */
#define OPT_QUICK   4           /* kurze Animation */
#define OPT_GUESTS  8           /* Kaefer und Schmetterling */

/* Leuchtende Felder: Bits in sqMark */
#define MK_LAST     1           /* letzter Zug: von und nach */
#define MK_CAN      2           /* dieser Stein kann ziehen */
#define MK_TARGET   4           /* dorthin kann der aufgenommene */
#define MK_TIP      8           /* dorthin zeigt der Tipp */
#define MK_CURSOR   16          /* Auswahl mit den Pfeiltasten */
#define MK_PULSE    5           /* ab diesem Bit: Groesse des Flecks, 0 .. 2 */

/* Rechtecke, die GEOS direkt zeichnet: Index in solid */
#define BTN_UNDO    0
#define BTN_TIP     1
#define SOLID_PANEL 2
#define NUM_SOLID   3

/* Klaenge, Index in sndTab (dmton.c) */
#define SND_PLACE0  0
#define SND_PLACE1  1
#define SND_PICK    2
#define SND_HIT     3
#define SND_NO      4
#define SND_CROWN   5
#define SND_TIP     6
#define SND_WIN     7
#define SND_LOSE    8
#define NUM_SND     9

/***********************************************************************
 *              Texte
 ***********************************************************************
 * Umlaute im GEOS-Zeichensatz als Oktalzahl: \212 = ae, \232 = oe,
 * \237 = ue, \247 = scharfes s.
 ***********************************************************************/

static const char StrName[]        = "Dame";
static const char StrIgel[]        = "Igel";
static const char StrFuchs[]       = "Fuchs";
/* Leiste oben; vor den meisten steht der Name des Spielers */
static const char StrLos[]         = "Die Steine fallen auf das Brett ...";
static const char StrDran[]        = " ist am Zug.";
static const char StrMuss[]        = " muss schlagen!";
static const char StrWeiter[]      = " schl\212gt weiter: Wohin?";
static const char StrDenkt[]       = " \237berlegt ...";
static const char StrGewinnt[]     = " gewinnt!";
static const char StrRemis[]       = "Unentschieden!";
static const char StrZurueckMsg[]  = "Der Zug wird zur\237ckgenommen.";
static const char StrZug[]         = "Zug ";
/* Knoepfe, moeglichst kurz */
static const char StrZurueck[]     = "Zur\237ck";
static const char StrTipp[]        = "Tipp";
/* Das sagen Igel und Fuchs; hoechstens 13 Zeichen passen in die Blase */
static const char StrVielGlueck[]  = "Viel Gl\237ck!";
static const char StrHapps[]       = "Happs!";
static const char StrSchwupps[]    = "Schwupps!";
static const char StrHab[]         = "Hab dich!";
static const char StrAutsch[]      = "Autsch!";
static const char StrOhNein[]      = "Oh nein!";
static const char StrHey[]         = "He, du!";
static const char StrJuhu[]        = "Juhuu!";
static const char StrEineDame[]    = "Eine Dame!";
static const char StrHmm[]         = "Hmm ...";
static const char StrVielleicht[]  = "Vielleicht so?";
static const char StrZwang[]       = "Schlagzwang!";
static const char StrGehtNicht[]   = "Geht nicht.";
static const char StrWeiterSag[]   = "Noch weiter!";
static const char StrZzz[]         = "Zzz ...";
static const char StrHurra[]       = "Hurra!";
static const char StrGutGespielt[] = "Gut gespielt!";
static const char StrRemis2[]      = "Remis!";
static const char StrHihi[]        = "Hihi!";
static const char StrKicher[]      = "Das kitzelt!";
/* Titeltafel */
static const char StrWillkommen[]  = "Willkommen!";
static const char StrTitel1[]      = "Igel und Fuchs haben schon aufgebaut.";
static const char StrTitel2[]      = "Mitspieler und Regeln: Men\237 Spiel";
static const char StrTitel3[]      = "Klick oder Leertaste: Los geht's!";
/* Spielende */
static const char StrEnde[]        = "Das Spiel ist aus";
static const char StrNochmal[]     = "Klick: noch einmal spielen";
/* Tafel "Neues Spiel" */
static const char StrNeu[]         = "Neues Spiel";
static const char StrWeiss[]       = "Wei\247:";
static const char StrRot[]         = "Rot:";
static const char StrMensch[]      = "Mensch";
static const char StrComputer[]    = "Computer";
static const char StrStaerke[]     = "St\212rke:";
static const char StrLevel0[]      = "kinderleicht";
static const char StrLevel1[]      = "leicht";
static const char StrLevel2[]      = "mittel";
static const char StrLevel3[]      = "stark";
static const char StrLevel4[]      = "meisterhaft";
static const char StrDameZieht[]   = "Dame zieht:";
static const char StrWeit[]        = "weit";
static const char StrEinFeld[]     = "ein Feld";
static const char StrSchlagzwang[] = "Schlagzwang:";
static const char StrJa[]          = "ja";
static const char StrNein[]        = "nein";
static const char StrStart[]       = "Los geht's!";
static const char StrAbbruch[]     = "Abbrechen";
/* Hinweise nach einem Menuepunkt */
static const char StrToeneAn[]     = "T\232ne an";
static const char StrToeneAus[]    = "T\232ne aus";
static const char StrHintAn[]      = "M\232gliche Z\237ge: an";
static const char StrHintAus[]     = "M\232gliche Z\237ge: aus";
static const char StrGastAn[]      = "K\212fer und Schmetterling: an";
static const char StrGastAus[]     = "K\212fer und Schmetterling: aus";
static const char StrKurzAn[]      = "Kurze Animation: an";
static const char StrKurzAus[]     = "Kurze Animation: aus";

/***********************************************************************
 *              Globaler Zustand
 ***********************************************************************/

/* Orte auf dem Bild in 1/16 Bildpunkt, damit alles glatt laeuft */
#define FIX(v)      ((sword) ((v) * 16))    /* Punkte -> 1/16 */
#define PIX(v)      ((sword) ((v) >> 4))    /* 1/16 -> Punkte */

/* Massstab: szi = 0 .. 4 waehlt die Bilder, sz ist er in Achteln. Fuer die
 * Tafeln gilt pz, weil ihre Schrift nicht kleiner werden kann. */
static word    szi;
static sword   sz = 8, pz = 8;
#define Z(v)        ((sword) ((sword) (v) * sz / 8))
#define Q(v)        ((sword) ((sword) (v) * pz / 8))
#define SPR_W(n)    ((sword) sprSize[szi][n][0])
#define SPR_H(n)    ((sword) sprSize[szi][n][1])
#define SPR_X(n)    ((sword) sprSize[szi][n][2])    /* Bezugspunkt */
#define SPR_Y(n)    ((sword) sprSize[szi][n][3])

/* Rechteck; rechts und unten gehoeren nicht mehr dazu */
typedef struct {
    sword l, t, r, b;
} Box;
#define OVERLAP(l1, t1, r1, b1, l2, t2, r2, b2) \
    ((l1) < (r2) && (l2) < (r1) && (t1) < (b2) && (t2) < (b1))

/* Etwas Bewegliches: wo steht es gerade auf dem Bildschirm? */
typedef struct {
    Boolean on;
    Box     box;
} Shown;

/* Groesse des Spielfelds und die Aufteilung daraus, siehe Layout */
static sword   W = MIN_W, H = MIN_H;        /* W ist durch 8 teilbar */
static sword   sWinW, sWinH;                /* das Fenster selbst */
static sword   sLaidW, sLaidH;              /* dafuer wurde gerechnet, 0 = nie */
static sword   hudH;                        /* Hoehe der Leiste */
static sword   brdX, brdY;                  /* Ecke der 8 x 8 Felder */
static sword   cellW, cellH;                /* ein Feld */
static sword   trayX, trayY[2];             /* Stapel: Beute von Weiss, Rot */
static sword   bubL, bubT, bubR, bubB;      /* Sprechblase ohne Spitze */
static Box     signs[2];                    /* Namensschilder */
static Box     solid[NUM_SOLID];            /* Knoepfe und Tafel */
static byte    sFlip;                       /* Rot sitzt unten */
static word    farSide;                     /* wer oben sitzt: 0 Igel, 1 Fuchs */

#include "dmregel.c"

/* ---------- Spielstand; steht so auch in DAME.SAV ---------- */

/* Die Seiten heissen WHITE = 1 und RED = 2; Felder je Seite: Seite - 1 */
typedef struct {
    byte  version;              /* GAME_VERSION */
    byte  running;              /* TRUE = noch nicht zu Ende */
    byte  rules;                /* R_... */
    byte  level;                /* Staerke des Computers */
    byte  kind[2];              /* PL_... */
    char  name[2][NAME_LEN + 1];
    byte  turn;                 /* wer am Zug ist */
    byte  quiet;                /* Damenzuege seit dem letzten Schlagen */
    word  moves;                /* Halbzuege bisher */
    byte  flip;
    word  wins[2];              /* gewonnene Spiele */
    struct {
        byte sq, king, tray;    /* siehe Piece */
    } pc[NUM_PIECES];
} Game;
static Game    sGame;
static Game    sSave;                       /* Stand vor dem laufenden Zug */
static byte    sBoard[32];                  /* Stellung fuer die Regeln */

/* Verlauf zum Zuruecknehmen */
typedef struct {
    Move  m;
    byte  quiet;
    byte  last[2];
} Hist;
static Hist    hist[NUM_HIST];
static word    sHistN;

/* ---------- Bewegliche Dinge ---------- */

/* Ein Stein oder eine Dame */
typedef struct {
    byte    side;               /* WHITE oder RED */
    byte    sq;                 /* Feld, NO_SQ = geschlagen */
    byte    tray;               /* dann: der wievielte im Stapel */
    byte    king;               /* ist Dame */
    byte    crown;              /* traegt die Krone sichtbar */
    /* So sieht er gerade aus: */
    Boolean vis;
    sword   x, y;               /* Punkt auf dem Brett darunter, 1/16 */
    sword   z;                  /* Hoehe darueber, 1/16 */
    byte    spin;               /* Drehbild */
    /* Bewegung, siehe StartAnim und StepPiece: */
    byte    anim;               /* AN_... */
    sword   t;                  /* Schritt; unter 0 = wartet noch */
    word    dur;                /* so viele Schritte dauert sie */
    sword   sx, sy, sz, ex, ey, ez;     /* Anfang und Ende */
    /* Zeichnen: */
    Boolean moved;
    Shown   shown;
} Piece;
#define AN_NONE     0
#define AN_SLIDE    1           /* ziehen */
#define AN_JUMP     2           /* springen, mit Salto */
#define AN_FLY      3           /* wirbelt vom Brett oder zurueck */
#define AN_DROP     4           /* faellt vom Himmel */
#define AN_HOP      5           /* Luftsprung */
#define AN_HOLD     6           /* aufgenommen, schwebt */
#define AN_DRAG     7           /* haengt am Mauszeiger */
static Piece   pieces[NUM_PIECES];

/* Igel und Fuchs */
typedef struct {
    byte    who;                /* 0 = Igel, 1 = Fuchs */
    sword   x, y, hop;          /* Bildpunkte; hop = so hoch springt er */
    Boolean up;                 /* Pfoten hoch */
    byte    eye, mouth;         /* EY_..., MO_...: Bilder ab SP_EYE._L */
    byte    mood;               /* MD_... */
    word    moodT;              /* so lange noch; 0 = bis auf weiteres */
    word    t, blinkT, glanceT;
    Boolean glance;             /* schaut uns an statt auf das Brett */
    Boolean moved, face;        /* neu zeichnen: alles, nur das Gesicht */
    Shown   shown;
} Animal;
#define EY_LEFT     0
#define EY_FRONT    1
#define EY_RIGHT    2
#define EY_DOWN     3
#define EY_CLOSED   4
#define EY_HAPPY    5
#define EY_SAD      6
#define MO_NORMAL   0
#define MO_OPEN     1
#define MO_SAD      2
#define MD_NONE     0
#define MD_HAPPY    1
#define MD_SAD      2
#define MD_CHEER    3
#define MD_THINK    4
#define MD_SLEEP    5
static Animal  animals[2];

/* Gaeste: Marienkaefer und Schmetterling */
typedef struct {
    Boolean on;
    byte    dir;                /* Richtung oder Fluegelstellung */
    word    t, wait;            /* Schritte unterwegs; Pause */
    sword   x, y;               /* 1/16 Punkt */
    sword   ground;             /* Falter: mittlere Hoehe im Fenster */
    Shown   shown;
} Guest;
static Guest   bug = { FALSE, 0, 0, 500 }, fly = { FALSE, 0, 0, 260 };

/* Die Krone, solange sie durch die Luft fliegt */
static struct {
    Boolean on;
    byte    piece;              /* faellt auf diesen Stein, 0 = kullert weg */
    word    t;
    sword   x, y, z;
    Shown   shown;
} crown;

/* Sterne und Konfetti */
#define NUM_STARS   14
typedef struct {
    Boolean on;
    byte    size;               /* Bild SP_STAR0 + size */
    word    t;                  /* so lange noch */
    sword   x, y, vx, vy;       /* 1/16 Punkt */
    Shown   shown;
} Star;
static Star    stars[NUM_STARS];

#define NUM_BITS    30
#define NUM_BITCOL  6
typedef struct {
    Boolean on;
    byte    col;
    sword   x, y, vx, vy;       /* 1/16 Punkt */
    word    turn, spin;         /* Winkel und Drehung je Schritt */
    Shown   shown;
} Bit;
static Bit     bits[NUM_BITS];

/* Blumen, Klee, Pilze: stehen fest, siehe Decorate */
#define NUM_DECO    16
typedef struct {
    byte    kind;
    sword   x, y;
} Deco;
static Deco    deco[NUM_DECO];
static word    sDecoN;

/* ---------- Ablauf ---------- */

static byte    sMode = M_TITLE;
static byte    sPhase = PH_IDLE;
static word    sPhaseT;                     /* Schritte seit Beginn der Phase */
static word    sClock;                      /* Schritte seit dem Start */
static byte    sWinner;                     /* WHITE, RED, 0 = remis */
static word    sEndT;                       /* Schritte seit dem Spielende */

static Move    legal[MAX_LEGAL];            /* erlaubte Zuege */
static word    sLegalN;
static Boolean sHits;                       /* es muss geschlagen werden */
static word    sSel;                        /* aufgenommener Stein + 1, 0 = keiner */
static word    sStep;                       /* so oft ist er schon gesprungen */
static byte    sPath[MAX_JUMPS];            /* ... und zwar auf diese Felder */

static Move    sMove;                       /* laufender Zug */
static word    sMover;                      /* sein Stein + 1 */
static word    sHopI, sHopEnd;              /* Sprung; bis vor diesen */
static Boolean sHitDone;                    /* Beute fliegt schon */
static byte    sLast[2] = { NO_SQ };        /* letzter Zug: von, nach */

static Move    sAnswer;                     /* sein Zug oder der Tipp */
static Boolean sHave;                       /* sie ist da */
static Boolean sAsked;                      /* er ist gefragt worden */
static Boolean sTipWait;                    /* es geht nur um einen Tipp */
static byte    sTip[2] = { NO_SQ };         /* der Tipp: von, nach */

/* ---------- Maus und Tastatur ---------- */

static Boolean sPress, sDrag;               /* Stein gedrueckt, gezogen */
static Boolean sAgain;                      /* war vorher schon aufgenommen */
static Boolean sDropped;                    /* mit der Maus abgelegt */
static sword   sPressX, sPressY;
static sword   sFocusX, sFocusY;            /* dorthin schauen die Tiere */
static word    sBtnDown;                    /* gedrueckter Knopf + 1 */
static byte    sCursor = NO_SQ;             /* Auswahl mit den Pfeiltasten */

/* ---------- Zeichnen ---------- */

static Boolean sFull;                       /* beim naechsten Tick alles neu */
static byte    sHudDirty;                   /* HUD_... */
#define HUD_MSG     1
#define HUD_BUTTON  2
#define HUD_ALL     3
static byte    sqMark[32], sqShown[32];     /* MK_...: soll, ist */
static byte    sPulse;                      /* Takt der Zielflecken */

static byte    sPanel = PN_TITLE;
static byte    sPanelOld;                   /* war vor "Neues Spiel" da */
static dword   sSetupDirty;                 /* geaenderte Teile dieser Tafel */
static Boolean sPanelNew;                   /* eben erschienen, verschwunden */
static byte    sMsgSide;                    /* Mitteilung: Name und Text */
static const char *sMsg;
static Boolean sMsgLoud;                    /* hervorgehoben */
static const char *sBubText;                /* Sprechblase, NULL = keine */
static word    sBubT;
static Boolean sBubNew;
static Shown   sBubShown;

static const char *sNote;                   /* kurzer Hinweis statt der Mitteilung */
static word    sNoteT;                      /* so viele Schritte noch */

static word    sQuiet;                      /* siehe Snd */
static byte    sOpts = OPT_SOUND | OPT_HINTS | OPT_GUESTS;

/* ---------- Zeit ---------- */

static word    sLastTick;                   /* KTicks beim letzten GameStep */
static sword   sLate;                       /* so weit geht das Spiel nach,
                                             * in 1/100 Schritten */
static word    sSteps;                      /* Schritte im letzten GameStep */
static Boolean sWantMax;                    /* Fenster vergroessern */
static word    sLoad = 40;                  /* so viele Stellungen untersucht
                                             * der Computer je GameStep */
static word    sLoadT, sLoadN;              /* zum Messen, siehe Ponder */

/* ---------- Tasten: was kein Zeichen ist, hat oben 0xff ---------- */

#define KEY_BACK    0xff08
#define KEY_TAB     0xff09
#define KEY_ENTER   0xff0d
#define KEY_ESC     0xff1b
#define KEY_UP      0xff90
#define KEY_DOWN    0xff91
#define KEY_RIGHT   0xff92
#define KEY_LEFT    0xff93

/* Funktionen, die schon weiter oben gebraucht werden */
static sword   Sin(word a);
static Boolean HumanTurn(void);
static Boolean CanUndo(void);
static Boolean InCanvas(const Box *b);
static void    PaintRest(void);
static void    PaintPanel(void);
static void    PaintSetup(void);
static void    PaintHud(word parts);
static void    PaintSigns(const Box *where);
static void    SetupClick(sword x, sword y);
static void    Lift(word n);

#include "dmton.c"
#include "dmmal.c"
#include "dmbild.c"
#include "dmtafel.c"
#include "dmbeweg.c"
#include "dmlogik.c"
#include "dmneu.c"

/***********************************************************************
 *              Spielstand auf der Platte: GEOWORKS\STATE\DAME.SAV
 ***********************************************************************/

#define SAVE_MAGIC  0x4d44              /* "DM" */

static struct {
    word    magic;
    byte    opts;
    Game    game;
} sFile;

/* Laeuft gerade ein Zug, gilt der Stand davor (sSave) */
static void
SaveAll(void)
{
    sFile.magic = SAVE_MAGIC;
    sFile.opts = sOpts;
    if (sMode == M_GAME && sPhase != PH_SETUP) sFile.game = sSave;
    else {
        sFile.game = sGame;
        sFile.game.running = FALSE;
    }
    KSave(&sFile, sizeof(sFile));
}

/* RUECKGABE: FALSE = es gibt noch keine brauchbare Datei */
static Boolean
LoadAll(void)
{
    if (KLoad(&sFile, sizeof(sFile)) != sizeof(sFile) || sFile.magic != SAVE_MAGIC ||
        sFile.game.version != GAME_VERSION || sFile.game.level >= NUM_LEVELS) return FALSE;
    sOpts = sFile.opts;
    sGame = sFile.game;
    return TRUE;
}

/* Einstellungen beim allerersten Start: ein Mensch gegen den Computer */
static void
DefaultGame(void)
{
    memset(&sGame, 0, sizeof(sGame));
    sGame.version = GAME_VERSION;
    sGame.rules = R_FLY | R_MUST;
    sGame.level = 1;
    sGame.kind[0] = PL_HUMAN;
    sGame.kind[1] = PL_COMP;
    sGame.turn = WHITE;
    strcpy(sGame.name[0], StrIgel);
    strcpy(sGame.name[1], StrFuchs);
}

/***********************************************************************
 *              Von hier an: aufgerufen aus geruest.nasm
 ***********************************************************************/

/***********************************************************************
 *              GameInit
 ***********************************************************************
 * ZWECK:       Programmstart: Speicher holen, Einstellungen lesen, ein
 *              angefangenes Spiel fortsetzen oder den Titel zeigen.
 * RUECKGABE:   0 = zu wenig Speicher; geruest.nasm versucht es beim
 *              naechsten Zeichnen noch einmal
 ***********************************************************************/
word __cdecl
GameInit(void)
{
    sCanvas = KAlloc(CANVAS_MAX + BM_HEAD);
    if (!sCanvas) return 0;
    if (!TexInit()) {
        KFree(sCanvas);
        return 0;
    }
    sLastTick = KTicks();
    sSeed = (dword) KRandom() * 40503L + sLastTick;
    InitBoard();
    if (!LoadAll()) DefaultGame();
    if (!ResumeGame()) {
        /* Hinter der Titeltafel steht schon alles bereit */
        SetPieces();
        BuildBoard();
        sMode = M_TITLE;
        sGame.running = FALSE;
        sGame.turn = WHITE;
        sGame.moves = 0;
        sFlip = FALSE;
        sPanel = PN_TITLE;
        Snapshot();
        SetMsg(0, StrName, FALSE);
    }
    sWantMax = TRUE;
    return 1;
}

/***********************************************************************
 *              Ponder
 ***********************************************************************
 * ZWECK:       Den Computer ein Stueck weiter nachdenken lassen.
 * HINWEIS:     Es sollen dabei gut 20 Bilder je Sekunde bleiben. Darum
 *              wird jeweils ueber 5 Zaehlungen der BIOS-Uhr (0,27 s)
 *              gezaehlt, wie oft GameStep drankommt, und das Stueck
 *              kleiner oder groesser gemacht.
 ***********************************************************************/
static void
Ponder(word now)
{
    if (!aiOn) {
        sLoadT = now;
        sLoadN = 0;
        return;
    }
    sLoadN++;
    if (now - sLoadT >= 5) {
        if (sLoadN < 6 && sLoad > 4) sLoad -= sLoad / 4;
        if (sLoadN > 8 && sLoad < 3000) sLoad += sLoad / 4 + 1;
        sLoadT = now;
        sLoadN = 0;
    }
    if (ThinkSome(sLoad)) {
        sAnswer = aiPool[0];
        sHave = TRUE;
    }
}

/***********************************************************************
 *              GameStep
 ***********************************************************************
 * ZWECK:       Der Herzschlag: das Spiel um die vergangene Zeit
 *              weiterrechnen.
 * AUFGERUFEN:  MSG_TICK, etwa 30-mal je Sekunde
 * RUECKGABE:   0 = es hat sich nichts geaendert, GamePaint ist unnoetig
 * HINWEIS:     Je Aufruf ein Schritt, das laeuft am gleichmaessigsten.
 *              Die grobe BIOS-Uhr (18,2 je Sekunde) sagt nur, ob das Spiel
 *              nachgeht; dann werden Schritte nachgeholt.
 ***********************************************************************/
#define MAX_CATCHUP 5           /* langsamer Rechner: so viele Schritte je
                                 * Bild nachholen, darueber laeuft es langsamer */
word __cdecl
GameStep(void)
{
    word now = KTicks(), d = now - sLastTick, n = 1;

    sLastTick = now;
    if (sWantMax) {
        sWantMax = FALSE;
        KMaximize();
    }
    if (d > 10) d = 10;
    sLate += (sword) d * 165;           /* 1,65 Schritte je Zaehlung, mal 100 */
    if (sLate > 250) n = (word) sLate / 100;
    if (sLate < -250) n = 0;
    if (n > MAX_CATCHUP) {
        n = MAX_CATCHUP;
        sLate = MAX_CATCHUP * 100;
    }
    sLate -= (sword) n * 100;
    sSteps = n;
    while (n--) {
        SndStep();
        Step();
    }
    Ponder(now);
    CheckThings();
    return sFull || sPanelNew || sHudDirty || sDirtyN || sSetupDirty;
}

/* RUECKGABE: so viele 1/60 s darf das Programm jetzt schlafen */
word __cdecl
GameSleep(void)
{
    return (sSteps > 1 || aiOn) ? 1 : 2;        /* 1: schnell weiter */
}

/* Groesse des Fensters uebernehmen, in den erlaubten Grenzen */
static void
TakeSize(word w, word h)
{
    if ((sword) w == sWinW && (sword) h == sWinH) return;
    sWinW = (sword) w;
    sWinH = (sword) h;
    W = ((w < MIN_W) ? MIN_W : (w > MAX_W) ? MAX_W : (sword) w) & ~7;
    H = (h < MIN_H) ? MIN_H : (h > MAX_H) ? MAX_H : (sword) h;
    sFull = TRUE;
    if (W != sLaidW || H != sLaidH) Layout();
}

/* Nur das Geaenderte zeichnen; w, h = Groesse des Fensters */
void __cdecl
GamePaint(word w, word h)
{
    TakeSize(w, h);
    if (sSetupDirty && sPanel == PN_SETUP && !sFull && !sPanelNew) SetupChanges();
    sSetupDirty = 0;
    DrawChanges();
}

/* GEOS will das Fenster neu gezeichnet haben */
void __cdecl
GameDraw(word w, word h)
{
    sFull = TRUE;
    GamePaint(w, h);
}

/* Fenster zu oder Symbol: Ruhe. Laufende Bewegungen gehen spaeter weiter. */
void __cdecl
GameHide(void)
{
    SndOff();
}

/* Programmende: Lautsprecher aus, Spielstand sichern. Den Speicher gibt
 * GEOS selbst frei. */
void __cdecl
GameExit(void)
{
    SndOff();
    SaveAll();
}

/***********************************************************************
 *              Maus
 ***********************************************************************/

/* Zeiger bewegt; held = eine Maustaste ist gedrueckt */
void __cdecl
GamePtr(sword x, sword y, word held)
{
    if (!held && (sPress || sBtnDown)) ReleaseAt(x, y);     /* ausserhalb losgelassen */
    PointAt(x, y);
}

/* Maustaste gedrueckt ... */
void __cdecl
GameClick(sword x, sword y)
{
    ClickAt(x, y);
}

/* ... und losgelassen */
void __cdecl
GameRelease(sword x, sword y)
{
    ReleaseAt(x, y);
}

/***********************************************************************
 *              Menues und Tasten
 ***********************************************************************/

/* Option umschalten und zwei Sekunden lang in der Leiste melden */
static void
ToggleOpt(byte opt, const char *on, const char *off)
{
    sOpts ^= opt;
    sNote = (sOpts & opt) ? on : off;
    sNoteT = 60;
    sHudDirty |= HUD_MSG;
    if (!(sOpts & OPT_SOUND)) SndOff();
    if (!(sOpts & OPT_GUESTS)) bug.on = fly.on = FALSE;
    RefreshMarks();
}

/* cmd = MENU_...; dieselben Nummern stehen in geruest.nasm */
#define MENU_NEW    0
#define MENU_UNDO   1
#define MENU_TIP    2
#define MENU_TURN   3
#define MENU_FULL   4
#define MENU_SOUND  5
#define MENU_HINTS  6
#define MENU_GUESTS 7
#define MENU_QUICK  8
void __cdecl
GameMenu(word cmd)
{
    switch (cmd) {
    case MENU_NEW:
        AskNew();
        break;
    case MENU_UNDO:
        if (sPanel != PN_SETUP) TryUndo();
        break;
    case MENU_TIP:
        TryTip();
        break;
    case MENU_TURN:
        TurnBoard();
        break;
    case MENU_FULL:
        sWantMax = TRUE;
        break;
    case MENU_SOUND:
        ToggleOpt(OPT_SOUND, StrToeneAn, StrToeneAus);
        break;
    case MENU_HINTS:
        ToggleOpt(OPT_HINTS, StrHintAn, StrHintAus);
        break;
    case MENU_GUESTS:
        ToggleOpt(OPT_GUESTS, StrGastAn, StrGastAus);
        break;
    case MENU_QUICK:
        ToggleOpt(OPT_QUICK, StrKurzAn, StrKurzAus);
        break;
    }
}

/***********************************************************************
 *              GameKey
 ***********************************************************************
 * ZWECK:       Taste gedrueckt (auch Wiederholung).
 * PARAMETER:   key     Zeichen oder KEY_...
 *              again   0 = erster Druck, sonst Wiederholung
 * RUECKGABE:   1 = verbraucht, 0 = GEOS soll sie auswerten
 ***********************************************************************/
word __cdecl
GameKey(word key, word again)
{
    word cmd;

    if (sPanel == PN_SETUP) return SetupKey(key);
    switch (key) {                      /* auch mit Wiederholung */
    case KEY_UP:    MoveCursor(-4); return 1;
    case KEY_DOWN:  MoveCursor(4);  return 1;
    case KEY_LEFT:  MoveCursor(-1); return 1;
    case KEY_RIGHT: MoveCursor(1);  return 1;
    }
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    switch (key) {
    case KEY_ENTER:
    case ' ':
        if (again) return 1;
        if (sPanel) ClosePanel();
        else if (sCursor != NO_SQ) PressSquare(sCursor);
        return 1;
    case KEY_ESC:
        if (!sSel || sStep || !HumanTurn()) return 0;
        Drop();
        return 1;
    case KEY_BACK:
    case 'z':   cmd = MENU_UNDO; break;
    case 'n':   cmd = MENU_NEW; break;
    case 'h':   cmd = MENU_TIP; break;
    case 'd':   cmd = MENU_TURN; break;
    case 'v':   cmd = MENU_FULL; break;
    case 't':   cmd = MENU_SOUND; break;
    default:    return 0;
    }
    if (!again) GameMenu(cmd);
    return 1;
}

#ifdef TEST
/***********************************************************************
 *              Nur fuer tests/run_tests.py (Bau mit -dTEST)
 ***********************************************************************/

/* Adressen, damit der Test in die Variablen sehen kann; Reihenfolge wie
 * dort in VARS */
const void *const testTab[] = {
    &sMode, &sPhase, &sPanel, &sGame, &sBoard, &sEdit, pieces, legal, &sLegalN,
    &sOpts, &W, &H, &sz, &brdX, &brdY, &cellW, &cellH, solid, &sHistN, &sWinner,
    &sSel, &sStep, &sFlip, &aiOn, aiPool, &sSeed, &sFull, &sTip, &sCursor,
    &sPhaseT, animals, &sLoad, &bug, &fly, stars, bits, &crown, &sBubText, sLast,
    &aiDepth, &sNoteT, &sHits, &aiTicks
};
static byte tBoard[32];
static Gen  tGen;
byte *__cdecl TestBoard(void) { return tBoard; }
/* Zuege fuer tBoard nach legal schreiben. RUECKGABE: Anzahl */
word __cdecl TestMoves(word side, word rules)
{
    memcpy(tGen.bd, tBoard, 32);
    tGen.rules = (byte) rules;
    tGen.list = legal;
    tGen.max = MAX_LEGAL;
    GenMoves(&tGen, (byte) side);
    return tGen.num;
}
/* Nachdenken ueber tBoard; TestThink(n) wie ThinkSome */
void __cdecl TestAsk(word side, word rules, word level)
{
    ThinkBegin(tBoard, (byte) side, (byte) rules, level);
}
word __cdecl TestThink(word n) { return ThinkSome(n); }
#endif
