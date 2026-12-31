# Prüffassungen für Stufe A2 (Chip-Firmware am Board)

Eigene kleine Abbilder aus den Quellen von `phase2.elf`, die nach dem Start statt des Netzbetriebs eine Prüfung ausführen und das Ergebnis auf der Konsole melden (Zeilen mit `D`). Sie schreiben keinen Flash und ändern die Konfiguration nicht.

| Datei | Inhalt |
|---|---|
| `abfrage_suche.inc` | Prüfsummen der Sektoren 5 bis 9, Chip-Daten, Abfragemodus (Funk aus). Mit `DIAG_SCAN 1` zusätzlich passive Suche und Kanalliste |
| `kennwort.inc` | je dreimal Anmeldung mit falschem und mit gespeichertem Kennwort. Gibt weder Netzname noch Kennwort aus |
| `patch.py` | baut die Aufrufe in eine **Kopie** des Quellbaums ein |

Bau auf dem CM4, nie im Arbeitsordner: `firmware/` und `cmake/` kopieren, `python3 patch.py <Kopie>`, die gewünschte Datei mit `#define DIAG_SCAN 0` oder `1` davor als `firmware/app/phase2/diag.inc` ablegen, dann `phase2.elf` wie üblich bauen. Für `kennwort.inc` danach `bcm_drv.c` wieder durch das Original ersetzen, damit der unveränderte Treiber geprüft wird.

Aufspielen über das USB-Laufwerk des ST-LINK. Ein Abbild ab `0x08000000` mit 512 KB beschreibt genau die Sektoren 0 bis 7, die Sektoren 8 bis 11 bleiben erhalten (geprüft 2026-12-31). Abbilder mit Chip-Firmware gehören nie ins Repository.
