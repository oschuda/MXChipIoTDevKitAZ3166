# Vergleich mit dem Microsoft IoT DevKit

Das AZ3166 wurde mit dem [IoT DevKit SDK](https://github.com/microsoft/devkit-sdk) von Microsoft bekannt. Dieses Projekt nutzt dieselbe Hardware für einen anderen Zweck. Das SDK ist ein Baukasten für eigene Arduino-Programme mit Azure-Anbindung. HomeSphere.EdgeNode ist eine fertige Firmware für das lokale Netz.

**Stand:** 2027-01-02, Firmware 0.14.0 (Stufe A als Ausnahme für Messwerte und Anzeige, nur mit IPv4, MQTT und Modbus TCP, ohne IPv6 und ohne Gassensoren). Dieses Projekt steht in keiner Verbindung zu Microsoft oder MXCHIP.

## Grundlage

| | IoT DevKit SDK | HomeSphere.EdgeNode |
|---|---|---|
| Pflege | seit April 2023 archiviert, laut Hinweis keine Verbindung zum IoT Hub mehr möglich | in Entwicklung |
| Zweck | eigene Programme schreiben | aufspielen, einstellen, läuft |
| Unterbau | Arduino auf Mbed OS | ohne Betriebssystem, ohne STM32-HAL |
| Lizenz | MIT, dazu Fremdteile | MIT für den eigenen Code, dazu Fremdteile ([THIRD-PARTY-NOTICES](../THIRD-PARTY-NOTICES)), mit Stückliste (CycloneDX) |

## Netzwerk

| | IoT DevKit SDK | HomeSphere.EdgeNode |
|---|---|---|
| Ziel der Daten | vor allem Azure IoT Hub | eigener MQTT-Broker, Home Assistant, Steuerungen |
| Protokolle | MQTT, HTTP, WebSocket, TCP, UDP | MQTT und [Modbus TCP](modbus.md), auch gleichzeitig |
| Verschlüsselung (TLS) | ja | **nein**, nur für ein vertrauenswürdiges lokales Netz |
| WLAN-Treiber | vorübersetzte Bibliothek | eigener Quelltext, samt WPA2-Anmeldung |
| Update über Funk | ja, über Azure | **nein**, nur per USB |

## Hardware des Boards

| | IoT DevKit SDK | HomeSphere.EdgeNode |
|---|---|---|
| Temperatur, Feuchte, Luftdruck | ja | ja |
| Beschleunigung, Drehrate, Magnetfeld | ja | ja |
| Tasten A und B | ja | ja, für Displayseiten, MQTT und Modbus |
| Display | frei programmierbar | feste Seiten für Messwerte, Netzwerk und Gerät |
| LEDs | per Programm | über MQTT und Modbus schaltbar, RGB mit Farbe |
| Mikrofon, Kopfhörer, Infrarot | ja | nein |
| Sicherheitschip (STSAFE) | ja | nein |

## Bedienung

| | IoT DevKit SDK | HomeSphere.EdgeNode |
|---|---|---|
| WLAN einrichten | Webseite des Boards im Browser | serielle Konsole oder ein Windows-Programm |
| Home Assistant | selbst programmieren | Sensoren und LEDs melden sich selbst an |
| Diagnose und Fernneustart | selbst programmieren | eingebaut, der Fernneustart ist ab Werk aus |

Zusätzlich hat HomeSphere.EdgeNode zuschaltbares [IPv6](ipv6.md) für Ping und Modbus und eine [im Betrieb verstellbare Sendeleistung](sendeleistung.md). Ob und wie das SDK das kann, ist nicht untersucht.

## Was passt wofür?

- **IoT DevKit SDK:** wenn Sie eigene Programme schreiben wollen oder TLS, Updates über Funk oder Audio brauchen. Beachten Sie, dass es nicht mehr gepflegt wird.
- **HomeSphere.EdgeNode:** wenn das Board ohne Cloud und ohne Programmieren Messwerte an Home Assistant, einen MQTT-Broker oder eine Steuerung liefern soll.

## Quellen

Alle abgerufen am 2026-12-31. Das SDK wurde gelesen, nicht am Board ausprobiert.

- [Repository `microsoft/devkit-sdk`](https://github.com/microsoft/devkit-sdk): Archivhinweis, Lizenz, Bibliotheken (`TLSSocket`, `MQTT`, `WebSocket`, `AudioV2`, `IrDASensor`, `libwlan.a`, `libstsafe.a`)
- [Erste Schritte](https://microsoft.github.io/azure-iot-developer-kit/docs/get-started/): WLAN über den Browser einrichten
- [Projektkatalog](https://microsoft.github.io/azure-iot-developer-kit/docs/projects/): Update über Funk mit Azure
- [Sicherheitschip](https://microsoft.github.io/azure-iot-developer-kit/docs/understand-security-chip/)
