# Schritt C: Start der Chip-Firmware bis zur Bereitschaft

Stand: 2026-12-15. **GESPERRT bis zur eigenen Lizenz- und SWD-Freigabe für Schritt C. Programm vorbereitet, auf dem Host geprüft, noch nie auf dem Board gelaufen.**

**Ziel:** Firmware und NVRAM laden, den ARM-Kern des BCM43362 starten und warten, bis sich die Firmware bereit meldet. Danach wird der Chip abgeschaltet.

## Grenzen

- **Ende bei der Bereitschaft.** Das Programm sendet keine Anfrage an die Firmware und schreibt nie auf Funktion 2. Es liest höchstens einen Rahmen.
- **Kein Join, keine Zugangsdaten.** Das Programm enthält keine SSID und kein Kennwort und hat keinen Weg, welche anzunehmen.
- **Funk wird nicht eingeschaltet.** Der Befehl dafür (`UP`) wird nicht gesendet. `[PLAUSIBEL]`, dass die Firmware ohne ihn nicht sendet; gemessen ist das nicht.
- Nur im RAM, ein Upload je Lauf, keine Wiederholung. Keine Interrupts, kein DMA.

## Voraussetzungen für den Lauf

Beide Freigaben müssen ausdrücklich für Schritt C vorliegen. Die Freigaben für A und B sind verbraucht und gelten hier nicht.

| Freigabe | Muss nennen | Stand |
|---|---|---|
| **Lizenz** | die Firmware in diesem lokalen Lauf nicht nur zu laden, sondern **auf dem Chip auszuführen**, und das NVRAM dafür zu verwenden | offen |
| **SWD** | einen Lauf auf dem AZ3166 mit genau dem Programm unten, Flash nur lesen | offen |

- `run.sh` bricht ohne `FREIGABE_C=<SHA-256 des Programms>` **vor** dem ersten OpenOCD-Aufruf ab. Die Variable schützt vor Versehen und ersetzt keine Freigabe.
- Gate G-B bleibt für Repository und Auslieferung bestehen, auch nach einem bestandenen Lauf.
- **Strom:** Mit laufender Firmware kann der Chip mehr Strom ziehen als in A und B. Gemessen ist das nicht (Gate G-G ist offen). Das Board hängt am USB-Anschluss des Pi.

## Dateien des Herstellers

Beide bleiben **strikt außerhalb des Git-Repositories**. Im Repo stehen nur Länge und SHA-256, keine Werte.

| Datei | Länge | SHA-256 |
|---|---|---|
| Firmware | 213 732 Byte | `bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f` |
| NVRAM | 1 066 Byte | `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` |

### Herkunft und Lizenz des NVRAM

Das NVRAM ist eine Liste von Einstellungen für Funkteil, Antennenschalter und Kalibrierung. Geprüft am 2026-12-15:

| Quelle | Stand | Lizenz |
|---|---|---|
| **`MXCHIP/mico-os`**, Commit `9b09de78164940ff3876d2053f8e7dd42ca2b8ba`, `board/AZ3166/wifi_nvram_image.h` | 6 059 Byte, SHA-256 `95754f7f29c3210efd98c7e83dbc0fbf17b8ccc2267e7bd70615abce20a80013` | Dateikopf: Apache 2.0, Copyright MXCHIP 2017. Das Repo hat im Hauptordner keine Lizenzdatei |
| **`microsoft/devkit-sdk`**, Commit `a02676631eb7ca70a71cdd182d47aac0843b069a`, `AZ3166/src/system/az3166-driver/TARGET_AZ3166/wifi_nvram_image.h` | bitgleich | gleicher Dateikopf. Das Repo steht unter MIT |
| Herstellerbibliothek aus `eclipse-threadx/iot-devkit` (`libwiced_sdk_bin.a`, `wwd_resources.c.obj`) | 965 Byte, SHA-256 `613f7e7658394a673de4e5fb97697d6b792c8bb4be59a504fb3199b0edd7f851` | kein Lizenztext, wie bei der Firmware |

**`[WIDERSPRUCH]` Die Werte in der Bibliothek sind andere.** Sie nennen einen anderen Boardtyp und unterscheiden sich bei Sendeleistung, Kalibrierung und Antennenschalter.

**Entscheidung:** Schritt C nimmt die Datei von MXCHIP. Sie ist ausdrücklich für das AZ3166 abgelegt, liegt in zwei Repos gleich vor und hat einen Lizenzhinweis. `[PLAUSIBEL]`, dass sie zu diesem Board passt; am Board ist das nicht belegt. Für den Start ohne Funk ist der Unterschied voraussichtlich ohne Folgen. **Vor dem ersten Funkbetrieb muss er geklärt sein**, weil Sendeleistung und Antenne davon abhängen.

**Lizenzlage:**
- **NVRAM:** Der Dateikopf nennt Apache 2.0. Ob MXCHIP alle Werte selbst unter diese Lizenz stellen durfte, ist nicht belegt `[UNBEKANNT]`. Deshalb gilt dieselbe Regel wie für die Firmware: nicht ins Repo, nicht ausliefern, Gate G-B bleibt.
- **Firmware:** Weiterhin kein Lizenztext des Herstellers. Daran ändert der Fund nichts.

**MAC-Adresse:** Das NVRAM enthält eine allgemeine Platzhalter-Adresse, keine Kennung dieses Geräts. Für Schritt C reicht das. Vor einem Join braucht das Board eine eigene.

## Programm

| Punkt | Wert |
|---|---|
| Quelle | `schritt_c.c`, `fw_ram.h`, `ablauf.h`, gemeinsamer SDIO-Teil in `../common/` |
| Linkerskript | `schritt_c.ld` |
| Größe | 11 524 Byte, nur im RAM ab `0x20000000` |
| Einsprung | `0x20000308` |
| Abbildsumme | `0xE7C96438`, das Programm meldet sie beim Start |
| **SHA-256 `schritt_c.bin`** | `4a84b5d3590350b8ae5020da1a78da0ebee49d23fbc7ff5966328684fe9e8610` |
| Compiler | arm-none-eabi-gcc 10.3.1 |

Speicher im STM32F412: Programm, Variablen und Stack `0x20000000`–`0x20009FFF` (rund 25 KB für den Stack frei), Firmware ab `0x2000A000`, NVRAM ab `0x2003F000`.

## Ablauf

Reihenfolge, Registerwerte und Fristen entsprechen dem Startablauf in `bcm_drv.c`. SDIO wie in B: 8 MHz, 4 Bit, HSI 16 MHz, Polling, `cmd53()` unverändert.

| Nr. | Inhalt | Prüfungen |
|---|---|---|
| 1 | SHA-256 von Firmware und NVRAM im RAM des STM32, **bevor** der Chip angefasst wird | 2 |
| 2 | Chip über PA9 neu starten, Kennung, 8 MHz und 4 Bit, Grundeinstellung, Taktanforderung zurücknehmen (Variante 1) | 2 |
| 3 | Kerne: beide im Reset. ARM anhalten, RAM-Kern starten | 2 |
| 4 | Firmware laden (106 Übertragungen) und zurücklesen. NVRAM ab Chip-Adresse `0x3BBBC` laden (1 088 Byte, mit Nullen aufgefüllt), Längenwort ans RAM-Ende, beides zurücklesen | 2 |
| 5 | **ARM-Kern starten**, Takt- und Resetbit prüfen | 1 |
| 6 | Funktion 2 einschalten, auf Bereitschaft warten (höchstens 3 s). Schnellen Takt anfordern und abwarten (höchstens 2 s). Meldung und ersten Rahmen abholen (höchstens 1 s) | 3 |
| 7 | Beide Kerne laufen noch. Chip über PA9 abschalten | 1 |

**Bereit heißt:** Funktion 2 meldet sich bereit und der schnelle Takt steht. Beides kommt erst, wenn die Firmware läuft.

**Nur beobachtet, kein Kriterium:** die Meldung der Firmware im Postfach, der erste Rahmen mit dem Sendeguthaben und die Statusadresse am RAM-Ende. Ob und wann die echte Firmware sie liefert, ist nicht belegt. Vom Rahmen erscheinen nur Länge, Nummer, Kanal und Guthaben im Protokoll, nie der Inhalt.

## Abbruchregeln

- Der erste Fehler beendet den Test, auch ein einzelner Busfehler. Keine Wiederholung. Einzige Ausnahme ist die reine Zustandsanzeige nach Schritt 6.
- Stimmen Prüfsummen, Kernzustände oder Rücklesen nicht, startet der ARM-Kern **nicht**.
- Jede Wartezeit hat eine Frist.
- Nach jedem Ende, auch nach einem Absturz des Testprogramms, geht PA9 auf low und der Chip ist aus.
- Scheitert Schritt 6, gibt das Programm vorher den Zustand aus, darunter einen gemeldeten Absturz der Chip-Firmware.
- `run.sh` bricht bei falschem Flash-Basisstand ohne Laden ab und setzt das Board am Ende immer in die normale Firmware zurück.
- Ein weiterer Lauf braucht eine neue Freigabe.

## Auswertung

| Ausgabe | Bedeutung |
|---|---|
| `=== ENDE: bestanden 13 nicht bestanden 0` | Firmware läuft und ist bereit |
| dazu `ERSTER RAHMEN` | Der Empfangsweg über Funktion 2 ist ebenfalls belegt |
| dazu `KEIN RAHMEN` | Bereit, aber ohne Sendeguthaben. Der Treiber würde danach auf Guthaben warten. Vor dem nächsten Schritt klären |
| `ABSTURZ GEMELDET` | Die Firmware ist wahrscheinlich abgestürzt, auch wenn alle Prüfungen bestanden sind. Auch das NVRAM als Ursache prüfen |
| alles andere | nicht bestanden. Die letzte `FEHLT`-Zeile nennt den Schritt |

## Befehle

Bauen (kein Board-Zugriff, keine Herstellerdatei nötig):

    sh tests/board/common/build.sh tests/board/fw_upload/schritt_c.c <Ordner> tests/board/fw_upload/schritt_c.ld

Herstellerdateien bereitstellen, **erst nach der Lizenzfreigabe**, außerhalb des Repos. Nach dem Lauf löschen:

    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/43362A2_bin.c <extern>/fw.blob
    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/wifi_nvram_image.h <extern>/nv.blob

Ausführen (**nur nach beiden Freigaben**):

    sudo env BLOB=<extern>/fw.blob NVRAM=<extern>/nv.blob \
        FREIGABE_C=4a84b5d3590350b8ae5020da1a78da0ebee49d23fbc7ff5966328684fe9e8610 \
        bash tests/board/common/run.sh <Ordner>/schritt_c \
        4a84b5d3590350b8ae5020da1a78da0ebee49d23fbc7ff5966328684fe9e8610 \
        5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 14836 [Dienst ...]

### Genau diese OpenOCD-Aufrufe

Im Trockenlauf mit einer Attrappe aufgezeichnet. Jeder Aufruf beginnt mit:

    openocd -s /usr/share/openocd/scripts -f interface/stlink.cfg -f target/stm32f4x.cfg \
        -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled"

| Nr. | Zweck | Befehle danach |
|---|---|---|
| 1 | Reset und Halt, Flash vorher lesen | `-c init -c "reset halt" -c "reg pc" -c "dump_image <Ordner>/vorher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | SHA-256 der ersten 14 836 Byte = `5b1c0705…`, sonst Abbruch **ohne** Laden |
| 2 | Firmware, NVRAM und Programm ins RAM laden, starten | `-c init -c "reset halt" -c "load_image <extern>/fw.blob 0x2000A000 bin" -c "load_image <extern>/nv.blob 0x2003F000 bin" -c "load_image <Ordner>/schritt_c.bin 0x20000000 bin" -c "resume 0x20000308" -c shutdown` |
| 3 | Reset und Halt, Flash nachher lesen | `-c init -c "reset halt" -c "dump_image <Ordner>/nachher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | 1 MiB byteweise gleich |
| 4 | zurück in die normale Firmware | `-c init -c "reset run" -c shutdown` |

Kein `flash`, `program`, `erase`, `write_image` oder `unlock`.

## Prüfung ohne Board

| Prüfung | Ergebnis |
|---|---|
| Ablauf gegen den simulierten Chip (`tests/host/test_schritt_c.c`), mit Zufallsbytes statt Firmware und NVRAM | 5744 bestanden, 0 fehlgeschlagen. Mit Sanitizern jede 11. Fehlerstelle: 566 bestanden |
| In jedem dieser Läufe | 0 Anfragen an die Firmware, 0 Schreibzugriffe auf Funktion 2, Funk aus, höchstens ein Upload |
| Fehlerfälle darin | falsche Firmware oder falsches NVRAM (Chip nicht angefasst), gekipptes Bit in jeder der 109 Übertragungen (kein Start), Busfehler an jeder Stelle nach dem Anlauf, ARM startet nicht, Funktion 2 oder schneller Takt fehlt, kein Rahmen, ungültiger Rahmen, gemeldeter Absturz, laufende Kerne, falscher Chip, keine Karte |
| Absichtlich eingebaute Fehler | 13 von 13 erkannt |
| `run.sh` mit Attrappen | ohne Freigabe, mit Freigabe für B, ohne NVRAM, NVRAM im Repo, falsches NVRAM, falsche Firmware: je 0 OpenOCD-Aufrufe. Mit Freigabe: die vier Aufrufe oben |
| `blob_vorbereiten.py` mit der echten NVRAM-Datei, außerhalb des Repos | Länge und SHA-256 richtig, fremde Quelle und Ziel im Repo abgelehnt. Dateien danach gelöscht |
| Basistest, Schritt A und B | Abbilder unverändert (`9baa6f8c…`, `06f76fb9…`, `dd51233f…`) |

**Wichtigste Grenze:** Ab dem Start des ARM-Kerns beruht der Simulator auf NuttX und Annahmen, nicht auf Messungen. Der Host-Test belegt, dass das Programm richtig reagiert, **nicht**, dass die echte Firmware startet. Der Treiber `bcm_drv.c` läuft auch in Schritt C nicht selbst, das Programm bildet seinen Ablauf nach.
