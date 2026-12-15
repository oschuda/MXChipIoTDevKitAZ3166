# Schritt B: Firmware-Upload und zweimal Zurücklesen

Stand: 2026-12-15. **GESPERRT bis zur Lizenz- und SWD-Freigabe. Programm vorbereitet, auf dem Host geprüft, noch nie auf dem Board gelaufen.**

## Sperre

Vor dem Lauf müssen **beide** Freigaben ausdrücklich vorliegen:

| Freigabe | Stand |
|---|---|
| **Lizenz:** Verwendung der Chip-Firmware in genau diesem lokalen Lauf | offen |
| **SWD:** ein Lauf auf dem AZ3166 mit genau dem Programm unten | offen |

- `run.sh` bricht ohne `FREIGABE_B=<SHA-256 des Programms>` ab, **vor** dem ersten OpenOCD-Aufruf. Die Variable erst setzen, wenn beide Freigaben erteilt sind. Sie schützt vor Versehen und ersetzt keine Freigabe.
- Gate G-B bleibt für Repository und Auslieferung bestehen, auch nach einem bestandenen Lauf (`PLAN.md`, Abschnitt 1).

## Programm

| Punkt | Wert |
|---|---|
| Quelle | `schritt_b.c`, `ablauf.h`, gemeinsamer SDIO-Teil in `../common/` |
| Linkerskript | `schritt_b.ld` |
| Größe | 8 760 Byte, dazu 4 128 Byte Variablen |
| Einsprung | `0x200003F4` |
| Abbildsumme | `0xB1BBAD4A`, das Programm meldet sie beim Start |
| **SHA-256 `schritt_b.bin`** | `dd51233fbdfe49a60f01bf77af3cb6c09ae2069a74733949eeef8f2e5ea700ff` |
| Compiler | arm-none-eabi-gcc 10.3.1 |
| Chip-Firmware | **nicht enthalten**, nur ihr SHA-256 als Sollwert |

### Speicher im STM32F412

| Bereich | Adresse |
|---|---|
| Programm und Variablen | `0x20000000`–`0x20003257` |
| frei für den Stack | 27 048 Byte, abwärts ab `0x2000A000` |
| Chip-Firmware, 213 732 Byte | `0x2000A000`–`0x2003E2E3` |
| ungenutzt | 7 452 Byte |

Das Linkerskript bricht den Bau ab, wenn weniger als 8 KB Stack bleiben, die Firmware nicht passt oder Bereiche sich überschneiden.

## Was es tut

Der erste Fehler beendet den Test. Keine Wiederholung, höchstens ein Upload je Lauf.

1. SHA-256 der Firmware im RAM des STM32 bilden und vergleichen. Stimmt er nicht, bleibt der Chip stromlos im Reset.
2. Chip über PA9 neu starten, Kennung 43362 prüfen, 8 MHz und 4 Bit einstellen.
3. Kerne prüfen (beide im Reset), ARM anhalten, RAM-Kern starten. Erwartet: ARM 3 / 1, RAM 1 / 0, sonst kein Schreiben ins Chip-RAM.
4. Taktanforderung zurücknehmen (**Variante 1**, wie im Treiber). Ganzes Chip-RAM mit einem Testmuster belegen. So kann alter Inhalt keinen gelungenen Upload vortäuschen.
5. **Upload** ab Chip-Adresse 0: 104 × 2048 Byte, 704 Byte, 36 Byte mit Nullen auf 64 aufgefüllt. 106 Übertragungen, 213 760 Byte, 7 Fenster.
6. **Erstes Zurücklesen:** 210 Übertragungen zu höchstens 1024 Byte. Jedes Byte vergleichen, auch die Auffüllung, dazu SHA-256 über die gelesenen 213 732 Byte.
7. 1 s warten, **zweites Zurücklesen** mit derselben Prüfung.
8. Die 32 000 Byte hinter der Firmware müssen noch das Testmuster zeigen. Kerne: ARM 3 / 1, RAM 1 / 0. PA9 low.

Der ARM-Kern startet nie. Kein NVRAM, keine Funktion 2, kein Funk.

**FIFO-Regel bei 16 MHz:** Upload und Lesen nutzen das unveränderte `cmd53()` aus Schritt A. Es überträgt 8 Worte am Stück ohne Statusabfrage dazwischen. Interrupts sind gesperrt.

**Ausgabe:** nur Adressen, Anzahlen, Zeiten, Fehlercodes und Prüfsummen, nie Inhalt der Firmware.

## Auswertung

| Ausgabe | Bedeutung |
|---|---|
| `=== ENDE: bestanden 11 nicht bestanden 0` | bestanden |
| alles andere | nicht bestanden. Die letzte `FEHLT`-Zeile nennt den Schritt, die Zeile darüber Adresse und Fehlercode oder Zahl der Abweichungen |

Erwartet, hochgerechnet aus Schritt A und dem Basistest: Upload rund 71 ms, jedes Zurücklesen rund 70 ms reine Buszeit. Prüfsummen und Vergleich kommen dazu, ihre Dauer ist nicht gemessen.

## Befehle

Bauen (kein Board-Zugriff, keine Herstellerdatei nötig):

    sh tests/board/common/build.sh tests/board/fw_upload/schritt_b.c <Ordner> tests/board/fw_upload/schritt_b.ld

Firmware bereitstellen, **erst nach der Lizenzfreigabe**. Quelle und Ziel liegen außerhalb des Repos, nach dem Lauf beides löschen:

    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/43362A2_bin.c <extern>/fw.blob

Das Skript prüft SHA-256 von Quelldatei und Inhalt und lehnt Pfade in einem Git-Repository ab. Es lädt nichts herunter.

Ausführen (**nur nach beiden Freigaben**):

    sudo env BLOB=<extern>/fw.blob \
        FREIGABE_B=dd51233fbdfe49a60f01bf77af3cb6c09ae2069a74733949eeef8f2e5ea700ff \
        bash tests/board/common/run.sh <Ordner>/schritt_b \
        dd51233fbdfe49a60f01bf77af3cb6c09ae2069a74733949eeef8f2e5ea700ff \
        5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 14836 [Dienst ...]

### Genau diese OpenOCD-Aufrufe

Im Trockenlauf mit einer Attrappe aufgezeichnet. Jeder Aufruf beginnt mit:

    openocd -s /usr/share/openocd/scripts -f interface/stlink.cfg -f target/stm32f4x.cfg \
        -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled"

| Nr. | Zweck | Befehle danach |
|---|---|---|
| 1 | Reset und Halt, Flash vorher lesen | `-c init -c "reset halt" -c "reg pc" -c "dump_image <Ordner>/vorher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | SHA-256 der ersten 14 836 Byte = `5b1c0705…`, sonst Abbruch **ohne** Laden |
| 2 | Firmware und Programm ins RAM laden, starten | `-c init -c "reset halt" -c "load_image <extern>/fw.blob 0x2000A000 bin" -c "load_image <Ordner>/schritt_b.bin 0x20000000 bin" -c "resume 0x200003f4" -c shutdown` |
| 3 | Reset und Halt, Flash nachher lesen | `-c init -c "reset halt" -c "dump_image <Ordner>/nachher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | 1 MiB byteweise gleich |
| 4 | zurück in die normale Firmware | `-c init -c "reset run" -c shutdown` |

- Aufruf 4 läuft auch nach einem Abbruch, sobald Aufruf 1 begonnen hat.
- Kein `flash`, `program`, `erase`, `write_image` oder `unlock`.
- Der Reset beendet während des Tests die normale Firmware, wie bei Schritt A.

## Prüfung ohne Board

| Prüfung | Ergebnis |
|---|---|
| Ablauf gegen den simulierten Chip (`tests/host/test_schritt_b.c`), mit 213 732 Zufallsbytes statt der Firmware | 2460 bestanden, 0 fehlgeschlagen. Mit Sanitizern jede 11. Fehlerstelle: 242 bestanden |
| Fehlerfälle darin | gekipptes Bit in jeder der 106 Upload-Übertragungen und in jedem Lesezugriff, Busfehler an jeder Stelle nach dem Anlauf (sofortiges Ende), falsche Datei (Chip nicht angefasst), stehendes Fenster, laufende Kerne, falscher Chip, keine Karte, endender Takt, zweiter Upload |
| Absichtlich eingebaute Fehler | 12 Varianten. 10 erkannt. Bytevergleich und Prüfsumme einzeln entfernt fallen nicht auf, weil sie sich gegenseitig absichern; beide zusammen entfernt wird erkannt |
| SHA-256 | zwei Prüfwerte aus FIPS 180 |
| `run.sh` mit Attrappen | ohne Freigabe, falsche Freigabe, ohne Datei, Datei im Repo, falsche Datei: je 0 OpenOCD-Aufrufe. Mit Freigabe: die vier Aufrufe oben |
| `blob_vorbereiten.py` mit der echten Datei, außerhalb des Repos | Länge und SHA-256 `bdda2ad3…` richtig. Veränderte Quelle und Ziel im Repo abgelehnt. Dateien danach gelöscht |
| Schritt A und Basistest | Abbilder unverändert (`06f76fb9…`, `9baa6f8c…`) |

**Grenze:** Auf dem Host fehlen SDIO-Host, FIFO und echter Takt. Die SHA-256-Rechnung lief noch nicht auf dem STM32. Das zeigt erst der Lauf auf dem Board.
