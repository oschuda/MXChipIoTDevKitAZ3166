# Mess-Stubs (Testpfad, kein Produktionscode)

> **Vermerk 2027-01-01:** Diese Stubs dienten den Größenmessungen vor Phase 2 und werden heute nicht mehr gebraucht. Pins und Adressen sind inzwischen am Board bestätigt ([hardware.md](../../docs/hardware.md)), aktuelle Größen stehen im [Speicherbudget](../../docs/speicherbudget.md).

Dieser Ordner enthält Stubs, mit denen die Speicher- und Stack-Anteile der Treiber gemessen werden.

- `sensor_bus_stub.c`: Bus-Callbacks für HTS221, LSM6DSL und LIS2MDL mit den echten Signaturen. Die Übertragung ist eine leere Schleife, ohne Hardware.
- `oled_port_mstub.c`: Port-Funktionen für das Display ohne Hardware.
- `drivers_ref.c`: Referenzaufruf, damit der Linker die Treiber nicht entfernt. Wird nie ausgeführt.

**Nicht enthalten:** Bus-Typ, Pins, Bus-Adressen, Board-Zuordnung, HAL-Aufrufe. Diese bleiben in der Produktions-Port-Schicht offen, bis der Schaltplan vorliegt.

**Nutzung:** Nur für Größen- und Stack-Messung im Link (`-u drivers_reference`). Nicht in den Release-Build aufnehmen.

## Variante: I²C1-Mess-Port (Registerebene)

- `i2c1_reg_meas.h` / `i2c1_reg_meas.c`: Polling-I²C1-Master in reinem C, ohne HAL. Pins PB8/PB9 nach SDK-Quellenaussage, **nicht schaltplanbestätigt**. 100 kHz bei PCLK1 16 MHz.
- `sensor_bus_i2c1_meas.c`: ersetzt `sensor_bus_stub.c` im Link. Adressen HTS221 `0x5F`, LSM6DSL `0x6A`, LIS2MDL `0x1E` (plausibel, nicht am Board geprüft).

Diese Variante bleibt im Mess- und Testpfad. Sie ist nicht in CMake eingebunden und nicht im Produktionspfad. Ergebnisse siehe `docs/phase2-vorbereitung.md`, Abschnitt 2.10.
