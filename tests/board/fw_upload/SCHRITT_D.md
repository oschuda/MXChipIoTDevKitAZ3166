# Schritt D: Treiber auf dem Board, drei Kontrollabfragen ohne Funk

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Schrittweise Inbetriebnahme des WLAN-Chips. Heute betreibt ihn die Firmware selbst ([Evidenzregister](../../../docs/evidenz.md), E-080). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16. **Auf dem Board ausgeführt und bestanden: 10 von 10 Prüfungen im ersten und einzigen Lauf.** Lizenz- und SWD-Freigabe galten für diesen einen Lauf und sind verbraucht. Ein weiterer Lauf braucht beide neu.

**Ziel:** Der eigene Treiber `bcm_drv.c` startet den Chip zum ersten Mal selbst und tauscht die ersten drei Anfragen und Antworten mit der Chip-Firmware aus. Danach wird der Chip abgeschaltet.

**Neu gegenüber C:** Der Treiber selbst läuft, nicht ein nachgebildeter Ablauf. Zum ersten Mal wird auf Funktion 2 geschrieben.

## Ergebnis `[BEWIESEN]`

8 MHz, 4 Bit, HSI 16 MHz, Polling, nur im RAM. Programm `127e3ecb…`, gebaut aus Commit `593ae12`, Abbildsumme `0x4F514065` auf dem Board bestätigt. Firmware SHA-256 `bdda2ad3…`, NVRAM SHA-256 `e2fca9d5…`.

| Prüfung | Ergebnis |
|---|---|
| Firmware und NVRAM im RAM des STM32 | beide SHA-256 richtig, vor dem ersten Zugriff auf den Chip |
| **Start durch `bcm_drv.c`** | nach **950 ms** bereit, mit Upload und Zurücklesen der Firmware. Treiberfehler 0 |
| Kartensuche | nach 4 ms, gezählt ab dem Aufruf (der Treiber wartet vorher schon gut 10 ms) |
| **Drei Abfragen** | alle beantwortet, zusammen **6 ms** |
| Version | `wl0: Aug 12 2020 08:18:58 version 5.90.230.38 FWID 01-0` |
| MAC-Adresse | gültig, Herstellerteil `C8:93:46`, **anders als im NVRAM** |
| **Funkzustand** | **0 = aus** |
| Kerne am Ende (IOCTL / RESET) | ARM **1 / 0**, läuft. RAM-Kern nicht im Reset |
| Zähler | 1 Start, 1 Upload, keine Sperre, 3 Abfragen |
| Fehler | 0 Wiederholungen, 0 gesperrte Rahmen, 0 Busfehler, 0 unlesbare Rahmen |
| Status der Firmware | RAM-Ende `0x000214EC`, Statuswort `0x00000001`, kein Absturz gemeldet. Interrupt-Status `0x000200C0` |
| Flash | vorher und nachher `5b1c0705…`, 1 MiB byteweise gleich (`64e0ce95…`) |
| Normale Firmware danach | läuft, alle drei Sensoren `rc=0` |
| Beide Hintergrunddienste auf dem Pi | aktiv, gleiche PIDs, keine Neustarts |

**Was daraus folgt:**
- **Treiber:** Startablauf, Upload, Schreiben auf Funktion 2 und Lesen der Antworten funktionieren am echten Chip.
- **MAC-Adresse:** Der Chip verwendet nicht die Platzhalter-Adresse aus dem NVRAM. `[PLAUSIBEL]`, dass eine eigene im Chip hinterlegt ist.
- **Funk:** Nach Auskunft der Firmware bleibt er ohne `UP` aus. Die Abstrahlung ist nicht gemessen.
- **Zusammengefasste Rahmen (`txglom`):** traten bei diesen drei Antworten nicht auf.

**Zu den Zeiten:**
- Die 950 ms gelten für dieses Testprogramm: Kopieren und Vergleichen Byte für Byte bei 16 MHz, dazu 100 µs Pause je Schritt. Wie sie sich verteilen, ist nicht gemessen. Aus Schritt C sind 240 ms bis zur Bereitschaft von Funktion 2 und rund 142 ms reine Buszeit bekannt.
- Die 6 ms sind die Summe für alle drei Abfragen einschließlich Rechenzeit, **nicht** die Antwortzeit des Chips. Die ist kürzer: Jede Antwort lag schon beim ersten Nachsehen bereit, sonst hätte der Treiber 100 ms bis zum nächsten Versuch gewartet.

**Nicht geprüft:** Einstellungen an der Firmware, Ereignisse, Funk, Join, Interrupts, DMA, mehr als 8 MHz, Dauerbetrieb, Stromverbrauch. Auch die Startmeldung der Firmware hat der Treiber in diesem Lauf nicht quittiert, weil er vorher fertig war; das Quittieren ist nur durch Schritt C belegt.

**Datei:** `schritt_d_lauf1.txt` bleibt außerhalb des Repositories, weil es Dienstnamen und PIDs enthält. Firmware, NVRAM und Flash-Abzüge sind auf Pi und PC gelöscht.

## Was weiter gesperrt ist

- **Weiterer Lauf von D:** neue Lizenz- und SWD-Freigabe. `run.sh` bricht ohne `FREIGABE_D=<SHA-256 des Programms>` **vor** dem ersten OpenOCD-Aufruf ab. Die Variable schützt vor Versehen und ersetzt keine Freigabe.
- **Gate G-B** bleibt für Repository und Auslieferung bestehen.
- **Funkbetrieb:** Der Widerspruch bei den NVRAM-Werten ist nach dem Lauf geklärt worden (`NVRAM.md`). Ländereinstellung und Begrenzung der Sendeleistung sind im Treiber seitdem gelöst, aber nur auf dem Host geprüft. Die übrigen dort genannten offenen Punkte sind vorher zu lösen.
- **Grundeinstellungen, Funk, Suche nach Netzen, Join:** eigener Plan und neue Freigabe.

## Warum der Treiber einen Abfragemodus braucht

Im normalen Betrieb sendet `bcm_drv.c` nach dem Start von selbst seine Grundeinstellungen. Darunter ist der Befehl `UP`, der **den Funk einschaltet**. Unverändert wäre der Treiber für diesen Schritt also nicht zulässig.

Deshalb gibt es zwei voneinander unabhängige Sperren:

| Sperre | Wirkung |
|---|---|
| **Abfragemodus im Treiber** (`cfg.probe = 1`) | Nach dem Start sendet der Treiber nur die drei Abfragen unten. Keine Einstellung, kein `UP`. Jeder Join wird abgelehnt |
| **Prüfung vor dem Bus** (`query_ok()` im Testprogramm) | Liest jeden Rahmen für Funktion 2 vor dem Senden. Durch kommen nur Lesebefehle auf dem Steuerkanal, und davon nur diese drei. Alles andere geht nicht auf den Bus und beendet den Lauf. Höchstens 6 Rahmen je Lauf |

Im Host-Test läuft der Treiber auch **ohne** Abfragemodus hinter der zweiten Sperre: Nichts erreicht die Firmware, der Funk bleibt aus.

Ohne den Schalter arbeitet der Treiber wie bisher.

## Kontrollabfragen

| Nr. | Abfrage | Befehl | Bestanden, wenn |
|---|---|---|---|
| 1 | Version der Chip-Firmware | `ver` lesen (262) | mindestens 4 lesbare Zeichen |
| 2 | MAC-Adresse | `cur_etheraddr` lesen (262) | 6 Byte, nicht null, keine Gruppenadresse |
| 3 | Ist der Funk an? | Funkzustand lesen (162) | Antwort **0 = aus** |

- Alle drei lesen nur. Befehlsnummern und Namen sind mit NuttX abgeglichen (nur gelesen, ADR-08 Regel 4).
- **MAC-Adresse:** Im Protokoll stehen nur die ersten drei Byte (Herstellerteil) und ob sie dem NVRAM-Eintrag gleicht. Die volle Adresse wäre eine Gerätekennung.
- Abfrage 3 prüft, ob die Firmware ohne `UP` den Funk wirklich nicht einschaltet. Sie gibt die Auskunft der Firmware wieder, keine Messung der Abstrahlung.

## Grenzen

- **Kein Funk, kein Join, keine Zugangsdaten.** Das Programm enthält keine SSID und kein Kennwort und hat keinen Weg, welche anzunehmen.
- Nur im RAM, ein Start und ein Upload je Lauf, keine Wiederholung des Starts. Keine Interrupts, kein DMA, 8 MHz.
- Der Treiber liest die Firmware nach dem Upload zurück, das **NVRAM nicht**. Seine Übertragung war in Schritt C fehlerfrei.
- `b_enumerate()` (Kartensuche) wartet im Testprogramm. Ob der Treiber im Betrieb nie blockiert, zeigt der Lauf deshalb nicht.

### Risiken vor dem Lauf und ihr Stand

| Punkt | Stand |
|---|---|
| Antworten der echten Firmware | für die drei Abfragen geklärt. Für alle anderen Befehle `[UNBEKANNT]` |
| Zusammengefasste Rahmen (`txglom`) | Der Treiber schaltet sie im normalen Betrieb ab, im Abfragemodus nicht. Im Lauf kamen keine vor |
| Stromaufnahme | weiter nicht gemessen, Gate G-G ist offen. Das Board lief am USB-Anschluss des Pi ohne Auffälligkeit |

## Voraussetzungen für einen weiteren Lauf

| Freigabe | Muss nennen |
|---|---|
| **Lizenz** | die Firmware in diesem lokalen Lauf **auf dem Chip auszuführen**, das NVRAM dafür zu verwenden und die **drei Leseabfragen** zu senden |
| **SWD** | einen Lauf auf dem AZ3166 mit genau dem Programm unten, Flash nur lesen |

Textvorschlag: `PLAN.md`, Abschnitt 9.

## Dateien des Herstellers

Dieselben wie in Schritt C, **strikt außerhalb des Git-Repositories**. Im Repo stehen nur Länge und SHA-256, keine Werte. Herkunft und Lizenzlage: `SCHRITT_C.md`.

| Datei | Länge | SHA-256 |
|---|---|---|
| Firmware | 213 732 Byte | `bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f` |
| NVRAM | 1 066 Byte | `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` |

## Programm

| Punkt | Wert |
|---|---|
| Quelle | `schritt_d.c`, `fw_ram.h`, `fw_start.h`, `ablauf.h`, gemeinsamer SDIO-Teil in `../common/`, Treiber `firmware/drivers/bcm43362/` (`bcm_drv.c`, `bcm_frame.c`) |
| Linkerskript | `schritt_d.ld` |
| Größe | 16 260 Byte, nur im RAM ab `0x20000000` |
| Einsprung | `0x2000049C` |
| Abbildsumme | `0x4F514065`, das Programm meldet sie beim Start |
| **SHA-256 `schritt_d.bin`** | `127e3ecbd847f3c630e618a9a60395a5d5407a6af4ae9351c32d0fff31a1535b` |
| Compiler | arm-none-eabi-gcc 10.3.1 |

**Nur für den Treiberstand des Laufs:** Die Prüfsumme gilt für die Commits `593ae12` bis `64ef0b7`. Seitdem ist der Treiber `bcm_drv.c` geändert (Ländercode und Sendeleistung vor `UP`). Ein neuer Bau ergibt deshalb eine andere Prüfsumme. Der Ablauf im Abfragemodus ist auf dem Host unverändert. Ein weiterer Lauf bräuchte ohnehin eine neue Freigabe mit neuer Prüfsumme.

Speicher im STM32F412 wie in C: Programm, Variablen und Stack `0x20000000`–`0x20009FFF` (rund 18 KB für den Stack frei), Firmware ab `0x2000A000`, NVRAM ab `0x2003F000`.

**Jede Änderung am Treiber ändert dieses Abbild.** Für einen Lauf deshalb aus dem freigegebenen Commit bauen und die Prüfsumme vergleichen.

## Ablauf

SDIO wie in C: 8 MHz, 4 Bit, HSI 16 MHz, Polling, `cmd53()` unverändert.

| Nr. | Inhalt | Prüfungen |
|---|---|---|
| 1 | SHA-256 von Firmware und NVRAM im RAM des STM32, **bevor** der Chip angefasst wird | 2 |
| 2 | Der Treiber startet den Chip: PA9, Kartensuche, Kennung, Kerne, Upload mit Zurücklesen, NVRAM, Start des ARM-Kerns, Funktion 2, schneller Takt | 1 |
| 3 | Drei Kontrollabfragen nacheinander. Danach Version, MAC-Adresse und Funkzustand bewerten, beide Kerne prüfen | 5 |
| 4 | Zustand anzeigen, Chip über PA9 abschalten. Zähler bewerten: ein Start, ein Upload, keine Sperre; nur erlaubte Abfragen, kein Busfehler, kein unlesbarer Rahmen | 2 |

**Fristen:** je Abfrage eine Wiederholung nach 1 s und Abbruch nach 3 s (Treiber). Zusätzlich höchstens 15 s für den Start und 12 s für die Abfragen (Testprogramm).

## Abbruchregeln

- Der erste Fehler beendet den Test, auch ein einzelner Busfehler. Einzige Ausnahmen: die eine Wiederholung einer unbeantworteten Abfrage und die reine Zustandsanzeige vor dem Abschalten.
- Falsche Prüfsumme von Firmware oder NVRAM: Der Chip wird nicht angefasst.
- Scheitert der Start, geht **keine** Abfrage hinaus. Ein zweites Einschalten lehnt das Programm ab.
- Will der Treiber etwas anderes als die drei Abfragen senden: nicht auf den Bus, Abbruch, Ausgabe `GESPERRT`.
- Meldet die Firmware „Funk an“: nicht bestanden, Chip sofort aus.
- Jede Wartezeit hat eine Frist.
- Nach jedem Ende, auch nach einem Absturz des Testprogramms, geht PA9 auf low und der Chip ist aus.
- `run.sh` bricht bei falschem Flash-Basisstand ohne Laden ab und setzt das Board am Ende immer in die normale Firmware zurück.
- Ein weiterer Lauf braucht eine neue Freigabe.

## Auswertung

| Ausgabe | Bedeutung |
|---|---|
| `=== ENDE: bestanden 10 nicht bestanden 0` | Der Treiber startet den Chip, Anfragen und Antworten funktionieren, der Funk ist aus |
| `davon wiederholt` größer 0 | Bestanden, aber eine Antwort kam nicht innerhalb von 1 s. Vor dem nächsten Schritt klären |
| `unlesbare Rahmen` größer 0 | Nicht bestanden. Zuerst zusammengefasste Rahmen (`txglom`) als Ursache prüfen |
| `FEHLT Funk ist aus` | Annahme „ohne `UP` kein Funk“ ist widerlegt. Keine weiteren Läufe mit gestarteter Firmware, bis das geklärt ist |
| `FEHLT Firmware geladen, geprueft und bereit` | Zeile `Treiber: Zustand … Fehler … Startschritt …` nennt die Stelle (`bcm_err_t` in `bcm_drv.h`) |
| `ABSTURZ GEMELDET` | Die Chip-Firmware ist wahrscheinlich abgestürzt, auch wenn alle Prüfungen bestanden sind |
| `GESPERRT` | Fehler im Treiber oder Programm. Nichts Unerlaubtes ging hinaus |

## Befehle

Bauen (kein Board-Zugriff, keine Herstellerdatei nötig). Auf einem anderen Rechner werden `tests/board` **und** `firmware/drivers` gebraucht:

    sh tests/board/common/build.sh tests/board/fw_upload/schritt_d.c <Ordner> tests/board/fw_upload/schritt_d.ld

Herstellerdateien bereitstellen, **nur nach neuer Lizenzfreigabe**, außerhalb des Repos. Nach dem Lauf löschen:

    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/43362A2_bin.c <extern>/fw.blob
    python3 tests/board/fw_upload/blob_vorbereiten.py <extern>/wifi_nvram_image.h <extern>/nv.blob

Ausführen (**nur nach neuer Lizenz- und SWD-Freigabe**):

    sudo env BLOB=<extern>/fw.blob NVRAM=<extern>/nv.blob \
        FREIGABE_D=127e3ecbd847f3c630e618a9a60395a5d5407a6af4ae9351c32d0fff31a1535b \
        bash tests/board/common/run.sh <Ordner>/schritt_d \
        127e3ecbd847f3c630e618a9a60395a5d5407a6af4ae9351c32d0fff31a1535b \
        5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 14836 [Dienst ...]

### Genau diese OpenOCD-Aufrufe

Vorab im Trockenlauf mit einer Attrappe aufgezeichnet, im Lauf so verwendet. Bis auf Programmname und Einsprung dieselben wie in Schritt C. Jeder Aufruf beginnt mit:

    openocd -s /usr/share/openocd/scripts -f interface/stlink.cfg -f target/stm32f4x.cfg \
        -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled"

| Nr. | Zweck | Befehle danach |
|---|---|---|
| 1 | Reset und Halt, Flash vorher lesen | `-c init -c "reset halt" -c "reg pc" -c "dump_image <Ordner>/vorher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | SHA-256 der ersten 14 836 Byte = `5b1c0705…`, sonst Abbruch **ohne** Laden |
| 2 | Firmware, NVRAM und Programm ins RAM laden, starten | `-c init -c "reset halt" -c "load_image <extern>/fw.blob 0x2000A000 bin" -c "load_image <extern>/nv.blob 0x2003F000 bin" -c "load_image <Ordner>/schritt_d.bin 0x20000000 bin" -c "resume 0x2000049c" -c shutdown` |
| 3 | Reset und Halt, Flash nachher lesen | `-c init -c "reset halt" -c "dump_image <Ordner>/nachher.bin 0x08000000 0x100000" -c shutdown` |
| – | Prüfung auf dem Pi | 1 MiB byteweise gleich |
| 4 | zurück in die normale Firmware | `-c init -c "reset run" -c shutdown` |

Kein `flash`, `program`, `erase`, `write_image` oder `unlock`.

## Prüfung ohne Board

Stand vor dem Lauf, soweit nicht anders vermerkt. Danach sind die Messwerte in Simulator und Test übernommen.

| Prüfung | Ergebnis |
|---|---|
| Ablauf mit dem echten Treiber gegen den simulierten Chip (`tests/host/test_schritt_d.c`), mit Zufallsbytes statt Firmware und NVRAM | 3058 bestanden, 0 fehlgeschlagen (jede 3. Fehlerstelle). Mit Sanitizern jede 23.: 799 bestanden (beides nach dem Abgleich) |
| **Nachbildung des Board-Laufs** (nach dem Lauf ergänzt) | Ausgabe ab `[2]` zeilengleich mit dem Protokoll, 950 ms und 6 ms getroffen. Die Rechenzeit des STM32 ist dafür passend gewählt |
| In jedem dieser Läufe | nur die drei Lesebefehle, höchstens 6, kein Datenrahmen, Funk nie eingeschaltet, höchstens ein Start und ein Upload, Chip am Ende aus |
| Fehlerfälle darin | falsche Firmware oder falsches NVRAM, acht Startfehler, gekippte Bits im Upload, Busfehler über den ganzen Ablauf verteilt, verlorene Antworten, stummer Chip, Funk schon an, ungültige MAC-Adresse |
| Zweite Sperre einzeln | 300 Befehlsnummern, lesend und schreibend, dazu fremde und ähnliche Namen, Datenkanal und verkürzte Rahmen |
| Abfragemodus im Treibertest (S24, S25) | enthalten in `bcm_drv: 3541 bestanden` (nach dem Abgleich) |
| Absichtlich eingebaute Fehler | 14 von 14 von mindestens einem Test erkannt (sechs im Treiber, acht im Testprogramm). Drei der Treiberfehler findet nur der Treibertest S24, weil das Testprogramm sie nicht auslösen kann |
| `run.sh` mit Attrappen | ohne Freigabe, mit Freigabe für C, ohne NVRAM, NVRAM im Repo, falsches NVRAM, falsche Firmware: je 0 OpenOCD-Aufrufe. Mit Freigabe: die vier Aufrufe oben |
| Basistest, Schritt A, B und C | Abbilder unverändert (`9baa6f8c…`, `06f76fb9…`, `dd51233f…`, `4a84b5d3…`) |

**Grenze:** Der Simulator folgt den Messungen aus Schritt A bis D bis zu den Antworten auf die drei Abfragen. Einstellungen, Ereignisse und Join bleiben Annahme.
