# ADR-02: WLAN-Anbindung

**Status:** Vorschlag, abhängig von ADR-01 und ADR-08 · **Stand:** 2026-12-14

> **Stand 2027-01-01: überholt.** Umgesetzt ist ein eigener Treiber für den BCM43362 über SDIO mit lwIP und eigener WPA2-Anmeldung, ohne WICED und ohne NetX Duo. Er lief am Board 11 Stunden unter Last ohne Ausfall ([Evidenzregister](../evidenz.md), E-080 und E-108). Herkunft: [bcm43362-clean-room.md](../compliance/bcm43362-clean-room.md).

## Kontext

Der AZ3166 nutzt das WLAN-Modul **EMW3166** (MXCHIP, 802.11 b/g/n) mit Broadcom-Chip (BCM43362 laut CNX Software, nicht unabhängig bestätigt). Quellen: Mouser DS0047EN, Seeed-Datenblatt, Zephyr-Doku.

Der Referenzcode zeigt: WLAN-Treiber (WICED) und TCP/IP-Stack (NetX Duo) laufen auf dem STM32 (REF-003). Es gibt kein Socket-Offloading.

Der Bus zum WLAN-Chip ist vermutlich SDIO (REF-005). Die frühere Vermutung über SPI beruhte auf der Zephyr-Definition. Dort ist PB13 bis PB15 jedoch I²S2 für den Audio-Codec (REF-007). Damit entfällt der Widerspruch.

Hinweis: Der Ausgangsentwurf und die Nutzerangabe nannten EMW3080. Die Quellen nennen EMW3166.

## Optionen

| Option | Beschreibung | Bewertung |
|---|---|---|
| 1: Socket-API des Moduls | Ursprüngliche Annahme | **Entfällt**, nicht vorhanden (REF-003) |
| 2: WICED-Treiber plus NetX Duo, wie Referenz | Architektur des Referenzcodes übernehmen, Code nicht kopieren | Machbar. Abhängig von WICED-Binärdateien (REF-004). Lizenz offen. |
| 3: Eigener WLAN-Treiber aus Datenblatt | Vollständig eigene Implementierung | Hoher Aufwand, Datenblatt nicht vollständig gelesen. Für Phase 4 nicht realistisch. |

## Empfehlung

**Option 2.** Sie ist die einzige Option, die im Referenzcode belegt ist.

Die Umsetzung hängt an zwei Bedingungen:

1. ADR-01 bleibt bei ThreadX und NetX Duo.
2. ADR-08, Regel 5: Die WLAN-Binärdateien erhalten eine Einzelfreigabe mit geklärter Lizenz. Bis dahin werden sie nur in einer isolierten Quellenanalyse untersucht und nicht in den Build übernommen.

## Offener Prüfbedarf

- Schaltplan und Datenblatt DS0047EN: SDIO-Pins und Versorgung des WLAN-Moduls bestätigen.
- Herkunft und Lizenz von `43362A2_bin.c` und `libwiced_sdk_bin.a` klären (REF-004).
- Verhalten bei Verbindungsverlust messen (Phase 4).

## Konsequenzen

- Der Netzwerkpfad belegt rund 47 KB SRAM (`docs/speicherbudget.md`, Abschnitt Revision).
- Phase 4 ist blockiert, bis die Lizenz der WLAN-Binärdateien geklärt ist.
