#!/usr/bin/env python3
"""Gegenprobe fuer firmware/sys, die Hardwareschichten und phase2_main.cpp: Fehler absichtlich einbauen, Test muss rot werden.

    python3 tests/host/gegenprobe_sys.py [Teil des Namens]

Arbeitet nur in einem temporaeren Ordner, die Quellen bleiben unveraendert. Kein Board. Braucht gcc, g++, python3.
Laufzeit auf dem Raspberry Pi 3B+: etwa 10 Minuten.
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
DRV = "firmware/drivers/bcm43362/"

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
    ("sdio-datenfehler", HW + "sys_sdio_stm32.c", "if (s & DATAERR) { data_off(); return -1; }", "", "hw"),
    ("sdio-dmafehler", HW + "sys_sdio_stm32.c", "return rc ? -1 : 0;\n}\nstatic int h_wide4", "return 0;\n}\nstatic int h_wide4", "hw"),
    ("sdio-suche-merken", HW + "sys_sdio_stm32.c", "g_en.st = 0u; g_en.n = 0u;                                                  /*", ";                                                  /*", "hw"),
    ("sdio-r5", HW + "sys_sdio_stm32.c", "return (g_resp & R5_ERR) ? -1 : 0;", "return 0;", "hw"),
    ("sdio-laenge", SY + "sys_sdio.c", "return (len & (len - 1u)) == 0u;", "return 1;", "sys"),
    ("sdio-zurueckkopieren", SY + "sys_sdio.c", "if (rc == 0 && !wr) for", "if (rc == 0 && wr) for", "sys"),
    ("sdio-merker-bleibt", SY + "sys_sdio.c", "s->irq_flag = 0u;\n    if (!r", "if (!r", "sys"),
    ("sdio-suchfrist", SY + "sys_sdio.c", "> SYS_SDIO_ENUM_MS) goto fail;", "> SYS_SDIO_ENUM_MS * 100u) goto fail;", "sys"),
    ("sdio-meldung", SY + "sys_sdio.c", "{ s->irq_flag = 1u; }", "{ s->irq_flag = 0u; }", "sys"),
    ("treiber-ohne-nachsehen", DRV + "bcm_drv.c", "|| now_ms - d->t_poll >= BCM_POLL_MS))", "))", "sys"),
    # Anzeige der Sperre
    ("sperre-blitze", SY + "sys_lock_view.c", "== BCM_LOCK_UNSTABLE ? 3u : 2u", "== BCM_LOCK_UNSTABLE ? 2u : 2u", "sys"),
    ("sperre-wiederholt", SY + "sys_lock_view.c", "if (v->seen && v->locked == locked && v->reason == r) return 0;", "", "sys"),
    ("sperre-aufgehoben", SY + "sys_lock_view.c", 'puts(ctx, "WLAN-Sperre aufgehoben\\r\\n");', ";", "sys"),
    ("sperre-led", SY + "sys_netapp.c", "sys_lock_led(locked, reason, now_ms)", "0", "sys"),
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
    ("halt-led", SY + "sys_netapp.c", "halt_step(a, now_ms);\n        if (a->p.led != 0) a->p.led(a->p.ctx, 0);", "halt_step(a, now_ms);\n        if (a->p.led != 0) a->p.led(a->p.ctx, 1);", "sys"),
    ("abbruch-konsole-tot", P2, "sys_netapp_char(&g_app, static_cast<char>(c));", "if (g_p.app.abort_code == APP_ABORT_NONE) sys_netapp_char(&g_app, static_cast<char>(c));", "p2"),
    ("abbruch-messwerte", P2, "if (g_p.app.abort_code == APP_ABORT_NONE) {\n                log_frame", "{\n                log_frame", "p2"),
    ("messwert-ungueltig", P2, "if (g_p.hts_ok) {\n                    (void)sys_netapp_measure", "{\n                    (void)sys_netapp_measure", "p2"),
    ("konsole-ohne-tritt", P2, "board::watchdog_kick();\n            sys_netapp_char", "sys_netapp_char", "p2"),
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
    "sys": """gcc -std=c99 -w -O2 -DEDGE_LWIP_STATS $NET_INC -I$SY -I$CF -I$H/chip_sim -I$H/net_sim $NET_SRC $APP_SRC \
  $SY/sys_ring.c $SY/sys_rng.c $SY/sys_sha256.c $SY/sys_flash.c $SY/sys_lock_view.c $SY/sys_blob.c $SY/sys_sdio.c $SY/sys_netapp.c \
  $CF/config_store.c $CF/config_console.c $H/chip_sim/chip_sim.c $H/net_sim/net_sim.c $H/test_sys.c "$LWIP"/*.o -o t""",
    "hw": """for f in sys_flash_stm32 sys_sdio_stm32 sys_uart_rx sys_rng_stm32 sys_led; do
  gcc -std=gnu99 -w -O2 -DSYS_HW_MOCK -include $H/hw_mock/mock_hw.h $INC -c $HW/$f.c -o $f.o || exit 1; done
gcc -std=c99 -w -O2 $INC $H/test_hw.c $SY/sys_flash.c $SY/sys_sdio.c $SY/sys_ring.c $CF/edge_config.c $CF/config_store.c sys_*.o -o t""",
    "p2": """D="-DEDGE_NET_ENABLE=1 -DEDGE_NET_PORT=1 -DEDGE_IWDG_ENABLE=1"
I="-I$H/phase2_stub -Ifirmware $INC -Ifirmware/app/phase2 -Ifirmware/net -Ifirmware/third_party/lwip/src/include -Ifirmware/third_party/st-mems"
for f in $SY/sys_ring.c $SY/sys_flash.c $SY/sys_sdio.c; do gcc -std=c99 -w -O2 $D $I -c $f -o $(basename $f .c).o || exit 1; done
g++ -std=gnu++17 -w -O2 $D $I -Dmain=phase2_entry -c firmware/app/phase2/phase2_main.cpp -o m.o &&
g++ -std=gnu++17 -w -O2 $D $I $H/test_phase2_main.cpp firmware/core/log.cpp m.o sys_*.o -o t""",
    "layout": "true",
}
RUN = {"sys": "timeout 120 ./t", "hw": "timeout 120 ./t", "p2": "timeout 60 ./t", "layout": "python3 tests/host/test_layout.py ."}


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
            res = list(pool.map(lambda m: one(base, lwip, m), muts))
    found = sum(1 for _, r in res if r == "erkannt")
    for n, r in res:
        if r != "erkannt":
            print(n, r)
    print("gegenprobe_sys: %d Fehler eingebaut, %d erkannt" % (len(res), found))
    return 0 if found == len(res) else 1


if __name__ == "__main__":
    sys.exit(main())
