/*
 * modbus_socket.c - bietet den echten Protokollkern (modbus_pdu.c) ueber einen Linux-Socket an, fuer den Trockenlauf von
 * tools/modbus_probe.py. Verbindungsregeln wie in firmware/net/modbus_tcp.c nachgebildet; geprueft wird die Firmware selbst
 * in test_edge_net.c. Die Sendeleistung laeuft mit TXP_SPEED-facher Zeit, Werte unter 5 dBm scheitern. Aufruf: modbus_socket <port>, nur 127.0.0.1. Endet nach 120 s von selbst.
 */
#define _DEFAULT_SOURCE
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "modbus_pdu.h"

#define TXP_SPEED 20u

typedef struct { int fd; uint32_t n; uint64_t rx, part; uint8_t b[260]; } conn_t;

static uint64_t now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}

static void drop(int fd)
{
    struct linger l = { 1, 0 };
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &l, sizeof l);
    close(fd);
}

int main(int argc, char **argv)
{
    mb_values_t v = { .valid = MB_V_CLIMATE | MB_V_ACC | MB_V_MAG | MB_V_PRESS | MB_V_GYRO | MB_V_RSSI, .temp_tenth_c = -56, .hum_tenth_pct = 473, .acc_mg = { 12, -7, 1003 },
                      .mag_mG = { -212, 70000, -70000 }, .age_s = 1, .press_tenth_hpa = 10132, .gyr_tenth_dps = { -3, 20000, 5 }, .rssi_dbm = -52, .keys = { 3, 65535 } };
    led_ctl_t   led;
    txp_ctl_t   txp;
    txp_in_t    in = { 1, 1, 0, 0, 0 };
    conn_t      c[2] = { { .fd = -1 }, { .fd = -1 } };
    struct sockaddr_in a = { .sin_family = AF_INET };
    int      s = socket(AF_INET, SOCK_STREAM, 0), one = 1, i;
    uint64_t t0 = now(), t;

    signal(SIGPIPE, SIG_IGN);
    led_ctl_init(&led);
    txp_begin(&txp, 54u, 0, 1);
    a.sin_port = htons((uint16_t)(argc > 1 ? atoi(argv[1]) : 1502));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 4) != 0) {
        perror("modbus_socket");
        return 1;
    }
    while ((t = now()) - t0 < 120000u) {
        struct pollfd p[3] = { { s, POLLIN, 0 }, { c[0].fd, POLLIN, 0 }, { c[1].fd, POLLIN, 0 } };

        poll(p, 3, 50);
        t = now();
        v.uptime_s = TXP_LOCK_S + (uint32_t)((t - t0) / 1000u);
        in.link = in.ok = txp.target >= 20u;
        in.read = txp.target;
        (void)txp_step(&txp, (uint32_t)(t - t0) * TXP_SPEED, &in);
        for (i = 0; i < 2; i++) {
            conn_t *k = &c[i];
            ssize_t r;
            int     bad = 0;

            if (k->fd < 0) continue;
            if (p[i + 1].revents != 0) {
                r = recv(k->fd, k->b + k->n, sizeof k->b - k->n, 0);
                if (r <= 0) { close(k->fd); k->fd = -1; continue; }
                if (k->n == 0u) k->part = t;
                k->rx = t;
                k->n += (uint32_t)r;
                while (k->n >= 6u && !bad) {
                    uint32_t len = (uint32_t)k->b[4] << 8 | k->b[5], m;
                    uint8_t  o[260];

                    if (k->b[2] != 0u || k->b[3] != 0u || len < 2u || len > 254u) { bad = 1; break; }
                    if (k->n < 6u + len) break;
                    m = modbus_pdu(&v, &led, NULL, &txp, k->b + 7, len - 1u, o + 7);
                    memcpy(o, k->b, 4u);
                    o[4] = (uint8_t)((m + 1u) >> 8); o[5] = (uint8_t)(m + 1u); o[6] = k->b[6];
                    bad = send(k->fd, o, 7u + m, 0) != (ssize_t)(7u + m);
                    in.acks += !bad;
                    k->n -= 6u + len;
                    memmove(k->b, k->b + 6u + len, k->n);
                    k->part = t;
                }
            }
            if (bad || t - k->rx >= 120000u || (k->n != 0u && t - k->part >= 5000u)) { drop(k->fd); k->fd = -1; }
        }
        if ((p[0].revents & POLLIN) != 0) {
            int     fd = accept(s, NULL, NULL);
            conn_t *k = c[0].fd < 0 ? &c[0] : c[1].fd < 0 ? &c[1] : c[0].rx <= c[1].rx ? &c[0] : &c[1];

            if (fd < 0) continue;
            if (k->fd >= 0 && t - k->rx < 10000u) { drop(fd); continue; }
            if (k->fd >= 0) drop(k->fd);
            k->fd = fd; k->n = 0u; k->rx = t;
        }
    }
    return 0;
}
