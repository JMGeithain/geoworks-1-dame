"""python3 tests/run_tests.py dame.com dame.map ausgabeordner [Spiele]
Spiele: Anzahl (sonst 6) oder von-bis; dann nur diese Partien
Prueft Dame in einem 8086-Emulator:
 * erlaubte Zuege in vielen zufaelligen Stellungen und allen Regeln gegen
   eine zweite, unabhaengige Rechnung
 * Maus (klicken und ziehen), Tasten, Menues, Tafel "Neues Spiel"
 * Mehrfachsprung mit Auswahl, Kroenen, Zuruecknehmen, Tipp, Spielende
 * Spielstand: mitten im Zug beenden und fortsetzen
 * ganze Spiele Computer gegen Computer in vielen Fenstergroessen; dabei ist
   das schrittweise gezeichnete Bild immer gleich dem ganz neu gezeichneten
Nebenbei: kein Schreiben an falsche Stellen, Bloecke gesperrt und wieder
freigegeben, Tiefe des Stapels."""
import os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu import *
from PIL import ImageChops
C, M, O = sys.argv[1:4]; os.makedirs(O, exist_ok=True); ga = (sys.argv[4] if len(sys.argv) > 4 else '6').split('-'); GAMES = range(int(ga[0]), int(ga[1])+1) if len(ga) > 1 else range(int(ga[0]))
TITLE, GAME, OVER = range(3); IDLE, SETUP, HOP, WAIT, UNDO = range(5); NONE, PT, POV, PSET = range(4)
UP, DOWN, RIGHT, LEFT, ENTER, ESC, BACK, TAB = 0xff90, 0xff91, 0xff92, 0xff93, 0xff0d, 0xff1b, 0xff08, 0xff09
W, R, K = 1, 2, 4; low = 0xffff; NOSQ = 255
def new(vw=630, vh=440, files=None, watch=True, seed=1):
    e = Emu(C, M, vw, vh, watch); e.files = files if files is not None else {}; e.slept = seed; e.port = seed*7919+1; e.draw(); assert e.posted == 1; return e
def same(e, what):
    a = e.img.copy(); e.newimg(); e.draw(); d = ImageChops.difference(a, e.img).getbbox()
    if d: a.save(O+'/teil.png'); e.img.save(O+'/voll.png'); raise AssertionError((what, d))
# ---- zweite Rechnung der Regeln
rc = lambda q: (q//4, q%4*2+(q//4+1)%2); sq = {rc(q): q for q in range(32)}
DIRS = ((-1,-1),(-1,1),(1,-1),(1,1))
def moves(bd, side, rules):
    fly, must = rules & 1, rules & 2; opp = 3-side; hits, quiet = [], []
    B = {rc(q): v for q, v in enumerate(bd)}
    def dirs(p): return DIRS if p & K else DIRS[:2] if side == W else DIRS[2:]
    def jump(pos, p, caps, path):
        more = False
        for dy, dx in dirs(p):
            y, x = pos[0]+dy, pos[1]+dx
            if p & K and fly:
                while B.get((y,x)) == 0: y += dy; x += dx
            c, t = (y,x), (y+dy,x+dx)
            if B.get(c,0) & 3 == opp and c not in caps and B.get(t) == 0: more = True; jump(t, p, caps+[c], path+[t])
        if not more and caps: hits.append((start, tuple(sq[s] for s in path), tuple(sq[s] for s in caps)))
    for q, v in enumerate(bd):
        if v & 3 != side: continue
        start = q; B[rc(q)] = 0; jump(rc(q), v, [], []); B[rc(q)] = v
        for dy, dx in dirs(v):
            y, x = rc(q); y += dy; x += dx
            while B.get((y,x)) == 0:
                quiet.append((q, (sq[y,x],), ()))
                if not (v & K and fly): break
                y += dy; x += dx
    return sorted(hits if hits and must else hits+quiet)
def readmoves(e, n, var='legal'):
    d = e.rd(var, 28*n); r = []
    for i in range(n): m = d[28*i:28*i+28]; k = m[2]; r.append((m[0], tuple(m[4:4+max(k,1)]), tuple(m[16:16+k]))); assert m[1] == r[-1][1][-1]
    return r
def board(e): return list(e.rd('board', 32))
def turn(e): return e.b('game', 32)
def legal(e): return readmoves(e, e.w('legaln'))
def play(bd, m):
    bd = bd[:]; p = bd[m[0]]; bd[m[0]] = 0; t = m[1][-1]
    for c in m[2]: bd[c] = 0
    bd[t] = p | (K if t < 4 and p == W or t > 27 and p == R else 0); return bd
def xy(e, q):
    y, x = rc(q)
    if e.b('flip'): y, x = 7-y, 7-x
    return e.w('brdX')+x*e.w('cellW')+e.w('cellW')//2, e.w('brdY')+y*e.w('cellH')+e.w('cellH')//2
def idle(e, n=2500, who=None):
    """bis jemand (who) am Zug ist oder das Spiel aus"""
    while e.b('mode') == GAME and (e.b('phase') != IDLE or who and turn(e) != who): e.tick(); n -= 1; assert n
def kinds(e, a, b, level=0): e.mu.mem_write(CS*16+e.var['game']+4, bytes((a,b))); e.wb('game', level, 3)
def setboard(e, bd, side=W, extra=0):
    """Stellung herstellen: ueber den Spielstand"""
    d = bytearray(e.files['DAME.SAV']); g = 4; d[g+1] = 1; d[g+32] = side; d[g+33] = extra; ps = [None]*24; n = {W: 12, R: 0}
    for q, v in enumerate(bd):
        if v: i = n[v&3]; n[v&3] += 1; ps[i] = (q, 1 if v & K else 0, 0)
    t = {W: 0, R: 0}
    for i in range(24):
        s = R if i < 12 else W
        if ps[i] is None: ps[i] = (255,0,t[s]); t[s] += 1
        d[g+42+3*i:g+45+3*i] = bytes(ps[i])
    return {'DAME.SAV': bytes(d)}
def B(**kw):
    bd = [0]*32
    for k, v in kw.items(): bd[int(k[1:])] = {'w':W,'r':R,'W':W|K,'R':R|K}[k[0]]*1
    return bd
def alles():
    global low
    # ---- Regeln
    e = new(); r = random.Random(3); buf = e.fn('TestBoard'); cnt = 0
    for i in range(2500):
        bd = [0]*32
        for q in r.sample(range(32), r.randrange(2,25)):
            s = r.choice((W,R)); bd[q] = s | (K if r.random() < .25 or s == W and q < 4 or s == R and q > 27 else 0)
        if i%3 == 0:                                # viele Spruenge
            bd = [0]*32; bd[r.randrange(32)] = r.choice((W,W|K))
            for q in (5,6,7,8,9,10,13,14,15,16,17,18,21,22,23,24,25,26):
                if r.random() < .35 and not bd[q]: bd[q] = R
        e.mu.mem_write(CS*16+buf, bytes(bd))
        for rules in range(4):
            side = r.choice((W,R)); n = e.fn('TestMoves', side, rules); want = moves(bd, side, rules); got = sorted(readmoves(e, n))
            if len(want) <= 96: assert got == want, (bd, side, rules); cnt += n
        assert bytes(e.mu.mem_read(CS*16+buf, 32)) == bytes(bd)
    print('Regeln ok, %d Zuege verglichen' % cnt)
    # ---- Titel, Klick, Aufbau, ziehen, der Computer antwortet
    e = new(); assert e.b('mode') == TITLE and e.b('panel') == PT; e.tick(40); assert e.msgs == [(0x41c2,0x24)]; same(e,'Titel'); e.img.save(O+'/titel.png')
    e.click(300, 200); assert e.b('mode') == GAME and e.b('phase') == SETUP; n = 0
    while e.b('phase') != IDLE: e.tick(); n += 1; (n%9 or same(e,('faellt',n))); (n == 40 and e.img.save(O+'/aufbau.png'))
    bd = board(e); assert bd == [R]*12+[0]*8+[W]*12 and turn(e) == W and sorted(legal(e)) == moves(bd, W, 3) and len(legal(e)) == 7
    e.click(*xy(e,21)); assert e.w('sel') == 12+21-20+1; e.tick(6); same(e,'aufgenommen'); e.img.save(O+'/nimmt.png'); e.click(*xy(e,21)); assert e.w('sel') == 0; e.tick(9); same(e,'abgesetzt')
    e.click(*xy(e,28)); e.tick(4); assert e.w('sel') == 0; same(e,'geht nicht')
    e.click(*xy(e,21)); e.tick(3); e.click(*xy(e,17)); assert e.b('phase') == HOP
    for i in range(30): e.tick(); same(e,('zieht',i)) if i%3 == 0 else None
    assert board(e)[17] == W and board(e)[21] == 0 and turn(e) == R; idle(e, who=W); assert board(e).count(R) == 12 and sum(board(e)[12:16]) == R; print('Klick, Antwort ok')
    # ---- mit der Maus ziehen, draussen loslassen
    x, y = xy(e,23); e.down(x,y); e.mouse(x+3,y,4); assert e.b('pieces',40) >= 0; e.mouse(x-30,y-30,4); e.tick(); same(e,'haengt'); e.mouse(5,5,0); assert e.w('sel') == 0; e.tick(9); same(e,'zurueck')
    m = [m for m in legal(e) if not m[2]][0] if not legal(e)[0][2] else legal(e)[0]
    e.down(*xy(e,m[0])); x, y = xy(e,m[1][-1]); e.mouse(x-9,y+4,4); e.tick(2); e.mouse(x,y,4); e.tick(); e.up(x,y); assert e.b('phase') == HOP; idle(e, who=W); print('Ziehen ok')
    # ---- Zuruecknehmen, Tipp, drehen, Tasten
    before = board(e); h = e.w('histn'); assert h == 4; e.key('z'); assert e.b('phase') == UNDO; idle(e, who=W); assert e.w('histn') == 2 and turn(e) == W; e.tick(3); same(e,'zurueck')
    b = [e.w('solid',2*i) for i in range(4)]; e.click((b[0]+b[2])//2,(b[1]+b[3])//2); idle(e, who=W); assert e.w('histn') == 0 and board(e) == bd; e.tick(5); same(e,'Anfang')
    e.key('z'); assert e.b('phase') == IDLE; e.key('h'); n = 0; e.unwatch()
    while e.b('tip') == NOSQ: e.tick(); n += 1; assert n < 900
    low = min(low, e.low); t = tuple(e.rd('tip',2)); assert t in [(m[0],m[1][0]) for m in legal(e)]; e.tick(4); same(e,'Tipp'); e.img.save(O+'/tipp.png'); e.tick(30); same(e,'Tipp 2')
    e.key('d'); assert e.b('flip') == 1; e.tick(2); same(e,'gedreht'); e.click(*xy(e,22)); assert e.w('sel') == 15; e.key(ESC); assert e.w('sel') == 0; e.tick(9); e.key('d'); e.tick(2)
    e.key(UP); assert e.b('cursor') == 22; e.tick(); same(e,'Auswahl'); e.key(' '); assert e.w('sel') == 15; e.key(UP); e.key(ENTER); assert e.b('phase') == HOP; e.tick(9); same(e,'Taste'); assert e.key('s',alt=True) != 0x8000; print('Zurueck, Tipp, Tasten ok')
    # ---- mitten im Zug beenden, fortsetzen
    idle(e, who=R); e.detach(); f = new(760,500,e.files); assert f.b('mode') == GAME and f.b('panel') == NONE and board(f) == board(e) and turn(f) == R; f.unwatch(); idle(f, who=W); same(f,'fortgesetzt'); save = f.files; f.detach(); print('Fortsetzen ok')
    # ---- Mehrfachsprung mit Wahl: von 29 ueber 25, dann nach links oder rechts
    def scene(bd, side, k, name, size=(1016,700)):
        f = new(*size, files=setboard(f0, bd, side)); assert board(f) == bd and f.b('mode') in (GAME,OVER), name; kinds(f, *k); return f
    f0 = new(files=save); f0.detach()
    e = scene(B(w29=1,r25=1,r17=1,r18=1,r0=1), W, (1,1), 'Wahl'); L = legal(e); assert len(L) == 2 and all(len(m[2]) == 2 for m in L), L
    e.click(*xy(e,29)); first = L[0][1][0]; assert L[1][1][0] == first; e.click(*xy(e,first)); idle(e); assert e.w('step') == 1 and turn(e) == W; e.tick(3); same(e,'weiter'); e.img.save(O+'/wahl.png'); e.key('d'); e.tick(2); same(e,'dreht im Sprung')
    e.key('z'); assert e.b('phase') == IDLE; e.click(*xy(e,29)); assert e.w('step') == 1; e.click(*xy(e,L[1][1][1])); idle(e, who=R); assert board(e) == play(B(w29=1,r25=1,r17=1,r18=1,r0=1), L[1]); same(e,'Sprung'); e.key('z'); idle(e, who=W); assert board(e) == B(w29=1,r25=1,r17=1,r18=1,r0=1) and e.w('histn') == 0; e.tick(4); same(e,'Sprung zurueck')
    e.click(*xy(e,29)); e.click(*xy(e,L[0][1][1])); idle(e, who=R); assert board(e) == play(B(w29=1,r25=1,r17=1,r18=1,r0=1), L[0]); print('Mehrfachsprung ok')
    # ---- Kroenen, Dame wird geschlagen, zurueck
    e = scene(B(w4=1,w20=1,R9=1,r11=1), W, (1,1), 'Krone'); assert not legal(e)[0][2]; e.click(*xy(e,4)); e.click(*xy(e,0)); n = 0
    while turn(e) == W or e.b('phase') != IDLE: e.tick(); n += 1; same(e,('Krone',n)) if n%4 == 0 else None; (n == 30 and e.img.save(O+'/krone.png'))
    assert board(e)[0] == W|K; e.key('z'); idle(e, who=W); assert board(e)[4] == W; e.tick(3); same(e,'Krone weg')
    e = scene(B(w14=1,R9=1,r11=1), W, (1,1), 'Dame weg'); L = legal(e); assert L[0][2] == (9,), L; e.click(*xy(e,14)); e.click(*xy(e,L[0][1][0])); n = 0
    while turn(e) == W or e.b('phase') != IDLE: e.tick(); n += 1; same(e,('Dame weg',n)) if n%4 == 0 else None
    e.key('z'); idle(e, who=W); e.tick(2); assert board(e)[9] == R|K; same(e,'Dame wieder da'); print('Kronen ok')
    # ---- Spielende, zurueck aus dem Ende, noch einmal
    e = scene(B(w14=1,r9=1), W, (1,2), 'Ende'); L = legal(e); e.click(*xy(e,14)); e.click(*xy(e,L[0][1][0])); idle(e); assert e.b('mode') == OVER and e.b('winner') == W
    for i in range(130): e.tick(); same(e,('Jubel',i)) if i%13 == 0 else None
    assert e.b('panel') == POV; e.img.save(O+'/ende.png'); assert e.w('game',38) == 1; e.key('z'); idle(e, who=W); assert e.b('mode') == GAME and e.w('game',38) == 0; e.tick(200); same(e,'Ende zurueck')
    e = scene(B(W0=1,R31=1,w20=1), W, (1,1), 'remis'); e.wb('game',49,33); L = [m for m in legal(e) if m[0] == 0]; e.click(*xy(e,0)); e.click(*xy(e,L[0][1][0])); idle(e); assert e.b('mode') == OVER and e.b('winner') == 0; e.tick(120); e.click(9,99); assert e.b('mode') == GAME and e.b('phase') == SETUP; print('Spielende ok')
    # ---- Tafel Neues Spiel
    for size in ((630,440),(630,300),(1016,700),(1430,760)):
        e = new(*size); e.key('n'); assert e.b('panel') == PSET; e.tick(3); same(e,'Tafel'); e.img.save(O+'/neu%dx%d.png'%size); e.key(ESC); assert e.b('panel') == PT; e.tick(2); same(e,'Esc'); e.key('N'); e.type('Jörg'); e.key(RIGHT); e.key(TAB); e.type('Superlangername'); e.key(BACK); e.tick(); same(e,'getippt')
        e.key(LEFT); e.key(DOWN); e.key(LEFT); e.key(LEFT); e.key(DOWN); e.key(' '); e.key(DOWN); e.key(RIGHT); e.tick(); same(e,'Regeln'); e.img.save(O+'/neu%dx%db.png'%size)
        assert e.rd('edit',5) == 'Jörg\0'.encode('mac_roman') and e.rd('edit',12,13) == b'Superlangern'[:11]+b'\0' and list(e.rd('edit',4,26)) == [2,1,4,0]
        z = max(e.w('sz'),8); px, py = e.w('solid',16), e.w('solid',18); at = lambda x,y: e.click(px+x*z//8, py+y*z//8)
        at(120,85); at(150,110); at(150,130); at(200,38); e.tick(); same(e,'geklickt'); assert list(e.rd('edit',4,26)) == [1,1,2,3]; at(200,160); assert e.b('panel') == PT; e.key('n'); at(60,160); assert e.b('mode') == GAME and list(e.rd('game',4,2)) == [3,1,1,2]
        e.tick(20); same(e,'neu'); e.key('n'); e.tick(2); same(e,'waehrend Aufbau'); e.tick(80); at(200,160); assert e.b('panel') == NONE; e.tick(3); same(e,'Abbrechen')
    print('Neues Spiel ok')
    # ---- Menues; Fenster zu und wieder auf; kein Speicher
    for m, bit in ((0xc10,1),(0xc11,2),(0xc12,8),(0xc13,4)): o = e.b('opts'); e.menu(m); assert e.b('opts') == o^bit; e.tick(3); same(e,'Hinweis'); e.menu(m); e.tick(70); same(e,'Hinweis weg')
    e.menu(0xc24); assert e.b('flip') == 1; e.menu(0xc21); e.menu(0xc22); e.menu(0xc23); k = len(e.msgs); e.tick(2); assert len(e.msgs) == k+1; e.menu(0xc20); assert e.b('panel') == PSET; e.key(ESC)
    e.mu.mem_write(DS*16+0xAE,b'\0\0'); p = e.posted; e.tick(); assert e.posted == p; e.newimg(); e.draw(); assert e.posted == p+1; e.tick(2); same(e,'wieder da')
    e = Emu(C, M); e.failmem = True; e.draw(); assert e.posted == 0; e.key('n'); e.click(9,9); e.failmem = False; e.draw(); assert e.posted == 1; e.tick(3); same(e,'Speicher'); print('Menues ok')
    # ---- Kaefer, Schmetterling, schlafender Gegner
    e = new(1016,700); e.key(ENTER); idle(e); e.unwatch()
    for i in range(1700):
        e.tick()
        if i%50 == 0: same(e,('Gaeste',i))
        if i == 330: e.img.save(O+'/gaeste.png')
    assert e.rd('animals',1,46*0+0) is not None; e.img.save(O+'/schlaeft.png'); print('Gaeste ok')
if len(ga) == 1: alles()
# ---- ganze Spiele der Computer
sizes = [(630,440),(1016,700),(560,290),(1430,760),(790,540),(1911,1010),(400,250),(1250,900)]; rnd = random.Random(5)
for gno in GAMES:
    e = new(*sizes[gno%len(sizes)], seed=gno*31+3); e.mu.mem_write(CS*16+e.var['game']+2, bytes((3-gno%4, (0,1,2,1,0,2)[gno%6], 2, 2))); gsz = sizes[gno%len(sizes)]
    if gno&1: e.wb('opts', e.b('opts')|4)
    e.key(ENTER); n = 0; hist = 0; bd = [R]*12+[0]*8+[W]*12; L = moves(bd, W, 3-gno%4)
    while e.b('mode') == GAME:
        e.tick(); n += 1; assert n < 90000
        if n == 200: low = min(low, e.low); e.unwatch()
        if n%307 == 0 or n < 300 and n%29 == 0: same(e,(gno,n))
        h = e.w('game',34)
        if h != hist and e.b('phase') in (WAIT,IDLE):
            assert h == hist+1; hist = h; now = board(e); assert now in [play(bd,m) for m in L], (bd, now); bd = now; L = moves(bd, turn(e), 3-gno%4)
        if n in (900, 2100): e.vw, e.vh = sizes[rnd.randrange(len(sizes))]; e.newimg(); e.draw(); e.tick(2); same(e,'Groesse')
    win = e.b('winner'); assert (win == 0 and e.b('game',33) >= 50) or (L == [] and win == 3-turn(e)), (win, L)
    e.tick(130); same(e,'Ende'); assert e.b('panel') == POV; e.img.save(O+'/ende%d.png'%gno)
    print('Spiel %d  %4dx%-4d  %3d Zuege, %4.0f s, %s' % (gno, *gsz, hist, n/30, ('remis','Weiss gewinnt','Rot gewinnt')[win]), flush=True)
print('Stapel: hoechstens %d Bytes' % (0xFF00-low)); print('alles ok')
