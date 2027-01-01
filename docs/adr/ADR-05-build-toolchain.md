# ADR-05: Build-Toolchain

**Status:** Entschieden (Toolchain aus Ubuntu-Paketen, Installation nach Freigabe) · **Stand:** 2026-12-14

> **Stand 2027-01-01:** Gebaut wird auf einem Raspberry Pi CM4 mit Ubuntu 25.04 (64 Bit), GCC 14.2.1 und newlib 4.5.0 (E-104). Die Entscheidung für Pakete aus Ubuntu gilt weiter, die Versionen unten sind überholt. Aktuelle Liste: [abhaengigkeiten.md](../abhaengigkeiten.md), Abschnitt 3.

## Kontext

Build läuft auf dem Pi 3B+. Die Inventur hat gezeigt: Ubuntu 22.04.5 LTS mit 32-Bit-Userland (`armv7l`), nicht ARM64. Reproduzierbarkeit ist Pflicht.

Gemessen: Kein Toolchain-Paket installiert (E-008). Paketverfügbarkeit unter Ubuntu 22.04 `armhf` per `apt-cache policy` geprüft (E-009, nur Lesezugriff, kein `apt update`).

**Entscheidung:** Ubuntu-Paketquellen, 32-Bit-Userland (`armv7l`) bleibt. Der Pi wird nicht auf 64-Bit umgestellt (Freigabe des Nutzers).

| Paket | Verfügbare Version (Candidate) | Zweck |
|---|---|---|
| gcc-arm-none-eabi | 15:10.3-2021.07-4 | Cross-Compiler |
| libnewlib-arm-none-eabi | 3.3.0-1.3 | C-Bibliothek für ARM |
| cmake | 3.22.1-1ubuntu1.22.04.2 | Build-System |
| ninja-build | 1.10.1-1 | Build-Backend |
| openocd | 0.11.0-1 | Flash/Debug über ST-Link |
| stlink-tools | 1.7.0+ds-1 | `st-flash` für ST-Link |
| dfu-util | 0.9-1 | Alternative für USB-DFU (Abschnitt ADR-06) |

**Vorgeschlagener Installationsbefehl (wartet auf Freigabe, sudo mit Passwort nötig):**

```bash
sudo apt install -y gcc-arm-none-eabi libnewlib-arm-none-eabi cmake ninja-build openocd stlink-tools dfu-util
```

**Nicht installieren:** `mosquitto` (erst in Phase 4 nach separater Freigabe).

**Build-Vorgabe:** Parallelität auf `-j2` begrenzen (verfügbarer RAM ca. 630 MB).

## Optionen

1. `gcc-arm-none-eabi` aus Ubuntu-Paketen, Version fixiert
2. Herunterladen eines festen Toolchain-Archivs mit Prüfsumme

## Vorläufige Empfehlung

Option 1 oder 2, abhängig davon, was das Ubuntu-Release liefert. Version und Prüfsumme werden im Build-Skript festgehalten.

## Offener Prüfbedarf

- Ubuntu-Release und verfügbare Paketversion auf dem Pi ermitteln (lesend).
- Build-Reproduzierbarkeit mit zwei Builds prüfen.

## Konsequenzen

Installation von Paketen erfordert Freigabe (Schutzregel 4 in `PROJEKTPLAN.md`).
