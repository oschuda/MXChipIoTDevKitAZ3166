# Offene Punkte und Unsicherheiten (DI-01, DI-02)

**Stand:** 2026-12-17 auf Basis `f9e450c` · Sammelstelle für alles, was nach DI-01 und DI-02 noch **nicht belegt oder nicht entschieden** ist. Technische Nutzbarkeit und rechtlicher Status stehen getrennt. Keine Rechtsberatung. Kennzeichnung: `BEWIESEN`, `PLAUSIBEL`, `UNBEKANNT`.

## 0. Für den privaten Einsatz zurückgestellt (Vermerk 2026-12-23, Projektinhaber)

Das Projekt wird zunächst **nur privat** betrieben. Zurückgestellt heißt: **nicht bearbeitet und nicht geklärt**, nicht „erledigt“. Keine Rechtsberatung; die Aussagen unten sind keine Rechtsbewertung.

| Punkt | Inhalt | Stand für den privaten Einsatz |
|---|---|---|
| **Punkt 3: Lizenz, Rechtekette, CE/FCC** | Lizenz der Chip-Firmware (F1 bis F3, D12: keine Anfrage), NVRAM-Einordnung (F4, F5), WICED-Vereinbarung (F6), Rechtekette der MIT-Erteilung und KI-Beteiligung (F15, F16), CE-/FCC-Bezug eigener Firmware und eigenes NVRAM | **zurückgestellt**, keine Anfrage, keine Prüfung; alle Zeilen in Abschnitt 1 bleiben offen |
| **NVRAM Gruppe B** (HF-Messung) | Ausgangsleistung je Standard (`sendeleistung`, `kalibrierkurve`), Frequenzgenauigkeit (`takt`), Antennengewinn `ag0`, Reaktion auf belegte Kanäle (`kanalbelegung`), HF-Prüfungen `hf_geprueft` | **nicht verfügbar / zurückgestellt**: Messmittel (Leistungsmessung, Spektrumanalysator) und Labor stehen privat nicht zur Verfügung. **Es werden keine HF-Werte eingetragen, geschätzt oder aus Herstellerdateien übernommen** |

Was die Zurückstellung **nicht** ändert:
- Der Funkbetrieb mit der Herstellerfirmware bleibt **nicht freigegeben** (Gate G-B, D12). Eine Freigabe braucht eine eigene, ausdrückliche Entscheidung mit Ziel.
- Ohne Gruppe B gibt es **keinen verwendbaren eigenen NVRAM** (`nvram_b.py build` bricht ab, siehe `../nvram-variante-b.md` Abschnitt 3). Das ist eine Sperre des NVRAM-Wegs, nicht des Host-Builds (Prüfung 2026-12-23).
- Die Grenze unter 10 dBm Strahlungsleistung (EN 300 328, `tests/board/fw_upload/NVRAM.md` Punkt 2) bleibt eine Auflage für jeden späteren Funkversuch.
- Gruppe C (Herstellerdokumentation) bleibt wegen D12 ohne belegte Quelle.

## 1. Rechtlich offen

| Nr. | Punkt | Stand | Dokument |
|---|---|---|---|
| F1 bis F3 | Nutzung, erneutes Laden und Weitergabe der Chip-Firmware (`43362A2_bin`, 213 732 Byte, `bdda2ad3…`) | **keine Lizenz belegt**; Datei nicht im Repository und nicht unter MIT. **Es wird keine Anfrage an Hersteller gestellt** (Entscheidung 2026-12-17); die Frage bleibt damit offen | `DI-02-Lizenzmatrix.md`, `../wlan-entkopplung.md` |
| F4, F5 | NVRAM: Einordnung (Programm oder Datei, § 69e UrhG nicht pauschal) und Widerspruch Apache gegen „proprietär“ | offen; Vorlage ersetzt durch Variante B, die **noch keinen** Wert enthält | `../nvram-variante-b.md` |
| F6 | WICED-SDK-Vereinbarung | nicht vorhanden | `DI-02-Lizenzmatrix.md` |
| F7 | Clean-Room des WLAN-Treibers | Textvergleich erfolgt; **kein klassischer Clean-Room**, Vorwissen nicht ausschließbar | `../bcm43362-clean-room.md` |
| F8 | Infineon-AIROC-Alternativen | nicht bewertet; Fakt: Infineon-Ressourcen unter PBL 1.0 sind für andere Chips | `../bcm43362-clean-room.md`, Abschnitt 7 |
| F11 | Herkunft der Schrift `Font_6x8` | nicht belegt | `DI-02-Lizenzmatrix.md` |
| F12 | Werbeklausel in `_ctype_` | vorsorglich erfüllt; Rechtswirkung der Rücknahme von 1999 für diese Datei offen | `../laufzeit-lizenzen.md`, Abschnitt 4 |
| F15, F16 | Entstehungsumstände und KI-Beteiligung | Faktenlage dokumentiert, Beurteilung **offen** | `../ki-beteiligung.md` |
| neu | `wifi-host-driver`: Apache-2.0-Köpfe, Infineon-EULA und PBL 1.0 im selben Archiv | widersprüchlich, nur gelesen, nichts übernommen | `../bcm43362-clean-room.md`, Abschnitt 7 |

## 2. Technisch und nachweisseitig offen

| Punkt | Stand |
|---|---|
| Kompilierte `libc_nano`-Objekte und Startobjekte gegen die Quelle verglichen | **nicht erfolgt** (kein Neubau, kein Binärvergleich). Köpfe der **Quellen** sind belegt (newlib 3.3.0, Arm-Quelle 10.3.1) |
| Quelldatei von `memchr`, `memcmp`, `memmove`, `memset` | abgeleitet (Größe und Auswahllogik), nicht aus dem ELF belegt |
| `memcmp`, `memset`, `memmove`: kein Dateikopf | nur Sammelhinweis `COPYING.NEWLIB`; Autor `UNBEKANNT` |
| Zuordnung der installierten Pakete zu Quellpaketen | Ubuntu-Quellpakete `newlib 3.3.0-1.3` und `gcc-arm-none-eabi 10.3-2021.07-4` gelesen; die GPG-Signatur der `.dsc`-Dateien wurde nicht geprüft |
| Linux-`brcmfmac`: früher gelesene Fassung | `UNBEKANNT`; Vergleich mit `v6.6` |
| Messnachweise (`nachweise`) | aus dem Bau von `34512e4`, Abbilder bitgleich zu `f9e450c`; außerhalb des Repositorys beim Projektinhaber |
| Funkbetrieb mit echter Firmware | **nicht erprobt und nicht freigegeben**; bisher Start und drei Abfragen am Board |
| NVRAM Variante B | 11 Blöcke, 27 Schlüssel, 2 Werte entschieden (`macaddr`, `ccode`), **69 offene Punkte**; benötigt Datenblatt-Angaben, HF-Messungen und Herstellerdokumentation |
| Eigener SHA-256 (`sys_sha256.c`) gegen „etablierte Bibliothek“ (DI-05) | **entschieden 2026-12-17 (D9): eigene Umsetzung bleibt.** Herkunftsprüfung gegen andere Umsetzungen nicht gemacht |
| Optimierung: Release `-O3` (CMake-Standard), Größenmessung M-3 mit `-Os` | Zahlen nicht vergleichbar; Regeln und Messung bei `-O3`, `-O2`, `-Os` in `../werkzeuge-und-build.md` (D10). Verhalten der `-O2`/`-Os`-Abbilder ungeprüft |
| `stlink-tools`, `dfu-util` | **erhoben 2026-12-17:** `stlink-tools` 1.7.0 (BSD-3-clause), `dfu-util` 0.9 (GPL-2.0+, LGPL-3), beide nur Versions- und Paketabfrage, im Projekt nicht benutzt |

## 3. KI-Beteiligung (DI-02 F16), Kurzfassung

43 von 44 Commits tragen eine KI-Mitautorenzeile; `f9e450c` nicht. Die Historie bleibt unverändert, künftige Commits tragen keine solche Zeile. Verantwortung für Architektur, Spezifikation, Review, Tests und Freigabe: Projektinhaber (ADR-08 E2). **Offen:** Schutzfähigkeit einzelner KI-erzeugter Teile, Rechtekette der MIT-Erteilung, Prüfumfang, Zuordnung je Datei. Einzelheiten: `../ki-beteiligung.md`.

## 4. Flash und Restore: Voraussetzungen, bevor ein Skript oder ein Board-Test möglich ist

Es fand kein Hardwarezugriff statt. Die Aussagen stammen aus dem Backup-Abzug (nur gelesen), dem Linker-Skript und dem Code.

| Punkt | Stand |
|---|---|
| Freie Sektoren im Herstellerabzug | nur Sektor 2 (16 KB) und Sektor 9 (128 KB), zusammen 144 KB, **nicht zusammenhängend**. Alle übrigen Sektoren tragen Herstellerdaten (`BEWIESEN`); die Deutung als Bootloader, Anwendung und Images ist `PLAUSIBEL` |
| Bedarf des Projekts | Netz-Abbild 108 996 Byte (bis `0x0801A9C4`, Sektoren 0 bis 4), Blob-Bereich 262 144 Byte (`0x08040000`, Sektoren 6, 7), Konfiguration Sektoren 10, 11. Umlegen in freie Sektoren ist **nicht möglich** |
| Folge | Option A (Werksfirmware überschreiben) ist der einzige praktikable Weg; Bootloader und Anwendung gehen auf dem Board verloren, der Rückweg ist nur ST-LINK plus Backup. Option D (Bootloader erhalten) setzt eine Analyse des Bootloaders voraus, die ADR-06 bisher ausschließt |
| Backup | interner Flash vollständig (1 048 576 Byte, SHA-256 `495b6cf9…`). **Fehlt:** zweite Kopie außerhalb des Build-Rechners, Optionsbytes als Datei, OTP, externer SPI-Flash des Moduls (2 MB laut Datenblatt, nicht gesichert) |
| Restore | Sektor-0-Weg mehrfach ausgeführt und mit `verify_image` geprüft; danach nicht beobachtet, dass die Herstellerfirmware startet. `--full` **nie ausgeführt**; Teil-Restores gibt es nicht |
| Voraussetzungen für einen risikoarmen Restore-Test | zweite Backup-Kopie mit Prüfsumme; stabile Stromversorgung (Unterspannung des Build-Rechners in Schritt E beobachtet, `0x50005`; Stand 2026-12-21: bessere Versorgung gemeldet, lesende Abfrage zeigt weiter `0x50005`/`0x50000`, also nicht nachgewiesen behoben, und auch ein Wert `0x0` allein gibt nichts frei); Optionsbytes und OTP lesend sichern; Teil-Restore-Skript für Sektoren 0 bis 4, 6, 7, 10, 11; Sektorraster gegen RM0402 bestätigen; ein Restore-Test, nach dem die Herstellerfirmware startet; Rettungsweg über ST-LINK; Löschzeit der 128-KB-Sektoren messen |
| Neue Skripte | `tools/flash.sh` erlaubt nur ≤ 16 KB ab `0x08000000`; für den Blob-Bereich und das Netz-Abbild fehlen Skripte (ein Entwurf liegt nur als Beschreibung vor, nicht im Repository) |
| Konfigurationsspeicher | Der Code löscht beim Speichern die Sektoren 10, 11. Dort liegen Herstellerdaten; das Löschen braucht eine bewusste Freigabe |
| Freigaben | Jeder Flash-, Restore- und SWD-Zugriff braucht eine ausdrückliche Freigabe des Projektinhabers mit Ziel; sie ersetzt keine Lizenzklärung |

## 5. Entscheidungen, die beim Projektinhaber liegen

- ~~Versand der Anfrage an MXCHIP und Infineon~~ **entschieden am 2026-12-17: keine Anfrage.** Folge: Gruppe C des NVRAM (Herstellerdokumentation) und die Lizenzklärung der Chip-Firmware bleiben ohne belegte Quelle offen.
- Option A oder D für den Flash-Pfad; ob eine Bootloader-Analyse erlaubt wird.
- Ob eine fachkundige Prüfung zu F4, F5, F12 (Werbeklausel), F15, F16 und zur WHD-Lizenzlage beauftragt wird.
