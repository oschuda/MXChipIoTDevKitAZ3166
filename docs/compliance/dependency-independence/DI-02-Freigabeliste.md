# DI-02: Freigabeliste

> **Vermerk 2027-01-01:** Bewertung vom 2026-12-17, seitdem nicht neu erstellt. Geändert haben sich vor allem: Der fremde Displaytreiber samt Schrift ist entfallen (0.10.0), die WLAN-Chip-Firmware kommt vom eigenen Board oder aus Mbed OS (ADR-08, E3), gebaut wird mit GCC 14.2.1 und newlib 4.5.0. Aktuelle Komponenten und Lizenzen: [abhaengigkeiten.md](../../abhaengigkeiten.md). Keine Rechtsberatung.

Stand 2026-12-17 · Basis `34512e4` · Geschrieben für: den Projektinhaber. Ableitung aus `DI-02-Lizenzmatrix.md`. Projektstatus, keine Rechtsberatung. L = lokal, Z = Zielgerät, W = Weitergabe.

**Fortschreibung 2026-12-17 auf Stand `f9e450c`.** Die Erstfassung (Stand `34512e4`) liegt unverändert in `archiv-34512e4/`. Seitdem gelten: eigener Code unter MIT, Rechteinhaber Erik Denzler, Evolved Digital (ADR-08 E1); `THIRD-PARTY-NOTICES`; Laufzeitprüfung (`../laufzeit-lizenzen.md`); Clean-Room-Doku (`../bcm43362-clean-room.md`); Entkopplung und NVRAM-Vorlage (`../wlan-entkopplung.md`, `../nvram-variante-b.md`); KI-Faktenlage (`../ki-beteiligung.md`). Geändert sind die mit **[neu]** markierten Stellen; offene Punkte sind gesammelt in `OFFENE-PUNKTE.md`.

## Freigegeben (Lizenztext liegt vor)

| ID | Komponente | Für | Lizenz |
|---|---|---|---|
| K06, K07 | lwIP 2.2.1 mit MQTT-Client | L, Z | BSD-3-Clause |
| K08, K09, K10 | ST HTS221, LSM6DSL, LIS2MDL | L, Z | BSD-3-Clause |
| K11, K12 | SSD1306-Treiber, Schrift 6x8 | L, Z | MIT |
| K13 | Compiler, Binutils als Werkzeug | L, Z (Ausgabe) | GPL für das Werkzeug, Ausgabe nicht betroffen |
| K14, K15 | Laufzeitteile im Abbild | L | siehe eingeschränkt |
| K16, K17 | eigener Code | L, Z | MIT, Rechteinhaber Erik Denzler, Evolved Digital (`LICENSE`) |
| K21 | Bau- und Prüfwerkzeuge | L | verschieden, nicht im Abbild |

## Eingeschränkt (nur mit Bedingungen)

| ID | Komponente | Dimension | Bedingung |
|---|---|---|---|
| K06–K12 | lwIP, ST, SSD1306 | W | **[neu]** Lizenztexte und Urhebervermerke aus `THIRD-PARTY-NOTICES` beilegen (Datei vorhanden). Herkunft Schrift 6x8 klären |
| K13–K15 | Compiler, `newlib`, `crt*` | Z, W | **[neu]** Quelltextköpfe sind belegt (Hinweistexte in `THIRD-PARTY-NOTICES` beilegen). Offen: Vergleich der kompilierten Objekte, Rechtswirkung der Werbeklausel in `_ctype_` |
| K03 | WICED-Unterlagen | L | nur lesen, nichts kopieren |
| K04 | Fremdquellen zum Lesen | L | nur lesen; Clean-Room-Nachweis ausstehend |
| K18 | Datenblätter, Schaltpläne | L | privat lesen, Fakten mit Quelle dokumentieren |
| K19 | Flash-Sicherung | L, Z | nur Wiederherstellung desselben Boards, nur mit Freigabe mit Ziel |

## Nicht freigegeben

| ID | Komponente | Dimension | Grund |
|---|---|---|---|
| K01 | Chip-Firmware | W | kein Lizenztext |
| K02 | NVRAM M | W | Lizenzwiderspruch, Herkunft der Werte unbelegt |
| K03 | WICED-Unterlagen | Z, W | keine Lizenz, SDK-Vereinbarung unbekannt |
| K18 | Datenblätter, Schaltpläne | W | Herstellerrechte |
| K19 | Flash-Sicherung | W | enthält Herstellerfirmware |
| K01–K03, K19 | alle Herstellerdateien | Repo, Dist | Gate G-B |

## Unklar (Klärung nötig vor jeder Verwendung über Entwicklung hinaus)

| ID | Komponente | Dimension | Klärung |
|---|---|---|---|
| K01 | Chip-Firmware | L, Z | Hersteller (F1–F3) |
| K02 | NVRAM M | L, Z | MXCHIP, rechtliche Einordnung (F1, F4, F5) |
| K05 | Infineon-AIROC-Alternativen | L, Z, W | Lizenzvereinbarung des konkreten Downloads (F8) |
| K16, K17 | eigener Code | W | **[neu]** nur noch Rechtekette: Entstehungsumstände und KI-Mitwirkung (F15, F16). MIT liegt vor, daher bedingt freigegeben (siehe eingeschränkt) |

## Nicht anwendbar

| ID | Komponente | Grund |
|---|---|---|
| K20 | STM32-HAL, CMSIS | im Bau und im Repository nicht vorhanden; Gegenstand entfällt, bis sie eingebunden werden |

## Folgen für Hardwaretests

- Hardwaretest **ohne** Herstellerdateien (Sensoren, OLED, Konfiguration, Watchdog): Alle beteiligten Komponenten sind freigegeben oder eingeschränkt mit erfüllten Bedingungen. Es besteht aus Lizenzsicht **kein** Hindernis.
- Hardwaretest **mit** Chip-Firmware und NVRAM (Schritt E, Netzbetrieb): Status UNKLAR. Das Gate G-B bleibt offen. Jeder Test braucht die ausdrückliche Freigabe des Projektinhabers mit Ziel. Diese Freigabe ersetzt keine Lizenz.

## Zusatz (Fortschreibung): eingeschränkt für die Weitergabe des eigenen Codes

| ID | Komponente | Dimension | Bedingung |
|---|---|---|---|
| K16, K17 | eigener Code | W | MIT mit Pflichthinweis (Copyright und Lizenztext in allen Kopien), „AS IS“. **Rechtekette bei KI-Beteiligung und Entstehungsumständen ungeklärt (F15, F16)**; nicht als rechtlich gesichert deklarieren |

