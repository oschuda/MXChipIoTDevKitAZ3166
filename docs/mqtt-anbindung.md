# MQTT-Anbindung des Boards (AZ3166): Anleitung

Stand 2027-01-01, Firmware 0.13.0. Für alle, die das Board an einen MQTT-Broker anbinden, ohne den Firmware-Code zu kennen. Marken: `[BEWIESEN]` (am Board, am Host oder im Code geprüft), `[UNBEKANNT]` (noch nicht geprüft).

**Kurz:** Das Board ist ein MQTT-**Client**. Es verbindet sich über WLAN mit einem Broker, den Sie betreiben, und schickt dorthin Temperatur, Luftfeuchte, Luftdruck, Bewegungswerte und Tastendrücke. Einen Broker auf dem Board gibt es nicht und kann es nicht geben (kein Platz, keine Implementierung). Ab Firmware 0.5.0 nimmt es Befehle für seine LEDs an, siehe [leds.md](leds.md). MQTT lässt sich seitdem auch abschalten, wenn nur [Modbus](modbus.md) gebraucht wird.

## 1. Was das Board schickt

`<id>` ist die Knotenkennung (1 bis 16 Zeichen aus `a-z`, `0-9`, `-`, `_`). Sie ist zugleich die **Client-ID**.

| Topic | Inhalt | QoS | retained |
|---|---|---|---|
| `homesphere/edge/<id>/telemetry` | `{"v":1,"t":23.4,"h":45.6}` (°C, % relative Feuchte), ab 0.12.0 zusätzlich `"p"` (Luftdruck in hPa) und `"rssi"` (Empfangspegel in dBm), etwa alle 3 s | 0 | nein |
| `homesphere/edge/<id>/motion` | Beschleunigung, Drehrate, Magnetfeld (Firmware ab 0.12.0), siehe [sensoren-tasten.md](sensoren-tasten.md) | 0 | nein |
| `homesphere/edge/<id>/button/a`, `…/button/b` | `press` bei jedem Tastendruck (Firmware ab 0.12.0) | 0 | nein |
| `homesphere/edge/<id>/availability` | `online` nach jedem Verbindungsaufbau, bei Ausfall vom Broker als „Last Will“ `offline` | 1 | ja |
| `homeassistant/sensor/<id>/hts_temp/config` | Home-Assistant-Anmeldung der Temperatur (JSON, höchstens 384 Byte) | 1 | ja |
| `homeassistant/sensor/<id>/hts_hum/config` | Home-Assistant-Anmeldung der Luftfeuchte | 1 | ja |
| `homeassistant/sensor/<id>/lps_press/config`, `…/wlan_rssi/config` | Home-Assistant-Anmeldung von Luftdruck und Empfangspegel (Firmware ab 0.12.0) | 1 | ja |
| `homeassistant/device_automation/<id>/button_a/config`, `…/button_b/config` | Home-Assistant-Anmeldung der Tasten (Firmware ab 0.12.0) | 1 | ja |
| `homeassistant/sensor/<id>/sgp30_eco2/config`, `…/sgp30_tvoc/config` | nur mit zugeschaltetem Gassensor SGP30 (Firmware ab 0.2.0): eCO2 (ppm) und TVOC (ppb). Die Telemetrie enthält dann zusätzlich `"c"` und `"o"`. Siehe [gassensor.md](gassensor.md) | 1 | ja |
| `homeassistant/sensor/<id>/mgas_no2/config`, `…/mgas_eth/config`, `…/mgas_voc/config`, `…/mgas_co/config` | nur mit zugeschaltetem Multichannel-Gassensor (Firmware ab 0.3.0): Rohwerte des Wandlers (Einheit `ADC`, keine Geräteklasse, keine ppm). Die Telemetrie enthält dann zusätzlich `"no2"`, `"eth"`, `"voc"`, `"co"`. Siehe [multigas.md](multigas.md) | 1 | ja |
| `homesphere/edge/<id>/led/user`, `…/led/rgb`, `…/led/farbe` | Zustand der LEDs (Firmware ab 0.5.0): `ON`/`OFF` bzw. `R,G,B` | 1 | ja |
| `homeassistant/light/<id>/led_user/config`, `…/led_rgb/config` | Home-Assistant-Anmeldung der beiden LEDs (Firmware ab 0.5.0) | 1 | ja |

Das Board **abonniert** `homesphere/edge/<id>/led/+/set` (QoS 1). Befehle und Regeln: [leds.md](leds.md). Nur wenn eingeschaltet, kommen `…/sys/reboot/set` ([fernneustart.md](fernneustart.md)) und `…/sys/txpower/set` ([sendeleistung.md](sendeleistung.md)) dazu. Den Zustand der Sendeleistung meldet das Board dann auf `…/sys/txpower`.

`[BEWIESEN]` am Board: 11 Stunden unter Last mit einer einzigen Verbindung und ohne Lücke in den Messwerten (0.13.0, [modbus.md](modbus.md)). `[UNBEKANNT]`: Ob Home Assistant die Anmeldungen wie gedacht anzeigt.

## 2. Was der Broker bieten muss

1. **Eine Verbindung ohne TLS** (einfaches TCP, MQTT 3.1.1). Verschlüsselung kann das Board nicht. Benutzer und Kennwort gehen daher unverschlüsselt durch Ihr Netz. Nur im eigenen, vertrauenswürdigen Netz verwenden.
2. **Ein eigenes Konto** für das Board. Es braucht Schreibrecht auf die Topics oben und Leserecht auf die LED-Befehle. Beispiel für Mosquitto (`acl_file`):
   ```
   user <benutzer>
   pattern write homesphere/edge/%c/#
   pattern write homeassistant/sensor/%c/#
   pattern write homeassistant/light/%c/#
   pattern write homeassistant/device_automation/%c/#
   pattern read homesphere/edge/%c/led/+/set
   ```
   `%c` ist die Client-ID, also die Knotenkennung. Ein Konto, das das Board nur unter seiner eigenen Kennung schreiben lässt, schützt vor Verwechslungen.
3. **Erreichbar aus dem WLAN**, in dem das Board hängt (Adresse und Port). Ein Name statt einer Adresse braucht einen DNS-Dienst.
4. Der Broker sollte retained Nachrichten behalten. Nach einem Neustart eines Brokers ohne Speicher fehlt die Anmeldung für Home Assistant, bis das Board neu verbindet.

## 3. Was im Board eingestellt wird (Konfigurationssatz)

Eingestellt wird über die serielle Konsole oder mit MXFlash. Der Satz liegt im Flash (Sektor 10 oder 11) und enthält: Knotenkennung, Land (`DE`), Sendeleistung, WLAN-Name und -Kennwort, Broker (Adresse oder Name) und Port, Benutzer und Kennwort des Brokers, DHCP oder feste IP, dazu die zuschaltbaren Funktionen. Für Entwickler: `firmware/tools/config_record.py` baut ihn auch **außerhalb des Repositorys** (Rechte 600). Zugangsdaten gehören nie in Chat, Doku oder Commits. Beispiel mit Platzhaltern:
```
knoten = <kennung>
land = DE
leistung = 3
ssid = <WLAN-NAME>
kennwort = <WLAN-KENNWORT>
broker = <BROKER-ADRESSE>
port = <PORT>
benutzer = <BROKER-BENUTZER>
brokerkennwort = <BROKER-KENNWORT>
ip = dhcp
```
Das Board kann nur **2,4 GHz mit WPA2** und kein 5 GHz und kein WPA3. Die Sendeleistung ist auf höchstens 13,5 dBm begrenzt (Land `DE`). 3 dBm ist ein vorsichtiger Testwert.

## 4. Anbindung prüfen

Auf einem Rechner im selben Netz wie der Broker, mit einem Konto, das lesen darf:
```
mosquitto_sub -h <BROKER-ADRESSE> -p <PORT> -u <LESE-BENUTZER> -P <KENNWORT> -t 'homesphere/edge/<id>/#' -v
```
Dann sollten nach dem Einschalten des Boards erscheinen:
1. `homesphere/edge/<id>/availability online`
2. alle etwa 3 s `homesphere/edge/<id>/telemetry {"v":1,"t":…,"h":…,"p":…,"rssi":…}`

Zum Prüfen des Last Will: Board vom Strom trennen. Nach etwa 45 s (1,5 × Keepalive von 30 s) meldet der Broker `offline`.

## 5. Wenn nichts ankommt

Das Display zeigt in der zweiten Zeile rechts `MQ` oder `BI`, sobald der Broker verbunden ist ([leds.md](leds.md)). Mehr nennt `status` auf der Konsole. Auch der Broker-Log hilft:

| Befund im Broker-Log | Bedeutung |
|---|---|
| keinerlei Verbindung mit der Kennung | Das Board kommt nicht ins WLAN oder nicht zum Broker: Empfang, 5-GHz-Netz, falsche WLAN-Daten, Adresse/Port, Firewall |
| Verbindung, aber „not authorised“ oder Abbruch | Benutzer oder Kennwort falsch, oder ACL verbietet das Topic |
| Verbindung, dann sofort getrennt | Client-ID passt nicht zur ACL (`%c`) |
| `online`, aber keine Telemetrie | Schreibrecht auf `telemetry` fehlt |
| Telemetrie, aber die LEDs reagieren nicht | Leserecht auf `led/+/set` fehlt. Zeile `LED:` bei `status` ansehen |
| Telemetrie, aber keine Entität in Home Assistant | Anmeldungen (`config`) fehlen oder sind zu groß |

Das Board versucht den WLAN-Verbindungsaufbau alle 15 s neu (Wartezeit bis 60 s) und den MQTT-Aufbau mit Wartezeit von 1 bis 60 s.

## 6. Grenzen (heute)

Kein TLS. Befehle nur für die LEDs und, wenn eingeschaltet, für Neustart und Sendeleistung, nie für die übrige Konfiguration. Messwerte werden nicht gespeichert: Was während einer Unterbrechung gemessen wird, fehlt beim Broker. Kein automatisches Ablaufen alter Werte in Home Assistant (`expire_after`, nicht entschieden). Mehr Einzelheiten und der Prüfstand: [mqtt-homeassistant.md](mqtt-homeassistant.md).
