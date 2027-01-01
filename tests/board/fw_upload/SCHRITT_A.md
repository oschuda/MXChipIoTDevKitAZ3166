# Schritt A: Takt, 2048-Byte-Blöcke und ganzes Chip-RAM

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Schrittweise Inbetriebnahme des WLAN-Chips. Heute betreibt ihn die Firmware selbst ([Evidenzregister](../../../docs/evidenz.md), E-080). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-15. **Auf dem Board ausgeführt und bestanden: 10 von 10 Prüfungen im ersten und einzigen Lauf.** Die Freigabe galt für diesen einen Lauf und ist verbraucht. Ein weiterer Lauf braucht eine neue.

## Ergebnis `[BEWIESEN]`

8 MHz, 4 Bit, HSI 16 MHz, Polling, nur im RAM. Programm `06f76fb9…`, gebaut aus Commit `9ccc9d6`.

| Prüfung | Ergebnis |
|---|---|
| Anlauf | Kennung `0x1591A962`, Kartensuche nach 16 ms, Funktion 1 und Grundtakt beim ersten Nachsehen nach 264 µs |
| A1: 1024 Byte schreiben und lesen, 2, 10, 50, 100 und 500 ms nach Rücknahme der Anforderung | je zweimal, 10 von 10 fehlerfrei, auch wenn der RAM-Zugriff der allererste war. Taktregister immer `0x40` |
| A1: Dauerlauf 1 s ohne Anforderung, mit Pausen von 20 ms | 208 Blöcke zu 2048 Byte geschrieben und gelesen, kein Fehler |
| A2: 2048-Byte-Blöcke | 2 × 50 Runden (mit und ohne Anforderung), kein Fehler. **Schreiben 678 µs, Lesen 636 µs** je Block |
| A3: ganzes Chip-RAM, 245 760 Byte, 5 Muster | mit und ohne Anforderung 0 falsche Worte, auch beim erneuten Lesen nach 1 s Pause |
| Kerne | ARM durchgehend angehalten (3 / 1), nie gestartet. RAM-Kern 1 / 0 |
| Flash | vorher und nachher `5b1c0705…`, 1 MiB byteweise gleich |
| Normale Firmware danach | läuft, alle drei Sensoren `rc=0` |
| Dienste auf dem Pi | aktiv, gleiche PIDs, keine Neustarts |

**Folgerung: Variante 1.** Der Treiber darf die Taktanforderung vor dem Upload zurücknehmen. Der Ablauf in `bcm_drv.c` bleibt unverändert.

**Takt:** Das Taktbit stand auch 500 ms nach der Rücknahme noch. Die frühere Annahme, der Takt ende nach rund 1 ms, ist widerlegt. `[UNBEKANNT]` bleibt, ob er durchläuft oder der Chip ihn bei jedem Zugriff selbst einschaltet. Für den Upload spielt das keine Rolle.

**Hier nicht geprüft:** Firmware-Upload (danach in Schritt B bestanden), Start des ARM-Kerns (danach in Schritt C bestanden), Interrupts während einer Übertragung, DMA, mehr als 8 MHz.

**Protokoll:** `schritt_a_lauf1.txt` bleibt außerhalb des Repositories, weil es Dienstnamen und PIDs enthält.

**Schritt B** lief danach mit eigener Freigabe und ist bestanden: `SCHRITT_B.md`.

## Programm

| Punkt | Wert |
|---|---|
| Quelle | `schritt_a.c`, `ablauf.h`, gemeinsamer SDIO-Teil in `../common/` |
| Größe | 11 276 Byte, nur im RAM ab `0x20000000` |
| Einsprung | `0x20000188` |
| Abbildsumme | `0xA0BB6879`, das Programm meldet sie beim Start |
| **SHA-256 `schritt_a.bin`** | `06f76fb9ca0a01308c57d247f11a646ecec29271f2b14006562d941d6f0d80a5` |
| Compiler | arm-none-eabi-gcc 10.3.1 |
| Herstellerdatei | keine, nur Testmuster |

Der gemeinsame SDIO-Teil stammt unverändert aus dem Basistest. Nach der Auslagerung ergibt der Basistest wieder genau die auf dem Board geprüfte Prüfsumme `9baa6f8c…`.

## Was es tut

1. Chip über PA9 neu starten, Kennung prüfen, 8 MHz und 4 Bit einstellen.
2. Kerne prüfen (beide im Reset), ARM anhalten, RAM-Kern starten. Stimmt ein Wert nicht, endet der Test **ohne** Schreiben ins Chip-RAM.
3. **A1, Takt:** Anforderung zurücknehmen, 2, 10, 50, 100 und 500 ms warten, dann 1024 Byte schreiben und lesen. Jede Wartezeit zweimal: einmal ist der RAM-Zugriff der allererste Zugriff, einmal wird vorher das Taktregister gelesen. Danach 1 s Dauerlauf mit 2048-Byte-Blöcken und Pausen von 20 ms.
4. **A2, Blöcke:** 50 Runden zu 2048 Byte an 50 Stellen, auch am Fensterende. Zurücklesen einmal am Stück und einmal in 2 × 1024 Byte.
5. **A3, ganzes Chip-RAM:** 245 760 Byte mit fünf Mustern (Adresse, Adresse invertiert, `55/AA`, `AA/55`, gestreut). Immer erst alles schreiben, dann alles lesen. Am Ende nach 1 s Pause noch einmal lesen.
6. A2 und A3 laufen mit Taktanforderung und, wenn A1 besteht, ein zweites Mal ohne.
7. Kerne prüfen, PA9 low.

**FIFO-Regel:** `cmd53()` wartet auf 8 freie Worte und schreibt sie ohne Statusabfrage dazwischen. Interrupts sind gesperrt.

## Auswertung

| Ausgabe | Bedeutung |
|---|---|
| `=== ENDE: bestanden 10 nicht bestanden 0` mit `VARIANTE 1` | Bus arbeitet ohne Anforderung. Der Treiberablauf passt |
| `=== ENDE: bestanden 8 nicht bestanden 0` mit `VARIANTE 2` | Mindestens ein Zugriff in A1 scheiterte. Die Zeilen darüber zeigen, welcher. Braucht der Bus die Anforderung wirklich, muss der Treiber sie erst nach dem Upload zurücknehmen |
| alles andere | nicht bestanden |

`VARIANTE 2` zählt nicht als Fehler, weil A1 genau diese Frage klärt. Ein einzelner zufälliger Busfehler führt aber auch dorthin. Deshalb immer die Einzelzeilen ansehen.

## Befehle

Bauen (kein Board-Zugriff):

    sh tests/board/common/build.sh tests/board/fw_upload/schritt_a.c <Ordner>

Ausführen (**nur nach neuer Freigabe**):

    sudo bash tests/board/common/run.sh <Ordner>/schritt_a \
        06f76fb9ca0a01308c57d247f11a646ecec29271f2b14006562d941d6f0d80a5 \
        5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 14836 [Dienst ...]

### Genau diese OpenOCD-Aufrufe

Vorab im Trockenlauf mit einer Attrappe aufgezeichnet, im Lauf so verwendet. Jeder Aufruf beginnt mit:

    openocd -s /usr/share/openocd/scripts -f interface/stlink.cfg -f target/stm32f4x.cfg \
        -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled"

| Nr. | Zweck | Befehle danach |
|---|---|---|
| 1 | Reset und Halt, Flash vorher lesen | `-c init -c "reset halt" -c "reg pc" -c "dump_image <Ordner>/vorher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | SHA-256 der ersten 14 836 Byte = `5b1c0705…`, sonst Abbruch **ohne** Laden |
| 2 | Programm ins RAM laden und starten | `-c init -c "reset halt" -c "load_image <Ordner>/schritt_a.bin 0x20000000 bin" -c "resume 0x20000188" -c shutdown` |
| 3 | Reset und Halt, Flash nachher lesen | `-c init -c "reset halt" -c "dump_image <Ordner>/nachher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | 1 MiB byteweise gleich |
| 4 | zurück in die normale Firmware | `-c init -c "reset run" -c shutdown` |

- Aufruf 4 läuft auch nach einem Abbruch.
- Kein `flash`, `program`, `erase`, `write_image` oder `unlock`.
- Jeder Aufruf hat eine Frist von 300 s.

## Prüfung ohne Board

| Prüfung | Ergebnis |
|---|---|
| Ablauf gegen den simulierten Chip (`tests/host/test_schritt_a.c`) | 682 bestanden, 0 fehlgeschlagen |
| Fehlerfälle darin | gekippte Bits an 7 Stellen, einzelne Busfehler über den ganzen Ablauf nach dem Anlauf, stehendes Fenster, falscher Chip, laufende Kerne, keine Karte: alle gemeldet |
| `run.sh` mit Attrappen | gut, Flash verändert, Test nicht bestanden, falsche Abbildsumme, falscher Basisstand (nichts geladen), falsches Programm (kein OpenOCD-Aufruf): alle richtig |

**Grenze:** Auf dem Host fehlen SDIO-Host, FIFO und echter Takt. Diese Punkte hat erst der Lauf auf dem Board gezeigt.
