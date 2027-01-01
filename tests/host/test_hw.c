/*
 * test_hw.c - die Hardwareschichten (platform/stm32f412rg/sys_*.c) gegen ein Registermodell, mit Stoerungen.
 *
 * Das Modell bildet nur das nach, was die Schichten benutzen, und zwar nach dem Verstaendnis des Referenzhandbuchs, mit dem
 * sie geschrieben sind. Es findet Fehler in Reihenfolge, Masken, Fristen und Fehlerbehandlung. Es belegt NICHT, dass sich
 * der STM32F412 so verhaelt [UNBEKANNT]. Kein Board.
 *
 * Ein Schreibzugriff wird beim naechsten Registerzugriff ausgewertet (settle()).
 */
#include <stdio.h>
#include <string.h>
#include "sys_hw.h"
#include "sys_supply.h"

static int g_fail, g_pass;
static const char *g_case = "";
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s: %s (Zeile %d)\n", g_case, #c, __LINE__); } } while (0)

void USART6_IRQHandler(void);
void SDIO_IRQHandler(void);
void ADC_IRQHandler(void);
void PVD_IRQHandler(void);

/* ---------------------------------------------------------------- Registermodell */
#define A_FL_ACR  0x40023C00u
#define A_FL_KEYR 0x40023C04u
#define A_FL_SR   0x40023C0Cu
#define A_FL_CR   0x40023C10u
#define A_IWDG    0x40003000u
#define A_CYCCNT  0xE0001004u
#define A_SDIO    0x40012C00u
#define A_ARG     (A_SDIO + 0x08u)
#define A_CMD     (A_SDIO + 0x0Cu)
#define A_RESP1   (A_SDIO + 0x14u)
#define A_DLEN    (A_SDIO + 0x28u)
#define A_DCTRL   (A_SDIO + 0x2Cu)
#define A_STA     (A_SDIO + 0x34u)
#define A_ICR     (A_SDIO + 0x38u)
#define A_MASK    (A_SDIO + 0x3Cu)
#define A_LISR    0x40026400u
#define A_LIFCR   0x40026408u
#define A_DCR     0x40026458u
#define A_DPAR    0x40026460u
#define A_DM0AR   0x40026464u
#define A_DFCR    0x4002646Cu
#define A_BSRR_A  0x40020018u
#define A_BSRR_C  0x40020818u
#define A_RCC_CR  0x40023800u
#define A_PLLCFGR 0x40023804u
#define A_AHB2ENR 0x40023834u
#define A_DCKCFG2 0x40023894u
#define A_RNG_CR  0x50060800u
#define A_RNG_SR  0x50060804u
#define A_USART_SR 0x40011400u
#define A_USART_DR 0x40011404u
#define A_USART_CR1 0x4001140Cu
#define A_ISER2   0xE000E108u

#define FLASH_WIN 0x080C0000u
#define SECT_W    (0x20000u / 4u)

static struct { uint32_t a, v; } g_reg[128];
static uint32_t g_nreg;
static uint32_t g_flash[2][SECT_W];

static struct {
    uint64_t cyc;
    uint32_t step;                       /* Takte je Registerzugriff */
    /* Flash */
    uint32_t busy_left_valid; uint64_t busy_until; int busy; int erasing;
    uint32_t erase_cycles, prog_cycles, inject_err, err;
    uint32_t sr_shown, key_state; int stuck;
    uint32_t prog_addr, prog_word; int prog_pending;
    uint32_t kicks; uint64_t last_kick, max_gap;
    int irq_off;
    /* SDIO */
    uint32_t sta, dma_flags;
    int no_card, ready_after, cmd5_ready_seen, r5_err, cmd_silent, crc_bad;
    uint32_t data_err, dma_err; int data_never;
    uint32_t cmd_log[64], arg_log[64], ncmd;
    int data_cmd_seen;
    uint32_t last_m0ar, last_dctrl, last_dmacr, last_dlen, last_par, last_fcr;
    uint32_t pa9, pc13, pc0, pb2, bkp;
    int pll_never;
    uint32_t wr_cyc, wr_err; uint64_t wr_until; int wr_run;          /* Karte nach dem Schreiben belegt, Quittung schlecht */
    /* Verstoesse */
    uint32_t viol; char what[96];
} m;

static void viol(const char *w) { if (m.viol++ == 0u) { strncpy(m.what, w, sizeof m.what - 1u); } }

static uint32_t *slot(uint32_t a)
{
    uint32_t i;

    for (i = 0; i < g_nreg; i++) if (g_reg[i].a == a) return &g_reg[i].v;
    g_reg[g_nreg].a = a; g_reg[g_nreg].v = 0u;
    return &g_reg[g_nreg++].v;
}
#define V(a) (*slot(a))

static void mock_reset(void)
{
    memset(&m, 0, sizeof m);
    g_nreg = 0u;
    memset(g_flash, 0xFF, sizeof g_flash);
    m.step = 16u;
    V(A_FL_CR) = 1u << 31;                              /* gesperrt */
    V(A_FL_ACR) = (1u << 9) | (1u << 10);               /* Caches an */
    V(0x40020810u) = 7u << 8; V(0x40020410u) = 1u << 5;      /* Datenleitungen in Ruhe */
}

static void flash_settle(void)
{
    uint32_t cr = V(A_FL_CR), acr = V(A_FL_ACR), k = V(A_FL_KEYR), sr = V(A_FL_SR);

    if (k != 0u) {
        if (m.key_state == 0u && k == 0x45670123u) m.key_state = 1u;
        else if (m.key_state == 1u && k == 0xCDEF89ABu) { m.key_state = 0u; V(A_FL_CR) = cr &= ~(1u << 31); }
        else { viol("falsche Schluesselfolge"); m.key_state = 0u; }
        V(A_FL_KEYR) = 0u;
    }
    if (sr != m.sr_shown) m.err &= ~sr;                  /* w1c */
    if ((acr & ((1u << 11) | (1u << 12))) && (acr & ((1u << 9) | (1u << 10)))) viol("Cache-Reset bei eingeschaltetem Cache");
    if (m.prog_pending) {
        m.prog_pending = 0;
        if ((cr & (1u << 31)) || !(cr & 1u)) viol("Programmieren ohne PG oder gesperrt");
        else if (m.irq_off == 0) viol("Programmieren mit offenen Interrupts");
        else {
            uint32_t off = (m.prog_addr - FLASH_WIN) / 4u;

            if (((cr >> 8) & 3u) != 2u) viol("PSIZE nicht x32");
            if (m.busy) viol("Programmieren waehrend BSY");
            g_flash[off / SECT_W][off % SECT_W] &= m.prog_word;
            m.busy = 1; m.erasing = 0; m.busy_until = m.cyc + m.prog_cycles;
            m.err |= m.inject_err;
        }
    }
    if ((cr & (1u << 16)) && !m.erasing) {               /* STRT */
        uint32_t snb = (cr >> 3) & 0xFu;

        if (cr & (1u << 31)) viol("Loeschen gesperrt");
        else if (!(cr & 2u)) viol("Loeschen ohne SER");
        else if (snb != 10u && snb != 11u) viol("Loeschen eines fremden Sektors");
        else if (m.irq_off == 0) viol("Loeschen mit offenen Interrupts");
        else {
            if (acr & ((1u << 9) | (1u << 10))) viol("Loeschen mit Cache");
            m.busy = 1; m.erasing = (int)snb; m.busy_until = m.cyc + m.erase_cycles; m.last_kick = m.cyc;
            m.err |= m.inject_err;
        }
        V(A_FL_CR) = cr & ~(1u << 16);
    }
    if (V(A_IWDG) == 0xAAAAu) {
        V(A_IWDG) = 0u; m.kicks++;
        if (m.busy && m.cyc - m.last_kick > m.max_gap) m.max_gap = m.cyc - m.last_kick;
        m.last_kick = m.cyc;
    }
    if (m.busy && !m.stuck && m.cyc >= m.busy_until) {
        if (m.erasing && !m.err) memset(g_flash[m.erasing - 10], 0xFF, sizeof g_flash[0]);
        m.busy = 0; m.erasing = 0;
    }
    m.sr_shown = (m.busy ? 1u << 16 : 0u) | m.err;
    V(A_FL_SR) = m.sr_shown;
}

static void sdio_settle(void)
{
    uint32_t c = V(A_CMD), icr = V(A_ICR), lic = V(A_LIFCR), dctrl = V(A_DCTRL);

    if (icr != 0u) { m.sta &= ~icr; V(A_ICR) = 0u; }
    if (lic != 0u) { m.dma_flags &= ~lic; V(A_LIFCR) = 0u; }
    if (c != 0u) {
        uint32_t idx = c & 0x3Fu, arg = V(A_ARG), resp = (c >> 6) & 3u;

        V(A_CMD) = 0u;
        if (m.ncmd < 64u) { m.cmd_log[m.ncmd] = idx; m.arg_log[m.ncmd] = arg; }
        m.ncmd++;
        if (!(c & (1u << 10))) viol("CPSM nicht eingeschaltet");
        if (m.cmd_silent) { /* keine Meldung: eigene Frist der Schicht */ }
        else if (idx == 0u) { if (resp) viol("CMD0 mit Antwort"); m.sta |= 0x80u; }
        else if (idx == 5u) {
            if (m.no_card > 0) { m.no_card--; m.sta |= 0x004u; }
            else {
                uint32_t ready = 0u;

                if (arg == 0x00300000u) { if (m.ready_after > 0) m.ready_after--; else ready = 0x80000000u; }
                V(A_RESP1) = ready | 0x00300000u;
                m.sta |= 0x40u | 0x001u;                 /* R4 hat keine gueltige CRC */
            }
        } else {
            V(A_RESP1) = idx == 3u ? 0x00070000u : idx == 52u ? (0x00001000u | 0xA5u) : 0x00001000u;
            if (m.r5_err && (idx == 52u || idx == 53u)) V(A_RESP1) |= 0x0800u;
            if (idx == 7u && arg != 0x00070000u) viol("CMD7 mit falscher Kartenadresse");
            m.sta |= m.crc_bad ? 0x001u : 0x40u;
            if (idx == 53u) m.data_cmd_seen = 1;
        }
    }
    if (m.data_cmd_seen && (dctrl & 1u)) {              /* Datentransfer laeuft an */
        uint32_t dcr = V(A_DCR);

        m.data_cmd_seen = 0;
        m.last_dctrl = dctrl; m.last_dmacr = dcr; m.last_m0ar = V(A_DM0AR); m.last_par = V(A_DPAR);
        m.last_dlen = V(A_DLEN); m.last_fcr = V(A_DFCR);
        if (!(dctrl & (1u << 3))) viol("SDIO ohne DMAEN");
        if (!(dctrl & (1u << 11))) viol("SDIOEN fehlt");
        if (!(dcr & 1u)) viol("DMA nicht eingeschaltet");
        if (((dcr >> 25) & 7u) != 4u) viol("falscher DMA-Kanal");
        if (!(dcr & (1u << 5))) viol("Flusssteuerung nicht beim Peripheriegeraet");
        if (!(dcr & (1u << 10))) viol("Speicheradresse zaehlt nicht");
        if (((dcr >> 11) & 3u) != 2u || ((dcr >> 13) & 3u) != 2u) viol("DMA nicht in Worten");
        if ((((dcr >> 6) & 3u) == 1u) == ((dctrl & 2u) != 0u)) viol("DMA-Richtung passt nicht zu SDIO");
        if (m.last_par != A_SDIO + 0x80u) viol("falsche Peripherieadresse");
        if (!(m.last_fcr & 4u)) viol("DMA ohne FIFO-Modus");
        if (m.data_never) { /* nichts */ }
        else if (m.data_err) m.sta |= m.data_err;
        else { m.sta |= 0x100u; m.dma_flags |= m.dma_err ? (1u << 25) : (1u << 27); V(A_DCR) = dcr & ~1u; }
        if (!(dctrl & 2u) && !m.data_never && !m.data_err) { m.wr_run = 1; m.wr_until = m.cyc + 128u + m.wr_cyc; m.sta |= 0x1000u; }
    }
    if (m.wr_run) {                                      /* Quittung nach 8 us (TXACT so lange an), danach belegt */
        if (m.cyc + 16u >= m.wr_until - m.wr_cyc) m.sta &= ~0x1000u;
        if (m.cyc + 16u >= m.wr_until - m.wr_cyc && m.wr_cyc != 0u) V(0x40020810u) = 6u << 8;
        if (m.cyc + 16u >= m.wr_until - m.wr_cyc && m.wr_err != 0u) { m.sta |= m.wr_err; m.wr_run = 0; }
        else if (m.cyc >= m.wr_until) { V(0x40020810u) = 7u << 8; m.wr_run = 0; }
    }
    V(A_STA) = m.sta;
    V(A_LISR) = m.dma_flags;
}

static void settle(void)
{
    uint32_t b;

    flash_settle();
    sdio_settle();
    b = V(A_BSRR_A);
    if (b) { if (b & (1u << 9)) m.pa9 = 1u; if (b & (1u << 25)) m.pa9 = 0u; V(A_BSRR_A) = 0u; }
    b = V(A_BSRR_C);
    if (b) { if (b & (1u << 13)) m.pc13 = 1u; if (b & (1u << 29)) m.pc13 = 0u; if (b & 1u) m.pc0 = 1u; if (b & (1u << 16)) m.pc0 = 0u; V(A_BSRR_C) = 0u; }
    b = V(0x40020418u);
    if (b) { if (b & (1u << 2)) m.pb2 = 1u; if (b & (1u << 18)) m.pb2 = 0u; V(0x40020418u) = 0u; }
    if (V(0x40002850u) != m.bkp) {                       /* Backup-Register: Schreiben nur mit Takt von PWR und DBP */
        if ((V(0x40023840u) & 1u << 28) != 0u && (V(0x40007000u) & 1u << 8) != 0u) m.bkp = V(0x40002850u);
        else V(0x40002850u) = m.bkp;
    }
    b = V(A_RCC_CR);
    if ((b & (1u << 24)) && !m.pll_never) V(A_RCC_CR) = b | (1u << 25);
}

volatile uint32_t *mock_reg(uint32_t a)
{
    settle();
    m.cyc += m.step;
    if (a == A_CYCCNT) V(A_CYCCNT) = (uint32_t)m.cyc;
    if (a >= FLASH_WIN && a < FLASH_WIN + 2u * 0x20000u) {
        m.prog_addr = a; m.prog_word = 0xFFFFFFFFu; m.prog_pending = 1;
        return (volatile uint32_t *)&m.prog_word;
    }
    return (volatile uint32_t *)slot(a);
}
const volatile uint8_t *mock_mem(uint32_t a)
{
    settle();
    if (a < FLASH_WIN || a >= FLASH_WIN + 2u * 0x20000u) { viol("Lesen ausserhalb der Konfigurationssektoren"); a = FLASH_WIN; }
    return (const volatile uint8_t *)g_flash + (a - FLASH_WIN);
}
void mock_irq_save(uint32_t *v) { settle(); *v = (uint32_t)m.irq_off; m.irq_off = 1; }
void mock_irq_restore(uint32_t v) { settle(); m.irq_off = (int)v; }

/* ---------------------------------------------------------------- Flash */
static uint32_t cyc_ms(uint32_t ms) { return ms * 16000u; }
static void t_flash(void)
{
    const sys_flash_hw_t *h = sys_flash_stm32();
    sys_flash_meas_t      me;
    uint8_t               b[16], r[16];
    uint32_t              i;

    for (i = 0; i < sizeof b; i++) b[i] = (uint8_t)(i + 1u);

    g_case = "Flash loeschen 2,5 s";
    mock_reset(); m.step = 1600u; m.erase_cycles = cyc_ms(2500u);
    sys_hw_cycles_init();
    memset(g_flash, 0, sizeof g_flash);
    memset(&me, 0, sizeof me);
    CHECK(h->erase(h->ctx, 10u, &me) == 0);
    settle();
    CHECK(m.viol == 0u);
    CHECK(g_flash[0][0] == 0xFFFFFFFFu && g_flash[0][SECT_W - 1u] == 0xFFFFFFFFu && g_flash[1][0] == 0u);
    CHECK(me.total_us >= 2500000u && me.total_us < 2600000u && me.aborted == 0u);
    CHECK(m.kicks > 1000u && m.max_gap < cyc_ms(5u) && me.max_gap_us < 5000u);  /* getreten in kurzen Abstaenden */
    CHECK((V(A_FL_CR) & (1u << 31)) != 0u);                                      /* wieder gesperrt */
    CHECK(m.irq_off == 0 && (V(A_FL_ACR) & ((1u << 9) | (1u << 10))) == ((1u << 9) | (1u << 10)));
    CHECK((V(A_FL_CR) & ((0xFu << 3) | 2u)) == 0u);

    g_case = "Flash programmieren";
    mock_reset(); m.prog_cycles = 16u * 20u;
    sys_hw_cycles_init();
    CHECK(h->program(h->ctx, 11u, 8u, b, sizeof b, &me) == 0);
    CHECK(h->read(h->ctx, 11u, 8u, r, sizeof r) == 0 && memcmp(r, b, sizeof b) == 0 && m.viol == 0u);
    CHECK((V(A_FL_CR) & 1u) == 0u && (V(A_FL_CR) & (1u << 31)) != 0u && m.irq_off == 0);

    g_case = "Flash fremde Sektoren und Grenzen";
    mock_reset(); sys_hw_cycles_init();
    for (i = 0; i <= 12u; i++) if (i != 10u && i != 11u) { CHECK(h->erase(h->ctx, i, &me) == -1); CHECK(h->program(h->ctx, i, 0u, b, 4u, &me) == -1); CHECK(h->read(h->ctx, i, 0u, r, 4u) == -1); }
    CHECK(h->program(h->ctx, 10u, 2u, b, 4u, &me) == -1 && h->program(h->ctx, 10u, 0u, b, 6u, &me) == -1);
    CHECK(h->program(h->ctx, 10u, 0x20000u - 4u, b, 8u, &me) == -1 && h->read(h->ctx, 10u, 0x20000u - 4u, r, 8u) == -1);
    CHECK(h->program(h->ctx, 10u, 0u, b, 328u, &me) == -1);                      /* laenger als ein Datensatz (hoechstens 324 Byte mit MAC-Adresse) */
    settle();
    CHECK(m.viol == 0u && V(A_FL_KEYR) == 0u && (V(A_FL_CR) & (1u << 31)) != 0u);

    g_case = "Flash haengt";                                                     /* BSY bleibt: aufgeben, nicht mehr treten */
    mock_reset(); m.step = 16000u; m.stuck = 1; m.erase_cycles = 16u;
    sys_hw_cycles_init();
    CHECK(h->erase(h->ctx, 10u, &me) == 0 || me.aborted == 1u);
    CHECK(me.aborted == 1u && me.total_us >= SYS_FLASH_ABORT_MS * 1000u && me.total_us < (SYS_FLASH_ABORT_MS + 100u) * 1000u);
    CHECK(m.irq_off == 0);
    { uint32_t k = m.kicks; settle(); CHECK(m.kicks == k); }

    g_case = "Flash Fehlerbits";
    for (i = 0; i < 5u; i++) {
        static const uint32_t bit[5] = {1u << 1, 1u << 4, 1u << 5, 1u << 6, 1u << 7};

        mock_reset(); m.inject_err = bit[i]; m.erase_cycles = 160u; m.prog_cycles = 16u;
        sys_hw_cycles_init();
        CHECK(h->erase(h->ctx, 10u, &me) == -1);
        CHECK(h->program(h->ctx, 10u, 0u, b, 8u, &me) == -1);
        CHECK(m.viol == 0u && m.irq_off == 0);
    }

    g_case = "Flash alte Fehlerbits";                                            /* stehen vom Vorgaenger: werden geloescht */
    mock_reset(); m.err = 1u << 7; m.erase_cycles = 160u; m.sr_shown = m.err; V(A_FL_SR) = m.err;
    sys_hw_cycles_init();
    CHECK(h->erase(h->ctx, 11u, &me) == 0 && m.viol == 0u);

    g_case = "Flash Port mit Budget";                                            /* sys_flash ueber dieser Schicht */
    {
        static sys_flash_t f;
        const cfg_flash_t *cf;
        edge_config_t      c, d;

        memset(&c, 0, sizeof c);
        strcpy(c.node, "edge-test1"); memcpy(c.country, "DE", 3u); c.tx_dbm = 3; strcpy(c.ssid, "TESTNETZ"); strcpy(c.psk, "testpass123");
        strcpy(c.host, "broker.example"); c.port = 1883u; c.ip_mode = CFG_IP_DHCP;
        mock_reset(); m.step = 1600u; m.erase_cycles = cyc_ms(1800u); m.prog_cycles = 1600u;
        sys_hw_cycles_init();
        sys_flash_init(&f, h); cf = sys_flash_cfg(&f);
        CHECK(cfg_save(cf, &c) == CFG_OK && cfg_save(cf, &c) == CFG_OK);
        CHECK(cfg_load(cf, &d) == CFG_OK && strcmp(d.psk, c.psk) == 0);
        CHECK(f.budget_ok && f.max_erase_us >= 1800000u && m.viol == 0u && m.max_gap < cyc_ms(5u));
    }
}

/* ---------------------------------------------------------------- SDIO mit DMA */
static uint32_t g_ms;
static uint32_t ms_now(void) { return g_ms; }
static int enumerate(const sys_sdio_hw_t *h, int max)
{
    int i, rc = 1;

    for (i = 0; i < max && rc == 1; i++) rc = h->enum_step(h->ctx, g_ms);
    return rc;
}
static void t_sdio(void)
{
    static sys_sdio_t    s;
    const sys_sdio_hw_t *h = sys_sdio_stm32(&s, ms_now);
    static uint32_t      buf[512];
    uint8_t              v = 0;
    uint32_t             i, n;

    sys_sdio_init(&s, h);

    g_case = "SDIO Einschalten und Kartensuche";
    mock_reset(); m.no_card = 3; m.ready_after = 4;
    sys_hw_cycles_init();
    CHECK(h->power(h->ctx, 1) == 0);
    settle();
    CHECK(m.pa9 == 1u && (V(A_SDIO) & 3u) == 3u);
    CHECK(enumerate(h, 100) == 0 && m.viol == 0u);
    for (i = 0, n = 0; i < m.ncmd && i < 64u; i++) if (m.cmd_log[i] == 3u) n++;
    CHECK(n == 1u && m.ncmd >= 10u && m.cmd_log[0] == 0u && m.cmd_log[m.ncmd - 1u] == 7u);
    CHECK(h->wide4(h->ctx) == 0);
    settle();
    CHECK((V(A_SDIO + 4u) & (1u << 11)) != 0u && (V(A_DCTRL) & (1u << 11)) != 0u);

    g_case = "SDIO Karte nie bereit";
    mock_reset(); m.ready_after = 100000; sys_hw_cycles_init(); h->power(h->ctx, 1);
    CHECK(enumerate(h, 2000) == -1);
    m.ready_after = 0;
    CHECK(enumerate(h, 100) == 0);                                               /* naechster Versuch beginnt von vorn */

    g_case = "SDIO Aus mitten in der Suche";
    mock_reset(); m.ready_after = 100000; sys_hw_cycles_init(); h->power(h->ctx, 1);
    for (i = 0; i < 5u; i++) (void)h->enum_step(h->ctx, 0u);
    m.pa9 = 7u; CHECK(h->power(h->ctx, 2) == 0); settle(); CHECK(m.pa9 == 7u && V(A_SDIO) == 3u);           /* Reset-Leitung des Chips bleibt unberuehrt */
    CHECK(h->power(h->ctx, 0) == 0);
    settle();
    CHECK(m.pa9 == 0u && V(A_SDIO) == 0u);
    CHECK(h->power(h->ctx, 1) == 0);
    m.ncmd = 0u; m.ready_after = 0;
    CHECK(enumerate(h, 100) == 0 && m.cmd_log[0] == 0u);

    g_case = "SDIO CMD52";
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1);
    CHECK(h->cmd52(h->ctx, 0, 1u, 0x1000Au, 0u, &v) == 0 && v == 0xA5u);
    CHECK(m.arg_log[m.ncmd - 1u] == ((1u << 28) | (0x1000Au << 9)));
    CHECK(h->cmd52(h->ctx, 1, 0u, 7u, 0x82u, 0) == 0 && m.arg_log[m.ncmd - 1u] == ((1u << 31) | (7u << 9) | 0x82u));
    m.r5_err = 1; CHECK(h->cmd52(h->ctx, 0, 1u, 0u, 0u, &v) == -1); m.r5_err = 0;
    m.crc_bad = 1; CHECK(h->cmd52(h->ctx, 0, 1u, 0u, 0u, &v) == -1); m.crc_bad = 0;
    m.cmd_silent = 1; CHECK(h->cmd52(h->ctx, 0, 1u, 0u, 0u, &v) == -1); m.cmd_silent = 0;
    CHECK(m.viol == 0u);

    g_case = "SDIO CMD53 mit DMA";
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1);
    {
        static const uint32_t L[] = {4u, 8u, 32u, 64u, 512u, 2048u};

        for (i = 0; i < sizeof L / sizeof L[0]; i++) {
            int wr;

            for (wr = 0; wr < 2; wr++) {
                uint32_t len = L[i], blk = len >= 64u, bs = 0u, a;

                while ((1u << bs) < (blk ? 64u : len)) bs++;
                m.ncmd = 0u;
                CHECK(h->cmd53(h->ctx, wr, 2u, 0x8000u, buf, len, (int)blk) == 0);
                a = m.arg_log[0];
                CHECK(a == ((wr ? 1u << 31 : 0u) | (2u << 28) | (blk ? 1u << 27 : 0u) | (1u << 26) | (0x8000u << 9) | ((blk ? len / 64u : len) & 0x1FFu)));
                CHECK(m.last_dlen == len && ((m.last_dctrl >> 4) & 15u) == bs && ((m.last_dctrl & 2u) != 0u) == !wr);
                CHECK(m.last_m0ar == (uint32_t)(uintptr_t)buf);
                settle();
                CHECK((V(A_DCR) & 1u) == 0u && V(A_DCTRL) == (1u << 11) && m.dma_flags == 0u);  /* aufgeraeumt, SDIOEN bleibt */
            }
        }
    }
    CHECK(m.viol == 0u);

    g_case = "SDIO Datenfehler";
    for (i = 0; i < 4u; i++) {
        static const uint32_t e[4] = {0x002u, 0x008u, 0x010u, 0x020u};
        int wr;

        for (wr = 0; wr < 2; wr++) {
            uint64_t t0;

            mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1); m.data_err = e[i];
            V(0x40020810u) = 7u << 8; V(0x40020410u) = 1u << 5;
            t0 = m.cyc;
            CHECK(h->cmd53(h->ctx, wr, 2u, 0u, buf, 64u, 1) == -1 && h->last_error(h->ctx) == e[i]);
            CHECK(m.cyc - t0 < 16u * 1000u);                                     /* sofort, nicht erst nach der eigenen Frist */
            settle();
            CHECK((V(A_DCR) & 1u) == 0u && V(A_DCTRL) == (1u << 11));
        }
    }
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1); m.data_err = 8u;     /* Datenleitungen: DAT0 = PC8 und DAT3 = PB5 auf 0 */
    V(0x40020810u) = 6u << 8; V(0x40020410u) = 0u;
    CHECK(h->cmd53(h->ctx, 0, 2u, 0u, buf, 64u, 1) == -1 && h->last_error(h->ctx) == (9u << 16 | 8u));
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1); m.dma_err = 1u;
    CHECK(h->cmd53(h->ctx, 0, 2u, 0u, buf, 64u, 1) == -1);
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1); m.data_never = 1; m.step = 1600u;
    CHECK(h->cmd53(h->ctx, 0, 2u, 0u, buf, 64u, 1) == -1 && (h->last_error(h->ctx) >> 31) == 1u);   /* eigene Frist */
    CHECK(m.cyc < 16u * 1000000u);                                                /* unter der Watchdog-Frist */
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1); m.r5_err = 1;
    CHECK(h->cmd53(h->ctx, 1, 2u, 0u, buf, 64u, 1) == -1 && (h->last_error(h->ctx) >> 24) == 1u && (h->last_error(h->ctx) & 0xCB00u) != 0u);
    settle();
    CHECK((V(A_DCR) & 1u) == 0u);

    g_case = "SDIO Ende des Schreibens";
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1); s.wr_busy = s.wr_max = s.wr_fail = s.low_n = 0u;
    CHECK(h->cmd53(h->ctx, 1, 2u, 0u, buf, 64u, 1) == 0 && s.wr_busy == 0u && s.wr_fail == 0u);
    m.wr_cyc = 16u * 300u; { uint64_t t0 = m.cyc; CHECK(h->cmd53(h->ctx, 1, 2u, 0u, buf, 64u, 1) == 0 && m.cyc - t0 >= 16u * 300u); }
    CHECK(s.wr_busy == 1u && s.wr_max >= 295u && s.wr_max < 330u && s.wr_fail == 0u && s.low_n == 0u && V(0x40020810u) == 7u << 8);
    m.wr_cyc = 0u; m.wr_err = 2u;                                                /* Block abgelehnt */
    CHECK(h->cmd53(h->ctx, 1, 2u, 0u, buf, 64u, 1) == -1 && (h->last_error(h->ctx) & 0xFFFFu) == 2u && s.wr_fail == 1u);
    settle(); CHECK((V(A_DCR) & 1u) == 0u && V(A_DCTRL) == (1u << 11));
    m.wr_err = 0u; m.wr_cyc = 16u * 1000u * 200u; m.step = 160u;                 /* Karte wird nicht frei */
    CHECK(h->cmd53(h->ctx, 1, 2u, 0u, buf, 64u, 1) == -1 && h->last_error(h->ctx) == (1u << 26 | 1u << 16) && s.wr_fail == 2u);
    CHECK(h->cmd53(h->ctx, 0, 2u, 0u, buf, 4u, 0) == 0 && s.low_n == 1u && m.viol == 0u);

    g_case = "SDIO Karteninterrupt";
    mock_reset(); sys_hw_cycles_init(); h->power(h->ctx, 1);
    CHECK(h->irq_pending(h->ctx) == 0);
    m.sta |= 0x400000u;
    CHECK(h->irq_pending(h->ctx) == 1);
    CHECK(h->irq_pending(h->ctx) == 0);                                           /* einmal je Meldung */
    m.sta |= 0x400000u;
    CHECK(h->cmd53(h->ctx, 0, 2u, 0u, buf, 64u, 1) == 0 && h->irq_pending(h->ctx) == 1);  /* ein Transfer verschluckt sie nicht */
    CHECK(V(A_MASK) == 0u);                                                       /* Interruptweg nicht eingeschaltet */
    settle();                                                                     /* vorige Schreibzugriffe auswerten */
    V(A_MASK) = 0x400000u; m.sta |= 0x400000u;
    s.irq_flag = 0u;
    SDIO_IRQHandler();
    settle();
    CHECK(s.irq_flag == 1u && (V(A_MASK) & 0x400000u) == 0u && (m.sta & 0x400000u) == 0u);
    s.irq_flag = 0u;
    SDIO_IRQHandler();                                                            /* ohne Meldung: nichts */
    CHECK(s.irq_flag == 0u);

    g_case = "SDIO Zeitbasis";
    g_ms = 4000000000u;
    CHECK(h->now_ms(h->ctx) == 4000000000u);
}

/* ---------------------------------------------------------------- Konsolenempfang */
static void rx(uint32_t sr, uint8_t c) { V(A_USART_SR) = sr; V(A_USART_DR) = c; USART6_IRQHandler(); }
static void t_uart(void)
{
    static sys_ring_t r;
    uint32_t          i;

    g_case = "Konsolenempfang";
    mock_reset(); sys_ring_init(&r);
    V(A_USART_CR1) = (1u << 13) | (1u << 3);
    sys_uart_rx_init(&r);
    settle();
    CHECK(V(A_USART_CR1) == ((1u << 13) | (1u << 3) | (1u << 2) | (1u << 5)));    /* Senden bleibt, Empfang und Interrupt dazu */
    CHECK(V(A_ISER2) == (1u << 7));
    CHECK((V(0x40020024u) >> 16 & 15u) == 8u && (V(0x40020000u) >> 24 & 3u) == 2u);
    rx(1u << 5, 'a');
    CHECK(sys_ring_get(&r) == 'a' && sys_ring_get(&r) == -1);
    rx(0u, 'b');                                                                  /* kein RXNE */
    CHECK(sys_ring_get(&r) == -1 && r.overrun == 0u);
    rx((1u << 5) | (1u << 1), 'c'); rx((1u << 5) | (1u << 2), 'd'); rx((1u << 5) | (1u << 3), 'e');   /* FE, NE, ORE */
    CHECK(sys_ring_get(&r) == -1 && r.overrun == 3u);
    for (i = 0; i < SYS_RING_SIZE + 5u; i++) rx(1u << 5, (uint8_t)('0' + i % 10u));
    CHECK(r.overrun == 3u + 6u);
    for (i = 0; i < SYS_RING_SIZE - 1u; i++) CHECK(sys_ring_get(&r) == (int)('0' + i % 10u));
    CHECK(sys_ring_get(&r) == -1);
}

/* ---------------------------------------------------------------- Zufallsgenerator und LED */
static void t_rng_led(void)
{
    const sys_rng_hw_t *h = sys_rng_stm32();

    g_case = "Zufallsgenerator";
    mock_reset(); sys_hw_cycles_init();
    V(A_DCKCFG2) = 1u << 27;
    CHECK(sys_rng_stm32_init() == 0);
    settle();
    {
        uint32_t p = V(A_PLLCFGR), mm = p & 0x3Fu, n = (p >> 6) & 0x1FFu, q = (p >> 24) & 0xFu;

        CHECK((p & (1u << 22)) == 0u && mm != 0u && q != 0u && 16000000u / mm * n / q == 48000000u);
        CHECK(16000000u / mm >= 1000000u && 16000000u / mm <= 2000000u);
    }
    CHECK((V(A_DCKCFG2) & (1u << 27)) == 0u && (V(A_AHB2ENR) & (1u << 6)) != 0u && V(A_RNG_CR) == (1u << 2));
    CHECK((V(0x40023808u) & 3u) == 0u);                                           /* SYSCLK bleibt HSI */
    V(A_RNG_SR) = 1u | (1u << 5) | (1u << 6);
    CHECK(h->status(h->ctx) == 1u);
    V(A_RNG_SR) = (1u << 2) | (1u << 6);
    CHECK(h->status(h->ctx) == SYS_RNG_SECS);
    h->recover(h->ctx);
    CHECK((V(A_RNG_SR) & ((1u << 5) | (1u << 6))) == 0u && (V(A_RNG_CR) & (1u << 2)) != 0u);

    g_case = "Zufallsgenerator ohne PLL";
    mock_reset(); m.pll_never = 1; m.step = 1600u; sys_hw_cycles_init();
    CHECK(sys_rng_stm32_init() == -1);
    settle();
    CHECK((V(A_RCC_CR) & (1u << 24)) == 0u && V(A_RNG_CR) == 0u);

    g_case = "LED";
    mock_reset();
    sys_led_init(); settle();
    CHECK(m.pc13 == 0u && (V(0x40020800u) >> 26 & 3u) == 1u);
    sys_led_set(1); settle(); CHECK(m.pc13 == 1u);
    sys_led_set(0); settle(); CHECK(m.pc13 == 0u);
}

/* RGB-LED: Was am Pin herauskommt, rechnet das Modell aus den Timerregistern. Ergebnis je Kanal: leuchtende Takte von 255. */
void low_led_init(void);
void low_led_set(int on);
void low_led_net(int wifi, int azure);
void low_led_rgb(int on, const uint8_t color[3]);

static uint32_t lit(uint32_t tim, uint32_t ch, int low)
{
    uint32_t ccmr = V(tim + 0x18u) >> (ch == 1u ? 0u : 8u) & 0xFFu, ccer = V(tim + 0x20u) >> (ch == 1u ? 0u : 4u) & 0xFu;
    uint32_t ccr = V(tim + (ch == 1u ? 0x34u : 0x38u)), period = V(tim + 0x2Cu) + 1u, high;

    if ((V(tim) & 1u) == 0u || (ccmr & 0x7Fu) != 0x68u || (ccer & 1u) == 0u || V(tim + 0x28u) != 62u || period != 255u) return 999u;
    high = ccr > period ? period : ccr;                       /* PWM 1: aktiv, solange CNT < CCR */
    if ((ccer & 2u) != 0u) high = period - high;              /* CCxP: Ausgang umgekehrt */
    return low ? period - high : high;
}
static int rgb_is(int low, uint32_t r, uint32_t g, uint32_t b)
{
    settle();
    return lit(0x40000400u, 1u, low) == r && lit(0x40000000u, 2u, low) == g && lit(0x40000400u, 2u, low) == b;
}
static void t_rgb(void)
{
    static const uint8_t c[][3] = { { 0, 0, 0 }, { 255, 255, 255 }, { 128, 128, 128 }, { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 1, 128, 254 } };
    uint32_t i;
    int      low;

    for (low = 0; low < 2; low++) {
        g_case = low ? "RGB, low = an" : "RGB, high = an";
        mock_reset();
        V(0x40020400u) = 0x000A0280u; V(0x40020420u) = 0x44400000u; V(0x40020424u) = 0x00000044u;      /* Port B nach dem Reset, dazu I2C1 an PB8 und PB9 */
        V(0x4002040Cu) = 0x00000100u; V(0x40020820u) = 0x0C000000u;
        (low ? low_led_init : sys_led_init)(); settle();
        CHECK(rgb_is(low, 0u, 0u, 0u));                       /* nach dem Einrichten dunkel */
        CHECK(m.pc13 == (uint32_t)low && m.pc0 == (uint32_t)low && m.pb2 == (uint32_t)low && (V(0x40020800u) & 3u) == 1u);
        CHECK(V(0x40020400u) == 0x000A0290u && (V(0x40020400u) >> 6 & 0xFu) == 0xAu);      /* PB2 Ausgang, PB3, PB4 AF, sonst nichts geaendert */
        CHECK((V(0x40020420u) >> 12 & 0xFFu) == 0x21u && (V(0x40020420u) & ~(0xFFu << 12)) == 0x44400000u);    /* AF1, AF2 */
        CHECK(V(0x40020424u) == 0x44u && V(0x4002040Cu) == 0u);                            /* I2C1 unberuehrt, Pull-up an PB4 aus */
        CHECK((V(0x40020800u) >> 14 & 3u) == 2u && (V(0x40020800u) >> 26 & 3u) == 1u && V(0x40020820u) == 0x2C000000u);     /* PC7 AF2, PC13 Ausgang */
        CHECK((V(0x40023830u) & 6u) == 6u && (V(0x40023840u) & 3u) == 3u);                 /* Takte an */
        for (i = 0; i < sizeof c / sizeof c[0]; i++) {
            (low ? low_led_rgb : sys_led_rgb)(1, c[i]);
            CHECK(rgb_is(low, c[i][0], c[i][1], c[i][2]));
            (low ? low_led_rgb : sys_led_rgb)(0, c[i]);
            CHECK(rgb_is(low, 0u, 0u, 0u));                   /* aus heisst wirklich dunkel */
        }
        (low ? low_led_set : sys_led_set)(1); settle(); CHECK(m.pc13 == (low ? 0u : 1u));
        (low ? low_led_set : sys_led_set)(0); settle(); CHECK(m.pc13 == (low ? 1u : 0u));
        for (i = 0; i < 4u; i++) {                            /* jede fuer sich, die gelbe bleibt */
            (low ? low_led_net : sys_led_net)((int)(i & 1u), (int)(i >> 1)); settle();
            CHECK(m.pb2 == ((i & 1u) ^ (uint32_t)low) && m.pc0 == ((i >> 1) ^ (uint32_t)low) && m.pc13 == (uint32_t)low);
        }
        CHECK(m.viol == 0u);
    }
}

/* Kennung im Backup-Register und Reset. Das Modell laesst Schreiben nur mit Takt und DBP zu. */
static void t_reset(void)
{
    g_case = "Reset";
    mock_reset();
    V(0x40023840u) = 0x3u; V(0xE000ED0Cu) = 0xFA050300u; V(0x40002850u) = m.bkp = 0x52535402u; V(0x40007000u) = 0xC000u;
    CHECK(sys_reset_marker_take() == 0x52535402u); settle();
    CHECK(V(0x40002850u) == 0u && (V(0x40023840u) & 0x3u) == 0x3u && V(0x40007000u) == 0xC000u);      /* geloescht, Schutz wieder an, Takte bleiben */
    CHECK(sys_reset_marker_take() == 0u);
    sys_reset_now(0x52535403u); settle();
    sys_reset_marker_put(0x52535404u); settle(); CHECK(V(0x40002850u) == 0x52535404u && V(0x40007000u) == 0xC000u);
    sys_reset_keep(0u, 5u); sys_reset_keep(1u, 9u); settle();
    CHECK(sys_reset_kept(0u) == 5u && sys_reset_kept(1u) == 9u && V(0x40002854u) == 5u && V(0x40002858u) == 9u && V(0x40002850u) == 0x52535404u && V(0x40007000u) == 0xC000u);
    sys_reset_now(0x52535403u); settle();
    CHECK(V(0x40002850u) == 0x52535403u && V(0xE000ED0Cu) == 0x05FA0304u && m.viol == 0u);
}

static void t_supply(void)
{
    static sys_supply_t s;

    g_case = "Versorgung";
    mock_reset();
    V(0x1FFF7A28u) = 0x05DC1234u; V(0x40023844u) = 1u << 5; V(0x40023840u) = 3u; V(0x40007000u) = 0xC120u; V(0x40013C00u) = 2u; V(0x40013C08u) = 4u;
    sys_supply_init(&s); settle();
    CHECK(s.cal == 1500u && V(0x40023844u) == (1u << 5 | 1u << 8) && V(0x40023840u) == (3u | 1u << 28));
    CHECK(V(0x40012304u) == 1u << 23 && V(0x4001200Cu) == 4u << 21 && V(0x4001202Cu) == 0u && V(0x40012034u) == 17u);
    CHECK(V(0x40012004u) == (1u << 23 | 1u << 9 | 1u << 6 | 17u) && V(0x40012008u) == (1u << 30 | 3u) && V(0x40012024u) == 0u && V(0x40012028u) == 0u);
    CHECK(V(0x40007000u) == 0xC1F0u && V(0x40013C00u) == (2u | 1u << 16) && V(0x40013C08u) == (4u | 1u << 16) && V(0xE000E100u) == (1u << 18 | 1u << 1));
    V(0x4001204Cu) = 0xF000u | 1500u; V(0x40012000u) = 0x13u; ADC_IRQHandler(); settle();
    CHECK(s.top == 1500u && V(0x40012024u) == 1500u && V(0x40012000u) == ~1u);
    V(0x4001204Cu) = 1400u; ADC_IRQHandler(); CHECK(V(0x40012024u) == 1500u);
    V(0x4001204Cu) = 1650u; ADC_IRQHandler(); CHECK(V(0x40012024u) == 1650u && supply_recent(&s) == 3000u);
    sys_supply_tick(); CHECK(V(0x40012024u) == 0u && s.all == 1650u && s.t == 1u);
    V(0x40013C14u) = 0u; PVD_IRQHandler(); CHECK(s.dips == 1u && V(0x40013C14u) == 1u << 16 && m.viol == 0u);
}

static void t_qspi(void)
{
    g_case = "Externer Flash";
    mock_reset();
    V(0x40020000u) = 0xA8000000u; V(0x40020400u) = 0x00000280u; V(0x40020800u) = 0x2A000000u;            /* fremde Pins: SWD, LEDs, SDIO */
    V(0x40020820u) = 0x20000000u; V(0x40020824u) = 0x000C00CCu; V(0x40023830u) = 0x100u;
    CHECK(sys_qspi_map() == 0x90000000u); settle();
    CHECK((V(0x40023830u) & 0x107u) == 0x107u && (V(0x40023838u) & 2u) == 2u && (V(0x40023818u) & 2u) == 0u);
    CHECK(V(0xA0001000u) == 0x01000081u && V(0xA0001004u) == 0x00140700u);
    CHECK((V(0xA0001014u) & 0xFFu) == 0x03u && (V(0xA0001014u) >> 26 & 3u) == 3u);                       /* nur Lesen, eingeblendet */
    CHECK(V(0xA0001014u) == 0x0D002503u);
    CHECK(V(0x40020000u) == 0xA800A000u && V(0x40020820u - 0x800u) == 0xAA000000u);                      /* PA6, PA7 auf AF10, SWD bleibt */
    CHECK(V(0x40020400u) == 0x00000288u && V(0x40020420u) == 0x00000090u);                               /* PB1 auf AF9 */
    CHECK(V(0x40020800u) == 0x2A800A00u && V(0x40020820u) == 0x20AA0000u && V(0x40020824u) == 0x000C90CCu);   /* PC4, PC5, PC11; PC7, PC8, PC9, PC12 bleiben */
    (void)sys_qspi_map(); settle();
    CHECK(V(0xA0001014u) == 0x0D002503u && V(0x40020800u) == 0x2A800A00u);                               /* zweimal schadet nicht */
}

/* Tasten: Eingang mit Pull-up an PA4 und PA10; 0 am Pin = gedrueckt; Nachbarpins und Port B bleiben (PA9 UART, PA11, PA12 Konsole) */
static void t_keys(void)
{
    uint32_t k;

    g_case = "Tasten";
    mock_reset();
    V(0x40020000u) = 0xA82AAFFFu; V(0x4002000Cu) = 0x64200300u; V(0x40020400u) = 0x000A0283u; V(0x4002040Cu) = 0x00000102u; V(0x40023830u) = 4u;
    sys_keys_init(); settle();
    CHECK(V(0x40023830u) == 5u);
    CHECK(V(0x40020000u) == (0xA82AAFFFu & ~(3u << 20 | 3u << 8)) && V(0x4002000Cu) == ((0x64200300u & ~(3u << 20 | 3u << 8)) | 1u << 20 | 1u << 8));
    CHECK(V(0x40020400u) == 0x000A0283u && V(0x4002040Cu) == 0x00000102u);
    for (k = 0; k < 4u; k++) {
        V(0x40020410u) = k & 1u ? 0xFFFFu : 0u;                                   /* PB0 ist egal */
        V(0x40020010u) = 0xFBEFu | (k & 1u ? 0u : 1u << 4) | (k & 2u ? 0u : 1u << 10);
        CHECK(sys_keys_read() == k);
    }
    CHECK(m.viol == 0u);
}

int main(void)
{
    t_keys();
    t_flash();
    t_sdio();
    t_uart();
    t_rng_led();
    t_rgb();
    t_reset();
    t_qspi();
    t_supply();
    printf("test_hw: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
