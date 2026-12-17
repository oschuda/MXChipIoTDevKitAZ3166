# DI-02: Freigabeliste

Stand 2026-12-17 · Basis `34512e4` · Geschrieben für: den Projektinhaber. Ableitung aus `DI-02-Lizenzmatrix.md`. Projektstatus, keine Rechtsberatung. L = lokal, Z = Zielgerät, W = Weitergabe.

## Freigegeben (Lizenztext liegt vor)

| ID | Komponente | Für | Lizenz |
|---|---|---|---|
| K06, K07 | lwIP 2.2.1 mit MQTT-Client | L, Z | BSD-3-Clause |
| K08, K09, K10 | ST HTS221, LSM6DSL, LIS2MDL | L, Z | BSD-3-Clause |
| K11, K12 | SSD1306-Treiber, Schrift 6x8 | L, Z | MIT |
| K13 | Compiler, Binutils als Werkzeug | L, Z (Ausgabe) | GPL für das Werkzeug, Ausgabe nicht betroffen |
| K14, K15 | Laufzeitteile im Abbild | L | siehe eingeschränkt |
| K16, K17 | eigener Code | L, Z | Eigentum des Projekts, Rechteinhaber nicht dokumentiert |
| K21 | Bau- und Prüfwerkzeuge | L | verschieden, nicht im Abbild |

## Eingeschränkt (nur mit Bedingungen)

| ID | Komponente | Dimension | Bedingung |
|---|---|---|---|
| K06–K12 | lwIP, ST, SSD1306 | W | Lizenztexte und Urhebervermerke beilegen (Hinweisdatei fehlt noch). LIS2MDL-Text beilegen. Herkunft Schrift 6x8 klären |
| K13–K15 | Compiler, `newlib`, `crt*` | Z, W | Lizenz der neun `newlib`-Objekte und der drei `crt*`-Objekte belegen, GCC-Laufzeit-Ausnahme belegen |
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
| K16, K17 | eigener Code | W | Lizenz, Rechteinhaber, Sichtbarkeit des Remotes, KI-Mitwirkung (F13–F16) |

## Nicht anwendbar

| ID | Komponente | Grund |
|---|---|---|
| K20 | STM32-HAL, CMSIS | im Bau und im Repository nicht vorhanden; Gegenstand entfällt, bis sie eingebunden werden |

## Folgen für Hardwaretests

- Hardwaretest **ohne** Herstellerdateien (Sensoren, OLED, Konfiguration, Watchdog): Alle beteiligten Komponenten sind freigegeben oder eingeschränkt mit erfüllten Bedingungen. Es besteht aus Lizenzsicht **kein** Hindernis.
- Hardwaretest **mit** Chip-Firmware und NVRAM (Schritt E, Netzbetrieb): Status UNKLAR. Das Gate G-B bleibt offen. Jeder Test braucht die ausdrückliche Freigabe des Projektinhabers mit Ziel. Diese Freigabe ersetzt keine Lizenz.
