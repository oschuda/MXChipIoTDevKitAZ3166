# Phase 1: Firmware-Grundgerüst (Status)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Beschrieben ist das Grundgerüst vor Sensoren und Netz. Heutiger Stand: [README](../README.md) und [Evidenzregister](evidenz.md). Der Text bleibt als Nachweis unverändert.

**Stand:** 2026-12-14, nach adversarialem Review und Korrekturlauf
**Status:** **Abgenommen 2026-12-15 (Nutzerentscheidung).** E-071 gilt nach dem geänderten Kriterium (Option b) als bestanden. Das ursprüngliche Kriterium (Startzeile und POR-Bit) bleibt nicht erfüllt. Der Zeitbezug des Neustarts ist offen (siehe E-071). IWDG-Test bestanden (E-067). Remote-USB-Reset (E-069) lieferte einen Pin-Reset mit Konsolenlog des Release-Abbilds, aber keinen Kaltstart. Es fehlt weiterhin der echte Kaltstart (POR/BOR).

## 1. Stand je Kriterium

| Teil | Status | Nachweis |
|---|---|---|
| Build auf dem Pi, reproduzierbar | erfüllt | E-063 |
| Start, Log, Reset-Ursache am Board | erfüllt (Testabbild des korrigierten Stands) | E-067 |
| IWDG-Reset nach Timeout | **erfüllt** | E-067 |
| Kaltstart (Strom aus/ein) | **nach geändertem Kriterium erfüllt** (E-071, Nutzerentscheidung 2026-12-15). Ursprüngliches Kriterium (POR-Bit und Startzeile) nicht erfüllt. | bisher nur Debugger-, Watchdog- und Pin-Resets. USB-Reset (E-069) und Power-Cycle Port 3 (E-070) ergaben jeweils `reset=0x04000000` (nur PIN), also kein POR/BOR |
| Konsolenlog Release `736c657a…` | **teilweise** (Neustart-Mitschnitt, Startzeile fehlt) | E-069: `alive … reset=0x04000000`, Startzeile nicht erfasst |
| Fault-Ausgabe | gebaut, nie ausgelöst | E-063 |

## 2. Abbilder

| Abbild | Größe | SHA-256 | Stand |
|---|---|---|---|
| Release | 3160 B | `736c657a19cb59112a44a8b4fd94cfe7881136890afe891e3ff08e54cd297ea6` | **auf dem Board** (E-068), Verify OK; Konsolenmitschnitt nach remote USB-Reset in E-069 |
| IWDG-Test | 3768 B | `5d5ed52a952eb8098400a2efc845b4751481f77045bfd12f468c6a143ccfa10f` | getestet (E-067) |
| Alter Release | 2800 B | `cef57ffc156bf7e692b4b6a74419babe1854f717ae76fe380d8f1248a987b76b` | `backup/release-cef57ffc.bin` |

## 3. Nächster Schritt (braucht Freigabe)

**Kaltstart:** USB des Boards trennen und wieder verbinden, dann `/dev/ttyACM0` lesen. Die Startzeile ist dann schon gesendet; die `alive`-Zeilen tragen `reset=0x…` (erwartet POR-, BOR- und PIN-Bits, ohne SOFT und IWDG).

**E-071 (Nutzerentscheidung 2026-12-15: Option b, nach neuem Kriterium bestanden; Details in `docs/evidenz.md`):** Der AZ3166 wurde vor Ort stromlos gemacht und wieder angesteckt. Der rein lesende Mitschnitt (`backup/console-coldboot-E071.raw`) zeigt 40 `alive`-Zeilen mit `reset=0x04000000`, also nur PIN, kein POR. Die Startzeile fehlt, der Neustart lag ca. 45 s vor der Lesung. Der Kaltstart ist damit **nicht nachgewiesen**. Die Versorgung des Boards ist vor einem neuen Versuch zu klären (zweite Buchse oder zweites USB, Stromlos-Dauer). Versuch 2 mit 30 s Stromlos-Pause (E-071) brachte dasselbe Bild: nur PIN, kein POR, keine Startzeile. Die Methode „Abstecken, Anstecken, lesen“ über den USB-Port kann das Kriterium nicht erfüllen, weil der Port erst nach dem Boot erscheint. Offene Optionen, zu entscheiden: (a) Versorgungspfad des Boards und Spannung an einer Messstelle mit Messgerät prüfen (Physik-Befund, `[UNBEKANNT]`), (b) Kriterium neu formulieren, wenn ein Netzausfall technisch nicht zu erzeugen ist, (c) anderen Zugang zur Startzeile suchen. Eine offene Konsole übersteht den Stromverlust nicht, weil der Port beim Abstecken verschwindet. Das Release-Abbild `736c657a…` bleibt unverändert auf dem Board. `<dienst-A>` und `<dienst-B>` werden nicht angefasst. Die Entscheidungsvorlage für die Gate-Punkte liegt in `docs/adr/gate-entscheidungen.md`.

**Remote-Versuche:** Ein USB-Reset (E-069) und ein Power-Cycle nur für Port 3 des Hubs `1-1.1` (E-070) haben das Board jeweils neu gestartet, aber nur mit PIN-Bit (`0x04000000`). Ein POR-Bit fehlt in beiden Fällen. Ein Kaltstart ist damit remote über diesen Port nicht nachgewiesen. Vermutlich wird die Versorgung des Boards nicht über `1-1.1.3` geführt oder nicht lange genug unterbrochen [UNBEKANNT]. Der nächste Schritt ist deshalb physisch: prüfen, über welchen Anschluss das Board Strom bekommt, und dort einmal Strom aus und ein.

## 4. Gate für Phase 2

Stand 2026-12-15 (Nutzerentscheidung): E-071 nach geändertem Kriterium erfüllt, E-065 bis Projektabschluss zurückgestellt, Gate-Bedingung bestätigt. Phase 2 freigegeben. Vor jeder Firmware-Änderung am Board wird D8 (ST-Treiber-Lizenzen) geprüft und das Speicherbudget (115,2 KB) gegen die Messung gehalten.

## 5. Offene Punkte

- Passwort `<host-user>` wechseln, SSH-Schlüssel (E-065).
- Funktion von `<dienst-A>` und `<dienst-B>` nach dem Neustart prüfen (E-060).
- Backup: zweite Kopie, Rechte einschränken (M9).
- BOR ist aus (`BOR_LEV`=11, G6). Änderung wäre ein Option-Byte-Schreibzugriff, nicht geplant.
- 16-KB-Grenze (Sektor 0) wird in Phase 2 voraussichtlich überschritten (G5).
- Ungeprüft: LSI-Toleranz (DS11139), obere 128 KB SRAM, Errata ES0305.

## 6. Code

| Datei | Zweck |
|---|---|
| `firmware/platform/stm32f412rg/startup.c` | Vektortabelle (113), FPU-Freigabe, Reset-Handler, Fault-Trampolin |
| `.../fault.cpp` | Ausgabe von CFSR, HFSR, PC, LR |
| `.../reset_watchdog.cpp` | Reset-Ursache, IWDG |
| `.../system_clock.cpp`, `uart_backend.cpp`, `regs.h`, `board.h`, Linker | Takt, Konsole, Register, Schnittstelle, Speicherkarte |
| `firmware/core/log.*`, `app/main.cpp` | Logging, Anwendung |
| `tools/build.sh [release|debug|iwdg-test]` | Build mit `-j2` |
| `tools/flash.sh`, `restore-backup.sh`, `probe-readonly.sh`, `lib-board-checks.sh` | Board-Zugriff mit Prüfungen |

Der Verlauf steht in `docs/evidenz.md` (E-032 bis E-070) und `docs/adr/ADR-06-flashweg.md`.
