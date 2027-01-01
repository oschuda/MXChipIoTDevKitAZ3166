# Checkliste und Prüfplan: Flash-Backup, Restore und Freigabepunkte (reine Planung)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Das Board wurde seitdem mehrfach beschrieben, die Herstellerfirmware ist ersetzt. Ein vollständiger Rückweg zur Herstellerfirmware ist weiterhin nicht erprobt. Jeder Zugriff braucht eine eigene Freigabe. Der Text bleibt als Nachweis unverändert.

**Stand:** 2026-12-17, Basis `57ba942` · Planungsnotiz. **Nichts davon wurde ausgeführt.** Es gab keinen Board-, SWD-, ST-LINK-, OpenOCD- oder Flashzugriff und es wurde nichts in den Flash geschrieben. Das Dokument legt fest, was **vor** jedem künftigen Board- oder Restore-Test vorliegen muss. Es ist keine Freigabe. Jeder Zugriff am Board braucht eine ausdrückliche Freigabe des Projektinhabers mit Ziel (Abschnitt 8).

Kennzeichnung: `BEWIESEN` (aus Backup, Linker, Code, Doku gemessen oder gelesen), `PLAUSIBEL`, `UNBEKANNT`. Der Build- und Flashrechner heißt hier „Rechner am Board“ (Raspberry Pi bzw. CM4).

## 1. Ausgangslage

| Punkt | Stand |
|---|---|
| Backup | `flash-0x08000000-1M.bin`, 1 048 576 Byte, SHA-256 `495b6cf96140ca1e2c033a4b0e159ff9737612dcaa71b54b765d8c8d0caeeb8f` (interner Flash vollständig) `BEWIESEN`. Es liegt **nur** auf dem Rechner am Board |
| Board heute | Sektor 0 trägt das Projektabbild (`5b1c0705…`, 14 836 Byte); Sektoren 1 bis 11 unverändert gegenüber dem Backup (E-055, Rücklesekontrolle) `BEWIESEN`. Der Hersteller-Bootloader ist damit zur Hälfte überschrieben, die Herstelleranwendung ab `0x0800C000` steht noch |
| Restore bisher | Sektor 0 mehrfach geschrieben und mit `verify_image` geprüft; danach **nicht** beobachtet, dass die Herstellerfirmware startet. `--full` nie ausgeführt. Teil-Restores gibt es nicht |
| Sektoren 10 und 11 | tragen im Backup Herstellerdaten (99,1 % und 81,2 % belegt) und sind zugleich der Konfigurationsspeicher des Projekts (ADR-07) |
| Option Bytes | nur als Werte in der Doku: `FLASH_OPTCR` `0x0FFFAAED` (RDP Level 0, kein Schreibschutz), Wort bei `0x1FFFC000` `5510aaef` (E-049, E-052); keine Datei |
| OTP, SPI-Flash des Moduls | OTP nie gelesen; 2-MB-SPI-Flash laut Datenblatt vorhanden, nicht gesichert `UNBEKANNT` |

## 2. Zweite Backup-Kopie

| Nr. | Forderung | Nachweis | Erledigt |
|---|---|---|---|
| 2.1 | Kopie des Dumps (1 048 576 Byte) auf einem **zweiten Datenträger außerhalb des Rechners am Board** (z. B. Arbeitsplatz) | Datei vorhanden, Größe 1 048 576 | ☐ |
| 2.2 | SHA-256 der Kopie gleich `495b6cf9…` (volle 64 Zeichen vergleichen, nicht nur den Anfang) | Ausgabe von `sha256sum` oder gleichwertig, notiert mit Datum | ☐ |
| 2.3 | **Dritte** Kopie an einem weiteren Ort (anderer Raum oder Cloud-unabhängiger Datenträger; Projektregel: keine Cloud-Komponenten für Projektdaten) | wie 2.2 | ☐ |
| 2.4 | Zugriff eingeschränkt, Datei **nicht** im Git-Repository und nicht in veröffentlichten Ordnern (enthält Herstellerfirmware und NVRAM) | Rechte geprüft, `git check-ignore` für den Ablageort oder Ablage außerhalb des Repositorys | ☐ |
| 2.5 | Nur-Lese-Markierung der Originaldatei, damit sie nicht versehentlich überschrieben wird | Dateiattribut oder Rechte | ☐ |
| 2.6 | Die **Zustandsdatei** `after-write-1M.bin` (Stand nach dem Sektor-0-Schreiben) ist **kein** zweites Backup und wird so beschriftet | Beschriftung | ☐ |

## 3. Stromversorgung: Nachweis gegen Unterspannung

**Befund:** In Schritt E meldete der Rechner am Board eine Minute lang ununterbrochen Unterspannung (`get_throttled` `0x50005`) bei fast keiner Last; das Board hängt an seinem USB-Anschluss (`tests/board/fw_upload/SCHRITT_E.md`) `BEWIESEN`. Ursache ungeklärt `UNBEKANNT`. Ein Abbruch mitten im Löschen eines 128-KB-Sektors ist das reale Risiko eines unbrauchbaren Zustands.

**Nachtrag 2026-12-21:** Der Rechner am Board hat laut Auftraggeber eine bessere Stromversorgung erhalten. Die rein lesende Abfrage (Sysfs-Wert `get_throttled` und Spannungsalarm des Kernels; `vcgencmd` meldete „VCHI initialization failed“ und blieb ohne Wert; kein Board-, USB- oder ST-LINK-Zugriff) ergab bei 3 h 29 min Betriebszeit über etwa 30 s sechs Messungen: fünfmal `0x50005`, einmal `0x50000`; der Spannungsalarm blieb gesetzt `BEWIESEN`. Die niedrigen Bits (aktuelle Unterspannung und Drosselung) sind also weiter gesetzt, die Unterspannung ist damit **nicht** als behoben nachgewiesen. Ob die neue Versorgung schon wirkt (Netzteil gewechselt, aber Rechner nicht neu gestartet; Kabel; Netzteil) `UNBEKANNT`. Ein Neustart des Rechners ist **nicht** erfolgt (laufende Dienste). Diese Meldung ist keine Freigabe: Die Punkte 3.1 bis 3.6 bleiben offen, bis ein Protokoll mit durchgehend `0x0` vorliegt. Auch bei `0x0` sind Option A, Board-/SWD-/Flash-Zugriff, der Funkbetrieb und die Sektoren 10/11 **nicht** freigegeben; offen bleiben Backup-/Restore-Absicherung (zweite Kopie, Optionsbytes, OTP, Schreibskripte), die Lizenz von `43362A2` (D12: keine Anfrage) und die NVRAM-Punkte.

| Nr. | Forderung | Nachweis | Erledigt |
|---|---|---|---|
| 3.1 | Netzteil des Rechners am Board nach Herstellerangabe dimensionieren (Strombedarf des Rechners samt USB-Verbraucher) und Kabel prüfen | Typenschild, Messung | ☐ |
| 3.2 | `get_throttled` über einen definierten Zeitraum (z. B. 30 Minuten) unter Last **durchgehend `0x0`** | Protokoll mit Zeitraum und Wert | ☐ |
| 3.3 | Versorgung des Boards an seinem Anschluss messen (Spannung unter Last) | Messwert, Datum | ☐ |
| 3.4 | Kein Betrieb über instabile Hubs, Verlängerungen oder Ladekabel mit hohem Widerstand; ST-LINK-Verbindung ohne Abbrüche über die Prüfdauer | Protokoll | ☐ |
| 3.5 | Optional: unterbrechungsfreie Versorgung (USV) für den Rechner am Board und das Board, damit ein Netzausfall nicht in einen Löschvorgang fällt | Entscheidung dokumentiert | ☐ |
| 3.6 | **Abbruchregel (Stand 2026-12-23: in `tools/flash-phase2.sh` und `tools/restore-sectors-0-4.sh` als Entwurf umgesetzt, nur am Host geprüft, nicht am Board):** Beim Auftreten von Unterspannung (`get_throttled` ≠ `0x0`) vor oder während eines Vorgangs wird **nicht** geschrieben. Das gehört in jedes künftige Skript (vergleichbar mit dem Schritt-E-Skript) | Skript prüft und bricht ab | ☐ |

## 4. Auslese- und Sicherungswünsche (nur mit ausdrücklicher Freigabe)

Alles in diesem Abschnitt braucht eine eigene Freigabe mit Ziel. Es sind **lesende** Zugriffe, aber sie sind Zugriffe am Board.

| Nr. | Gegenstand | Vorgehen (Vorschlag, nicht ausgeführt) | Offene Frage |
|---|---|---|---|
| 4.1 | **Option Bytes** (`0x1FFFC000` und Folgeworte, `FLASH_OPTCR`, `FLASH_OPTCR1`) | lesend lesen und als Datei mit Prüfsumme ablegen | `init` mit der OpenOCD-Konfiguration schreibt Debug-Bits (E-061); danach Kaltstart. Vollständiger Adressbereich der Option Bytes gegen RM0402 klären |
| 4.2 | **OTP** (`0x1FFF7800`, 512 Byte) | lesend lesen, Datei mit Prüfsumme | Inhalt `UNBEKANNT`; OTP ist einmal beschreibbar, daher **nie** schreiben |
| 4.3 | **2-MB-SPI-Flash des Moduls** (laut Datenblatt auf SPI1, Modulpins 4 bis 7) | Auslesen nicht über ST-LINK möglich; bräuchte ein Programm auf dem Mikrocontroller (SPI-Treiber, Chip-Typ unbekannt) oder ein externes Gerät | Chip-Typ, Befehlssatz und ob die Herstellerfirmware davon abhängt: `UNBEKANNT`. Solange das Projekt ihn nicht beschreibt, bleibt der Inhalt unverändert. Entscheidung, ob ein Sicherungsversuch den Aufwand wert ist, liegt beim Projektinhaber |
| 4.4 | **Rücklesen** des Flash-Zustands vor dem ersten Mehrsektor-Schreiben (alle 12 Sektoren, Vergleich mit Backup) | `read_bank`, nur lesend, Prüfsummen je Sektor | bestätigt, dass Sektoren 1 bis 11 dem Backup entsprechen |
| 4.5 | **Sektorraster am Board** (`flash probe` und `flash info`, nur lesend) | Ausgabe ablegen | Raster 16/16/16/16/64/128×7 KB: am 2026-12-23 gegen einen Spiegel des RM0402 (nicht gegen das ST-PDF) abgeglichen, Treffer; Sektor 4 `0x08010000`–`0x0801FFFF`, Sektor 5 ab `0x08020000` (`PLAUSIBEL`, siehe `board-lauf-voraussetzungen.md` Abschnitt 6). Die Ausgabe am Board fehlt weiter |

## 5. Eigener Freigabepunkt: Sektoren 10 und 11 (Konfigurationsspeicher)

**Trennung von der Firmware-/Blob-Entscheidung.** Die Entscheidung über das Überschreiben der Sektoren 0 bis 7 (Abbild und Blob-Bereich) und die über Sektoren 10 und 11 sind **zwei Freigaben**.

| Punkt | Stand |
|---|---|
| Wer nutzt Sektoren 10 und 11 | `firmware/platform/stm32f412rg/sys_flash_stm32.c` hat die Basisadressen `0x080C0000` und `0x080E0000` und erlaubt Löschen und Programmieren **nur** in diesen Sektoren. Das Modul gehört **nur** zum Netz-Port-Bau (`EDGE_NET_PORT`). Das Standard- und das Board-Stand-Abbild berühren diese Sektoren nicht `BEWIESEN` |
| Wann geschieht das | Erst beim **Speichern der Konfiguration** (erster Kennwort- oder Parameterwechsel über die Konsole): Löschen einer Kopie nach erfolgreichem Schreiben der anderen (ADR-07). Der Zugriff ist am Board **nicht erprobt**, die Löschzeit **nicht gemessen** (Gate G-F) |
| Was dort liegt | Herstellerdaten (im Backup: Images mit NVRAM-Text). Das Löschen zerstört sie auf dem Board; zurück nur aus dem Backup |
| Auswirkung auf die Firmware-/Blob-Entscheidung | **keine technische Kopplung:** Der Blob-Bereich liegt in Sektoren 6 und 7. Die Kopplung ist nur die gemeinsame Rückfallfrage (Backup und Restore) |

**Freigabepunkt F-10/11, getrennt festzuhalten:**

| Bedingung | Erledigt |
|---|---|
| Zweite Backup-Kopie (Abschnitt 2) und stabile Versorgung (Abschnitt 3) vorhanden | ☐ |
| Restore der Sektoren 10 und 11 aus dem Backup ist als Teil-Restore **geplant und geprüft** (Abschnitt 6, Stufe 3) | ☐ |
| Entscheidung, ob Sektoren 10 und 11 **erst nach** erfolgreichem Firmware-Test freigegeben werden (empfohlen) | ☐ |
| Messung der Löschzeit eines 128-KB-Sektors vorgesehen (Gate G-F) und Watchdog-Verhalten während des Löschens geklärt | ☐ |
| Ausdrückliche Freigabe des Projektinhabers: „Sektoren 10 und 11 dürfen gelöscht werden“ | ☐ |

Bis diese Zeilen erfüllt sind, darf **kein** Netz-Port-Abbild gestartet werden, das die Konfiguration speichert.

## 6. Teil-Restore und `--full`: was für einen nachvollziehbaren Restore-Test nötig ist

### 6.1 Was `tools/restore-backup.sh` heute kann

Standard: Sektor 0 (16 KB). `--full`: gesamter Flash (`flash write_image erase`, `verify_image`, `reset run`). **Teilbereiche gibt es nicht.** Das Skript schreibt nur mit `EDGE_RESTORE_EXECUTE=1` und prüft vorher das Backup (Größe, SHA-256), Root und die Belegung von Konsole und ST-LINK.

### 6.2 Stufen (aufsteigendes Risiko)

| Stufe | Inhalt | Schreibt | Nutzen |
|---|---|---|---|
| **0** | Diese Checkliste, Abschnitte 2 und 3 erfüllen. Optionale Auslesungen aus Abschnitt 4 | nichts | Voraussetzung für alles Weitere |
| **1** | Rücklesen aller 12 Sektoren (4.4) und Sektorraster (4.5), nur lesend | nichts | Ausgangszustand bewiesen |
| **2** | **Restore-Test mit Hochlauf der Herstellerfirmware:** Sektor 0 aus dem Backup zurückschreiben (Weg bereits mehrfach ausgeführt) und **beobachten, dass die Herstellerfirmware startet**. Heute stehen Sektoren 1 bis 11 unverändert; Sektor 0 stellt den Bootloader wieder her, damit ist der Zustand vollständig herstellerseitig `PLAUSIBEL` | Sektor 0 | beweist am Board, dass der Restore **funktional** reicht und dass die Beobachtungsstrecke (Konsole des Herstellers) funktioniert. Kleinster möglicher Schritt |
| **3** | **Teil-Restore-Skript** für die Bereiche, die der Plan überschreibt (Sektoren 0 bis 4, 6, 7, 10, 11) entwerfen und prüfen, danach erst überschreiben | später Mehrsektor-Bereiche | verkürzt Löschzeit und Risiko gegenüber `--full` |
| **4** | `--full` als zweiter, unabhängiger Rückweg, nur wenn Stufe 2 und 3 bestanden | alle Sektoren | letzter Rückweg |

### 6.3 Anforderungen an das Teil-Restore-Skript (Entwurfsliste, nicht angelegt)

- Bereichsliste fest einprogrammiert (Sektoren, Adressen), keine freie Adresseingabe.
- Prüfmodus ohne Schreiben, Schreiben nur mit eigener Umgebungsvariablen.
- Backup-Prüfung (Größe, SHA-256, 64 Zeichen), Root-, Holder- und **Unterspannungsprüfung** (Abschnitt 3.6).
- Abbild je Bereich aus dem Backup geschnitten, SHA-256 je Bereich vor dem Schreiben ausgegeben und gegen eine hinterlegte Liste geprüft.
- `reset halt`, `flash write_image erase` je Bereich, `verify_image`, danach **Rücklesen und Vergleich** (nicht nur `verify_image`).
- Abbruch bei jedem Fehler ohne Wiederholung des Schreibens im selben Lauf.
- Protokoll in eine Datei mit Zeitstempel, ohne Zugangsdaten und ohne Netzdaten.

### 6.4 Rettungsweg und Beobachtung

| Punkt | Stand |
|---|---|
| ST-LINK/SWD als Rettungsweg | funktioniert heute (RDP Level 0, kein Schreibschutz, `hla_swd`) `BEWIESEN`. Nötig: Verbindung auch **unter Reset** (Anschluss, solange ein fehlerhaftes Abbild den Prozessor blockiert), Massenlöschung als letzter Weg |
| Falls ST-LINK ausfällt | zweiter Programmierzugang oder Boot-ROM (DFU) `PLAUSIBEL`, nicht geprüft. Ohne zweiten Weg bleibt das Board bei einem Ausfall des ST-LINK unbrauchbar (ADR-06) |
| Beobachtung des Hochlaufs der Herstellerfirmware | Konsole des Herstellers (Eingabeaufforderung `MXCHIP>`, Strings bei `0x0800546D`); **Baudrate und Aufbau des Mitschnitts sind nicht geklärt** `UNBEKANNT`. Vor Stufe 2 ein Verfahren festlegen und mit einem bekannten Zustand üben, ohne zu schreiben |
| Akzeptanzkriterium Stufe 2 | Herstellerkonsole meldet sich nach dem Neustart **und** Rücklesen von Sektor 0 gleich dem Backup |

## 7. Nicht Teil dieses Dokuments

- Kein Skript zum Schreiben des Blob-Bereichs oder des Netz-Abbilds (`tools/flash.sh` erlaubt nur ≤ 16 KB ab `0x08000000`).
- Keine Entscheidung zwischen Option A (Werksfirmware überschreiben) und Option D (Bootloader erhalten); siehe `docs/compliance/dependency-independence/OFFENE-PUNKTE.md`, Abschnitt 4.
- Keine Lizenzklärung der Chip-Firmware (DI-02 F1 bis F3); ohne sie gibt es nichts, was in den Blob-Bereich gehört.

## 8. Freigabeformular (vor jedem Zugriff am Board auszufüllen)

| Feld | Eintrag |
|---|---|
| Datum, Freigebender | |
| Ziel (Sektoren, Adressen) | |
| Art (nur Lesen / Schreiben / Löschen) | |
| Dateien mit vollständigem SHA-256 | |
| Nachweis Abschnitt 2 (Kopien) | ☐ |
| Nachweis Abschnitt 3 (Versorgung) | ☐ |
| Rückweg (Stufe, Skript, Rücklesen) | |
| Abbruchkriterien | Unterspannung, ST-LINK-Abbruch, abweichende Prüfsumme, unerwartete Ausgabe |
| Betroffen: Hintergrunddienste des Rechners am Board | dürfen nicht angefasst oder neu gestartet werden |
