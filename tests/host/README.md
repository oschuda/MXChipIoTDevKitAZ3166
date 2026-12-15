# tests/host/

Host-Tests für die Phase-2-Anwendungslogik (`firmware/app/phase2/app_logic.h/.c`).

## Was dieser Ordner ist

- Logiktests auf dem Host (Simulation). Zeit ist simuliert, Slot-Callbacks sind Stubs.
- **Kein** Board, **kein** I²C, **kein** Display, **kein** ST-LINK, **kein** Netz.
- **Kein** Hardwarenachweis. Nach `tests/README.md` gilt ein Offline-Test nicht als Nachweis für Hardwarefunktion.
- Nicht im CMake-Build. Die Testdateien werden von dort nicht erfasst. Die getestete Logik wird nur bei `EDGE_PHASE2=ON` in `phase2.elf` gebaut (`firmware/cmake/phase2.cmake`).

## Dateien

| Datei | Zweck |
|---|---|
| `test_app_logic.c` | 24 Testfunktionen (T01–T23, mit T06b), 116 Prüfungen. T23: Bus-Stopp nach ABBRUCH erst nach der einmaligen Anzeige. Zeitraster, reservierter LPS22HB-Slot, Timeout, Fehlerzähler, Abbruch nach drei Fehlern in Folge, Formatierung, Messumrechnung, Plausibilität, Setup-Bits, Stuck-Erkennung. Ab T16: Rahmenintegration über `app_step()`, Fütterung in jedem Schleifendurchlauf (T17), Abbruchverhalten ohne Neustart (T18), Abbruch-UART-Zeile alle 10 s (T19), erster Abbruchcode bleibt (T20), Abbruchzeilen (T21), Platzmangel beim Formatieren (T22) |
| `test_wifi_step.c` | 14 Testfunktionen (T01–T14), 91 Prüfungen. WLAN-Zustandsautomat (`firmware/app/phase2/wifi_step.c`) gegen einen Fake-Port: Zustandsfolge, Backoff mit Verdopplung und Deckel, Timeout, Verbindungsverlust, Abschalten, Zeitüberlauf, Eingabeprüfung der Zugangsdaten, ein Port-Aufruf je Schritt. Kein WLAN-Treiber, kein Funknachweis |
| `build.sh` | baut und startet beide Tests zweimal: mit ASan/UBSan (`-O1`) und ohne Sanitizer (`-O2`) |

Die getestete Logik liegt in `firmware/app/phase2/`:
- `app_logic.h`
- `app_logic.c`

## Abhängigkeiten

- Nur C99-Standardbibliothek (`stdint.h`, `stddef.h`, `stdio.h`, `string.h`).
- Host-Compiler: `gcc` oder `clang` (Standard `gcc`, Umschalten über `CC`).
- Keine Abhängigkeit zu `firmware/platform/`, `firmware/third_party/`, HAL, CMake oder der Arm-Toolchain.

## Aufruf

```sh
sh tests/host/build.sh
```

Erwartete Ausgabe jedes Laufs: `ERGEBNIS: 116 bestanden, 0 fehlgeschlagen` (app_logic) und `ERGEBNIS: 91 bestanden, 0 fehlgeschlagen` (WLAN-Automat). Das Skript endet mit Rückgabe 0 nur, wenn beide Läufe fehlerfrei sind.

Das Skript legt nur ein temporäres Verzeichnis an und löscht es beim Beenden.

## Grenzen

- Der Host-Build nutzt `gcc` 11 (bzw. `clang`), der Zielbau `arm-none-eabi-gcc` 10.3.1. Die Ergebnisse sind nicht ohne Zielbau übertragbar.
- Der Timeout ist eine Buchführung nach dem Aufruf. Ein wirksamer Schutz vor Hängen braucht Arbeit auf dem Ziel.
- Stack, RAM und Flash des Zielcodes werden hier nicht gemessen.

## Status

Abgelegt, nicht eingecheckt. Ein Commit erfolgt nur auf ausdrückliche Anforderung.
