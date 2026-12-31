/* config_console.c - siehe config_console.h */
#include <stddef.h>
#include <string.h>
#include "config_console.h"
#include "edge_version.h"

static void say(cfg_console_t *k, const char *s) { k->puts(k->ctx, s); }

void cfg_console_init(cfg_console_t *k, const cfg_flash_t *flash, void (*puts)(void *, const char *), void *ctx)
{
    memset(k, 0, sizeof *k);
    k->flash = flash;
    k->puts = puts;
    k->ctx = ctx;
    (void)cfg_load(flash, &k->edit);
}

/* Text ganz uebernehmen oder gar nicht */
static int set_text(char *dst, uint32_t max, const char *s)
{
    size_t n = strlen(s);

    if (n > max) {
        return 0;
    }
    cfg_wipe(dst, max + 1u);
    memcpy(dst, s, n);
    return 1;
}

/* Dezimalzahl 1 bis max, 0 = keine */
static uint32_t number(const char *s, uint32_t max)
{
    uint32_t v = 0u;

    if (*s == '\0') {
        return 0u;
    }
    for (; *s != '\0'; s++) {
        if (*s < '0' || *s > '9' || v > max) {
            return 0u;
        }
        v = v * 10u + (uint32_t)(*s - '0');
    }
    return v <= max ? v : 0u;
}

/* Trennt das naechste Wort ab und gibt den Rest zurueck */
static char *word(char *s)
{
    while (*s != '\0' && *s != ' ') {
        s++;
    }
    if (*s == ' ') {
        *s++ = '\0';
    }
    return s;
}

static int set_ip(edge_config_t *c, char *a)
{
    edge_config_t t;
    char         *m, *g, *d;
    int           ok;

    memset(&t, 0, sizeof t);
    if (strcmp(a, "dhcp") == 0) {
        t.ip_mode = CFG_IP_DHCP;
        ok = 1;
    } else {
        m = word(a);
        g = word(m);
        d = word(g);
        ok = cfg_parse_ip(a, t.ip) && cfg_parse_ip(m, t.mask) && cfg_parse_ip(g, t.gw) && cfg_parse_ip(d, t.dns);
        t.ip_mode = CFG_IP_STATIC;
    }
    if (ok) {
        c->ip_mode = t.ip_mode;
        memcpy(c->ip, t.ip, 4u);
        memcpy(c->mask, t.mask, 4u);
        memcpy(c->gw, t.gw, 4u);
        memcpy(c->dns, t.dns, 4u);
    }
    return ok;
}

static void state(cfg_console_t *k, const char *name, int set)
{
    say(k, name);
    say(k, set ? ": gesetzt\r\n" : ": fehlt\r\n");
}

/* "aa:bb:cc:dd:ee:ff" (auch mit '-') nach out; 1 = gueltige Schreibweise (Pruefung der Adresse macht cfg_check) */
static int parse_mac(const char *s, uint8_t out[6])
{
    uint32_t i, j, v;

    for (i = 0u; i < 6u; i++) {
        for (v = j = 0u; j < 2u; j++, s++) {
            char ch = *s;

            if (ch >= '0' && ch <= '9') {
                v = v * 16u + (uint32_t)(ch - '0');
            } else if (ch >= 'a' && ch <= 'f') {
                v = v * 16u + (uint32_t)(ch - 'a') + 10u;
            } else if (ch >= 'A' && ch <= 'F') {
                v = v * 16u + (uint32_t)(ch - 'A') + 10u;
            } else {
                return 0;
            }
        }
        out[i] = (uint8_t)v;
        if (i < 5u && *s != ':' && *s != '-') {
            return 0;
        }
        if (i < 5u) {
            s++;
        }
    }
    return *s == '\0';
}

static void show_mac(cfg_console_t *k, const uint8_t m[6])
{
    static const char hex[] = "0123456789ABCDEF";
    char              t[3];
    uint32_t          i;

    if ((m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) == 0u) {
        say(k, "MAC: Chip\r\n");
        return;
    }
    say(k, "MAC: ");
    t[2] = '\0';
    for (i = 0u; i < 6u; i++) {
        t[0] = hex[m[i] >> 4];
        t[1] = hex[m[i] & 15u];
        say(k, t);
        say(k, i < 5u ? ":" : "\r\n");
    }
}

static void show(cfg_console_t *k)
{
    const edge_config_t *c = &k->edit;
    cfg_err_t            e = cfg_check(c);

    say(k, "Land: ");
    say(k, c->country[0] != '\0' ? c->country : "fehlt");
    say(k, "\r\n");
    state(k, "Leistung", c->tx_dbm > 0);
    state(k, "Knoten", c->node[0] != '\0');
    state(k, "SSID", c->ssid[0] != '\0');
    state(k, "Kennwort", c->psk[0] != '\0');
    state(k, "Broker", c->host[0] != '\0');
    state(k, "Anmeldung", c->user[0] != '\0');
    say(k, c->ip_mode == CFG_IP_DHCP ? "IP: dhcp\r\n" : c->ip_mode == CFG_IP_STATIC ? "IP: fest\r\n" : "IP: fehlt\r\n");
    say(k, (c->options & CFG_OPT_GAS) != 0u ? "Gassensor: ein\r\n" : "Gassensor: aus\r\n");
    say(k, (c->options & CFG_OPT_MGAS) != 0u ? "Multigas: ein\r\n" : "Multigas: aus\r\n");
    say(k, (c->options & CFG_OPT_MQTT_OFF) == 0u ? "MQTT: ein\r\n" : "MQTT: aus\r\n");
    say(k, (c->options & CFG_OPT_MODBUS) != 0u ? "Modbus: ein\r\n" : "Modbus: aus\r\n");
    say(k, (c->options & CFG_OPT_RESTART) != 0u ? "Fernneustart: ein\r\n" : "Fernneustart: aus\r\n");
    say(k, (c->options & CFG_OPT_TXP_MQTT) != 0u ? "Fernleistung MQTT: ein\r\n" : "Fernleistung MQTT: aus\r\n");
    say(k, (c->options & CFG_OPT_TXP_MODBUS) != 0u ? "Fernleistung Modbus: ein\r\n" : "Fernleistung Modbus: aus\r\n");
    say(k, (c->options & CFG_OPT_IPV6) != 0u ? "IPv6: ein\r\n" : "IPv6: aus\r\n");
    show_mac(k, c->mac);
    if (e == CFG_OK) {
        say(k, "vollstaendig\r\n");
    } else {
        say(k, "unvollstaendig: ");
        say(k, cfg_err_name(e));
        say(k, "\r\n");
    }
}

static void save(cfg_console_t *k)
{
    cfg_err_t e = cfg_check(&k->edit);
    int       stopped = 0;

    if (e == CFG_OK && k->before != NULL) {
        stopped = 1;
        k->before(k->ctx);                      /* Loeschen im Flash haelt den Prozessor an: vorher Netz beenden */
    }
    e = cfg_save(k->flash, &k->edit);

    if (e != CFG_OK) {
        say(k, "nicht gespeichert: ");
        say(k, cfg_err_name(e));
        say(k, "\r\n");
        if (stopped && k->saved != NULL) {
            k->saved(k->ctx);                   /* Netz mit dem weiter gueltigen Stand wieder starten */
        }
        return;
    }
    say(k, "gespeichert\r\n");
    if (k->saved != NULL) {
        k->saved(k->ctx);
    }
}

/* "ein" oder "aus". inverted: Das Bit bedeutet "aus". */
static int set_option(edge_config_t *c, const char *a, unsigned bit, int inverted)
{
    int on = strcmp(a, "ein") == 0;

    if (!on && strcmp(a, "aus") != 0) {
        return 0;
    }
    c->options = (uint8_t)(on != inverted ? c->options | bit : c->options & ~bit);
    return 1;
}

static int command(cfg_console_t *k, char *s)
{
    edge_config_t *c = &k->edit;
    char          *a = word(s), *b;
    uint32_t       v;

    if (strcmp(s, "land") == 0) {
        if (strlen(a) != 2u) {
            return 0;
        }
        return set_text(c->country, 2u, a);
    }
    if (strcmp(s, "leistung") == 0) {
        v = number(a, 127u);
        if (v == 0u) {
            return 0;
        }
        c->tx_dbm = (int8_t)v;
        return 1;
    }
    if (strcmp(s, "knoten") == 0) {
        return *a != '\0' && set_text(c->node, CFG_NODE_MAX, a);
    }
    if (strcmp(s, "ssid") == 0) {
        return *a != '\0' && set_text(c->ssid, CFG_SSID_MAX, a);
    }
    if (strcmp(s, "kennwort") == 0) {
        return strlen(a) >= CFG_PSK_MIN && set_text(c->psk, CFG_PSK_MAX, a);
    }
    if (strcmp(s, "broker") == 0) {
        if (*a == '\0') {                       /* ohne Angabe: Broker samt Anmeldung vergessen */
            cfg_wipe(c->host, (uint32_t)sizeof c->host);
            cfg_wipe(c->user, (uint32_t)sizeof c->user);
            cfg_wipe(c->pass, (uint32_t)sizeof c->pass);
            c->port = 0u;
            return 1;
        }
        b = word(a);
        v = number(b, 65535u);
        if (v == 0u || *a == '\0' || !set_text(c->host, CFG_HOST_MAX, a)) {
            return 0;
        }
        c->port = (uint16_t)v;
        return 1;
    }
    if (strcmp(s, "benutzer") == 0) {
        return set_text(c->user, CFG_USER_MAX, a);
    }
    if (strcmp(s, "brokerkennwort") == 0) {
        return set_text(c->pass, CFG_PASS_MAX, a);
    }
    if (strcmp(s, "ip") == 0) {
        return set_ip(c, a);
    }
    if (strcmp(s, "gassensor") == 0) {
        return set_option(c, a, CFG_OPT_GAS, 0);
    }
    if (strcmp(s, "multigas") == 0) {
        return set_option(c, a, CFG_OPT_MGAS, 0);
    }
    if (strcmp(s, "modbus") == 0) {
        return set_option(c, a, CFG_OPT_MODBUS, 0);
    }
    if (strcmp(s, "mqtt") == 0) {
        return set_option(c, a, CFG_OPT_MQTT_OFF, 1);
    }
    if (strcmp(s, "fernneustart") == 0) {
        return set_option(c, a, CFG_OPT_RESTART, 0);
    }
    if (strcmp(s, "fernleistung_mqtt") == 0) {
        return set_option(c, a, CFG_OPT_TXP_MQTT, 0);
    }
    if (strcmp(s, "fernleistung_modbus") == 0) {
        return set_option(c, a, CFG_OPT_TXP_MODBUS, 0);
    }
    if (strcmp(s, "ipv6") == 0) {
        return set_option(c, a, CFG_OPT_IPV6, 0);
    }
    if (strcmp(s, "mac") == 0) {
        uint8_t m[6];

        if (strcmp(a, "chip") == 0) {
            memset(c->mac, 0, 6u);
            return 1;
        }
        if (parse_mac(a, m) && (m[0] & 1u) == 0u && (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0u) {
            memcpy(c->mac, m, 6u);
            return 1;
        }
        return 0;
    }
    if (strcmp(s, "version") == 0) {
        say(k, "Firmware: " EDGE_VERSION_TAG "\r\n");
        say(k, "Datensatz: Fassung 2\r\n");
        say(k, "Funktionen: " EDGE_FEATURES "\r\n");
        return 2;
    }
    if (strcmp(s, "zeigen") == 0) {
        show(k);
        return 2;
    }
    if (strcmp(s, "speichern") == 0) {
        save(k);
        return 2;
    }
    if (strcmp(s, "verwerfen") == 0) {
        (void)cfg_load(k->flash, c);
        return 1;
    }
    if (strcmp(s, "loeschen") == 0 && strcmp(a, "ja") == 0) {
        cfg_wipe(c, (uint32_t)sizeof *c);
        if (k->before != NULL) {
            k->before(k->ctx);
        }
        say(k, cfg_erase(k->flash) == 0 ? "geloescht\r\n" : "NICHT vollstaendig geloescht\r\n");
        if (k->saved != NULL) {
            k->saved(k->ctx);
        }
        return 2;
    }
    if (strcmp(s, "status") == 0 && k->status != NULL) {
        k->status(k->ctx);
        return 2;
    }
    if (strcmp(s, "entsperren") == 0 && k->unlock != NULL) {
        k->unlock(k->ctx);
        return 1;
    }
    if (strcmp(s, "neustart") == 0 && *a == '\0' && k->restart != NULL) {
        k->restart(k->ctx);
        return 1;
    }
    return 0;
}

void cfg_console_char(cfg_console_t *k, char c)
{
    int r;

    if (c != '\r' && c != '\n') {
        if (k->n < CON_LINE_MAX) {
            k->line[k->n++] = c;
        } else {
            k->skip = 1u;
        }
        return;
    }
    if (k->n != 0u) {
        k->line[k->n] = '\0';
        r = k->skip || memchr(k->line, '\0', k->n) != NULL ? 0 : command(k, k->line);
        if (r != 2) {
            say(k, r ? "ok\r\n" : "ungueltig\r\n");
        }
    }
    cfg_wipe(k->line, (uint32_t)sizeof k->line);
    k->n = 0u;
    k->skip = 0u;
}
