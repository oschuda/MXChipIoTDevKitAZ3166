# ADR-08: Lizenzpolitik

**Status:** MIT, öffentliche Open-Source-Freigabe für den eigenen Code (Entscheidung des Projektinhabers 2026-12-17, ersetzt D6 vom 2026-12-14). Regeln 1–4 und 6 angenommen (D5), Regel 5 bestätigt und um Option 1, Variante B und Option 3a ergänzt. · **Stand:** 2026-12-17

## Kontext

Externe Komponenten haben unterschiedliche Lizenzen. Das Referenzprojekt enthält WLAN-Binärdateien ohne geklärte Lizenz (REF-004). Der Code entsteht Clean-Room. Die Prüfung DI-02 (Lizenz- und Nutzungsrechtsprüfung, 2026-12-17) fand drei Widersprüche, die diese Fassung beseitigt: „proprietär, intern“ (Kopf, D6) gegen „noch nicht festgelegt“ (Regel 1), ein öffentliches Remote gegen die Absicht „intern“, und ein NVRAM mit widersprüchlicher Lizenz.

## Regeln

**Regel 1: Eigener Code.** Lizenz ist die **MIT-Lizenz**, Datei `LICENSE` im Wurzelverzeichnis. Rechteinhaber: **Erik Denzler, Evolved Digital**, Jahr 2026. Das Repository bleibt **öffentlich**; das ist eine bewusste Open-Source-Freigabe. Die MIT-Lizenz gilt für den eigenen Code, **nicht** für Fremdkomponenten (`firmware/third_party/`, siehe `THIRD-PARTY-NOTICES`) und **nicht** für die Herstellerdateien des WLAN-Chips (Regel 5).

**Regel 2: Linken in die Firmware.** Erlaubt sind permissive Lizenzen: MIT, BSD-3-Clause, Apache-2.0. Copyleft (GPL) ist nicht erlaubt in Komponenten, die ins Firmware-Binary gelinkt werden. Ausnahme: Laufzeitbibliotheken mit Ausnahmeklausel, nach Einzelprüfung. Einzelprüfung für `newlib` und die GCC-Startobjekte: `docs/compliance/laufzeit-lizenzen.md`.

**Regel 3: Werkzeuge.** GPL-Werkzeuge (gcc, openocd, dfu-util) sind erlaubt, da sie nicht ins Binary gelangen. Lizenz nach Installation prüfen (`docs/abhaengigkeiten.md`, Abschnitt 3).

**Regel 4: Referenz-Code.** Nur lesen. Kein Kopieren von Quelltext. Fakten (Pins, Adressen, Register) werden mit Quelle dokumentiert. Nachweis für den WLAN-Treiber: `docs/compliance/bcm43362-clean-room.md`.

**Regel 5: Binärdateien.** Vorkompilierte Dateien (WLAN-Firmware, `libwiced_sdk_bin.a`) werden **nicht** in den Quellcode- oder Build-Baum übernommen und stehen **nicht** unter der MIT-Lizenz des Projekts. Jede Integration braucht eine ausdrückliche Einzelfreigabe in diesem ADR. Voraussetzung ist der Herstellerlizenztext. Eine Einzelfreigabe besteht nicht. Die für `libwiced_drivers.a` aus Mbed OS vom 2026-12-31 ist aufgehoben (siehe E3).

**Regel 6: Keine Cloud-Komponenten.** Siehe Projektvorgabe.

## Entscheidungen vom 2026-12-17

### E1: MIT und Rechteinhaber

- Lizenz des eigenen Codes: MIT. `LICENSE` enthält den unveränderten Standardtext mit „Copyright (c) 2026 Erik Denzler, Evolved Digital“.
- Quelldateien tragen keinen eigenen Lizenzkopf. Die Lizenz gilt über `LICENSE` für das ganze Repository, soweit eine Datei oder ein Ordner nichts anderes sagt (`firmware/third_party/`).

### E2: KI-Beteiligung und `Co-authored-by`

- Teile des Codes wurden **KI-gestützt erzeugt**. **Architektur, Spezifikation, Review, Tests und Freigabe** liegen bei Erik Denzler, Evolved Digital.
- Die bestehenden Commits (bis `34512e4`, 43 Commits mit KI-Mitautorenzeile) bleiben **unverändert**. Die Historie wird nicht umgeschrieben.
- Künftige Commits tragen **keine** KI-`Co-authored-by`-Zeile.
- Offen (nicht Teil dieser Entscheidung): ob und wie die KI-Beteiligung Schutzfähigkeit und Rechtekette berührt (DI-02, F16). Die Entscheidung des Projektinhabers legt fest, wer das Ergebnis verantwortet, sie ersetzt keine juristische Auskunft. Fakten und offene Punkte: `docs/compliance/ki-beteiligung.md`.

### E3: Chip-Firmware `43362A2_bin.c`, Option 1

- Die Datei wird **nicht nachgebaut** und **nicht** unter MIT veröffentlicht. Sie ist **nicht Teil** des MIT-Quellbaums. Sie war nie im Index oder in der Historie (geprüft 2026-12-17: keine Datei `43362A2*` in allen Referenzen), `.gitignore` sperrt sie.
- Bezug **extern**: Der Projektinhaber beschafft sie selbst aus der Herstellerquelle, bereitet sie mit `tests/board/fw_upload/blob_vorbereiten.py` außerhalb jedes Git-Verzeichnisses auf und legt sie im Flash-Bereich ab (Sektoren 6 und 7). Die Firmware prüft Länge und SHA-256 (`firmware/sys/sys_blob.c`), sonst bleibt das Netz aus.
- **Schnittstelle:** Der Treiber `bcm_drv` bekommt Firmware und NVRAM nur als Zeiger. Die Geräteschicht holt sie über den Rückruf `blob` in `sys_netapp`. Im **Test** ersetzen erfundene Daten (`sys_blob_check_ref`, `chip_sim`) die Herstellerdatei. Alle Host-Tests laufen ohne die Datei. Einzelheiten: `docs/compliance/wlan-entkopplung.md`.
- Die Lizenzfrage für die Herstellerdatei bleibt offen (DI-02, F1 bis F3). Option 1 beseitigt sie nicht, sie verhindert nur, dass die Datei im MIT-Repository landet.

**Ergänzung 2026-12-31, zweite Chip-Firmware (Weg B):** Als zweite Chip-Firmware ist `43362A2` in Version 5.90.230.24 zugelassen (215 312 Byte, SHA-256 `bf861ab4a3fcae44abe44e78ab93b9f32b9cdb2fce5f720fa8c19cbc537f0174`).

- **Herkunft:** `libwiced_drivers.a` für `TARGET_WIO_EMW3166` aus Mbed OS 6.17.0 (3 071 406 Byte, SHA-256 `aad283f694c5e6d120ff7f1f9b6842f93f091912736b19a1a855ef5ef790965c`), Permissive Binary License 1.0. Ihr Text erlaubt die Weitergabe der **unveränderten** Bibliothek in Binärform mit Lizenztext. Über Teile daraus sagt er nichts.
- **Bezug (Entscheidung des Projektinhabers 2026-12-31):** nur **extern**. Die Bibliothek liegt weder im Repository noch in seiner Historie. Der Anwender lädt sie selbst herunter, `tools/chipfw_from_lib.py` prüft sie und entnimmt die Chip-Firmware auf seinem Rechner. Eine frühere Entscheidung vom selben Tag, sie beizulegen, ist damit aufgehoben.
- **Weg A, dritte Chip-Firmware:** 5.90.230.10 (208 660 Byte, SHA-256 `390cf25532da2549e6d013432b86eed4e07b10e817f6bdb972001b6657ef54ee`) aus dem Werksbestand im externen Flash. Sie wird nur gelesen und nicht weitergegeben. Ein Lizenztext liegt nicht vor `[UNBEKANNT]`.
- **Offen:** Ob Entnahme, Aufspielen und Weitergabe eines eingerichteten Boards von der Lizenz gedeckt sind, sagt ihr Text nicht ausdrücklich `[UNBEKANNT]`. Sie verlangt für Entwicklungspakete eine Datei `DEPENDENCIES`, die es in Mbed OS 6.17.0 nicht gibt. Vor einer kommerziellen Weitergabe juristisch prüfen. Einzelheiten: `docs/compliance/chip-firmware-extern.md`.
- **Kalibrierdaten:** werden nicht mitgeliefert. Das Board liest sie aus seinem eigenen Werksbestand (`sys_blob_load`) und prüft die Prüfsumme. Die Kalibrierdaten derselben Bibliothek gehören zu einem anderen Board und werden nicht verwendet.
- **Stand:** am Host und an einem Board geprüft. Einzelheiten: [Plan](../plan-weitergebbare-chipfirmware.md).

### E4: NVRAM, Variante B

- Die widersprüchlich lizenzierte Vorlage (`wifi_nvram_image.h`: Apache-2.0 im Kopf, „proprietär“ für dieselben Werte) wird **nicht übernommen** und nicht als Grundlage kopiert.
- Ersatz: ein **eigener NVRAM-Stand**. Jeder Parameterblock hat Herkunft (Board-Dokumentation, eigene Messung oder zulässige Spezifikation), Begründung und einen HF-/Regulatorik-Prüfpunkt. Vorlage, Regeln und Werkzeug: `docs/compliance/nvram-variante-b.md`.
- **Stand:** Die Vorlage ist angelegt. Entschieden sind zwei Werte (`macaddr = 02:ED:00:00:00:01`, `ccode = de`, 2026-12-17); **alle übrigen Werte und alle Meta-Angaben sind OFFEN**. Es gibt noch keinen verwendbaren eigenen NVRAM. Es wird **keine** Lizenzanfrage an MXCHIP oder Infineon gestellt (Entscheidung 2026-12-17, `docs/adr/gate-entscheidungen.md`, D12). Funkbetrieb bleibt gesperrt, bis jeder Block belegt ist und die Messung durch den Projektinhaber vorliegt.

### E5: Zukunftspfad, Option 3a

- Als **optionaler Ausstiegspfad für eine künftige Hardware-Revision**: ein externes WLAN-Modem-Modul mit fertiger Firmware als Blackbox, angebunden über UART oder SPI. Dann entfallen Chip-Firmware, NVRAM und der eigene Chiptreiber im Projekt; der Hersteller des Moduls trägt Firmware, NVRAM und Funkzulassung.
- Keine Entscheidung zur Umsetzung. Voraussetzung wäre eine neue Hardware (der AZ3166 hat den Chip fest verbaut) und ein Modul mit klaren Lizenz- und Zulassungsbedingungen.

## Lizenzstand (geprüft)

| Komponente | Lizenz | Quelle | Status |
|---|---|---|---|
| **Eigener Code** | MIT, Copyright (c) 2026 Erik Denzler, Evolved Digital | `LICENSE` | [BEWIESEN] |
| ThreadX | MIT | Lizenzdatei `eclipse-threadx/threadx` | [BEWIESEN] |
| NetX Duo | MIT | Lizenzdatei `eclipse-threadx/netxduo` | [BEWIESEN] |
| SampleX | MIT | Lizenzdatei `eclipse-threadx/samplex` | [BEWIESEN] |
| iot-devkit | MIT | Lizenzdatei (Microsoft, Eclipse Foundation) | [BEWIESEN] |
| devkit-sdk | MIT | Lizenzdatei `microsoft/devkit-sdk` | [BEWIESEN] |
| ELL | MIT | Lizenzdatei `microsoft/ELL/LICENSE.txt` | [BEWIESEN] |
| Zephyr (Board-Dateien) | Apache-2.0 | GitHub-Metadaten | [BEWIESEN] |
| CMSIS (Core GCC) | Apache-2.0 | SPDX-Kennung im Header von `cmsis_gcc.h` | [BEWIESEN] (nicht im Bau) |
| STMicroelectronics-Header (`nau88c10.h` u. a.) | BSD-3-Clause-artig | Header-Text | [BEWIESEN] (nicht im Bau) |
| lwIP 2.2.1 (`firmware/third_party/lwip/`) | BSD-3-Clause, eine nur eingebundene Kopfdatei mit eigenem freizügigem Text | `COPYING` und alle Dateiköpfe geprüft, siehe `NOTICE.md` | [BEWIESEN] |
| ST-Treiber HTS221, LSM6DSL, LIS2MDL | BSD-3-Clause | Köpfe, `st-mems/NOTICE.md`, `LICENSE-ST-lis2mdl-pid.txt` | [BEWIESEN] |
| SSD1306 (bis 0.9.0, danach eigener Treiber) | MIT | bis 0.9.0 `ssd1306/LICENSE`, `LICENSE-4ilo.md` | [BEWIESEN] |
| `newlib` (11 Objekte im Bau mit newlib 4.5.0), GCC-Startobjekte | siehe `docs/compliance/laufzeit-lizenzen.md` | Quelltextköpfe | [BEWIESEN] soweit dort angegeben |
| `libwiced_drivers.a` aus Mbed OS 6.17.0 (extern, nicht beigelegt) | Permissive Binary License 1.0, nur unverändert in Binärform | Lizenztext, Git-Kennungen verglichen | [BEWIESEN], offene Fragen siehe E3 |
| WLAN-Firmware `43362A2_bin.c` 5.90.230.38 | **unbekannt**, nicht Teil des Repositorys (E3) | kein Lizenzhinweis im Blob | [UNBEKANNT] |
| NVRAM-Vorlage `wifi_nvram_image.h` | **widersprüchlich**, ersetzt durch Variante B (E4) | Köpfe in `board/AZ3166` und `board/MK3166` | [WIDERSPRUCH] |
| WICED-Bibliothek `libwiced_sdk_bin.a` | **unbekannt** | keine LICENSE-Datei | [UNBEKANNT] |

Das Flash-Backup auf dem Pi enthält die Herstellerfirmware samt RF-Treiber-Image. Es wird nicht ins Repository übernommen und nichts daraus extrahiert.

## Folgen

- Jede Auslieferung legt `LICENSE` und `THIRD-PARTY-NOTICES` bei.
- Herstellerdateien werden nie mitgeliefert, solange kein Lizenztext sie erlaubt.
- Der Gate G-B (Lizenznachweis für Herstellerdateien) bleibt für Firmware und alles Funkrelevante offen.

## Offene Fragen

1. ~~Lizenz des eigenen Codes festlegen.~~ Erledigt 2026-12-17: MIT (E1).
2. Herkunft und Lizenz der WLAN-Binärdateien klären. Quelle: Hersteller des Chips (Broadcom, Cypress bzw. Infineon), MXCHIP. Bis dahin ist die Datei **nicht** Teil des Repositorys, und ein Funkbetrieb braucht eine eigene Einzelfreigabe.
3. ~~Lizenzdateien einzelner ST-Treiber prüfen.~~ Erledigt: Köpfe und Volltext sind belegt (`THIRD-PARTY-NOTICES`).
4. Eigener NVRAM-Stand (Variante B): Werte und Messung stehen aus, siehe `docs/compliance/nvram-variante-b.md`.
5. Rechtliche Folgen der KI-Beteiligung (DI-02, F16): nicht Gegenstand dieses ADR.
