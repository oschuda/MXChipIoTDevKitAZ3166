# Schritt B: Firmware-Upload und zweimal Zurücklesen

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Schrittweise Inbetriebnahme des WLAN-Chips. Heute betreibt ihn die Firmware selbst ([Evidenzregister](../../../docs/evidenz.md), E-080). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-15. **Auf dem Board ausgeführt und bestanden: 11 von 11 Prüfungen im ersten und einzigen Lauf.** Lizenz- und SWD-Freigabe galten für diesen einen Lauf und sind verbraucht. Ein weiterer Lauf braucht beide neu.

## Ergebnis `[BEWIESEN]`

8 MHz, 4 Bit, HSI 16 MHz, Polling, nur im RAM. Programm `dd51233f…`, gebaut aus Commit `7a5f135`. Chip-Firmware 213 732 Byte, SHA-256 `bdda2ad3…`.

| Prüfung | Ergebnis |
|---|---|
| Firmware im RAM des STM32 | SHA-256 richtig, auf dem STM32 berechnet, vor dem ersten Zugriff auf den Chip |
| Anlauf | Kennung `0x1591A962`, Kartensuche nach 16 ms, Funktion 1 und Grundtakt nach 264 µs |
| Kerne nach dem Reset (IOCTL / RESET) | ARM 0 / 1, RAM 0 / 1 |
| Kerne vor dem Upload und am Ende | ARM 3 / 1, im Reset gehalten und nie gestartet. RAM 1 / 0 |
| Takt, Variante 1 | Anforderung zurückgenommen, Taktregister `0x40` |
| Testmuster | ganzes Chip-RAM, 245 760 Byte, ohne Busfehler belegt |
| **Upload** | einmal, 106 Übertragungen in **71,2 ms**, kein Busfehler |
| **Erstes Zurücklesen** | 213 732 Byte, 0 falsch, SHA-256 richtig, 210 Übertragungen in **70,2 ms** |
| **Zweites Zurücklesen nach 1 s** | 213 732 Byte, 0 falsch, SHA-256 richtig, 210 Übertragungen in **70,2 ms** |
| Bereich hinter der Firmware | 32 000 Byte, Testmuster unverändert |
| Flash | vorher und nachher `5b1c0705…`, 1 MiB byteweise gleich |
| Normale Firmware danach | läuft, alle drei Sensoren `rc=0` |
| Beide Hintergrunddienste auf dem Pi | aktiv, gleiche PIDs, keine Neustarts |

**Folgerung:** Der Upload funktioniert mit der Stückelung und dem Taktverhalten des Treibers. Die Zeiten sind reine Buszeit, ohne Prüfsumme und Vergleich.

**Nicht geprüft:** Der Treiber `bcm_drv.c` selbst lief nicht auf dem Board, das Testprogramm bildet seinen Upload nach. Start der Firmware, NVRAM und Funktion 2 sind danach in Schritt C bestanden (`SCHRITT_C.md`). Offen sind Interrupts, DMA und mehr als 8 MHz.

**Dateien:** `schritt_b_lauf1.txt` bleibt außerhalb des Repositories, weil es Dienstnamen und PIDs enthält. Firmware-Datei und Flash-Abzüge sind auf Pi und PC gelöscht.

## Was weiter gesperrt ist

- **Weiterer Lauf von B:** neue Lizenz- und SWD-Freigabe. `run.sh` bricht ohne `FREIGABE_B=<SHA-256 des Programms>` **vor** dem ersten OpenOCD-Aufruf ab. Die Variable schützt vor Versehen und ersetzt keine Freigabe.
- **Gate G-B** bleibt für Repository und Auslieferung bestehen (`PLAN.md`, Abschnitt 1).

## Programm

| Punkt | Wert |
|---|---|
| Quelle | `schritt_b.c`, `fw_ram.h`, `ablauf.h`, gemeinsamer SDIO-Teil in `../common/` |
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

Vorab hochgerechnet waren rund 71 ms für den Upload und 70 ms je Zurücklesen. Die Messung bestätigt das.

## Befehle

Bauen (kein Board-Zugriff, keine Herstellerdatei nötig):

    sh tests/board/common/build.sh tests/board/fw_upload/schritt_b.c <Ordner> tests/board/fw_upload/schritt_b.ld

Firmware bereitstellen, **nur nach neuer Lizenzfreigabe**. Quelle und Ziel liegen außerhalb des Repos, nach dem Lauf beides löschen:

    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/43362A2_bin.c <extern>/fw.blob

Das Skript prüft SHA-256 von Quelldatei und Inhalt und lehnt Pfade in einem Git-Repository ab. Es lädt nichts herunter.

Ausführen (**nur nach neuer Lizenz- und SWD-Freigabe**):

    sudo env BLOB=<extern>/fw.blob \
        FREIGABE_B=dd51233fbdfe49a60f01bf77af3cb6c09ae2069a74733949eeef8f2e5ea700ff \
        bash tests/board/common/run.sh <Ordner>/schritt_b \
        dd51233fbdfe49a60f01bf77af3cb6c09ae2069a74733949eeef8f2e5ea700ff \
        5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 14836 [Dienst ...]

### Genau diese OpenOCD-Aufrufe

Vorab im Trockenlauf mit einer Attrappe aufgezeichnet, im Lauf so verwendet. Jeder Aufruf beginnt mit:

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

**Grenze:** Auf dem Host fehlen SDIO-Host, FIFO und echter Takt. Diese Punkte hat erst der Lauf auf dem Board gezeigt.
