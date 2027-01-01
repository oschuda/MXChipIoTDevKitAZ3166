# ADR-01: Laufzeitmodell

**Status:** Freigegeben unter Vorbehalt (Entscheidung des Nutzers, 2026-12-14) · **Stand:** 2026-12-14

> **Stand 2027-01-01: überholt.** Die Firmware blieb ohne Betriebssystem (Superloop, `NO_SYS` in lwIP). ThreadX und NetX Duo wurden nicht eingebaut. Der eigene WLAN-Treiber mit lwIP braucht weit weniger RAM als hier angenommen, gemessene Werte: [speicherbudget.md](../speicherbudget.md). Der Text unten ist die Entscheidung von 2026-12-14.

## Kontext

256 KB SRAM sind die harte Grenze. Der WLAN-Pfad des AZ3166 läuft auf dem MCU: WICED-Treiber plus NetX Duo unter ThreadX (`docs/referenzen.md`, REF-003). Das Referenzprojekt SampleX zeigt die Anwendungsstruktur mit Threads und Modulen (REF-009).

Die frühere Annahme, das WLAN-Modul entlaste den SRAM durch Socket-Offloading, ist widerlegt.

## Optionen

| Option | Vorteile | Nachteile |
|---|---|---|
| A: ThreadX (MIT) mit NetX Duo, Anwendung als Threads | Referenz-Stack für dieses Board belegt (REF-003, REF-009). MIT-Lizenz (REF-011). | Höherer RAM-Bedarf (Thread-Stacks, Paketpuffer, ca. 47 KB für den Netzwerkpfad). Abhängig von WICED-Binärdateien (REF-004). |
| B: Bare-Metal-Superloop mit eigenem Scheduler | Kleinster Overhead, volle Kontrolle | WICED ohne ThreadX ist nicht belegt. Eigener TCP/IP-Anschluss nötig. Hohes Risiko. |
| C: Zephyr | Vorhandene Board-Definition | WLAN nicht unterstützt (E-011). Ausgeschlossen. |

## Entscheidung

**Option A, unter Vorbehalt.**

Der Vorbehalt ist durch den Nutzer festgelegt:

1. **Reale Messung** der Stacks, NetX-Paketpuffer und WICED-Puffer, zusammen mit Audio- und KWS-Speicher, gegen die 256 KB SRAM. Die Messung erfolgt auf dem Board (`.map`-Datei und Laufzeitmessung).
2. **Fallback:** Reicht das Gesamtbudget inklusive Audio und KWS nicht, wird Option B mit schlankem Stack eingesetzt. Der Fallback ist damit definiert, aber nicht umgesetzt.

## Revisionsbedingung (Nutzerentscheidung, 2026-12-14)

Der Linker nutzt 128 KB SRAM (REF-012). ADR-01 wird **zugunsten eines schlankeren Ansatzes revidiert**, wenn die reale Messung eines der folgenden Kriterien erfüllt:

1. ThreadX, NetX Duo und WICED zusammen belegen mehr als 50 % des 128-KB-SRAM (64 KB), ohne Audio- und KWS-Puffer.
2. Netzwerk, Audio, KWS und Anwendung zusammen überschreiten 128 KB minus 8 KB Stack-Reserve. Der Linker bricht dann mit `ASSERT` ab.
3. Die Stack-Watermark eines Threads zeigt weniger als 1 KB Reserve in einem Betriebszustand unter Last.

Die Revision bedeutet: Bare-Metal-Scheduler oder Event-Ansatz, mit reduzierten Puffern oder Funktionen. Die Entscheidung trifft der Nutzer nach Vorlage der Messwerte.

## Messstufen (bestätigt 2026-12-14, Entscheidung D1)

Stand: Phase 1 hat ein Bare-Metal-Grundgerüst, kein ThreadX (Abweichung von „Konsequenzen“). WICED ist durch ADR-08 gesperrt, deshalb ist Kriterium 1 derzeit nicht messbar. Vorgeschlagene Stufen:

| Stufe | Inhalt | Messung | Voraussetzung |
|---|---|---|---|
| S1 | Grundgerüst bare-metal | statisch 40 B (erledigt) | keine |
| S2 | Phase-2-Treiber | statisch und Stack-Watermark | Phase-2-Freigabe |
| S3 | ThreadX + NetX Duo ohne WICED | Teilwert zu Kriterium 1 und 3 | Freigabe, MIT-Quellen |
| S4 | mit WICED | Kriterium 1 und 2 vollständig | ADR-08 Einzelfreigabe |

Die Zeile „ThreadX-Grundgerüst in Phase 1“ unter „Konsequenzen“ verschiebt sich damit auf S3. Entscheidungsvorlage für D1 bis D4: `docs/adr/gate-entscheidungen.md`. Die Prozentschwellen beziehen sich auf 128 KB; die Hardware hat 256 KB (E-062).

## Vorschlag für die Messung (zur Freigabe)

- Stack-Watermark je Thread (ThreadX-Funktion, zur Prüfung)
- Verbrauch der NetX-Paketpuffer aus der Speichernutzung
- Summe aus Netzwerk, Audio, KWS und Anwendung gegen 256 KB, mit Reserve. Die Reserve-Größe ist noch festzulegen.

## Konsequenzen

- Phase 1 bare-metal, ThreadX ab S3. Die Speichermessung ist Teil von Phase 1 (nicht nur Phase 0).
- Die Firmware hängt von den WICED-Binärdateien ab (ADR-08, Regel 5). Diese Abhängigkeit bleibt bestehen, bis die Lizenz geklärt ist.
