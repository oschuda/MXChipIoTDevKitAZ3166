# firmware/

Quellcode der HomeSphere.EdgeNode-Firmware. Stand 2026-12-16.

| Ordner | Inhalt | Im Abbild? |
|---|---|---|
| `app/phase2/` | Sensorerfassung, Anzeige, Automaten für WLAN, MQTT und Discovery | ja, `phase2.elf` |
| `app/config/` | Konfiguration und Zugangsdaten: Prüfung, Datensatz, zwei Flash-Kopien, Konsole | nur mit `EDGE_NET_PORT` |
| `drivers/bcm43362/` | eigener Treiber für den WLAN-Chip | nur mit `EDGE_NET_PORT` |
| `net/` | Netzbetrieb: verbindet Konfiguration, Treiber, lwIP und die Automaten | nur mit `EDGE_NET_PORT` |
| `sys/`, `platform/stm32f412rg/sys_*` | SDIO mit DMA, Flash, Konsolenempfang, Zufall, Sperranzeige (`sys/README.md`) | nur mit `EDGE_NET_PORT` |
| `third_party/` | fremde Quellen mit Lizenz und `NOTICE.md` | teilweise |
| `tools/config_record.py` | baut einen Datensatz außerhalb des Repos | – |

**Nie hier ablegen:** Zugangsdaten, MAC-Adressen und die Dateien des Herstellers für den WLAN-Chip (Firmware, NVRAM), auch nicht als Auszug (ADR-08 Regel 5, Gate G-B).

Build: `tools/build.sh`. Host-Tests: `sh tests/host/build.sh`. Gesamtstand: `HOST_ABSCHLUSS.md`.

## Netzbetrieb auf dem Board

Eingebaut in `phase2.elf` hinter `EDGE_NET_PORT` (Standard OFF), Einzelheiten in `sys/README.md`. **Nie auf dem Board gelaufen.**

Zum Betrieb fehlt:

- Firmware und NVRAM des Chips ab `0x08040000`, aus einer Quelle außerhalb von Repository und Abbild, solange G-B offen ist
- eine Freigabe zum Flashen und die Messungen aus `sys/README.md`, „Offen bis zu einem Board-Lauf“
