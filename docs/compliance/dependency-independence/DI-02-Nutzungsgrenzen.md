# DI-02: Dokumentierte Nutzungsgrenzen

> **Vermerk 2027-01-01:** Bewertung vom 2026-12-17, seitdem nicht neu erstellt. Geändert haben sich vor allem: Der fremde Displaytreiber samt Schrift ist entfallen (0.10.0), die WLAN-Chip-Firmware kommt vom eigenen Board oder aus Mbed OS (ADR-08, E3), gebaut wird mit GCC 14.2.1 und newlib 4.5.0. Aktuelle Komponenten und Lizenzen: [abhaengigkeiten.md](../../abhaengigkeiten.md). Keine Rechtsberatung.

Stand 2026-12-17 · Basis `34512e4` · Geschrieben für: den Projektinhaber und alle, die am Projekt mitarbeiten. Zusammenstellung der Grenzen aus Lizenztexten und Projektregeln. Keine Rechtsberatung.

**Fortschreibung 2026-12-17 auf Stand `f9e450c`.** Die Erstfassung (Stand `34512e4`) liegt unverändert in `archiv-34512e4/`. Seitdem gelten: eigener Code unter MIT, Rechteinhaber Erik Denzler, Evolved Digital (ADR-08 E1); `THIRD-PARTY-NOTICES`; Laufzeitprüfung (`../laufzeit-lizenzen.md`); Clean-Room-Doku (`../bcm43362-clean-room.md`); Entkopplung und NVRAM-Vorlage (`../wlan-entkopplung.md`, `../nvram-variante-b.md`); KI-Faktenlage (`../ki-beteiligung.md`). Geändert sind die mit **[neu]** markierten Stellen; offene Punkte sind gesammelt in `OFFENE-PUNKTE.md`.

## 1. Herstellerdateien (strikt)

| Komponente | Grenze | Quelle der Regel |
|---|---|---|
| Chip-Firmware (K01), NVRAM (K02) | **Nicht ins Repository, nicht in den Build-Baum, nicht als Auszug, nicht als Testdatei, nicht in Berichte.** Hashwerte, Größen und Herkunft dürfen dokumentiert werden. `.gitignore` sperrt `43362A2*`, `wifi_nvram*`, `*.blob` | ADR-08 Regel 5, Gate G-B |
| | Nutzung auf dem Board **nur** mit ausdrücklicher Freigabe durch den Projektinhaber mit Ziel. Frühere Freigaben (Schritt A bis D) sind verbraucht und deckten nie Funkbetrieb ab | `tests/board/fw_upload/NVRAM.md` |
| | Der Apache-Kopf der NVRAM-Datei ist **keine** Freigabe, solange derselbe Inhalt an anderer Stelle als proprietär gekennzeichnet ist | F5 |
| | Keine Weitergabe, kein Abbild für Dritte, keine Auslieferung | – |
| WICED-Unterlagen (K03) | Nur zum Lesen, ohne Kopie von Quelltext. Weder bauen noch linken noch ausliefern | ADR-08 Regeln 4, 5 |
| Flash-Sicherung (K19) | Nur für die Wiederherstellung desselben Boards, nur mit Freigabe mit Ziel. Nicht ins Repo, nicht weitergeben, nichts daraus extrahieren | ADR-08, bisherige Regeln |
| Datenblätter, Schaltpläne (K18) | Bleiben lokal (`.gitignore` für `*.pdf`). Fakten daraus (Pins, Adressen, Register) dürfen mit Quelle dokumentiert werden | ADR-08 Regel 4 |

## 2. Fremder Code im Abbild

| Komponente | Erlaubt | Pflicht bei Weitergabe | Verbot |
|---|---|---|---|
| lwIP mit MQTT (K06, K07) | Nutzen, ändern, weitergeben (Quelle und Binär) | `COPYING` und alle Urheberhinweise in Quelle bzw. Begleitunterlagen; bei Binärweitergabe den Text in der Dokumentation. Eigene Änderungen (zwei in `mqtt.c`) kenntlich halten. `ppp_impl.h`: Urheberhinweise erhalten | Name der Urheber nicht zur Werbung nutzen |
| ST-Treiber HTS221, LSM6DSL, LIS2MDL (K08–K10) | wie BSD-3-Clause | Copyright, drei Bedingungen und Haftungsausschluss mitliefern. Bei LIS2MDL den Text aus `NOTICE.md` oder die Datei `LICENSE` beilegen | Name „STMicroelectronics“ nicht zur Werbung nutzen. Änderung an `HTS221_driver.h` bleibt dokumentiert |
| SSD1306 (K11, K12) | MIT | Beide Urhebervermerke (Alekseev 2018, Van den Eede 2016) und den Lizenztext in jeder Kopie bzw. Begleitung | Herkunft der Schriftdaten klären, bevor die Schrift als gesichert gilt (F11) |
| `libc_nano`, `crt*` (K14, K15) | Nutzen im Binär | **[neu]** Hinweistexte aus `THIRD-PARTY-NOTICES` (ARM Ltd, Linaro, CodeSourcery, Red Hat, Berkeley einschließlich der Werbeklausel für `_ctype_`); Startobjekte unter GPL-3.0+ mit GCC Runtime Library Exception 3.1 | Keine Auslieferung mit Copyleft-Anteil im Abbild (ADR-08 Regel 2). Nach den gelesenen Quelltextköpfen **keiner** enthalten; Objektvergleich nicht erfolgt (F12) |

## 3. Werkzeuge

- GPL- und andere Werkzeuge (GCC, Binutils, OpenOCD, `dfu-util`, Make, Python) nur zum Bauen, Prüfen und Programmieren. Sie gehören **nicht** ins Abbild (ADR-08 Regel 3). Das Abbild enthält nur die in K14 und K15 genannten Laufzeitteile.
- Werden Werkzeuge selbst weitergegeben (etwa als Bau-Image mit SDK), gelten deren eigene Pflichten (Quellangebot, Lizenztext). Das ist **nicht** geprüft.

## 4. Eigener Code

- **Lizenz:** MIT, Copyright (c) 2026 Erik Denzler, Evolved Digital (`LICENSE`, ADR-08 E1). Das Repository ist bewusst öffentlich. Die MIT-Lizenz gilt für den eigenen Code, **nicht** für `firmware/third_party/` und **nicht** für Firmware und NVRAM des WLAN-Chips.
- **KI-Beteiligung:** Teile wurden KI-gestützt erzeugt; Architektur, Spezifikation, Review, Tests und Freigabe liegen beim Projektinhaber (ADR-08 E2). Künftige Commits tragen keine KI-`Co-authored-by`-Zeile. Fakten: `../ki-beteiligung.md`.
- **Noch offen (F15, F16):** Rechtekette und Schutzfähigkeit bei KI-Beteiligung, Entstehungsumstände. Bis dahin keine Zusagen über die MIT-Erteilung hinaus (z. B. Gewährleistung, Rechtsmängelfreiheit) und kein Vertrieb als rechtlich gesichertes SDK ohne Prüfung.
- `sys_sha256.c`: gleiche Lage. Eine „etablierte Bibliothek“ (DI-05) würde die Herkunftsfrage ersetzen, nicht lösen; sie bringt eine eigene Lizenz mit.

## 5. Referenzcode

- NuttX, Infineon `wifi-host-driver`, Linux, Zephyr, `iot-devkit`, `microsoft/devkit-sdk`: **lesen, nichts kopieren** (ADR-08 Regel 4). Fakten mit Quelle dokumentieren.
- Wird doch Code übernommen (auch Teile), braucht es vorher: Lizenzprüfung, Übernahme der Hinweise, Eintrag in `docs/abhaengigkeiten.md` und `NOTICE.md`.
- Der Nachweis „kein Code übernommen“ ist nicht geführt (F7).

## 6. Was die Untersuchung nicht entscheidet

- Ob ein Hersteller die Nutzung gestattet hat oder gestatten würde.
- Ob § 69d oder § 69e UrhG im Einzelfall tragen (F2, F4). Siehe Abschnitt „Einordnung zu § 69e UrhG“ in `DI-02-Lizenzmatrix.md`.
- Funkzulassung, Marken, Patente, Exportrecht.
