/*
 * fw_start.h - gemeinsam fuer schritt_c.c und schritt_d.c: NVRAM, Start und Zustand der Chip-Firmware.
 * Erwartet NV_LEN und g_nv vom einbindenden Programm, dazu fw_ram.h.
 */
#ifndef FW_START_H
#define FW_START_H

#define NV_SIZE   ((NV_LEN + 63u) & ~63u)
#define NV_ADDR   (CHIP_RAM - 4u - NV_SIZE)
#define NV_TOKEN  (~(NV_SIZE / 4u) << 16 | NV_SIZE / 4u)
#define FRAME_MAX 1534u
#define INTSTATUS 0x18002020u

/* --- NVRAM --- */

static uint32_t nv_word(uint32_t i)             /* Wort i des NVRAM, hinter dem Ende Nullen */
{
    const uint8_t *p = (const uint8_t *)g_nv;
    uint32_t       v = 0, k;

    for (k = 0; k < 4u; k++) if (4u * i + k < NV_LEN) v |= (uint32_t)p[4u * i + k] << (8u * k);
    return v;
}
static int nvram(void)
{
    uint32_t o, n, i, v, w, rc, bad = 0;

    for (w = 1; w < 2u; w--) {                  /* erst schreiben (1), dann zuruecklesen (0) */
        for (o = 0; o < NV_SIZE; o += n) {
            n = piece(NV_SIZE - o, 1024u);
            for (i = 0; i < n / 4u; i++) { v = nv_word(o / 4u + i); if (w) g_a[i] = v; else g_b[i] = ~v; }
            rc = window(NV_ADDR + o);
            if (!rc) rc = cmd53((int)w, 1u, (NV_ADDR + o) & 0x7FFFu, w ? g_a : g_b, n, 1, 0);
            if (rc) return report(w ? "NVRAM schreiben" : "NVRAM lesen", NV_ADDR + o, o / 1024u + 1u, rc);
            for (i = 0; !w && i < n / 4u; i++) bad += g_b[i] != nv_word(o / 4u + i);
        }
    }
    rc = sb_wr(CHIP_RAM - 4u, NV_TOKEN);
    if (!rc) rc = sb_rd(CHIP_RAM - 4u, &v);
    if (rc) return report("Laengenwort", CHIP_RAM - 4u, 0u, rc);
    kx("  NVRAM ab ", NV_ADDR, 5); kv(", Byte ", NV_SIZE); kv(", falsche Worte ", bad); kx(", Laengenwort ", v, 8); nl();
    return bad == 0u && v == NV_TOKEN;
}

/* --- Start --- */

/* Wie OP_CORE_UP im Treiber: nur Takt- und Resetbit zaehlen, weitere Bits darf die Firmware setzen. */
static int arm_runs(const char *n)
{
    uint32_t v[3] = { 0, 0, 0 }, rc;

    rc = sb_rd(ARM_CORE + 0x408u, &v[0]);
    if (!rc) rc = sb_rd(ARM_CORE + 0x800u, &v[1]);
    if (!rc) rc = sb_rd(RAM_CORE + 0x800u, &v[2]);
    ps("  Kerne "); ps(n); kx(": rc=", rc, 8); kx(" ARM IOCTL=", v[0], 8); kx(" RESET=", v[1], 8); kx(" RAM RESET=", v[2], 8); nl();
    return rc == 0u && (v[0] & 3u) == 1u && !(v[1] & 1u) && !(v[2] & 1u);
}

/* Wartet auf ein Bit. Anders als bei wait_bit() ist schon ein einzelner Busfehler ein Fehler. */
static int wait_flag(const char *n, uint32_t fn, uint32_t addr, uint32_t mask, uint32_t limit_us)
{
    uint32_t t = CYCCNT, v = 0, rc, us;

    do {
        rc = cmd52(0, fn, addr, 0, &v);
        us = us_since(t);
        if (rc == 0u && !(v & mask)) wait_us(100);
    } while (rc == 0u && !(v & mask) && us < limit_us);
    ps("  "); ps(n); kx(": rc=", rc, 8); kx(" Wert=", v, 2); kv(" us=", us); nl();
    return rc == 0u && (v & mask) != 0u;
}

/* Nur Anzeige: Die Firmware ersetzt das Laengenwort am RAM-Ende durch eine Adresse. Dort stehen Statusbits. */
static void show_state(void)
{
    uint32_t a = 0, f = 0, st = 0, rc;

    rc = sb_rd(CHIP_RAM - 4u, &a);
    if (!rc) rc = sb_rd(INTSTATUS, &st);
    kx("  Zustand: rc=", rc, 8); kx(" RAM-Ende=", a, 8); kx(" INTSTATUS=", st, 8); nl();
    if (rc || a == NV_TOKEN || a == 0u || (a & 3u) || a >= CHIP_RAM - 4u) { ps("  HINWEIS keine Statusadresse der Firmware\r\n"); return; }
    rc = sb_rd(a, &f);
    kx("  HINWEIS Firmware-Status: rc=", rc, 8); kx(" Wert=", f, 8);
    ps(!rc && (f & 0x600u) ? " ABSTURZ GEMELDET" : " kein Absturz gemeldet"); nl();
}

/* Wartet hoechstens 1 s auf den ersten Rahmen. Nur Kopfdaten ausgeben. 0 = Busfehler oder ungueltiger Rahmen. */
static int first_frame(void)
{
    const uint8_t *h = (const uint8_t *)g_b;
    uint32_t       t = CYCCNT, st, mail, rc, n, m, len;

    do {
        rc = sb_rd(INTSTATUS, &st);
        if (!rc && st) rc = sb_wr(INTSTATUS, st);
        if (!rc && (st & 0x80u)) {
            rc = sb_rd(0x1800204Cu, &mail);
            if (!rc) rc = sb_wr(0x18002040u, 2u);
            kx("  MELDUNG der Firmware: INTSTATUS=", st, 8); kx(" Daten=", mail, 8); nl();
        }
        if (rc) return report("Lesen der Meldung", INTSTATUS & 0xFFFFFu, 0u, rc);
        rc = cmd53(0, 2u, 0u, g_b, 4u, 0, 0);
        if (rc) return report("Lesen von Funktion 2", 0u, 1u, rc);
        n = (uint32_t)h[0] | (uint32_t)h[1] << 8;
        m = (uint32_t)h[2] | (uint32_t)h[3] << 8;
        if (n | m) {
            if ((n ^ m) != 0xFFFFu || n < 12u || n > FRAME_MAX) { kx("  Rahmenkopf ungueltig: ", n, 4); kx(" / ", m, 4); nl(); return 0; }
            for (len = 4u; len < n - 4u && len < 64u; len <<= 1) { }
            if (n - 4u > 64u) len = (n - 4u + 63u) & ~63u;
            rc = cmd53(0, 2u, 0u, g_b + 1, len, len >= 64u, 0);
            if (rc) return report("Lesen von Funktion 2", 0u, 2u, rc);
            kv("  ERSTER RAHMEN: us=", us_since(t)); kv(" Laenge=", n); kv(" Nummer=", h[4]); kv(" Kanal=", h[5] & 15u);
            kv(" Guthaben bis ", h[9]); nl();
            return 1;
        }
        wait_us(10000);
    } while (us_since(t) < 1000000u);
    ps("  KEIN RAHMEN innerhalb von 1 s\r\n");
    return 1;
}

#endif
