# Plan: Firmware-Upload in den BCM43362 (Stufe 3, Schritt 2)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Die Schritte A bis D sind am Board gelaufen, E und F durch den Netzbetrieb der Firmware überholt ([Evidenzregister](../../../docs/evidenz.md), E-080 und E-090). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16. **Schritt A (`SCHRITT_A.md`), Schritt B (`SCHRITT_B.md`), Schritt C (`SCHRITT_C.md`, Start der Firmware) und Schritt D (`SCHRITT_D.md`, Treiber mit drei Leseabfragen ohne Funk) sind auf dem Board bestanden, je in einem Lauf. Alle Freigaben dafür sind verbraucht. Der erste Funktest (`SCHRITT_E.md`) ist auf dem Host abgeschlossen. Ebenso Schritt F (`SCHRITT_F.md`, ein WLAN-Join). Beide Board-Läufe sind zurückgestellt, nicht freigegeben und nicht ausgeführt. Die Meilensteine M1 bis M4 sind auf dem Host erledigt (Abschnitt 8). Gesamtstand: `HOST_ABSCHLUSS.md` im Hauptordner.**

**Ziel:** Die Chip-Firmware (213 732 Byte) einmal in das RAM des BCM43362 laden und vollständig zurücklesen. Der ARM-Kern des Chips bleibt dabei im Reset. Schritt C startet danach die Firmware, bis sie sich bereit meldet. Schritt D lässt den Treiber selbst laufen und stellt drei Leseabfragen.

**Nicht enthalten:** Einstellungen an der Firmware, Interrupts, DMA, Funk, WLAN-Join, MQTT. NVRAM, Start und Funktion 2 gehören nur zu Schritt C und D, Anfragen nur zu D (drei Lesebefehle).

Grundlage: Basistest `../sdio_basis/README.md`, Treiber `firmware/drivers/bcm43362/bcm_drv.c`, Simulator `../../host/chip_sim/README.md`.

## 1. Sperren vor der Ausführung

| Punkt | Stand | Was fehlt |
|---|---|---|
| **Board-Zugriff (SWD)** | derzeit keine Freigabe | Eigene Freigabe **vor jedem** Zugriff, mit Umfang und Ziel. Die Freigaben für den Basistest, Schritt A, B, C und D sind verbraucht |
| **Gate G-B, Lizenz** | **offen** für Repository und Auslieferung. Für je einen Lauf von B, C und D erteilt und verbraucht | Für `wiced_sdk` gibt es keinen Lizenztext des Herstellers; das Quell-Repo selbst steht unter MIT. Herkunft, Version und SHA-256 sind belegt. Reichweite siehe unten |
| **Einzelfreigabe nach ADR-08 Regel 5** | erteilt, für Schritt B ergänzt | `docs/phase2-vorbereitung.md` 2.61 A deckt die Verwendung außerhalb des Repos, aber keinen Betrieb, keine Weitergabe, kein SWD und kein Flash. Den lokalen Test in Schritt B hat der Nutzer am 2026-12-15 zusätzlich abgedeckt |
| **D7 / `EDGE_WLAN_ENABLE`** | gesperrt | Bleibt gesperrt. Das Testprogramm ist eigenständig und ändert daran nichts |

Schritt A (Abschnitt 4) kommt ohne Herstellerdatei aus.

### Reichweite von Gate G-B (Entscheidung des Nutzers, 2026-12-15)

| Vorgang | Stand |
|---|---|
| **Schritt B:** Firmware flüchtig ins RAM laden, zweimal zurücklesen, ARM-Kern nicht starten. Lokal, ohne Veröffentlichung und ohne Weitergabe | für einen Lauf **freigegeben und ausgeführt**. Ein weiterer Lauf braucht Lizenz- **und** SWD-Freigabe neu |
| **Schritt C:** Firmware und NVRAM laden und die Firmware auf dem Chip **ausführen**, ohne Join | für einen Lauf **freigegeben und ausgeführt**. Ein weiterer Lauf braucht Lizenz- **und** SWD-Freigabe neu |
| **Schritt D:** wie C, dazu drei Leseabfragen an die laufende Firmware, ohne Funk und ohne Join | für einen Lauf **freigegeben und ausgeführt**. Ein weiterer Lauf braucht Lizenz- **und** SWD-Freigabe neu |
| **Schritt E:** Firmware mit eingeschaltetem Funk ausführen, passive Suche bei höchstens 3 dBm, ohne Join | **nicht freigegeben**. Vorbereitet, siehe `SCHRITT_E.md`. Board-Lauf zurückgestellt. Braucht eigene Lizenz- **und** SWD-Freigabe |
| **Schritt F:** wie E, dazu eine Anmeldung am eigenen WLAN mit begrenzter Leistung | **nicht freigegeben**. Vorbereitet, siehe `SCHRITT_F.md`. Erst nach Auswertung von E. Braucht eigene Lizenz- **und** SWD-Freigabe |
| Firmware oder Teile davon ins Repository aufnehmen, auch als Array, Archiv oder Testdatei | **blockiert durch G-B** |
| Firmware ausliefern: Abbild, Release, Update oder Gerät mit enthaltener Chip-Firmware | **blockiert durch G-B** |

- Die Firmware-Datei bleibt **strikt außerhalb des Git-Repositories**.
- G-B bleibt für Aufnahme und Auslieferung ein zwingender Blocker, bis der Lizenztext des Herstellers vorliegt. Die bestandenen Schritte B, C und D ändern daran nichts.
- Die Entscheidung ersetzt **nicht** die SWD-Freigabe für den Lauf.

## 2. Herstellerdatei

- **Quelle:** `eclipse-threadx/iot-devkit`, Commit `4d8a667098ad…`, `binary_build/src/43362A2_bin.c`.
- **Prüfung:** SHA-256 der C-Datei `68cebdc6…`, der 213 732 Array-Bytes `bdda2ad3…`. Beide Werte vollständig abgleichen, bei Abweichung abbrechen.
- **NVRAM (nur Schritt C und D):** eigene Datei von MXCHIP, 1 066 Byte, SHA-256 `e2fca9d5…`. Herkunft, Lizenz und Vergleich mit den Werten in der Herstellerbibliothek: `NVRAM.md`. Es gelten dieselben Regeln wie für die Firmware. Die Werte der Bibliothek gehören zu einem Evaluationsboard und dürfen auf dem AZ3166 **nicht** für Funk verwendet werden.
- **Ort:** nur in einem Ordner außerhalb von Repo und Build-Baum (`EDGE_WLAN_PORT_DIR`), auf dem Pi nur temporär. Danach löschen.
- **Nie ins Protokoll:** Inhalt der Firmware. Bei Abweichungen nur Adresse, Anzahl und Prüfsumme ausgeben.
- Das Testprogramm enthält die Firmware nicht. OpenOCD lädt sie als zweite Datei ins RAM des STM32.

## 3. Speicher im STM32F412 (256 KB RAM, kein Flash)

| Bereich | Adresse | Größe |
|---|---|---|
| Programm, Daten, Stack | `0x20000000`–`0x20009FFF` | 40 KB |
| Chip-Firmware | `0x2000A000`–`0x2003E2E3` | 213 732 Byte |
| Rest | `0x2003E2E4`–`0x2003FFFF` | 7 452 Byte |

Die 64 KB Programmbereich des Basistests passen hier nicht: Dann fehlten 17 124 Byte. Das Linkerskript für Schritt B begrenzt das Programm auf 40 KB und bricht sonst den Bau ab. Schritt A lädt keine Firmware und nutzt das Linkerskript des Basistests.

## 4. Ablauf auf dem Board

Beide Schritte laufen wie der Basistest aus dem RAM, mit HSI 16 MHz, SDIO 8 MHz und 4 Bit, Polling und gesperrten Interrupts.

### Gemeinsamer Anfang

1. Programm-Prüfsumme, freie Schnittstelle und Dienste prüfen.
2. `reset halt`, 1 MiB Flash lesen, Basisstand `5b1c0705…` prüfen.
3. Programm ins RAM laden und starten. Es prüft seine eigene Prüfsumme.
4. PA9 für 10 ms low, dann high. Kartensuche, erwartet nach rund 16 ms.
5. Blockgröße 64, Funktion 1 ein, ALP anfordern (`0x1000E` = `0x29`), auf Bit `0x40` warten.
6. Kennung lesen: untere 16 Bit = 43362.

### Kernzustände

| Zeitpunkt | ARM `0x18103000` (IOCTL / RESET) | RAM-Kern `0x18104000` (IOCTL / RESET) |
|---|---|---|
| nach dem Reset, gemessen | 0 / 1 | 0 / 1 |
| vor dem Upload | **3 / 1**, angehalten | **1 / 0**, läuft |
| nach Upload und Prüfung | 3 / 1, unverändert | 1 / 0 |

- Register: IOCTL = Basis + `0x408`, RESET = Basis + `0x800`.
- Anhalten: RESET lesen. Steht der Kern nicht im Reset, 10 ms warten, IOCTL = 3, RESET = 1. Danach immer IOCTL = 3.
- RAM-Kern starten: anhalten, RESET = 0, IOCTL = 1, jeweils mit Rücklesen und 1 ms Pause.
- Stimmt ein Wert nicht: Abbruch, kein Schreiben ins Chip-RAM.

### Schritt A: ohne Herstellerdatei (bestanden am 2026-12-15, Variante 1)

| Nr. | Prüfung | Bestanden, wenn |
|---|---|---|
| A1 | **Taktfrage:** Anforderung zurücknehmen (`0x1000E` = 0). Nach 2, 10, 50, 100 und 500 ms je CSR, Kennung und 1024 Byte RAM schreiben und lesen | alle Zugriffe ohne Fehler. Sonst gilt Variante 2 |
| A2 | Blöcke zu **2048 Byte** (so lädt der Treiber), 50 Runden | kein Fehler |
| A3 | Muster aus der Adresse über das ganze Chip-RAM (`0x00000`–`0x3BFFF`, 8 Fenster zu 32 KB, das letzte halb) schreiben, **danach** alles lesen | 0 Abweichungen. Findet auch vertauschte oder doppelt belegte Fenster |

**Warum A1 nötig war:** Treiber und NuttX nehmen die Taktanforderung vor dem Upload zurück. Im Basistest war ohne Anforderung nur ein Lesezugriff nach 1 ms belegt.

**Ergebnis `[BEWIESEN]`:** Alle Zugriffe gingen auch ohne Anforderung, bis 500 ms nach der Rücknahme. Es gilt **Variante 1**: Schritt B läuft wie im Treiber ohne Anforderung. Variante 2 (Upload mit angefordertem ALP) entfällt.

### Schritt B: Upload und Prüfung (bestanden am 2026-12-15)

**Ergebnis `[BEWIESEN]`:** 11 von 11 Prüfungen. Upload in 106 Übertragungen ohne Busfehler, zweimal zurückgelesen mit 0 falschen Byte und richtiger Prüfsumme, ARM-Kern nie gestartet. Einzelheiten: `SCHRITT_B.md`.

| Nr. | Inhalt |
|---|---|
| B1 | Chip neu starten (PA9), Anfang und Kernzustände wie oben |
| B2 | Prüfsumme der Firmware im RAM des STM32 bilden und mit dem Sollwert vergleichen, **vor** dem ersten Schreiben |
| B3 | Upload ab Chip-Adresse 0: 104 Stücke zu 2048 Byte, dann 704 Byte, dann 36 Byte mit Nullen auf 64 aufgefüllt. Zusammen 106 Übertragungen und 213 760 Byte, 7 Fenster |
| B4 | Alles in Stücken zu höchstens 1024 Byte zurücklesen und byteweise vergleichen. Zusätzlich die Prüfsumme über die gelesenen 213 732 Byte bilden |
| B5 | 1 s warten, B4 wiederholen |
| B6 | Bereich hinter der Firmware prüfen: Das vor B3 geschriebene Testmuster muss unverändert sein. Kernzustände lesen: ARM weiter 3 / 1. Danach PA9 low |

**Bestanden, wenn:** kein Busfehler, beide Prüfläufe mit 0 Abweichungen, Prüfsumme stimmt, ARM-Kern nie gestartet.

Gemessene Buszeit: Upload 71,2 ms, jedes Zurücklesen 70,2 ms, ohne Vergleich und Ausgabe. Das entspricht der Hochrechnung aus Schritt A und dem Basistest.

### Schritt C: Start der Firmware (bestanden am 2026-12-16)

**Ergebnis `[BEWIESEN]`:** 13 von 13 Prüfungen. Firmware und NVRAM fehlerfrei geladen, ARM-Kern läuft (1 / 0), Funktion 2 nach 240 ms bereit, schneller Takt sofort. Meldung `0x00040008`, erster Rahmen auf Kanal 1 mit Guthaben bis 6. Einzelheiten: `SCHRITT_C.md`.

Laden wie in B, dazu NVRAM und Längenwort ans RAM-Ende. Alles zurücklesen, dann den ARM-Kern starten. Auf Funktion 2 und den schnellen Takt warten, höchstens einen Rahmen lesen, Chip abschalten. Keine Anfrage an die Firmware, kein Join, keine Zugangsdaten. Ablauf, Abbruchregeln und Auswertung: `SCHRITT_C.md`.

### Schritt D: Treiber mit drei Kontrollabfragen (bestanden am 2026-12-16)

**Ergebnis `[BEWIESEN]`:** 10 von 10 Prüfungen. Der Treiber war nach 950 ms bereit, die drei Abfragen waren nach zusammen 6 ms beantwortet. Version 5.90.230.38, gültige MAC-Adresse (Herstellerteil `C8:93:46`, anders als im NVRAM), **Funk aus**. Ein Start, ein Upload, keine Wiederholung, kein Busfehler, kein unlesbarer Rahmen. Einzelheiten: `SCHRITT_D.md`.

Der eigene Treiber `bcm_drv.c` startet den Chip selbst, mit Upload, Zurücklesen und Start der Firmware. Danach liest er Version, MAC-Adresse und Funkzustand. Dann geht der Chip aus.

| Nr. | Inhalt | Bestanden, wenn |
|---|---|---|
| D1 | Prüfsummen von Firmware und NVRAM im RAM des STM32, vor dem ersten Zugriff auf den Chip | beide richtig |
| D2 | Start durch den Treiber | Zustand „Anfragen möglich“ erreicht |
| D3 | `ver`, `cur_etheraddr` und Funkzustand (162) lesen | alle drei beantwortet, Version lesbar, MAC-Adresse gültig, **Funk aus**, beide Kerne laufen |
| D4 | Abschalten und Zähler prüfen | ein Start, ein Upload, keine Sperre, nur erlaubte Abfragen, kein Busfehler |

**Doppelte Sperre gegen Funk:** Im normalen Betrieb sendet der Treiber nach dem Start von selbst `UP` und schaltet damit den Funk ein. Für D hat er deshalb einen Abfragemodus (`cfg.probe`), der nur die drei Lesebefehle sendet und jeden Join ablehnt. Unabhängig davon prüft das Testprogramm jeden Rahmen vor dem Bus und lässt nur diese drei durch.

Der Widerspruch bei den NVRAM-Werten ist danach geklärt worden (`NVRAM.md`). Ablauf, Abbruchregeln, Risiken und Auswertung: `SCHRITT_D.md`.

### Schritt E: erster Funktest mit passiver Suche (auf dem Host abgeschlossen, Board-Lauf zurückgestellt)

Land und Sendeleistung (3 dBm) vor `UP` setzen und zurücklesen, Funk höchstens 8 s einschalten, einmal passiv suchen, abschalten. Ohne Join und ohne Zugangsdaten. Treiber, Testprogramm (`schritt_e.bin`, 19 608 Byte, SHA-256 `93d1f4b3…`) und Ablaufskript sind gebaut und auf dem Host geprüft. Ergebnisse, bekannte Randbedingungen, Ablauf, Abbruchregeln und Textvorschlag für die Freigabe: `SCHRITT_E.md`.

### Schritt F: ein WLAN-Join (auf dem Host abgeschlossen, Board-Lauf zurückgestellt)

Wie E, aber mit Zugangsdaten aus einem getrennt geladenen Datensatz: verbinden, 5 s halten, trennen, abschalten. Funk höchstens 30 s, keine eigenen Datenrahmen. Programm `schritt_f.bin`, 23 284 Byte, SHA-256 `3975b07e…`. Ablauf, Umgang mit den Zugangsdaten, Ergebnisse und Textvorschlag: `SCHRITT_F.md`.

### Gemeinsames Ende

PA9 low, Flash erneut lesen und 1 MiB vergleichen, `reset run`, Ausgabe der normalen Firmware und Dienste prüfen. Das Ende läuft auch nach einem Abbruch.

## 5. Fehlerverhalten

- Der erste Busfehler beendet den Schritt. Ausgabe: Fehlercode, Chip-Adresse, Nummer der Übertragung.
- **Keine automatische Wiederholung.** Ein Lauf lädt die Firmware höchstens einmal. Das Programm zählt mit und gibt die Zahl aus.
- Jede Warteschleife hat eine Frist.
- Ein zweiter Lauf ist ein neuer Board-Zugriff und braucht eine neue Freigabe, wenn sie nicht ausdrücklich mehrere Läufe nennt.
- Protokolle bleiben liegen, bis sie ausgewertet sind.

## 6. FIFO-Regel bei 16 MHz

**Das Sende-FIFO in einem Zug füllen.** Bei 8 MHz und 4 Bit verbraucht SDIO ein 32-Bit-Wort je 1 µs, also in 16 CPU-Takten.

- Warten, bis 8 Worte frei sind, dann bis zu 8 Worte **ohne** Statusabfrage dazwischen schreiben. Beim Lesen ebenso in Gruppen zu 8.
- Mit Abfrage nach jedem Wort scheiterten im Basistest 50 von 50 Übertragungen (`TXUNDERR`).
- Während einer Übertragung bleiben Interrupts gesperrt. 2048 Byte dauern rund 0,7 ms.
- **Folge für die Firmware:** Diese Sperre passt nur knapp in ein 1-ms-Raster. Für den Betrieb ist DMA vorzusehen, als eigener Schritt.

## 7. Schutz vor wiederholtem Upload bei Reconnects

`wifi_step` ruft `init()` nach **jeder** Wartezeit auf. Ohne Schutz kostet jeder Verbindungsabbruch einen neuen Upload.

| Regel | Stand |
|---|---|
| Nur der erste `init()`-Aufruf startet den Chip | im Treiber umgesetzt: Weitere Aufrufe ändern nichts und geben 1 zurück |
| Neuer Upload nur aus „aus“ oder „Fehler“, nie aus „bereit“ oder „verbunden“ | im Treiber umgesetzt |
| Zähler für Chipstarts und Uploads | im Treiber umgesetzt (`starts`, `uploads`). Das Testprogramm D gibt sie aus, die normale Firmware noch nicht |
| Feste Obergrenze bei defektem oder instabilem Chip | im Treiber umgesetzt, siehe unten |

### Sperre (`BCM_ST_LOCKED`)

| Grund | Bedingung |
|---|---|
| `BCM_LOCK_START` | **3 gescheiterte Starts in Folge.** Als Start zählt jeder Anlauf bis „bereit“, auch wenn er vor dem Upload scheitert |
| `BCM_LOCK_UNSTABLE` | **5 Ausfälle jeder Art**, ohne dass der Chip dazwischen stabil lief. Fängt Chips ab, die starten und wiederholt ausfallen, und gemischte Fehler |

- **Stabil** heißt: Mindestens 10 Minuten nach „bereit“ kommt noch ein gültiger Rahmen vom Chip. Reine Laufzeit zählt nicht, weil ein hängender Chip sonst als stabil gälte. Danach beginnt die Zählung der Ausfälle bei 0.
- **Gesperrt:** Chip stromlos, kein Buszugriff. Ein Join meldet sofort einen Fehler. Es gibt keinen Versuch nach Zeitablauf.
- **Aufheben:** nur durch einen Neustart des STM32 oder `bcm_drv_lock_reset()`. Join, Trennen, Ausschalten und ein zweites `init()` heben sie nicht auf. Aufheben startet nichts, das tut erst der nächste Join.
- **Verbindungsabbrüche** und gewolltes Ausschalten zählen nicht als Ausfall.
- **Host-Test:** In zwei simulierten Stunden startet ein toter Chip 3-mal, ein instabiler 5-mal (S21, S22).

**Grenzen:**
- Die Werte 5 und 10 Minuten sind gewählt, nicht gemessen. Fällt ein Chip seltener als alle 10 Minuten aus, greift die Sperre nicht. Das kostet höchstens einen Upload je 10 Minuten.
- Ein Neustart des STM32 setzt die Zähler zurück. Startet der STM32 selbst ständig neu, etwa durch den Watchdog, schützt die Sperre nicht.
- Beim ersten Verbinden können zwei Fehlstarts direkt aufeinander folgen: einer durch `init()`, einer durch den Join.
- Aufheben durch den Nutzer: Konsolenbefehl `entsperren` (`firmware/app/config/config_console.c`) und `edge_net_unlock()`, auf dem Host geprüft. Offen: Meldung der Sperre auf der Anzeige und der Empfang der Konsole auf dem Board.

Das Chip-RAM nutzt sich durch Uploads nicht ab. Es geht um Laufzeit und Stromspitzen. Nach einem Neustart des STM32 ist ein Upload immer nötig.

## 8. Reihenfolge

| Schritt | Inhalt | Board | Freigabe |
|---|---|---|---|
| 0 | Testprogramm und Ablaufskript für A | nein | **erledigt**, siehe `SCHRITT_A.md` |
| A | Takt, 2048-Byte-Blöcke, ganzes Chip-RAM mit Muster | ja | **erledigt**, 10 von 10. Freigabe verbraucht |
| B | Upload und zweimal Rücklesen der Firmware | **ja** | **erledigt**, 11 von 11. Freigabe verbraucht |
| – | Sperre im Treiber, mit Host-Tests | nein | **erledigt** |
| – | Testprogramm und Linkerskript für B | nein | **erledigt**, siehe `SCHRITT_B.md` |
| – | Plan, Testprogramm und Linkerskript für C | nein | **erledigt**, siehe `SCHRITT_C.md` |
| C | NVRAM, Start des ARM-Kerns, Funktion 2 bis zur Bereitschaft | **ja** | **erledigt**, 13 von 13. Freigabe verbraucht |
| – | Abfragemodus im Treiber, Testprogramm und Linkerskript für D | nein | **erledigt**, siehe `SCHRITT_D.md` |
| D | Treiber `bcm_drv.c` auf dem Board, drei Leseabfragen, Funk aus | **ja** | **erledigt**, 10 von 10. Freigabe verbraucht |
| – | Widerspruch bei den NVRAM-Werten klären | nein | **erledigt**, siehe `NVRAM.md`: MXCHIP-Datei gilt, Bibliothek gehört zu anderem Board |
| – | Treiber: Land als Pflicht und vor `UP` setzen, mit Host-Tests | nein | **erledigt**, siehe `../../host/chip_sim/README.md`, „Ländercode“. Am echten Chip nicht geprüft |
| – | Treiber: Sendeleistung als Pflicht, begrenzt und vor `UP` setzen, mit Host-Tests | nein | **erledigt**, siehe `../../host/chip_sim/README.md`, „Sendeleistung“. Am echten Chip nicht geprüft |
| – | Schwellen für Kanalbelegung klären | nein | offen. Unter 10 dBm Strahlungsleistung laut EN 300 328 nicht verlangt, siehe `NVRAM.md`, Punkt 2 |
| – | Lizenz des NVRAM bei MXCHIP anfragen | nein | offen, siehe `NVRAM.md`, „Offene Punkte“ |
| – | Plan für E | nein | **erledigt**, siehe `SCHRITT_E.md` |
| – | Suchmodus im Treiber, Testprogramm, Abschaltzeitgeber, Sperre in `run.sh` und Host-Tests für E | nein | **erledigt**, `SCHRITT_E.md`, V1 bis V10 |

### Meilensteine (nur Host): alle erledigt

Stand 2026-12-16. Kein Meilenstein brauchte das Board, Herstellerdateien im Repo oder Arbeiten vor Ort. Alles ist gegen den simulierten Chip und mit erfundenen Zugangsdaten geprüft.

| Nr. | Meilenstein | Inhalt | Ergebnis |
|---|---|---|---|
| M1 | **Schritt E abschließen** | Suchmodus, Testprogramm, Ablaufskript, Dokumentation | **erledigt**, siehe `SCHRITT_E.md`. Programm SHA-256 `93d1f4b3…`. Jeder Busfehler bricht jetzt auch vor `UP` sofort ab |
| M2 | **Schritt F: WLAN-Join in Treiber und Simulator** | Join, Link-Verlust, Abmeldung, Fristen, Sperre, Testprogramm mit eigener Rahmenprüfung | **erledigt**, siehe `SCHRITT_F.md`. Treiber 107 277 / 0, Testprogramm 13 795 / 0. Alle Abbruchwege enden mit ausgeschaltetem Chip. NuttX-Vergleich 72 / 0, 0 Regelverstöße (deckt Start, Einstellungen und Join ab, nicht die neuen Nachfragen) |
| M3 | **lwIP und MQTT** | lwIP 2.2.1 (BSD-3-Clause), DHCP oder feste Adresse, DNS, MQTT mit letztem Willen, Wiederverbindung | **erledigt**, siehe `../../host/net_sim/README.md`. 2 609 / 0. Vom Treiber bis zur MQTT-Nachricht, auch bei Abbruch, Verlust und feindlichen Daten. Speicher: `docs/speicherbudget.md`, M-3 |
| M4 | **Konfiguration und Sicherheit** | Pflichtfelder ohne Vorgabe, Datensatz, zwei Flash-Kopien, Konsole, Werkzeug für Schritt F, TLS-Entscheidung | **erledigt**, siehe ADR-07 und ADR-03 (Nachträge). 612 / 0. Kein TLS in Version 1 |

**Reihenfolge der Umsetzung:** zuerst der Weg der Zugangsdaten (M4), dann F (M2), dann das Netz (M3). Alle drei benutzen denselben Datensatz.

**Bleibt offen, weil es das Board braucht:** siehe `HOST_ABSCHLUSS.md`, „Was fehlt“. Die Geräteseite für `phase2.elf` ist seit 2026-12-16 geschrieben, aber nie gelaufen (`../../../firmware/sys/README.md`).

### Prüfung am 2026-12-16: Layout, Gegenprobe, Versuch Schritt E

**Flash-Aufteilung mit `EDGE_NET_PORT`** (`tests/host/test_layout.py`, aus den Quellen berechnet; keine Überschneidung):

| Bereich | Sektoren | Belegt |
|---|---|---|
| `0x08000000` bis `0x0803FFFF`, Abbild | 0 bis 5 | 108 360 Byte bis `0x0801A748` (Sektoren 0 bis 4). Frei bis `0x08040000`: 153 784 Byte |
| `0x08040000` bis `0x0807FFFF`, Chipfirmware und NVRAM | 6, 7 | 214 816 Byte mit Kopf, bis `0x08074720`. Nicht beschrieben |
| `0x08080000` bis `0x080BFFFF` | 8, 9 | ungenutzt (Lücke) |
| `0x080C0000`, `0x080E0000`, Konfiguration | 10, 11 | je eine Kopie zu 316 Byte (Fassung 2) |

- **Watchdog (G-F):** erlaubte Lücke 1 000 ms. Kürzeste Frist des IWDG bei 2 000 Zählschritten und 47 kHz LSI: 1 362 ms (LSI-Grenze nach Datenblatt, `[PLAUSIBEL]`). Die Löschzeit bleibt ungemessen, **G-F bleibt offen**.
- **Auf dem Board** stehen in den Sektoren 1 bis 11 noch Reste der Herstellerfirmware, soweit nicht überschrieben. Ein Schreiben ab `0x08040000` bräuchte das Löschen der Sektoren 6 und 7 und damit eine Freigabe.

**Gegenprobe** (`tests/host/gegenprobe_sys.py`): 64 absichtlich eingebaute Fehler in `firmware/sys/`, den Hardwareschichten, `phase2_main.cpp`, der Konsole, dem Treiber und dem Layout. Im ersten Lauf 62 erkannt. Die zwei Lücken (SDIO-Länge 12 Byte, Dauer bis zum Abbruch bei einem Datenfehler) sind mit Tests geschlossen und werden nun erkannt (beide einzeln nachgeprüft). Einen Fehler in der Firmware selbst hat die Prüfung nicht gefunden.

**Befund zu `ABBRUCH E…`:** Die Hauptschleife bearbeitete nur noch die Konsole. War das Netz an, blieb der Chip eingeschaltet und angemeldet, ohne bedient zu werden. **Auf Wunsch des Nutzers geändert (2026-12-16, nur Host):** Das Netz wird jetzt geordnet beendet (`offline`, MQTT schließen, abmelden, PA9 aus, höchstens 3 s), erst dann wird I2C1 stillgelegt. Die Konsole bleibt bedienbar, das Netz startet bis zum Neustart nicht wieder. Neues Abbild mit Netz-Port: `76c63bae…` (vorher `a1a7b66a…`). Gegenprobe jetzt 74 eingebaute Fehler: im vollen Lauf 73 erkannt, der letzte (Gesamtfrist) nach einem zusätzlichen Testfall. Das Abbild endet bei `0x0801A9C4`, unter der Grenze bleiben 153 148 Byte.

**Abbilder bei dieser Prüfung:** `a1a7b66a…` (Netz-Port), `5b1c0705…` (Stand auf dem Board) und die übrigen Varianten sind unverändert. Die Restore-Sicherung `495b6cf9…` auf dem Pi stimmt (nur gelesen). Der Flash des Boards wurde nicht gelesen und nicht berührt.

**Schritt E:** nicht ausgeführt, Befund in `SCHRITT_E.md`.

### Zurückgestellt (nicht Teil der Meilensteine)

| Schritt | Inhalt | Freigabe |
|---|---|---|
| E, Board-Lauf | Grundeinstellungen, Land und Leistung vor `UP`, Funk kurz ein, passive Suche | nicht erteilt. Eigene Lizenz- und SWD-Freigabe |
| F, Board-Lauf | ein Join, halten, trennen. Erst nach Auswertung von E. Eine aktive Suche ist nicht enthalten | nicht erteilt. Je Schritt eigener Plan, neue Lizenz- und SWD-Freigabe |

**Folge:** Bis zu einem Board-Lauf bleibt das Verhalten der echten Firmware ab den Grundeinstellungen `[UNBEKANNT]`. M2 und M3 beruhen dort auf NuttX und Annahmen und sind nach einem Lauf abzugleichen. Dazu gehören die Antworten auf Land und Leistung, die Ereignisse beim Verbinden und Trennen und die Vergabe des Sendeguthabens.

A, B, C und D liefen getrennt. D belegt den Treiber bis zu drei Leseabfragen. Das ist **keine** Freigabe für Grundeinstellungen, Funk oder Join. Jeder dieser Schritte braucht einen eigenen Plan und eine neue Lizenz- und SWD-Freigabe.

## 9. Textvorschläge für die Freigaben

**Schritt A** (erteilt und mit einem Lauf verbraucht)**:**
> Freigabe für einen Lauf von Schritt A aus `tests/board/fw_upload/PLAN.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, ohne Herstellerdatei, mit dem Programm SHA-256 `06f76fb9…`. Flash nur lesen. Kein Löschen, Schreiben oder Restore.

**Schritt B** (erteilt und mit einem Lauf verbraucht)**:**
> Freigabe für einen Lauf von Schritt B aus `tests/board/fw_upload/PLAN.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, mit dem Programm SHA-256 `dd51233f…`. Lizenzfreigabe für diesen Lauf: Die WLAN-Firmware (213 732 Byte, SHA-256 `bdda2ad3…`) darf dafür außerhalb des Repos bereitgestellt und in das RAM des BCM43362 geladen werden. Lokaler Test ohne Veröffentlichung und Weitergabe; G-B bleibt für Repository und Auslieferung bestehen. Kein Start der Firmware, kein Funk. Flash nur lesen. Kein Löschen, Schreiben oder Restore.

**Schritt C** (erteilt und mit einem Lauf verbraucht)**:**
> Freigabe für einen Lauf von Schritt C aus `tests/board/fw_upload/SCHRITT_C.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, mit dem Programm SHA-256 `4a84b5d3…`. Lizenzfreigabe für diesen Lauf: Die WLAN-Firmware (213 732 Byte, SHA-256 `bdda2ad3…`) und das NVRAM (1 066 Byte, SHA-256 `e2fca9d5…`) dürfen außerhalb des Repos bereitgestellt, in den BCM43362 geladen und **dort ausgeführt** werden, bis sich die Firmware bereit meldet. Kein Join, keine Zugangsdaten. Keine Weitergabe; G-B bleibt für Repository und Auslieferung bestehen. Flash nur lesen. Kein Löschen, Schreiben oder Restore.

**Schritt D** (erteilt und mit einem Lauf verbraucht)**:**
> Freigabe für einen Lauf von Schritt D aus `tests/board/fw_upload/SCHRITT_D.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, mit dem Programm SHA-256 `127e3ecb…`. Lizenzfreigabe für diesen Lauf: Die WLAN-Firmware (213 732 Byte, SHA-256 `bdda2ad3…`) und das NVRAM (1 066 Byte, SHA-256 `e2fca9d5…`) dürfen außerhalb des Repos bereitgestellt, in den BCM43362 geladen und **dort ausgeführt** werden. An die laufende Firmware gehen nur **drei Leseabfragen**: Version, MAC-Adresse und Funkzustand. Kein Funk, kein Join, keine Zugangsdaten. Keine Weitergabe; G-B bleibt für Repository und Auslieferung bestehen. Flash nur lesen. Kein Löschen, Schreiben oder Restore.

**Schritt E** (nicht erteilt)**:** Entwurf in `SCHRITT_E.md`. Programm `schritt_e.bin`, 19 608 Byte, SHA-256 `93d1f4b3160b47fc52fba6e57dcc6a889c7772aa6a84e3e9747daeded1de3d11`.

**Schritt F** (nicht erteilt)**:** Entwurf in `SCHRITT_F.md`. Programm `schritt_f.bin`, 23 284 Byte, SHA-256 `3975b07e302db1b7b123376291e65dd7b4796d377cc55b6a5ed24bf3517e8a93`.

## 10. Schutzregeln

- Board bleibt auf `5b1c0705…`. Kein Flash-Löschen, kein Flash-Schreiben, kein Restore.
- `<dienst-A>` und `<dienst-B>` laufen ungestört weiter. Prüfung vorher und nachher.
- Laufprotokolle wie `schritt_a_lauf1.txt`, `schritt_b_lauf1.txt`, `schritt_c_lauf1.txt` und `schritt_d_lauf1.txt` bleiben außerhalb des Repos.
- Keine Herstellerdatei im Repo, auch nicht in Protokollen oder Testdaten.
- Keine Zugangsdaten, internen Adressen, Gerätekennungen oder Dienstnamen im Repo. Das Ablaufskript bekommt Dienstnamen als Parameter.
