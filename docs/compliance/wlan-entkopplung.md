# Entkopplung der WLAN-Herstellerdateien (Option 1) und eigener NVRAM (Variante B)

**Stand:** 2026-12-17 · **Bezug:** ADR-08 E3 und E4, DI-02 R1 und R2 · Gilt für Firmware und NVRAM des WLAN-Chips BCM43362 auf dem AZ3166.

> **Nachtrag 2026-12-31:** Eine zweite Chip-Firmware (5.90.230.24) ist zugelassen. Sie steckt in der unveränderten Bibliothek aus Mbed OS, die der Anwender selbst herunterlädt (ADR-08 E3). Ab 0.10.0 nutzt das Board ohne aufgespielte Chip-Firmware den Werksbestand 5.90.230.10 aus seinem externen Flash. Beide Wege: `docs/compliance/chip-firmware-extern.md`. Die Kalibrierdaten liest das Board aus seinem Werksbestand. Was unten über „die Herstellerdatei“ steht, gilt weiter für die ältere Fassung 5.90.230.38.

## 1. Grundsatz

- Die Chip-Firmware (`43362A2_bin.c`, 213 732 Byte nach der Aufbereitung) steht **nicht unter MIT**, ist **nicht Teil des Repositorys** und wird **nicht nachgebaut**. Ihre Lizenz ist ungeklärt (ADR-08 Regel 5, DI-02 F1 bis F3).
- Der NVRAM ist **nicht** die Herstellerdatei. Ein eigener Stand ersetzt sie (Variante B, `docs/compliance/nvram-variante-b.md`).
- Der **MIT-Quellbaum und alle Tests brauchen keine Herstellerdatei.** Das ist Absicht und wird geprüft.

## 2. Wo die Datei im Projekt vorkommt (Prüfung 2026-12-17)

| Fundstelle | Art | Folge |
|---|---|---|
| `.gitignore` | sperrt `43362A2*`, `wifi_nvram*`, `*.blob`, außerdem seit 2026-12-17 `/extern/` und `/vendor/` | Datei kann nicht versehentlich ins Repository kommen |
| `tests/board/fw_upload/blob_vorbereiten.py` | Werkzeug außerhalb des Builds. Wandelt die Herstellerdatei (SHA-256 geprüft) in eine Binärdatei, **verweigert** Quelle und Ziel innerhalb eines Git-Repositorys | nur lokal, mit Ihrer Datei |
| Dokumente (`docs/`, `tests/board/fw_upload/*.md`) | nennen Dateiname, Größe, SHA-256, Herkunft | nur Fakten, keine Inhalte |
| `firmware/sys/sys_blob.c` | enthält **nur** Länge und SHA-256 der erwarteten Dateien | keine Dateiinhalte |
| `CMakeLists.txt`, `cmake/`, Skripte | **kein Verweis** auf die Datei (Suche nach `43362A2`, `wifi_nvram`, `.blob`: kein Treffer im Bau) | Bau ist unabhängig |

## 3. Schnittstelle (Option 1)

Die Datei kommt **zur Laufzeit aus dem Flash**, nicht durch den Compiler.

```
 Herstellerdatei (lokal, außerhalb des Repos)
        │  tests/board/fw_upload/blob_vorbereiten.py   (Firmware: SHA-256 geprüft, C-Array → Binär)
        ▼
 fw.bin + nvram.bin
        │  tools/blob_area.py   (Länge und SHA-256 gegen die Soll-Werte, baut den 256-KB-Bereich)
        ▼
 bereich.bin   ── Schreiben in Sektoren 6 und 7 (0x08040000): eigener, freizugebender Schritt, nicht Teil des Repos
        ▼
 Flash:  "WBLB" | fw_len | nv_len | 0 | Firmware | NVRAM       (firmware/sys/sys_blob.h)
        │  sys_blob_check(): Länge UND SHA-256, sonst bleibt das Netz aus
        ▼
 sys_netapp  ──blob()-Rückruf──►  bcm_drv (Zeiger auf Firmware und NVRAM, kein Besitz, kein Heap)
```

- **Treiber:** `bcm_drv` bekommt Firmware und NVRAM nur als Zeiger und Länge (`bcm_config_t`). Er enthält keine Daten der Herstellerdatei (`firmware/drivers/bcm43362/bcm_drv.h`).
- **Geräteschicht:** `sys_netapp` fragt über den Rückruf `blob` (`sys_netapp.c:70`). Ist der Bereich leer oder falsch, endet der Netzbetrieb mit „aus: Chipfirmware fehlt“. Der Rest der Firmware läuft weiter.
- **Soll-Werte:** Standard sind die Werte der bekannten Herstellerdateien. Für einen **lokalen Build** (eigener NVRAM) wird eine Kopfdatei übergeben: `cmake … -DEDGE_BLOB_REF_HEADER=/pfad/ref.h` (setzt `SYS_BLOB_REF_HEADER`, `firmware/sys/sys_blob.h`). Ohne Angabe ist das Verhalten **unverändert** (der Standardbau erzeugt dieselben Abbilder wie vor dieser Änderung, siehe Abschnitt 6).
- **Variable `BCM43362_FW_BLOB_PATH` gibt es nicht:** Ein Build-Pfad zur Datei würde sie in den Build ziehen. Die Datei kommt nur über den Flash-Bereich.

## 4. Test ohne Herstellerdatei (Mock)

- `tests/host/test_blob_local.sh` (in `tests/host/build.sh` eingebunden) prüft mit **erfundenen** Daten (Firmware: 4 097 Byte aus einer Formel, NVRAM: Testwerte):
  1. Die Vorlage `docs/compliance/nvram-b.params` ist offen: `nvram_b.py check` und `build` scheitern, es entsteht keine Ausgabe.
  2. Eine vollständig belegte Test-Parameterdatei erzeugt NVRAM und Kopfdatei; eine ohne HF-Prüfung wird abgelehnt.
  3. `blob_area.py` baut den Bereich (262 144 Byte), lehnt veränderte Dateien und Ausgaben in einem Git-Repository ab.
  4. `sys_blob.c` mit der Kopfdatei nimmt den Bereich an, weist Bitfehler in Firmware und NVRAM ab und erkennt einen leeren Bereich. Ohne Kopfdatei lehnt es den erfundenen Bereich ab.
- Die Treiber- und Netztests (`test_bcm_drv.c`, `test_sys.c`, `test_schritt_*.c`) benutzen den **Chip-Simulator** (`tests/host/chip_sim/`) mit erfundenen Daten über `sys_blob_check_ref`. Sie brauchen keine Herstellerdatei.

## 5. Anleitung für den Produktiv-Build (lokal)

Voraussetzung: Ihre rechtmäßig beschaffte Herstellerdatei, **außerhalb** jedes Git-Verzeichnisses (z. B. unter `extern/` im Arbeitsordner, per `.gitignore` gesperrt, oder weiter weg).

1. **Aufbereiten:** `python3 tests/board/fw_upload/blob_vorbereiten.py <43362A2_bin.c> <fw.bin>` (Firmware, SHA-256 `bdda2ad3…`).
2. **NVRAM:** entweder Ihre geprüfte Herstellerdatei, sofern deren Nutzung für Sie geklärt ist (`blob_vorbereiten.py` auf `wifi_nvram_image.h`), **oder** den eigenen Stand: `python3 tools/nvram_b.py build docs/compliance/nvram-b.params --out nvram.bin --ref-header ref.h --fw-file fw.bin` (nur wenn alle Blöcke belegt sind, siehe `nvram-variante-b.md`).
3. **Bereich bauen:** `python3 tools/blob_area.py --fw fw.bin --nvram nvram.bin --out bereich.bin [--ref-header ref.h]`.
4. **Firmware bauen:** wie bisher; mit eigenem NVRAM zusätzlich `-DEDGE_BLOB_REF_HEADER=<pfad>/ref.h`.
5. **Schreiben in den Flash** (Sektoren 6 und 7): **nicht Teil dieser Werkzeuge.** Es braucht eine ausdrückliche Freigabe mit Ziel und ist nach `tools/flash.sh` und `docs/adr/ADR-06-flashweg.md` zu behandeln.

## 6. Stand der Entkopplung

| Punkt | Stand 2026-12-17 |
|---|---|
| `43362A2_bin.c` im Index, in der Historie, im Arbeitsbaum | **nein** (nie vorhanden; Prüfung aller Referenzen). Es gibt nichts aus dem Index zu entfernen |
| Schnittstelle zum Bereitstellen | vorhanden (Flash-Bereich, `sys_blob`, Rückruf `blob`), jetzt mit lokaler Soll-Kopfdatei |
| Host-Tests ohne Herstellerdatei | ja (Simulator, erfundene Daten, `test_blob_local.sh`) |
| Funkbetrieb mit echter Firmware | damals nicht erprobt. **Seit Dezember 2026 in Betrieb**, heute mit 5.90.230.24 oder 5.90.230.10. Lizenzfragen: ADR-08, E3 |
| Eigener NVRAM | Vorlage vorhanden; **2 von 27 Werten entschieden** (`macaddr`, `ccode`), 69 Punkte offen. Wird derzeit nicht gebraucht, das Board nutzt seinen Werksbestand |
