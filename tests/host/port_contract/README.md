# Shim und Port-Adapter für WLAN/MQTT (Entwurf)

Stand: 2026-12-15. Liegt unter `tests/host/port_contract/`.

Kein Board-Code: Der Adapter ist nicht an einen Treiber gebunden und wird nicht in `phase2.elf` gebaut.

## 1. Trennung: eigener Code und mico-os

| Teil | Herkunft | Status |
|---|---|---|
| `wifi_step.c/.h`, `mqtt_step.c/.h`, `net_step.c/.h` | eigener Code, im Repo (`firmware/app/phase2/`) | committet, unverändert kopiert |
| `wlan_shim.h` | eigener Entwurf | nur Schnittstellenbeschreibung |
| `port_adapter.c/.h` | eigener Code | Umsetzung der Shim-Funktionen auf `wifi_port_t` und `mqtt_port_t` |
| `test_port_contract.c` | eigener Code | 11 Vertragstests (T1–T11) mit Test-Shim |
| `mico-os` (MXCHIP) | Fremdcode, **nicht übernommen** | nur gelesen: WLAN-Header und README |

Gründe für die Trennung:
- `mico-os` hat keine LICENSE-Datei im Wurzelverzeichnis. Die README trägt den Hinweis „Internal use only“. Eine Nutzung von Code oder Header-Text ist nicht geklärt.
- Die WLAN-API von `mico-os` verwendet MiCO-Laufzeittypen (z. B. `OSStatus`). Sie passt nicht direkt zum geplanten ThreadX/NetX-Stack.
- Ein Herstellertreiber oder eine Binärdatei fällt unter ADR-08 Regel 5 und braucht eine Einzelfreigabe.
- Der Shim ist die einzige Stelle, an der ein Treiber angebunden würde. Dort endet die Verantwortung dieses Codes.
- Der Klon von `mico-os` wurde nach dem Lesen gelöscht. Es liegt keine Kopie vor.

## 2. Architektur

```
net_tick(n, now, wp, mp)          alle 100 ms, ein Port-Aufruf pro Tick
   ├─ wifi_step  (gerade Ticks)   wifi_port_t  ──► port_adapter ──► wlan_shim_t ──► Treiber (offen)
   └─ mqtt_step  (ungerade Ticks) mqtt_port_t  ──► port_adapter ──► wlan_shim_t ──► Transport (offen)
```

- `adapter_wifi_port(&wp, &shim)` und `adapter_mqtt_port(&mp, &shim)` füllen die Port-Strukturen.
- `wlan_shim_t` ist der einzige Anschlusspunkt an einen Treiber.
- Fehlt eine Shim-Funktion, melden die Wrapper einen Fehler. Die Automaten bekommen dann `WIFI_JOIN_FAIL`, `MQTT_CONN_FAIL` oder `-1`.

## 3. Shim-Schnittstelle (`wlan_shim.h`)

| Funktion | Rückgabe | Bedeutung |
|---|---|---|
| `init()` | 0 = ok | Treiber initialisieren |
| `join_start(ssid, psk)` | 0 = angestoßen | Verbindungsaufbau anstoßen, nicht warten |
| `join_poll()` | 0 verbunden, 1 läuft, −1 Fehler | Ergebnis abfragen |
| `is_up()` | 1 = Verbindung steht | Link-Status |
| `leave()` | – | Verbindung trennen oder Versuch abbrechen |
| `mq_connect_start(host, port, will_topic, will_payload)` | 0 = angestoßen | Verbindung mit Last Will starten |
| `mq_connect_poll()` | 0 verbunden, 1 läuft, −1 Fehler | Ergebnis abfragen |
| `mq_is_connected()` | 1 = verbunden | Link-Status |
| `mq_publish(topic, payload, len, retain)` | 0 = angenommen | Nachricht senden |
| `mq_close()` | – | MQTT-Verbindung trennen |

Regel: Jede Funktion kehrt sofort zurück. Es gibt keine Warteschleife im Shim.

## 4. Zustände und Zeiten

**WLAN (`wifi_step`)**: DISABLED → INIT → START → JOINING → CONNECTED. BACKOFF bei Fehler oder Abbruch. NO_CRED bei fehlenden gültigen Zugangsdaten. NO_PORT bei unvollständigem Port.

**MQTT (`mqtt_step`)**: OFF → WAIT_NET → CONNECTING → CONNECTED. BACKOFF bei Fehler oder Netzabbruch. NO_PORT bei unvollständigem Port.

| Größe | Wert | Quelle |
|---|---|---|
| Tick | 100 ms, WLAN und MQTT wechseln sich ab | `NET_TICK_MS` |
| WLAN-Join-Timeout | 15 s | `WIFI_JOIN_TIMEOUT_MS` |
| MQTT-Verbindungs-Timeout | 10 s | `MQTT_CONNECT_TIMEOUT_MS` |
| MQTT-Linkprüfung | mindestens 1 s zwischen zwei `mq_is_connected()` | `MQTT_LINK_CHECK_MS` |
| Backoff | 1 s, dann verdoppelt, Deckel 60 s | `*_BACKOFF_MIN_MS`, `*_BACKOFF_MAX_MS` |
| MQTT-FIFO | 4 Einträge, je 256 Byte | `MQTT_OUTBOX_N`, `MQTT_PAYLOAD_MAX` |
| SSID | 1 bis 32 Zeichen | `WIFI_SSID_MAX` |
| PSK | 8 bis 63 Zeichen | `WIFI_PSK_MIN`, `WIFI_PSK_MAX` |

## 5. Wichtige Pfade

**Join-Timeout (15 s).** Der Join läuft in JOINING. Nach 15 s ruft der Automat `leave()` genau einmal auf und geht in BACKOFF. Die Wartezeit beginnt bei 1 s und verdoppelt sich bei jedem Fehlschlag bis 60 s.

**Link fällt im Betrieb aus (`is_up` = 0).** WLAN geht in BACKOFF und zählt einen Fehler. `leave()` wird dabei nicht sofort aufgerufen, sondern vom Adapter vor dem nächsten Join. MQTT bekommt `net_up = 0`, geht in BACKOFF und leert die FIFO. Die geleerten Einträge landen in `mqtt_lost`. Nach dem nächsten Verbinden reiht die Anwendung Discovery neu ein (über `mqtt_connects` bzw. `net_mqtt_connects`).

**Publish schlägt fehl.** MQTT geht in BACKOFF, `published` bleibt unverändert, und die FIFO wird geleert. Die Einträge zählen in `mqtt_lost`. Der State-Platz bleibt gemerkt und wird nach dem Neuaufbau gesendet.
Wichtig: Das ist nicht „Nachricht bleibt in der FIFO“. Die FIFO wird beim Backoff geleert. Das ist so entschieden (siehe Abschnitt 8).

**NULL-Port.** Ist ein Funktionszeiger im Port `NULL`, geht der Automat in NO_PORT und ruft keinen Port-Aufruf auf. Das gilt für WLAN und MQTT.

**Zugangsdaten.** `wifi_set_credentials()` prüft die Längen vor der Übernahme. Ungültige Werte bleiben ohne Wirkung. Ohne gültige Zugangsdaten geht der Automat in NO_CRED und startet keinen Verbindungsversuch.

## 6. Port-Vertragstests (`test_port_contract.c`)

Lauf auf dem Pi-Host über `sh tests/host/build.sh`, gcc mit `-std=c99 -pedantic -Wall -Wextra -Werror`, einmal mit `-O1 -fsanitize=address,undefined` und einmal mit `-O2`. Ergebnis: 82 Checks, 0 Fehler.

| Test | Prüft | Erwartung |
|---|---|---|
| T1 Join-Start-Fehler | `join_start` liefert −1 | BACKOFF, `errors` = 1, Wartezeit 1 s |
| T2 Join-Timeout | `join_poll` bleibt auf „läuft“ | nach 15 s genau ein `leave()`, dann BACKOFF |
| T3 Link-Abbruch | `is_up` fällt in CONNECTED auf 0 | BACKOFF, `errors` = 1 |
| T4 Publish-Fehler | `mq_publish` liefert −1 | BACKOFF, `published` = 0, `mqtt_lost` ≥ 1 |
| T5 Unvollständiger Port | `join_poll` = NULL | NO_PORT, 0 Shim-Aufrufe |
| T6 Zugangsdaten | PSK 7 und 64 Zeichen, SSID leer und 39 Zeichen | abgelehnt, kein Verbindungsversuch, NO_CRED |
| T7 net_tick-Takt | 40 Ticks à 100 ms, Tick unter 100 ms | Tick unter 100 ms ohne Port-Aufruf; gerade Ticks nur WLAN, ungerade nur MQTT; höchstens ein Port-Aufruf je Tick; danach WLAN und MQTT CONNECTED |
| T8 Neuaufbau mit Discovery | Abbruch direkt nach dem ersten CONNECTED, dann Wiederaufbau | vor Abbruch nichts gesendet; BACKOFF; Verlust ≥ 2 gezählt; nach dem zweiten Aufbau je 1× Discovery und online gesendet; FIFO leer; Verbindungsmerker = 2 |
| T9 Grenzfälle `net_announce_pending` | NULL-Zeiger, leerer Topic, FIFO voll | −2 bei NULL und leerem Topic, `seen` und FIFO unverändert; bei voller FIFO −1, `seen` bleibt |
| T10 MQTT bei WLAN-Abbruch | WLAN fällt direkt nach MQTT-CONNECTED aus | FIFO geleert und gezählt, genau ein `mq_close()`, kein weiterer MQTT-Aufruf bis WLAN wieder steht, dann zweiter Aufbau |
| T11 Aufräumen vor Join | `is_up` = 0 ohne `leave()` des Automaten | genau ein `leave()` vor dem zweiten `join_start`, keines vor dem ersten |

Die Testdaten sind synthetisch („TESTNETZ“, „testpass123“). Es gibt keine echten Zugangsdaten im Test.

## 7. Nicht abgedeckt

- Eine echte Bindung an einen Treiber. Dafür fehlen Lizenz und Herstellerdateien.
- Die MQTT-Seite von `mico-os` ist nicht geprüft.
- Der Lesezugriff auf `mico-os` deckt nur die WLAN-Header ab.

## 8. Offene Punkte

1. **Entschieden: publish-Fehler (Option a).** publish-Fehler → BACKOFF → FIFO wird geleert → Einträge zählen in `mqtt_lost`. Discovery wird nach dem nächsten CONNECTED neu eingereiht. Availability wird über das automatisch eingereihte retained „online“ wiederhergestellt. Der Verlust ist gezählt, aber nicht vermieden. Der Test T4 prüft genau diese Regel, T8 den Neuaufbau.
   Verworfen: (b) Einträge behalten und erneut senden, weil dafür eine Obergrenze für Wiederholungen nötig wäre. (c) Nur Availability wiederholen, weil die Trennung zwischen Discovery und Availability zusätzlichen Zustand bräuchte.
   Umsetzung: `net_announce_pending(net, &seen, msgs, count)` in `firmware/app/phase2/net_step.c`. Die Anwendung ruft es in jedem Durchlauf auf. Es reiht die Nachrichten nur nach einem neuen Verbindungsaufbau ein (Zähler `net_mqtt_connects()` ≠ `seen`). Ist die FIFO zu klein, wird nichts eingereiht und der nächste Aufruf versucht es erneut.
   Anbindung: `discovery.c` liefert die Configs, `phase2_main.cpp` reiht sie nach `net_tick()` ein (nur `EDGE_NET_ENABLE=ON`). Ohne Funk-Port hat das keine Wirkung. Offen: Das Senden der Messwerte auf das State-Topic ist noch nicht verdrahtet.
2. **Erledigt: Aufräumen bei `is_up` = 0.** Der Automat ruft dann kein `leave()` auf. Der Adapter merkt sich den Abbruch und ruft vor dem nächsten `join_start` genau einmal `leave()` auf (T11).
3. **Keine Bindung an einen Treiber.** Bis zur Lizenzklärung und einer Einzelfreigabe bleibt der Shim ohne Implementierung auf dem Board.

## 9. Ausführen

Im Repo-Wurzelverzeichnis:

```
sh tests/host/build.sh
```

Erwartete Zeile für diese Tests: `port_contract: 82 bestanden, 0 fehlgeschlagen`.
