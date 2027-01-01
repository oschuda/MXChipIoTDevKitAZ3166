# Gassensor SGP30 (optional)

Eine zweite, unabhängige Option ist der Multichannel-Gassensor: [multigas.md](multigas.md).

Ab Firmware 0.2.0, Stand 2027-01-01 (0.13.0). **Auf dem Board noch nicht geprüft** `[UNBEKANNT]`. Geprüft ist der Ablauf gegen einen simulierten Sensor auf dem Host (`tests/host/test_sgp30.c`, 163 Prüfungen) `[BEWIESEN]` für die Logik, nicht für den Sensor.

## Was es ist

Ein Sensirion SGP30 misst Luftqualität über einen Metalloxid-Sensor und berechnet daraus **eCO2** (CO2-Äquivalent, ppm) und **TVOC** (flüchtige organische Verbindungen, ppb). Es sind berechnete Werte, **keine echte CO2-Messung**.

Die Funktion ist **zuschaltbar** und standardmäßig **aus**. Ohne Zuschaltung spricht die Firmware die Adresse `0x58` nie an. Telemetrie, Home-Assistant-Anmeldungen und Anzeige bleiben dann wie vorher.

## Anschluss

| Sensor | AZ3166 |
|---|---|
| VCC | 3,3 V (nicht 5 V) |
| GND | GND |
| SDA | PB9 (Kantenstecker Fläche 34, Arduino D14) |
| SCL | PB8 (Kantenstecker Fläche 33, Arduino D15) |

Der Sensor teilt sich den Bus I2C1 mit OLED (`0x3C`), HTS221 (`0x5F`), LSM6DSL (`0x6A`), LIS2MDL (`0x1E`) und LPS22HB (`0x5C`). Auf dem Bus liegen schon Pull-ups (10 kΩ). Module mit Spannungsregler und Pegelwandler (zum Beispiel Grove) können an 3,3 V betrieben werden. Ein nackter Sensor-Chip verträgt nur etwa 1,8 V. Anschließen nur bei ausgeschaltetem Board.

## Zuschalten

Mit MXFlash: Haken „Gassensor SGP30 zuschalten“, dann „Auf das Board schreiben“.

Über die Konsole (115200 Baud):

```
gassensor ein
speichern
```

`gassensor aus` schaltet ab. Der Wert steht im Konfigurationssatz (Byte 22, Bit 0) und gilt nach `speichern`. `zeigen` meldet `Gassensor: ein` oder `aus`, `status` den Betriebszustand: `aufwaermen`, `misst`, `nicht gefunden`, `gestoert`, dazu eCO2, TVOC und die Zahl der Fehler.

## Verhalten

- Alle 1000 ms eine Messung (der Sensor verlangt genau diesen Takt). Der Ablauf ist ein Zustandsautomat ohne Warteschleife: Kommando senden, 12 ms später lesen.
- Die ersten 15 Messungen nach dem Start liefern feste Werte (400 ppm / 0 ppb). Sie werden **nicht** gemeldet. Danach kommen gültige Werte. Die Telemetrie enthält `"c"` und `"o"` nur, solange der letzte Wert gültig ist; sonst nur `t` und `h`.
- Die absolute Feuchte (aus Temperatur und Luftfeuchte des HTS221) wird an den Sensor übergeben (höchstens alle 10 s, nur bei Änderung).
- Fehlt der Sensor, fällt er aus oder drei Lesungen hintereinander schlagen fehl (Bus oder Prüfsumme), wartet die Firmware 30 s und sucht neu. Ein fehlender Sensor verzögert den Start nicht und meldet keinen Fehler an Home Assistant.
- Bei einem Sensorabbruch (ABBRUCH E…) ruht der Gassensor wie alle anderen Sensoren.
- Eine gespeicherte Baseline gibt es nicht (Flash-Löschen stört den Funk). Nach jedem Neustart braucht der Sensor einige Zeit, bis die Werte stabil sind.

## MQTT und Home Assistant

Telemetrie: `{"v":1,"t":23.4,"h":45.6,"p":1013.2,"c":612,"o":35,"rssi":-52}` (`c` = eCO2 in ppm, `o` = TVOC in ppb).

Zusätzliche Anmeldungen (retained, nur mit Gassensor): `homeassistant/sensor/<id>/sgp30_eco2/config` (Geräteklasse `carbon_dioxide`, ppm) und `homeassistant/sensor/<id>/sgp30_tvoc/config` (`volatile_organic_compounds_parts`, ppb). Die ACL `homeassistant/sensor/%c/#` deckt beides ab. Längste Nachricht mit 16 Zeichen Knotenkennung: 354 Byte (Grenze 384).

## Offen

- Funktionsnachweis am Board: Adressprobe, Seriennummer, Werte im Vergleich mit einem zweiten Gerät.
- `i2c1_poll_read()` (Lesen ohne Registeradresse) ist neu und nur gegen das Registermodell der Host-Tests geprüft, nicht am Bus.
- Laufzeit des Busses: Eine Messung blockiert die Hauptschleife je Transaktion rund 1 ms (100 kHz, 9 Byte). Ob das im Betrieb neben dem WLAN-Treiber keine Spuren hinterlässt, ist am Board zu messen.
