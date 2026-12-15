# ADR-07: Konfigurationsspeicher

**Status:** Entwurf · **Stand:** 2026-12-14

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
