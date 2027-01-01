# tests/

Stand 2027-01-01.

| Ordner | Inhalt |
|---|---|
| [host/](host/README.md) | Tests auf dem Rechner: Logik, Protokolle, Treiber gegen simulierten Chip und simuliertes Netz, Hardwareschichten gegen ein Registermodell |
| `board/` | Prüfprogramme für das Board und ihre Protokolle. Jeder Lauf braucht eine eigene Freigabe |
| [measure/](measure/README.md) | Stubs für frühere Größenmessungen |

Die Abnahmeprüfung für Modbus am laufenden Board ist `tools/modbus_probe.py`. Ergebnisse vom Board stehen in [docs/modbus.md](../docs/modbus.md) und im [Evidenzregister](../docs/evidenz.md).

**Ein Test auf dem Rechner gilt nicht als Nachweis für Hardwarefunktion.**
