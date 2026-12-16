# firmware/

Quellcode der HomeSphere.EdgeNode-Firmware. Stand 2026-12-16.

| Ordner | Inhalt | Im Abbild? |
|---|---|---|
| `app/phase2/` | Sensorerfassung, Anzeige, Automaten für WLAN, MQTT und Discovery | ja, `phase2.elf`. WLAN und MQTT dort abgeschaltet |
| `app/config/` | Konfiguration und Zugangsdaten: Prüfung, Datensatz, zwei Flash-Kopien, Konsole | nein |
| `drivers/bcm43362/` | eigener Treiber für den WLAN-Chip | nein |
| `net/` | Netzbetrieb: verbindet Konfiguration, Treiber, lwIP und die Automaten | nein |
| `third_party/` | fremde Quellen mit Lizenz und `NOTICE.md` | teilweise |
| `tools/config_record.py` | baut einen Datensatz außerhalb des Repos | – |

**Nie hier ablegen:** Zugangsdaten, MAC-Adressen und die Dateien des Herstellers für den WLAN-Chip (Firmware, NVRAM), auch nicht als Auszug (ADR-08 Regel 5, Gate G-B).

Build: `tools/build.sh`. Host-Tests: `sh tests/host/build.sh`. Gesamtstand: `HOST_ABSCHLUSS.md`.

## Was für den Netzbetrieb auf dem Board fehlt

Die Anwendung muss bereitstellen:

- SDIO-Anbindung als `bcm_bus_t`
- Flashzugriff als `cfg_flash_t`
- Empfang der Konsole
- Zufallszahlen als `edge_rand()`, aus dem Zufallsgenerator des STM32F412
- `edge_net_assert()` für Fehler in lwIP, darf nicht zurückkehren
- Firmware und NVRAM des Chips, aus einer Quelle außerhalb des Abbilds, solange G-B offen ist
