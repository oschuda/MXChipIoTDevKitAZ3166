# NVRAM Variante B: eigener NVRAM-Stand für den BCM43362 (EMW3166 auf dem AZ3166)

> **Zurückgestellt (Vermerk 2027-01-01).** Ein eigener NVRAM-Stand wird derzeit nicht gebraucht: Die Firmware liest die Kalibrierdaten aus dem Werksbestand des eigenen Boards, siehe [chip-firmware-extern.md](chip-firmware-extern.md). Die offenen Punkte unten sind nicht bearbeitet.

**Stand:** 2026-12-17 · **Bezug:** ADR-08 E4, DI-02 R2 und F5 · **Datei:** `docs/compliance/nvram-b.params` · **Werkzeug:** `tools/nvram_b.py`

## 1. Ziel und Regel

Die Vorlage der Hersteller (`wifi_nvram_image.h`) ist widersprüchlich lizenziert: Apache-2.0 im Kopf (`board/AZ3166`), „Unpublished proprietary source code“ für dieselben Werte (`board/MK3166`). Variante B ersetzt sie durch einen **eigenen Stand**, der Wert für Wert belegt ist.

**Regeln:**

1. **Kein Wert aus den Herstellerdateien wird ungeprüft übernommen.** Ein Wert darf nur eingetragen werden, wenn er aus einer der drei erlaubten Quellarten stammt:
   - `board-doku`: Datenblatt oder Dokumentation des Moduls (Dokument, Seite),
   - `messung`: eigene Messung oder Kalibrierung (Protokoll, Datum),
   - `spezifikation`: zulässige Spezifikation oder Norm (Norm, Abschnitt).
2. Jeder **Block** trägt `quelle_art`, `quelle`, `begruendung`, `hf_pruefpunkt` und `hf_geprueft` (`ja JJJJ-MM-TT Name`).
3. **HF- und Regulatorikgrenzen:** 2,4 GHz bis 20 dBm EIRP (Beschluss (EU) 2019/1345, EN 300 328), Reaktion auf belegte Kanäle (EN 300 328 V2.2.2, 4.3.2.6.1, außer unter 10 dBm), Länderfestlegung. Die Prüfung der Punkte macht der **Projektinhaber** (Messung). `hf_geprueft` darf nicht aus einer Rechnung allein folgen.
4. `tools/nvram_b.py build` **weigert sich**, solange irgendein Punkt OFFEN ist oder eine Pflichtangabe fehlt.

## 2. Aufbau der Vorlage

| Block | Schlüssel | Quelle (Vorschlag, nicht belegt) | HF-/Regulatorikpunkt |
|---|---|---|---|
| `identifikation` | `boardtype`, `boardrev`, `sromrev` | Datenblatt EMW3166, Modulbezeichnung | muss zum Modul passen, nicht zum Evaluationsboard der WICED-Bibliothek |
| `adresse` | `macaddr` | offen: ob ein Schlüssel nötig ist (Chip meldete in Schritt D eine eigene Adresse) | keine Platzhalter aus den Herstellerdateien |
| `antenne` | `aa2g`, `ag0` | Datenblatt EMW3166 (ein Antennenweg), Sichtprüfung der Bestückung | Antennengewinn mit Sendeleistung zur EIRP verrechnen, ≤ 20 dBm |
| `antennenschalter` | `swctrlmap_2g` | Verdrahtung im Modul `[UNBEKANNT]` | nie ohne Antenne senden |
| `sendeleistung` | `maxp2ga0`, `ofdm2gpo`, `mcs2gpo0`, `mcs2gpo1`, `cckPwrOffset`, `cckPwrIdxCorr` | Messung; Datenblatt als Vergleich (b 16,5, g 14,5, n 13,5 dBm) | Leistung je Standard messen, EIRP ≤ 20 dBm |
| `kalibrierkurve` | `pa0b0`, `pa0b1`, `pa0b2` | Messung | Ausgangsleistung gegen Sollwert; falsche Kurve kann die Grenze überschreiten |
| `empfang` | `noise_cal_po_2g`, `noise_cal_po_2g.fab.3`, `noise_cal_dbg.fab.3`, `noise_cal_high_gain.fab.3`, `noise_cal_nf_substract_val.fab.3` | teils `[UNBEKANNT]` | Empfindlichkeit prüfen; nur belegte Schlüssel aufnehmen |
| `takt` | `xtalfreq`, `logen_mode` | Datenblatt des Moduls | Frequenzgenauigkeit und Bandgrenzen messen |
| `kanalbelegung` | `edonthd`, `edoffthd` | EN 300 328, Messung | adaptive Kanalnutzung (4.3.2.6.1) |
| `land` | `ccode` | Einsatzort (EU) | zugelassene Kanäle und Leistungen |
| `platine` | `boardflags` | Quelle für die Bedeutung der Bits | nur belegte Bits |

Die **Schlüsselnamen** sind die Eingabeschnittstelle des Chips und stehen in `tests/board/fw_upload/NVRAM.md` (Abschnitt Gegenüberstellung). Weitere Schlüssel (Temperatur, Tastgrad u. a.) kommen bei Bedarf als eigener Block dazu, jeweils mit Quelle.

## 3. Stand

- **Zwei von 27 Schlüsseln tragen einen entschiedenen Wert** (Projektinhaber, 2026-12-17): `macaddr = 02:ED:00:00:00:01` und `ccode = de`. Alle übrigen 25 Schlüssel und **alle Meta-Angaben** (`quelle_art`, `quelle`, `begruendung`, `hf_geprueft`) stehen auf OFFEN. `python3 tools/nvram_b.py check docs/compliance/nvram-b.params` meldet **69 offene Punkte** (Exit-Code 1). Es gibt **keinen verwendbaren eigenen NVRAM**. Eingabeblatt für die Gruppe-A-Punkte: `nvram-gruppe-a-eingaben.md`.
- Es wurde **kein Wert** aus den Herstellerdateien oder geschätzt eingetragen; die zwei entschiedenen Werte sind Entscheidungen des Projektinhabers. Wo ein Messwert oder eine Dokumentenstelle im Repository fehlt, steht OFFEN.
- Funkbetrieb bleibt gesperrt, bis alle Blöcke belegt sind, die Messungen durch den Projektinhaber vorliegen und die Lizenzfrage der Chip-Firmware geklärt ist (Variante B löst nur die NVRAM-Seite).

**Prüfung `tools/nvram_b.py` (2026-12-23, nur lokal, ohne Hardware):** Das Werkzeug kennt keine Gruppen. `check` zählt jeden Schlüssel und jede Meta-Angabe, die OFFEN ist (69 Punkte in 11 Blöcken, Exit-Code 1); `build` bricht bei jedem offenen Punkt ab. Gruppe-B-Punkte (`sendeleistung` 10, `kalibrierkurve` 7, `kanalbelegung` 6 und der Messanteil von `takt`, `antenne`, `empfang`) blockieren daher **die Erzeugung eines NVRAM-Abbilds**, nicht den Bau der Firmware: `firmware/CMakeLists.txt` nimmt die Soll-Kopfdatei nur optional (`EDGE_BLOB_REF_HEADER`, Standard leer), Host-Tests und Netz-Port-Bau laufen ohne sie.

**Zurückgestellt für den privaten Einsatz (2026-12-23):** Gruppe B (HF-Messungen, Messmittel, Labor) ist privat nicht verfügbar. Die Punkte bleiben OFFEN; es werden keine Werte erfunden. Lizenz, Rechtekette und CE/FCC (Punkt 3) sind ebenfalls zurückgestellt, siehe `dependency-independence/OFFENE-PUNKTE.md` Abschnitt 0.

## 4. Was der Projektinhaber messen oder beschaffen muss

| Punkt | Warum | Womit |
|---|---|---|
| Antennenbestückung und -gewinn | EIRP-Rechnung | Sichtprüfung, Datenblatt der Antenne |
| Ausgangsleistung je Standard (b, g, n) | Blöcke `sendeleistung` und `kalibrierkurve` | Leistungsmessung am Antennenanschluss oder abgestrahlt |
| Frequenzgenauigkeit | Block `takt` | Spektrumanalysator |
| Reaktion auf belegte Kanäle | Block `kanalbelegung` | Messaufbau nach EN 300 328 oder Verzicht durch Leistung unter 10 dBm |
| Bedeutung und Wert der Schlüssel `logen_mode`, `noise_cal_*`, `boardflags` | Blöcke `takt`, `empfang`, `platine` | Dokumentation des Chipherstellers (nicht vorhanden `[UNBEKANNT]`) oder Verzicht auf den Schlüssel, wenn die Firmware ohne ihn arbeitet (nur am Chip prüfbar) |

## 5. Ablauf bis zur Verwendung

1. Block für Block ausfüllen (`quelle_art`, `quelle`, `begruendung`, Werte, `hf_geprueft`).
2. `python3 tools/nvram_b.py check docs/compliance/nvram-b.params` bis Exit-Code 0.
3. `python3 tools/nvram_b.py build … --out nvram.bin --ref-header ref.h` (siehe `wlan-entkopplung.md`, Abschnitt 5).
4. Bereich bauen, Firmware mit `-DEDGE_BLOB_REF_HEADER=…` bauen.
5. Erst dann ein freigegebener, begrenzter Funkversuch (eigener Plan, nicht Teil dieses Dokuments).
