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

## Laufzeitvergleich (nur Host)

Aufruf: `NUTTX_DIR=/pfad/zu/nuttx sh tests/host/nuttx_ref/build_bench.sh [Läufe]`

### Vor dem Lauf festgelegt

- **Frage:** Weicht der eigene Codec deutlich vom NuttX-Pfad ab, und warum? Kein Wettbewerb. NuttX ist eine zweite Umsetzung, keine Spezifikation.
- **Metrik:** Zeit je Vorgang, Vorgänge je Sekunde und MB/s am Bus, getrennt nach Steueranfragen, Senden und Empfang. Fehlerpfade stehen in eigenen Zeilen ohne MB/s.
- **Last:** je Zeile 64 feste Fälle aus demselben Startwert; beide Pfade bekommen dieselben Daten in derselben Reihenfolge.
- **Soll je Last und Pfad:** steht einzeln in der Tabelle `k_loads`, nicht pauschal je Gruppe. `Datenoffset zu gross` ist die bekannte Abweichung A3: eigener Codec lehnt ab, NuttX nimmt an. A2 fehlt hier, weil das NuttX-Ergebnis vom alten Pufferinhalt abhängt; A2 prüft der Differenztest.
- **Zustand:** vor jeder Last werden beide Pfade neu gesetzt. Innerhalb einer Last läuft der Betrieb fort. Nach jeder Messreihe wird geprüft: Schlangen leer, alle Rahmenpuffer zurück, Semaphore und Sperre in Ruhelage, Sendenummer passt zur Zahl der Sendungen.
- **Gleiche Arbeit:** nach der Messung wird jeder Fall einzeln verglichen: bewegte Byte, Registerzugriffe, gesendeter Inhalt, Antwort und Ereignis. Die Rahmenpuffer beider Pfade liegen gleich in der Speicherseite.
- **Messung:** Erstlauf nach Initialisierung (nur zur Information, kein Kaltstart), Warmlauf, dann 11 Messreihen zu je rund 60 ms mit wechselndem Beginn. Vier Programmläufe, in denen Beginn und Reihenfolge der Lasten wechseln. Genannt wird der Median der Laufmediane. Gemessen wird CPU-Zeit. Zahl der Vorgänge und Messdauer stehen in der zweiten Tabelle.
- **Schwellen:** unter 10 % Unterschied = gleich; 10 bis 50 % = auffällig, wird genannt; ab 50 % (Faktor 1,5) = Ursache suchen und begründen.
- **Gleiche Schalter:** beide Pfade mit `-O2`, getrennt davon beide mit `-O1` und ASan/UBSan.

### Ergebnis vom 2026-12-15

Rechner: ARM Cortex-A53, 32-Bit-System, gcc 11.4.0, `-O2`, ein fester Kern. Der Takt war nicht festgelegt (Systemeinstellung unverändert); nach den Läufen lag er zwischen 1000 und 1400 MHz. Alle Soll-Werte erfüllt, keine Rückstände. Die stärkste Abweichung eines einzelnen Laufs vom Median lag bei 7,9 %.

| Bereich | Last | eigen ns | NuttX ns | eigen/NuttX | eigen MB/s | NuttX MB/s |
|---|---|---|---|---|---|---|
| Steuer | SET 4 Byte | 996 | 1623 | 0,61 | 73 | 45 |
| Steuer | GET 64 Byte | 1345 | 2424 | 0,55 | 140 | 78 |
| Steuer | SET 1400 Byte | 4211 | 4851 | 0,87 | 680 | 591 |
| Senden | 64 Byte | 455 | 856 | 0,53 | 180 | 96 |
| Senden | 590 Byte | 1255 | 1671 | 0,75 | 485 | 364 |
| Senden | 1514 Byte | 2547 | 2982 | 0,85 | 602 | 514 |
| Empfang | 64 Byte | 503 | 649 | 0,78 | 159 | 123 |
| Empfang | 590 Byte | 982 | 1131 | 0,87 | 617 | 536 |
| Empfang | 1514 Byte | 1677 | 1824 | 0,92 | 912 | 839 |
| Empfang | Ereignis | 659 | 711 | 0,93 | 158 | 146 |
| Empfang | nur Guthaben | 387 | 466 | 0,83 | 31 | 26 |

| Fehlerpfad | angenommen eigen / NuttX | eigen ns | NuttX ns | eigen/NuttX |
|---|---|---|---|---|
| Prüfwert falsch | 0 / 0 % | 179 | 389 | 0,46 |
| Rahmen zu lang | 0 / 0 % | 181 | 401 | 0,45 |
| Datenbeginn falsch | 0 / 0 % | 969 | 1083 | 0,89 |
| Antwort zu kurz | 0 / 0 % | 628 | 599 | 1,05 |
| Antwort unerwartet | 0 / 0 % | 631 | 609 | 1,04 |
| Kanal unbekannt | 0 / 0 % | 1056 | 1036 | 1,02 |
| Ereignis mit fremder Kennung | 0 / 0 % | 637 | 628 | 1,01 |
| Ereignisnummer zu groß | 0 / 0 % | 645 | 637 | 1,01 |
| Senden zu lang | 0 / 0 % | 76 | 70 | 1,08 |
| Datenoffset zu groß (A3) | 0 / 100 % | 1100 | 1128 | 0,97 |

**Begründung der Unterschiede ab Faktor 1,5:**

- NuttX holt für jeden Rahmen einen Puffer und gibt ihn zurück. Einzeln gemessen: 131 ns. Das sind rund 60 % des Unterschieds bei „Prüfwert falsch“ und „Rahmen zu lang“, denn NuttX holt den Puffer vor der Prüfung.
- Bei GET kommen `malloc` und `free` dazu. Einzeln gemessen: 389 ns.
- Beim Senden bleibt der Unterschied bei 400 bis 435 ns, egal wie lang der Rahmen ist. Er hängt also am Rahmen, nicht an den Daten. Der Rest neben dem Puffer passt zu Warteschlange, Sperren und Semaphoren; einzeln gemessen ist er nicht.
- Der eigene Codec hat diese Verwaltung nicht. Der Vorsprung ist zum großen Teil weniger Funktionsumfang, nicht schnellerer Code.

**Pufferlage:** Im Probelauf war der eigene Pfad bei 1514 Byte Empfang 19 % langsamer. Nach dem Angleichen der Pufferlage ist er 8 % schneller. Die reine Kopie von 1526 Byte dauert je nach Lage rund 1000 oder 1320 ns.

**`-O1` mit ASan/UBSan:** keine Meldung in beiden Pfaden. eigen/NuttX: Steuer 0,09 bis 0,25, Senden 0,49 bis 0,72, Empfang 0,70 bis 1,01, Fehler 0,38 bis 0,97. Diese Zahlen messen vor allem die Prüfwerkzeuge und sind kein Leistungsvergleich. Beispiel: NuttX ruft bei SET `kmm_free(NULL)` auf. Das kostet mit ASan einzeln gemessen rund 21 µs, ohne ASan 28 ns.

### Was das für den STM32F412 bedeutet

Nichts Gemessenes. Der Cortex-M4 hat andere Befehlslaufzeiten, Flash-Wartezeiten und keinen L1-Cache im Kern. SDIO, Interrupts und Funk fehlen im Vergleich ganz. Der Host zeigt nur: Gegenüber NuttX gibt es keinen auffälligen Mehraufwand im Codec. Ob er auf dem Ziel schnell genug ist, zeigt erst eine Messung auf dem Board (Stufe 3).
