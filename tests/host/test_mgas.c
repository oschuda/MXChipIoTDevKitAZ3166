/*
 * test_mgas.c - Host-Test fuer firmware/app/phase2/mgas.c gegen einen simulierten Multichannel-Gassensor.
 * Simulierte Zeit, kein Bus. Belegt den Ablauf, nicht das Verhalten des echten Sensors.
 */
#include <stdio.h>
#include <string.h>
#include "mgas.h"

static int g_pass, g_fail;
#define CHECK(name, cond) do { if (cond) { g_pass++; } else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } } while (0)

typedef struct {
    int      present, fail_reads, heat_on, bad_addr;
    uint8_t  pending;
    uint32_t val[4];
    uint32_t *clock;
    uint32_t t_cmd;
    int      early;
    int      writes, reads;
} sim_t;

static int sim_write(void *c, uint8_t addr, const uint8_t *b, size_t n)
{
    sim_t *s = (sim_t *)c;

    s->writes++;
    if (addr != MGAS_ADDR) { s->bad_addr++; return -1; }
    if (!s->present || n != 1u) return -1;
    if (b[0] == MGAS_CMD_HEAT_ON) { s->heat_on++; return 0; }
    s->pending = b[0];
    s->t_cmd = *s->clock;
    return 0;
}

static int sim_read(void *c, uint8_t addr, uint8_t *b, size_t n)
{
    sim_t *s = (sim_t *)c;
    uint32_t v;
    int ch;

    s->reads++;
    if (addr != MGAS_ADDR || !s->present || n != 4u) return -1;
    if (s->fail_reads > 0) { s->fail_reads--; return -1; }
    if (*s->clock - s->t_cmd < 1u) s->early++;
    ch = (s->pending - 1) / 2;
    if (ch < 0 || ch > 3 || (s->pending & 1u) == 0u) return -1;
    v = s->val[ch];
    b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24);
    return 0;
}

static void run(mgas_t *m, uint32_t *clk, uint32_t ms)
{
    uint32_t end = *clk + ms;
    while (*clk < end) { (void)mgas_step(m, *clk); (*clk)++; }
}

int main(void)
{
    uint32_t clk = 100u;
    sim_t s;
    mgas_t m;
    mgas_io_t io;

    memset(&s, 0, sizeof s);
    s.present = 1; s.clock = &clk;
    s.val[0] = 310u; s.val[1] = 420u; s.val[2] = 388u; s.val[3] = 1023u;
    io.write = sim_write; io.read = sim_read; io.ctx = &s;

    mgas_init(&m, &io);
    CHECK("aus: kein Buszugriff", (run(&m, &clk, 5000u), s.writes == 0 && s.reads == 0 && m.st == MGAS_OFF));
    CHECK("aus: Name", strcmp(mgas_state_name(&m), "aus") == 0);

    mgas_enable(&m, 1, clk);
    run(&m, &clk, 10u);
    CHECK("Heizer ein gesendet", s.heat_on == 1);
    run(&m, &clk, 5000u);
    CHECK("Runden laufen", m.rounds >= 3u);
    CHECK("Aufheizzeit: noch nicht gueltig", !mgas_ready(&m) && strcmp(mgas_state_name(&m), "heizt") == 0);
    CHECK("Werte gelesen", m.raw[0] == 310u && m.raw[1] == 420u && m.raw[2] == 388u && m.raw[3] == 1023u);
    run(&m, &clk, MGAS_WARMUP_MS);
    CHECK("nach Aufheizzeit gueltig", mgas_ready(&m) && strcmp(mgas_state_name(&m), "ok") == 0);
    CHECK("Pause vor dem Lesen eingehalten", s.early == 0);
    CHECK("keine Fehler", m.errors == 0u && s.bad_addr == 0);

    /* Takt: etwa eine Runde je Sekunde */
    {
        uint32_t r0 = m.rounds;
        run(&m, &clk, 10000u);
        CHECK("Takt 1 s", m.rounds - r0 >= 9u && m.rounds - r0 <= 10u);
    }

    /* Werte ueber 16 Bit: Lesefehler */
    s.val[2] = 0x12345u;
    run(&m, &clk, 5000u);
    CHECK("Wert zu gross: Fehler, Absent", m.errors >= 3u && m.st == MGAS_ABSENT && !mgas_ready(&m));
    CHECK("Name fehlt", strcmp(mgas_state_name(&m), "fehlt") == 0);
    s.val[2] = 400u;
    run(&m, &clk, MGAS_RETRY_MS + 100u);
    CHECK("neue Suche nach Pause: Heizer erneut", s.heat_on == 2 && m.st != MGAS_ABSENT);

    /* Sensor fehlt */
    mgas_enable(&m, 0, clk);
    CHECK("ausgeschaltet", m.st == MGAS_OFF);
    {
        int w = s.writes;
        run(&m, &clk, 3000u);
        CHECK("aus: nichts mehr am Bus", s.writes == w);
    }
    s.present = 0;
    mgas_enable(&m, 1, clk);
    run(&m, &clk, 100u);
    CHECK("fehlt: Absent", m.st == MGAS_ABSENT && m.errors >= 1u);
    {
        int w = s.writes;
        run(&m, &clk, MGAS_RETRY_MS - 500u);
        CHECK("Pause: kein Buszugriff", s.writes == w);
    }
    s.present = 1;
    run(&m, &clk, MGAS_RETRY_MS);
    CHECK("kommt wieder", m.st == MGAS_IDLE || m.st == MGAS_WAIT_READ);

    /* einzelner Lesefehler: kein Absent */
    s.fail_reads = 1;
    run(&m, &clk, 4000u);
    CHECK("ein Lesefehler: weiter", m.st != MGAS_ABSENT);

    /* Zeitueberlauf */
    {
        uint32_t c2 = 0xFFFFFF00u;
        mgas_t m2;
        sim_t s2;
        mgas_io_t io2;

        memset(&s2, 0, sizeof s2);
        s2.present = 1; s2.clock = &c2; s2.val[0] = 1u; s2.val[1] = 2u; s2.val[2] = 3u; s2.val[3] = 4u;
        io2.write = sim_write; io2.read = sim_read; io2.ctx = &s2;
        mgas_init(&m2, &io2);
        mgas_enable(&m2, 1, c2);
        {
            uint32_t i;
            for (i = 0u; i < 6000u; i++) { (void)mgas_step(&m2, c2); c2++; }
        }
        CHECK("Ueberlauf: laeuft weiter", m2.rounds >= 4u && m2.errors == 0u);
    }

    printf("mgas: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
