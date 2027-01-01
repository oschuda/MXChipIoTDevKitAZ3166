# ADR-07: Konfigurationsspeicher

**Status:** Format, Prüfung und Ablauf umgesetzt, am Host und am Board geprüft · **Stand:** 2027-01-01, Firmware 0.13.0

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
| Datensatz | 316 Byte: Kennung `EDGC`, Fassung 2, Zähler, Felder, CRC-32 (`firmware/app/config/edge_config.h`). Nachtrag 2026-12-23: Fassung 1 hatte 300 Byte; die Knotenkennung (16 Byte bei Offset 300) hat Länge und Fassung geändert, Sätze der Fassung 1 werden abgelehnt (nie geschrieben). Nachtrag 2026-12-24 (Firmware 0.2.0): Byte 22 trägt Optionen (Bit 0 = Gassensor), Byte 23 bleibt 0; Fassung und Länge bleiben, frühere Sätze bleiben gültig |
| Pflichtfelder | Knotenkennung (seit Fassung 2), Land, Sendeleistung, Netzname, Kennwort, Broker, Port, IP-Art. **Keine Vorgaben.** Fehlt etwas, gibt es keine Konfiguration, und der Funk bleibt aus |
| Speichern | in die andere Kopie schreiben, Kennung zuletzt, zurücklesen, **dann** die alte Kopie löschen. Bei Stromausfall gilt der alte oder der neue Stand, nie ein halber |
| Löschen | beide Kopien, mit Prüfung. Ein ersetztes Kennwort bleibt nicht in der alten Kopie stehen |
| Eingabe | lokale Konsole ohne Echo (`config_console.h`). Ausgaben nennen Felder, nie Werte |

**Schreibzyklen:** Geschrieben wird nur auf Befehl. Bei 10 000 Zyklen je Sektor (üblicher Datenblattwert der STM32F4, `[PLAUSIBEL]`) ist kein Ausgleich nötig.

**Am Board geprüft (2026-12-24):** Konsole und Flashzugriff arbeiten, das Löschen eines 128-KB-Sektors dauert 0,89 bis 0,90 s, das Watchdog-Budget wird eingehalten (E-101). Gate G-F ist damit erfüllt.

**Stand Flashzugriff (2026-12-16, nur Host):** `firmware/sys/sys_flash.c` und `platform/stm32f412rg/sys_flash_stm32.c`. Löschen und Programmieren laufen aus dem RAM mit gesperrten Interrupts und treten den Watchdog (2 000 ms) in der Warteschleife. Geprüft wird: höchstens 1 000 ms zwischen zwei Tritten, höchstens 10 s je Vorgang. Damals nur gegen simulierten Flash bestanden.

**Bleibende Schwäche:** Die Werte stehen **unverschlüsselt** im Flash. Wer das Board hat und SWD benutzen kann, liest sie aus. Abhilfe wären der Leseschutz des STM32 oder der Sicherheitschip (`STSAFE-A100`, bisher nicht angefasst). Beides ist nicht entschieden.

**Nachtrag Optionen (Firmware 0.2.0/0.3.0):** Byte 22 trägt Optionsbits: Bit 0 = Gassensor SGP30, Bit 1 = Multichannel-Gassensor (beide zugleich erlaubt); Byte 23 bleibt 0, ein unbekanntes Bit macht den Satz ungültig. Fassung 2 und Länge 316 bleiben.

**Nachtrag MAC-Adresse (Firmware 0.4.0):** Mit gesetzter MAC-Adresse hat der Datensatz die Fassung 3 und 324 Byte (Byte 316 bis 321 Adresse, 322/323 null); ohne bleibt es bei Fassung 2 mit 316 Byte. Der Leser nimmt beide. Siehe [mac-adresse.md](../mac-adresse.md).

**Nachtrag Protokolle (Firmware 0.5.0):** Byte 22, Bit 2 = Modbus ein, Bit 3 = MQTT **aus**. So bedeuten alte Datensätze unverändert „MQTT ein, Modbus aus“. Ist beides aus, wird der Satz abgelehnt. Ohne MQTT dürfen Broker (leer) und Port (0) fehlen. Fassungen und Längen bleiben. Siehe [ADR-09](ADR-09-modbus.md).

**Nachtrag weitere Schalter:** Byte 22, Bit 4 bis 7: Fernneustart (0.6.0), Fernverstellung der Sendeleistung je Protokoll (0.11.0) und IPv6 (0.13.0). Das Optionsbyte ist damit voll belegt. Ältere Firmware lehnt Datensätze mit ihr unbekannten Bits ab ([versionierung.md](../versionierung.md)).
