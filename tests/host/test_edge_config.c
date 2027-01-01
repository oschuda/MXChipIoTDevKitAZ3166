/*
 * test_edge_config.c - Konfiguration: Datensatz, Speicher mit zwei Kopien, Konsole (firmware/app/config).
 * Alle Werte sind erfunden. Aufruf mit zwei Dateien: prueft zusaetzlich Datensaetze aus firmware/tools/config_record.py.
 */
#include <stdio.h>
#include <string.h>
#include "bcm_drv.h"
#include "config_console.h"
#include "edge_version.h"

static int t_fail, t_pass;
#define CHECK(n, c) do { if (c) t_pass++; else { t_fail++; printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

#define SSID "TESTNETZ"
#define PSK  "testpass123"
#define BPW  "brokerpass456"

static edge_config_t good(void)
{
    edge_config_t c;

    memset(&c, 0, sizeof c);
    strcpy(c.node, "edge-test1");
    memcpy(c.country, "DE", 3u);
    c.tx_dbm = 10;
    strcpy(c.ssid, SSID);
    strcpy(c.psk, PSK);
    strcpy(c.host, "broker.example");
    c.port = 1883u;
    strcpy(c.user, "edge");
    strcpy(c.pass, BPW);
    c.ip_mode = CFG_IP_DHCP;
    return c;
}
static void fixed(edge_config_t *c, const char *ip, const char *mask, const char *gw, const char *dns)
{
    c->ip_mode = CFG_IP_STATIC;
    CHECK("ip", cfg_parse_ip(ip, c->ip) && cfg_parse_ip(mask, c->mask) && cfg_parse_ip(gw, c->gw) && cfg_parse_ip(dns, c->dns));
}
static int zero(const void *p, size_t n)
{
    const uint8_t *b = p;

    while (n-- != 0u) if (*b++ != 0u) return 0;
    return 1;
}
static int contains(const void *p, size_t n, const char *s)
{
    size_t i, l = strlen(s);

    for (i = 0; i + l <= n; i++) if (memcmp((const char *)p + i, s, l) == 0) return 1;
    return 0;
}
static int same(const edge_config_t *a, const edge_config_t *b) { return memcmp(a, b, sizeof *a) == 0; }

static void t_check(void)
{
    static const char *const ok_host[] = { "a", "broker", "broker.example", "b-1.example", "192.0.2.7", "1a", "3com.example" };
    static const char *const no_host[] = { "", ".", "-a", "a-", "a..b", ".a", "a.", "a b", "a_b", "a/b", "192.0.2", "192.0.2.256",
                                           "1.2.3.4.5", "0.0.0.0", "127.0.0.1", "224.0.0.1", "01.2.3.4", "a.-b", "a\x7f" };
    static const char *const no_land[] = { "", "D", "de", "D1", "XX", "De" };
    edge_config_t c = good();
    uint32_t      i;

    CHECK("gut", cfg_check(&c) == CFG_OK && cfg_check(NULL) == CFG_E_RECORD);
    for (i = 0; i < sizeof no_land / sizeof no_land[0]; i++) {
        c = good(); memset(c.country, 0, 3u); strcpy(c.country, no_land[i]);
        CHECK("Land", cfg_check(&c) == CFG_E_COUNTRY);
    }
    c = good(); c.country[2] = 'U'; CHECK("Land", cfg_check(&c) == CFG_E_COUNTRY);
    c = good(); c.tx_dbm = 0;       CHECK("Leistung", cfg_check(&c) == CFG_E_POWER);
    c = good(); c.tx_dbm = -1;      CHECK("Leistung", cfg_check(&c) == CFG_E_POWER);
    c = good(); c.ssid[0] = '\0';   CHECK("SSID", cfg_check(&c) == CFG_E_SSID);
    c = good(); memset(c.ssid, 'n', sizeof c.ssid); CHECK("SSID", cfg_check(&c) == CFG_E_SSID);
    c.ssid[32] = '\0';              CHECK("SSID", cfg_check(&c) == CFG_OK);
    c = good(); strcpy(c.psk, "1234567"); CHECK("PSK", cfg_check(&c) == CFG_E_PSK);
    strcpy(c.psk, "12345678");      CHECK("PSK", cfg_check(&c) == CFG_OK);
    c.psk[3] = '\t';                CHECK("PSK", cfg_check(&c) == CFG_E_PSK);
    c.psk[3] = '\x80';              CHECK("PSK", cfg_check(&c) == CFG_E_PSK);
    memset(c.psk, 'p', sizeof c.psk); CHECK("PSK", cfg_check(&c) == CFG_E_PSK);
    c.psk[63] = '\0';               CHECK("PSK", cfg_check(&c) == CFG_OK);
    for (i = 0; i < sizeof ok_host / sizeof ok_host[0]; i++) { c = good(); strcpy(c.host, ok_host[i]); CHECK(ok_host[i], cfg_check(&c) == CFG_OK); }
    for (i = 0; i < sizeof no_host / sizeof no_host[0]; i++) { c = good(); strcpy(c.host, no_host[i]); CHECK(no_host[i], cfg_check(&c) == CFG_E_HOST); }
    c = good(); memset(c.host, 'h', sizeof c.host); CHECK("Broker", cfg_check(&c) == CFG_E_HOST);
    c = good(); c.port = 0u;        CHECK("Port", cfg_check(&c) == CFG_E_PORT);
    c = good(); c.user[0] = '\0';   CHECK("Anmeldung", cfg_check(&c) == CFG_E_LOGIN);
    c.pass[0] = '\0';               CHECK("Anmeldung", cfg_check(&c) == CFG_OK);
    c = good(); c.pass[0] = '\0';   CHECK("Anmeldung", cfg_check(&c) == CFG_OK);
    c = good(); c.user[1] = '\n';   CHECK("Anmeldung", cfg_check(&c) == CFG_E_LOGIN);
    c = good(); memset(c.user, 'u', sizeof c.user); CHECK("Anmeldung", cfg_check(&c) == CFG_E_LOGIN);
    c = good(); memset(c.pass, 'u', sizeof c.pass); CHECK("Anmeldung", cfg_check(&c) == CFG_E_LOGIN);

    c = good(); c.ip_mode = 0u;     CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c.ip_mode = 3u;                 CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); c.dns[0] = 1u;      CHECK("IP", cfg_check(&c) == CFG_E_IP);
    {
        static const char *const no_node[] = { "", "Edge1", "a b", "a/b", "a+b", "a#b", "ae\xC3\xA4", "abcdefghijklmnopq" };
        static const char *const ok_node[] = { "a", "edge1", "edge-test1", "a_b-9", "0123456789abcdef" };

        for (i = 0; i < sizeof no_node / sizeof no_node[0]; i++) {
            c = good(); memset(c.node, 0, sizeof c.node); memcpy(c.node, no_node[i], strlen(no_node[i]) < sizeof c.node ? strlen(no_node[i]) : sizeof c.node);
            CHECK("Knoten", cfg_check(&c) == CFG_E_NODE);
        }
        for (i = 0; i < sizeof ok_node / sizeof ok_node[0]; i++) {
            c = good(); memset(c.node, 0, sizeof c.node); strcpy(c.node, ok_node[i]);
            CHECK("Knoten", cfg_check(&c) == CFG_OK);
        }
        c = good(); memset(c.node, 'a', sizeof c.node);     /* ohne Ende */
        CHECK("Knoten", cfg_check(&c) == CFG_E_NODE);
    }
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.0", "192.0.2.1", "192.0.2.1");     CHECK("IP", cfg_check(&c) == CFG_OK);
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.0", "192.0.2.1", "0.0.0.0");       CHECK("IP", cfg_check(&c) == CFG_E_IP);
    strcpy(c.host, "192.0.2.7");    CHECK("IP", cfg_check(&c) == CFG_OK);
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.0", "0.0.0.0", "192.0.2.1");       CHECK("IP", cfg_check(&c) == CFG_OK);
    c = good(); fixed(&c, "192.0.2.50", "255.0.255.0", "192.0.2.1", "192.0.2.1");       CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.254", "0.0.0.0", "192.0.2.1");     CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.50", "0.0.0.0", "0.0.0.0", "192.0.2.1");             CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.0", "255.255.255.0", "192.0.2.1", "192.0.2.1");      CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.255", "255.255.255.0", "192.0.2.1", "192.0.2.1");    CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "224.0.2.5", "255.255.255.0", "224.0.2.1", "192.0.2.1");      CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.0", "198.51.100.1", "192.0.2.1");  CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.0", "192.0.2.50", "192.0.2.1");    CHECK("IP", cfg_check(&c) == CFG_E_IP);
    c = good(); fixed(&c, "192.0.2.50", "255.255.255.0", "192.0.2.255", "192.0.2.1");   CHECK("IP", cfg_check(&c) == CFG_E_IP);
    for (i = 0; i < 12u; i++) CHECK("Name", cfg_err_name((cfg_err_t)i)[0] != '\0');
}

/* Der Wunsch wird erst im Treiber gekuerzt: 13,5 dBm fuer die EU, 10 dBm fuer andere Laender. */
static void t_power(void)
{
    static const struct { const char *cc; int8_t dbm; uint8_t q; } t[] = {
        { "DE", 3, 12 }, { "DE", 13, 52 }, { "DE", 14, 54 }, { "DE", 127, 54 }, { "US", 10, 40 }, { "US", 11, 40 }, { "CH", 127, 40 }
    };
    edge_config_t c, d;
    uint8_t       r[CFG_RECORD_LEN];
    uint32_t      i;

    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        c = good(); memcpy(c.country, t[i].cc, 3u); c.tx_dbm = t[i].dbm;
        CHECK("Kuerzen", cfg_encode(&c, 1u, r) == CFG_OK && cfg_decode(r, &d, NULL) == CFG_OK && bcm_tx_qdbm(d.country, d.tx_dbm) == t[i].q);
    }
}

static void t_record(void)
{
    uint8_t       r[CFG_RECORD_LEN], q[CFG_RECORD_LEN];
    edge_config_t c = good(), d;
    uint32_t      i, b, seq = 0u, bad = 0u;

    CHECK("Satz", cfg_encode(&c, 0x01020304u, r) == CFG_OK && cfg_decode(r, &d, &seq) == CFG_OK && seq == 0x01020304u && same(&c, &d));
    fixed(&c, "192.0.2.50", "255.255.255.0", "192.0.2.1", "192.0.2.1");
    memset(c.ssid, 's', 32u); memset(c.psk, 'p', 63u); memset(c.host, 'h', 63u); memset(c.user, 'u', 32u); memset(c.pass, 'w', 64u); memset(c.node, 'n', CFG_NODE_MAX);
    CHECK("Satz", cfg_encode(&c, 7u, r) == CFG_OK && cfg_decode(r, &d, NULL) == CFG_OK && same(&c, &d));
    for (i = 0; i < cfg_record_len(&c); i++) {                  /* jedes gekippte Bit faellt auf, und nichts bleibt stehen */
        for (b = 0; b < 8u; b++) {
            r[i] ^= (uint8_t)(1u << b);
            memset(&d, 0x55, sizeof d);
            bad += cfg_decode(r, &d, NULL) != CFG_OK && zero(&d, sizeof d);
            r[i] ^= (uint8_t)(1u << b);
        }
    }
    CHECK("Satz", bad == cfg_record_len(&c) * 8u && cfg_record_len(&c) == CFG_RECORD_V2_LEN);
    memset(q, 0xFF, sizeof q); CHECK("Satz", cfg_decode(q, &d, NULL) == CFG_E_RECORD);
    memset(q, 0, sizeof q);    CHECK("Satz", cfg_decode(q, &d, NULL) == CFG_E_RECORD);
    CHECK("Satz", cfg_decode(NULL, &d, NULL) == CFG_E_RECORD && cfg_decode(r, NULL, NULL) == CFG_E_RECORD);
    c = good(); c.port = 0u; memset(r, 0x55, sizeof r);
    CHECK("Satz", cfg_encode(&c, 1u, r) == CFG_E_PORT && zero(r, sizeof r));
}
static uint32_t crc(const uint8_t *r, uint32_t len)       /* eigene Fassung, damit sich ein Fehler nicht selbst bestaetigt */
{
    static const uint32_t t[16] = { 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
                                    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    uint32_t v = 0xFFFFFFFFu, i;

    for (i = 4u; i < len; i = i == 11u ? 16u : i + 1u) {
        v = t[(v ^ r[i]) & 15u] ^ (v >> 4);
        v = t[(v ^ (uint32_t)(r[i] >> 4)) & 15u] ^ (v >> 4);
    }
    return ~v;
}
/* Gueltige Pruefsumme, aber unzulaessiger Inhalt */
static void t_forged(void)
{
    static const struct { uint32_t at; uint8_t v; cfg_err_t e; } t[] = {
        { 4, 1, CFG_E_RECORD }, { 4, 3, CFG_E_RECORD }, { 5, 1, CFG_E_RECORD }, { 6, 45, CFG_E_RECORD }, { 22, 0x88, CFG_E_OPTION }, { 22, 8, CFG_E_OPTION }, { 22, 0x18, CFG_E_OPTION },   /* MQTT aus ohne Modbus, auch mit IPv6 */ { 23, 1, CFG_E_RECORD },
        { 18, 0x80, CFG_E_POWER }, { 18, 0, CFG_E_POWER }, { 17, 'e', CFG_E_COUNTRY }, { 40 + 20, 'x', CFG_E_RECORD },
        { 72 + 63, 'x', CFG_E_RECORD }, { 136 + 63, 'x', CFG_E_RECORD }, { 200 + 35, 'x', CFG_E_RECORD }, { 236 + 20, 'x', CFG_E_RECORD },
        { 24, 1, CFG_E_IP }, { 19, 9, CFG_E_IP }, { 300, 'E', CFG_E_NODE }, { 300 + 15, 'x', CFG_E_RECORD }, { 300 + 3, '/', CFG_E_NODE }, { 300, 0, CFG_E_RECORD }
    };
    uint8_t       r[CFG_RECORD_LEN];
    edge_config_t c, d;
    uint32_t      i, k, v;

    for (i = 0; i <= sizeof t / sizeof t[0] + 1u; i++) {
        c = good();
        CHECK("gefaelscht", cfg_encode(&c, 1u, r) == CFG_OK);
        if (i < sizeof t / sizeof t[0]) r[t[i].at] = t[i].v;
        if (i == sizeof t / sizeof t[0] + 1u) memset(r + 200, 'u', 33u);       /* 33 Zeichen Benutzer passen ins Feld, nicht in die Grenze */
        v = crc(r, CFG_RECORD_V2_LEN);
        for (k = 0; k < 4u; k++) r[12u + k] = (uint8_t)(v >> 8u * k);
        if (i == sizeof t / sizeof t[0]) CHECK("gefaelscht", cfg_decode(r, &d, NULL) == CFG_OK);
        else CHECK("gefaelscht", cfg_decode(r, &d, NULL) == (i < sizeof t / sizeof t[0] ? t[i].e : CFG_E_RECORD) && zero(&d, sizeof d));
    }
}

/* --- Flash: Schreiben kann Bits nur loeschen. Nach g_left Wortschreibzugriffen oder Loeschungen faellt der Strom aus. --- */
static uint8_t  g_mem[2][512];
static long     g_left;
static uint32_t g_misuse;
static int      g_dead_erase = -1;      /* diese Kopie laesst sich nicht loeschen */
static int      g_lie;                  /* Flash meldet Erfolg: 1 = schreibt ein Bit falsch, 2 = loescht nicht */

static int f_read(void *x, uint32_t k, uint32_t off, uint8_t *b, uint32_t n)
{
    (void)x;
    if (k > 1u || off + n > sizeof g_mem[0]) { g_misuse++; return -1; }
    memcpy(b, g_mem[k] + off, n);
    return 0;
}
static int f_erase(void *x, uint32_t k)
{
    (void)x;
    if (k > 1u) { g_misuse++; return -1; }
    if ((int)k == g_dead_erase) return -1;
    if (g_lie == 2) return 0;
    if (g_left-- <= 0) { if (g_left == -1) memset(g_mem[k], 0xFF, sizeof g_mem[k] / 2u); return -1; }  /* halb geloescht */
    memset(g_mem[k], 0xFF, sizeof g_mem[k]);
    return 0;
}
static int f_write(void *x, uint32_t k, uint32_t off, const uint8_t *b, uint32_t n)
{
    uint32_t i;

    (void)x;
    if (k > 1u || ((off | n) & 3u) != 0u || off + n > sizeof g_mem[0]) { g_misuse++; return -1; }
    for (i = 0; i < n; i++) {
        if ((i & 3u) == 0u && g_left-- <= 0) return -1;
        if (g_mem[k][off + i] != 0xFFu) g_misuse++;
        g_mem[k][off + i] &= b[i];
    }
    if (g_lie == 1 && n > 100u) g_mem[k][off + 90u] ^= 1u;
    return 0;
}
static const cfg_flash_t k_flash = { NULL, f_read, f_erase, f_write };
#define ALWAYS 1000000L

static void t_store(void)
{
    edge_config_t a = good(), b = good(), c;
    long          n, steps;
    uint32_t      i, old = 0u, neu = 0u;
    cfg_err_t     e;

    strcpy(b.psk, "anderespass9");
    g_left = ALWAYS;
    memset(g_mem, 0xFF, sizeof g_mem);
    CHECK("Speicher", cfg_load(&k_flash, &c) == CFG_E_RECORD && zero(&c, sizeof c));
    memset(g_mem, 0x00, sizeof g_mem);
    CHECK("Speicher", cfg_load(&k_flash, &c) == CFG_E_RECORD);
    for (i = 0; i < 6u; i++) {                                  /* abwechselnd, und das alte Kennwort ist danach weg */
        CHECK("Speicher", cfg_save(&k_flash, i & 1u ? &b : &a) == CFG_OK && cfg_load(&k_flash, &c) == CFG_OK && same(&c, i & 1u ? &b : &a));
        CHECK("Speicher", contains(g_mem, sizeof g_mem, i & 1u ? "anderespass9" : PSK) && (i == 0u || !contains(g_mem, sizeof g_mem, i & 1u ? PSK : "anderespass9")));
    }
    for (n = 0, steps = 0; n < 200 && steps == 0; n++) {        /* Strom weg nach jedem einzelnen Schritt */
        g_left = ALWAYS;
        (void)cfg_erase(&k_flash);
        CHECK("Ausfall", cfg_save(&k_flash, &a) == CFG_OK);
        g_left = n;
        e = cfg_save(&k_flash, &b);
        if (e == CFG_OK) steps = n;
        g_left = ALWAYS;
        CHECK("Ausfall", cfg_load(&k_flash, &c) == CFG_OK && (same(&c, &a) || same(&c, &b)));
        if (same(&c, &a)) old++; else neu++;
        CHECK("Ausfall", cfg_save(&k_flash, &b) == CFG_OK && cfg_load(&k_flash, &c) == CFG_OK && same(&c, &b));      /* zweiter Versuch */
        CHECK("Ausfall", !contains(g_mem, sizeof g_mem, PSK));
    }
    CHECK("Ausfall", steps == (long)(CFG_RECORD_V2_LEN / 4u) + 2 && old == CFG_RECORD_V2_LEN / 4u + 1u && neu == 2u);

    g_left = ALWAYS;
    b.port = 0u;
    CHECK("Speicher", cfg_save(&k_flash, &b) == CFG_E_PORT && cfg_load(&k_flash, &c) == CFG_OK && c.port == 1883u);
    CHECK("Zaehler", cfg_encode(&a, 0xFFFFFFFFu, g_mem[0]) == CFG_OK);         /* Ueberlauf: 0 ist neuer als 0xFFFFFFFF */
    b = good(); b.port = 2u;
    CHECK("Zaehler", cfg_encode(&b, 0u, g_mem[1]) == CFG_OK && cfg_load(&k_flash, &c) == CFG_OK && c.port == 2u);
    CHECK("Zaehler", cfg_encode(&b, 1u, g_mem[0]) == CFG_OK && cfg_encode(&a, 0u, g_mem[1]) == CFG_OK && cfg_load(&k_flash, &c) == CFG_OK && c.port == 2u);
    CHECK("Loeschen", cfg_erase(&k_flash) == 0 && cfg_load(&k_flash, &c) == CFG_E_RECORD && !contains(g_mem, sizeof g_mem, PSK));
    CHECK("Loeschen", cfg_save(&k_flash, &a) == CFG_OK);
    g_dead_erase = 0;
    CHECK("Loeschen", cfg_erase(&k_flash) == -1);
    CHECK("Loeschen", cfg_save(&k_flash, &b) == CFG_E_RECORD && cfg_load(&k_flash, &c) == CFG_OK && c.port == 2u);      /* gilt, aber Rest bleibt: Fehler */
    g_dead_erase = -1;
    CHECK("Flash", g_misuse == 0u);
    (void)cfg_erase(&k_flash);
    CHECK("luegt", cfg_save(&k_flash, &a) == CFG_OK);
    g_lie = 1;                                                  /* die neue Kopie ist kaputt: Fehler, und die alte bleibt */
    CHECK("luegt", cfg_save(&k_flash, &b) == CFG_E_RECORD && cfg_load(&k_flash, &c) == CFG_OK && same(&c, &a));
    g_lie = 2;
    CHECK("luegt", cfg_erase(&k_flash) == -1);
    g_lie = 0;
    CHECK("luegt", cfg_erase(&k_flash) == 0);
    g_misuse = 0u;
}

/* --- Konsole --- */
static char     g_out[4096];
static uint32_t g_n, g_saved, g_unlocked;
static void c_puts(void *x, const char *s) { (void)x; while (*s != '\0' && g_n + 1u < sizeof g_out) g_out[g_n++] = *s++; g_out[g_n] = '\0'; }
static void c_saved(void *x)  { (void)x; g_saved++; }
static void c_unlock(void *x) { (void)x; g_unlocked++; }
static cfg_console_t g_k;

static const char *type(const char *s)
{
    g_n = 0u;
    g_out[0] = '\0';
    while (*s != '\0') cfg_console_char(&g_k, *s++);
    cfg_console_char(&g_k, '\r');
    cfg_console_char(&g_k, '\n');
    CHECK("Konsole", zero(g_k.line, sizeof g_k.line) && !contains(g_out, g_n, SSID) && !contains(g_out, g_n, PSK) && !contains(g_out, g_n, BPW) &&
                     !contains(g_out, g_n, "example") && !contains(g_out, g_n, "edge"));
    return g_out;
}
#define OK(s)  CHECK(s, strcmp(type(s), "ok\r\n") == 0)
#define BAD(s) CHECK(s, strcmp(type(s), "ungueltig\r\n") == 0)

static void t_console(void)
{
    static const char *const bad[] = {
        "knoten", "knoten abcdefghijklmnopq", "land", "land D", "land DEU", "leistung", "leistung 0", "leistung 128", "leistung 4294967297", "leistung -3", "leistung 3x", "ssid", "kennwort",
        "kennwort 1234567", "broker broker.example", "broker broker.example 0", "broker broker.example 65536", "broker  1883", "ip", "ip 192.0.2.5",
        "ip 192.0.2.5 255.255.255.0 192.0.2.1", "ip 192.0.2.5 255.255.255.0 192.0.2.1 x", "loeschen", "loeschen nein", "LAND DE", "hilfe", " land DE"
    };
    char          line[200];
    edge_config_t c, want = good();
    uint32_t      i;

    g_left = ALWAYS;
    (void)cfg_erase(&k_flash);
    cfg_console_init(&g_k, &k_flash, c_puts, NULL);
    BAD("entsperren");                                          /* ohne Anbindung */
    g_k.saved = c_saved;
    g_k.unlock = c_unlock;
    CHECK("leer", strcmp(type(""), "") == 0);
    CHECK("leer", strstr(type("zeigen"), "Land: fehlt") && strstr(g_out, "unvollstaendig: Land"));
    CHECK("leer", strcmp(type("speichern"), "nicht gespeichert: Land\r\n") == 0 && g_saved == 0u);
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) BAD(bad[i]);
    CHECK("leer", zero(&g_k.edit, sizeof g_k.edit));           /* keine abgelehnte Zeile hinterlaesst etwas */
    OK("land DE"); OK("leistung 10"); OK("ssid " SSID); OK("kennwort " PSK); OK("broker broker.example 1883"); OK("benutzer edge"); OK("brokerkennwort " BPW);
    CHECK("fast", strstr(type("zeigen"), "IP: fehlt") && strstr(g_out, "Kennwort: gesetzt") && strstr(g_out, "unvollstaendig: IP"));
    OK("knoten edge-test1");
    OK("ip dhcp");
    CHECK("voll", strstr(type("zeigen"), "\nvollstaendig") != NULL && cfg_load(&k_flash, &c) == CFG_E_RECORD);
    CHECK("voll", strcmp(type("speichern"), "gespeichert\r\n") == 0 && g_saved == 1u && cfg_load(&k_flash, &c) == CFG_OK && same(&c, &want));
    OK("ip 192.0.2.50 255.255.255.0 192.0.2.1 192.0.2.1"); OK("ssid zwei Worte "); OK("broker 192.0.2.7 1884");
    CHECK("Worte", strcmp(g_k.edit.ssid, "zwei Worte ") == 0 && strstr(type("zeigen"), "IP: fest"));
    OK("verwerfen"); CHECK("verwerfen", same(&g_k.edit, &want));
    OK("knoten Edge1"); CHECK("Knoten", strcmp(type("speichern"), "nicht gespeichert: Knoten\r\n") == 0);
    OK("verwerfen");
    OK("benutzer"); CHECK("Anmeldung", strcmp(type("speichern"), "nicht gespeichert: Anmeldung\r\n") == 0);
    OK("brokerkennwort"); CHECK("Anmeldung", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &c) == CFG_OK && c.user[0] == '\0');
    OK("ssid kurz"); CHECK("Rest", contains(g_k.edit.ssid, sizeof g_k.edit.ssid, "kurz") && zero(g_k.edit.ssid + 4, sizeof g_k.edit.ssid - 4u));
    OK("entsperren"); CHECK("entsperren", g_unlocked == 1u);
    memset(line, 'x', sizeof line); memcpy(line, "ssid ", 5u); line[199] = '\0';
    memset(line, ' ', sizeof line); memcpy(line, "verwerfen", 9u); line[199] = '\0';
    BAD(line);                                                  /* zu lang, obwohl der Anfang ein gueltiger Befehl ist */
    memset(line, 'x', sizeof line); memcpy(line, "ssid ", 5u); line[199] = '\0';
    BAD(line);                                                  /* zu lang: ganz verworfen, auch nicht als zweite Zeile gelesen */
    memset(line, 'x', sizeof line); memcpy(line, "ssid ", 5u); line[5 + 33] = '\0'; BAD(line);
    line[5 + 32] = '\0'; OK(line);
    memset(line, 'x', sizeof line); memcpy(line, "kennwort ", 9u); line[9 + 64] = '\0'; BAD(line);
    line[9 + 63] = '\0'; OK(line);
    for (i = 0; i < 8u; i++) cfg_console_char(&g_k, "land\0 US"[i]);   /* Nullbyte in der Zeile */
    g_n = 0u; cfg_console_char(&g_k, '\n'); CHECK("Nullbyte", strcmp(g_out, "ungueltig\r\n") == 0 && strcmp(g_k.edit.country, "DE") == 0);
    for (i = 0; i < 11u; i++) cfg_console_char(&g_k, "verwerfen\0x"[i]);
    g_n = 0u; cfg_console_char(&g_k, '\n'); CHECK("Nullbyte", strcmp(g_out, "ungueltig\r\n") == 0);
    g_dead_erase = 1;
    CHECK("loeschen", strcmp(type("loeschen ja"), "NICHT vollstaendig geloescht\r\n") == 0);
    g_dead_erase = -1;
    CHECK("loeschen", strcmp(type("loeschen ja"), "geloescht\r\n") == 0 && zero(&g_k.edit, sizeof g_k.edit) && cfg_load(&k_flash, &c) == CFG_E_RECORD);
    CHECK("Flash", g_misuse == 0u);
}

/* MAC-Adresse: ohne Angabe bleibt der Satz Fassung 2 (316 Byte), mit Angabe Fassung 3 (324 Byte) */
static void t_mac(void)
{
    static const uint8_t m[6] = { 0x02u, 0xEDu, 0x00u, 0x00u, 0x00u, 0x01u };
    edge_config_t        c = good(), d;
    uint8_t              r[CFG_RECORD_LEN], q[CFG_RECORD_LEN];
    uint32_t             i, b, bad = 0u, v;

    CHECK("MAC: ohne Angabe Fassung 2", cfg_record_len(&c) == CFG_RECORD_V2_LEN && cfg_encode(&c, 1u, r) == CFG_OK && r[4] == 2u && r[6] == 60u && r[7] == 1u && zero(r + 316, 8u));
    memcpy(c.mac, m, 6u);
    CHECK("MAC: Laenge", cfg_record_len(&c) == CFG_RECORD_V3_LEN && cfg_record_len(NULL) == CFG_RECORD_V2_LEN);
    CHECK("MAC: Satz Fassung 3", cfg_check(&c) == CFG_OK && cfg_encode(&c, 5u, r) == CFG_OK && r[4] == 3u && r[6] == 68u && r[7] == 1u && memcmp(r + 316, m, 6u) == 0 && r[322] == 0u && r[323] == 0u);
    CHECK("MAC: Rundlauf", cfg_decode(r, &d, NULL) == CFG_OK && same(&c, &d) && memcmp(d.mac, m, 6u) == 0);
    for (i = 0; i < CFG_RECORD_V3_LEN; i++) {                   /* jedes gekippte Bit faellt auf */
        for (b = 0; b < 8u; b++) {
            r[i] ^= (uint8_t)(1u << b);
            memset(&d, 0x55, sizeof d);
            bad += cfg_decode(r, &d, NULL) != CFG_OK && zero(&d, sizeof d);
            r[i] ^= (uint8_t)(1u << b);
        }
    }
    CHECK("MAC: alle Bitkipper erkannt", bad == CFG_RECORD_V3_LEN * 8u);
    c.mac[0] = 0x03u;
    CHECK("MAC: Gruppenadresse", cfg_check(&c) == CFG_E_MAC && cfg_encode(&c, 1u, r) == CFG_E_MAC && zero(r, sizeof r) && strcmp(cfg_err_name(CFG_E_MAC), "MAC") == 0);
    /* Fassung 3 mit Nulladresse, mit Rest in 322/323 oder mit falscher Laenge ist ungueltig, auch bei richtiger Pruefsumme */
    c = good(); memcpy(c.mac, m, 6u);
    for (i = 0; i < 4u; i++) {
        CHECK("MAC: gefaelscht", cfg_encode(&c, 1u, r) == CFG_OK);
        if (i == 0u) memset(r + 316, 0, 6u);
        if (i == 1u) r[322] = 1u;
        if (i == 2u) r[323] = 1u;
        if (i == 3u) r[316] = 0x01u;
        v = crc(r, CFG_RECORD_V3_LEN);
        for (b = 0; b < 4u; b++) r[12u + b] = (uint8_t)(v >> 8u * b);
        CHECK("MAC: gefaelscht abgelehnt", cfg_decode(r, &d, NULL) != CFG_OK && zero(&d, sizeof d));
    }
    /* Fassung 2 mit Rest hinter dem Satz bleibt lesbar (Flash-Rest, Satz wird nur bis 316 gelesen) */
    c = good();
    CHECK("MAC: Fassung 2 mit Rest dahinter", cfg_encode(&c, 1u, q) == CFG_OK && (memset(q + 316, 0xFF, 8u), cfg_decode(q, &d, NULL) == CFG_OK) && same(&c, &d));
    /* Fassung 3 mit Laenge 316 oder Fassung 2 mit Laenge 324 */
    c = good(); memcpy(c.mac, m, 6u);
    CHECK("MAC: Laenge passt zur Fassung", cfg_encode(&c, 1u, r) == CFG_OK && (r[6] = 60u, 1) && cfg_decode(r, &d, NULL) == CFG_E_RECORD);
}

static uint32_t g_restarts;
static void c_restart(void *ctx) { (void)ctx; g_restarts++; }

/* Optionen (Byte 22): Vorgabe aus, alte Saetze unveraendert, unbekannte Bits ungueltig, Konsole und Flash-Rundlauf */
static void t_options(void)
{
    uint8_t       r[CFG_RECORD_LEN];
    edge_config_t c = good(), d;
    uint32_t      v, k;

    CHECK("Option: Vorgabe aus", c.options == 0u && cfg_encode(&c, 1u, r) == CFG_OK && r[22] == 0u && r[23] == 0u);
    CHECK("Option: alter Satz bleibt lesbar", cfg_decode(r, &d, NULL) == CFG_OK && d.options == 0u);
    c.options = CFG_OPT_GAS;
    CHECK("Option: Gas im Satz", cfg_check(&c) == CFG_OK && cfg_encode(&c, 2u, r) == CFG_OK && r[22] == 1u && r[23] == 0u);
    CHECK("Option: Rundlauf", cfg_decode(r, &d, NULL) == CFG_OK && d.options == CFG_OPT_GAS && same(&c, &d));
    c.options = CFG_OPT_ALL;
    CHECK("Option: alle Bits im Satz", cfg_check(&c) == CFG_OK && cfg_encode(&c, 2u, r) == CFG_OK && r[22] == 255u && cfg_decode(r, &d, NULL) == CFG_OK && d.options == 255u && same(&c, &d));
    c.options = CFG_OPT_MGAS;
    CHECK("Option: nur Multigas", cfg_encode(&c, 2u, r) == CFG_OK && r[22] == 2u && cfg_decode(r, &d, NULL) == CFG_OK && d.options == 2u);
    for (k = 0u; k < 256u; k++) {                               /* alle Bits sind vergeben: nur "beides aus" ist unzulaessig */
        c.options = (uint8_t)k;
        CHECK("Option: jede Kombination", cfg_check(&c) == ((k & 12u) == 8u ? CFG_E_OPTION : CFG_OK));
    }
    c.options = CFG_OPT_IPV6;
    CHECK("Option: IPv6 im Satz", cfg_encode(&c, 2u, r) == CFG_OK && r[22] == 128u && r[23] == 0u && cfg_record_len(&c) == CFG_RECORD_V2_LEN && cfg_decode(r, &d, NULL) == CFG_OK && d.options == 128u);
    CHECK("Option: Name", strcmp(cfg_err_name(CFG_E_OPTION), "Option") == 0);
    /* Satz mit gesetztem Bit und gueltiger Pruefsumme, dann Byte 22 auf 0: Pruefsumme muss Byte 22 erfassen */
    c = good(); c.options = CFG_OPT_GAS;
    CHECK("Option: Satz", cfg_encode(&c, 3u, r) == CFG_OK);
    r[22] = 0u;
    CHECK("Option: Pruefsumme deckt Byte 22", cfg_decode(r, &d, NULL) == CFG_E_RECORD && zero(&d, sizeof d));
    (void)v;

    /* Konsole */
    g_left = ALWAYS;
    (void)cfg_erase(&k_flash);
    cfg_console_init(&g_k, &k_flash, c_puts, NULL);
    g_k.saved = c_saved;
    OK("land DE"); OK("leistung 10"); OK("ssid " SSID); OK("kennwort " PSK); OK("broker broker.example 1883"); OK("benutzer edge");
    OK("brokerkennwort " BPW); OK("knoten edge-test1"); OK("ip dhcp");
    CHECK("Konsole: Vorgabe aus", strstr(type("zeigen"), "Gassensor: aus") != NULL);
    OK("gassensor ein");
    CHECK("Konsole: ein im Entwurf", strstr(type("zeigen"), "Gassensor: ein") != NULL && g_k.edit.options == CFG_OPT_GAS);
    OK("multigas ein");
    CHECK("Konsole: Multigas als zweites Bit, beide zugleich", strstr(type("zeigen"), "Multigas: ein") != NULL && g_k.edit.options == (CFG_OPT_GAS | CFG_OPT_MGAS));
    BAD("multigas"); BAD("multigas an"); BAD("multigas ein aus");
    OK("multigas aus");
    CHECK("Konsole: Multigas aus laesst SGP30", g_k.edit.options == CFG_OPT_GAS && strstr(type("zeigen"), "Multigas: aus") != NULL);
    BAD("gassensor"); BAD("gassensor an"); BAD("gassensor EIN"); BAD("gassensor ein aus");
    CHECK("Konsole: Abgelehntes aendert nichts", g_k.edit.options == CFG_OPT_GAS);
    CHECK("Konsole: gespeichert mit Option", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == CFG_OPT_GAS);
    OK("gassensor aus");
    CHECK("Konsole: erst nach speichern wirksam", cfg_load(&k_flash, &d) == CFG_OK && d.options == CFG_OPT_GAS);
    OK("verwerfen");
    CHECK("Konsole: verwerfen stellt wieder her", g_k.edit.options == CFG_OPT_GAS);
    OK("gassensor aus");
    CHECK("Konsole: aus gespeichert", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == 0u);
    /* Neustart: Schalter als eigenes Bit, "neustart" sofort und nur ohne Angabe */
    CHECK("Konsole: Fernneustart aus", strstr(type("zeigen"), "Fernneustart: aus") != NULL);
    OK("fernneustart ein");
    CHECK("Konsole: Fernneustart ein", strstr(type("zeigen"), "Fernneustart: ein") != NULL && g_k.edit.options == CFG_OPT_RESTART);
    BAD("fernneustart"); BAD("fernneustart an"); BAD("fernneustart ein aus");
    CHECK("Konsole: gespeichert mit Fernneustart", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == 16u);
    BAD("neustart");                                           /* ohne Anschluss gibt es den Befehl nicht */
    g_k.restart = c_restart;
    BAD("neustart jetzt"); CHECK("Konsole: neustart nur ohne Angabe", g_restarts == 0u);
    OK("neustart"); CHECK("Konsole: neustart", g_restarts == 1u);
    OK("fernneustart aus"); OK("neustart"); CHECK("Konsole: neustart ohne Schalter", g_restarts == 2u && g_k.edit.options == 0u);
    CHECK("Konsole: Fernleistung aus", strstr(type("zeigen"), "Fernleistung MQTT: aus\r\nFernleistung Modbus: aus\r\n") != NULL);
    OK("fernleistung_mqtt ein");
    CHECK("Konsole: Fernleistung MQTT", strstr(type("zeigen"), "Fernleistung MQTT: ein\r\nFernleistung Modbus: aus\r\n") != NULL && g_k.edit.options == CFG_OPT_TXP_MQTT);
    OK("fernleistung_modbus ein"); BAD("fernleistung_modbus"); BAD("fernleistung_mqtt an"); BAD("fernleistung ein");
    CHECK("Konsole: gespeichert mit Fernleistung", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == 96u);
    OK("fernleistung_mqtt aus"); CHECK("Konsole: getrennte Schalter", g_k.edit.options == CFG_OPT_TXP_MODBUS); OK("fernleistung_modbus aus");
    CHECK("Konsole: IPv6 aus", strstr(type("zeigen"), "IPv6: aus\r\n") != NULL);
    OK("ipv6 ein"); BAD("ipv6"); BAD("ipv6 an"); BAD("ipv6 fe80::1");
    CHECK("Konsole: IPv6 ein", strstr(type("zeigen"), "IPv6: ein\r\n") != NULL && g_k.edit.options == CFG_OPT_IPV6);
    CHECK("Konsole: gespeichert mit IPv6", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == 128u);
    OK("ipv6 aus"); CHECK("Konsole: IPv6 wieder aus", g_k.edit.options == 0u);
    /* mac */
    OK("mac 02:ED:00:00:00:01");
    CHECK("Konsole: mac im Entwurf", strstr(type("zeigen"), "MAC: 02:ED:00:00:00:01\r\n") != NULL && g_k.edit.mac[0] == 0x02u && g_k.edit.mac[5] == 0x01u);
    OK("mac aa-bb-cc-dd-ee-0f");
    CHECK("Konsole: mac mit Bindestrich und Kleinbuchstaben", strstr(type("zeigen"), "MAC: AA:BB:CC:DD:EE:0F\r\n") != NULL);
    BAD("mac"); BAD("mac 01:00:5e:00:00:01"); BAD("mac 00:00:00:00:00:00"); BAD("mac 02:ED:00:00:00"); BAD("mac 02:ED:00:00:00:0G"); BAD("mac 02:ED:00:00:00:01:02");
    BAD("mac 02ED00000001"); BAD("mac 2:ED:00:00:00:01"); BAD("mac 02:ED:00:00:00:01 x");
    CHECK("Konsole: Abgelehntes aendert nichts", g_k.edit.mac[0] == 0xAAu && g_k.edit.mac[5] == 0x0Fu);
    CHECK("Konsole: gespeichert mit MAC", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.mac[0] == 0xAAu && d.mac[5] == 0x0Fu);
    OK("mac chip");
    CHECK("Konsole: mac chip", strstr(type("zeigen"), "MAC: Chip\r\n") != NULL && zero(g_k.edit.mac, 6u));
    CHECK("Konsole: ohne MAC wieder Fassung 2", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && zero(d.mac, 6u));
    /* version */
    CHECK("version: Kennung", strstr(type("version"), "Firmware: " EDGE_VERSION_TAG "\r\n") != NULL);
    CHECK("version: Datensatz und Funktionen", strstr(g_out, "Datensatz: Fassung 2\r\n") != NULL && strstr(g_out, "Funktionen: gassensor multigas mac modbus led fernneustart fernleistung sensoren ipv6 statusled\r\n") != NULL);
    CHECK("version: Form", strcmp(EDGE_VERSION_TAG, "EDGENODE-FW/" EDGE_VERSION_STRING) == 0);
    CHECK("version: Zahlen passen zum Text", EDGE_VERSION_STRING[0] == (char)('0' + EDGE_VERSION_MAJOR));
    CHECK("version: nur ein Befehl ohne Argument", strstr(type("version x"), "Firmware:") != NULL);   /* Argumente werden ignoriert */
    CHECK("Option: Flash", g_misuse == 0u);
}

/* Betriebsarten: MQTT und Modbus einzeln oder zusammen, Broker nur mit MQTT Pflicht */
static void t_protocols(void)
{
    static const struct { uint8_t opt; int broker; cfg_err_t e; } t[] = {
        { 0u, 1, CFG_OK }, { 0u, 0, CFG_E_HOST }, { CFG_OPT_MODBUS, 1, CFG_OK }, { CFG_OPT_MODBUS, 0, CFG_E_HOST },
        { CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF, 1, CFG_OK }, { CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF, 0, CFG_OK },
        { CFG_OPT_MQTT_OFF, 1, CFG_E_OPTION }, { CFG_OPT_MQTT_OFF, 0, CFG_E_OPTION }
    };
    edge_config_t c, d;
    uint8_t       r[CFG_RECORD_LEN];
    uint32_t      i;

    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        c = good(); c.options = t[i].opt;
        if (!t[i].broker) { memset(c.host, 0, sizeof c.host); memset(c.user, 0, sizeof c.user); memset(c.pass, 0, sizeof c.pass); c.port = 0u; }
        CHECK("Betriebsart", cfg_check(&c) == t[i].e && cfg_encode(&c, 1u, r) == t[i].e);
        if (t[i].e == CFG_OK) CHECK("Betriebsart: Rundlauf", r[22] == t[i].opt && r[4] == 2u && cfg_decode(r, &d, NULL) == CFG_OK && same(&c, &d));
    }
    c = good(); c.options = CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF;               /* eingetragener Broker wird weiter geprueft */
    c.port = 0u; CHECK("nur Modbus: Port", cfg_check(&c) == CFG_E_PORT);
    c = good(); c.options = CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF; memset(c.host, 0, sizeof c.host);
    CHECK("nur Modbus: Port ohne Broker", cfg_check(&c) == CFG_E_HOST);
    strcpy(c.host, "a..b"); CHECK("nur Modbus: Name", cfg_check(&c) == CFG_E_HOST);
    memset(c.host, 0, sizeof c.host); c.port = 0u;
    fixed(&c, "192.0.2.50", "255.255.255.0", "0.0.0.0", "0.0.0.0");
    CHECK("nur Modbus: feste Adresse ohne DNS", cfg_check(&c) == CFG_OK);
    strcpy(c.host, "broker.example"); c.port = 1883u;
    CHECK("Name braucht DNS", cfg_check(&c) == CFG_E_IP);

    g_left = ALWAYS;
    (void)cfg_erase(&k_flash);
    cfg_console_init(&g_k, &k_flash, c_puts, NULL);
    OK("land DE"); OK("leistung 10"); OK("ssid " SSID); OK("kennwort " PSK); OK("knoten edge-test1"); OK("ip dhcp");
    CHECK("Konsole: Vorgabe", strstr(type("zeigen"), "MQTT: ein\r\nModbus: aus\r\n") != NULL);
    CHECK("Konsole: Broker fehlt", strcmp(type("speichern"), "nicht gespeichert: Broker\r\n") == 0);
    OK("mqtt aus");
    CHECK("Konsole: beides aus", strcmp(type("speichern"), "nicht gespeichert: Option\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_E_RECORD);
    OK("modbus ein");
    CHECK("Konsole: nur Modbus", strstr(type("zeigen"), "MQTT: aus\r\nModbus: ein\r\n") != NULL && strstr(g_out, "\nvollstaendig") != NULL);
    CHECK("Konsole: nur Modbus gespeichert", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == 12u && d.host[0] == '\0');
    BAD("mqtt"); BAD("mqtt an"); BAD("mqtt AUS"); BAD("modbus"); BAD("modbus 1"); BAD("modbus ein aus");
    CHECK("Konsole: Abgelehntes aendert nichts", g_k.edit.options == 12u);
    OK("mqtt ein"); OK("broker broker.example 1883"); OK("benutzer edge"); OK("brokerkennwort " BPW); OK("gassensor ein");
    CHECK("Konsole: beides", strcmp(type("speichern"), "gespeichert\r\n") == 0 && cfg_load(&k_flash, &d) == CFG_OK && d.options == 5u && contains(g_mem, sizeof g_mem, BPW));
    OK("broker");
    CHECK("Konsole: broker ohne Angabe loescht alles dazu", zero(g_k.edit.host, sizeof d.host) && zero(g_k.edit.user, sizeof d.user) && zero(g_k.edit.pass, sizeof d.pass) && g_k.edit.port == 0u);
    CHECK("Konsole: mit MQTT weiter Pflicht", strcmp(type("speichern"), "nicht gespeichert: Broker\r\n") == 0);
    OK("mqtt aus");
    CHECK("Konsole: altes Kennwort ist aus dem Flash", strcmp(type("speichern"), "gespeichert\r\n") == 0 && !contains(g_mem, sizeof g_mem, BPW) && !contains(g_mem, sizeof g_mem, "broker.example"));
    CHECK("Flash", g_misuse == 0u);
}

static int load(const char *path, edge_config_t *c)
{
    uint8_t r[CFG_RECORD_LEN + 1u] = { 0 };
    FILE   *f = fopen(path, "rb");
    size_t  n = f != NULL ? fread(r, 1, sizeof r, f) : 0u;

    if (f != NULL) fclose(f);
    return (n == CFG_RECORD_V2_LEN || n == CFG_RECORD_V3_LEN) && cfg_decode(r, c, NULL) == CFG_OK;
}

int main(int argc, char **argv)
{
    edge_config_t c, want = good();

    t_check();
    t_power();
    t_record();
    t_forged();
    t_store();
    t_console();
    t_options();
    t_mac();
    t_protocols();
    if (argc >= 3) {                                            /* Datensaetze aus dem Werkzeug: DHCP und feste Adresse */
        CHECK("Werkzeug", load(argv[1], &c) && same(&c, &want));
        fixed(&want, "192.0.2.50", "255.255.255.0", "192.0.2.1", "192.0.2.1");
        want.user[0] = '\0'; memset(want.user, 0, sizeof want.user); memset(want.pass, 0, sizeof want.pass);
        CHECK("Werkzeug", load(argv[2], &c) && same(&c, &want));
        if (argc >= 4) {                                        /* dritter Satz: wie der erste, mit gassensor = ein */
            want = good(); want.options = CFG_OPT_GAS;
            CHECK("Werkzeug: Gassensor", load(argv[3], &c) && same(&c, &want));
        }
        if (argc >= 6) {                                        /* fuenfter Satz: nur Modbus, ohne Broker */
            want = good(); want.options = CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF;
            memset(want.host, 0, sizeof want.host); memset(want.user, 0, sizeof want.user); memset(want.pass, 0, sizeof want.pass); want.port = 0u;
            CHECK("Werkzeug: nur Modbus", load(argv[5], &c) && same(&c, &want));
        }
        if (argc >= 7) {                                        /* sechster Satz: wie der erste, mit fernneustart = ein */
            want = good(); want.options = CFG_OPT_RESTART;
            CHECK("Werkzeug: Fernneustart", load(argv[6], &c) && same(&c, &want));
        }
        if (argc >= 8) {                                        /* siebter Satz: Sendeleistung ueber beide Wege */
            want = good(); want.options = CFG_OPT_TXP_MQTT | CFG_OPT_TXP_MODBUS;
            CHECK("Werkzeug: Fernleistung", load(argv[7], &c) && same(&c, &want));
        }
        if (argc >= 5) {                                        /* vierter Satz: wie der erste, mit MAC-Adresse 02:ED:00:00:00:01 */
            static const uint8_t m[6] = { 0x02u, 0xEDu, 0x00u, 0x00u, 0x00u, 0x01u };

            want = good(); memcpy(want.mac, m, 6u);
            CHECK("Werkzeug: MAC", load(argv[4], &c) && same(&c, &want));
        }
    }
    printf("edge_config: %d bestanden, %d fehlgeschlagen%s\n", t_pass, t_fail, argc >= 3 ? "" : " (ohne Werkzeug)");
    return t_fail != 0;
}
