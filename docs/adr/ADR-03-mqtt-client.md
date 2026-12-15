# ADR-03: MQTT-Client

**Status:** Freigegeben (Entscheidung des Nutzers, 2026-12-14): zuerst NetX-Duo-MQTT prüfen · **Stand:** 2026-12-14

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
