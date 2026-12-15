/* sdio_card.h - Register, Fenster, Kernsteuerung und Anlauf des BCM43362. Braucht cmd52() und cmd53(). */
#ifndef SDIO_CARD_H
#define SDIO_CARD_H

static uint32_t wait_bit(uint32_t fn, uint32_t addr, uint32_t mask, uint32_t limit_us, uint32_t *us)
{
    uint32_t t = CYCCNT, v;

    for (;;) {
        if (cmd52(0, fn, addr, 0, &v) == 0u && (v & mask)) { *us = us_since(t); return 0u; }
        if (us_since(t) > limit_us) { *us = us_since(t); return E_SOFT; }
    }
}
static uint32_t window(uint32_t a)
{
    uint32_t rc = cmd52(1, 1u, 0x1000Au, (a >> 8) & 0x80u, 0);

    if (!rc) rc = cmd52(1, 1u, 0x1000Bu, (a >> 16) & 0xFFu, 0);
    if (!rc) rc = cmd52(1, 1u, 0x1000Cu, (a >> 24) & 0xFFu, 0);
    return rc;
}
static uint32_t sb_rd(uint32_t a, uint32_t *v)
{
    uint32_t rc = window(a);

    *v = 0xDEADBEEFu;
    return rc ? rc : cmd53(0, 1u, (a & 0x7FFFu) | 0x8000u, v, 4u, 0, 0);
}
static uint32_t sb_wr(uint32_t a, uint32_t v)
{
    uint32_t rc = window(a);

    return rc ? rc : cmd53(1, 1u, (a & 0x7FFFu) | 0x8000u, &v, 4u, 0, 0);
}
static uint32_t core_stop(uint32_t c)           /* gleicher Ablauf wie k_boot in bcm_drv.c */
{
    uint32_t v, rc = sb_rd(c + 0x800u, &v);

    if (!rc && !(v & 1u)) {
        wait_us(10000);
        rc = sb_wr(c + 0x408u, 3u);
        if (!rc) rc = sb_wr(c + 0x800u, 1u);
        wait_us(1000);
    }
    if (!rc) rc = sb_wr(c + 0x408u, 3u);
    wait_us(1000);
    return rc;
}
static uint32_t core_start(uint32_t c)
{
    uint32_t rc = core_stop(c);

    if (!rc) rc = sb_wr(c + 0x800u, 0u);
    wait_us(1000);
    if (!rc) rc = sb_wr(c + 0x408u, 1u);
    wait_us(1000);
    return rc;
}

/* Reset ueber PA9, Kartensuche, Funktion 1, ALP-Takt, Kennung. stage: letzter Schritt. */
static uint32_t bring_up(int verbose, uint32_t *id, uint32_t *stage, uint32_t *total_us)
{
    uint32_t t, rc, ms, tries, us = 0;

    chip_reset(1);
    wait_us(10000);
    clk(DIV_400K, 0);
    chip_reset(0);
    t = CYCCNT;
    *stage = 1; rc = enumerate(1000u, &ms, &tries);
    if (verbose) {
        kx("  Kartensuche rc=", rc, 8); kv(" ms=", ms); kv(" Versuche=", tries); kx(" OCR=", g_ocr, 8);
        kx(" RCA=", g_rca >> 16, 4); nl();
    }
    if (rc) return rc;
    *stage = 2; rc = cmd52(1, 0u, 0x110u, 64u, 0); if (!rc) rc = cmd52(1, 0u, 0x111u, 0u, 0);
    if (rc) return rc;
    *stage = 3; rc = cmd52(1, 0u, 0x02u, 2u, 0); if (!rc) rc = wait_bit(0u, 0x03u, 2u, 1000000u, &us);
    if (verbose) { kx("  Funktion 1 rc=", rc, 8); kv(" us=", us); nl(); }
    if (rc) return rc;
    *stage = 4; rc = cmd52(1, 1u, 0x1000Eu, 0x29u, 0); if (!rc) rc = wait_bit(1u, 0x1000Eu, 0x40u, 100000u, &us);
    if (verbose) { kx("  ALP-Takt rc=", rc, 8); kv(" us=", us); kx(" CSR=", rd1(1u, 0x1000Eu), 2); nl(); }
    if (rc) return rc;
    *stage = 5; rc = sb_rd(0x18000000u, id);
    *total_us = us_since(t);
    return rc;
}

#endif
