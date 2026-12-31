# Fremde Binärdatei: WICED-Bibliothek für den WLAN-Chip BCM43362 (aus Mbed OS)

> **Nicht unter MIT.** Die Dateien in diesem Ordner stammen nicht aus diesem Projekt. Die MIT-Lizenz des Repositorys gilt für sie nicht. Es gilt allein der Text in `LICENSE-permissive-binary-license-1.0.txt`.

**Stand:** 2026-12-31

| Datei | Inhalt |
|---|---|
| `libwiced_drivers.a` | vorkompilierte Bibliothek aus dem Cypress WICED SDK, **unverändert** |
| `LICENSE-permissive-binary-license-1.0.txt` | Lizenztext dazu, unverändert |
| `README-upstream.md` | Begleittext aus Mbed OS, nur umbenannt (dort `README.md`) |
| `SHA256SUMS` | Prüfsummen, prüfen mit `sha256sum -c SHA256SUMS` |

## Herkunft

| Punkt | Wert |
|---|---|
| Quelle | `https://github.com/ARMmbed/mbed-os`, Marke `mbed-os-6.17.0` |
| Pfad der Bibliothek | `connectivity/drivers/wifi/TARGET_WICED/TOOLCHAIN_GCC_ARM/TARGET_WIO_EMW3166/libwiced_drivers.a` |
| Pfad der Lizenz | `connectivity/drivers/wifi/TARGET_WICED/LICENSE-permissive-binary-license-1.0.txt` |
| Git-Kennungen dort (SHA-1) | Bibliothek `d825a36535fe866bee2e6365fd9acece7aaab3c6`, Lizenz `2d906989d58d25969fa6713168d6e4b73024a3c9`, README `a2b4b1c649491dbd00869c92583bfd179cbb221f` |
| Abgleich | Alle drei Dateien stimmen mit diesen Kennungen überein (2026-12-31) `[BEWIESEN]` |

## Wozu sie hier liegt

Der WLAN-Chip braucht nach jedem Start seine Firmware. Die Version 5.90.230.24 steckt in dieser Bibliothek. `tools/chipfw_from_lib.py` entnimmt sie **auf dem Rechner des Anwenders** und prüft beide Prüfsummen. Die Bibliothek wird **nicht** in die Firmware gelinkt, und der Bau braucht sie nicht. Die entnommene Einzeldatei gehört nicht ins Repository.

## Was der Lizenztext verlangt

- Weitergabe und Nutzung nur **in Binärform und unverändert**, mit Lizenztext und Haftungsausschluss.
- Kein Reverse Engineering, Dekompilieren oder Disassemblieren, soweit das Gesetz es nicht erlaubt.
- Keine Werbung mit den Namen der Rechteinhaber ohne deren Erlaubnis.
- Bei Weitergabe als Teil eines Entwicklungspakets (SDK) müssen eine Datei `DEPENDENCIES` und die darin genannten Teile beiliegen.

## Was nicht geklärt ist

- **Entnahme der Chip-Firmware:** Ob das Herauslösen aus der Bibliothek, das Schreiben ins Board und die Weitergabe eines so eingerichteten Boards von „unverändert in Binärform“ gedeckt sind, sagt der Text nicht ausdrücklich `[UNBEKANNT]`.
- **`DEPENDENCIES`:** Im gesamten Dateibaum von `mbed-os-6.17.0` gibt es keine Datei dieses Namens `[BEWIESEN]`. Es kann deshalb keine beigelegt werden.
- **Urhebervermerk:** Der Lizenztext verweist auf den „above copyright notice“, enthält aber keinen. Der Begleittext nennt nur das „Cypress WICED SDK“.
- **Funkzulassung:** Eine Lizenz sagt nichts über die Zulassung des Funkbetriebs.

Vor einer kommerziellen Weitergabe sind diese Punkte juristisch zu prüfen. Das Projekt gibt dafür keine Zusage.

## Nicht verwenden

Die Bibliothek enthält auch Kalibrierdaten eines **anderen** Boards (Broadcom-Referenzboard WCD4). Sie passen nicht zum AZ3166 und dürfen dort nicht benutzt werden. Das AZ3166 liest seine eigenen Kalibrierdaten zur Laufzeit aus seinem Flash.
