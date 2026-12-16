# ADR-08: Lizenzpolitik

**Status:** Regeln 1–4 und 6 durch Nutzer angenommen, Lizenz eigener Code proprietär/intern (2026-12-14, D5/D6). Regel 5 bestätigt. · **Stand:** 2026-12-14

## Kontext

Externe Komponenten haben unterschiedliche Lizenzen. Das Referenzprojekt enthält WLAN-Binärdateien ohne geklärte Lizenz (REF-004). Der Code soll Clean-Room entstehen.

## Regeln

**Regel 1: Eigener Code.** Lizenz ist noch nicht festgelegt. Freigabe nötig (offene Frage 1).

**Regel 2: Linken in die Firmware.** Erlaubt sind permissive Lizenzen: MIT, BSD-3-Clause, Apache-2.0. Copyleft (GPL) ist nicht erlaubt in Komponenten, die ins Firmware-Binary gelinkt werden. Ausnahme: Laufzeitbibliotheken mit Ausnahmeklausel, nach Einzelprüfung.

**Regel 3: Werkzeuge.** GPL-Werkzeuge (gcc, openocd, dfu-util) sind erlaubt, da sie nicht ins Binary gelangen. Lizenz nach Installation prüfen (`docs/abhaengigkeiten.md`, Abschnitt 3).

**Regel 4: Referenz-Code.** Nur lesen. Kein Kopieren von Quelltext. Fakten (Pins, Adressen, Register) werden mit Quelle dokumentiert.

**Regel 5: Binärdateien.** Vorkompilierte Dateien (WLAN-Firmware, `libwiced_sdk_bin.a`) werden **nicht** in den Quellcode- oder Build-Baum übernommen. Nutzer-Entscheidung 2026-12-14. Sie dürfen nur in einer isolierten Quellenanalyse untersucht werden. Jede Integration braucht eine ausdrückliche Einzelfreigabe in diesem ADR. Voraussetzung ist der Herstellerlizenztext.

**Regel 6: Keine Cloud-Komponenten.** Siehe Projektvorgabe.

## Lizenzstand (geprüft)

| Komponente | Lizenz | Quelle | Status |
|---|---|---|---|
| ThreadX | MIT | Lizenzdatei `eclipse-threadx/threadx` | [BEWIESEN] |
| NetX Duo | MIT | Lizenzdatei `eclipse-threadx/netxduo` | [BEWIESEN] |
| SampleX | MIT | Lizenzdatei `eclipse-threadx/samplex` | [BEWIESEN] |
| iot-devkit | MIT | Lizenzdatei (Microsoft, Eclipse Foundation) | [BEWIESEN] |
| devkit-sdk | MIT | Lizenzdatei `microsoft/devkit-sdk` | [BEWIESEN] |
| ELL | MIT | Lizenzdatei `microsoft/ELL/LICENSE.txt` | [BEWIESEN] |
| Zephyr (Board-Dateien) | Apache-2.0 | GitHub-Metadaten | [BEWIESEN] |
| CMSIS (Core GCC) | Apache-2.0 | SPDX-Kennung im Header von `cmsis_gcc.h` | [BEWIESEN] |
| STMicroelectronics-Header (`nau88c10.h` u. a.) | BSD-3-Clause-artig | Header-Text | [BEWIESEN] |
| lwIP 2.2.1 (`firmware/third_party/lwip/`) | BSD-3-Clause, eine nur eingebundene Kopfdatei mit eigenem freizügigem Text | `COPYING` und alle Dateiköpfe geprüft, siehe `NOTICE.md` | [BEWIESEN] |
| WLAN-Firmware `43362A2_bin.c` | **unbekannt** | kein Lizenzhinweis im Blob | [UNBEKANNT] |
| WICED-Bibliothek `libwiced_sdk_bin.a` | **unbekannt** | keine LICENSE-Datei | [UNBEKANNT] |

## Gate vor Phase 2 (offen, Stand 2026-12-14)

Laut `PROJEKTPLAN.md` soll ADR-08 vor Phase 2 abgeschlossen sein. Entschieden am 2026-12-14 durch den Nutzer: Regeln 1–4 und 6 angenommen (D5), Lizenz des eigenen Codes proprietär/intern (D6, offene Frage 1 erledigt). Regel 5 war bereits bestätigt. Die WLAN-Lizenz (offene Frage 2) bleibt offen, der WLAN-Pfad bleibt gesperrt (D7). Die Prüfung der ST-Treiber-Lizenzen (offene Frage 3, D8) steht vor deren Übernahme ins Repo aus. Entscheidungen und Begründung: `docs/adr/gate-entscheidungen.md`.

Das Flash-Backup auf dem Pi enthält die Herstellerfirmware samt RF-Treiber-Image. Es wird nicht ins Repository übernommen und nichts daraus extrahiert.

## Offene Fragen

1. Lizenz des eigenen Codes festlegen (Vorschlag: proprietär, intern).
2. Herkunft und Lizenz der WLAN-Binärdateien klären. Quelle: Hersteller des Chips (Broadcom, Cypress bzw. Infineon), MXCHIP. Bis dahin ist der WLAN-Pfad für Build und Phase 4 gesperrt.
3. Die Lizenzdateien einzelner ST-Treiber im Repository vor der Übernahme prüfen.
