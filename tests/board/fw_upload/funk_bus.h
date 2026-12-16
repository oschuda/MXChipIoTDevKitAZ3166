/*
 * funk_bus.h - gemeinsamer Teil der Testprogramme mit Funk (Schritt E und F): zweite Sperre, Bus, Ausgaben, Ablauf.
 * Wird als Text eingebunden. Vorher im Programm: k_step[STEPS], want_byte(), UP_AT, COUNTRY, TX_QDBM.
 */
#ifndef FUNK_BUS_H
#define FUNK_BUS_H

#ifndef STATUS_OK
#define STATUS_OK(s, st) ((st) == 0u)       /* welcher Status als angenommen gilt */
#endif
#ifndef ANSWER_HOOK
#define ANSWER_HOOK(s) do { } while (0)     /* nach jeder eigenen Pruefung einer Antwort */
#endif
#ifndef HANG_US
#define HANG_US 20000000u                   /* nur auf dem Host: so lange haengt das Hauptprogramm */
#endif
#ifndef SENT_HOOK
#define SENT_HOOK(len) do { } while (0)     /* nach jedem gesendeten Block, Inhalt steht noch in g_a */
#endif

static struct {
    uint32_t at;                                /* zuletzt gesendeter Schritt + 1 */
    uint32_t tries;
    uint32_t id;                                /* Kennung der letzten Anfrage */
    uint8_t  done[STEPS];                       /* Antwort da und richtig */
    uint8_t  seen[STEPS];
    uint32_t status[STEPS], value[STEPS];
    uint32_t t_up, t_scan, t_end;               /* ms */
} g_k;

/* Ist dieser Rahmen genau die Anfrage "step"? Liest nur f. */
static int is_step(const uint8_t *f, uint32_t len, uint32_t step)
{
    const step_t *k = &k_step[step];
    uint32_t      n, nl_ = 0, i;

    if (len < 28u) return 0;
    n = (uint32_t)f[0] | (uint32_t)f[1] << 8;
    if (k->name[0] != '\0') nl_ = (uint32_t)strlen(k->name) + 1u;
    if (n > len || f[7] != 12u || (f[5] & 15u) != 0u || n != 28u + nl_ + k->len) return 0;
    if (le32(f + 12) != k->cmd || le32(f + 16) != nl_ + k->len || (le32(f + 20) & 0xFFFFu) != (k->set ? 2u : 0u)) return 0;
    if (nl_ != 0u && memcmp(f + 28, k->name, nl_) != 0) return 0;
    for (i = 0; i < k->len; i++) if (f[28u + nl_ + i] != want_byte(step, i)) return 0;
    return 1;
}
/* Wiederholung des letzten Schritts, solange seine Antwort fehlt, oder der naechste nach richtiger Antwort */
static int gate_ok(const uint8_t *f, uint32_t len)
{
    uint32_t s = g_k.at;

    if (s != 0u && !g_k.done[s - 1u]) {
        if (g_k.tries >= k_step[s - 1u].tries || !is_step(f, len, s - 1u)) return 0;
        g_k.tries++;
    } else {
        if (s >= STEPS || !is_step(f, len, s)) return 0;
        g_k.at = s + 1u;
        g_k.tries = 1u;
    }
    g_k.id = le32(f + 20) >> 16;
    return 1;
}
/* Eigene Pruefung jeder Antwort. h = erste 4 Byte, f = Rest des Rahmens ab Byte 4. */
static void answer_seen(const uint8_t *h, const uint8_t *f, uint32_t room)
{
    uint32_t s = g_k.at, n = (uint32_t)h[0] | (uint32_t)h[1] << 8, off = f[3], v, st, dl;
    int      ok;

    if (s == 0u || n < 28u || n > room + 4u || (f[1] & 15u) != 0u || off < 12u || n < off + 16u) return;
    f += off - 4u;
    dl = n - off - 16u;
    s--;
    if (g_k.done[s] || le32(f) != k_step[s].cmd || le32(f + 8) >> 16 != g_k.id) return;
    st = le32(f + 12);
    v = dl >= 4u ? le32(f + 16) : 0u;
    switch (k_step[s].expect) {
    case X_COUNTRY: ok = dl >= 2u && f[16] == (uint8_t)COUNTRY[0] && f[17] == (uint8_t)COUNTRY[1]; break;
    case X_POWER:   ok = dl >= 4u && v >= 1u && v <= TX_QDBM; break;
    case X_OFF:     ok = dl >= 4u && v == 0u; break;
    case X_ON:      ok = dl >= 4u && v != 0u; break;
    default:        ok = 1; break;
    }
    g_k.seen[s] = 1u;
    g_k.status[s] = st;
    g_k.value[s] = v;
    g_k.done[s] = (uint8_t)(STATUS_OK(s, st) && ok);
    ANSWER_HOOK(s);
}

#ifdef FUNK_HOST
static uint32_t g_block_at;      /* Stoerung: ab dieser Anfrage passt der Ablauf nicht mehr zum Treiber */
static void hang_here(void)
{
    if (g_block_at != 0u && g_k.at >= g_block_at) { g_block_at = 0u; g_k.at = 1u; g_k.done[0] = 1u; }
    if (g_hang_at != 0u && g_k.at >= g_hang_at) { g_hang_at = 0u; wait_us(HANG_US); }
}
#endif

/* --- Bus fuer den Treiber --- */

static int bus_rc(uint32_t rc, int wr, uint32_t fn, uint32_t addr, uint32_t len)
{
    if (rc == 0u) return 0;
    chip_off();                                 /* der erste Busfehler beendet den Lauf, vor und nach UP */
    if (g_bus.n++ == 0u) { g_bus.rc = rc; g_bus.wr = (uint32_t)wr; g_bus.fn = fn; g_bus.addr = addr; g_bus.len = len; }
    return -1;
}
static int b_power(void *ctx, int on)
{
    (void)ctx;
    if (!on) { chip_off(); return 0; }
    if (g_ups != 0u) { ps("  zweiter Start abgelehnt\r\n"); return -1; }
    g_ups++;
    clk(DIV_400K, 0);
    chip_reset(0);
    return 0;
}
static int b_enumerate(void *ctx)               /* wartet, anders als im spaeteren Betrieb */
{
    uint32_t ms = 0, tries = 0, v = 0, rc;

    (void)ctx;
    rc = enumerate(1000u, &ms, &tries);
    kx("  Kartensuche rc=", rc, 8); kv(" ms=", ms); nl();
    if (!rc) rc = cmd52(0, 0u, 7u, 0, &v);
    if (!rc) rc = cmd52(1, 0u, 7u, (v & ~3u) | 2u, 0);
    if (!rc) clk(0u, 1);
    return bus_rc(rc, 0, 0u, 7u, 1u);
}
/* Abgeschaltet heisst: nichts geht mehr an den Chip */
static int cut(void) { return g_bus.n != 0u || (g_k.t_up != 0u && !g_on); }

static int b_write(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t rc;

    (void)ctx;
    if (cut()) return -1;
    if (fn == 2u) {
        if (!gate_ok(buf, len)) {
            chip_off();
            g_blocked++;
            return -1;
        }
        g_sent++;
        if (g_k.at == UP_AT + 1u && g_k.tries == 1u) {
            ps("  FUNK AN\r\n");
            g_k.t_up = now_ms();
            radio_begin();
        }
    }
    if (len != 1u && (len > sizeof g_a || (len & 3u))) return -1;
    if (len != 1u) memcpy(g_a, buf, len);       /* der Treiber garantiert keine Ausrichtung auf 4 Byte */
    IRQ_OFF();                                  /* das FIFO darf nicht leerlaufen; jeder Transfer hat eine eigene Frist */
    rc = len == 1u ? cmd52(1, fn, addr, buf[0], 0) : cmd53(1, fn, addr, g_a, len, len >= 64u, 0);
    SENT_HOOK(len);
    if (g_on) IRQ_ON();
    return bus_rc(rc, 1, fn, addr, len);
}
static int b_read(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len)
{
    static uint8_t h[4];
    uint32_t       v = 0, rc;

    (void)ctx;
#ifdef FUNK_HOST
    hang_here();
#endif
    if (cut()) return -1;
    if (len != 1u && (len > sizeof g_b || (len & 3u))) return -1;
    IRQ_OFF();
    rc = len == 1u ? cmd52(0, fn, addr, 0, &v) : cmd53(0, fn, addr, g_b, len, len >= 64u, 0);
    if (g_on) IRQ_ON();
    if (bus_rc(rc, 0, fn, addr, len) != 0) return -1;
    if (len == 1u) { buf[0] = (uint8_t)v; return 0; }
    memcpy(buf, g_b, len);
    if (fn == 2u && len == 4u && g_hdr == 0u) {
        g_hdr = (g_b[0] & 0xFFFFu) != 0u;
        memcpy(h, g_b, 4u);
    } else if (fn == 2u) {
        g_hdr = 0u;
        answer_seen(h, (const uint8_t *)g_b, len);
    }
    return 0;
}
static int b_irq(void *ctx)                     /* keine Interrupts vom Chip: der Treiber sieht alle 100 ms nach */
{
    (void)ctx;
    return 0;
}

/* --- Ergebnisse --- */

static int show_version(void)
{
    uint32_t i;

    ps("  Version: ");
    for (i = 0; i + 1u < sizeof g_d.version && g_d.version[i] >= ' ' && g_d.version[i] <= '~'; i++) putch(g_d.version[i]);
    nl();
    return i >= 4u;
}
static void show_signed(const char *k, int32_t v) { ps(k); if (v < 0) { putch('-'); v = -v; } pd((uint32_t)v); }
static int done(uint32_t from, uint32_t to)
{
    for (; from <= to; from++) if (!g_k.done[from]) return 0;
    return 1;
}
static void show_answer(const char *what, uint32_t s)
{
    ps("  "); ps(what);
    if (!g_k.seen[s]) { ps(": keine Antwort\r\n"); return; }
    kx(": Status ", g_k.status[s], 8); kx(" Wert ", g_k.value[s], 8); nl();
}

/* --- Ablauf --- */

static int hash_ok(const uint32_t *p, uint32_t len, const uint8_t *want)
{
    sha_t s;

    sha_begin(&s);
    sha_add(&s, (const uint8_t *)p, len);
    return sha_is(&s, want);
}

/* Treiber laufen lassen, solange er im Zustand st ist. Keine Ausgabe: Der Funk kann an sein. */
static void drive(bcm_state_t st, uint32_t limit_ms)
{
    uint32_t t = now_ms();

    while (g_d.state == st && now_ms() - t <= limit_ms && !cut()) {
        bcm_drv_step(&g_d, now_ms());
        wait_us(100);
    }
}
static void show_driver(uint32_t t)
{
    kv("  Treiber: Zustand ", (uint32_t)g_d.state); kv(" Fehler ", (uint32_t)g_d.err); kv(" Startschritt ", g_d.pc);
    kv(" Anfrage ", g_k.at); kv(" nach ms ", t); nl();
}

#endif
