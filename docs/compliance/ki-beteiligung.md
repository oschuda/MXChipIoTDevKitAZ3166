# KI-Beteiligung am Code: Faktenlage (DI-02 F16)

**Stand:** 2026-12-17, Basis `f9e450c` · Das Dokument sammelt Fakten und trennt sie von der offenen Rechtsfrage. Es ist **keine Rechtsberatung** und trifft keine Entscheidung zur Schutzfähigkeit.

## 1. Gegenstand

DI-02 F16 fragt, welche Folgen die Mitwirkung eines KI-Assistenten für Schutzfähigkeit und Rechtekette des eigenen Codes hat. Dieses Dokument legt dar, was dazu im Repository belegt ist, was nicht, und welche Regel das Projekt gewählt hat.

## 2. Fakten aus der Git-Historie `[BEWIESEN]`

| Punkt | Wert |
|---|---|
| Commits im Repository | 44 (Stand `f9e450c`), Zeitraum der Commit-Daten 2026-12-15 bis 2026-12-17 |
| Commits mit KI-Mitautorenzeile (`Co-Authored-By`) | **43 von 44** |
| Commit ohne Zeile | `f9e450c` (die Lizenz-Umstellung) |
| Verteilung der Zeilen nach Modellname | 26 × Claude Opus 5.5, 13 × Claude Haiku 5.5, 4 × Claude Sonnet 5.5 |
| Autor aller Commits | der Projektinhaber (eine Identität) |
| Erster Commit | `d7bb94e` „Phase-2-Stand bis Abschnitt 2.37 …“. Die Historie beginnt **mitten in Phase 2**; wie der Stand davor entstand, steht nicht in Git `[UNBEKANNT]` |

Die Historie bleibt unverändert (ADR-08 E2). Die Trailer stehen in den Commit-Nachrichten und sind öffentlich einsehbar, soweit die Commits veröffentlicht sind.

## 3. Was die Projektdokumentation über die Aufgabenteilung sagt

| Bereich | Quelle im Repository | Aussage |
|---|---|---|
| Entscheidungen und Freigaben | `docs/adr/gate-entscheidungen.md`, `docs/adr/ADR-08-lizenzpruefung.md`, `docs/phase2-vorbereitung.md` | Entscheidungen (D1 bis D8, E1 bis E5) sind als Entscheidungen des Nutzers mit Datum eingetragen. Jeder Flash-, Restore- oder SWD-Zugriff am Board brauchte nach den Projektregeln eine **ausdrückliche Freigabe** des Nutzers (`tools/flash.sh`, `tools/restore-backup.sh`, `docs/adr/ADR-06-flashweg.md`) |
| Spezifikation und Architektur | `PROJEKTPLAN.md`, `docs/adr/ADR-01` bis `ADR-08` | ADRs und Plan tragen Entwurfs- und Entscheidungsvermerke. Eine Zuordnung, welche Passagen der Projektinhaber verfasst und welche der Assistent formuliert hat, steht **nicht** darin `[UNBEKANNT]` |
| Tests | `tests/host/`, `tests/board/`, `tests/host/gegenprobe_sys.py` | Es gibt Host-Tests mit Sanitizern, Gegenproben (74 eingebaute Fehler, alle erkannt) und Hardware-Teststufen. Wer sie schrieb, ist nicht je Datei vermerkt |
| Messungen am Board | `docs/evidenz.md` | Messwerte stehen mit Beschriftung `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`; einige Beobachtungen sind ausdrücklich als „Nutzermeldung, nicht vom Assistenten gemessen“ gekennzeichnet |
| Erklärung des Projektinhabers (ADR-08 E2) | `docs/adr/ADR-08-lizenzpruefung.md` | Teile des Codes wurden KI-gestützt erzeugt. **Architektur, Spezifikation, Review, Tests und Freigabe liegen beim Projektinhaber, Erik Denzler, Evolved Digital** |

Der Umfang einer zeilenweisen Durchsicht durch den Projektinhaber ist im Repository **nicht dokumentiert** `[UNBEKANNT]`. Die Erklärung in ADR-08 E2 ist eine Festlegung der Verantwortung, kein Nachweis über den Prüfumfang.

## 4. Regelung im Projekt

| Regel | Fundstelle |
|---|---|
| Lizenz des eigenen Codes: MIT, „AS IS“ (kein Gewährleistungs- und Haftungsversprechen) | `LICENSE`, ADR-08 E1 |
| Rechteinhaber: Erik Denzler, Evolved Digital, 2026 | `LICENSE`, ADR-08 E1 |
| Bestehende Commits behalten ihre Trailer, die Historie wird nicht umgeschrieben | ADR-08 E2 |
| Künftige Commits tragen **keine** KI-`Co-authored-by`-Zeile | ADR-08 E2 |
| KI-Beteiligung wird offen benannt | `README.md` (Abschnitt Lizenz), ADR-08 E2, dieses Dokument |
| Fremdcode (lwIP, ST-Treiber, SSD1306, Laufzeitteile) ist **nicht** KI-erzeugt, sondern unverändert übernommen (bis auf die dokumentierten Änderungen) und trägt eigene Lizenzen | `THIRD-PARTY-NOTICES` |

Die Entscheidung, künftig keine Trailer zu setzen, ändert **nichts** an den Tatsachen der Entstehung. Sie betrifft nur die Kennzeichnung in Commit-Nachrichten. Dieses Dokument und ADR-08 E2 halten die Beteiligung weiter offen fest.

## 5. Offene Punkte (außerhalb der technischen Dokumentation)

1. **Schutzfähigkeit** einzelner KI-erzeugter Teile: Ob und in welchem Umfang an solchen Teilen Urheberrechte entstehen und wem sie zustehen, ist eine **Rechtsfrage**. Sie bleibt hier unbeantwortet.
2. **Rechtekette** für die MIT-Lizenzierung: Ob der Projektinhaber alle Teile unter MIT lizenzieren darf (Rechte an Eingaben und Ausgaben, Nutzungsbedingungen des Anbieters des Assistenten), ist nicht geprüft.
3. **Entstehungsumstände** (Arbeitsverhältnis oder Auftrag, § 69b UrhG, DI-02 F15): nicht dokumentiert.
4. **Vorgeschichte vor dem ersten Commit:** nicht dokumentiert.
5. **Zuordnung je Datei oder Abschnitt** (menschlich, KI-gestützt, Fremdcode): nicht geführt. Fremdcode ist über `THIRD-PARTY-NOTICES` abgegrenzt, die übrigen Dateien sind es nicht.
6. **Prüfumfang:** Ob und wie der Projektinhaber den Code geprüft hat, ist nicht im Repository belegt.

Für die Punkte 1 bis 3 ist eine fachkundige Prüfung nötig, bevor der Code als rechtlich gesichert ausgeliefert oder als SDK vertrieben wird.
