# firmware/

Quellcode der HomeSphere.EdgeNode-Firmware. Stand 2027-01-01, Firmware 0.13.0.

| Ordner | Inhalt |
|---|---|
| `app/phase2/` | Hauptschleife, Sensoren, Anzeige, Tasten, LEDs, Zustandsautomaten für WLAN und MQTT, Anmeldung bei Home Assistant, Modbus-Protokollkern, Fernneustart, Sendeleistung |
| `app/config/` | Konfiguration und Zugangsdaten: Prüfung, Datensatz, zwei Flash-Kopien, Konsole, Versionsnummer (`edge_version.h`) |
| `drivers/bcm43362/` | eigener Treiber für den WLAN-Chip samt WPA2-Anmeldung |
| `drivers/oled/` | eigener Displaytreiber und Schrift |
| `net/` | Netzbetrieb: verbindet Konfiguration, Treiber und lwIP, dazu der Modbus-TCP-Server |
| `sys/` | portable Bausteine: SDIO, Flash, Konsole, Zufall, Kryptografie, Prüfung der Chip-Firmware ([sys/README.md](sys/README.md)) |
| `platform/stm32f412rg/` | Registerschicht für den Prozessor, Startcode, Linkerskript |
| `core/` | Logging |
| `third_party/` | fremde Quellen mit Lizenz und `NOTICE.md` |
| `tools/config_record.py` | baut einen Konfigurationssatz außerhalb des Repositorys |

**Nie hier ablegen:** Zugangsdaten, MAC-Adressen und die Dateien des Herstellers für den WLAN-Chip (Firmware, NVRAM), auch nicht als Auszug (ADR-08 Regel 5).

## Bauen

- **Abbild zum Aufspielen (`phase2.bin`):** Aufruf in [sys/README.md](sys/README.md). Nötig sind die Schalter `EDGE_PHASE2`, `EDGE_NET_ENABLE`, `EDGE_NET_PORT` und `EDGE_IWDG_ENABLE`. Alle stehen ab Werk auf OFF.
- **`../tools/build.sh` baut nur das Grundgerüst** aus Phase 1, ohne Sensoren und Netz.
- **Host-Tests:** `sh tests/host/build.sh` im Hauptordner, siehe [tests/host/README.md](../tests/host/README.md).

## Stand am Board

Das Abbild läuft am Board, geprüft an einem AZ3166. Umfang der Freigabe und Grenzen: [README](../README.md#status). Zum Betrieb braucht das Board eine Chip-Firmware aus einer von zwei Quellen: [chip-firmware-extern.md](../docs/compliance/chip-firmware-extern.md).
