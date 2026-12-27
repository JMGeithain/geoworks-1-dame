/***********************************************************************
 *
 *  PROJEKT:   Dame 1.0 fuer GeoWorks 1.*
 *  DATEI:     dmton.c  -  Klaenge ueber den Lautsprecher
 *
 *  Snd(SND_...) beginnt eine Tonfolge, SndStep() spielt sie weiter. Es
 *  gibt nur eine Stimme: Ein neuer Klang bricht den vorigen ab.
 *
 ***********************************************************************/

/* Ein Ton: Hoehe in Hertz, Dauer in Schritten zu 1/30 s. PAUSE = Stille */
#define NOTE(hz, n)     (word) (1193182L / (hz)), (n)
#define PAUSE(n)        1, (n)
#define SONG_END        0

static const word sndPlace0[] = { NOTE(330, 1), SONG_END };     /* abgesetzt */
static const word sndPlace1[] = { NOTE(392, 1), SONG_END };
static const word sndPick[]   = { NOTE(659, 1), SONG_END };     /* aufgenommen */
static const word sndHit[]    = {               /* geschlagen! */
    NOTE(523, 1), NOTE(392, 1), NOTE(659, 3), SONG_END
};
static const word sndNo[]     = { NOTE(131, 2), NOTE(98, 4), SONG_END };
static const word sndCrown[]  = {               /* eine Dame */
    NOTE(392, 3), NOTE(523, 3), NOTE(659, 3), NOTE(784, 8), SONG_END
};
static const word sndTip[]    = { NOTE(659, 2), NOTE(1047, 4), SONG_END };
static const word sndWin[]    = {               /* gewonnen */
    NOTE(523, 4), PAUSE(1), NOTE(523, 2), NOTE(659, 4), NOTE(784, 4),
    NOTE(1047, 7), NOTE(784, 4), NOTE(1047, 4), NOTE(1319, 14), SONG_END
};
static const word sndLose[]   = {               /* der Computer war besser */
    NOTE(392, 6), NOTE(330, 6), NOTE(294, 6), NOTE(262, 13), SONG_END
};

/* Reihenfolge wie SND_... */
static const word *const sndTab[NUM_SND] = {
    sndPlace0, sndPlace1, sndPick, sndHit, sndNo, sndCrown, sndTip, sndWin, sndLose
};
static const word *sSong;               /* naechster Ton, NULL = Ruhe */
static word        sSongT;              /* so lange klingt der jetzige noch */

static void
SndOff(void)
{
    sSong = NULL;
    KSpeaker(0);
}

/* Einen Schritt weiter; ruft GameStep auf */
static void
SndStep(void)
{
    if (!sSong) return;
    if (sSongT && --sSongT) return;
    if (*sSong == SONG_END) {
        SndOff();
        return;
    }
    KSpeaker(*sSong == 1 ? 0 : *sSong);
    sSongT = sSong[1];
    sSong += 2;
}

/* sQuiet haelt leise Klaenge (SndSoft) zurueck, solange ein wichtigerer
 * klingt */
static void
Snd(word snd)
{
    if (sOpts & OPT_SOUND) {
        sSong = sndTab[snd];
        sSongT = 0;
    }
    sQuiet = 3;
}
static void
SndSoft(word snd)
{
    if (!sQuiet && !sSong) Snd(snd);
}
