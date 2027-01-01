# Schritt C: Start der Chip-Firmware bis zur Bereitschaft

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Schrittweise Inbetriebnahme des WLAN-Chips. Heute betreibt ihn die Firmware selbst ([Evidenzregister](../../../docs/evidenz.md), E-080). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16. **Auf dem Board ausgeführt und bestanden: 13 von 13 Prüfungen im ersten und einzigen Lauf.** Lizenz- und SWD-Freigabe galten für diesen einen Lauf und sind verbraucht. Ein weiterer Lauf braucht beide neu.

**Ziel:** Firmware und NVRAM laden, den ARM-Kern des BCM43362 starten und warten, bis sich die Firmware bereit meldet. Danach wird der Chip abgeschaltet.

## Ergebnis `[BEWIESEN]`

8 MHz, 4 Bit, HSI 16 MHz, Polling, nur im RAM. Programm `4a84b5d3…`, gebaut aus Commit `da122d4`. Firmware SHA-256 `bdda2ad3…`, NVRAM SHA-256 `e2fca9d5…`.

| Prüfung | Ergebnis |
|---|---|
| Firmware und NVRAM im RAM des STM32 | beide SHA-256 richtig, vor dem ersten Zugriff auf den Chip |
| Anlauf | Kennung `0x1591A962`, Kartensuche nach 16 ms, Funktion 1 und Grundtakt nach 264 µs |
| Kerne nach dem Reset (IOCTL / RESET) | ARM 0 / 1, RAM 0 / 1 |
| Kerne vor dem Upload | ARM 3 / 1, RAM 1 / 0 |
| Upload der Firmware | einmal, 213 732 Byte, 106 Übertragungen in 71,6 ms, kein Busfehler |
| Zurücklesen der Firmware | 0 falsch, SHA-256 richtig, 210 Übertragungen in 70,3 ms |
| NVRAM und Längenwort | 1 088 Byte ab `0x3BBBC`, 0 falsche Worte, Längenwort `0xFEEF0110` richtig |
| **ARM-Kern nach dem Start und am Ende** | **1 / 0**, läuft. RAM-Kern nicht im Reset |
| **Funktion 2** | nach **240 ms** bereit |
| **Schneller Takt** | beim ersten Nachsehen nach 17 µs bereit |
| Meldung im Postfach | `0x00040008`, Interrupt-Status dabei `0x008200C0` |
| **Erster Rahmen** | 12 Byte, nur Kopf: Nummer 0, **Kanal 1, Guthaben bis 6**. Gelesen nach 5,8 ms |
| Statusadresse der Firmware | RAM-Ende `0x000214EC`, Statuswort `0x00000001`, kein Absturz gemeldet |
| Anfragen an die Firmware | 0. Kein Funk eingeschaltet, kein Join, keine Zugangsdaten |
| Flash | vorher und nachher `5b1c0705…`, 1 MiB byteweise gleich |
| Normale Firmware danach | läuft, alle drei Sensoren `rc=0` |
| Beide Hintergrunddienste auf dem Pi | aktiv, gleiche PIDs, keine Neustarts |

**Zu den Zeiten:**
- Die 240 ms zählen ab dem Warten auf Funktion 2. Seit dem Start des ARM-Kerns sind einige Millisekunden mehr vergangen (Kernprüfung und Textausgabe).
- Die 5,8 ms bis zum ersten Rahmen sind **keine Reaktionszeit des Chips**. Der Interrupt-Status zeigte den Rahmen schon beim ersten Nachsehen (Bit `0x40`). Dazwischen lag fast nur die Textausgabe.

**Folgerung:** Reihenfolge, Registerwerte und Fristen des Startablaufs, die das Programm aus `bcm_drv.c` nachbildet, funktionieren am echten Chip. Das NVRAM von MXCHIP reicht für den Start.

**Hier nicht geprüft:** der Treiber `bcm_drv.c` selbst, Anfragen an die Firmware und Schreiben auf Funktion 2 (danach mit Schritt D belegt). Offen sind Funk, Join, Interrupts, DMA, mehr als 8 MHz, Dauerbetrieb und der Stromverbrauch. `[UNBEKANNT]`: die Bedeutung von `0x00800000` im Interrupt-Status und wie sich die NVRAM-Werte im Funkbetrieb verhalten.

**Dateien:** `schritt_c_lauf1.txt` bleibt außerhalb des Repositories, weil es Dienstnamen und PIDs enthält. Firmware, NVRAM und Flash-Abzüge sind auf Pi und PC gelöscht.

## Was weiter gesperrt ist

- **Weiterer Lauf von C:** neue Lizenz- und SWD-Freigabe. `run.sh` bricht ohne `FREIGABE_C=<SHA-256 des Programms>` **vor** dem ersten OpenOCD-Aufruf ab. Die Variable schützt vor Versehen und ersetzt keine Freigabe.
- **Gate G-B** bleibt für Repository und Auslieferung bestehen.
- **Funkbetrieb:** Der Widerspruch bei den NVRAM-Werten ist geklärt (`NVRAM.md`), die dort genannten offenen Punkte nicht.
- **Treiber auf dem Board und erste Abfragen:** inzwischen mit Schritt D bestanden (`SCHRITT_D.md`), ein weiterer Lauf ist gesperrt. **Funk und Join:** eigener Plan und neue Freigabe.

## Grenzen

- **Ende bei der Bereitschaft.** Das Programm sendet keine Anfrage an die Firmware und schreibt nie auf Funktion 2. Es liest höchstens einen Rahmen.
- **Kein Join, keine Zugangsdaten.** Das Programm enthält keine SSID und kein Kennwort und hat keinen Weg, welche anzunehmen.
- **Funk wird nicht eingeschaltet.** Der Befehl dafür (`UP`) wird nicht gesendet. `[PLAUSIBEL]`, dass die Firmware ohne ihn nicht sendet; gemessen ist das nicht.
- Nur im RAM, ein Upload je Lauf, keine Wiederholung. Keine Interrupts, kein DMA.

## Voraussetzungen für einen weiteren Lauf

| Freigabe | Muss nennen |
|---|---|
| **Lizenz** | die Firmware in diesem lokalen Lauf **auf dem Chip auszuführen** und das NVRAM dafür zu verwenden |
| **SWD** | einen Lauf auf dem AZ3166 mit genau dem Programm unten, Flash nur lesen |

**Strom:** Mit laufender Firmware kann der Chip mehr Strom ziehen als in A und B. Das Board lief im Lauf am USB-Anschluss des Pi ohne Auffälligkeit, gemessen ist der Strom nicht (Gate G-G ist offen).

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

**Die Werte in der Bibliothek sind andere.** Der Widerspruch ist inzwischen aufgelöst: Sie gehören zum Evaluationsboard BCM943362WCD4, nicht zum AZ3166. Die Datei von MXCHIP stimmt mit der für das verbaute Modul EMW3166 überein. Vergleich und Bewertung: `NVRAM.md`.

**Entscheidung:** Schritt C nimmt die Datei von MXCHIP. Sie ist ausdrücklich für das AZ3166 abgelegt, liegt in zwei Repos gleich vor und hat einen Lizenzhinweis. Der spätere Vergleich bestätigt die Wahl. Am Board belegt ist nur, dass die Firmware damit startet und Abfragen beantwortet, nicht der Funkbetrieb.

**Lizenzlage:**
- **NVRAM:** Der Dateikopf nennt Apache 2.0. Dieselben Werte tragen im selben Repo in der Datei für das Modul einen Vermerk gegen Weitergabe `[WIDERSPRUCH]`. Ob MXCHIP alle Werte selbst unter diese Lizenz stellen durfte, ist nicht belegt `[UNBEKANNT]`. Deshalb gilt dieselbe Regel wie für die Firmware: nicht ins Repo, nicht ausliefern, Gate G-B bleibt.
- **Firmware:** Weiterhin kein Lizenztext des Herstellers. Daran ändert der Fund nichts.

**MAC-Adresse:** Das NVRAM enthält eine allgemeine Platzhalter-Adresse, keine Kennung dieses Geräts. Für Schritt C reicht das. Nachtrag aus Schritt D: Die laufende Firmware meldet eine andere, gültige Adresse, nicht diesen Platzhalter.

## Programm

| Punkt | Wert |
|---|---|
| Quelle | `schritt_c.c`, `fw_ram.h`, `fw_start.h` (nach dem Lauf ausgelagert, Abbild unverändert), `ablauf.h`, gemeinsamer SDIO-Teil in `../common/` |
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

**Nur beobachtet, kein Kriterium:** die Meldung der Firmware im Postfach, der erste Rahmen mit dem Sendeguthaben und die Statusadresse am RAM-Ende. Vor dem Lauf war nicht belegt, ob die echte Firmware sie liefert; sie lieferte alle drei. Vom Rahmen erscheinen nur Länge, Nummer, Kanal und Guthaben im Protokoll, nie der Inhalt.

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

Herstellerdateien bereitstellen, **nur nach neuer Lizenzfreigabe**, außerhalb des Repos. Nach dem Lauf löschen:

    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/43362A2_bin.c <extern>/fw.blob
    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/wifi_nvram_image.h <extern>/nv.blob

Ausführen (**nur nach neuer Lizenz- und SWD-Freigabe**):

    sudo env BLOB=<extern>/fw.blob NVRAM=<extern>/nv.blob \
        FREIGABE_C=4a84b5d3590350b8ae5020da1a78da0ebee49d23fbc7ff5966328684fe9e8610 \
        bash tests/board/common/run.sh <Ordner>/schritt_c \
        4a84b5d3590350b8ae5020da1a78da0ebee49d23fbc7ff5966328684fe9e8610 \
        5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 14836 [Dienst ...]

### Genau diese OpenOCD-Aufrufe

Vorab im Trockenlauf mit einer Attrappe aufgezeichnet, im Lauf so verwendet. Jeder Aufruf beginnt mit:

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

Stand vor dem Lauf, soweit nicht anders vermerkt. Danach sind die Messwerte in Simulator und Test übernommen.

| Prüfung | Ergebnis |
|---|---|
| Ablauf gegen den simulierten Chip (`tests/host/test_schritt_c.c`), mit Zufallsbytes statt Firmware und NVRAM | 7999 bestanden, 0 fehlgeschlagen. Mit Sanitizern jede 11. Fehlerstelle: 775 bestanden (beides nach dem Abgleich) |
| In jedem dieser Läufe | 0 Anfragen an die Firmware, 0 Schreibzugriffe auf Funktion 2, Funk aus, höchstens ein Upload |
| Fehlerfälle darin | falsche Firmware oder falsches NVRAM (Chip nicht angefasst), gekipptes Bit in jeder der 109 Übertragungen (kein Start), Busfehler an jeder Stelle nach dem Anlauf, ARM startet nicht, Funktion 2 oder schneller Takt fehlt, kein Rahmen, ungültiger Rahmen, gemeldeter Absturz, laufende Kerne, falscher Chip, keine Karte |
| Absichtlich eingebaute Fehler | 13 von 13 erkannt |
| `run.sh` mit Attrappen | ohne Freigabe, mit Freigabe für B, ohne NVRAM, NVRAM im Repo, falsches NVRAM, falsche Firmware: je 0 OpenOCD-Aufrufe. Mit Freigabe: die vier Aufrufe oben |
| `blob_vorbereiten.py` mit der echten NVRAM-Datei, außerhalb des Repos | Länge und SHA-256 richtig, fremde Quelle und Ziel im Repo abgelehnt. Dateien danach gelöscht |
| Basistest, Schritt A und B | Abbilder unverändert (`9baa6f8c…`, `06f76fb9…`, `dd51233f…`) |

**Grenze:** Vor dem Lauf beruhte der Simulator ab dem Start des ARM-Kerns auf NuttX und Annahmen. Bis zum ersten Rahmen ist er an diese Messung angeglichen, bis zu den ersten drei Antworten an Schritt D. Alles danach bleibt Annahme.
