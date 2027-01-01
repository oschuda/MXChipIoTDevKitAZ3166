# ADR-04: Keyword Spotting

**Status:** Vorschlag zur Freigabe · **Stand:** 2026-12-14

> **Stand 2027-01-01: nicht umgesetzt und zurückgestellt.** Mikrofon und Audio-Codec sind nicht in Betrieb.

## Kontext

Das ELL-Beispiel arbeitet mit englischen Keywords (Speech Commands, 30 Begriffe). Deutsche Befehle brauchen ein eigenes Modell.

**Berichtigt 2026-12-31:** Das folgende trifft nicht zu, das Mikrofon hängt analog am Codec NAU88C10 ([hardware.md](../hardware.md)). Ursprünglicher Text: Der Mikrofonpfad ist geklärt (REF-007): Digitalmikrofon MP34DT01 (PDM), ausgewertet über DFSDM1. Die Abtastrate wird im Treiber gewählt. 16 kHz ist unterstützt.

## Optionen

| Option | Vorteile | Nachteile |
|---|---|---|
| 1: ELL-Modell übernehmen | Vorhandene Pipeline | Englische Keywords. Nicht geeignet. |
| 2: Eigenes kleines Modell (z. B. DS-CNN auf MFCC, int8), auf PC trainiert, für den MCU konvertiert | Deutsche Keywords. Volle Kontrolle über Größe und Lizenz. | Datenerhebung nötig, Training nötig |
| 3: Vortrainiertes Modell aus fremder Quelle | Schneller Start | Sprache, Lizenz und Modellgröße unbekannt. Zusätzliche Prüfung nötig. |

## Empfehlung

**Option 2.** Die MFCC-Parameter aus dem ELL-Tutorial dienen als Startpunkt (REF-008):

| Parameter | ELL-Wert | Status |
|---|---|---|
| Abtastrate | 16 000 Hz | [BEWIESEN] als Tutorial-Wert |
| Fenster / Hop | 512 Samples (32 ms) | [BEWIESEN] als Tutorial-Wert |
| Fensterfunktion | Hamming | [BEWIESEN] als Tutorial-Wert |
| Mel-Bänder | 80 | [BEWIESEN] als Tutorial-Wert |
| FFT | 512 | [BEWIESEN] als Tutorial-Wert |
| Entscheidungsfenster | 40 Frames (1,28 s) | [BEWIESEN] als Tutorial-Wert |

## Vorläufige Ziele (Vorschlag, nicht gemessen)

| Größe | Vorschlag | Status |
|---|---|---|
| Modell im Flash | ≤ 200 KB | [UNBEKANNT] (Vorgabe) |
| Arbeitsspeicher für KWS | ≤ 40 KB | [UNBEKANNT] (Vorgabe) |
| Merkmalsfenster int8 | 3,2 KB (40 × 80 B) | [PLAUSIBEL] |

## Abtastrate: 8 kHz oder 16 kHz

- **16 kHz:** Tutorial-Standard, bessere Frequenzauflösung. Speicher für Rohblöcke 1 KB pro 32 ms.
- **8 kHz:** Halber Datenstrom, Fenster 2,56 s bei gleicher Merkmalsgröße. Für Schlüsselwörter oft ausreichend. [PLAUSIBEL]

Empfehlung: 16 kHz als Startwert. Der Vergleich mit 8 kHz ist Teil des Machbarkeitstests.

## Offener Prüfbedarf

- Datenerhebung: Sprecherzahl, Gegenbeispiele, Lizenz der Trainingsdaten.
- Modellarchitektur und Quantisierung auf dem PC prüfen. Ziel: Flash- und RAM-Werte vor Phase 5 messen.
- Common Voice (deutsch) als Negativdaten: Lizenz am Datensatz prüfen.

## Freigabefragen

1. Machbarkeitstest zunächst mit 1 bis 3 Sprechern, Erweiterung später (laut Freigabe). Passt das?
2. 16 kHz als Startwert, 8 kHz als Vergleich. Einverstanden?
