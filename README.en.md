# HomeSphere.EdgeNode

[Deutsch](README.md) · **English**

Bare-metal firmware (C/C++) for the MXChip AZ3166 (STM32F412RG, BCM43362 Wi-Fi chip). It turns the board into an edge node that runs its sensors (HTS221, LSM6DSL, LIS2MDL, LPS22HB), an OLED with its own driver (SSD1306 controller) and its own Wi-Fi driver with lwIP and MQTT. No cloud dependency, no operating system, no STM32 HAL.

This is a translation. If it differs from the [German README](README.md), the German version applies. The documents in `docs/` and the serial console are in German. The [wiki](https://github.com/oschuda/MXChipIoTDevKitAZ3166/wiki/Home-EN) explains setup and operation in English.

## Status

**Firmware 0.14.0, level A by exception: released for measured values and display, only within the tested scope.** That means IPv4, MQTT and Modbus TCP, without IPv6 and without gas sensors, tested on one board. The criteria and measurements are in [docs/modbus.md](docs/modbus.md). No level covers safety-related control.

- **Why by exception:** during the long run with 0.14.0 (18.5 hours), four measured values arrived late on one evening, with gaps of 4.6 s each. The criteria allow at most one gap in 8 hours. The suspected cause is a busy Wi-Fi network, but this was not measured. There was no failure, and 133,039 Modbus requests completed without an error.
- 0.14.0 adds status display on the LEDs ([docs/leds.md](docs/leds.md)). 0.13.0 meets the criteria without an exception and is commit `4cc679f`.
- 0.13.0 with optional IPv6 has been tested on the host and in a short test on the board, there with `fe80::` addresses only ([docs/ipv6.md](docs/ipv6.md)).
- 0.12.0 with air pressure, angular rate, signal strength, buttons and display pages has been tested on the host and in a short test on the board ([docs/sensoren-tasten.md](docs/sensoren-tasten.md)).
- 0.11.0 with remotely adjustable transmit power has been tested on the host and in a short test on the board, its automatic fallback on the host only ([docs/sendeleistung.md](docs/sendeleistung.md)).
- Tested with 0.10.0: 1 hour under load without failure (option A), short run with option B. 0.9.0 ran for 9 hours without a Wi-Fi chip failure, with two disconnects initiated by the router.
- Long run with 0.13.0: 11 hours under load, no gap in the measured values, no failure, 79,234 Modbus requests without an error. IPv6 was off and no gas sensors were connected.
- In both long runs, the peak network buffer usage still rose after the first hour, to at most 2,664 of 8,192 bytes. The increase has been reproduced: delayed and repeated packets, no sign of a memory leak.
- Not covered by level A, for demo and test only: IPv6, remote restart and remotely adjustable transmit power. The gas sensors have not been tested on the board.
- Group key rotation has been tested only on the host against `hostapd`, not on the board. The third message of the WPA2 handshake takes 9.3 ms.
- WPA2 with AES only. IPv4 is always on, IPv6 can be enabled for ping and Modbus. MQTT uses IPv4.

## How it differs from the Microsoft IoT DevKit

Microsoft's SDK for this board is a toolkit for writing your own Arduino programs with an Azure connection. It has been archived since April 2023. This project is a complete firmware for the local network.

| | IoT DevKit SDK | HomeSphere.EdgeNode |
|---|---|---|
| Where the data goes | mainly Azure IoT Hub | your own MQTT broker, Home Assistant, PLCs |
| Protocols | MQTT, HTTP, WebSocket, TCP, UDP | MQTT and Modbus TCP, also at the same time |
| Foundation | Arduino on Mbed OS | no operating system, own Wi-Fi driver |
| Encryption (TLS) | yes | no |
| Over-the-air update | yes, via Azure | no, USB only |
| Audio, infrared, security chip | yes | no |

Details and sources (in German): [docs/vergleich-iot-devkit.md](docs/vergleich-iot-devkit.md). This project is not affiliated with Microsoft or MXCHIP.

## License

The project's **own code** is under the **MIT License**, see `LICENSE` (Copyright (c) 2026 Erik Denzler, Evolved Digital).

The MIT License does **not** apply to:

- **Third-party components** in `firmware/third_party/` (lwIP, ST drivers) and the toolchain's runtime parts in the image. License texts and origin: `THIRD-PARTY-NOTICES`.
- **Wi-Fi chip firmware:** it is included neither in the repository nor in the image.

### Where the Wi-Fi chip gets its firmware

- **Factory copy (option A):** if no chip firmware has been installed, the board uses version 5.90.230.10 from its own external flash.
- **Installed by you (option B):** version 5.90.230.24 from an Mbed OS library that you download yourself. It takes precedence. Instructions, checksums and open license questions (in German): `docs/compliance/chip-firmware-extern.md`.
- **Calibration data:** the firmware reads it from the flash of your own AZ3166 (sector 8).
- **Only with a matching checksum.** If any of this is missing or different, for example on another board revision, the radio stays off. This has been tested on one board.
- **Before any commercial distribution,** have the licenses and the radio approval checked by a lawyer. This project grants no rights to third-party parts.

Parts of the code were created with the help of AI. Architecture, specification, review, tests and release are the responsibility of the project owner (`docs/adr/ADR-08-lizenzpruefung.md`, E2).

## Building and testing

- Firmware: CMake and `arm-none-eabi-gcc` (see `docs/adr/ADR-05-build-toolchain.md` and `firmware/CMakeLists.txt`). The options are described in that file and are off by default.
- Host tests (no board needed): `sh tests/host/build.sh`.
- No flashing, no SWD and no hardware connection without explicit approval (`tools/`, `docs/adr/ADR-06-flashweg.md`).

## Further documents

All of them are in German unless the license text itself is in English.

| File | Content |
|---|---|
| `LICENSE` | MIT text for the project's own code |
| `THIRD-PARTY-NOTICES` | authors, sources and license texts of the third-party components |
| `docs/abhaengigkeiten.md` | dependencies and references, short version in English: [wiki](https://github.com/oschuda/MXChipIoTDevKitAZ3166/wiki/Dependencies) |
| `firmware/third_party/*/NOTICE.md` | origin, license and changes for each third-party component |
| `docs/compliance/` | license evidence, comparison of the Wi-Fi driver with other sources, SBOMs (CycloneDX 1.5) |
