# SBOMs für Firmware 0.13.0 (Stufe C)

**Stand:** 2026-12-31, Quelltext-Commit `c7d62be`, `phase2.bin` mit SHA-256 `cd5bb5fc8936fd0a43fa79b2f7c8769337bae214788d6fc666e09ae694dbd0af` (121 812 Byte). Format: CycloneDX 1.5.

| Datei | Inhalt |
|---|---|
| `edgenode-source.cdx.json` | alle Dateien des Commits mit SHA-256, ohne diesen Ordner |
| `edgenode-build.cdx.json` | Baurechner, Pakete, Linker-Eingaben, Bauoptionen |
| `edgenode-runtime.cdx.json` | Anteile in `phase2.bin` mit Größe und Lizenz, dazu die externen Teile |
| `github-dependency-graph.json` | kein CycloneDX: von Hand gepflegte Kurzliste der Teile im Abbild und der Bauwerkzeuge. Der Workflow `.github/workflows/abhaengigkeiten-melden.yml` meldet sie bei jedem Push auf `main` an GitHub |
| `nachweise-0.13.0.json` | Eingabe für den Erzeuger: Beiträge aus der Linker-Map, Objekte, Pakete, Prüfsummen |

- **Geprüft** gegen das offizielle CycloneDX-Schema 1.5: kein Fehler, keine doppelten Kennungen, keine offenen Verweise.
- **Die Firmware des WLAN-Chips liegt nicht bei.** Beide Wege (Werksbestand 5.90.230.10, extern bezogene 5.90.230.24) stehen als externe, optionale Teile in der Laufzeit-SBOM.
- **Nicht aufgeführt:** Die Firmware nimmt aus Verträglichkeit mit älteren Einrichtungen noch eine dritte, ältere Chip-Firmware an, wenn sie schon auf dem Board liegt (`sys_blob.c`). Sie wird weder mitgeliefert noch angeboten (ADR-08 E3).

Neu erzeugen: `skripte/di01_nachweise.py` auf dem Baurechner, danach `skripte/di01_sbom.py`. Aufrufe stehen am Anfang der Dateien.
