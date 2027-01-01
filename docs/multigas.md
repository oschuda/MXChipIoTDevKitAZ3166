# Multichannel-Gassensor (optional)

Zweite, unabhängige Gassensor-Option, ab Firmware 0.3.0. Vorgabe: **aus**. Kann zusammen mit dem SGP30 ([gassensor.md](gassensor.md)) betrieben werden.

## Was es ist

Das Grove-Modul **Multichannel Gas Sensor V2** (Seeed) trägt vier MEMS-Elemente an einem eigenen Mikrocontroller, der über I2C Rohwerte liefert:

| Kanal | Element | Zielgas | Telemetrie-Schlüssel | HA-Entität |
|---|---|---|---|---|
| 1 | GM-102B | NO2 | `no2` | `mgas_no2` |
| 2 | GM-302B | Ethanol | `eth` | `mgas_eth` |
| 3 | GM-502B | VOC | `voc` | `mgas_voc` |
| 4 | GM-702B | CO | `co` | `mgas_co` |

**Es sind Rohwerte des Wandlers (Zählwerte, 10 Bit), keine ppm.** Der Hersteller veröffentlicht in Bibliothek und Wiki keine Umrechnung; die Firmware erfindet keine. Die Werte taugen für Trends und Schwellen (steigt = mehr Gas), nicht für absolute Konzentrationen. Home Assistant zeigt sie mit der Einheit `ADC` ohne Geräteklasse.

## Anschluss und Protokoll

- I2C1 wie die anderen Sensoren (PB8 = SCL, PB9 = SDA), Adresse `0x08`, 3,3 V. **Hardware nicht geprüft**; vor dem Einschalten Spannungsversorgung und Pegel am Modul prüfen (Rückspeisung vermeiden, nur eine Spannungsquelle).
- Protokoll nach der Herstellerbibliothek Seeed_Arduino_MultiGas (MIT): Heizer ein `0xFE`; je Kanal 1 Byte senden (`0x01`, `0x03`, `0x05`, `0x07`), 4 Byte lesen, little-endian.
- Messrunde alle 1000 ms (vier Kanäle nacheinander, ohne Warteschleife). Drei fehlgeschlagene Runden in Folge oder fehlender Sensor: 30 s Pause, dann neue Suche.
- Aufheizzeit: vom Hersteller **nicht angegeben [UNBEKANNT]**. Die Firmware meldet Werte erst 30 s nach dem Einschalten (Annahme, am Gerät zu prüfen). Metalloxid-Sensoren brauchen für stabile Werte meist deutlich länger.

## Einschalten

MXFlash: Auswahl „Gassensor“ → „Multichannel“ oder „SGP30 und Multichannel“. Konsole:

```
multigas ein
speichern
```

`multigas aus` schaltet ab. Der Wert steht im Konfigurationssatz (Byte 22, Bit 1) und gilt nach `speichern`. `zeigen` meldet `Multigas: ein|aus`, `status` den Zustand (`aus`, `suche`, `heizt`, `ok`, `fehlt`) mit den vier Rohwerten und der Fehlerzahl. `version` nennt `multigas` in der Zeile `Funktionen:`.

## Telemetrie und Anmeldung

`{"v":1,"t":21.5,"h":45.0,"c":612,"o":35,"no2":310,"eth":420,"voc":388,"co":251}` — jeder Teil nur, wenn sein Sensor gültige Werte liefert. Ab 0.12.0 kommen `p` und `rssi` dazu. Die Ausgangswarteschlange fasst 16 Nachrichten, genug für alle Anmeldungen mit beiden Gassensoren.

## Grenzen

- Nicht am Board und nicht am Bus geprüft; Host-Tests (`tests/host/test_mgas.c`) laufen gegen einen simulierten Sensor.
- Eine Konfiguration mit gesetztem Multigas-Bit lehnt Firmware vor 0.3.0 als ungültig ab; Firmware 0.2.x kennt nur Bit 0.
- Bei einem Sensorabbruch (ABBRUCH E…) ruht der Sensor wie alle anderen.
