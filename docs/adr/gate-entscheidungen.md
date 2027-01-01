# Gate-Entscheidungen vor Phase 2 (Vorlage)

> **Vermerk 2027-01-01:** Die Entscheidungen bleiben als Protokoll stehen. Phase 2 und der Netzbetrieb sind seitdem umgesetzt. Nicht mehr aktuell sind ThreadX ab Messstufe S3 (es blieb bei Bare Metal) und Gate G-F (am Board gemessen, E-101). Zur Chip-Firmware gilt ADR-08, Abschnitt E3.

**Stand:** 2026-12-14 · **Status:** Entscheidungen D1 bis D8 vom Nutzer am 2026-12-14 eingetragen. Phase 2 bleibt gesperrt, bis die Gate-Bedingungen in Abschnitt 3 erfüllt sind.

Diese Datei sammelt die offenen Punkte aus `ADR-01-laufzeitmodell.md` und `ADR-08-lizenzpruefung.md`, damit sie parallel geklärt werden können. Die ADRs selbst ändern sich erst, wenn eine Entscheidung hier festgehalten ist.

**Regeln für diese Datei:**
- Jede Entscheidung trägt der Nutzer ein. Die Felder „Empfehlung“ sind Vorschläge, keine Entscheidungen.
- Eine Entscheidung wird erst gültig, wenn sie hier mit Datum steht. Danach wird der betroffene ADR angepasst.
- Phase 2 bleibt gesperrt, bis D1 bis D6 entschieden sind sowie E-071 (Kaltstart) und E-065 (Passwortwechsel) erledigt sind (siehe Abschnitt 3).
- Die Lizenz der WLAN-Binärdateien (D7) darf offen bleiben, solange der WLAN-Pfad gesperrt ist.

---

## 1. ADR-01: Laufzeitmodell

### D1: Messstufen S1 bis S4 bestätigen

| Stufe | Inhalt | Messung | Voraussetzung |
|---|---|---|---|
| S1 | Grundgerüst bare-metal | statisch 40 B (erledigt) | keine |
| S2 | Phase-2-Treiber | statisch und Stack-Watermark | Phase-2-Freigabe |
| S3 | ThreadX + NetX Duo ohne WICED | Teilwert zu Kriterium 1 und 3 | Freigabe, MIT-Quellen |
| S4 | mit WICED | Kriterium 1 und 2 vollständig | ADR-08 Einzelfreigabe |

- **Optionen:** (a) übernehmen wie vorgeschlagen, (b) Stufen ändern, (c) ablehnen.
- **Empfehlung:** (a). S4 ist ohne ADR-08 nicht messbar, deshalb bleibt die Revision zunächst offen.
- **Entscheidung:** [x] (a) [ ] (b) [ ] (c)
- **Datum / Notiz:** 2026-12-14, Nutzer: (a) übernommen.

### D2: Reserve-Größe festlegen

Der ADR-01-Vorschlag nennt eine Summe aus Netzwerk, Audio, KWS und Anwendung gegen 256 KB, „mit Reserve“. Die Reserve ist noch nicht festgelegt. Der Linker nutzt heute 128 KB (REF-012), die Hardware hat 256 KB (E-062).

- **Optionen:** Reserve absolut in KB oder in Prozent der Zielgröße (z. B. 10 %).
- **Empfehlung:** Die Reserve muss mindestens die Stack-Reserve des Linkers (8 KB, `_stack_reserve`) abdecken. Die konkrete Zahl ist eine Nutzerentscheidung.
- **Entscheidung:** 10 % SRAM-Reserve, Bezugsgröße 128 KB (Linker, REF-012) = **12,8 KB Reserve**. Deckt die 8 KB Stack-Reserve des Linkers ab.
- **Datum / Notiz:** 2026-12-14, Nutzer.

### D3: Revisionskriterien bestätigen

Die drei Kriterien aus ADR-01 („50 % des 128-KB-SRAM ohne Audio und KWS“, „ASSERT-Abbruch“, „weniger als 1 KB Stack-Reserve“) gelten nach Nutzerentscheidung vom 2026-12-14. Sie werden hier nur festgehalten, nicht neu verhandelt.

- **Entscheidung:** [x] bestätigt unverändert [ ] Änderung nötig
- **Datum / Notiz:** 2026-12-14, Nutzer.

### D4: Abweichung „Bare-Metal statt ThreadX in Phase 1“

Phase 1 nutzt ein Bare-Metal-Grundgerüst. ADR-01 sah in den Konsequenzen ein ThreadX-Grundgerüst vor. Die Zeile verschiebt sich auf S3.

**Entschieden 2026-12-14 durch den Nutzer: Option (a).** ADR-01, Zeile 59, lautet jetzt „Phase 1 bare-metal, ThreadX ab S3“.

- **Optionen:** (a) Verschiebung auf S3 annehmen, (b) Phase 1 nachträglich auf ThreadX umstellen (Aufwand, Phase 1 offen).
- **Empfehlung:** (a). Die Phase-1-Ziele sind mit Bare-Metal erreicht, ThreadX ist für Phase 2 oder 3 vorgesehen.
- **Entscheidung:** [ ] (a) [ ] (b)
- **Datum / Notiz:**

---

## 2. ADR-08: Lizenzpolitik

### D5: Regeln 1 bis 4 und 6 annehmen

Nur Regel 5 (Binärdateien) ist bestätigt. Die übrigen Regeln sind Vorschlag.

| Regel | Inhalt (Kurzform) | Entscheidung |
|---|---|---|
| 1 | Eigener Code: Lizenz offen (siehe D6) | [x] annehmen |
| 2 | Linken: MIT, BSD-3, Apache-2.0 erlaubt, GPL nicht | [x] annehmen |
| 3 | Werkzeuge (gcc, openocd, dfu-util) erlaubt, Lizenz nach Installation prüfen | [x] annehmen |
| 4 | Referenz-Code nur lesen, kein Kopieren | [x] annehmen |
| 6 | Keine Cloud-Komponenten | [x] annehmen |

- **Datum / Notiz:** 2026-12-14, Nutzer. Regel 5 bleibt wie bestätigt.

### D6: Lizenz des eigenen Codes

- **Optionen:** (a) proprietär, intern (Vorschlag aus ADR-08), (b) MIT, (c) anderes Modell.
- **Empfehlung:** (a), wie im ADR vorgeschlagen. Die Entscheidung liegt beim Nutzer.
- **Entscheidung:** [x] (a) proprietär, intern [ ] (b) [ ] (c) — **ersetzt am 2026-12-17: (b) MIT, öffentlich** (siehe Nachtrag)
- **Datum / Notiz:** 2026-12-14, Nutzer.
- **Nachtrag 2026-12-17, Nutzer (Projektinhaber):** Lizenz des eigenen Codes ist die **MIT-Lizenz**, Rechteinhaber Erik Denzler, Evolved Digital (2026). Das Repository bleibt öffentlich. Die Entscheidung vom 2026-12-14 gilt nicht mehr. Begründung und Folgen: `ADR-08`, Entscheidungen E1 bis E5.

### D7: WLAN-Binärdateien (nur Notiz, darf offen bleiben)

Herkunft und Lizenz von `43362A2_bin.c` und `libwiced_sdk_bin.a` sind unbekannt. Der WLAN-Pfad bleibt bis zur Klärung für Build und Phase 4 gesperrt. Quellen zur Klärung: Chiphersteller (Broadcom, Cypress bzw. Infineon) und MXCHIP.

- **Status:** [x] offen lassen (WLAN bleibt bis zur Klärung gesperrt, kein Gate für Phase 2) [ ] Klärung beauftragt
- **Sperrnachweis (2026-12-15):** Im Repo gibt es keine Datei `43362A2*` oder `*wiced*`, und CMake-/Build-Dateien (`CMakeLists.txt`, `cmake/`, `firmware/`) enthalten keinen WLAN-Verweis. Der lokale Edge-Node-Betrieb (Sensoren, OLED, USB/Local) braucht kein WLAN.
- **Freigabebedingung:** Herkunfts- und Lizenznachweis von Chiphersteller oder MXCHIP, anschließend Entscheidung des Nutzers. Bis dahin keine Übernahme, kein Build, keine Phase-4-Arbeit mit WLAN.
- **Notiz:** 2026-12-14, Nutzer. Sperrstatus bestätigt 2026-12-15.

### D8: Lizenzdateien einzelner ST-Treiber prüfen

Vor der Übernahme von ST-Treiberdateien ins Repository muss die jeweilige Lizenzdatei geprüft werden (offene Frage 3 in ADR-08).

- **Status:** [ ] offen [x] teilweise erledigt (kein Gate für Phase 2) · 2026-12-15 geprüft.
- **Befund 2026-12-15:**
  - **Audio/Codec (NAU88C10, STM32-Discovery-Audio):** Lizenzkopf mit vollständiger BSD-3-Clause-Klausel (STMicroelectronics) in den Dateien `dk_*` und `dkaud_*` im Scratchpad gefunden. Die Klausel ist vorhanden, die Vorgabe „Lizenzhinweis erhalten“ gilt bei der Übernahme. Dateien ohne Klausel: keine gefunden. [BEWIESEN] für den Kopf.
  - **Microsoft-Audioklasse (`dkaud_AudioClass.cpp`):** MIT laut Kopfzeile. [BEWIESEN].
  - **Sensoren und OLED, Nachtrag 2026-12-15 (Abruf aus `microsoft/devkit-sdk`, Commit `a026766…`):**
    - **HTS221, LSM6DSL** (ST, BSD-3-Clause, vollständiger Kopf): übernommen nach `firmware/third_party/st-mems/`, nicht in den Build eingebunden. Herkunft, Hashes und Messung in `NOTICE.md`. [BEWIESEN].
    - **LPS22HB** (MXCHIP, Apache-2.0): Lizenz geklärt, Quelltext bindet `mico.h` ein (Symbole: `MicoI2cInitialize`, `MicoI2cFinalize`, `MicoI2cProbeDevice`, `mico_i2c_device_t`, `MICO_I2C_NONE`, Logmakros, `mico_common.h`). **Nicht übernommen, Druckpfad vorerst nicht eingebunden** (Festlegung 2026-12-15). Weg (b) geprüft: ST-Quelle `lps22hb-pid`, BSD-3-Clause, Lizenztext vollständig gelesen, Hashes in `st-mems/NOTICE.md`. Übernahme nach Freigabe. Ohne Druckwert ist der Phase-2-Umfang eingeschränkt.
    - **LIS2MDL:** im Microsoft-Repo fehlt die `.c`. Quelle `STMicroelectronics/lis2mdl-pid`, BSD-3-Clause, Lizenz-Volltext gelesen. **Übernommen** nach `firmware/third_party/st-mems/` (2026-12-15), nicht im Build. Einbindung in die Phase-2-Logik ist ein eigener Schritt. [BEWIESEN] für Lizenz und Hashes.
    - **OLED:** die Treiber-`.c` fehlt im Repo. Die im Repo vorhandenen Dateien `oled.h`/`oledfont.h` (VGM128064, MXCHIP, Apache-2.0) sind keine SSD1306-Quelle. Für den Code (`ssd1306_Init`) gibt es einen Kandidaten: `afiskon/stm32-ssd1306`, **MIT** (LICENSE gelesen). Er ist an STM32-HAL gebunden und braucht eine Portierung der drei I/O-Funktionen. **Übernommen** nach `firmware/third_party/ssd1306/` nach Lizenz- und Pfadprüfung (2026-12-15, Nutzerentscheidung): HAL durch Port-Schnittstelle (`ssd1306_port.h`) ersetzt, Schrift auf `Font_6x8` reduziert. Speicher mit `--gc-sections`: 2506 B Flash, 1034 B RAM (`-Os`, Neumessung nach Entfernen des I²C-Blocks; erster Lauf 2508 B / 1032 B). Port-Implementierung für das Board bleibt offen, bis Bus und Pins aus dem Schaltplan feststehen.
    - **Arduino-C++-Wrapper** (ST-BSD `*Sensor.cpp`, MS-MIT `OledDisplay.cpp`): **verbindlich ausgeschlossen** für den Bare-Metal-Pfad (Festlegung 2026-12-15). Keine Übernahme, keine Abhängigkeit, kein Aufruf aus `firmware/`.

---

## 3. Gate-Bedingungen für Phase 2

Phase 2 darf erst starten, wenn alle folgenden Punkte erfüllt sind:

| # | Bedingung | Status |
|---|---|---|
| G-1 | D1 entschieden (Messstufen) | [x] (a) |
| G-2 | D2 entschieden (Reserve) | [x] 10 % von 128 KB = 12,8 KB |
| G-3 | D3 entschieden (Revisionskriterien) | [x] unverändert |
| G-4 | D4 entschieden (Phase-1-Abweichung) | [x] (a) |
| G-5 | D5 entschieden (ADR-08-Regeln) | [x] Regeln 1–4 und 6 angenommen |
| G-6 | D6 entschieden (Lizenz eigener Code) | [x] ursprünglich (a) proprietär, intern; seit 2026-12-17 MIT, öffentlich (ADR-08 E1) |
| G-7 | Phase-1-Abnahme: Kaltstart (E-071) nachgewiesen | [x] nach geändertem Kriterium (Option b, Nutzer 2026-12-15). Ursprüngliches Kriterium (POR + Startzeile) nicht erfüllt. Zeitbezug des Neustarts offen (E-071) |
| G-8 | Passwort `<host-user>` gewechselt (E-065) | [x] **zurückgestellt bis Projektabschluss** (Nutzerentscheidung 2026-12-14, Freigabe-Wirkung bestätigt 2026-12-15). Kennwort wird bis dahin nicht geändert. Das Risiko bleibt im Register (E-065) dokumentiert. |

D7 und D8 sind keine Gate-Bedingungen für Phase 2, solange der WLAN-Pfad nicht freigegeben ist.

---

## 4. Nachtrag 2026-12-17: weitere Entscheidungen (Projektinhaber)

Eingetragen nach den Abnahmen zu DI-01 und DI-02. Sie ändern die Gate-Bedingungen von Phase 2 nicht.

### D9: Eigene SHA-256-Umsetzung beibehalten (DI-05, Befund 3 aus DI-01)

- **Entscheidung:** `firmware/sys/sys_sha256.c` (und die Kopie in `tests/board/fw_upload/fw_ram.h`) bleibt die **eigene Umsetzung**. Es wird keine „etablierte Bibliothek“ eingeführt.
- **Fakten:** SHA-256 nach FIPS 180-4; Konstanten und Ablauf sind dort festgelegt. Die Datei steht unter MIT mit dem übrigen eigenen Code. Ein Textvergleich mit anderen Umsetzungen wurde **nicht** gemacht (`UNBEKANNT`).
- **Prüfstand:** Prüfsummen von Herstellerdateien und Backup werden mit dieser Funktion im Gerät geprüft (`sys_blob.c`); Host-Tests laufen gegen sie (`test_sys.c`). Die Rechtekette gilt wie beim übrigen eigenen Code (`docs/compliance/ki-beteiligung.md`).
- **Folge:** Keine neue Abhängigkeit. Die Festlegung ersetzt keine Prüfung der Herkunft.

### D10: Optimierungsstufe und Werkzeuge

- **Entscheidung:** Größenangaben nennen immer die Optimierungsstufe. Die Regeln und die Bestandsaufnahme der Werkzeuge stehen in `docs/compliance/werkzeuge-und-build.md`.
- **Fakten:** Das Release-Ziel baut mit `-O3 -DNDEBUG`. Das ist der **CMake-Standard** für `Release` bei GCC; das Projekt legt die Stufe nirgends selbst fest. Die Größenmessung M-3 in `docs/speicherbudget.md` und die SSD1306-Messung vom 2026-12-15 nutzten `-Os`. Beide Zahlenreihen sind **nicht vergleichbar**.

### D11: NVRAM Variante B, Gruppe A

- **`macaddr`:** `02:ED:00:00:00:01` (lokal verwaltete Unicast-Adresse, Policy B), fest im NVRAM-Abbild vorgesehen. Folge: je Gerät eine eigene NVRAM-Datei und eine eigene Soll-Kopfdatei (SHA-256 wird im Gerät geprüft).
- **`ccode`:** `de` (Kleinschreibung wie entschieden). Hinweis: Der Treiber verlangt für das Land Großbuchstaben (`DE`); ob der Chip `de` annimmt, ist `UNBEKANNT`.
- **Quellenfreigabe:** Die lesenden Referenzquellen (Datenblatt und Schaltplan, `brcmsmac`, `nvram_map`, `brcmfmac` v6.6, NuttX) dürfen nur lesend für Bedeutung, Kodierung und Einheit genutzt werden. **Ausgeschlossen** bleiben `wifi-host-driver` und alle Hersteller-NVRAM-Dateien; keine Schätzwerte.
- **Offen:** `aa2g`, `xtalfreq`, alle übrigen Schlüssel und alle Meta-Angaben. Details: `docs/compliance/nvram-gruppe-a-eingaben.md`.

### D12: Keine Lizenzanfragen an Hersteller

- **Entscheidung:** Es wird **keine** Anfrage an MXCHIP oder Infineon gestellt.
- **Folge:** Die Lizenz der Chip-Firmware (DI-02 F1 bis F3) und die Herstellerdokumentation des NVRAM (Gruppe C) bleiben ohne belegte Quelle. Ein Funkbetrieb mit der Herstellerfirmware bleibt **nicht freigegeben**.

### D13: Punkt 3 und NVRAM-Gruppe B für den privaten Einsatz zurückgestellt (2026-12-23)

- **Entscheidung:** Punkt 3 (Lizenz/D12, Rechtekette, CE/FCC) und NVRAM-Gruppe B (HF-Messungen, Messmittel, Labor) werden für den privaten Einsatz **zurückgestellt**. Gruppe B ist privat nicht verfügbar.
- **Folge:** Beides bleibt OFFEN und ungeklärt; es werden keine HF-Werte eingetragen. Der Funkbetrieb bleibt **nicht freigegeben**, ein eigener NVRAM ist nicht verwendbar. Stand und Prüfung: `docs/compliance/dependency-independence/OFFENE-PUNKTE.md` Abschnitt 0, `docs/compliance/nvram-variante-b.md` Abschnitt 3.

### Weiter gültig

- **Option A** (Werksfirmware überschreiben) ruht, solange die Stromversorgung nicht behoben und der Restore nicht abgesichert ist (`docs/compliance/flash-restore-checkliste.md`).
- **Sektoren 10 und 11** (Konfigurationsspeicher) bleiben ein **eigener Freigabepunkt**.
- Kein Board-, SWD-, ST-LINK-, OpenOCD- oder Flash-Zugriff ohne ausdrückliche Freigabe mit Ziel.
- **Stand 2026-12-21 (Stromversorgung):** Der Rechner am Board hat eine bessere Versorgung erhalten; die lesende Abfrage zeigt weiter Unterspannung (`0x50005`, einmal `0x50000`). Selbst ein Wert `0x0` gibt Option A, Board-/SWD-/Flash-Zugriff und Funkbetrieb nicht frei (Backup/Restore, Optionsbytes/OTP, Schreibskripte, `43362A2`-Lizenz/D12 und NVRAM-Punkte bleiben offen).

