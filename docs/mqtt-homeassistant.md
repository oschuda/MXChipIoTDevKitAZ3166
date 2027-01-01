# MQTT und Home Assistant: Nachrichten im Einzelnen und Prüfstand

Stand 2027-01-01, Firmware 0.13.0. Zum Einrichten genügt [mqtt-anbindung.md](mqtt-anbindung.md). Dieses Dokument nennt die Einzelheiten für Entwickler und was geprüft ist. Marken: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`.

Quelltext: `firmware/app/phase2/discovery.c`, `mqtt_step.c`, `firmware/net/edge_net.c`, `ip_port.c`, `firmware/sys/sys_netapp.c`.

## 1. Knotenkennung

Pflichtfeld ohne Vorgabe (Konsole `knoten`), 1 bis 16 Zeichen aus `a-z`, `0-9`, `-`, `_`. Sie bestimmt alle Topics und ist zugleich die **MQTT-Client-ID**. Haben zwei Boards dieselbe Kennung, trennt der Broker sie abwechselnd.

## 2. Ablauf und Grenzen

- **Nach jedem Verbinden:** `online`, dann alle Anmeldungen, dann Messwerte. So stimmt der Broker auch nach einem Neustart ohne Speicher wieder.
- **Keep-Alive** 30 s, Wiederverbindung mit Wartezeit 1 bis 60 s.
- **Last Will:** `offline`, QoS 1, retained. Die Verbindung wird ohne DISCONNECT getrennt, damit der Broker ihn auslöst.
- **Grenzen:** Topic höchstens 64 Zeichen, Nutzlast höchstens 384 Byte.
- **Kein TLS** (ADR-03): Zugangsdaten gehen im Klartext durch das Netz.

Alle Topics mit Inhalt, QoS und retained stehen in [mqtt-anbindung.md](mqtt-anbindung.md), Abschnitt 1.

## 3. Anmeldungen bei Home Assistant

Präfix `homeassistant`, alle QoS 1 und retained, `<id>` ist die Knotenkennung.

| Topic | Inhalt | Wann |
|---|---|---|
| `sensor/<id>/hts_temp/config`, `…/hts_hum/config` | Temperatur, Luftfeuchte | immer |
| `sensor/<id>/lps_press/config`, `…/wlan_rssi/config` | Luftdruck, Empfangspegel | ab 0.12.0 |
| `light/<id>/led_user/config`, `…/led_rgb/config` | gelbe LED, RGB-LED mit Farbe | ab 0.5.0 |
| `device_automation/<id>/button_a/config`, `…/button_b/config` | Tasten als Auslöser | ab 0.12.0 |
| `sensor/<id>/sgp30_eco2/config`, `…/sgp30_tvoc/config` | eCO2, TVOC | nur mit SGP30 |
| `sensor/<id>/mgas_no2/config`, `…/mgas_eth/config`, `…/mgas_voc/config`, `…/mgas_co/config` | Rohwerte | nur mit Multichannel-Sensor |

- **Felder der Sensoren:** `name`, `uniq_id`, `stat_t`, `val_tpl`, `unit_of_meas`, `dev_cla`, `stat_cla`, `avty_t` und `dev` mit `ids` = `<id>` und `name` = `EdgeNode <id>`.
- **RGB-LED:** Schema `basic` mit `rgb_cmd_t` und `rgb_stat_t`, ohne eigenes Topic für die Helligkeit.
- **Nicht angemeldet:** Bewegungswerte (Topic `motion`), Fernneustart und Sendeleistung.
- **Nicht enthalten:** `expire_after`. Das Topic `homeassistant/status` wertet das Board nicht aus, die gespeicherten Anmeldungen liefert der Broker nach.

## 4. Was geprüft ist

| Prüfung | Ergebnis |
|---|---|
| Board am echten Broker (Mosquitto 2.0.21), 11 h unter Last | eine Verbindung ohne Unterbrechung, 13 329 Messwerte ohne Lücke `[BEWIESEN]`, [modbus.md](modbus.md) |
| Anmeldungen vom Board am Broker | angekommen und gespeichert `[BEWIESEN]` |
| Rechte am Broker, falsches Kennwort, Last Will, Neustart des Brokers | 19 von 19 Prüfungen mit einem Ersatz-Client (2026-12-23) `[BEWIESEN]` für die Broker-Seite |
| Länge und Felder aller Anmeldungen, auch mit längster Kennung | Host-Test `test_discovery.c` `[BEWIESEN]` |
| Abbrüche, Paketverlust, zerstückelte Nachrichten | Host-Test `test_edge_net.c` mit simuliertem Netz `[BEWIESEN]` für den Simulator |
| **Anzeige in einer echten Home-Assistant-Instanz** | **offen `[UNBEKANNT]`** (Evidenzregister E-074) |

## 5. Offene Prüfung in Home Assistant

Am besten in einer **getrennten Testinstanz**, denn die MQTT-Integration kennt `[PLAUSIBEL]` nur einen Broker, und ein Umstellen stört alle vorhandenen MQTT-Geräte.

1. MQTT-Integration mit dem Broker des Boards verbinden, Erkennung eingeschaltet, Präfix `homeassistant`. Das Konto braucht Leserecht auf `homeassistant/#` und `homesphere/edge/#` und Schreibrecht auf die LED-Befehle.
2. Prüfen:
   - Ein Gerät „EdgeNode `<id>`“ mit vier Sensoren, zwei Lichtern und zwei Auslösern erscheint.
   - Die Werte folgen der Anzeige am Board, im Protokoll von Home Assistant steht kein Vorlagenfehler.
   - Die Sensoren haben `state_class: measurement`, eine Langzeitstatistik entsteht.
   - Board stromlos machen: Nach rund 45 s sind alle Werte „nicht verfügbar“, nach dem Einschalten kehren sie zurück.
   - RGB-LED färben, dann nur dimmen und am Topic `led/farbe/set` mitlesen. Orange `255,128,0` bei halber Helligkeit sollte etwa `128,64,0` ergeben.
3. Datum, Version von Home Assistant und Ergebnis je Punkt hier und im Evidenzregister eintragen.

## 6. Alte Einträge löschen

Nach dem Ändern der Knotenkennung bleiben die alten Anmeldungen im Broker, und Home Assistant zeigt Geräte, die es nicht mehr gibt. Die Firmware räumt sie nicht auf. Löschen mit einer leeren, gespeicherten Nachricht, je Topic aus Abschnitt 3 eine:

```
mosquitto_pub -h <broker> -p <port> -u <benutzer> -P <kennwort> -r -n -t homeassistant/sensor/<alte-id>/hts_temp/config
```

Dasselbe gilt für `homesphere/edge/<alte-id>/availability` und die drei Zustände unter `homesphere/edge/<alte-id>/led/`.
