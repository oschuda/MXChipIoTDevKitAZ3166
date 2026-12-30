# Clean-Room-Nachweis für `firmware/drivers/bcm43362`

**Stand:** 2026-12-17, ergänzt um Abschnitt 7 (Lizenzvergleich `wifi-host-driver`) · **Bezug:** ADR-08 Regel 4, DI-02 R9 und F7 · **Gegenstand:** `bcm_drv.c`, `bcm_drv.h`, `bcm_frame.c`, `bcm_frame.h` (zusammen 1 855 Zeilen), Stand `34512e4`.

Das ist ein technischer Nachweis, keine Rechtsberatung.

## 1. Was dieser Nachweis behauptet und was nicht

**Behauptet (und unten belegt):**

1. Der Treiber enthält **keinen übernommenen Quelltext** aus den drei Referenzen. Der Textvergleich findet höchstens 11 gleiche Token in Folge (siehe Abschnitt 4).
2. Alles, was aus den Referenzen **abgeleitet** wurde, sind Fakten über das Chipverhalten (Registeradressen, Rahmenaufbau, Befehlsnamen, Reihenfolgen). Sie sind in Abschnitt 3 mit Fundstelle aufgeführt.
3. Die Umsetzung weicht in Aufbau und Text ab (Abschnitt 5).

**Nicht behauptet:**

- **Kein klassischer Clean-Room.** Es gab keine getrennten Teams für Lesen und Schreiben. Dieselbe Entwicklung hat die Referenzen gelesen und den Treiber geschrieben, KI-gestützt (ADR-08, E2). Der Nachweis beruht deshalb auf der **Kontrolle des Ergebnisses** (Textvergleich) und der **Benennung der Quellen**, nicht auf einer getrennten Entstehung.
- Ein Textvergleich schließt **nicht** aus, dass Gedächtnis oder Vorwissen aus anderen Quellen eingeflossen sind. Er findet nur Übernahmen aus den verglichenen Dateien.
- Die Fakten aus Abschnitt 3 sind keine Urheberrechtsfrage, solange kein Ausdruck übernommen ist. Ob einzelne Strukturen (z. B. die Rahmenaufbauten) schutzfähig sind, ist eine Rechtsfrage und hier **nicht** beurteilt.

## 2. Referenzquellen und ihr Stand

| Referenz | Stand | Lizenz (am Quelltext gelesen) | Bemerkung |
|---|---|---|---|
| **Apache NuttX**, `drivers/wireless/ieee80211/bcm43xxx` | Commit `baa5099495546c2a960ce028f02ab3277ed99ca7`. Alle 23 Dateien aus `tests/host/nuttx_ref/nuttx.sha256` neu geladen: **alle 23 Prüfsummen stimmen** | Apache-2.0 (SPDX im Dateikopf) | Hauptreferenz, im Quelltext des Treibers ausdrücklich genannt (`bcm_drv.h`, `bcm_frame.h`) |
| **Linux `brcmfmac`** | **Fassung `v6.6`** (Tag im Linux-Quellbaum, abgerufen von `git.kernel.org`/`raw.githubusercontent.com`): 21 Dateien aus `drivers/net/wireless/broadcom/brcm80211` (`sdio.c`, `sdio.h`, `bcdc.c`, `fwil.c`, `fweh.c/.h`, `cfg80211.c`, `chip.c/.h`, `core.c`, `common.c`, `firmware.c`, `fwsignal.c`, …) | ISC (SPDX `ISC` im Kopf, Copyright Broadcom) `[BEWIESEN]` | **Welche Linux-Fassung früher gelesen wurde, ist nicht dokumentiert `[UNBEKANNT]`.** Der Textvergleich gilt nur für `v6.6`. Andere Fassungen sind nicht verglichen; die Fundstellen in Abschnitt 3 beziehen sich auf `v6.6`, nicht auf die frühere Lektüre |
| **Infineon `wifi-host-driver`** (WHD) | Commit `bd99da7b005c97500d7c697f544b36fabdaa3f5e`, Archiv SHA-256 `a121c0387b22f4baf14c2904107e66ee794efde03515ccb323378f6c739cca05`, 102 Dateien `.c/.h/.S` | **gemischt**, siehe Abschnitt 7: 93 Dateien Apache-2.0 im Kopf, 2 Dateien Permissive Binary License 1.0, 7 ohne Kopf; die `LICENSE.txt` im Wurzelverzeichnis ist ein Infineon-EULA `[WIDERSPRUCH]` zur früheren Notiz „Apache 2.0“ | **Nur lesend als Referenz eingesehen, kein Code übernommen** (Abschnitt 7.4) |
| Zephyr, `iot-devkit` | nicht Teil dieses Vergleichs | Apache-2.0 bzw. MIT | Quelle nur für Pins, Takt und Speicherkarte (`docs/referenzen.md`), nicht für den Treiberablauf |
| WICED-Quellen, `libwiced_sdk_bin.a`, Chip-Firmware | **nicht gelesen und nicht verglichen** | ungeklärt | ADR-08 Regel 5 |

Die Referenzen liegen außerhalb des Repositorys (Arbeitsordner, nur gelesen). Das Repository enthält **keinen** Quelltext daraus.

## 3. Abgeleitete Fakten und ihre Fundstellen

Spalte „Eigene Umsetzung“: wo der Treiber das umsetzt. Zeilennummern gelten für `34512e4`. Fundstellen: NuttX `baa5099` (Pfad unter `drivers/wireless/ieee80211/bcm43xxx/`), Linux `v6.6`.

| Nr. | Fakt oder Ablauf | Referenz und Fundstelle | Eigene Umsetzung |
|---|---|---|---|
| 1 | SDPCM-Kopf: 12 Byte mit Länge, Prüfwert (Komplement), Folgenummer, Kanal, Datenoffset, Guthaben-Feld | NuttX `bcmf_sdpcm.h`, `bcmf_sdpcm.c` (Feld `credit`, Zeile 71 dort); Linux `sdio.c:1331` `SDPCM_HDRLEN` | `bcm_frame.c`: `bcm_build_control` (42), `bcm_build_data` (86), `bcm_rx_length` (105), `bcm_rx_parse` (201). Byteweise Zugriffe mit Hilfsfunktionen, **keine** gepackten Strukturen |
| 2 | CDC-Kopf: 16 Byte (Befehl, Länge, Kennung mit Anfragenummer, Status); Befehle `GET_VAR` 262 und `SET_VAR` 263 | NuttX `bcmf_cdc.c:68` `struct bcmf_cdc_header`, `bcmf_cdc.c:51` `BCMF_CONTROL_SET`; Linux `bcdc.c` `struct brcmf_proto_cdc_dcmd` | `bcm_frame.c` `bcm_build_control`; `bcm_frame.h` `BCM_CMD_GET_VAR`, `BCM_CMD_SET_VAR` |
| 3 | BDC-Kopf: 4 Byte vor Ethernet-Rahmen | NuttX `bcmf_bdc.c`, `bcmf_bdc.h`; Linux `bcdc.c` `struct brcmf_proto_bdc_header` | `bcm_frame.c` `bcm_build_data`, `bcm_rx_parse` |
| 4 | Ereignisrahmen: Ethernet-Typ `0x886C`, Broadcom-Kopf 10 Byte, Ereignis 48 Byte, Ereignisfelder big-endian | NuttX `bcmf_bdc.c:47` (Typ), `bcmf_bdc.c:70` `struct bcmf_event_msg`; Linux `fweh.h:222` `struct brcmf_event_msg_be` | `bcm_frame.h` `BCM_EVENT_HDR` 72, `bcm_frame.c` `bcm_rx_parse`; Ereignisliste `bcm_drv.c:118-129` (`EV_*`) |
| 5 | Zugriffsfenster auf den Chip-Adressraum: drei Register ab `0x1000A` (Adressbits 15, 16–23, 24–31) | NuttX `bcmf_sdio_regs.h:115` `SBSDIO_FUNC1_SBADDRLOW`, `bcmf_core.c:126`; Linux `sdio.h:75` | `bcm_drv.c`: `F1_WINDOW` (13), `sb_window()` (212) |
| 6 | Takt-Anforderungsregister `0x1000E`, ALP-bereit `0x40`, HT-bereit `0x80`, Wasserzeichen `0x10008` | NuttX `bcmf_sdio_regs.h:147`, `:175`, `:179`, `:107` | `bcm_drv.c` `F1_CLOCK`, `CLK_ALP_OK`, `CLK_HT_OK`, `F1_WATERMARK` (12–20). **Abweichende Wahl:** Anforderung ALP `0x29` (NuttX nennt `0x08` für die ALP-Anforderung), HT-Anforderung `0x12`. Der Start am Board mit dieser Wahl ist belegt (Schritt D) |
| 7 | Chipcommon-Basis `0x18000000`; Chip-RAM 0x3C000 Byte (BCM43362) | NuttX `bcmf_chip_43362.c:55` (`ram_size`), `:61` | `bcm_drv.c` `SB_CHIPID`, `BCM_RAM_SIZE` (`bcm_drv.h`) |
| 8 | Kern-Steuerung: Register `IOCTL` `0x408`, Reset `0x800` | NuttX `bcmf_core.c:54`, `:56` | `bcm_drv.c` `CORE_IOCTL`, `CORE_RESET`, Makros `CORE_STOP`, `CORE_START` (56–61) |
| 9 | Firmware ab RAM-Adresse 0 laden, NVRAM ans RAM-Ende, danach ein Längenwort am letzten Wort des RAM | NuttX `bcmf_core.c:332` `bcmf_upload_nvram`; Linux `sdio.c:3386-3405` (`brcmf_sdio_download_firmware`, `brcmf_sdio_download_nvram`), Kommentar `sdio.c:1051` | `bcm_drv.c` `nvram_chunk()` (327), `nvram_size()` (162), Ziel `BCM_RAM_SIZE - 4 - size`; Längenwort `(~v << 16) | v` an `BCM_RAM_SIZE - 4` (`bcm_drv.c:457`). Start und drei Abfragen am Board belegt (Schritt D) |
| 10 | Variablen-Befehle per Name: `country`, `qtxpower`, `escan`, `event_msgs`, `bsscfg:sup_wpa`, `bsscfg:sup_wpa2_eapver`, `cur_etheraddr`, `ver` | NuttX `bcmf_driver.c` (`IOVAR_STR_QTXPOWER` 1826, `bsscfg:`…`SUP_WPA2_EAPVER` 528, `SUP_WPA` 1486); Linux `cfg80211.c` (`qtxpower` 2681, `country` 8206, `escan` 1472, `sup_wpa` 2489), `common.c:416` `event_msgs` | `bcm_drv.c` Befehlstabelle 519–572. Namen sind Bedienvorgaben der Chip-Firmware |
| 11 | Reihenfolge beim Funkstart: Land vor `UP`, Sendeleistung begrenzen, dann `UP` | NuttX (Land und Leistung erst nach `UP`), Linux `brcmfmac` (Bit 31 `WL_TXPWR_OVERRIDE`), WHD (kurze Wartezeit nach dem Setzen) | **Eigene Wahl**, in `tests/host/chip_sim/README.md` begründet. Am echten Chip nicht erprobt `[UNBEKANNT]` |
| 12 | Sendeguthaben: Ein Rahmen bleibt für Steuerbefehle frei | Linux `sdio.c` (`tx_seq`, `tx_max` 451–452) | `bcm_drv.h` (Kommentar zur Reserve), `BCM_E_CREDIT` |
| 13 | Hinterlassenschaft der Chipfirmware im RAM: Datenblock mit Merkern (Annahme verletzt, Absturz), Absturzwerte, Ringpuffer des Protokolls; Zurücksetzen der SDIO-Seite über Bit 3 im Abbruchregister | Linux `sdio.c` (`struct sdpcm_shared_le`, `struct rte_log_le`, `struct brcmf_trap_info`); Abbruchregister nach SDIO-Norm | `bcm_drv.c`: `dump_step()`, `post_begin()`. Eigener Ablauf in Schritten, Zeiger geprüft, nur Lesen (ab 0.7.1, vom Textvergleich in Abschnitt 4 noch nicht erfasst) |

Was **nicht** aus einer Referenz stammt: der gesamte Ablaufautomat (`bcm_drv_step`, Zustände, Zeitüberwachung, Sperre gegen endlose Neustarts), die Fehlercodes, die Schnittstelle `bcm_bus_t`, die Fristen (z. B. `BCM_CTRL_TIMEOUT_MS` 3000, NuttX wartet 10000) und die Aufzählung der Betriebszustände.

## 4. Textvergleich (prüfbar)

**Werkzeug:** `tools/clean_room_check.py` (nur Python-Standardbibliothek, ändert nichts). Aufruf:

```
python3 -I tools/clean_room_check.py --own firmware/drivers/bcm43362 \
    --ref nuttx=<Ordner mit den 23 NuttX-Dateien> \
    --ref linux=<Ordner mit den brcmfmac-Dateien> \
    --ref whd=<entpacktes wifi-host-driver> [--json ergebnis.json]
```

**Verfahren:** Kommentare entfernen, in Token zerlegen. Gleitende Fenster, 1. **exakt** 10 Token mit Namen und Zahlen, 2. **normiert** 16 Token (Namen → `ID`, Zahlen → `NUM`; ohne Präprozessorzeilen und ohne Fenster mit weniger als 7 verschiedenen Token). Das zweite Maß findet umbenannte Kopien. Referenzumfang beim Lauf: NuttX 23, Linux 21, WHD 102 Dateien.

**Ergebnis (Lauf vom 2026-12-17):**

```
Referenzen: nuttx (23 Dateien), linux (21 Dateien), whd (102 Dateien)
Fenster: exakt 10 Token, normiert 16 Token (Namen=ID, Zahlen=NUM, ohne #-Zeilen)

Datei            Token | exakt: Treffer / laengste | normiert: Treffer / laengste  
bcm_drv.c         8124 |   0.0 % (2)   11 Tok     |   1.8 % (123)   28 Tok        
bcm_drv.h          751 |   0.1 % (1)   10 Tok     |  20.1 % (63)   27 Tok         
bcm_frame.c       1626 |   0.0 % (0)    0 Tok     |   3.0 % (44)   25 Tok         
bcm_frame.h        320 |   1.0 % (3)   11 Tok     |   8.5 % (11)   24 Tok         
bcm_drv.c exakt: laengste Stelle 11 Token, eigene Zeilen 98-99, whd WHD/COMPONENT_WIFI6/src/COMPONENT_WLANSENSE/whd_wlansense_core.c:191
bcm_drv.c normiert: laengste Stelle 28 Token, eigene Zeilen 114-132, whd WHD/COMPONENT_WIFI6/src/whd_wifi_api.c:158
bcm_drv.h exakt: laengste Stelle 10 Token, eigene Zeilen 60-61, linux brcmfmac_chip.h:68
bcm_drv.h normiert: laengste Stelle 27 Token, eigene Zeilen 97-110, whd WHD/COMPONENT_WIFI6/inc/whd_types.h:1505
bcm_frame.c normiert: laengste Stelle 25 Token, eigene Zeilen 208-210, nuttx drivers/wireless/ieee80211/bcm43xxx/bcmf_driver.c:1870
bcm_frame.h exakt: laengste Stelle 11 Token, eigene Zeilen 17-20, nuttx drivers/wireless/ieee80211/bcm43xxx/bcmf_cdc.h:31
bcm_frame.h normiert: laengste Stelle 24 Token, eigene Zeilen 44-56, whd WHD/COMPONENT_WIFI6/inc/whd_types.h:1518
```

**Lesehilfe:**

- **Exakt** liegen alle vier Dateien bei **0,0 bis 1,0 %** Fensterübereinstimmung; die längste gemeinsame Folge hat **höchstens 11 Token**. Die Stellen sind: eine Tabellenzeile mit Funktionszeigern (`write`, `read` in `bcm_drv.h`, gleiche Form wie `read32`/`write32` in `chip.h` von Linux), ein `#include`-Block (`bcm_frame.h` gegen `bcmf_cdc.h`), eine Deklaration `const … = {{0,0,0,0,0,0}}`. Das sind keine Übernahmen, sondern unvermeidlich gleiche Standardformen.
- **Normiert** liegen `bcm_drv.c` bei 1,8 %, `bcm_frame.c` bei 3,0 %, `bcm_frame.h` bei 8,5 % und `bcm_drv.h` bei 20,1 % (längste Folge je höchstens 28 Token). Die Treffer sind Deklarationen (Strukturen mit gleichen Feldtypen, Aufzählungen von Ereignisnummern) und kurze Standardfolgen wie `memset(x, 0, sizeof(*x)); rc = f(...); if (rc <= 0) { return rc; }`. Die höchste Quote steht bei der Schnittstellendatei `bcm_drv.h`, die fast nur Strukturdeklarationen enthält.
- Zwei Stellen mit Ereignisnummern (`bcm_drv.c:118-129` gegen `join_events` in WHD `whd_wifi_api.c:158`) betreffen dieselben Protokollfakten (welche Ereignisse für den Anmeldevorgang zu abonnieren sind). Die Zahlen sind durch den Chip vorgegeben, die Schreibweise unterscheidet sich (`EV_*` gegen `WLC_E_*`).
- Das Werkzeug zählt die Übereinstimmung mit **allen** Referenzen zusammen. Eine Stelle, die in zwei Referenzen vorkommt, ist ein Hinweis auf eine gemeinsame, vom Chip vorgegebene Form.

**Grenzen des Vergleichs:** Es wurden nicht alle Dateien jeder Referenz verglichen (Linux `brcmfmac` hat mehr Dateien, NuttX ist vollständig für diesen Treiber). Die Auswahl deckt die Quellen ab, die in der Projektdoku genannt sind. Treffer unterhalb der Fenstergröße (unter 10 Token) werden nicht gefunden.

## 5. Strukturelle Abgrenzung

| Merkmal | NuttX (und Linux, WHD) | Eigener Treiber |
|---|---|---|
| Aufbau | Blockierender Ablauf mit Threads und Semaphoren (NuttX), Kernel-Treiber (Linux), Thread plus RTOS (WHD) | **Zustandsautomat ohne Warteschleife**: `bcm_drv_step()` macht höchstens `BCM_STEP_BUS_MAX` Buszugriffe und kehrt zurück |
| Bus | direkt SDIO des Systems | über die Schnittstelle `bcm_bus_t` (Funktionstabelle), austauschbar gegen Simulator |
| Speicher | dynamisch, Listen, Warteschlangen | **kein Heap**, feste Puffer, Obergrenzen als Konstanten |
| Rahmen | gepackte Strukturen (`begin_packed_struct`), direkter Zugriff auf Felder | Byte-Offsets mit Lese- und Schreibhilfen, geprüfte Längen (`BCM_E_*`) |
| Startablauf | Funktionen nacheinander | Tabelle von Schritten (`OP_*`) in `bcm_drv.c` (Zeilen 43–97), eine Operation je Schritt |
| Fehler | Rückgabewerte, `ERROR` | eigene Fehler- und Beitrittsgründe (`BCM_ERR_*`, `bcm_join_err_t`), Sperre gegen endlose Neustarts |
| Dateikopf | Apache-/ISC-Kopf | eigener Kopf; MIT über `LICENSE` |
| Abweichende Werte | `SBSDIO_ALP_AVAIL_REQ 0x08` | ALP-Anforderung `0x29` (Start am Board belegt, Schritt D) |

**Zweiter, unabhängiger Vergleich:** `tests/host/nuttx_ref/` lässt den **unveränderten** NuttX-Code gegen den eigenen Codec laufen (Differenztest, 23 Dateien mit Prüfsummen). Er zeigt: Der eigene Codec ist eine **zweite, getrennte Umsetzung** desselben Formats mit bekannten Abweichungen (A1 bis A3, `tests/host/nuttx_ref/README.md`). Das ist ein Verhaltensvergleich, kein Textvergleich, und belegt die Eigenständigkeit der Umsetzung, nicht die Abwesenheit von Wissen aus NuttX.

## 6. Offene Punkte

| Punkt | Stand |
|---|---|
| Früher gelesene Linux-Fassung unbekannt | **bleibt offen.** Vergleich mit `v6.6` (Stand der Prüfung); eine ältere oder neuere Fassung kann mit demselben Werkzeug geprüft werden |
| Referenzen vollständig (alle Dateien) | nicht erfolgt; das Werkzeug nimmt beliebige Ordner |
| WHD-Lizenzlage (Apache-2.0-Köpfe, EULA im Wurzelverzeichnis, PBL für Ressourcen) | nur dokumentiert (Abschnitt 7). Welche Lizenz für welche Datei verbindlich gilt, ist eine **Rechtsfrage**. Da nur gelesen und nichts übernommen wurde, entsteht für den Treiber keine Folge. Bei künftiger Übernahme vorher klären |
| Rechtliche Würdigung der Rahmenformate und Registerlisten | offen, DI-02 F7 |
| Wiederholung des Laufs | bei jeder Änderung an `firmware/drivers/bcm43362` empfohlen. Die Referenzen müssen dazu lokal bereitgestellt werden (Abschnitt 2, Prüfsummen) |

## 7. `wifi-host-driver`: Lizenzvergleich (nur Fakten, keine Rechtsentscheidung)

Gegenstand: die drei Lizenzebenen im gelesenen Stand `bd99da7b…` (Archiv SHA-256 `a121c038…`). Ergebnis zuerst: **Die Lage ist im Repository selbst widersprüchlich.** Eine Entscheidung, welcher Text für welche Datei gilt, trifft dieses Dokument nicht.

### 7.1 Was in den Dateien steht `[BEWIESEN]`

| Ebene | Ort | Umfang | Text |
|---|---|---|---|
| **Apache-2.0-Kopf** | Quelldateien, z. B. `WHD/COMPONENT_WIFI6/src/whd_chip.c` | 93 von 102 `.c/.h/.S`-Dateien | „(c) 2026, Infineon Technologies AG, or an affiliate of Infineon Technologies AG. SPDX-License-Identifier: Apache-2.0“, danach der übliche Apache-Hinweis |
| **Infineon-EULA** | `LICENSE.txt` im **Wurzelverzeichnis** (208 Zeilen, SHA-256 `a897bb82…`) | das ganze Repository „Software“ (Definition in Abschnitt 1 des Textes: „this software and any accompanying documentation“) | „INFINEON END USER LICENSE AGREEMENT“ |
| **Permissive Binary License 1.0** | `WHD/COMPONENT_WIFI6/resources/wifi_nvram_image.h` und `…/firmware/resources.h` samt `LICENSE-permissive-binary-license-1.0.txt` | 2 Dateien (Firmware- und NVRAM-Ressourcen für die Chips der Verzeichnisse `COMPONENT_55500`, `55530`, `55572`, `55900`, `89530`) | „Copyright (c) 2019, Cypress Semiconductor Corporation … SPDX-License-Identifier: LicenseRef-PBL“ |
| ohne Kopf | `docs/html/*.c` (7 Dateien, erzeugte Dokumentation) | 7 | – |

Das Verzeichnis enthält keine Firmware für den BCM43362; die Ressourcen sind für Chips der 5xxxx-Reihe. Drei Quelldateien enthalten die Zahl `43362` (`whd_bus_sdio_protocol.c`, `whd_bus_spi_protocol.c`, `whd_chip.c`) `[BEWIESEN]`; was sie damit tun, wurde nicht ausgewertet.

### 7.2 Gegenüberstellung der Klauseln (Wortlaut aus den Dateien, Englisch, gekürzt)

| Frage | Apache-2.0-Kopf | Infineon-EULA | Permissive Binary License 1.0 |
|---|---|---|---|
| Was ist erlaubt? | Nutzen, vervielfältigen, ändern, verbreiten (Apache-2.0, mit Pflichthinweisen) | Abschnitt 2: nicht ausschließliche, nicht übertragbare Lizenz, Quellcode zu „copy, modify, and compile“, **um Firmware, Treiber oder Host-Anwendungen „for execution on an Infineon hardware product“** zu erzeugen; Binärverteilung nur „when installed onto an Infineon hardware product“ | Weitergabe und Nutzung in **Binärform ohne Änderung**, mit Hinweis und Haftungsausschluss |
| Reines Lesen des Quelltextes | durch die Lizenz nicht beschränkt (kein Verbot) | Abschnitt 4: „You agree to keep the Source Code confidential.“ Der Text bindet nach seiner Einleitung, wer die Software „downloading, installing, copying, or using“. **Ob bloßes Lesen darunter fällt, ist nicht geklärt** `[UNBEKANNT]` | nicht einschlägig (Binärdateien) |
| Quelltext in eigenen Code übernehmen | erlaubt, mit Erhalt von Urheber-, Lizenz- und `NOTICE`-Hinweisen und Kennzeichnung von Änderungen | Abschnitt 4: Reproduktion, Änderung, Ableitung außerhalb von Abschnitt 2 „is prohibited“; Abschnitt 2 gilt **nur für Infineon-Hardware** und **vertraulich** | nicht erlaubt (nur unveränderte Binärweitergabe) |
| Weitergabe in einem öffentlichen MIT-Repository | möglich mit Hinweisen | **unvereinbar** (Vertraulichkeit, Beschränkung auf Infineon-Hardware, Weitergabe „pursuant to your standard end user license agreement used for your proprietary (closed source) software“) | nur unverändert und binär |
| Reverse Engineering | nicht geregelt | Abschnitt 4 untersagt Dekompilieren und Disassemblieren (außer wo das Gesetz es erlaubt) | Nr. 2: untersagt, „unless to the extent explicitly permitted by law“ |
| Verhältnis zu Drittlizenzen | – | Abschnitt 3: Teile können unter freien Lizenzen stehen (z. B. GPL); diese Teile unterliegen „the applicable license agreement and not this Agreement“ | – |

**Nicht entschieden (Rechtsfrage):** Ob für Dateien mit Apache-Kopf die Apache-Lizenz oder das EULA im Wurzelverzeichnis maßgeblich ist. Der EULA-Text sagt in Abschnitt 3, dass Drittanbieter-Software unter ihrer eigenen Lizenz steht; die Apache-Dateien stammen aber von Infineon selbst („(c) 2026, Infineon“). Das Dokument bewertet das nicht.

### 7.3 Folge für die weitere Arbeit

- Weil das EULA mit dem Apache-Kopf **nicht vereinbar** aussieht, ist **jede künftige Übernahme von Code aus WHD verboten**, bis diese Frage vom Rechteinhaber oder fachkundig geklärt ist.
- Referenzbetrieb: Fakten über das Chipverhalten (Registeradressen, Befehlsnamen, Reihenfolgen) sind getrennt von Ausdruck zu behandeln; ihre Fundstellen stehen in Abschnitt 3.
- Die Firmware- und NVRAM-Ressourcen in WHD (PBL 1.0) gehören zu **anderen Chips** (5xxxx) und nicht zum BCM43362. Sie sind für DI-02 Komponente K05 (AIROC-Alternativen) als Fakt festgehalten, nicht bewertet.

### 7.4 Wie WHD im Projekt benutzt wurde

- **Nur lesend als Referenz.** In den Projektdokumenten steht WHD ausschließlich als gelesene Quelle (`tests/host/chip_sim/README.md`, Hinweis zur Wartezeit nach dem Setzen von Einstellungen).
- **Kein Code übernommen:** Das Repository enthält keine Datei aus WHD. Der Textvergleich (Abschnitt 4) findet gegen WHD höchstens 11 gleiche Token in Folge, die Stellen sind Tabellen und Standardformen. Die längsten normierten Übereinstimmungen (bis 28 Token) betreffen Aufzählungen von Ereignisnummern (`join_events` in `whd_wifi_api.c` gegen `bcm_drv.c:118-129`), also Protokollfakten.
- **Nichts von WHD wird ins Repository oder in den Build übernommen.** Das Archiv liegt nur im Arbeitsordner außerhalb des Repositorys. Es gibt keine neue Abhängigkeit.
- **Unbekannt bleibt,** ob das bloße Lesen im Sinn des EULA eine Zustimmung auslöste (Abschnitt 7.2, Zeile „Reines Lesen“). Das ist eine Rechtsfrage.

