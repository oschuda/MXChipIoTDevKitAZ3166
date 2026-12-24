# Eigene MAC-Adresse je Board

Ab Firmware 0.4.0 lässt sich jedem Board eine eigene MAC-Adresse für den WLAN-Chip geben. Das ist für Serien nötig: Zwei Boards mit derselben Adresse stören sich im WLAN. Ohne Angabe behält der Chip seine eigene Adresse (Verhalten wie bisher).

## Format der Projektadressen

`02:ED:00:II:II:II`, mit `II:II:II` als laufendem Index (24 Bit): `02:ED:00:00:00:01`, `…:02`, … `…:FF`, `02:ED:00:00:01:00`. Das erste Byte `02` heißt „lokal vergeben, Einzeladresse“. Jede andere Adresse mit **geradem** ersten Byte ist erlaubt; abgelehnt werden Gruppenadressen (erstes Byte ungerade, auch `FF:…`) und `00:00:00:00:00:00`. MXFlash schlägt den nächsten freien Index vor ([MXFlash](../README.md) im eigenen Repository).

## Bedienung

Konsole: `mac 02:ED:00:00:00:01` (auch mit `-`, Groß- oder Kleinschreibung), `mac chip` (zurück auf die Adresse des Chips), dann `speichern`. `zeigen` nennt `MAC: <Adresse>` oder `MAC: Chip`. `version` führt die Funktion als `mac` auf.

## Datensatz

Ohne MAC-Adresse bleibt der Datensatz **Fassung 2, 316 Byte**, bytegleich wie bisher und von älterer Firmware lesbar. Mit MAC-Adresse entsteht **Fassung 3, 324 Byte**: Byte 316 bis 321 die Adresse, 322 und 323 null; die Prüfsumme deckt alles ab. Fassung 3 mit Nulladresse, mit Gruppenbit oder mit Rest in 322/323 ist ungültig. Firmware vor 0.4.0 liest Fassung 3 nicht (Rückfallrisiko wie bei den Optionsbits: Board neu einrichten oder `mac chip` und neu speichern vor dem Zurückspielen). Beide Kopien (Sektor 10/11) fassen 324 Byte ohne Änderung; die Schreibroutine für das Board nimmt jetzt bis 81 Worte (324 Byte).

## Ablauf im Treiber

Nach den Grundeinstellungen und **vor** dem Einschalten des Funks: `cur_etheraddr` setzen, zurücklesen und vergleichen; stimmt es nicht, gilt das als Fehler `BCM_ERR_MAC` und der Start scheitert (kein Funk mit falscher Adresse). Nach dem Start prüft der Netzbetrieb die gemeldete Adresse noch einmal gegen die verlangte.

## Grenzen `[UNBEKANNT]`

- **Am Chip nicht geprüft.** Ob der BCM43362 das Setzen von `cur_etheraddr` vor `UP` annimmt, ist nur gegen den Simulator (`tests/host/chip_sim`) belegt. Lehnt der echte Chip es ab, startet das Netz nicht; Abhilfe: `mac chip`, `speichern`.
- Das Setzen ändert die Adresse im laufenden Chip, nicht im NVRAM. Ein Eintrag `macaddr` im NVRAM-Abbild (siehe `docs/compliance/nvram-gruppe-a-eingaben.md`) bleibt unabhängig davon möglich; der Konfigurationssatz hat Vorrang, weil er später gesetzt wird.
- Eindeutigkeit prüft die Firmware nicht; sie liegt beim Werkzeug (MXFlash führt einen Verlauf).
