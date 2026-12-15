/* ablauf.h - gemeinsam fuer schritt_a.c und schritt_b.c: Grundtakt und Kernzustaende */
#ifndef ABLAUF_H
#define ABLAUF_H

#define ARM_CORE  0x18103000u
#define RAM_CORE  0x18104000u
#define CSR       0x1000Eu

/* Anders als wait_bit() gilt hier schon ein einzelner Busfehler als Fehler. */
static int alp_on(void)
{
    uint32_t t, v = 0, rc = cmd52(1, 1u, CSR, 0x29u, 0);

    for (t = CYCCNT; rc == 0u && us_since(t) < 100000u; ) {
        rc = cmd52(0, 1u, CSR, 0, &v);
        if (rc == 0u && (v & 0x40u)) return 1;
    }
    kx("  ALP-Takt: rc=", rc, 8); kx(" CSR=", v, 2); nl();
    return 0;
}
static uint32_t alp_off(void) { return cmd52(1, 1u, CSR, 0u, 0); }

/* --- Kerne --- */

static int cores_are(const char *n, uint32_t ai, uint32_t ar, uint32_t ri, uint32_t rr)
{
    uint32_t v[4] = { 0, 0, 0, 0 }, rc;

    rc = sb_rd(ARM_CORE + 0x408u, &v[0]);
    if (!rc) rc = sb_rd(ARM_CORE + 0x800u, &v[1]);
    if (!rc) rc = sb_rd(RAM_CORE + 0x408u, &v[2]);
    if (!rc) rc = sb_rd(RAM_CORE + 0x800u, &v[3]);
    ps("  Kerne "); ps(n); kx(": rc=", rc, 8); kv(" ARM ", v[0]); kv("/", v[1]); kv(" RAM ", v[2]); kv("/", v[3]); nl();
    return rc == 0u && v[0] == ai && v[1] == ar && v[2] == ri && v[3] == rr;
}

#endif
