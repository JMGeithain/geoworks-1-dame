# Dame für GeoWorks 1 – Version 1.0

Das Brettspiel Dame auf einer Waldwiese. Igel (weiß) und Fuchs (rot) sitzen am
Brett und fiebern mit: Sie schauen den Steinen nach, jubeln, ärgern sich und
grübeln. Jede Seite spielt ein Mensch oder der Computer, in fünf Stärken.
Native 8086-Anwendung für GeoWorks 1.* (Ensemble 1.2 / GeoWorks 1.28),
entstanden aus [Dame für FreeGEOS](https://github.com/JMGeithain/FreeGEOS-Dame).

![Spiel in GeoWorks 1.28](docs/dame.gif)

| 64K-Treiber `BB72_64.GEO` in Basebox | VGA 640 x 480 |
|---|---|
| ![64K](docs/spiel-64k.png) | ![VGA](docs/neues-spiel.png) |

Fertiges Programm: `DAME.GEO` hier im Repo. Bedienung und Installation:
[liesmich.txt](liesmich.txt).

## Anders als unter FreeGEOS

- Die Bilder haben die 16 Standardfarben, Mischtöne sind gerastert. Dafür gibt
  es eine fünfte, kleinere Größe, damit das Brett auch auf EGA (640 x 350) passt.
- Schrift ist Berkeley. Sie endet bei 18 Punkt.
- *Neues Spiel* ist eine Tafel auf dem Brett, die das Programm selbst zeichnet.
- Der Computer denkt in kleinen Happen nach, zwischen denen sich alles weiter
  bewegt. Er wählt dieselben Züge wie unter FreeGEOS.
- Töne kommen aus dem PC-Lautsprecher.
- Spielstand und Optionen stehen in `GEOWORKS\STATE\DAME.SAV`.

## Quelltext

| Datei | Inhalt |
|---|---|
| `app/dame.c` | Konstanten, Texte, Zustand, Eingaben, Spielstand – **hier anfangen** |
| `app/dmlogik.c` | Spielablauf: ziehen, schlagen, krönen, zurücknehmen |
| `app/dmregel.c` | Spielregeln und Computergegner |
| `app/dmbeweg.c` | Steine, Tiere, Krone, Käfer, Schmetterling, Konfetti |
| `app/dmbild.c`, `app/dmmal.c` | Wiese und Brett; Bilder im Speicher zusammensetzen |
| `app/dmtafel.c`, `app/dmneu.c` | Leiste, Knöpfe, Schilder, Tafeln |
| `app/dmton.c` | Klänge |
| `app/geruest.nasm`, `app/geos.h` | Verbindung zu GEOS: Nachrichten, Tick, Kernelaufrufe, Info-Dialog |
| `app/bilder.bin`, `app/bilder.h` | alle Bilder (erzeugt von `tools/make_sprites.py`) |
| `tools/pack_geo.py` | baut die GEO-Datei: Programm, Bilder, Menüs, Hilfe, Symbole |
| `tools/geruest.geo` | Oberflächen-Gerüst aus Kugeldrache 1.0 (ohne Code) |

Code und Daten liegen zusammen in einem Segment von höchstens 64 KB, der Stapel
woanders. Darum dürfen im C-Teil keine Zeiger auf lokale Variablen entstehen;
alles, wovon eine Adresse gebraucht wird, ist `static`. Die Bilder (238 KB)
stecken in eigenen Ressourcen, die GEOS auslagern darf.

## Bauen und testen

Gebraucht werden `nasm`, `python3` und Open Watcom (`wcc`, `wlink`); das Watcom
aus `~/pcgeos-1-sdk-v2` wird von selbst gefunden.

```sh
sh build.sh            # DAME.GEO
sh build.sh alles      # dazu Bilder und Symbol neu (numpy, pillow, cairocffi)
sh tests/test.sh       # Emulator-Test (unicorn, pillow), dauert lange
gcc -O2 -w tests/pruefe_regeln.c -o out/pruefe && out/pruefe    # Regeln, Stärken
sh tools/make_release.sh 1.0   # ZIP für ein Release nach out/
```

## Stand

Geprüft in GeoWorks 1.28: unter DOSBox 0.74 mit VGA 640x480, EGA 640x350 und
SVGA 800x600 (16 Farben), in Basebox mit dem 64K-Treiber `BB72_64.GEO`
(1080x607). Start aus dem GeoManager, Maus, Ziehen, Tasten, Menüs, Hilfe, Info,
minimieren, verlassen und fortsetzen, ganze Partien Computer gegen Computer. Im
Emulator-Test stimmen die erlaubten Züge mit einer zweiten Rechnung überein, und
nirgends bleiben Bildreste stehen. Die Töne sind noch nicht angehört.

## Lizenz

Apache-Lizenz 2.0, Copyright 2026 Johannes Möller.
