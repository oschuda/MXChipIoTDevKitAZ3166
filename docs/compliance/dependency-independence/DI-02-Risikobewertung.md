# DI-02: Rechtliche Risikobewertung

> **Vermerk 2027-01-01:** Bewertung vom 2026-12-17, seitdem nicht neu erstellt. Geändert haben sich vor allem: Der fremde Displaytreiber samt Schrift ist entfallen (0.10.0), die WLAN-Chip-Firmware kommt vom eigenen Board oder aus Mbed OS (ADR-08, E3), gebaut wird mit GCC 14.2.1 und newlib 4.5.0. Aktuelle Komponenten und Lizenzen: [abhaengigkeiten.md](../../abhaengigkeiten.md). Keine Rechtsberatung.

Stand 2026-12-17 · Basis `34512e4` · Geschrieben für: den Projektinhaber, intern. Keine Rechtsberatung. Komponenten-IDs (K..) und Fragen (F..) stammen aus `DI-02-Lizenzmatrix.md`.

**Fortschreibung 2026-12-17 auf Stand `f9e450c`.** Die Erstfassung (Stand `34512e4`) liegt unverändert in `archiv-34512e4/`. Seitdem gelten: eigener Code unter MIT, Rechteinhaber Erik Denzler, Evolved Digital (ADR-08 E1); `THIRD-PARTY-NOTICES`; Laufzeitprüfung (`../laufzeit-lizenzen.md`); Clean-Room-Doku (`../bcm43362-clean-room.md`); Entkopplung und NVRAM-Vorlage (`../wlan-entkopplung.md`, `../nvram-variante-b.md`); KI-Faktenlage (`../ki-beteiligung.md`). Geändert sind die mit **[neu]** markierten Stellen; offene Punkte sind gesammelt in `OFFENE-PUNKTE.md`.

**Skala:** Eintritt = wie wahrscheinlich ein Verstoß oder Streit bei der geplanten Nutzung ist. Auswirkung = Folgen für Projekt und Auslieferung. Beides grob: niedrig, mittel, hoch. Das ist eine Einschätzung (`PLAUSIBEL`), keine Messung.

| Nr. | Risiko | Komp. | Eintritt | Auswirkung | Gesamt | Maßnahme |
|---|---|---|---|---|---|---|
| R1 | **Chip-Firmware ohne Lizenztext.** Ohne Text gibt es kein belegtes Recht zur Kopie oder Auslieferung. Ohne diese Datei läuft das Netz nicht | K01 | hoch, sobald ausgeliefert wird | hoch: Netzfunktion nicht lieferbar | **hoch** | Schriftliche Klärung beim Hersteller (MXCHIP, Chiphersteller). Bis dahin: nicht ins Repo, nicht in ein Abbild, nicht ausliefern. Alternative im Plan prüfen (DI-04) |
| R2 | **NVRAM widersprüchlich lizenziert** (Apache im Kopf, im selben Repo „proprietär“ für dieselben Werte) | K02 | mittel bis hoch | hoch (gleiche Folge wie R1) | **hoch** | Schriftliche Auskunft von MXCHIP. Der Kopf gilt nicht als Freigabe. Eigene, unabhängig abgeleitete Werte als Ziel (DI-03) |
| R3 | **Eigener Code ohne Lizenz und Urhebervermerk, aber öffentliches Remote.** „intern“ (D6) und „öffentlich“ passen nicht zusammen. Dritte haben ohne Lizenz keine Rechte, aber der Inhalt ist einsehbar | K16, K17 | hoch (besteht jetzt) | mittel | **hoch** | Entscheidung des Projektinhabers: Remote privat stellen oder Lizenz wählen; ADR-08 Regel 1 und Kopf angleichen; Urhebervermerk festlegen. **Nicht in dieser Untersuchung geändert** |
| R4 | **Rechtekette des eigenen Codes unklar:** Arbeitsverhältnis oder Auftrag (§ 69b UrhG), KI-Mitwirkung (43 von 44 Commits, Stand `f9e450c`) | K16, K17 | mittel | hoch bei proprietärer Auslieferung oder SDK | **mittel bis hoch** | Fachliche Klärung (F15, F16). Entscheidung dokumentieren |
| R5 | **Pflichttexte fehlen für die Auslieferung.** lwIP, ST, SSD1306 (zwei Urheber), newlib verlangen Hinweistexte bei Weitergabe. Eine Zusammenstellung (THIRD-PARTY-NOTICES) gibt es nicht | K06–K12, K14 | hoch, sobald Weitergabe | mittel | **mittel** | Hinweisdatei erzeugen und beilegen (eigener Schritt). Nicht Teil von DI-02 |
| R6 | **`newlib`- und `crt`-Lizenz nicht je Objekt belegt.** Die Paketdatei nennt auch LGPL- und GPL-Teile. Ob sie im Abbild stecken, ist aus den Paketdateien nicht belegt | K14, K15 | niedrig (die neun Objekte sind übliche String- und Typfunktionen) | mittel (Copyleft im Abbild wäre ein Verstoß gegen ADR-08 Regel 2) | **mittel** | Quelltextköpfe von `newlib` 3.3.0 für genau diese neun Objekte lesen; GCC-Laufzeit-Ausnahme belegen. Alternativ: eigene Ersatzfunktionen (DI-05, nur 9 Funktionen) |
| R7 | **LIS2MDL-Verweis läuft ins Leere**, `LICENSE-ST-lis2mdl-pid.txt` liegt wegen `*.txt` in `.gitignore` nicht im Repo | K10 | niedrig (Volltext in `NOTICE.md`) | niedrig | **niedrig** | Text in der Auslieferung beilegen; Ausnahmeregel in `.gitignore` oder Datei umbenennen (eigener Schritt) |
| R8 | **Herkunft der Schriftdaten 6x8 unbelegt** | K12 | niedrig | niedrig | **niedrig** | Upstream-Historie prüfen oder eigene Schrift (DI-05/06) |
| R9 | **Clean-Room nicht belegt:** „nur gelesen“ beruht auf Vermerken, ein Textvergleich mit NuttX, Linux und `wifi-host-driver` fehlt. Der Treiber (`firmware/drivers/bcm43362`, 63 008 Byte) verwendet gleiche Vorgänge wie die Quellen | K04 | niedrig bis mittel | mittel bis hoch (Apache verlangt bei Übernahme Vermerke; GPL wäre unvereinbar) | **mittel** | Ähnlichkeitsprüfung gegen die genannten Quellen als eigener Schritt; Fundstellen je Fakt dokumentieren |
| R10 | **Infineon-Alternativen nicht bewertet.** Firmware-Bedingungen unbekannt | K05 | – | mittel | **offen** | Lizenzvereinbarung des konkreten Downloads lesen (F8) |
| R11 | **Flash-Sicherung enthält fremde Firmware.** Liegt außerhalb des Repos, aber im Besitz des Projekts; Weitergabe wäre unzulässig | K19 | niedrig | hoch | **mittel** | Weitergabe ausschließen, Ablage dokumentieren, nur für Restore (Regel von bisher) |
| R12 | **Werkzeuge nicht vollständig erfasst** (`stlink-tools`, `dfu-util`, Systempakete) | K21 | niedrig | niedrig (nicht im Binary, ADR-08 Regel 3) | **niedrig** | Lizenz nach Installation prüfen |
| R13 | **Unfertige Aussagen in der Doku:** `docs/abhaengigkeiten.md` und `ssd1306/NOTICE.md` sind überholt (stehen auf „nicht im Build“) | K06–K11 | – | niedrig, aber irreführend bei Audit | **niedrig** | Doku nachziehen (eigener Schritt) |

## Beobachtungen zur Repository-Freigabe

- **Kein Herstellerbinär im Verlauf:** Die Suche über alle Referenzen nach PDF, `.a`, `.elf`, `.bin`, `.blob`, `43362*`, `nvram_image`, `wiced` ergab nur die Namen der eigenen Treiberdateien `bcm_*.c/.h`. Das bestätigt Gate G-B. `BEWIESEN` für die Dateinamen; Dateiinhalte der Historie wurden nicht durchsucht.
- **Öffentlicher Stand `origin/main`** enthält die Treiber `st-mems` (7 Dateien) und `ssd1306` (9 Dateien) mit Lizenztexten bzw. `NOTICE.md`. lwIP (95 Dateien) liegt nur im lokalen Stand (31 Commits voraus). Bei einem späteren Push gilt R3 für den gesamten Inhalt.
- **Hashwerte und Größen der Herstellerdateien** stehen in der Doku. Das sind Fakten über die Dateien, keine Inhalte, und wurden nicht beanstandet.

## Reihenfolge der Klärung (Vorschlag, ohne Entscheidung)

1. R3 und R4: Entscheidung des Projektinhabers (Lizenz, Sichtbarkeit, Rechteinhaber). Ohne sie ist keine Auslieferung planbar.
2. R1, R2: **Entscheidung 2026-12-17: keine Anfragen** an MXCHIP und Chiphersteller. Die Risiken bleiben ohne Klärung bestehen; ein Funkbetrieb mit der Herstellerfirmware bleibt nicht freigegeben (Erstfassung dieses Abschnitts: Anfragen parallel zu DI-03 und DI-04).
3. R5, R6, R9: technische Arbeiten, die ohne Dritte möglich sind.

## Fortschreibung: Stand der Risiken am 2026-12-17

| Nr. | Stand | Begründung |
|---|---|---|
| R1 | **unverändert hoch** | Chip-Firmware ohne Lizenztext; nicht im Repository; **keine Anfrage an Hersteller** (Entscheidung 2026-12-17), das Risiko bleibt bestehen |
| R2 | **unverändert hoch**, Teilminderung | Variante B angelegt, 2 von 27 Werten entschieden (`macaddr`, `ccode`), 69 Punkte offen; Widerspruch der Vorlage besteht weiter |
| R3 | **gemindert** | MIT festgelegt, `LICENSE` vorhanden, ADR-08 einheitlich, Remote bewusst öffentlich. Rest: Rechtekette (R4) |
| R4 | **offen, mittel bis hoch** | KI-Beteiligung 43 von 44 Commits; Faktenlage in `../ki-beteiligung.md`; Rechtsfragen offen |
| R5 | **gemindert** | `THIRD-PARTY-NOTICES` vorhanden; Wirksamkeit für die Auslieferung ist Rechtsfrage |
| R6 | **gemindert, Rest offen** | Quelltextköpfe belegt (Originalquelle, Debian-Patches berühren die Dateien nicht); **Objektvergleich nicht erfolgt**; Werbeklausel `_ctype_` vorsorglich erfüllt, rechtliche Wirkung offen |
| R7 | **erledigt** | Datei im Repository |
| R8 | **offen, niedrig** | Herkunft `Font_6x8` nicht belegt |
| R9 | **gemindert, Rest offen** | Textvergleich: exakt ≤ 11 Token; kein klassischer Clean-Room; Linux-Fassung früher unbekannt; WHD-Lizenzlage widersprüchlich (nur gelesen) |
| R10 | **offen** | AIROC nicht bewertet; Fakt: WHD-Ressourcen unter PBL 1.0 für andere Chips |
| R11 | **unverändert** | Flash-Sicherung enthält Herstellerfirmware, nicht im Repository |
| R12 | **offen, niedrig** | `stlink-tools`, `dfu-util` nicht erhoben |
| R13 | **erledigt** | `docs/abhaengigkeiten.md`, `ssd1306/NOTICE.md`, `st-mems/NOTICE.md` aktualisiert |
| neu R14 | **offen, mittel** | **Flash und Restore:** Das Überschreiben der Werksfirmware braucht vorher: zweite Backup-Kopie, gesicherte Optionsbytes und OTP, stabile Stromversorgung, Teil-Restore-Skript (`OFFENE-PUNKTE.md`, Abschnitt 4). Kein Hardwarezugriff fand statt |

