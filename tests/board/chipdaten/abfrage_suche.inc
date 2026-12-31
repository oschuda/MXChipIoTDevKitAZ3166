/* diag.inc - Pruefstand fuer Stufe A2: Flash pruefen, Chip nur abfragen (Funk aus), einmal passiv suchen. Kein Join, schreibt keinen Flash. */
bcm_drv_t g_x;
void d_hex(const uint8_t *p, uint32_t n)
{
    char b[3] = {0, 0, 0};
    for (uint32_t i = 0; i < n; i++) { b[0] = "0123456789abcdef"[p[i] >> 4]; b[1] = "0123456789abcdef"[p[i] & 15]; port_puts(nullptr, b); }
}
void d_hash(const char *name, uint32_t a, uint32_t len)
{
    sys_sha256_t s; uint8_t d[32];
    const uint8_t *p = reinterpret_cast<const uint8_t *>(a);
    sys_sha256_begin(&s);
    for (uint32_t i = 0; i < len; i += 4096u) { board::watchdog_kick(); sys_sha256_add(&s, p + i, len - i < 4096u ? len - i : 4096u); }
    sys_sha256_end(&s, d);
    port_puts(nullptr, "D hash "); port_puts(nullptr, name); port_puts(nullptr, " "); d_hex(d, 32u); port_puts(nullptr, "\r\n");
}
void d_nr(const char *n, uint32_t v) { port_u32(port_puts, nullptr, n, v); }
void d_drive(uint32_t limit)
{
    const uint32_t t0 = board::millis();
    while (g_x.state != BCM_ST_READY && g_x.state != BCM_ST_FAILED && g_x.state != BCM_ST_LOCKED && board::millis() - t0 < limit) {
        board::watchdog_kick(); bcm_drv_step(&g_x, board::millis());
    }
    d_nr(" ms ", board::millis() - t0); port_puts(nullptr, " Zustand "); d_nr("", g_x.state);
    d_nr(" Fehler ", g_x.err); d_nr(" Schritt ", g_x.fail_step); d_nr(" Antwort ", g_x.ans_step); d_nr(" Status ", g_x.ans_status); d_nr(" Wert ", g_x.ans_value);
    d_nr(" Wiederholt ", g_x.resends); d_nr(" unlesbar ", g_x.rx_bad); d_nr(" SDIO-Fehler ", g_sdio.errors); port_puts(nullptr, "\r\n");
}
void d_off() { (void)g_bus.power(g_bus.ctx, 0); const uint32_t t = board::millis(); while (board::millis() - t < 300u) board::watchdog_kick(); }
[[noreturn]] void diag_run(const cfg_flash_t *flash)
{
    for (;;) {
        const uint8_t *fw = nullptr, *nv = nullptr; uint32_t fl = 0, nl = 0;
        bcm_config_t c = {};
        port_puts(nullptr, "\r\nD BEGINN\r\n");
        d_hash("sektor5", 0x08020000u, 0x20000u); d_hash("chip67", 0x08040000u, 0x40000u);
        d_hash("sektor8", 0x08080000u, 0x20000u); d_hash("sektor9", 0x080A0000u, 0x20000u); d_hash("kalib", 0x080942AAu, 1066u);
        const uint32_t t = board::millis();
        const int e = port_blob(nullptr, &fw, &fl, &nv, &nl);
        d_nr("D chipdaten Ergebnis ", static_cast<uint32_t>(e)); d_nr(" Firmware ", fl); d_nr(" Kalibrierdaten ", nl);
        d_nr(" Adresse ", static_cast<uint32_t>(reinterpret_cast<uintptr_t>(nv))); d_nr(" ms ", board::millis() - t); port_puts(nullptr, "\r\n");
        if (e == 0) {
            c.fw = fw; c.fw_len = fl; c.nvram = nv; c.nvram_len = nl; c.verify = 1u; c.probe = 1u;
            memset(&g_x, 0, sizeof g_x);
            int rc = bcm_drv_init(&g_x, &g_bus, &c);
            d_nr("D abfrage init ", static_cast<uint32_t>(rc)); d_drive(20000u); d_off();
            if (g_x.state == BCM_ST_READY) {
                for (char *p = g_x.version; *p != '\0'; p++) if (*p < ' ' || *p > '~') *p = ' ';
                port_puts(nullptr, "D version "); port_puts(nullptr, g_x.version); port_puts(nullptr, "\r\nD hersteller "); d_hex(g_x.mac, 3u); d_nr(" Funk ", g_x.radio_up); port_puts(nullptr, "\r\n");
#if DIAG_SCAN
                edge_config_t k;
                if (cfg_load(flash, &k) == CFG_OK && cfg_check(&k) == CFG_OK) {
                    c.probe = 0u; c.scan_only = 1u; memcpy(c.country, k.country, 3u); c.tx_dbm = k.tx_dbm;
                    cfg_wipe(&k, static_cast<uint32_t>(sizeof k));
                    memset(&g_x, 0, sizeof g_x); memset(g_chans, 0, sizeof g_chans);
                    rc = bcm_drv_init(&g_x, &g_bus, &c);
                    port_puts(nullptr, "D suche Land "); port_puts(nullptr, c.country); d_nr(" Grenze Viertel-dBm ", g_x.tx_qdbm); d_nr(" init ", static_cast<uint32_t>(rc)); d_drive(25000u); d_off();
                    d_nr("D funk vor UP ", g_chans[17]); d_nr(" suche beendet ", g_x.scan_run == 3u); d_nr(" Status ", g_x.scan_status); port_puts(nullptr, "\r\n");
                    d_nr("D kanalliste Status ", g_chans[16]); d_nr(" Anzahl ", g_chans[0]); port_puts(nullptr, ":");
                    for (uint32_t i = 1; i <= g_chans[0] && i < 16u; i++) d_nr(" ", g_chans[i]);
                    port_puts(nullptr, "\r\n");
                    for (uint32_t i = 0; i < 15u; i++) if (g_x.scan_n[i] != 0u) { d_nr("D kanal ", i); d_nr(" Meldungen ", g_x.scan_n[i]); d_nr(" minus dBm ", static_cast<uint32_t>(-g_x.scan_rssi[i])); port_puts(nullptr, "\r\n"); }
                } else { port_puts(nullptr, "D keine gueltige Konfiguration\r\n"); }
#else
                (void)flash;
#endif
            }
        }
        port_puts(nullptr, "D ENDE\r\n");
        const uint32_t w = board::millis();
        while (board::millis() - w < 20000u) board::watchdog_kick();
    }
}
