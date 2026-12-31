# Firmware des WLAN-Chips: externer Bezug

**Stand:** 2026-12-31, ab Firmware 0.10.0 · **Bezug:** ADR-08 E3

Dieses Repository enthält **keine** Firmware für den WLAN-Chip BCM43362 und keine Bibliothek, in der sie steckt. Das Board nutzt eine von zwei Quellen:

| Weg | Quelle | Version | Was der Anwender tut |
|---|---|---|---|
| **A** | externer Flash des eigenen Boards, Werksbestand | 5.90.230.10 | nichts |
| **B** | Bibliothek aus Mbed OS, selbst heruntergeladen | 5.90.230.24 | herunterladen und aufspielen |

Weg A gilt, wenn der Chip-Bereich ab `0x08040000` leer ist oder noch Werksinhalt ohne Kopf `WBLB` enthält. Eine aufgespielte Chip-Firmware (Weg B) geht vor. Ob andere Boards denselben Werksbestand haben, ist `[UNBEKANNT]`, geprüft ist ein Board. Fehlt er, bleibt der Funk aus, bis Weg B eingerichtet ist.

## Weg B einrichten

1. Datei aus der Quelle unten herunterladen und außerhalb jedes Git-Ordners speichern.
2. `python3 tools/chipfw_from_lib.py <Datei> --out <Ziel>` prüft Länge und SHA-256 der Bibliothek, entnimmt die Chip-Firmware und prüft sie ebenfalls.
3. `tools/blob_area.py` baut daraus den Inhalt des Chip-Bereichs.

## Herkunft der Bibliothek

| Punkt | Wert |
|---|---|
| Quelle | `https://github.com/ARMmbed/mbed-os`, Marke `mbed-os-6.17.0` |
| Pfad der Bibliothek | `connectivity/drivers/wifi/TARGET_WICED/TOOLCHAIN_GCC_ARM/TARGET_WIO_EMW3166/libwiced_drivers.a` |
| Länge, SHA-256 | 3 071 406 Byte, `aad283f694c5e6d120ff7f1f9b6842f93f091912736b19a1a855ef5ef790965c` |
| Pfad der Lizenz | `connectivity/drivers/wifi/TARGET_WICED/LICENSE-permissive-binary-license-1.0.txt` |
| Git-Kennungen dort (SHA-1) | Bibliothek `d825a36535fe866bee2e6365fd9acece7aaab3c6`, Lizenz `2d906989d58d25969fa6713168d6e4b73024a3c9` |

Die Bibliothek wird nicht gelinkt, und der Bau braucht sie nicht.

## Was ihr Lizenztext verlangt

- Weitergabe und Nutzung nur **in Binärform und unverändert**, mit Lizenztext und Haftungsausschluss.
- Kein Reverse Engineering, Dekompilieren oder Disassemblieren, soweit das Gesetz es nicht erlaubt.
- Keine Werbung mit den Namen der Rechteinhaber ohne deren Erlaubnis.
- Bei Weitergabe als Teil eines Entwicklungspakets (SDK) müssen eine Datei `DEPENDENCIES` und die darin genannten Teile beiliegen.

## Was nicht geklärt ist

- **Entnahme der Chip-Firmware:** Ob das Herauslösen aus der Bibliothek, das Schreiben ins Board und die Weitergabe eines so eingerichteten Boards von „unverändert in Binärform“ gedeckt sind, sagt der Text nicht ausdrücklich `[UNBEKANNT]`.
- **`DEPENDENCIES`:** Im gesamten Dateibaum von `mbed-os-6.17.0` gibt es keine Datei dieses Namens `[BEWIESEN]`.
- **Urhebervermerk:** Der Lizenztext verweist auf den „above copyright notice“, enthält aber keinen.
- **Werksbestand (Weg A):** Dafür liegt kein Lizenztext vor `[UNBEKANNT]`. Das Projekt kopiert ihn nicht und gibt ihn nicht weiter. Das Board lädt seinen eigenen Inhalt in den Chip.
- **Funkzulassung:** Eine Lizenz sagt nichts über die Zulassung des Funkbetriebs.

Vor einer kommerziellen Weitergabe sind diese Punkte juristisch zu prüfen. Das Projekt gibt dafür keine Zusage.

## Kalibrierdaten

Die Bibliothek enthält auch Kalibrierdaten eines **anderen** Boards (Broadcom-Referenzboard WCD4). Sie passen nicht zum AZ3166 und werden nicht entnommen. Das AZ3166 liest seine eigenen Kalibrierdaten aus seinem Flash.
