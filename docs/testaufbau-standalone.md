# Testaufbau ohne CM4: Konfigurationspfad, lokales Schema, Prüfschritte (Planung)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Die hier geplanten Schritte sind durch den laufenden Betrieb überholt: Konfiguration, Funk und MQTT arbeiten am Board. Heute wird über Konsole oder MXFlash eingerichtet, siehe [mqtt-anbindung.md](mqtt-anbindung.md). Die Sperren im Text beschreiben den Stand vom 2026-12-23. Der Text bleibt als Nachweis unverändert.

Stand 2026-12-23. Reine Dokumentation und Host-Prüfung. Es gab keinen Schreibzugriff auf das Board und keinen Funkbetrieb. Marken: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`.

## 1. Befund: Woher kommen WLAN- und MQTT-Parameter

| Parameter | Quelle | Prüfung | Ort |
|---|---|---|---|
| SSID, WLAN-Kennwort, Land, Leistung, IP-Art/-Adressen | Konfigurationssatz `EDGC`, Fassung 2 (316 Byte) | `cfg_check` in `sys_netapp.c` (`try_start`) und erneut in `edge_net_start` | Flash-Sektoren 10 und 11 |
| Broker, Port, Benutzer, Broker-Kennwort, Knotenkennung | derselbe Satz | dieselbe Prüfung | dieselben Sektoren |
| Topic-Layout (`homesphere/edge/<id>/…`, `homeassistant/sensor/<id>/…`) | zur Laufzeit aus der Knotenkennung (`discovery_build`) | Zeichen und Länge bei `knoten` | nicht im Satz, keine Vorgabe im Code |
| Keepalive 30 s, Backoff 1 s bis 60 s, QoS 0 (Telemetrie) und 1 (Availability, Discovery), Last Will | Übersetzungszeit-Festwerte (`ip_port.h`, `mqtt.h`) | n. a. | im Abbild |
| TLS | **keines** (ADR-03) | n. a. | Benutzer und Kennwort gehen im Klartext durchs Netz |
| Chip-Firmware und NVRAM | Blob (Kopf `WBLB`, SHA-256) | `sys_blob` | Blob-Bereich ab `0x08040000` (Sektoren 6 und 7) |

**Eingabewege:** `firmware/tools/config_record.py` (Satz außerhalb des Repos, Rechte 600) und die Konsole (`speichern`). Beide enden im Flash-Speicher. Ein **RAM-Pfad oder Compile-Time-Weg existiert nicht** `[BEWIESEN]` (Code-Durchsicht: `cfg_load` liest nur über die Flash-Schnittstelle `cfg_flash_t`; in `CMakeLists.txt` keine Konfigurationsoption). Die Schnittstelle erlaubt in Host-Tests eine RAM-Attrappe, in der Firmware nicht.

**Folge:** Ohne Sektor 10/11 gibt es keine Konfiguration, der Funk bleibt aus (`NA_OFF_NOCONFIG`). Die Sektoren sind damit zwingend.

## 2. Befund aus dem Zustandsabzug (nur gelesen)

- Im Abzug gibt es **keinen** `EDGC`-Satz (Suche über 1 MiB, 0 Treffer) `BEWIESEN`. Sektoren 10 und 11 tragen Herstellerdaten.
- An `0x08040000` und im ganzen Abzug gibt es **keinen** `WBLB`-Kopf `BEWIESEN`. Es liegt dort Herstellerinhalt.
- Der Funk startet also auf dem Board erst, wenn **beide** Voraussetzungen erfüllt sind: ein geschriebener Konfigurationssatz (F-10/11) **und** ein gültiger Blob samt NVRAM. Der NVRAM-Teil ist offen (Gruppe B, `nvram_b.py check`: 69 Punkte) und zurückgestellt (D13).

Offene Annahmen: ob ein separates NVRAM-Abbild entsteht, sobald Gruppe B geklärt ist `UNBEKANNT`; ob ein Test ohne Blob am Board einen Sinn hat `UNBEKANNT`.

## 3. Lokales Schema

`local/testaufbau/eingabe-schema.local` (nur Platzhalter, in `/local/` und über `*.local` ausgeschlossen). Die Datei gehört nicht ins Repository. `.gitignore` schließt zusätzlich `*.cfg`, `*.pem`, `*.key`, `*.crt`, `*.pw` und `*.local` aus. Echte Werte nie im Chat.

## 4. Prüfschritte für den Standalone-Test (Reihenfolge, nichts davon freigegeben)

| Nr. | Schritt | Beleg | Voraussetzung |
|---|---|---|---|
| 1 | Broker erreichbar, Anmeldung mit Client-ID = Knotenkennung, falsche Anmeldung abgelehnt | Host-Test (`check_lab1.py`), Broker-Log | nur Host |
| 2 | QoS: Telemetrie QoS 0 nicht retained, Availability/Discovery QoS 1 retained | `monitor`-Mitschnitt | nur Host |
| 3 | Last Will: Verbindung ohne DISCONNECT trennen, `offline` erscheint | Mitschnitt | nur Host |
| 4 | Reconnect: Broker-Ausfall und Neustart, Client verbindet erneut (Backoff 1 s bis 60 s), `online` kommt wieder | Mitschnitt, Zeitstempel | Broker darf neu gestartet werden (nur der Testbroker) |
| 5 | Satz bauen (`config_record.py`), 316 Byte, `./dec`-Ausgabe `ok`, SHA-256 notieren | Prüfsumme | nur Host |
| 6 | Sektoren 10/11 schreiben | Freigabe F-10/11 | **gesperrt** |
| 7 | Readback der Sektoren 10/11 und SHA-256 gegen den Satz aus Schritt 5 | Prüfsumme | erst nach Schritt 6 |
| 8 | Funkstart: Blob (Gruppe B) vorhanden, `get_throttled` `0x0`, Funkfreigabe (Gate G-B) | Konsole, Broker-Mitschnitt | **gesperrt** |

Schritte 1 bis 5 lassen sich ohne Board wiederholen. Ab Schritt 6 ist jeder Schritt eine eigene Freigabe.
