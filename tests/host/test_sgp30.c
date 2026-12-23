/*
 * test_sgp30.c - Host-Test fuer firmware/app/phase2/sgp30.c gegen einen simulierten SGP30.
 * Simulierte Zeit, kein Bus, kein Sensor. Belegt den Ablauf und die Pruefsummen, nicht das Verhalten des echten Sensors.
 */
#include <stdio.h>
#include <string.h>
#include "sgp30.h"

static int g_pass, g_fail;
#define CHECK(name, cond) do { if (cond) { g_pass++; } else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } } while (0)

/* ---- simulierter Sensor ---- */
typedef struct {
    int      present;          /* 0 = keine Antwort (NACK) */
    int      corrupt;          /* 1 = naechste Lesung mit falscher Pruefsumme */
    int      fail_reads;       /* so viele Lesungen schlagen am Bus fehl */
    uint16_t pending;          /* zuletzt gesendetes Kommando */
    uint32_t t_cmd;            /* Zeit des Kommandos */
    uint32_t *clock;
    int      inits, measures, hums, serials, early;
    uint16_t last_hum;
    uint32_t meas_count;       /* Messungen seit init */
    uint16_t eco2, tvoc;       /* Werte nach der Aufwaermphase */
    uint32_t t_meas[400];
    int      n_meas;
} sim_t;

static void put_word(uint8_t *b, uint16_t w) { b[0] = (uint8_t)(w >> 8); b[1] = (uint8_t)w; b[2] = sgp30_crc8(b, 2u); }

static int sim_write(void *c, uint8_t addr, const uint8_t *b, size_t n)
{
    sim_t *s = (sim_t *)c;
    uint16_t cmd;

    if (addr != SGP30_ADDR || !s->present || n < 2u) return -1;
    cmd = (uint16_t)(b[0] << 8 | b[1]);
    if (cmd == 0x2061u) {
        CHECK("Feuchte: 5 Byte mit CRC", n == 5u && sgp30_crc8(b + 2, 2u) == b[4]);
        s->last_hum = (uint16_t)(b[2] << 8 | b[3]);
        s->hums++;
    } else {
        CHECK("Kommando: 2 Byte", n == 2u);
        if (cmd == 0x2003u) { s->inits++; s->meas_count = 0u; }
        if (cmd == 0x2008u) { s->measures++; if (s->n_meas < 400) s->t_meas[s->n_meas++] = *s->clock; }
        if (cmd == 0x3682u) s->serials++;
    }
    s->pending = cmd;
    s->t_cmd = *s->clock;
    return 0;
}

static int sim_read(void *c, uint8_t addr, uint8_t *b, size_t n)
{
    sim_t *s = (sim_t *)c;

    if (addr != SGP30_ADDR || !s->present) return -1;
    if (s->fail_reads > 0) { s->fail_reads--; return -1; }
    if (*s->clock - s->t_cmd < 12u) s->early++;        /* gelesen, bevor der Sensor fertig sein kann */
    if (s->pending == 0x3682u && n == 9u) {
        put_word(b, 0x0000u); put_word(b + 3, 0x0102u); put_word(b + 6, 0x0304u);
    } else if (s->pending == 0x2008u && n == 6u) {
        if (s->meas_count < SGP30_WARMUP_N) { put_word(b, 400u); put_word(b + 3, 0u); }
        else { put_word(b, s->eco2); put_word(b + 3, s->tvoc); }
        s->meas_count++;
    } else {
        return -1;
    }
    if (s->corrupt) { b[2] ^= 0x01u; s->corrupt = 0; }
    return 0;
}

static uint32_t g_now;
static sim_t    g_sim;
static sgp30_t  g_s;

static void reset(void)
{
    sgp30_io_t io = { sim_write, sim_read, &g_sim };

    memset(&g_sim, 0, sizeof g_sim);
    g_sim.present = 1;
    g_sim.clock = &g_now;
    g_sim.eco2 = 612u;
    g_sim.tvoc = 35u;
    g_now = 1000u;
    sgp30_init(&g_s, &io);
}

/* Laeuft ms Millisekunden in 1-ms-Schritten, gibt die Zahl neuer gueltiger Messwerte zurueck */
static int run(uint32_t ms)
{
    int got = 0;

    while (ms-- != 0u) {
        got += sgp30_step(&g_s, g_now);
        g_now++;
    }
    return got;
}

static void t_crc(void)
{
    static const uint8_t v[2] = { 0xBEu, 0xEFu };

    CHECK("CRC Datenblatt 0xBEEF = 0x92", sgp30_crc8(v, 2u) == 0x92u);
    CHECK("CRC leer = Startwert", sgp30_crc8(v, 0u) == 0xFFu);
}

static void t_humidity(void)
{
    uint16_t a;

    a = sgp30_abs_humidity(200, 500);               /* 20 C, 50 %: gut 8,6 g/m3 */
    CHECK("20 C 50 % ca. 8,6 g/m3", a >= 2150u && a <= 2250u);
    a = sgp30_abs_humidity(250, 600);               /* 25 C, 60 %: ca. 13,8 g/m3 */
    CHECK("25 C 60 % ca. 13,8 g/m3", a >= 3450u && a <= 3600u);
    CHECK("Feuchte 0 % gibt 0", sgp30_abs_humidity(200, 0) == 0u);
    CHECK("kleiner Wert nie 0", sgp30_abs_humidity(0, 1) == 1u);
    CHECK("ausserhalb geklemmt", sgp30_abs_humidity(-300, 500) == sgp30_abs_humidity(0, 500) &&
          sgp30_abs_humidity(900, 500) == sgp30_abs_humidity(500, 500) && sgp30_abs_humidity(200, 5000) == sgp30_abs_humidity(200, 1000));
    CHECK("steigt mit der Temperatur", sgp30_abs_humidity(300, 500) > sgp30_abs_humidity(200, 500));
}

static void t_off(void)
{
    reset();
    CHECK("OFF: kein Zugriff", run(5000) == 0 && g_sim.serials == 0 && g_sim.inits == 0 && g_sim.measures == 0);
    CHECK("OFF: Name", strcmp(sgp30_state_name(&g_s), "aus") == 0 && !sgp30_ready(&g_s));
}

static void t_normal(void)
{
    int got, i;

    reset();
    sgp30_set_climate(&g_s, 215, 450);
    sgp30_enable(&g_s, 1, g_now);
    got = run(10000);
    CHECK("Suche und Init je einmal", g_sim.serials == 1 && g_sim.inits == 1 && g_s.found == 1u);
    CHECK("Seriennummer gelesen", g_s.serial[1] == 0x0102u && g_s.serial[2] == 0x0304u);
    CHECK("nach 10 s noch aufwaermen, kein Messwert", got == 0 && !sgp30_ready(&g_s) && strcmp(sgp30_state_name(&g_s), "aufwaermen") == 0);
    got = run(10000);                               /* 20 s: Aufwaermen (15) ist vorbei */
    CHECK("nach 20 s gueltige Werte", got >= 3 && sgp30_ready(&g_s) && g_s.eco2 == 612u && g_s.tvoc == 35u);
    CHECK("feste Aufwaermwerte nie gemeldet", g_s.eco2 != 400u);
    CHECK("Name misst", strcmp(sgp30_state_name(&g_s), "misst") == 0);
    CHECK("Feuchte einmal uebergeben, richtiger Wert", g_sim.hums == 1 && g_sim.last_hum == sgp30_abs_humidity(215, 450));
    CHECK("nie zu frueh gelesen", g_sim.early == 0);
    /* Takt: Abstand der Messkommandos 1000 ms. Nach der Feuchteuebergabe beginnt die Messung 12 ms spaeter (Wartezeit des Kommandos),
     * der Takt selbst bleibt auf dem Raster: Abstaende 988 bis 1012 ms. */
    for (i = 1; i < g_sim.n_meas; i++) {
        uint32_t d = g_sim.t_meas[i] - g_sim.t_meas[i - 1];
        if (d < 985u || d > 1015u) { CHECK("Takt 1 s", 0); break; }
    }
    CHECK("Messungen ca. 1 Hz", g_sim.measures >= 19 && g_sim.measures <= 21);
    /* Feuchte aendert sich: erst nach 10 s Mindestabstand, dann neuer Wert */
    sgp30_set_climate(&g_s, 250, 600);
    run(2000);
    CHECK("Feuchte nicht zu oft", g_sim.hums <= 2);
    run(12000);
    CHECK("neue Feuchte uebergeben", g_sim.hums >= 2 && g_sim.last_hum == sgp30_abs_humidity(250, 600));
}

static void t_absent(void)
{
    int w;

    reset();
    g_sim.present = 0;
    sgp30_enable(&g_s, 1, g_now);
    run(100);
    CHECK("nicht gefunden", strcmp(sgp30_state_name(&g_s), "nicht gefunden") == 0 && !sgp30_ready(&g_s) && g_s.found == 0u);
    w = g_sim.serials;
    run(29000);
    CHECK("kein Dauerfeuer am Bus", w == 0 && g_sim.serials == 0);
    g_sim.present = 1;                               /* spaeter angesteckt */
    run(2000);                                       /* 30 s sind um: neue Suche */
    CHECK("spaeter angesteckt wird gefunden", g_s.found == 1u && g_sim.inits == 1);
    CHECK("Zaehler: keine Fehler durch fehlenden Sensor", g_s.errors == 0u);
}

static void t_errors(void)
{
    reset();
    sgp30_enable(&g_s, 1, g_now);
    run(20000);
    CHECK("laeuft", sgp30_ready(&g_s));
    g_sim.corrupt = 1;                               /* eine falsche Pruefsumme: Messwert verworfen */
    run(1100);
    CHECK("falsche Pruefsumme gezaehlt", g_s.errors == 1u);
    run(1100);
    CHECK("danach wieder gueltig", sgp30_ready(&g_s) && g_s.eco2 == 612u);
    g_sim.fail_reads = 3;                            /* drei Fehler in Folge: Sensor gilt als weg */
    run(4000);
    CHECK("drei Fehler in Folge: weg", !sgp30_ready(&g_s) && strcmp(sgp30_state_name(&g_s), "nicht gefunden") == 0);
    run(31000);                                      /* neue Suche, neuer Init, erneut aufwaermen */
    CHECK("nach Wartezeit wieder gefunden", g_sim.inits == 2 && g_s.found == 1u && !sgp30_ready(&g_s));
    run(20000);
    CHECK("und wieder gueltige Werte", sgp30_ready(&g_s) && g_s.eco2 == 612u);
}

static void t_disable(void)
{
    int before;

    reset();
    sgp30_enable(&g_s, 1, g_now);
    run(5000);
    sgp30_enable(&g_s, 0, g_now);
    before = g_sim.measures + g_sim.serials + g_sim.inits + g_sim.hums;
    run(10000);
    CHECK("nach Abschalten kein Buszugriff", before == g_sim.measures + g_sim.serials + g_sim.inits + g_sim.hums);
    CHECK("nach Abschalten nicht bereit", !sgp30_ready(&g_s));
}

static void t_wrap(void)
{
    int got;

    reset();
    g_now = 0xFFFFFFFFu - 3000u;                     /* Zeitgeber laeuft waehrend des Tests ueber */
    sgp30_enable(&g_s, 1, g_now);
    got = run(25000);
    CHECK("Zeitueberlauf: Werte kommen", got >= 3 && sgp30_ready(&g_s));
}

int main(void)
{
    t_crc();
    t_humidity();
    t_off();
    t_normal();
    t_absent();
    t_errors();
    t_disable();
    t_wrap();
    printf("sgp30: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
