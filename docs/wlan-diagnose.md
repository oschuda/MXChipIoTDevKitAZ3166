# Diagnose der WLAN-Verbindung

Ab Firmware 0.5.1. `status` zeigt zwei Zeilen, und das Board schreibt sie bei jedem Abbruch auch von selbst auf die Konsole:

```
WLAN: Ausfaelle gesamt 2 Grund 11 Schritt 38 Zustand 5 Abmeldungen 1 Ereignis 6 Status 0 Grund 7 Nachfragen 3 wiederholt 0 verworfen 0
SDIO: Fehler gesamt 12 Suche 0 zuletzt lesen Funktion 2 Adresse 0 Laenge 64 Code 2
```

Die Zähler beginnen nach dem Speichern der Konfiguration neu, die der SDIO-Zeile erst nach einem Neustart.

| Angabe | Bedeutung |
|---|---|
| Ausfaelle gesamt | So oft hat der Treiber den WLAN-Chip aufgegeben und neu gestartet. In der Zeile `Treiber:` steht dagegen nur die Zahl seit dem letzten stabilen Betrieb |
| Grund (erster) | `bcm_err_t` in `bcm_drv.h`: 1 Busfehler, 11 Chip antwortet nicht auf einen Befehl, 12 Chip lehnt ab, 13 unlesbare Rahmen |
| Schritt | laufender oder zuletzt beantworteter Befehl, Nummer aus der Aufzählung `C_NONE…` in `bcm_drv.c`, 38 = Nachfrage bei stiller Verbindung |
| Zustand | `bcm_state_t` vor dem Ausfall: 1 Start, 2 Einstellungen, 3 bereit, 4 Anmeldung, 5 verbunden |
| Abmeldungen | So oft endete eine stehende Verbindung durch eine Meldung des Chips, der Chip selbst lief weiter |
| Ereignis, Status, Grund | diese Meldung: 5/6 Deauth, 11/12 Disassoc, 16 Link, 46 Schlüssel. Bei Deauth und Disassoc ist „Grund“ der Code nach IEEE 802.11 |
| Nachfragen | So oft hat der Treiber bei stiller Verbindung oder fehlendem Sendeguthaben geprüft, ob der Chip noch antwortet |
| wiederholt, verworfen | erneut gesendete Befehle, unlesbare Rahmen |
| SDIO zuletzt | erster Fehler der letzten Fehlerfolge |
| Code | 1 Prüfsumme Befehl, 2 Prüfsumme Daten, 4 keine Antwort auf Befehl, 8 Frist Daten, 16 Sendepuffer leer, 32 Empfangspuffer voll, ab 16 777 216 Fehlerantwort des Chips, ab 33 554 432 DMA, ab 2 147 483 648 eigene Frist |
