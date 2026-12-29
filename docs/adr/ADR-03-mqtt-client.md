# ADR-03: MQTT-Client

**Status:** Freigegeben (Entscheidung des Nutzers, 2026-12-14): zuerst NetX-Duo-MQTT prüfen. **Für den Bare-Metal-Pfad geändert: lwIP** (Auftrag des Nutzers, 2026-12-16, siehe Nachtrag) · **Stand:** 2026-12-16

## Kontext

Lokaler Broker, kein TLS in Version 1, kein Cloud-Zugang. Feste Puffer, keine dynamische Allokation im Sende- und Empfangspfad, soweit vermeidbar. Der Netzwerkpfad läuft über NetX Duo (ADR-01, ADR-02).

## Optionen

| Option | Vorteile | Nachteile | Lizenz (geprüft) |
|---|---|---|---|
| 1: Eigene Minimalimplementierung MQTT 3.1.1 (QoS 0 und 1, ohne TLS) | Volle Kontrolle über Puffer und Fehlerverhalten. Klein. | Eigener Code, eigene Tests nötig | eigen |
| 2: NetX-Duo-MQTT-Client (`NXD_MQTT_CLIENT`) | Teil des gewählten Netzwerkstacks. Im Referenzprojekt SampleX verwendet (REF-009). Statische Puffer. | Abhängigkeit von NetX Duo. Speicherbedarf der Konstanten noch offen. | MIT (`eclipse-threadx/netxduo`, Lizenzdatei gelesen) |
| 3: Eclipse Paho embedded C | Verbreitet, gut getestet | Lizenz EPL-2.0 / EDL-1.0, rechtliche Prüfung nötig. Puffer- und Threadanpassung nötig. | nicht geprüft |

## Empfehlung

**Option 2 zuerst.** Sie ist im Referenzprojekt belegt, nutzt den gewählten Stack, hat MIT-Lizenz und statische Puffer.

**Option 1 als Alternative,** falls Option 2 die Speicher- oder Funktionsanforderungen nicht erfüllt (Kriterium: Summe der Puffer und Stacks, siehe `docs/speicherbudget.md`).

Nicht empfohlen: Option 3, solange die Lizenz nicht geprüft ist.

## Prüfauftrag für Option 2 (laut Freigabe)

1. `NXD_MQTT_MAX_MESSAGE_LENGTH`, `NXD_MQTT_MAX_TOPIC_NAME_LENGTH` und `MQTT_CLIENT_STACK_SIZE` aus dem Referenzprojekt ermitteln (`cloud_config.h`, `mqtt_client.h`).
2. Speicherbedarf des Clients bestimmen.
3. Funktionsumfang prüfen: QoS 1, Last Will, Retain, Wiederverbindung.
4. Lizenz über die Lizenzdatei `LICENSE` im NetX-Duo-Repository bestätigen (geprüft: MIT).

## Konsequenzen

- Falls Option 2 passt, entfällt eigener MQTT-Code. Die Wiederverbindungslogik bleibt eigener Code (Anwendungsschicht).
- Falls Option 1 nötig wird, ist die Umsetzung eigener Code und braucht eigene Tests.

## Nachtrag 2026-12-16: lwIP statt NetX Duo

**Entscheidung:** IP, TCP, DHCP, DNS und MQTT kommen aus lwIP 2.2.1 (BSD-3-Clause). Der Nutzer hat lwIP im Auftrag für M3 vorgegeben.

**Warum das passt:** NetX Duo braucht ThreadX. Der eigene WLAN-Treiber läuft ohne Betriebssystem in der Hauptschleife, ebenso lwIP mit `NO_SYS=1`. Alle Puffer sind statisch. Der mitgelieferte MQTT-Client kann QoS 1, Retain und letzten Willen. Die Wiederverbindung bleibt wie geplant eigener Code (`net_step`, `mqtt_step`).

**Unverändert:** Kein TLS in Version 1. **Folge:** Benutzer und Kennwort des Brokers gehen im Klartext durch das Netz, und das Gerät kann nicht prüfen, ob es mit dem richtigen Broker spricht. Vertretbar nur im eigenen, vertrauenswürdigen Netz und mit einem eigenen Broker-Konto, das nur die Themen dieses Geräts schreiben darf. Für TLS wären zusätzlich nötig: eine Bibliothek (etwa mbedTLS, Lizenz prüfen), eine Uhrzeit für Zertifikate und deutlich mehr RAM. Das ist eine spätere, eigene Entscheidung.

**Gefunden und behoben:** Zwei Fehler im MQTT-Client von lwIP 2.2.1. Ein fehlerhafter oder feindlicher Broker konnte damit Speicher überschreiben oder das Gerät in eine Endlosschleife bringen. Einzelheiten: `firmware/third_party/lwip/NOTICE.md`.

Umsetzung: `firmware/net/`. Speicherbedarf: `docs/speicherbudget.md`, M-3.

## Nachtrag 2026-12-29 (Firmware 0.5.0): Befehle an das Board

Der Client abonniert `homesphere/edge/<knoten>/led/+/set` und schaltet damit die LEDs. Die Konfiguration bleibt über MQTT unerreichbar. MQTT ist abschaltbar, wenn Modbus eingeschaltet ist ([ADR-09](ADR-09-modbus.md)). Eine dritte Korrektur im MQTT-Client von lwIP kam dazu (Nachrichten in mehreren TCP-Segmenten).
