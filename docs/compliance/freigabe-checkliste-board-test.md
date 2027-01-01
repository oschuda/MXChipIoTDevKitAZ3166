# Freigabe-Checkliste vor dem ersten Schreib- oder Funkschritt am Board

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Der erste Schreib- und Funkschritt ist erfolgt, die Sperren im Text sind insoweit überholt. Die Regel bleibt: Jeder Zugriff auf das Board über SWD oder Flash-Skripte braucht eine ausdrückliche Freigabe. Der Text bleibt als Nachweis unverändert.

Stand 2026-12-23. Reine Planung. **Nichts ist freigegeben.** Jede Stufe ist eine eigene Freigabe des Auftraggebers. Es gab keinen Schreibzugriff auf das Board und keinen Funkbetrieb. Marken: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`.

Verwandte Dokumente: `board-lauf-voraussetzungen.md` (Abschnitt 6.4, Zustandsabzug), `flash-restore-checkliste.md`, `../testaufbau-standalone.md`.

## 1. Sektor-0- und Backup-Restrisiko

| Nr. | Punkt | Stand |
|---|---|---|
| A1 | Sektor 0 trägt das Projektabbild (`5b1c0705…`). Der Hersteller-Bootloader steht **nur im Original** `495b6cf9…`, nicht im Zustandsabzug `BEWIESEN` | offen |
| A2 | **Blocker:** Das Original liegt nur auf dem früheren Rechner am Board (Unterspannung). Es liegt weder auf dem CM4 noch auf dem Windows-Rechner noch auf dem NAS und ist dort nicht verifiziert | offen |
| A3 | `restore-sectors-0-4.sh` verlangt dieses Original. Ohne es gibt es keinen Rückweg zur Herstellerfirmware | offen |
| A4 | Sektoren 1 bis 4 ließen sich aus dem Zustandsabzug zurückschreiben, Sektor 0 nicht | Restrisiko |
| A5 | Die Skripte `flash-phase2.sh` und `restore-sectors-0-4.sh` sind nur trocken geprüft; der Positivlauf am Board fehlt | offen |
| A6 | `get_throttled` muss `0x0` sein (Regel 3.6) und kein Prozess darf ttyACM oder den ST-LINK halten. Beides vor jedem Lauf neu prüfen | je Lauf |

**Voraussetzung vor jedem Schreiben:** Original beschaffen, SHA-256 `495b6cf9…` auf dem CM4 prüfen, danach eine zweite und dritte Kopie ablegen.

## 2. Status der Freigabepunkte

| Punkt | Stand |
|---|---|
| Gruppe B / D13 | 69 offene Punkte (`nvram_b.py check`), für den privaten Lab-Betrieb zurückgestellt. Ob die NVRAM-Datei der Variante M für den Funkbetrieb reicht, ist offen |
| F-10/11 | **gesperrt.** Sektoren 10 und 11 tragen Herstellerdaten (voll bzw. rund 81 %), im Zustandsabzug gibt es keinen `EDGC`-Satz. Der Konfigurationssatz liegt nur außerhalb des Repos auf dem CM4 |
| Sektoren 6/7 | **gesperrt.** Dort steht Herstellerinhalt, kein `WBLB`-Kopf. Das Bereichsabbild (256 KB, SHA-256 `8fc3d41b…`) deckt beide Sektoren genau ab und ist nur als Datei strukturgeprüft |
| D12 | keine Lizenzanfragen; die Lizenz der Chip-Firmware und der NVRAM-Datei bleibt ungeklärt |
| G-B | Funkbetrieb des BCM43362 **nicht freigegeben**; dazu gehört die `ccode`-Entscheidung (Option b gilt, `board-lauf-voraussetzungen.md` 2.1) |

## 3. Plan für den ersten Board-Test (eine Stufe je Freigabe)

| Stufe | Aktion | Readback (nur lesend, `dump_image`) | Rollback |
|---|---|---|---|
| 0 | Vorlauf: A2 geschlossen, `get_throttled` über 30 min `0x0`, Holder-Prüfung, frischer Lese-Abzug, SHA-256 je Sektor gegen den Zustandsabzug | alle 12 Sektoren gleich dem Zustandsabzug | entfällt |
| 1 | Sektor 10/11: Konfigurationssatz schreiben (F-10/11) | Sektor-SHA-256 gegen den Soll-Satz, Decoder-Prüfung am Readback | Sektor aus dem **Zustandsabzug** zurückschreiben; **dafür gibt es noch kein Skript** |
| 2 | Sektoren 6/7: Bereichsabbild schreiben (eigene Freigabe) | 256 KB lesen, SHA-256 gleich `8fc3d41b…` | Sektoren aus dem Zustandsabzug; **kein Skript** |
| 3 | Sektoren 0 bis 4: `phase2.bin` (105 268 Byte, SHA-256 `6ec952cb…`) nur mit `flash-phase2.sh` | Sektoren 0 bis 4 lesen, gleich dem Soll | `restore-sectors-0-4.sh` mit dem **Original** (ohne A2 kein Weg zurück) |
| 4 | Erststart ohne Funk, Konsole, `status` | Konsolenmitschnitt | stromlos, SWD-Restore aus Stufe 3 |
| 5 | Funk (G-B), nur nach eigener Freigabe | entfällt | entfällt |

Bei jedem Fehler: Abbruch, nichts weiter schreiben, zuerst Readback und Vergleich, erst dann ein Rollback.

## 4. Lücken vor Stufe 1 und 2

1. Original `495b6cf9…` beschaffen und verifizieren (A2).
2. Teil-Restore-Werkzeug für die Sektoren 6/7 und 10/11 bauen und trocken prüfen (heute nur Sektoren 0 bis 4).
3. Prüfen, dass kein Schreibwerkzeug die Sektoren 6 bis 11 ohne Freigabe erreicht (`flash-phase2.sh` begrenzt auf `0x08019B33`).
4. Entscheidung zu Gruppe B und zur Lizenz (D13, D12).
