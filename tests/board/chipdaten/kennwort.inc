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
uint32_t d_join(const char *ssid, const char *psk, uint32_t limit)
{
    const uint32_t t0 = board::millis();
    const int a = bcm_drv_join(&g_x, ssid, psk);
    while (a == 0 && bcm_drv_join_status(&g_x) == 1 && board::millis() - t0 < limit) { board::watchdog_kick(); bcm_drv_step(&g_x, board::millis()); }
    d_nr(" angenommen ", a == 0); d_nr(" verbunden ", bcm_drv_join_status(&g_x) == 0); d_nr(" Grund ", g_x.join_err); d_nr(" Ausfaelle ", g_x.fail_total);
    d_nr(" ms ", board::millis() - t0); port_puts(nullptr, "\r\n");
    return 0u;
}
[[noreturn]] void diag_run(const cfg_flash_t *flash)
{
    const uint8_t *fw = nullptr, *nv = nullptr; uint32_t fl = 0, nl = 0;
    static edge_config_t k;
    port_puts(nullptr, "\r\nD BEGINN\r\n");
    if (port_blob(nullptr, &fw, &fl, &nv, &nl) == 0 && cfg_load(flash, &k) == CFG_OK && cfg_check(&k) == CFG_OK) {
        bcm_config_t c = {};
        c.fw = fw; c.fw_len = fl; c.nvram = nv; c.nvram_len = nl; c.verify = 1u; c.net = 1u; memcpy(c.country, k.country, 3u); c.tx_dbm = k.tx_dbm;
        if (bcm_drv_init(&g_x, &g_bus, &c) == 0) {
            for (uint32_t i = 0; i < 3u; i++) {
                d_nr("D falsch ", i); d_join(k.ssid, "absichtlich-falsch-1", 25000u);
                d_nr("D richtig ", i); d_join(k.ssid, k.psk, 25000u);
            }
            bcm_drv_leave(&g_x);
            const uint32_t t = board::millis(); while (board::millis() - t < 500u) { board::watchdog_kick(); bcm_drv_step(&g_x, board::millis()); }
            d_off();
        }
        d_nr("D Firmware ", fl); d_nr(" SDIO-Fehler ", g_sdio.errors); port_puts(nullptr, "\r\n");
    }
    cfg_wipe(&k, static_cast<uint32_t>(sizeof k));
    port_puts(nullptr, "D ENDE\r\n");
    for (;;) board::watchdog_kick();
}
