# DI-02: Lizenzmatrix

> **Vermerk 2027-01-01:** Bewertung vom 2026-12-17, seitdem nicht neu erstellt. Geändert haben sich vor allem: Der fremde Displaytreiber samt Schrift ist entfallen (0.10.0), die WLAN-Chip-Firmware kommt vom eigenen Board oder aus Mbed OS (ADR-08, E3), gebaut wird mit GCC 14.2.1 und newlib 4.5.0. Aktuelle Komponenten und Lizenzen: [abhaengigkeiten.md](../../abhaengigkeiten.md). Keine Rechtsberatung.

Projekt HomeSphere.EdgeNode · Stand 2026-12-17 · Basis: `main` `f9e450c` (Fortschreibung; Erstfassung `34512e4`), DI-01-Ergebnisse im selben Ordner · Geschrieben für: den Projektinhaber, intern, als Vorlage für eine mögliche rechtliche Prüfung

**Fortschreibung 2026-12-17 auf Stand `f9e450c`.** Die Erstfassung (Stand `34512e4`) liegt unverändert in `archiv-34512e4/`. Seitdem gelten: eigener Code unter MIT, Rechteinhaber Erik Denzler, Evolved Digital (ADR-08 E1); `THIRD-PARTY-NOTICES`; Laufzeitprüfung (`../laufzeit-lizenzen.md`); Clean-Room-Doku (`../bcm43362-clean-room.md`); Entkopplung und NVRAM-Vorlage (`../wlan-entkopplung.md`, `../nvram-variante-b.md`); KI-Faktenlage (`../ki-beteiligung.md`). Geändert sind die mit **[neu]** markierten Stellen; offene Punkte sind gesammelt in `OFFENE-PUNKTE.md`.

**Wichtig:** Das ist eine technische Zusammenstellung, keine Rechtsberatung. Die Spalte „Rechtlicher Freigabestatus“ ist ein **Projektstatus** auf Grundlage der im Repository und in den Paketdateien gefundenen Texte. Er ersetzt keine juristische Bewertung. Wo ein Text fehlt, gilt: nicht freigegeben, bis er vorliegt.

## 0. Begriffe

| Technische Evidenz | Bedeutung |
|---|---|
| `BEWIESEN` | Text oder Prüfsumme in dieser Untersuchung gelesen oder nachgerechnet |
| `PLAUSIBEL` | aus Vermerken im Projekt oder allgemeinem Wissen abgeleitet, hier nicht am Text belegt |
| `UNBEKANNT` | nicht belegbar |

| Rechtlicher Freigabestatus | Bedeutung |
|---|---|
| `FREIGEGEBEN` | Lizenztext liegt vor und erlaubt diese Nutzung; Pflichten sind bekannt |
| `EINGESCHRÄNKT` | erlaubt unter Bedingungen, die in `DI-02-Nutzungsgrenzen.md` stehen |
| `NICHT_FREIGEGEBEN` | kein Nutzungsrecht belegt oder ausdrücklich ausgeschlossen |
| `UNKLAR` | Lage widersprüchlich oder nicht belegt, Klärung nötig |

**Die drei Nutzungsdimensionen:** **L** = lokale Nutzung (Entwicklung, Analyse, Host-Tests, Bau auf dem Arbeitsplatz oder Baurechner). **Z** = Laden und Verwenden auf dem Zielgerät (Board, auch zum Test). **W** = Weitergabe mit SDK oder als Firmwareauslieferung. „–“ heißt: Die Komponente kommt in dieser Dimension nicht vor.

**Freigaben im Projekt:** **Repo** = darf im Repository liegen. **HW** = darf für einen Hardwaretest auf das Board. **Dist** = darf ausgeliefert werden.

## 1. Komponenten und Identifikation

| ID | Komponente | Fundstelle, Version | Evidenz zur Identität | Lizenz | Lizenztext, Fundstelle | Rechteinhaber |
|---|---|---|---|---|---|---|
| K01 | BCM43362-Chip-Firmware 5.90.230.38 (`43362A2_bin.c`, 213 732 B, `bdda2ad3…`) | `eclipse-threadx/iot-devkit`, `MXChip/AZ3166/lib/wiced_sdk/binary_build/src/` | `BEWIESEN` (Herkunft, Größe, Prüfsumme, früher gelesen); Datei **jetzt nicht vorhanden** | **keine** | keiner. Das Repo steht unter MIT, für `wiced_sdk` gibt es keinen eigenen Text (`docs/phase2-vorbereitung.md`, 2.62 E) | `UNBEKANNT`. `PLAUSIBEL`: Broadcom, danach Cypress, danach Infineon; MXCHIP als Verteiler. Im Blob steht kein Vermerk |
| K02 | NVRAM, Fassung M (`wifi_nvram_image.h`, 1 066 B, `e2fca9d5…`) | `MXCHIP/mico-os`, `board/AZ3166`; bitgleich in `microsoft/devkit-sdk` | `BEWIESEN` (Herkunft, Prüfsumme); Datei **jetzt nicht vorhanden** | Kopf: Apache-2.0, **im selben Repo gleiche Werte unter `board/MK3166` als „Unpublished proprietary source code“ [WIDERSPRUCH]** | Kopf der Datei; Lage in `tests/board/fw_upload/NVRAM.md`, „Herkunft und Lizenz“ | MXCHIP (laut Kopf, 2017 bzw. 2016); Rechte an den Vorlagewerten des Chipherstellers `UNBEKANNT` |
| K03 | WICED-Unterlagen: `libwiced_sdk_bin.a` (492 828 B), WICED-Kopfdateien `lib/wiced_sdk/inc/` | `iot-devkit`, gleicher Ort | `BEWIESEN` (früher gelesen); nicht im Repo, nicht im Bau | **keine** im Verzeichnis; Vorlage der NVRAM-Datei im SDK: „Cypress, alle Rechte vorbehalten, Nutzung nur nach Lizenzvereinbarung des SDK“ (`NVRAM.md`) | Lizenzvereinbarung des SDK liegt **nicht** vor | Cypress (heute Infineon) laut Vermerk; MXCHIP für Anpassungen: `PLAUSIBEL` |
| K04 | Fremdquellen zum Lesen: Broadcom-/Cypress-nahe Treiber und Firmwarequellen (Apache NuttX `baa5099…`, Infineon `wifi-host-driver` `bd99da7b`, Linux `brcmfmac`, Zephyr, `iot-devkit`) | nicht im Repo. Nur Vermerke in `tests/host/chip_sim/README.md`, `docs/` | `PLAUSIBEL` (Vermerke); kein Textvergleich durchgeführt | NuttX Apache-2.0; **[neu]** `wifi-host-driver` gemischt: Apache-2.0 in 93 Quelldateien, Permissive Binary License 1.0 in 2 Ressourcendateien, Infineon-EULA als `LICENSE.txt` im Wurzelverzeichnis (`../bcm43362-clean-room.md`, Abschnitt 7); `brcmfmac` im Repo **nicht** vermerkt (öffentliche Angaben: ISC, nicht geprüft) | nicht im Repo | jeweilige Projekte |
| K05 | Infineon-AIROC-Alternativen (neuere WLAN-Chips samt Firmware und Treiberpaket) | nur Erwähnung in ADR-08 und Plan | `UNBEKANNT`: ob und welche Firmware zum BCM43362 oder zu einem Ersatz gehört, wurde nicht geprüft | `UNBEKANNT`. Einzige Recherche in dieser Untersuchung: Infineon nennt Pakete unter eigenen Lizenzvereinbarungen im Download; für den Host-Treiber stehen ISC und Apache-2.0 nebeneinander. Firmware-Bedingungen nicht gefunden | nicht erhoben | Infineon |
| K06 | lwIP 2.2.1 (Kern: IP, TCP, UDP, DHCP, DNS, ICMP, ARP) mit **zwei eigenen Korrekturen** in `mqtt.c` | `firmware/third_party/lwip/`, Commit `77dcd25a…` | `BEWIESEN`: 95 Prüfsummen stimmen mit `SHA256SUMS` | BSD-3-Clause | `COPYING` im Repo; Dateiköpfe: 92 von 94 Quelldateien tragen den Text. Ausnahmen siehe unten | Swedish Institute of Computer Science u. a. (Köpfe) |
| K07 | MQTT-Client aus lwIP (`apps/mqtt`) | gleiche Quelle, Kopf Erik Andersson | `BEWIESEN` (Hash, Kopf); **geändert**: Original `f0049a7c…`, hier `efda69f9…` | BSD-3-Clause | Dateikopf, `COPYING` | Erik Andersson, SICS |
| K08 | ST HTS221-Treiber (Feuchte, Temperatur), 1 Kopfdatei **geändert** (`USE_FULL_ASSERT_HTS221` auskommentiert) | `st-mems/`, Quelle `microsoft/devkit-sdk` Commit `a0267663…` | `BEWIESEN` (Köpfe, Hashes, Änderung dokumentiert) | BSD-3-Clause | vollständig im Dateikopf (gelesen) | STMicroelectronics, 2016 |
| K09 | ST LSM6DSL-Treiber (Beschleunigung, Gyro) | gleiche Quelle | `BEWIESEN` (Kopf, Hash); **Version `UNBEKANNT`** | BSD-3-Clause | vollständig im Dateikopf | STMicroelectronics, 2016 |
| K10 | ST LIS2MDL-Treiber (`lis2mdl_reg.c/.h`) | `st-mems/`, Quelle `STMicroelectronics/lis2mdl-pid`, Commit nicht vermerkt | `BEWIESEN` (Hash, Kopf); Stand `UNBEKANNT` | BSD-3-Clause. Kopf: „Copyright (c) 2021 STMicroelectronics… Lizenz in der Datei LICENSE; wo keine LICENSE mitkommt: AS-IS“ | Volltext in `st-mems/NOTICE.md`. **[neu]** Die Datei `LICENSE-ST-lis2mdl-pid.txt` liegt seit `f9e450c` im Repository (byte-gleich zum Original, SHA-256 `b54f36a4…`; `.gitignore`-Ausnahme); der Verweis im Kopf ist damit erfüllt | STMicroelectronics, 2019/2021 |
| K11 | SSD1306-Treiber (Code), ohne HAL, mit Port-Schnittstelle | `ssd1306/`, `afiskon/stm32-ssd1306` `5499db3a`, Ursprung 4ilo | `BEWIESEN` (Texte gelesen, Hashes) | MIT | `ssd1306/LICENSE` (Aleksander Alekseev 2018), `LICENSE-4ilo.md` (Olivier Van den Eede 2016) | beide genannten; eigene Änderungen: Projekt |
| K12 | SSD1306-Schriftdaten `Font_6x8` (im Abbild) | `ssd1306_fonts.c` | `BEWIESEN` (Datei, Hash). **Herkunft der Bitmaps `UNBEKANNT`**: die Datei trägt keinen eigenen Vermerk | MIT über die Gesamtlieferung (Upstream); Herkunft der Zeichenformen nicht belegt | wie K11 | `UNBEKANNT` |
| K13 | Compiler und Binutils (`arm-none-eabi-gcc` 10.3.1, Binutils 2.38) | Pakete `15:10.3-2021.07-4`, `2.38-3ubuntu1+15build1` | `BEWIESEN` (Versionen); Lizenz Compiler nur `PLAUSIBEL` | Binutils GPL-3.0+ (`BEWIESEN`, Paketdatei). Compiler: Paketdatei sagt nur „GPL“ für die Paketierung, **Lizenz der Teile `UNBEKANNT`** | `nachweise/lic/toolchain.txt` | FSF, ARM u. a. |
| K14 | `newlib` / `libc_nano.a`: 9 Objekte im Abbild (2 261 B): `strcmp`, `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`, `strlen`, `ctype`, `__libc_init_array` | Paket `libnewlib-arm-none-eabi` 3.3.0-1.3 | `BEWIESEN` (Objekte, Größen aus der Map). **[neu]** Lizenz je Objekt an den Quelltextköpfen von `newlib` 3.3.0 **belegt** (ARM Ltd, Linaro, CodeSourcery, Red Hat-Sammelhinweis; `_ctype_` mit vier Bedingungen); für `memcmp`, `memset`, `memmove` kein Dateikopf. Objektvergleich mit der Quelle **nicht erfolgt** | Sammellizenz: überwiegend BSD-artig, die Paketdatei nennt auch LGPL- und GPL-Teile (`nachweise/lic/auszug2.txt`) | `/usr/share/doc/libnewlib-arm-none-eabi/copyright` (Hash `0383bc85…`) | Berkeley, Red Hat, ARM u. a. |
| K15 | Startobjekte `crtbegin.o`, `crti.o`, `crtn.o` (168 B); `libgcc`, `libm` (gelinkt, **0 B** im Abbild) | GCC 10.3.1 | `BEWIESEN` (Größen). **[neu]** Lizenz an den Quelltextköpfen der Arm-Quelle 10.3.1 **belegt** (GPL-3.0-oder-neuer mit GCC Runtime Library Exception 3.1, bytegleich zu 10.3.0). Die kompilierten Objekte wurden **nicht** gegen die Quelle verglichen | siehe K13 | nicht in den Paketdateien belegt | FSF |
| K16 | Eigener Code (Anwendung, Treiber, `sys/`, `net/`-Anbindung, Plattform, Tests) | `firmware/`, `tests/`, `tools/`, `docs/` | `BEWIESEN`: **kein Urhebervermerk in den einzelnen Quelldateien** (Suche über `firmware/{app,sys,drivers,net,platform}` und `tests` ohne Treffer); die Lizenz gilt über `LICENSE` für das Repository | **[neu]** MIT, Copyright (c) 2026 Erik Denzler, Evolved Digital (ADR-08 E1, Datei `LICENSE`). Das Remote ist **öffentlich** (bewusste Open-Source-Freigabe), `origin/main` steht auf `f9e450c`. Der frühere Widerspruch „proprietär, intern“ gegen „noch nicht festgelegt“ ist aufgehoben | `LICENSE` | **[neu]** Rechteinhaber vom Projektinhaber festgelegt. 43 von 44 Commits tragen eine KI-Mitautorenzeile (`../ki-beteiligung.md`) |
| K17 | `sys_sha256.c`, `sys_sha256.h`, Kopie in `tests/board/fw_upload/fw_ram.h` | `firmware/sys/` | `BEWIESEN`: Datei vorhanden. Herkunft laut Projekt eigen, **kein Textvergleich mit anderen Umsetzungen** | wie K16 | – | wie K16. Verfahren und Konstanten stehen in FIPS 180-4 |
| K18 | Herstellerdatenblätter und Schaltpläne (11 PDF unter `docs/quellen/pdf/`) | lokal, per `.gitignore` ausgeschlossen | `BEWIESEN`: im Verlauf aller Referenzen **keine** PDF-, `.a`-, `.elf`-, `.bin`-Datei | herstellerseitig, nicht geprüft | nicht erhoben | jeweilige Hersteller |
| K19 | Flash-Sicherung des Boards (1 MiB, `495b6cf9…`), enthält die MXCHIP-Originalfirmware samt Chip-Image | Baurechner, außerhalb des Repos | `BEWIESEN` (Prüfsumme) | **keine** | – | MXCHIP, Chiphersteller (`PLAUSIBEL`) |
| K20 | STM32-HAL, CMSIS | **nicht im Bau, nicht im Repo.** Nur gelesen (Reihenfolge von Watchdog-Zugriffen) | `BEWIESEN` (keine Datei, kein Include im Link) | entfällt. `ADR-08` nennt für CMSIS-Header Apache-2.0, für ST-Header BSD-3-Clause-artig | – | – |
| K21 | Bau- und Prüfwerkzeuge: CMake, Ninja, Make, `openocd` 0.11.0, Python, Host-GCC | Pakete auf Baurechner und Arbeitsplatz | `BEWIESEN` (Versionen); `stlink-tools`, `dfu-util` nicht erhoben | BSD-3-Clause u. a., Apache-2.0, GPL, PSF (`BEWIESEN` für CMake, Ninja, Make, Binutils per Paketdatei) | `nachweise/lic/toolchain.txt` | jeweilige Projekte |

**Ausnahmen bei lwIP (K06):** `src/include/lwip/priv/memp_std.h` hat keinen eigenen Lizenzkopf (so im Original); `src/include/netif/ppp/ppp_impl.h` hat einen eigenen freizügigen Text (Marc Boucher, Global Election Systems) und erzeugt keinen Code. `BEWIESEN`.

## 2. Status je Nutzungsdimension

| ID | Komponente | L | Z | W | Repo | HW | Dist | Offene Fragen |
|---|---|---|---|---|---|---|---|---|
| K01 | Chip-Firmware | UNKLAR | UNKLAR | NICHT_FREIGEGEBEN | **Nein** | **Nein**, bis Klärung und Freigabe mit Ziel | **Nein** | F1, F2, F3 |
| K02 | NVRAM M | UNKLAR | UNKLAR | NICHT_FREIGEGEBEN | **Nein** | **Nein**, bis Klärung und Freigabe | **Nein** | F1, F4, F5 |
| K03 | WICED-Unterlagen | EINGESCHRÄNKT (nur lesen) | NICHT_FREIGEGEBEN | NICHT_FREIGEGEBEN | **Nein** | Nein | Nein | F1, F6 |
| K04 | Fremdquellen zum Lesen | EINGESCHRÄNKT (nur lesen) | – | – | Nein (kein Code) | – | – | F7 |
| K05 | AIROC-Alternativen | UNKLAR | UNKLAR | UNKLAR | Nein | Nein | Nein | F8 |
| K06 | lwIP Kern | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt (Text beilegen) | F9 |
| K07 | lwIP MQTT | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt | F9 |
| K08 | HTS221 | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt | F9 |
| K09 | LSM6DSL | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt | F9 |
| K10 | LIS2MDL | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt (Lizenztext muss ausgeliefert werden) | F9, F10 |
| K11 | SSD1306 Code | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt | F9 |
| K12 | Schriftdaten 6x8 | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT | Ja | Ja | Bedingt, Herkunft klären | F11 |
| K13 | Compiler, Binutils | FREIGEGEBEN (Werkzeug) | FREIGEGEBEN (Ausgabe) | EINGESCHRÄNKT | – (nicht im Repo) | Ja | Bedingt | F12 |
| K14 | `libc_nano` (9 Objekte) | FREIGEGEBEN | EINGESCHRÄNKT | EINGESCHRÄNKT | – | Ja | Bedingt, Zuordnung je Objekt fehlt | F12 |
| K15 | `crt*.o`, `libgcc`, `libm` | FREIGEGEBEN | EINGESCHRÄNKT | EINGESCHRÄNKT | – | Ja | Bedingt, Ausnahmetext nicht belegt | F12 |
| K16 | Eigener Code | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT (MIT erteilt; Rechtekette F15, F16 offen) | Ja (MIT, Remote öffentlich) | Ja | **Bedingt:** MIT liegt vor; Rechtekette bei KI-Beteiligung (F15, F16) ungeklärt | F15, F16 |
| K17 | `sys_sha256.c` | FREIGEGEBEN | FREIGEGEBEN | EINGESCHRÄNKT (MIT erteilt; Rechtekette F15, F16 offen) | Ja | Ja | wie K16 | F15, F16 |
| K18 | Datenblätter, Schaltpläne | EINGESCHRÄNKT (lesen, privat) | – | NICHT_FREIGEGEBEN | **Nein** | – | **Nein** | – |
| K19 | Flash-Sicherung | EINGESCHRÄNKT (nur Wiederherstellung desselben Boards) | EINGESCHRÄNKT (nur Restore, nur mit Freigabe mit Ziel) | NICHT_FREIGEGEBEN | **Nein** | nur Restore | **Nein** | F2, F3 |
| K20 | STM32-HAL, CMSIS | – | – | – | Nein (nicht vorhanden) | – | – | keine, solange nicht eingebunden |
| K21 | Werkzeuge | FREIGEGEBEN | – | – (nicht Teil der Auslieferung) | – | – | – | F12 (nur `stlink-tools`, `dfu-util`) |

## 3. Offene rechtliche Fragen (für eine fachkundige Prüfung)

| Nr. | Frage | Warum offen |
|---|---|---|
| F1 | Unter welchen Bedingungen darf die Chip-Firmware und das NVRAM bezogen, gespeichert und verwendet werden? Wer ist Rechteinhaber, wer darf lizenzieren? | Kein Lizenztext. Die Kette Broadcom, Cypress, Infineon, MXCHIP ist nicht belegt (`UNBEKANNT`) |
| F2 | Darf die Firmware aus der Originalsicherung des gekauften Boards auf demselben Board wieder geladen werden (Wiederherstellung, Test)? | Betrifft die Einordnung als bestimmungsgemäße Benutzung nach § 69d UrhG. Ob das für Firmware des **Chips** gilt (nicht der Hauptsoftware des Moduls), ist offen. Keine pauschale Erlaubnis angenommen |
| F3 | Darf eine **Kopie** der Firmware auf ein zweites Board oder in ein Produkt? | Vervielfältigung und Verbreitung brauchen die Zustimmung des Rechteinhabers (§ 69c UrhG), sofern kein Text sie erteilt. Ein Text fehlt |
| F4 | Ist das NVRAM ein „Computerprogramm“ im Sinn der §§ 69a ff. UrhG oder eine Datei mit Parameterwerten, die anders zu beurteilen ist? | Offen. Davon hängt ab, welche Schranken (§ 69d, § 69e) überhaupt anwendbar sind |
| F5 | Welche Fassung gilt: Apache-2.0 (Kopf der Datei für `AZ3166`) oder „Unpublished proprietary source code“ (gleiche Werte für `MK3166`)? | `[WIDERSPRUCH]` im selben Repo. Ob MXCHIP die Werte des Chipherstellers selbst unter Apache stellen durfte, ist `UNBEKANNT`. Der Apache-Kopf wird **nicht** als Freigabe gewertet |
| F6 | Gelten für die WICED-Dateien Bedingungen einer SDK-Lizenzvereinbarung, die hier nie akzeptiert oder gelesen wurde? | Vermerk „Nutzung nur nach der Lizenzvereinbarung des SDK“. Text liegt nicht vor |
| F7 | Ist die Clean-Room-Arbeitsweise beim WLAN-Treiber belegbar? | Die Aussage „nur gelesen, nichts kopiert“ stützt sich auf Vermerke. Ein Textvergleich wurde nicht gemacht (offen seit DI-01) |
| F8 | Welche Firmware und Bedingungen gelten für eine Infineon-Alternative? | Nicht erhoben. Muss am Lizenztext des jeweiligen Downloads geprüft werden, nicht an Zusammenfassungen |
| F9 | Genügt ein gebündelter Hinweistext (Copyright, Bedingungen, Haftungsausschluss) für lwIP, ST, MIT-Teile bei einer Auslieferung? | Fachlich naheliegend (BSD-3 und MIT verlangen den Text bei Weitergabe), aber **die Zusammenstellung existiert noch nicht** |
| F10 | Reicht der Volltext in `NOTICE.md`, solange die Datei `LICENSE-ST-lis2mdl-pid.txt` nicht ausgeliefert wird? | Der Kopf verweist auf `LICENSE`; fehlt sie, steht dort „AS-IS“. Text und Prüfsumme sind in `NOTICE.md`, aber der Verweis läuft ins Leere |
| F11 | Woher stammen die Zeichenformen von `Font_6x8`, und ist das mit MIT vereinbar? | Die Datei hat keinen Vermerk, Upstream-Herkunft nicht verfolgt |
| F12 | Welche Lizenz haben die 9 `newlib`-Objekte und die `crt*`-Objekte, und greift die GCC-Laufzeit-Ausnahme für diesen Bau? | Paketdateien reichen nicht (`UNBEKANNT`). Nötig: Quelltext-Köpfe der konkreten Version `newlib` 3.3.0 und der GCC-Laufzeit-Ausnahmetext |
| F13 | Unter welcher Lizenz steht der eigene Code, und wer ist Rechteinhaber? | ADR-08: „proprietär/intern“ (D6) neben „noch nicht festgelegt“ (Regel 1). Keine Datei, keine Köpfe |
| F14 | Wie wirkt es sich aus, dass das Remote **öffentlich** ist? | Öffentlich einsehbarer Code ohne Lizenz gibt Dritten keine Nutzungsrechte, widerspricht aber der Absicht „intern“. Was dort schon liegt, bleibt in der Historie |
| F15 | Entstand der Code im Arbeitsverhältnis oder für Dritte (§ 69b UrhG), und sind Auftraggeber oder Arbeitgeber Rechteinhaber? | Nicht dokumentiert, nur der Projektinhaber kann es beantworten |
| F16 | Welche Folgen hat die Mitwirkung eines KI-Assistenten (43 von 44 Commits mit Mitautorenzeile, Stand `f9e450c`; Erstfassung: 43 von 43) für Schutzfähigkeit und Rechtekette? | Unklar. Betrifft K16 und K17, besonders für eine proprietäre Auslieferung |

### Einordnung zu § 69e UrhG (NVRAM und Firmware)

- § 69e erlaubt unter engen Voraussetzungen die Dekompilierung, um Schnittstellen eines **unabhängig geschaffenen** Programms interoperabel zu machen: rechtmäßiger Nutzer, Informationen sonst nicht zugänglich, nur die dafür notwendigen Teile. Die Ergebnisse dürfen **nicht** an Dritte weitergegeben und nicht für ein im Wesentlichen ähnliches Programm verwendet werden.
- Daraus folgt **keine** pauschale Erlaubnis, Firmware oder NVRAM zu kopieren, im Repository abzulegen oder auszuliefern. Auch für die Verwendung der Werte im Gerät ist § 69e nicht der Maßstab.
- Dieses Projekt hat nichts dekompiliert: DI-01 und die Projektregeln sehen nur Messen, Prüfsummen und Lesen von Quellen vor. Eine Berufung auf § 69e ist deshalb **nicht** erforderlich und wird hier nicht vorgenommen. Ob sie für das NVRAM überhaupt griffe (F4), ist `UNBEKANNT`.
- Der zweite Weg wäre eine schriftliche Lizenz oder Freigabe von MXCHIP beziehungsweise dem Chiphersteller (F1, F5).

## 4. Hinweis zum Geltungsbereich

- Funkrechtliche Zulassung (EN 300 328, Ländereinstellung, Sendeleistung) ist **kein** Urheberrechts- oder Lizenzthema und steht nicht in dieser Matrix. Sie ist in `tests/board/fw_upload/NVRAM.md` beschrieben.
- Marken, Patente und Exportrecht wurden nicht geprüft.

## 5. Stand der offenen Fragen nach der Fortschreibung (2026-12-17)

| Nr. | Stand | Bemerkung |
|---|---|---|
| F1, F2, F3 | **offen** | **keine Anfrage an die Hersteller** (Entscheidung Projektinhaber 2026-12-17); damit bleibt die Lizenz der Chip-Firmware ungeklärt. Die Anfragevorlage liegt nur außerhalb des Repositorys vor und wird nicht versandt |
| F4 | **offen** | Rechtsfrage |
| F5 | **offen** | Widerspruch Apache gegen proprietär unverändert; Variante B ersetzt die Vorlage, löst die Frage nicht |
| F6 | **offen** | SDK-Vereinbarung nicht vorhanden |
| F7 | **teilweise erledigt** | Textvergleich durchgeführt (≤ 11 gleiche Token exakt); Clean-Room-Dokumentation (`../bcm43362-clean-room.md`). Kein klassischer Clean-Room, Vorwissen nicht ausschließbar; früher gelesene Linux-Fassung unbekannt; WHD-Lizenzlage widersprüchlich |
| F8 | **offen** | nicht erhoben (Hinweis: WHD-Ressourcen stehen unter PBL 1.0, nicht für BCM43362) |
| F9 | **erledigt (technisch)** | `THIRD-PARTY-NOTICES` im Wurzelverzeichnis; Wirksamkeit für die Weitergabe ist Rechtsfrage |
| F10 | **erledigt** | Datei `LICENSE-ST-lis2mdl-pid.txt` im Repository |
| F11 | **offen** | Herkunft der Schrift `Font_6x8` nicht belegt |
| F12 | **teilweise erledigt** | Quelltextköpfe der 9 `newlib`-Objekte und der Startobjekte belegt, Debian-Patches berühren sie nicht. **Nicht erfolgt:** Vergleich der kompilierten Objekte; Quelldatei von 4 Objekten abgeleitet; Werbeklausel `_ctype_` rechtlich offen |
| F13 | **erledigt** | MIT, `LICENSE`, ADR-08 vereinheitlicht |
| F14 | **erledigt** | öffentliches Remote ist beabsichtigt; Push von `f9e450c` erfolgt (ältere Commits ohne Lizenz waren bereits öffentlich) |
| F15 | **offen** | Entstehungsumstände nicht dokumentiert |
| F16 | **offen** | Faktenlage in `../ki-beteiligung.md`; rechtliche Beurteilung steht aus |

