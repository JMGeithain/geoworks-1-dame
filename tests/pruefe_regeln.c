/* Prueft app/dmregel.c auf dem PC: zaehlt alle Zugfolgen ab der Grund-
 * stellung (mit Schlagzwang bekannt: 7, 49, 302, 1469, 7361, 36768, 179740,
 * 845931) und laesst die Spielstaerken gegeneinander antreten.
 *     gcc -O2 -w tests/pruefe_regeln.c -o out/pruefe && out/pruefe
 * SPDX-License-Identifier: Apache-2.0, 2026 (c) Johannes Moeller, Syhra */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef uint8_t byte; typedef int8_t sbyte; typedef uint16_t word; typedef int16_t sword;
typedef uint32_t dword; typedef int32_t sdword; typedef uint8_t Boolean;
#define TRUE 1
#define FALSE 0
static word KTicks(void) { return 0; }          /* keine Bedenkzeit */
#include "../app/dmregel.c"

static void Start(byte *bd) { int q; for (q = 0; q < 32; q++) bd[q] = q < 12 ? RED : q >= 20 ? WHITE : EMPTY; }

static unsigned long Count(const byte *bd, byte side, byte rules, int d)
{
    Move l[128]; Gen g; byte b[32]; unsigned long n = 0; int i;

    memcpy(g.bd, bd, 32); g.rules = rules; g.list = l; g.max = 128;
    GenMoves(&g, side);
    if (d == 1) return g.num;
    for (i = 0; i < g.num; i++) { memcpy(b, bd, 32); DoMove(b, &l[i]); n += Count(b, OTHER(side), rules, d - 1); }
    return n;
}

/* RUECKGABE: 1 = Weiss gewinnt, -1 = Rot, 0 = remis */
static int Play(int white, int red)
{
    byte bd[32], s = WHITE; int p, quiet = 0; Move m;

    Start(bd);
    for (p = 0; p < 400; p++) {
        if (!Count(bd, s, R_FLY | R_MUST, 1)) return s == WHITE ? -1 : 1;
        ThinkBegin(bd, s, R_FLY | R_MUST, s == WHITE ? white : red);
        while (!ThinkSome(50)) ;
        m = aiPool[0];
        quiet = (m.n || !(bd[m.from] & KING)) ? 0 : quiet + 1;
        if (quiet >= 50) return 0;
        DoMove(bd, &m);
        s = OTHER(s);
    }
    return 0;
}

int main(void)
{
    static const byte rules[4] = { R_MUST, R_MUST | R_FLY, R_FLY, 0 };
    static const int pair[3][2] = { {1,0}, {2,1}, {3,2} };
    byte bd[32]; int r, d, k, g, x, w, l;

    InitBoard();
    Start(bd);
    for (r = 0; r < 4; r++) {
        printf("Regeln %d:", rules[r]);
        for (d = 1; d <= 8; d++) printf(" %lu", Count(bd, WHITE, rules[r], d));
        puts("");
    }
    sSeed = 99;
    for (k = 0; k < 3; k++) {
        for (w = l = g = 0; g < 20; g++) {
            x = g & 1 ? -Play(pair[k][1], pair[k][0]) : Play(pair[k][0], pair[k][1]);
            if (x > 0) w++;
            if (x < 0) l++;
        }
        printf("Staerke %d gegen %d: %d gewonnen, %d verloren, %d remis\n", pair[k][0] + 1, pair[k][1] + 1, w, l, 20 - w - l);
    }
    return 0;
}
