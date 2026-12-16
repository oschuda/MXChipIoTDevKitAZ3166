# ADR-07: Konfigurationsspeicher

**Status:** Format, Prüfung und Ablauf umgesetzt und auf dem Host geprüft (2026-12-16). Flashzugriff auf dem Board offen · **Stand:** 2026-12-16

## Kontext

WLAN-Zugangsdaten und Gerätekonfiguration müssen einen Neustart überleben. Zugangsdaten dürfen nicht im Quellcode stehen.

## Optionen

1. Internes Flash (Sektor reserviert)
2. Externes SPI-Flash. Quellen nennen „1M+2M Byte SPI Flash“ für das WLAN-Modul, Zuordnung zu Modul oder Board ist [PLAUSIBEL] und zu prüfen.

## Vorläufige Empfehlung

Option 1 oder 2, abhängig vom Schaltplan. Format mit Versionsnummer und CRC.

## Offener Prüfbedarf

- Vorhandensein und Größe des externen Flash klären.
- Schreibzyklen und Wear-Strategie bewerten.

## Konsequenzen

Ein fehlerhafter Schreibvorgang darf die Konfiguration nicht unbrauchbar machen (zwei Kopien oder Commit-Marker).

## Nachtrag 2026-12-16: Umsetzung

| Punkt | Festlegung |
|---|---|
| Ort | internes Flash, Sektoren 10 (`0x080C0000`) und 11 (`0x080E0000`), je eine Kopie (`docs/phase2-vorbereitung.md`, 2.62 A) |
| Datensatz | 300 Byte: Kennung `EDGC`, Fassung 1, Zähler, Felder, CRC-32 (`firmware/app/config/edge_config.h`) |
| Pflichtfelder | Land, Sendeleistung, Netzname, Kennwort, Broker, Port, IP-Art. **Keine Vorgaben.** Fehlt etwas, gibt es keine Konfiguration, und der Funk bleibt aus |
| Speichern | in die andere Kopie schreiben, Kennung zuletzt, zurücklesen, **dann** die alte Kopie löschen. Bei Stromausfall gilt der alte oder der neue Stand, nie ein halber |
| Löschen | beide Kopien, mit Prüfung. Ein ersetztes Kennwort bleibt nicht in der alten Kopie stehen |
| Eingabe | lokale Konsole ohne Echo (`config_console.h`). Ausgaben nennen Felder, nie Werte |

**Schreibzyklen:** Geschrieben wird nur auf Befehl. Bei 10 000 Zyklen je Sektor (üblicher Datenblattwert der STM32F4, `[PLAUSIBEL]`) ist kein Ausgleich nötig.

**Offen, braucht das Board:** Flashzugriff für das Ziel, Empfang der Konsole und die Frage, ob das Löschen eines 128-KB-Sektors in die Watchdog-Frist von 2 s passt (Gate G-F).

**Bleibende Schwäche:** Die Werte stehen **unverschlüsselt** im Flash. Wer das Board hat und SWD benutzen kann, liest sie aus. Abhilfe wären der Leseschutz des STM32 oder der Sicherheitschip (`STSAFE-A100`, bisher nicht angefasst). Beides ist nicht entschieden.
