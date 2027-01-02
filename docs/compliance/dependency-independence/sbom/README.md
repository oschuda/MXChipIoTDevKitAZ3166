# SBOMs für Firmware 0.14.0

**Stand:** 2027-01-02, Quelltext-Commit `36f9f72`, `phase2.bin` mit SHA-256 `3241702583ed1e9c4a65a3064ee730b60876c60fa1a988aa079e3501abe5f86f` (122 200 Byte). Format: CycloneDX 1.5.

| Datei | Inhalt |
|---|---|
| `edgenode-source.cdx.json` | alle Dateien des Commits mit SHA-256, ohne diesen Ordner |
| `edgenode-build.cdx.json` | Baurechner, Pakete, Linker-Eingaben, Bauoptionen |
| `edgenode-runtime.cdx.json` | Anteile in `phase2.bin` mit Größe und Lizenz, dazu die externen Teile |
| `github-dependency-graph.json` | kein CycloneDX: von Hand gepflegte Kurzliste der Teile im Abbild und der Bauwerkzeuge. Der Workflow `.github/workflows/abhaengigkeiten-melden.yml` meldet sie bei jedem Push auf `main` an GitHub |
| `nachweise-0.14.0.json` | Eingabe für den Erzeuger: Beiträge aus der Linker-Map, Objekte, Pakete, Prüfsummen |

- **Geprüft** gegen das offizielle CycloneDX-Schema 1.5: kein Fehler, keine doppelten Kennungen, keine offenen Verweise.
- **Die Firmware des WLAN-Chips liegt nicht bei.** Beide Wege (Werksbestand 5.90.230.10, extern bezogene 5.90.230.24) stehen als externe, optionale Teile in der Laufzeit-SBOM.
- **Nicht aufgeführt:** Die Firmware nimmt aus Verträglichkeit mit älteren Einrichtungen noch eine dritte, ältere Chip-Firmware an, wenn sie schon auf dem Board liegt (`sys_blob.c`). Sie wird weder mitgeliefert noch angeboten (ADR-08 E3).

Neu erzeugen: `skripte/di01_nachweise.py` auf dem Baurechner, danach `skripte/di01_sbom.py`. Aufrufe stehen am Anfang der Dateien.
