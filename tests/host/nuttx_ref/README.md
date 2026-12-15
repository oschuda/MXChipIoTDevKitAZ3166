# Differenztest gegen NuttX (Stufe 1 des eigenen WLAN-Treibers)

Stand: 2026-12-15. Vergleicht den eigenen Rahmen-Codec `firmware/drivers/bcm43362/bcm_frame.c` mit dem bcm43xxx-Treiber aus Apache NuttX.

Kein Board, kein Chip, kein SDIO, kein Funk. Einordnung des Treibers: `../port_contract/README.md`, Abschnitt 10.

## Aufbau

```
Zufallsdaten ─┬─► bcm_frame.c (eigener Code) ───────────────────────────┐
              │                                                         ├─► Vergleich in test_diff_nuttx.c
              └─► ref_nuttx.c ─► bcmf_sdpcm/cdc/bdc/interface.c ────────┘
                  (eigener Bus-Ersatz)  (NuttX, unverändert, von außen)
```

| Datei | Zweck |
|---|---|
| `build_diff.sh` | prüft die NuttX-Dateien, baut und startet den Vergleich |
| `nuttx.sha256` | SHA-256 der 23 verwendeten NuttX-Dateien, Commit `baa5099495546c2a960ce028f02ab3277ed99ca7` |
| `ref_nuttx.c/.h` | treibt den NuttX-Code an: Bytepuffer statt SDIO, Zähler statt Semaphore |
| `stubs/`, `stubs_sim/` | eigene Platzhalter für NuttX-Systemheader |
| `test_diff_nuttx.c` | Zufallsdaten, Vergleich, Zählung je Zweig |
| `build_sim.sh`, `sim_nuttx.c/.h`, `test_sim_nuttx.c` | Stufe 2: ganzer NuttX-Treiber gegen den simulierten Chip, siehe `../chip_sim/README.md` |

Im Repo liegt kein NuttX-Quelltext (ADR-08 Regel 4).

## Ausführen

```
NUTTX_DIR=/pfad/zu/nuttx sh tests/host/nuttx_ref/build_diff.sh [Startwert ...]
```

- Ohne `NUTTX_DIR` endet das Skript mit „UEBERSPRUNGEN“ und Rückgabe 77.
- Weicht eine NuttX-Datei vom festgehaltenen Stand ab, bricht es ab.
- Zeilenenden: Die Prüfsummen gelten für LF. Unter Windows `git -c core.autocrlf=false` verwenden.

## Was verglichen wird

| Bereich | Fälle je Lauf | Vergleich |
|---|---|---|
| Steueranfragen (SDPCM + CDC) | 50 000 | alle Bytes; Wiederholung mit neuer Anfragenummer; zu lange Anfragen; Antwort und Status |
| Datenrahmen (SDPCM + BDC) | 50 000 | alle Bytes außer A1; zu lange Rahmen |
| Sendefenster | 65 536 | alle Kombinationen aus Sendenummer und Grenze |
| Ereignismaske | 5 000 | alle Bytes der Anfrage `event_msgs` |
| Empfang | 400 000 | Annahme oder Ablehnung, Sendefenster, Inhalt, Länge |

Die Empfangsrahmen sind meist fast gültig und werden dann gezielt gestört. Der Test verlangt, dass jeder Annahme- und Ablehnungszweig mindestens 100-mal erreicht wird.

## Ergebnis

Sechs Läufe: drei Startwerte (`0x43362`, `1`, `0xDEADBEEF`), je mit ASan/UBSan (`-O1`) und mit `-O2`. Je Lauf rund 2,47 Millionen Prüfungen, **keine unerwartete Abweichung**.

Gegenprobe: In Kopien von `bcm_frame.c` wurde je ein Fehler eingebaut (zum Beispiel Grenze um 1 verschoben, Anfragenummer ungeprüft, falsche Bytefolge). Der Vergleich hat alle 23 Fehler erkannt. Die Gegenprobe liegt nicht als Skript im Repo.

## Bekannte, gewollte Abweichungen

| Nr. | Fall | NuttX | Eigener Codec |
|---|---|---|---|
| A1 | 2 Füllbytes im Datenrahmen (Byte 12 und 13) | nicht gesetzt, enthalten alte Pufferinhalte | 0 |
| A2 | Ereignis, BDC-Offset zeigt hinter das Rahmenende | Prüfung greift nicht (vorzeichenloser Vergleich einer negativen Zahl). Ein 16-Byte-Rahmen löst ein altes Ereignis aus dem Puffer erneut aus | abgelehnt, `BCM_E_OFFSET` |
| A3 | Daten, BDC-Offset zeigt hinter das Rahmenende | angenommen, berechnete Länge negativ | abgelehnt, `BCM_E_OFFSET` |

A2 und A3 setzen einen fehlerhaften Rahmen vom Chip voraus. Ob das in der Praxis vorkommt, ist nicht geprüft.

## Grenzen

- Gleich wie NuttX heißt nicht richtig für diesen Chip. NuttX ist eine zweite Umsetzung, keine Spezifikation.
- Der NuttX-Code läuft nur mit ASan, nicht mit UBSan. UBSan-Befunde im Fremdcode sind nicht Gegenstand dieses Tests.
- Zeitverhalten (Wiederholung nach 1 s, Abbruch nach 10 s), Chipstart, Firmware-Upload und Join sind in diesem Vergleich nicht enthalten. Das prüft Stufe 2 (`../chip_sim/README.md`).
- Das Feld `event_len` eines Ereignisses wird wie bei NuttX nicht gegen die Rahmenlänge geprüft. Auswerter müssen `data_len` verwenden.
