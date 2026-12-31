# MQTT und Home Assistant: Schema, Prüfstand und offene Punkte

Stand: Host-Prüfung auf dem Entwicklungsrechner (CM4), Commit-Basis `1ad1a4e` und folgende. **Nichts davon lief am Board.** Es gab keinen Funkbetrieb. Marken: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`. Quellcode: `firmware/app/phase2/discovery.c/.h`, `mqtt_step.c`, `firmware/net/edge_net.c`, `firmware/net/ip_port.c`, `firmware/sys/sys_netapp.c`.

## 1. Konfiguration (Fassung 2, 316 Byte)
Die **Knotenkennung** ist ein Pflichtfeld ohne Vorgabe: Feld `knoten`, im Datensatz bei **Offset 300** (16 Byte), 1 bis 16 Zeichen aus `a-z`, `0-9`, `-`, `_`. Der Datensatz hat 316 Byte und Fassung 2; Sätze der Fassung 1 (300 Byte) werden abgelehnt. Die Kennung bestimmt **alle** Namen unten und ist zugleich die **MQTT-Client-ID**. Ablauf der Konfiguration: `docs/compliance/board-lauf-voraussetzungen.md`.

## 2. Topics (`<id>` = Knotenkennung)
| Topic | Inhalt | QoS | retained |
|---|---|---|---|
| `homesphere/edge/<id>/telemetry` | `{"v":1,"t":23.4,"h":45.6}` (°C und % relative Feuchte, je eine Nachkommastelle), nach jedem Messrahmen (etwa alle 3 s); „neueste gewinnt“ | 0 | nein |
| `homesphere/edge/<id>/availability` | `online` nach jedem Verbindungsaufbau; **Last Will** `offline` | 1 | ja |
| `homeassistant/sensor/<id>/hts_temp/config` | Discovery Temperatur (Länge 307 Byte bei `edge-test1`) | 1 | ja |
| `homeassistant/sensor/<id>/hts_hum/config` | Discovery Luftfeuchte (302 Byte) | 1 | ja |

- Reihenfolge nach jedem Verbinden: `online`, Config Temperatur, Config Luftfeuchte, danach Messwerte. Keep-Alive 30 s; Wiederverbindung mit Wartezeit 1 bis 60 s.
- Die Verbindung wird ohne DISCONNECT getrennt, damit der Broker den Last Will auslöst.
- Grenzen: Topic höchstens 64 Zeichen, Nutzlast höchstens **384 Byte** (`MQTT_PAYLOAD_MAX`, vorher 256). Die längste mögliche Config (16 Zeichen Kennung) hat 337 Byte `[BEWIESEN]` (Host-Test `discovery`).
- Discovery-Felder: `name`, `uniq_id` (`<id>_hts_temp` / `<id>_hts_hum`), `stat_t`, `val_tpl` (`{{value_json.t}}` bzw. `.h`), `unit_of_meas` (`°C`, `%`), `dev_cla` (`temperature`, `humidity`), `stat_cla` (`measurement`), `avty_t`, `dev` mit `ids` = `<id>` und `name` = `EdgeNode <id>`.
- **Nicht** enthalten: `expire_after` (nicht entschieden), Druck, Beschleunigung, Magnetfeld und Diagnosewerte. Abonniert werden ab Firmware 0.5.0 nur die LED-Befehle ([leds.md](leds.md)). Das „Birth“-Topic `homeassistant/status` wird nicht ausgewertet. Retained Configs liefert der Broker ohnehin nach.
- Kein TLS (ADR-03): Zugangsdaten gehen im Klartext über das Heimnetz.

**Nachtrag Firmware 0.5.0:** Dazu kommen zwei Lichter, `homeassistant/light/<id>/led_user/config` und `…/led_rgb/config` (Schema `basic`, die RGB-LED mit `rgb_cmd_t` und `rgb_stat_t`, ohne Helligkeits-Topic). Die längste Config hat jetzt 354 Byte `[BEWIESEN]` (Host-Test `discovery`). Ob die installierte Version von Home Assistant beim Dimmen die Farbe umrechnet, ist `[UNBEKANNT]`.

**Nachtrag Firmware 0.6.0:** Bei eingeschaltetem Fernneustart abonniert das Board zusätzlich `homesphere/edge/<id>/sys/reboot/set` ([fernneustart.md](fernneustart.md)).

**Nachtrag Firmware 0.11.0:** Mit `fernleistung_mqtt ein` abonniert das Board zusätzlich `homesphere/edge/<id>/sys/txpower/set` und meldet den Zustand retained auf `…/sys/txpower` ([sendeleistung.md](sendeleistung.md)). Home Assistant legt dafür nichts von selbst an.

**Nachtrag Firmware 0.12.0:** Dazu kommen die Sensoren `lps_press` (Luftdruck) und `wlan_rssi` (Empfangspegel) und zwei Geräteauslöser `homeassistant/device_automation/<id>/button_a/config` und `…/button_b/config` für die Tasten. Bewegungswerte werden nicht angemeldet. Das Broker-Konto braucht dafür das Schreibrecht auf `homeassistant/device_automation/%c/#`. Siehe [sensoren-tasten.md](sensoren-tasten.md).

## 3. Prüfung gegen den Testbroker (Block 3)
Testbroker: eigene Mosquitto-Instanz (Kopie des Programms, weil das AppArmor-Profil des Systembrokers Dateien in `~/` blockiert) auf `192.168.178.32:18883`, **nicht anonym**, ACL `pattern write homesphere/edge/%c/#` und `homeassistant/sensor/%c/#` (die Client-ID muss zur Kennung passen). Der Systembroker auf Port 1883 blieb unberührt. Skript `~/mqtt-test/check.py` (außerhalb des Repos): Ersatz-Client in Python, Configs aus dem echten `discovery.c`, Telemetrie von Hand im Format von `sys_netapp_measure` nachgebaut.

**Ergebnis: 19 von 19 Prüfungen bestanden** `[BEWIESEN]` für die Broker-Seite:
anonym und falsches Kennwort abgelehnt; Anmeldung mit Client-ID = Kennung; `online` QoS 1 retained; zwei Configs (307 und 302 Byte, ≤ 384) QoS 1 retained und unverändert beim Abonnenten; Telemetrie QoS 0, nicht retained, `v` = 1; Last Will `offline` (QoS 1, retained) nach Abbruch ohne DISCONNECT; fremde Client-ID darf nicht auf die Topics der Kennung schreiben (Broker: „Denied PUBLISH“); später verbundener Abonnent sieht genau Availability und beide Configs (retain-Flag 1), keine Telemetrie; Wiederverbindung setzt `online`; Brokerausfall: Verbindung bricht ab, nach Neustart verbindet das Gerät erneut (ohne Persistenz gehen Retained-Nachrichten verloren, daher sendet die Firmware nach jedem Verbinden alles neu).
Zusätzlich Host-Tests mit simuliertem Chip und Netz (`edge_net` 2059/0 und 2609/0, `discovery` 188/0, `test_sys` 242 030/0).

**Grenzen:** Der Client der Firmware (lwIP) lief nicht gegen den echten Broker; seine Protokolleinhaltung stützt sich auf den Simulator. WLAN-Ausfall ist nur im Simulator getestet.

## 4. Offen: Gegenprüfung in Home Assistant `[UNBEKANNT]`
Es war keine HA-Instanz erreichbar. **Ungeprüft** sind `val_tpl`, `stat_cla` und `avty_t` (die Feldabkürzungen `uniq_id`, `stat_t`, `dev_cla`, `unit_of_meas`, `ids` sind in der HA-Doku wörtlich belegt, die drei genannten nur per Zusammenfassung `[PLAUSIBEL]`), außerdem ob beide Entitäten erscheinen, unter „EdgeNode `<id>`“ gruppiert sind und bei `offline` auf „nicht verfügbar“ gehen.

**Einbindung des zweiten Brokers.** Die MQTT-Integration von HA kennt meines Wissens **einen** Broker `[PLAUSIBEL]`. Möglichkeiten, nach steigendem Eingriff:
1. Eine **zweite, getrennte HA-Instanz** (Test-Container) auf `192.168.178.32:18883` mit Benutzer `monitor`/`edgedev` (Kennwörter liegen nur in `~/mqtt-test/*.pw`). Empfohlen, berührt nichts Produktives.
2. In der vorhandenen HA den Broker **zeitweise** umstellen (Einstellungen → Geräte & Dienste → MQTT → Neu konfigurieren). Stört alle bestehenden MQTT-Entitäten, auch die von Inverterlink, falls sie diesen Broker nutzen.
3. Eine **Mosquitto-Bridge** vom Testbroker zum Systembroker einrichten. Schreibt in den produktiven Broker und braucht dessen Zugangsdaten; nur nach ausdrücklicher Entscheidung.

Ein echter Lauf mit dem Board ist nicht möglich, solange die Funkfreigabe fehlt. Als Ersatz kann man die Configs und Messwerte mit `mosquitto_pub` (`-r -q 1` für Configs, `-q 0` für Messwerte, Nutzlast aus `~/mqtt-test/cfg*.json`) in den Testbroker geben und HA beobachten.

## 5. Betrieb: Geisterentitäten löschen
Ändert man die Knotenkennung, bleiben die alten retained Configs im Broker und HA zeigt Geisterentitäten. Löschen mit leerer, retained Nachricht je Entität:
```
mosquitto_pub -h <broker> -p <port> -u <benutzer> -P <kennwort> -r -n -t homeassistant/sensor/<alte-id>/hts_temp/config
mosquitto_pub ... -r -n -t homeassistant/sensor/<alte-id>/hts_hum/config
mosquitto_pub ... -r -n -t homesphere/edge/<alte-id>/availability
```
(Die Firmware hat dafür keinen Pfad.) Kennwörter nie in Dateien im Repository oder in Berichten ablegen.

## 6. Prüfliste: HA-Gegenprüfung mit dem Testbroker (ohne Board)
Ziel: `val_tpl`, `stat_cla` und `avty_t` sowie die Entitäten `hts_temp` und `hts_hum` in einer **Test-HA-Instanz** prüfen. Voraussetzung: Testbroker läuft (`ss -ltn | grep 18883` auf dem CM4). Bis das erledigt ist, bleibt der Punkt `[UNBEKANNT]`.

1. **Test-HA bereitstellen**, nicht die produktive Instanz (siehe Abschnitt 4, Weg 1). HA erreicht `192.168.178.32:18883` im Heimnetz.
2. **MQTT-Integration anlegen:** Einstellungen → Geräte & Dienste → Integration hinzufügen → MQTT. Broker `192.168.178.32`, Port `18883`, Benutzer `monitor` und dessen Kennwort aus `~/mqtt-test/mon.pw` (nur lesen, nie in Chat, Repo oder Berichte schreiben). Discovery aktiviert, Präfix `homeassistant`.
3. **Testdaten einspielen** (auf dem CM4, Benutzer `edgedev`, Kennwort aus `~/mqtt-test/dev.pw`; Client-ID muss `edge-test1` sein, sonst lehnt die ACL ab):
   `mosquitto_pub -i edge-test1 -h 192.168.178.32 -p 18883 -u edgedev -P "$(cat ~/mqtt-test/dev.pw)" -q 1 -r -t homesphere/edge/edge-test1/availability -m online`
   dann `-q 1 -r -t homeassistant/sensor/edge-test1/hts_temp/config -f ~/mqtt-test/cfg0.json` und `… hts_hum/config -f ~/mqtt-test/cfg1.json`, danach `-q 0 -t homesphere/edge/edge-test1/telemetry -m '{"v":1,"t":23.4,"h":45.6}'`.
   (Die Dateien `cfg0.json`, `cfg1.json` erzeugt `~/mqtt-test/gen edge-test1` aus `discovery.c`.)
4. **Erwartung und Prüfpunkte:**
   - Ein Gerät „EdgeNode edge-test1“ mit zwei Entitäten: Temperatur (`sensor`, °C, Geräteklasse temperature) und Luftfeuchte (%, humidity). Prüft `dev.ids`, `dev.name`, `uniq_id`.
   - `val_tpl`: Werte `23.4` und `45.6` erscheinen (nicht „unknown“, kein Template-Fehler im HA-Protokoll). Danach `h` ändern, Anzeige folgt.
   - `stat_cla`: Entität hat `state_class: measurement` (Entwicklerwerkzeuge → Zustände → Attribute); Langzeitstatistik wird angelegt.
   - `avty_t`: Solange `online` steht, sind die Entitäten verfügbar. `offline` retained senden (`-m offline`): beide wechseln zu „nicht verfügbar“. Last Will gesondert: Verbindung ohne DISCONNECT trennen (z. B. `~/mqtt-test/check.py`), HA muss „nicht verfügbar“ zeigen. Wieder `online`: Werte kehren zurück.
   - Einheit/Klasse: Temperatur ohne Warnung zu unpassender Einheit.
5. **Ergebnis festhalten** (Datum, HA-Version, je Punkt bestanden/nicht) in diesem Dokument und in `OFFENE-PUNKTE.md` Abschnitt 0a.
6. **Aufräumen** (leere retained Nachrichten, Benutzer `edgedev`):
   `mosquitto_pub … -r -n -t homeassistant/sensor/edge-test1/hts_temp/config`, dasselbe für `hts_hum/config` und `homesphere/edge/edge-test1/availability`. Danach in HA die Entitäten prüfen (verschwinden) und die Test-Integration entfernen. Testbroker bei Bedarf stoppen: `kill $(cat ~/mqtt-test/mosq.pid)`.
