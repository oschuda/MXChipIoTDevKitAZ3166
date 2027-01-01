#!/usr/bin/env python3
"""Gegenprobe fuer firmware/sys, die Hardwareschichten und phase2_main.cpp: Fehler absichtlich einbauen, Test muss rot werden.

    python3 tests/host/gegenprobe_sys.py [Teil des Namens]

Arbeitet nur in einem temporaeren Ordner, die Quellen bleiben unveraendert. Kein Board. Braucht gcc, g++, python3.
test_sys.c endet dabei beim ersten roten Punkt (EDGE_FAIL_FAST), das verkuerzt den Lauf und aendert am Ergebnis nichts.
"""
import concurrent.futures
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
SY, HW, CF = "firmware/sys/", "firmware/platform/stm32f412rg/", "firmware/app/config/"
P2 = "firmware/app/phase2/phase2_main.cpp"
SL, AL = "firmware/app/phase2/phase2_slots.c", "firmware/app/phase2/app_logic.c"
DRV = "firmware/drivers/bcm43362/"
IPP, MBT = "firmware/net/ip_port.c", "firmware/net/modbus_tcp.c"

# (Name, Datei, alter Text (genau einmal), neuer Text, Test)
M = [
    # Ringpuffer und serieller Empfang
    ("ring-voll", SY + "sys_ring.c", "((h + 1u) & (SYS_RING_SIZE - 1u)) == (t", "((h + 2u) & (SYS_RING_SIZE - 1u)) == (t", "sys"),
    ("ring-overrun", SY + "sys_ring.c", "r->overrun++;\n        return -1;", "return -1;", "sys"),
    ("ring-loeschen", SY + "sys_ring.c", "r->buf[t & (SYS_RING_SIZE - 1u)] = 0u;", ";", "sys"),
    ("uart-fehler-zaehlen", HW + "sys_uart_rx.c", "else g_ring->overrun++;", "else { }", "hw"),
    ("uart-fehlerzeichen", HW + "sys_uart_rx.c", "if ((sr & ((1u << 1) | (1u << 2) | (1u << 3))) == 0u)", "if (1)", "hw"),
    ("uart-ohne-interrupt", HW + "sys_uart_rx.c", "(1u << 2) | (1u << 5);", "(1u << 2);", "hw"),
    ("uart-nvic", HW + "sys_uart_rx.c", "1u << (71u - 64u)", "1u << (70u - 64u)", "hw"),
    # Konsole
    ("konsole-status", CF + "config_console.c", '"status") == 0', '"statuz") == 0', "sys"),
    ("konsole-vor-speichern", CF + "config_console.c", "k->before(k->ctx);                      /*", ";                      /*", "sys"),
    ("konsole-nach-fehler", CF + "config_console.c", "k->saved(k->ctx);                   /*", ";                   /*", "sys"),
    ("konsole-vor-loeschen", CF + "config_console.c", "            k->before(k->ctx);\n        }\n        say(k, cfg_erase", "            ;\n        }\n        say(k, cfg_erase", "sys"),
    # Flash-Budget, portabel
    ("budget-luecke", SY + "sys_flash.c", "m->max_gap_us / 1000u > SYS_FLASH_GAP_MS ||", "", "sys"),
    ("budget-dauer", SY + "sys_flash.c", "|| m->total_us / 1000u > SYS_FLASH_ABORT_MS", "", "sys"),
    ("budget-abbruch", SY + "sys_flash.c", "return (rc != 0 || m.aborted) ? -1 : 0;", "return rc != 0 ? -1 : 0;", "sys"),
    ("budget-haelt", SY + "sys_flash.c", "f->budget_ok = 0u;\n    }", "}", "sys"),
    ("flash-ruecklesen", SY + "sys_flash.c", "if (chk[k] != buf[i + k]) return -1;", "if (chk[k] != chk[k]) return -1;", "sys"),
    # Flash-Hardwareschicht
    ("flash-kein-tritt", HW + "sys_flash_stm32.c", "        IWDG_KR = 0xAAAAu;\n        if (now - *last", "        if (now - *last", "hw"),
    ("flash-keine-frist", HW + "sys_flash_stm32.c", "if (now - t0 > limit_cycles) return 1u;", "if (limit_cycles == 0u) return 1u;", "hw"),
    ("flash-fremder-sektor", HW + "sys_flash_stm32.c", "if (sector < 10u || sector > 11u) return -1;                                 /*", "if (sector > 11u) return -1;                                 /*", "hw"),
    ("flash-cache-reset", HW + "sys_flash_stm32.c", "uint32_t off = acr & ~((1u << 9) | (1u << 10));", "uint32_t off = acr;", "hw"),
    ("flash-mit-cache", HW + "sys_flash_stm32.c", "FL_ACR = acr & ~((1u << 9) | (1u << 10));                                    /*", "FL_ACR = acr;                                    /*", "hw"),
    ("flash-interrupts-offen", HW + "sys_flash_stm32.c", "    IRQ_SAVE(primask);\n    acr = FL_ACR;\n    FL_ACR = acr & ~((1u << 9) | (1u << 10));                                    /*",
     "    primask = 0u;\n    acr = FL_ACR;\n    FL_ACR = acr & ~((1u << 9) | (1u << 10));                                    /*", "hw"),
    ("flash-offen-gelassen", HW + "sys_flash_stm32.c", "SYS_HW_CPU_MHZ);\n    lock();\n    fill(m, total, gap, ab);\n    return (ab & 2u) ? -1 : 0;\n}\nstatic int h_program",
     "SYS_HW_CPU_MHZ);\n    fill(m, total, gap, ab);\n    return (ab & 2u) ? -1 : 0;\n}\nstatic int h_program", "hw"),
    ("flash-fehlerbits", HW + "sys_flash_stm32.c", "fill(m, total, gap, ab);\n    return (ab & 2u) ? -1 : 0;\n}\nstatic int h_program",
     "fill(m, total, gap, ab);\n    return 0;\n}\nstatic int h_program", "hw"),
    # SDIO, DMA und Karteninterrupt
    ("sdio-sdioen", HW + "sys_sdio_stm32.c", "S_DCTRL = 1u << 11;                                                          /*", "S_DCTRL = 0u;                                                          /*", "hw"),
    ("sdio-irq-verschluckt", HW + "sys_sdio_stm32.c", "    S_DLEN = len;\n    S_ICR = 0xFFFFFFFFu & ~SDIOIT;", "    S_DLEN = len;\n    S_ICR = 0xFFFFFFFFu;", "hw"),
    ("sdio-irq-bleibt", HW + "sys_sdio_stm32.c", "S_ICR = SDIOIT;                                                              /*", ";                                                              /*", "hw"),
    ("sdio-irq-nie", HW + "sys_sdio_stm32.c", "if ((S_STA & SDIOIT) == 0u) return 0;", "return 0;", "hw"),
    ("sdio-dma-richtung", HW + "sys_sdio_stm32.c", "(wr ? 1u << 6 : 0u)", "(wr ? 0u : 1u << 6)", "hw"),
    ("sdio-ohne-pfctrl", HW + "sys_sdio_stm32.c", "| 1u << 5;   /*", ";   /*", "hw"),
    ("sdio-datenfehler", HW + "sys_sdio_stm32.c", "if (s & DATAERR) { g_err = (s & DATAERR) | lines_low() << 16; data_off(); return -1; }", "", "hw"),
    ("sdio-dmafehler", HW + "sys_sdio_stm32.c", "return rc ? -1 : 0;\n}\nstatic int h_wide4", "return 0;\n}\nstatic int h_wide4", "hw"),
    ("sdio-suche-merken", HW + "sys_sdio_stm32.c", "g_en.st = 0u; g_en.n = 0u;                                                  /*", ";                                                  /*", "hw"),
    ("sdio-r5", HW + "sys_sdio_stm32.c", "return (g_resp & R5_ERR) ? -1 : 0;", "return 0;", "hw"),
    ("sdio-laenge", SY + "sys_sdio.c", "return (len & (len - 1u)) == 0u;", "return 1;", "sys"),
    ("sdio-zurueckkopieren", SY + "sys_sdio.c", "if (rc == 0 && !wr) for", "if (rc == 0 && wr) for", "sys"),
    ("sdio-merker-bleibt", SY + "sys_sdio.c", "s->irq_flag = 0u;\n    if (!r", "if (!r", "sys"),
    ("sdio-suchfrist", SY + "sys_sdio.c", "> SYS_SDIO_ENUM_MS) goto fail;", "> SYS_SDIO_ENUM_MS * 100u) goto fail;", "sys"),
    ("sdio-meldung", SY + "sys_sdio.c", "{ s->irq_flag = 1u; }", "{ s->irq_flag = 0u; }", "sys"),
    ("sdio-schreiben-ohne-warten", HW + "sys_sdio_stm32.c", " && !(lines_low() & 1u)) break;", ") break;", "hw"),
    ("sdio-schreiben-quittung", HW + "sys_sdio_stm32.c", "else if (wr) { rc = write_done(); if (rc) g_err = rc; }", "else if (wr) (void)write_done();", "hw"),
    ("sdio-schreiben-ohne-frist", HW + "sys_sdio_stm32.c", "if (d > WR_MAX_MS * 1000u * SYS_HW_CPU_MHZ) {", "if (0) {", "hw"),
    ("sdio-vorgaenger", SY + "sys_sdio.c", "s->prev_wr = s->last_wr; s->prev_fn = s->last_fn; s->prev_len = s->last_len;", "", "sys"),
    # Erholung des Busses nach einem Aussetzer
    ("erholung-ohne-abbruch", DRV + "bcm_drv.c", "if (f_write(d, 0u, F0_ABORT, 1u) != 0) {", "if (0) {", "drv"),
    ("erholung-ohne-wartezeit", DRV + "bcm_drv.c", "if (now - d->t_rec <= BCM_REC_WAIT_MS) {", "if (0) {", "drv"),
    ("erholung-zeit-zu-frueh", DRV + "bcm_drv.c", "d->rec_wait = 2u;\n        d->t_rec = now;\n", "d->rec_wait = 2u;\n        d->t_rec = d->t_poll;\n", "drv"),
    ("erholung-endlos", DRV + "bcm_drv.c", "d->rec_tries >= BCM_REC_TRIES || ", "", "drv"),
    ("erholung-jede-abfrage", DRV + "bcm_drv.c", " || d->rec_row >= BCM_REC_ROW_MAX", "", "drv"),
    ("erholung-reihe-bleibt", DRV + "bcm_drv.c", "            d->rec_row = 0u;\n", "            ;\n", "drv"),
    ("erholung-senden-offen", DRV + "bcm_drv.c", "    if (d->rec_wait != 0u || d->flush != 0u) {\n        return BCM_E_CREDIT;", "    if (d->flush != 0u) {\n        return BCM_E_CREDIT;", "drv"),
    ("erholung-befehle-offen", DRV + "bcm_drv.c", "    if (d->rec_wait != 0u) {                    /*", "    if (0) {                    /*", "drv"),
    ("erholung-ohne-fenster", DRV + "bcm_drv.c", "        d->window_ok = 0u;                      /*", "        ;                      /*", "drv"),
    ("erholung-nachricht-weg", DRV + "bcm_drv.c", "        if (sb_read(d, SB_MAILDATA, &st) != 0) {\n", "        if (sb_read(d, SB_MAILDATA, &st) != 0) {\n            d->mail_due = 0u;\n", "drv"),
    ("erholung-nach-aus", DRV + "bcm_drv.c", "    d->rec_wait = d->rec_tries = d->rec_row = d->mail_due = 0u;\n", "", "drv"),
    ("empfang-auf-verdacht", DRV + "bcm_drv.c", "    if (d->look == 0u && d->state == BCM_ST_UP", "    if (0 && d->state == BCM_ST_UP", "drv"),
    ("empfang-nie-nachsehen", DRV + "bcm_drv.c", " && now - d->t_look < BCM_LOOK_MS", "", "drv"),
    ("empfang-ohne-aufraeumen", DRV + "bcm_drv.c", "    if (rx_left(d) == 0u) {", "    if (1) {", "drv"),
    ("empfang-endlos-aufraeumen", DRV + "bcm_drv.c", "    } else if (now - d->t_rec > BCM_FLUSH_MS) {", "    } else if (0) {", "drv"),
    ("empfang-senden-offen", DRV + "bcm_drv.c", " || d->flush != 0u) {\n        return BCM_E_CREDIT", ") {\n        return BCM_E_CREDIT", "drv"),
    ("empfang-anlass-falsch", DRV + "bcm_drv.c", "d->look == 1u ? 0u : 2u", "2u", "drv"),
    ("empfang-stumm", SY + "sys_netapp.c", " + d->rx_f[0] + d->rx_f[1] + d->rx_f[2] + d->rx_pay_f", "", "sys"),
    ("sdio-leitungen", HW + "sys_sdio_stm32.c", "g_err = (s & DATAERR) | lines_low() << 16; data_off();", "g_err = (s & DATAERR); data_off();", "hw"),
    ("erholung-stumm", SY + "sys_netapp.c", " || rec > a->seen_rec", "", "sys"),
    ("sdio-folge-fehlt", SY + "sys_sdio.c", "s->hist_n++ % SYS_SDIO_HIST", "0u", "sys"),
    ("sdio-abbruch-funktion", SY + "sys_sdio.c", " && buf[0] == 1u", "", "sys"),
    ("treiber-ohne-nachsehen", DRV + "bcm_drv.c", "|| now_ms - d->t_poll >= BCM_POLL_MS))", "))", "sys"),
    # Anzeige der Sperre
    ("sperre-blitze", SY + "sys_lock_view.c", "== BCM_LOCK_UNSTABLE ? 3u : 2u", "== BCM_LOCK_UNSTABLE ? 2u : 2u", "sys"),
    ("sperre-wiederholt", SY + "sys_lock_view.c", "if (v->seen && v->locked == locked && v->reason == r) return 0;", "", "sys"),
    ("sperre-aufgehoben", SY + "sys_lock_view.c", 'puts(ctx, "WLAN-Sperre aufgehoben\\r\\n");', ";", "sys"),
    ("sperre-led", SY + "sys_netapp.c", "locked ? sys_lock_led(locked, reason, now_ms)", "locked ? 0", "sys"),
    ("sperre-oled", SY + "sys_netapp.c", "if (a->p.oled != 0) a->p.oled(", "if (0) a->p.oled(", "sys"),
    ("sperre-entsperren", SY + "sys_netapp.c", "edge_net_unlock(&a->net);", ";", "sys"),
    # Zufall und fail-closed
    ("rng-wiederholung", SY + "sys_rng.c", "if (g->have_last && v == g->last) { fail(g); return -1; }", "", "sys"),
    ("rng-status", SY + "sys_rng.c", "if (st & (SYS_RNG_CECS | SYS_RNG_SECS)) break;", "", "sys"),
    ("rng-endlos", SY + "sys_rng.c", "|| g->recovers >= SYS_RNG_RECOVERS", "", "sys"),
    ("rng-netz-laeuft", SY + "sys_netapp.c", "if (a->st == NA_ON && !sys_rng_ok(a->p.rng))", "if (0)", "sys"),
    ("rng-hw-ck48", HW + "sys_rng_stm32.c", "RCC_DCKCFG2 &= ~(1u << 27);", "", "hw"),
    ("rng-hw-takt", HW + "sys_rng_stm32.c", "(192u << 6)", "(336u << 6)", "hw"),
    ("blob-pruefsumme", SY + "sys_blob.c", "return diff == 0u;", "return diff == diff;", "sys"),
    ("blob-werk-ohne-pruefung", SY + "sys_blob.c", " && hash_is(f + i, ref->nv_len, ref->h_nv)) return", ") return", "sys"),
    ("blob-werk-ende", SY + "sys_blob.c", "i <= len - ref->nv_len", "i < len - ref->nv_len", "sys"),
    ("blob-werk-ueber-ende", SY + "sys_blob.c", "i <= len - ref->nv_len", "i <= len - ref->nv_len + 1u", "sys"),
    ("blob-werk-ausgerichtet", SY + "sys_blob.c", "len - ref->nv_len; i++)", "len - ref->nv_len; i += 4u)", "sys"),
    ("blob-werk-ohne-tritt", SY + "sys_blob.c", "if ((i & 4095u) == 0u && g_kick != 0) g_kick();", "", "sys"),
    ("blob-zweite-fassung", SY + "sys_blob.c", "{ ref++; refs--; }", "refs = 0u;", "sys"),
    ("extern-ersetzt-beschaedigtes", SY + "sys_blob.c", "return e == SYS_BLOB_EMPTY || (e == SYS_BLOB_HEADER &&", "return e != SYS_BLOB_OK || (e == SYS_BLOB_HEADER &&", "sys"),
    ("extern-nie", SY + "sys_blob.c", "if (!sys_blob_may_replace(e, a, size) || ext == 0) return e;", "return e;", "sys"),
    ("extern-immer", SY + "sys_blob.c", "if (!sys_blob_may_replace(e, a, size) || ext == 0) return e;", "if (ext == 0) return e;", "sys"),
    ("extern-falsche-stelle", SY + "sys_blob.c", "p + SYS_BLOB_EXT_OFFSET", "p", "sys"),
    ("extern-ohne-pruefsumme", SY + "sys_blob.c", "if (!hash_is(p, ref->fw_len, ref->h_fw)) return SYS_BLOB_HASH_FW;", "(void)hash_is(p, ref->fw_len, ref->h_fw);", "sys"),
    ("extern-schreibbefehl", HW + "sys_qspi_stm32.c", "1u << 8 | 0x03u", "1u << 8 | 0x02u", "hw"),
    ("extern-nicht-eingeblendet", HW + "sys_qspi_stm32.c", "3u << 26", "1u << 26", "hw"),
    ("extern-pin", HW + "sys_qspi_stm32.c", "pin(2u, 11u, 9u);", "pin(2u, 12u, 9u);", "hw"),
    ("extern-nicht-verdrahtet", P2, "[] { return reinterpret_cast<const uint8_t *>(sys_qspi_map()); }", "nullptr", "p2"),
    ("blob-ohne-kalibrierdaten", SY + "sys_blob.c", "        if (n == 0) return SYS_BLOB_NO_NVRAM;", "", "sys"),
    ("extern-ohne-kalibrierdaten", SY + "sys_blob.c", "    n = find_nv(flash, flash_len, ref);\n    if (n == 0) return SYS_BLOB_NO_NVRAM;", "    n = find_nv(flash, flash_len, ref);", "sys"),
    ("blob-herkunft", SY + "sys_netapp.c", "a->nv_factory = nv != fw", "a->nv_factory = nv == fw", "sys"),
    ("layout-werksbestand", SY + "sys_blob.h", "0xA0000u ", "0xC0000u ", "layout"),
    ("blob-ignoriert", SY + "sys_netapp.c", "if (a->blob_err != SYS_BLOB_OK)", "if (0)", "sys"),
    ("blob-ohne-tritt", SY + "sys_blob.c", "if (g_kick != 0) g_kick();", "", "sys"),
    # Hauptschleife und ABBRUCH E...
    ("abbruch-ohne-halt", P2, "sys_netapp_halt(&g_app);", ";", "p2"),
    ("abbruch-halt-immer", P2, "if (g_p.app.abort_code != APP_ABORT_NONE) {\n            sys_netapp_halt", "{\n            sys_netapp_halt", "p2"),
    ("abbruch-kein-schritt", P2, "        sys_netapp_step(&g_app, board::millis());", "        if (g_p.app.abort_code == APP_ABORT_NONE) sys_netapp_step(&g_app, board::millis());", "p2"),
    ("abbruch-vor-funk-aus", P2, "!bus_stopped && radio_quiet &&", "!bus_stopped &&", "p2"),
    ("halt-ohne-offline", SY + "sys_netapp.c", "a->halt_sent == 0u) {", "a->halt_sent == 9u) {", "sys"),
    ("halt-ohne-abmeldung", SY + "sys_netapp.c", "wifi_disable(&a->net.net.wifi, &a->net.wifi);", ";", "sys"),
    ("halt-ohne-strom-aus", SY + "sys_netapp.c", "edge_net_stop(&a->net);\n        (void)a->p.bus->power(a->p.bus->ctx, 0);", ";", "sys"),
    ("halt-neustart", SY + "sys_netapp.c", "if (a->halt) { a->st = NA_HALTED; return; }", "", "sys"),
    ("halt-ohne-frist", SY + "sys_netapp.c", "if (now_ms - a->t_halt >= SYS_HALT_MAX_MS) { halt_finish(a); return; }", "", "sys"),
    ("halt-faehrt-chip-hoch", SY + "sys_netapp.c", "if (!bcm_drv_is_up(d)) { halt_finish(a); return; }", "", "sys"),
    ("halt-led", SY + "sys_netapp.c", "show_leds(a, 0, 0);", "show_leds(a, 1, 0);", "sys"),
    ("halt-led-zustand", SY + "sys_netapp.c", "led_ctl_off(&a->shared.led);                    /* vor halt_step: MQTT meldet das noch */\n        halt_step(a, now_ms);\n        led_ctl_off(&a->shared.led);                    /*", "halt_step(a, now_ms);                    /*", "sys"),
    ("halt-modbus-offen", SY + "sys_netapp.c", "modbus_tcp_stop();                              /*", ";                              /*", "sys"),
    ("sperre-ohne-vorrang", SY + "sys_netapp.c", "locked ? sys_lock_led(locked, reason, now_ms) : yellow(a, now_ms)", "yellow(a, now_ms)", "sys"),
    ("lampe-blitzt-nicht", SY + "sys_netapp.c", "linked || now_ms % SYS_LAMP_PERIOD_MS < SYS_LAMP_FLASH_MS", "linked", "sys"),
    ("lampe-ohne-verbindung", SY + "sys_netapp.c", "on && (linked || ", "on && (1 || ", "sys"),
    ("gelb-gehoert-niemandem", SY + "sys_netapp.c", "if (a->shared.led.taken) return a->shared.led.user;", "", "sys"),
    ("gelb-ohne-modbus", SY + "sys_netapp.c", "lamp(a->st == NA_ON && (a->options & CFG_OPT_MODBUS) != 0u,", "lamp(a->st == NA_ON,", "sys"),
    ("gruen-trotz-sperre", SY + "sys_netapp.c", "lamp(on && !locked,", "lamp(on,", "sys"),
    ("blau-ohne-mqtt", SY + "sys_netapp.c", "lamp(on && (a->options & CFG_OPT_MQTT_OFF) == 0u,", "lamp(on,", "sys"),
    ("lampen-nach-abbruch", SY + "sys_netapp.c", "        show_net(a, 1, now_ms);  ", "        ", "sys"),
    ("anzeige-ohne-wechsel", SY + "sys_netapp.c", "(now_ms - a->t_mode) / SYS_MODE_SWAP_MS & 1u", "0u", "sys"),
    ("gelb-mqtt-nimmt-nicht", "firmware/app/phase2/led_ctl.c", "l->taken = 1u;", ";", "sys"),
    ("gelb-modbus-nimmt-nicht", "firmware/app/phase2/modbus_pdu.c", "led->taken = 1u;", ";", "mbpdu"),
    ("lampen-pins-vertauscht", HW + "sys_led.c", "pin(2u, wifi)", "pin(2u, azure)", "hw"),
    ("lampen-polaritaet", HW + "sys_led.c", "(LED_NET_ACTIVE_LOW != 0)", "0", "hw"),
    ("anzeige-bleibt", SY + "sys_netapp.c", "now_ms - a->t_mode >= SYS_MODE_MS", "0", "sys"),
    ("anzeige-verdeckt-befehl", SY + "sys_netapp.c", "(1u << LED_IT_RGB | 1u << LED_IT_COLOR)", "0u", "sys"),
    ("anzeige-farben", SY + "sys_netapp.c", "(a->options & CFG_OPT_MQTT_OFF) != 0u ? 1u : 2u", "(a->options & CFG_OPT_MQTT_OFF) != 0u ? 2u : 1u", "sys"),
    ("kuerzel-netz-aus", SY + "sys_netapp.c", 'a->st != NA_ON ? "--" : tag[mode_index(a)]', "tag[mode_index(a)]", "sys"),
    ("kuerzel-vertauscht", SY + "sys_netapp.c", 'tag[3][3] = { "MQ", "MB", "BI"', 'tag[3][3] = { "MB", "MQ", "BI"', "sys"),
    ("kuerzel-nicht-verdrahtet", P2, "g_p.tag = sys_netapp_mode_tag(&g_app);", ";", "p2"),
    ("kuerzel-ueberschreibt", SL, "(void)app_fmt_tag(l0, sizeof l0, p->tag);", "l0[19] = p->tag[0]; l0[20] = p->tag[1]; l0[21] = 0;", "slots"),
    ("kuerzel-im-abbruch", SL, "if (p->app.abort_code == APP_ABORT_NONE && p->tag != 0)", "if (p->tag != 0)", "slots"),
    ("kuerzel-ohne-luecke", AL, "len + 1u + tl + 1u > n", "len + tl + 1u > n", "slots"),
    ("verbindung-vertauscht", SY + "sys_netapp.c", "tag[mq | mb << 1]", "tag[mb | mq << 1]", "sys"),
    ("verbindung-zeigt-einstellung", SY + "sys_netapp.c", "tag[mq | mb << 1]", "sys_netapp_mode_tag(a)", "sys"),
    ("verbindung-nicht-verdrahtet", P2, "g_p.link = sys_netapp_link_tag(&g_app);", ";", "p2"),
    ("verbindung-ohne-kurzform", SL, "for (pos = 1u; (l1[pos] = l1[pos + 3u])", "for (pos = 21u; (l1[pos])", "slots"),
    ("verbindung-kurzform-frisst-ziffer", SL, "l1[pos + 3u]", "l1[pos + 4u]", "slots"),
    ("verbindung-in-der-sperre", SL, "} else if (p->app.abort_code == APP_ABORT_NONE && p->link != 0 &&", "}\n    if (p->app.abort_code == APP_ABORT_NONE && p->link != 0 &&", "slots"),
    ("verbindung-im-abbruch", SL, "} else if (p->app.abort_code == APP_ABORT_NONE && p->link != 0 &&", "} else if (p->link != 0 &&", "slots"),
    ("anzeige-zeile-vertauscht", SL, "oled_text(2u, l1);", "oled_text(4u, l1);", "slots"),
    ("anzeige-zeile-zu-lang", "firmware/drivers/oled/oled.c", "i < OLED_COLS && ", "i <= OLED_COLS && ", "oled"),
    ("anzeige-fremdes-zeichen", "firmware/drivers/oled/oled.c", "s[i] <= '~'", "s[i] != 0", "oled"),
    ("anzeige-spalte-nicht-gesetzt", "firmware/drivers/oled/oled.c", "        oled_port_command(0x10u);\n", "", "oled"),
    ("anzeige-zeile-zu-tief", "firmware/drivers/oled/oled.c", "row >= OLED_ROWS", "row > OLED_ROWS", "oled"),
    ("anzeige-ein-vor-dem-leeren", "firmware/drivers/oled/oled.c", "0x8D, 0x14, ", "0x8D, 0x14, 0xAF, ", "oled"),
    ("speicher-zaehlt-alles", SY + "sys_mem.c", "while (p < hi && *p == FILL)", "while (p < hi)", "mem"),
    ("speicher-fuellt-zu-weit", SY + "sys_mem.c", "while (lo < hi)", "while (lo <= hi)", "mem"),
    ("speicher-ohne-start", P2, "    sys_mem_init(); ", "    ", "p2"),
    ("speicher-vertauscht", P2, '" Stapel max ", m.stack_max', '" Stapel max ", m.stack_size', "p2"),
    ("status-verbunden-ist-einstellung", SY + "sys_netapp.c", 'say(a, "Verbunden: "); say(a, sys_netapp_link_tag(a));', 'say(a, "Verbunden: "); say(a, sys_netapp_mode_tag(a));', "sys"),
    ("status-laufzeit", SY + "sys_netapp.c", "put_u32(a, a->shared.values.uptime_s); say", "put_u32(a, a->starts); say", "sys"),
    ("led-polaritaet", HW + "sys_led.c", "LED_RGB_ACTIVE_LOW ? 0x22u : 0u", "0u", "hw"),
    ("led-farbe-vertauscht", HW + "sys_led.c", "R(TIM2 + 0x38u) = on ? color[1]", "R(TIM2 + 0x38u) = on ? color[2]", "hw"),
    ("led-aus-leuchtet", HW + "sys_led.c", "on ? color[0] : 0u", "color[0]", "hw"),
    ("led-fremde-pins", HW + "sys_led.c", "~(0xFu << 28)) | 2u << 28", "~(0xFFu << 24)) | 2u << 28", "hw"),
    ("abbruch-konsole-tot", P2, "sys_netapp_char(&g_app, static_cast<char>(c));", "if (g_p.app.abort_code == APP_ABORT_NONE) sys_netapp_char(&g_app, static_cast<char>(c));", "p2"),
    ("abbruch-messwerte", P2, "if (g_p.app.abort_code == APP_ABORT_NONE) {\n                log_frame", "{\n                log_frame", "p2"),
    ("messwert-ungueltig", P2, "if (g_p.hts_ok) {\n                    (void)sys_netapp_measure", "{\n                    (void)sys_netapp_measure", "p2"),
    ("konsole-ohne-tritt", P2, "board::watchdog_kick();\n            sys_netapp_char", "sys_netapp_char", "p2"),
    # Sendeleistung aus der Ferne
    ("txp-ohne-grenze", "firmware/app/phase2/txp_ctl.c", " || qdbm > (int32_t)t->cap", "", "txp"),
    ("txp-ohne-sperrzeit", "firmware/app/phase2/txp_ctl.c", "if (uptime_s < TXP_LOCK_S) {", "if (0) {", "txp"),
    ("txp-ohne-besetzt", "firmware/app/phase2/txp_ctl.c", "if (t->state == TXP_PROBING || t->state == TXP_RECOVERING) {", "if (0) {", "txp"),
    ("txp-nummer-gescheitert-frei", "firmware/app/phase2/txp_ctl.c", "{\n    block(t);\n    t->target = t->lkg;", "{\n    t->target = t->lkg;", "txp"),
    ("txp-nummer-abgeloest-frei", "firmware/app/phase2/txp_ctl.c", "    block(t);                                 /* die", "                                              /* die", "txp"),
    ("txp-rueckfall-auf-grenze", "firmware/app/phase2/txp_ctl.c", "t->target = t->lkg;\n    t->state", "t->target = t->cap;\n    t->state", "txp"),
    ("txp-wlan-weg-egal", "firmware/app/phase2/txp_ctl.c", "if (!in->link) {", "if (0) {", "txp"),
    ("txp-quittung-egal", "firmware/app/phase2/txp_ctl.c", "in->drv != 0 || t->n < TXP_ACKS", "in->drv != 0", "txp"),
    ("txp-stille-egal", "firmware/app/phase2/txp_ctl.c", "now - t->t_ack >= TXP_SILENCE_MS", "0", "txp"),
    ("txp-chip-egal", "firmware/app/phase2/txp_ctl.c", "if (in->drv != 0 || t->n", "if (t->n", "txp"),
    ("txp-ohne-ende", "firmware/app/phase2/txp_ctl.c", " && now - t->t_ok >= TXP_FALLBACK_MS", " && 0", "txp"),
    ("txp-fenster-kurz", "firmware/app/phase2/txp_ctl.c", "now - t->t0 >= TXP_WINDOW_MS", "now - t->t0 >= TXP_WINDOW_MS - 10000u", "txp"),
    ("txp-grund-bleibt", "firmware/app/phase2/txp_ctl.c", "t->reason = TXP_OK;           /*", "/*", "txp"),
    ("txp-zahl-ueberlauf", "firmware/app/phase2/txp_ctl.c", "v[1] > 255u ? 255 : (int32_t)v[1]", "(int32_t)(v[1] & 255u)", "txp"),
    ("txp-treiber-ueber-grenze", DRV + "bcm_drv.c", "qdbm < BCM_TX_MIN_QDBM || qdbm > d->tx_max", "qdbm < BCM_TX_MIN_QDBM", "drv"),
    ("txp-treiber-ruecklesen-egal", DRV + "bcm_drv.c", "if (v == 0u || v > d->tx_max) {", "if (0) {", "drv"),
    ("txp-treiber-ablehnung-egal", DRV + "bcm_drv.c", "d->tx_refused = rx->status != 0u;", "d->tx_refused = 0u;", "drv"),
    ("txp-treiber-mehr-als-verlangt", DRV + "bcm_drv.c", "if (v > d->tx_qdbm) {", "if (0) {", "drv"),
    # Neustart auf Anforderung
    ("neustart-ohne-schalter", "firmware/app/phase2/restart_ctl.c", "!r->on || r->src", "r->src", "restart"),
    ("neustart-ohne-sperrzeit", "firmware/app/phase2/restart_ctl.c", "uptime_s < RS_LOCK_S ? RS_LOCKED : RS_OK", "RS_OK", "sys"),
    ("neustart-code-egal", "firmware/app/phase2/restart_ctl.c", "code != 0u && code == r->code", "code != 0u", "sys"),
    ("neustart-code-null", "firmware/app/phase2/restart_ctl.c", "code != 0u && code == r->code", "code == r->code", "restart"),
    ("neustart-code-bleibt", "firmware/app/phase2/restart_ctl.c", "r->on && r->src == RS_NONE ? r->code", "r->on ? r->code", "restart"),
    ("neustart-kennung-immer", "firmware/app/phase2/restart_ctl.c", "return (flags & 1u << 27) != 0u ||", "return ((flags & 1u << 27) != 0u && marker == 0u) ||", "restart"),
    ("neustart-watchdog", "firmware/app/phase2/restart_ctl.c", "(1u << 29 | 1u << 30)", "(1u << 30)", "restart"),
    ("neustart-code-je-netzstart", SY + "sys_netapp.c", "if (a->shared.restart.code == 0u) a->shared", "a->shared", "sys"),
    ("neustart-ohne-frist", SY + "sys_netapp.c", "now_ms - a->t_restart >= SYS_RESTART_MS", "1", "sys"),
    ("neustart-ohne-abschalten", SY + "sys_netapp.c", "a->restart == 2u && a->st == NA_HALTED", "a->restart == 2u", "sys"),
    ("neustart-mehrfach", SY + "sys_netapp.c", "        a->restart = 4u;\n", "", "sys"),
    ("neustart-falsche-quelle", SY + "sys_netapp.c", "RS_MARK | src", "RS_MARK | RS_CONSOLE", "sys"),
    ("neustart-konsole-tot", SY + "sys_netapp.c", "a->con.restart = on_restart;", "", "sys"),
    ("neustart-abo-immer", "firmware/net/edge_net.c", "shared->restart.on ? n->restart_topic : NULL", "n->restart_topic", "sys"),
    ("neustart-kein-abo", "firmware/net/edge_net.c", "shared->restart.on ? n->restart_topic : NULL", "NULL", "sys"),
    ("neustart-ohne-dbp", HW + "sys_reset.c", "R(PWR_CR) |= DBP;", ";", "hw"),
    ("neustart-kennung-bleibt", HW + "sys_reset.c", "    sys_reset_marker_put(0u);\n", "", "hw"),
    ("neustart-schluessel", HW + "sys_reset.c", "0x05FA0000u", "0x05AF0000u", "hw"),
    ("neustart-nicht-verdrahtet", P2, "ports.reset = port_reset;", "", "p2"),
    ("neustart-grund-fehlt", P2, "restart_cause(g_reset_flags, g_marker)", "restart_cause(0u, g_marker)", "p2"),
    ("startgrund-ohne-merker", "firmware/app/phase2/restart_ctl.c", " || ((flags & 0xFE000000u) == 1u << 26 && marker == (RS_MARK | RS_POWER))", "", "restart"),
    ("startgrund-merker-immer", "firmware/app/phase2/restart_ctl.c", "(flags & 0xFE000000u) == 1u << 26 && ", "", "restart"),
    ("startgrund-nicht-gemerkt", P2, "        sys_reset_marker_put(RS_MARK | RS_POWER);\n", "", "p2"),
    ("startgrund-bleibt", P2, "            sys_reset_marker_put(0u);\n", "", "p2"),
    ("startgrund-zu-frueh", P2, "board::millis() >= RS_POWER_MS", "board::millis() >= RS_POWER_MS - 1u", "p2"),
    ("startgrund-kennung-zu-spaet", P2, "    g_marker = sys_reset_marker_take();\n    if (restart_power_on(g_reset_flags, g_marker)) {", "    board::clock_init();\n    g_marker = sys_reset_marker_take();\n    if (restart_power_on(g_reset_flags, g_marker)) {", "p2"),
    ("startgrund-laufzeit-steht", P2, "            sys_reset_keep(1u, g_t_keep);\n", "", "p2"),
    # Luftdruck, Drehrate, Empfangspegel, Tasten, Displayseiten
    ("sens-pegel-stoppt-nachfrage", DRV + "bcm_drv.c", "        d->alive = 0u;                          /* sonst", "        /* sonst", "drv"),
    ("sens-pegel-ablehnung-ausfall", DRV + "bcm_drv.c", "    if (c == N_RSSI) {", "    if (c == N_RSSI && rx->status == 0u) {", "drv"),
    ("sens-pegel-unsinn", DRV + "bcm_drv.c", "v >= 1u && v <= 100u ?", "v != 0u ?", "drv"),
    ("sens-pegel-bleibt", DRV + "bcm_drv.c", "        d->rssi = 0;\n        d->t_rssi", "        d->t_rssi", "drv"),
    ("sens-pegel-einmal", DRV + "bcm_drv.c", "            d->t_rssi = now;\n", "            d->t_rssi = now + 0x7FFFFFFFu;\n", "drv"),
    ("sens-druck-alt", "firmware/app/phase2/lps22.c", "(b[0] & P_DA) == 0u || ", "", "lps"),
    ("sens-druck-kennung", "firmware/app/phase2/lps22.c", " || id != 0xB1u", "", "lps"),
    ("sens-register-druck", "firmware/app/phase2/modbus_pdu.c", "(v->valid & MB_V_PRESS) != 0u ?", "1 ?", "mbpdu"),
    ("sens-register-drehrate", "firmware/app/phase2/modbus_pdu.c", "v->gyr_tenth_dps[a - 26u]", "v->gyr_tenth_dps[28u - a]", "mbpdu"),
    ("sens-bewegung-ungueltig", SY + "sys_netapp.c", "if (s->lsm_ok) n = put_vec", "n = put_vec", "sys"),
    ("sens-pegel-vorzeichen", SY + "sys_netapp.c", ",\\\"rssi\\\":-\", 9u", ",\\\"rssi\\\": \", 9u", "sys"),
    ("sens-taste-topic", SY + "sys_netapp.c", 'key != 0u ? "button/b" : "button/a"', 'key == 0u ? "button/b" : "button/a"', "sys"),
    ("sens-taste-zaehler", SY + "sys_netapp.c", "    a->shared.values.keys[key != 0u]++;\n", "    if (a->st == NA_ON) a->shared.values.keys[key != 0u]++;\n", "sys"),
    ("sens-taste-ohne-anmeldung", "firmware/app/phase2/discovery.c", 'key(d, n + 3u, "b")', 'key(d, n + 3u, "a")', "disc"),
    ("sens-taste-prellt", "firmware/app/phase2/panel.c", "now_ms - p->t_raw[i] >= PANEL_BOUNCE_MS", "1", "panel"),
    ("sens-seite-bleibt", "firmware/app/phase2/panel.c", "p->page != 1u && now_ms - p->t_page >= PANEL_BACK_MS", "0", "panel"),
    ("sens-taste-pin", HW + "sys_keys.c", "a >> 4 & 1u", "a >> 5 & 1u", "hw"),
    ("sens-taste-ohne-pullup", HW + "sys_keys.c", " | 1u << 8;", ";", "hw"),
    ("sens-abbruchbild", P2, " && g_p.app.abort_code == APP_ABORT_NONE) {\n                phase2_draw", ") {\n                phase2_draw", "p2"),
    ("sens-seite-fehlt", P2, "            g_p.page = static_cast<uint8_t>(panel_page(&g_panel));\n", "", "p2"),
    # IPv6
    ("v6-immer-an", IPP, "(!g.v6 || memcmp(eth + 6, g.nif.hwaddr, 6u) == 0)", "(memcmp(eth + 6, g.nif.hwaddr, 6u) == 0)", "net6"),
    ("v6-schalter-egal", IPP, "g.v6 = (c->options & CFG_OPT_IPV6) != 0u;", "g.v6 = 1u;", "net6"),
    ("v6-eigenes-echo", IPP, " || memcmp(eth + 6, g.nif.hwaddr, 6u) == 0)", ")", "net6"),
    ("v6-adressen-bleiben", IPP, "    v6_down();\n", "", "net6"),
    ("v6-ohne-mld", IPP, "        g.nif.flags |= NETIF_FLAG_MLD6;\n", "", "net6"),
    ("v6-ohne-praefix", IPP, "netif_set_ip6_autoconfig_enabled(&g.nif, g.v6);", "netif_set_ip6_autoconfig_enabled(&g.nif, 0);", "net6"),
    ("v6-modbus-rang", IPP, "    int      v6 = is_v6(", "    int      v6 = 0 && is_v6(", "net6"),
    ("v6-modbus-offen", MBT, "    m.st.blocked++;\n    return ERR_VAL;", "    m.st.blocked++;\n    return ERR_OK;", "net6"),
    ("v6-modbus-alle-ula", MBT, " && ip6_addr_net_eq(a, netif_ip6_addr(n, i))", "", "net6"),
    ("v6-modbus-oeffentlich", MBT, "ip6_addr_isuniquelocal(a) && i <", "i <", "net6"),
    ("v6-modbus-fe80-10", MBT, " && a->addr[1] == 0u", "", "net6"),
    ("v6-modbus-kein-fe80", MBT, "if (a->addr[0] == PP_HTONL(0xFE800000u)", "if (0 && a->addr[0] == PP_HTONL(0xFE800000u)", "net6"),
    ("v6-modbus-nur-v4", MBT, "tcp_bind(p, IP_ANY_TYPE,", "tcp_bind(p, IP4_ADDR_ANY,", "net6"),
    ("v6-ohne-multicast", DRV + "bcm_drv.c", "    if (d->cfg.ipv6) {", "    if (0) {", "net6"),
    ("v6-multicast-immer", DRV + "bcm_drv.c", "    if (d->cfg.ipv6) {", "    if (1) {", "net6"),
    ("v6-multicast-nachbar", DRV + "bcm_drv.c", "memcpy(p + 13, d->mac + 3, 3u);", "memcpy(p + 13, d->mac, 3u);", "net6"),
    ("v6-multicast-ausfall", DRV + "bcm_drv.c", "    if (c == N_MCAST) { ", "    if (c == N_MCAST && rx->status == 0u) { ", "net6"),
    ("v6-status-fehlt", SY + "sys_netapp.c", "    status_v6(a);\n", "", "sys"),
    ("v6-seite-ula", SY + "sys_netapp.c", "(u[0] == 'F' && t[0] != 'F')", "0", "sys"),
    ("v6-seite-taste", "firmware/app/phase2/panel.c", "(p->page == 2u && p->v6 != 0u)", "0", "panel"),
    ("v6-seite-ohne-schalter", "firmware/app/phase2/panel.c", " && p->v6 != 0u", "", "panel"),
    # Versorgung
    ("versorgung-tiefst", SY + "sys_supply.c", "raw > s->top", "raw != s->top", "supply"),
    ("versorgung-zeitpunkt", SY + "sys_supply.c", "top > s->all", "top >= s->all", "supply"),
    ("versorgung-ueberlauf", SY + "sys_supply.c", "s->n >= 0x80000u", "0", "supply"),
    ("versorgung-takt", P2, "            sys_supply_tick();\n", "", "p2"),
    ("versorgung-schwelle-bleibt", HW + "sys_supply_stm32.c", "    ADC_HTR = 0u;                                                                /* neue", "                                                                    /* neue", "hw"),
    ("versorgung-watchdog-aus", HW + "sys_supply_stm32.c", "1u << 9 | 1u << 6 | 17u", "1u << 9 | 17u", "hw"),
    ("versorgung-pvd-quittung", HW + "sys_supply_stm32.c", "    EXTI_PR = PVD_LINE;\n    g_s->dips++;", "    g_s->dips++;", "hw"),
    # Hinterlassenschaft des WLAN-Chips
    ("dump-umlauf", DRV + "bcm_drv.c", "u->log[2] + u->log[1] - n + u->got", "u->log[1] - n + u->got", "drv"),
    ("dump-ueber-das-ende", DRV + "bcm_drv.c", "        if (n > u->log[1] - at) {\n            n = u->log[1] - at;\n        }\n", "", "drv"),
    ("dump-fehler-haelt-auf", DRV + "bcm_drv.c", "        u->st = 3u;\n", "", "drv"),
    ("dump-zeiger", DRV + "bcm_drv.c", "addr < BCM_RAM_SIZE && n <=", "n <=", "drv"),
    ("dump-fassung", DRV + "bcm_drv.c", "(u->sh[0] & 0xFFu) > 3u || ", "", "drv"),
    ("dump-schreibstelle", DRV + "bcm_drv.c", " || u->log[2] > u->log[1]", "", "drv"),
    ("dump-ohne-netz", DRV + "bcm_drv.c", "(uint8_t)(d->cfg.net && d->state > BCM_ST_BOOT)", "(uint8_t)(d->state > BCM_ST_BOOT)", "drv"),
    ("dump-ohne-ruecksetzen", DRV + "bcm_drv.c", "(void)d->bus.write(d->bus.ctx, 0u, F0_ABORT, &res, 1u);", "(void)res;", "drv"),
    ("dump-ohne-frist", DRV + "bcm_drv.c", "now_ms - d->t_post > BCM_POST_MS", "0", "drv"),
    ("dump-chip-bleibt-an", DRV + "bcm_drv.c", "    (void)d->bus.power(d->bus.ctx, 0);\n    d->post = 0u;", "    d->post = 0u;", "drv"),
    ("dump-zaehlt-als-ausfall", DRV + "bcm_drv.c", "        post_end(d);\n        return;\n    }\n#endif\n    d->fail_step", "        post_end(d);\n    }\n#endif\n    d->fail_step", "drv"),
    ("dump-schaltet-ab", HW + "sys_sdio_stm32.c", "if (on == 2) { host_on(); return 0; }", "", "hw"),
    ("dump-meldung-wiederholt", SY + "sys_netapp.c", "a->net.drv.dump.fresh = 0u; ", "", "sys"),
    ("dump-status-mit-text", SY + "sys_netapp.c", "    put_dump(a, 0);\n", "    put_dump(a, 1);\n", "sys"),
    # WPA2-Anmeldung: Handschlag, Krypto, Einbau in den Treiber
    ("wpa-ohne-pruefsumme", DRV + "wpa2.c", "        if (sys_differ(got, want, 16u)) {\n            return drop(w, WPA2_E_MIC);\n        }\n", "", "wpa2"),
    ("wpa-pruefsumme-n3", DRV + "wpa2.c", "fresh = !sys_differ(got, want, 16u);", "fresh = 1;", "wpa2"),
    ("wpa-pruefsumme-kurz", DRV + "wpa2.c", "        if (sys_differ(got, want, 16u)) {", "        if (sys_differ(got, want, 1u)) {", "wpa2"),
    ("wpa-pruefsumme-nicht-genullt", DRV + "wpa2.c", "    memset(f + O_MIC, 0, 16u);\n", "", "wpa2"),
    ("wpa-zaehler-egal", DRV + "wpa2.c", "memcmp(f + O_REPLAY, w->replay, 8u) <= 0", "0", "wpa2"),
    ("wpa-zaehler-gleich", DRV + "wpa2.c", "w->replay, 8u) <= 0", "w->replay, 8u) < 0", "wpa2"),
    ("wpa-zaehler-zu-frueh", DRV + "wpa2.c", "    memcpy(got, f + O_MIC, 16u);\n", "    memcpy(w->replay, f + O_REPLAY, 8u); w->have_replay = 1u;\n    memcpy(got, f + O_MIC, 16u);\n", "wpa2"),
    ("wpa-krack-paar", DRV + "wpa2.c", "        bits |= WPA2_SET_PTK;\n    }\n", "    }\n    if (pair) bits |= WPA2_SET_PTK;\n", "wpa2"),
    ("wpa-krack-gruppe", DRV + "wpa2.c", "if (!w->have_gtk || w->gtk_index != (k[0] & 3u) || sys_differ(w->gtk, k + 2, 16u)) {", "{", "wpa2"),
    ("wpa-zufall-egal", DRV + "wpa2.c", "w->rng(w->rng_ctx, w->snonce, 32u) != 0", "(w->rng(w->rng_ctx, w->snonce, 32u), 0)", "wpa2"),
    ("wpa-zufall-je-wiederholung", DRV + "wpa2.c", "if (!w->have_t || memcmp(w->anonce, f + O_NONCE, 32u) != 0) {", "{", "wpa2"),
    ("wpa-zufall-bleibt", DRV + "wpa2.c", "        w->have_t = 0u;\n        w->have_ptk = 1u;", "        w->have_ptk = 1u;", "wpa2"),
    ("wpa-fremder-absender", DRV + "wpa2.c", "memcmp(f + 6, w->aa, 6u) != 0 || ", "", "wpa2"),
    ("wpa-fremdes-ziel", DRV + "wpa2.c", "memcmp(f, w->spa, 6u) != 0 || ", "", "wpa2"),
    ("wpa-laenge-rahmen", DRV + "wpa2.c", "body > len - O_DESC || ", "", "wpa2"),
    ("wpa-laenge-daten", DRV + "wpa2.c", "dlen > body - (O_DATA - O_DESC) || ", "", "wpa2"),
    ("wpa-laenge-element", DRV + "wpa2.c", "        if (l > n - 2u) return WPA2_E_KEYDATA;\n", "", "wpa2"),
    ("wpa-liste-zu-lang", DRV + "wpa2.c", "    if (count > *n / 4u) return -1;\n", "", "wpa2"),
    ("wpa-tkip-gruppe", DRV + "wpa2.c", "    if (suite(&p, &n, 1u, 4u) != 1) return 0;\n", "    if (suite(&p, &n, 1u, 4u) < 0) return 0;\n", "wpa2"),
    ("wpa-tkip-schluessel", DRV + "wpa2.c", "if (l != 22u) return WPA2_E_CIPHER;", "if (l < 22u) return WPA2_E_CIPHER;", "wpa2"),
    ("wpa-ohne-netzbeschreibung", DRV + "wpa2.c", " || (need_rsn && !rsn)", "", "wpa2"),
    ("wpa-schluessel-0", DRV + "wpa2.c", " || ((*k)[0] & 3u) == 0u", "", "wpa2"),
    ("wpa-zufall-router-egal", DRV + "wpa2.c", "if (memcmp(f + O_NONCE, w->anonce, 32u) != 0) {", "if (0) {", "wpa2"),
    ("wpa-rahmen-bleibt", DRV + "wpa2.c", "    sys_wipe(eth, len);\n", "", "wpa2"),
    ("wpa-schluessel-bleiben", DRV + "wpa2.c", "    sys_wipe(w->kek, sizeof w->kek);\n", "", "wpa2"),
    ("wpa-unverschluesselt", DRV + "wpa2.c", "I_ACK | I_MIC | I_SECURE | I_ENC | (pair", "I_ACK | I_MIC | I_SECURE | (info & I_ENC) | (pair", "wpa2"),
    ("wpa-unwrap-pruefwert", SY + "sys_aes.c", "    return bad ? -1 : 0;", "    return 0;", "wcr"),
    ("wpa-pbkdf2-runden", SY + "sys_sha1.h", "#define SYS_PBKDF2_ROUNDS 8192u", "#define SYS_PBKDF2_ROUNDS 8191u", "wcr"),
    ("wpa-pbkdf2-rest", SY + "sys_sha1.c", "            sys_wipe(p->in, sizeof p->in + sizeof p->out + sizeof p->u + sizeof p->t);\n", "", "wcr"),
    ("wpa-daten-vor-schluessel", DRV + "bcm_drv.c", "    if (d == NULL || d->state != BCM_ST_UP) {\n        return BCM_E_ARG;", "    if (d == NULL || d->state < BCM_ST_JOINING) {\n        return BCM_E_ARG;", "wdrv"),
    ("wpa-empfang-vor-schluessel", DRV + "bcm_drv.c", "d->cfg.on_eth != NULL && d->state == BCM_ST_UP", "d->cfg.on_eth != NULL", "wdrv"),
    ("wpa-eapol-zum-netz", DRV + "bcm_drv.c", "rx.data[13] == 0x8Eu) {", "rx.data[13] == 0x8Eu && d->state != BCM_ST_UP) {", "wdrv"),
    ("wpa-schluessel-vor-antwort", DRV + "bcm_drv.c", "        if (d->eap_len != 0u && d->state >= BCM_ST_JOINING) {", "        if (d->eap_len != 0u && d->keys == 0u && d->state >= BCM_ST_JOINING) {", "wdrv"),
    ("wpa-up-mit-einem-schluessel", DRV + "bcm_drv.c", "d->assoc && d->keys == 0u && d->wpa.have_ptk", "d->assoc && d->wpa.have_ptk", "wdrv"),
    ("wpa-chip-fehler-egal", DRV + "bcm_drv.c", "if (rx->status != 0u || (c == J_BSSID && rx->data_len < 6u)) {", "if (0) {", "wdrv"),
    ("wpa-ohne-zufall-weiter", DRV + "bcm_drv.c", "    if (!d->cfg.net || d->cfg.rng == NULL) {", "    if (!d->cfg.net) {", "wdrv"),
    ("wpa-ohne-frueh", DRV + "bcm_drv.c", "            d->eap_early = (uint8_t)n;\n", "", "wdrv"),
    ("wpa-frueh-zu-lang", DRV + "bcm_drv.c", "        if (n <= sizeof d->eap) {", "        if (1) {", "wdrv"),
    ("wpa-tk-bleibt", DRV + "bcm_drv.c", "        wpa2_tk_done(&d->wpa);\n", "        ;\n", "wdrv"),
    ("wpa-pmk-veraltet", DRV + "bcm_drv.c", "if (d->pmk == 0u || memcmp(id, d->pmk_id, sizeof id) != 0) {", "if (d->pmk == 0u) {", "wdrv"),
    ("wpa-pmk-jedes-mal", DRV + "bcm_drv.c", "if (d->pmk == 0u || memcmp(id, d->pmk_id, sizeof id) != 0) {", "{", "wdrv"),
    ("wpa-kein-grund", DRV + "bcm_drv.c", "join_reason(d, d->wpa.last != 0u ? BCM_JOIN_KEY : BCM_JOIN_REFUSED);", ";", "wdrv"),
    ("wpa-frist-ohne-grund", DRV + "bcm_drv.c", "    if (d->state == BCM_ST_JOINING && d->wpa.last == 1u) {\n        join_reason", "    if (0) {\n        join_reason", "wdrv"),
    ("wpa-chip-meldet-selbst-an", DRV + "bcm_drv.c", "r->data_len = 8u; break;       /* der Chip", "r->data_len = 8u; p[4] = 1u; break;       /* der Chip", "wdrv"),
    ("wpa-zufall-ersatz", SY + "sys_netapp.c", "if (i % 4u == 0u && (g_rng == 0 || sys_rng_u32(g_rng, &v) != 0)) return -1;", "if (i % 4u == 0u) v = edge_rand();", "sys"),
    # Flash-Layout
    ("layout-grenze", HW + "linker/STM32F412RGHx_FLASH.ld", "<= 0x08040000", "<= 0x08060000", "layout"),
    ("layout-blob", SY + "sys_blob.h", "0x08040000u", "0x08050000u", "layout"),
    ("layout-konfig", HW + "sys_flash_stm32.c", "{ 0x080C0000u, 0x080E0000u }", "{ 0x080A0000u, 0x080E0000u }", "layout"),
    ("layout-budget", SY + "sys_flash.h", "#define SYS_FLASH_GAP_MS     1000u", "#define SYS_FLASH_GAP_MS     1500u", "layout"),
]


def sh(cmd, cwd, limit=600):
    try:
        p = subprocess.run(["sh", "-c", cmd], cwd=cwd, capture_output=True, text=True, timeout=limit, errors="replace")
        return p.returncode, p.stdout + p.stderr
    except subprocess.TimeoutExpired:
        return 124, "Zeit abgelaufen"


ENV = """ROOT=$PWD; . firmware/net/sources.sh
SY=firmware/sys; HW=firmware/platform/stm32f412rg; CF=firmware/app/config; DR=firmware/drivers/bcm43362; H=tests/host
INC="-I$HW -I$SY -I$CF -I$DR"
"""
BUILD = {
    # mit AddressSanitizer: Fehler bei den Laengen fallen nur so sicher auf
    "wpa2": "gcc -std=c99 -w -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -DFUZZ=20000 -I$SY -I$DR -I$H/wpa_ap $SY/sys_sha1.c $SY/sys_aes.c $DR/wpa2.c $H/wpa_ap/wpa_ap.c $H/test_wpa2.c -lcrypto -o t",
    "wcr": "gcc -std=c99 -w -O2 -I$SY $SY/sys_sha1.c $SY/sys_aes.c $H/test_wpa_crypto.c -o t",
    "wdrv": """gcc -std=c99 -w -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -I$SY -I$DR -I$H/wpa_ap -I$H/chip_sim $SY/sys_sha1.c $SY/sys_aes.c $DR/wpa2.c $DR/bcm_frame.c $DR/bcm_drv.c \
  $H/chip_sim/chip_sim.c $H/wpa_ap/wpa_ap.c $H/wpa_ap/sim_ap.c $H/test_bcm_wpa2.c -lcrypto -o t""",
    "sys": """gcc -std=c99 -w -O2 -DEDGE_FAIL_FAST -DEDGE_LWIP_STATS $NET_INC -I$SY -I$CF -I$H/chip_sim -I$H/net_sim -I$H/wpa_ap $NET_SRC $APP_SRC \
  $SY/sys_ring.c $SY/sys_rng.c $SY/sys_sha256.c $SY/sys_flash.c $SY/sys_lock_view.c $SY/sys_blob.c $SY/sys_sdio.c $SY/sys_netapp.c \
  $CF/config_store.c $CF/config_console.c $H/chip_sim/chip_sim.c $H/net_sim/net_sim.c $H/wpa_ap/wpa_ap.c $H/wpa_ap/sim_ap.c $H/test_sys.c "$LWIP"/*.o -lcrypto -o t""",
    "hw": """for f in sys_flash_stm32 sys_sdio_stm32 sys_uart_rx sys_rng_stm32 sys_led sys_qspi_stm32 sys_reset sys_supply_stm32 sys_keys; do
  gcc -std=gnu99 -w -O2 -DSYS_HW_MOCK -include $H/hw_mock/mock_hw.h $INC -c $HW/$f.c -o $f.o || exit 1; done
gcc -std=gnu99 -w -O2 -DSYS_HW_MOCK -DLED_USER_ACTIVE_LOW=1 -DLED_RGB_ACTIVE_LOW=1 -DLED_NET_ACTIVE_LOW=1 -Dsys_led_net=low_led_net -Dsys_led_init=low_led_init -Dsys_led_set=low_led_set -Dsys_led_rgb=low_led_rgb \
  -include $H/hw_mock/mock_hw.h $INC -c $HW/sys_led.c -o sys_led_low.o || exit 1
gcc -std=c99 -w -O2 $INC $H/test_hw.c $SY/sys_flash.c $SY/sys_sdio.c $SY/sys_ring.c $SY/sys_supply.c $CF/edge_config.c $CF/config_store.c sys_*.o -o t""",
    "p2": """D="-DEDGE_NET_ENABLE=1 -DEDGE_NET_PORT=1 -DEDGE_IWDG_ENABLE=1"
I="-I$H/phase2_stub -Ifirmware/drivers/oled -Ifirmware $INC -Ifirmware/app/phase2 -Ifirmware/net -Ifirmware/third_party/lwip/src/include -Ifirmware/third_party/st-mems"
for f in $SY/sys_ring.c $SY/sys_flash.c $SY/sys_sdio.c $SY/sys_supply.c firmware/app/phase2/sgp30.c firmware/app/phase2/mgas.c firmware/app/phase2/restart_ctl.c firmware/app/phase2/lps22.c firmware/app/phase2/panel.c; do gcc -std=c99 -w -O2 $D $I -c $f -o $(basename $f .c).o || exit 1; done
g++ -std=gnu++17 -w -O2 $D $I -Dmain=phase2_entry -c firmware/app/phase2/phase2_main.cpp -o m.o &&
g++ -std=gnu++17 -w -O2 $D $I $H/test_phase2_main.cpp firmware/core/log.cpp m.o sys_*.o sgp30.o mgas.o restart_ctl.o lps22.o panel.o -o t""",
    "oled": "gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Ifirmware/drivers/oled firmware/drivers/oled/oled.c $H/test_oled.c -o t",
    "slots": """I="-I$H/phase2_stub -Ifirmware/drivers/oled -Ifirmware/app/phase2 -Ifirmware/net -Ifirmware/drivers/bcm43362 -Ifirmware/app/config -Ifirmware/third_party/lwip/src/include -Ifirmware/third_party/st-mems"; A=firmware/app/phase2
gcc -std=gnu99 -w -O2 -DEDGE_NET_ENABLE=1 -DEDGE_NET_PORT=1 $I $A/phase2_slots.c $A/lps22.c $A/app_logic.c $A/net_step.c $A/wifi_step.c $A/mqtt_step.c $H/test_phase2_slots.c -o t""",
    "layout": "true",
    "supply": "gcc -std=c99 -w -O2 -Ifirmware/sys firmware/sys/sys_supply.c $H/test_sys_supply.c -o t",
    "mem": "gcc -std=c99 -w -O2 -Ifirmware/sys firmware/sys/sys_mem.c $H/test_sys_mem.c -o t",
    "txp": "gcc -std=c99 -w -O2 -Ifirmware/app/phase2 firmware/app/phase2/txp_ctl.c $H/test_txp_ctl.c -o t",
    "panel": "gcc -std=c99 -w -O2 -Ifirmware/app/phase2 firmware/app/phase2/panel.c $H/test_panel.c -o t",
    "lps": "gcc -std=c99 -w -O2 -Ifirmware/app/phase2 firmware/app/phase2/lps22.c $H/test_lps22.c -o t",
    "disc": "gcc -std=c99 -w -O2 -Ifirmware/app/phase2 firmware/app/phase2/discovery.c firmware/app/phase2/net_step.c firmware/app/phase2/wifi_step.c firmware/app/phase2/mqtt_step.c $H/test_discovery.c -o t",
    "mbpdu": "gcc -std=c99 -w -O2 -Ifirmware/app/phase2 -I$CF firmware/app/phase2/led_ctl.c firmware/app/phase2/restart_ctl.c firmware/app/phase2/txp_ctl.c firmware/app/phase2/modbus_pdu.c $H/test_modbus_pdu.c -o t",
    "restart": "gcc -std=c99 -w -O2 -Ifirmware/app/phase2 firmware/app/phase2/restart_ctl.c $H/test_restart_ctl.c -o t",
    "net6": """gcc -std=c99 -w -O2 -DEDGE_ONLY_V6 -DEDGE_LWIP_STATS $NET_INC -I$H/chip_sim -I$H/net_sim -I$H/wpa_ap $NET_SRC $APP_SRC $H/chip_sim/chip_sim.c \
  $H/net_sim/net_sim.c $H/wpa_ap/wpa_ap.c $H/wpa_ap/sim_ap.c $H/test_edge_net.c $LWIP/*.o -lcrypto -o t""",
    "drv": """D=firmware/drivers/bcm43362; gcc -std=c99 -w -O2 -DEDGE_ONLY_REC -DBCM_HOST_WPA2=0 -I$D -I$H/chip_sim -I$H/port_contract -Ifirmware/app/phase2 $D/bcm_frame.c $D/bcm_drv.c \
  $H/chip_sim/chip_sim.c $H/chip_sim/test_bcm_drv.c $H/port_contract/port_adapter.c firmware/app/phase2/wifi_step.c -o t""",
}
RUN = {"net6": "timeout 90 ./t", "wpa2": "timeout 120 ./t", "wcr": "timeout 60 ./t", "wdrv": "timeout 120 ./t", "supply": "timeout 60 ./t", "mem": "timeout 60 ./t", "restart": "timeout 60 ./t", "panel": "timeout 60 ./t", "lps": "timeout 60 ./t", "disc": "timeout 60 ./t", "mbpdu": "timeout 60 ./t", "txp": "timeout 60 ./t", "drv": "timeout 120 ./t", "sys": "timeout 120 ./t", "hw": "timeout 120 ./t", "p2": "timeout 60 ./t", "slots": "timeout 60 ./t", "oled": "timeout 60 ./t", "layout": "python3 tests/host/test_layout.py ."}


def one(base, lwip, mut):
    name, rel, old, new, kind = mut
    d = pathlib.Path(tempfile.mkdtemp(dir=base))
    try:
        for part in ("firmware", "tests/host"):
            shutil.copytree(ROOT / part, d / part)
        f = d / rel
        text = f.read_bytes().decode("utf-8").replace("\r\n", "\n")
        if text.count(old) != 1:
            return name, "SKRIPTFEHLER: Stelle %d mal gefunden" % text.count(old)
        f.write_bytes(text.replace(old, new).encode("utf-8"))
        env = ENV + 'LWIP="%s"\n' % lwip
        rc, out = sh(env + BUILD[kind], d)
        if rc != 0:
            return name, "SKRIPTFEHLER: uebersetzt nicht\n" + out[-800:]
        rc, out = sh(env + RUN[kind], d)
        return name, "erkannt" if rc != 0 else "NICHT ERKANNT"
    finally:
        shutil.rmtree(d, ignore_errors=True)


def main():
    want = sys.argv[1] if len(sys.argv) > 1 else ""
    muts = [m for m in M if want in m[0]]
    with tempfile.TemporaryDirectory() as base:
        lwip = pathlib.Path(base) / "lwip"
        lwip.mkdir()
        rc, out = sh(ENV + 'for f in $LWIP_SRC; do gcc -std=c99 -w -O2 -DEDGE_LWIP_STATS $NET_INC -c $f -o "%s"/$(basename $f .c).o || exit 1; done' % lwip, ROOT, 900)
        if rc != 0:
            sys.exit("lwIP uebersetzt nicht\n" + out)
        # Zuerst ohne Fehler: jeder Testtyp muss gruen sein, sonst sagt "erkannt" nichts
        for kind in sorted({m[4] for m in muts}):
            d = pathlib.Path(tempfile.mkdtemp(dir=base))
            for part in ("firmware", "tests/host"):
                shutil.copytree(ROOT / part, d / part)
            env = ENV + 'LWIP="%s"\n' % lwip
            rc, out = sh(env + BUILD[kind] + "\n" + RUN[kind], d)
            if rc != 0:
                sys.exit("ohne eingebauten Fehler schon rot: %s\n%s" % (kind, out[-2000:]))
        with concurrent.futures.ThreadPoolExecutor(3) as pool:
            res = []
            for r in pool.map(lambda m: one(base, lwip, m), muts):
                res.append(r)
                print("%d/%d %s %s" % (len(res), len(muts), r[0], r[1].split("\n")[0]), file=sys.stderr, flush=True)
    found = sum(1 for _, r in res if r == "erkannt")
    for n, r in res:
        if r != "erkannt":
            print(n, r)
    print("gegenprobe_sys: %d Fehler eingebaut, %d erkannt" % (len(res), found))
    return 0 if found == len(res) else 1


if __name__ == "__main__":
    sys.exit(main())
