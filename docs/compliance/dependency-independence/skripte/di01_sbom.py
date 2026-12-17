#!/usr/bin/env python3
"""DI-01: drei CycloneDX-1.5-SBOMs aus dem Repository-Stand HEAD und den Nachweisen in ../nachweise.

Aufruf:  python -I di01_sbom.py <Repository> <Ergebnisordner>
Liest das Repository nur ueber git (cat-file, ls-tree, ohne optionale Sperren). Schreibt nur in den Ergebnisordner.
"""
import collections
import hashlib
import json
import pathlib
import re
import subprocess
import sys
import uuid

REPO = pathlib.Path(sys.argv[1]).resolve()
OUT = pathlib.Path(sys.argv[2]).resolve()
NW = OUT / "nachweise"
assert REPO not in OUT.parents and OUT != REPO, "Ergebnisordner darf nicht im Repository liegen"


def git(*a, data=None):
    return subprocess.run(["git", "--no-optional-locks", "-C", str(REPO), *a], input=data, capture_output=True, check=True).stdout


COMMIT = git("rev-parse", "HEAD").decode().strip()
STAMP = git("show", "-s", "--format=%cI", "HEAD").decode().strip()
tree = []
for line in git("ls-tree", "-r", "HEAD").decode().splitlines():
    meta, path = line.split("\t", 1)
    tree.append((meta.split()[2], path))
raw = git("cat-file", "--batch", data="".join(o + "\n" for o, _ in tree).encode())
FILES, pos = {}, 0
for _, path in tree:
    end = raw.index(b"\n", pos)
    size = int(raw[pos:end].split()[2])
    FILES[path] = raw[end + 1:end + 1 + size]
    pos = end + 2 + size


def sha(b):
    return hashlib.sha256(b).hexdigest()


def prop(name, value):
    return {"name": "edgenode:" + name, "value": str(value)}


def filecomp(path, extra=()):
    return {"type": "file", "bom-ref": "file:" + path, "name": path, "hashes": [{"alg": "SHA-256", "content": sha(FILES[path])}],
            "properties": [prop("bytes", len(FILES[path])), *extra]}


def lic(spdx=None, name=None):
    return [{"license": {"id": spdx}}] if spdx else [{"license": {"name": name}}]


OWN_LIC = lic("MIT")   # seit 2026-12-17: ADR-08 E1, Datei LICENSE
OWN_COPY = "Copyright (c) 2026 Erik Denzler, Evolved Digital"
UNKNOWN = lic(name="UNBEKANNT")


def comp(ref, ctype, name, **kw):
    c = {"type": ctype, "bom-ref": ref, "name": name}
    c.update({k.replace("_", "-"): v for k, v in kw.items() if v is not None})
    if kw.get("licenses") is OWN_LIC and "copyright" not in c:
        c["copyright"] = OWN_COPY
    return c


def bom(kind, meta, components, deps=None, compositions=None, extra_props=()):
    d = {"$schema": "http://cyclonedx.org/schema/bom-1.5.schema.json", "bomFormat": "CycloneDX", "specVersion": "1.5",
         "serialNumber": "urn:uuid:" + str(uuid.uuid5(uuid.NAMESPACE_URL, "edgenode-di01/%s/%s" % (kind, COMMIT))), "version": 1,
         "metadata": {"timestamp": STAMP, "component": meta,
                      "tools": {"components": [comp("tool:di01_sbom", "application", "di01_sbom.py", version="1",
                                                    hashes=[{"alg": "SHA-256", "content": sha(pathlib.Path(__file__).read_bytes())}])]},
                      "properties": [prop("sbom-art", kind), prop("git-commit", COMMIT), prop("git-branch", "main"), *extra_props]},
         "components": components}
    if deps:
        d["dependencies"] = [{"ref": k, "dependsOn": sorted(v)} for k, v in deps.items()]
    if compositions:
        d["compositions"] = compositions
    return d


# ---------------------------------------------------------------- Binaeranteile aus den Map-Dateien
FLASH = (".isr_vector", ".text", ".rodata", ".init_array", ".fini_array", ".data")


def group(path):
    m = re.search(r"([^/]+\.a)\((.+)\)$", path)
    if m:
        return "lib:%s(%s)" % (m.group(1), m.group(2))
    m = re.search(r"/(crt\w+\.o)$", path)
    if m:
        return "lib:" + m.group(1)
    p = path.split("phase2.elf.dir/")[-1].split("edgenode.elf.dir/")[-1]
    if "third_party/lwip" in p:
        return "lwip"
    if "HTS221" in p:
        return "hts221"
    if "LSM6DSL" in p:
        return "lsm6dsl"
    if "lis2mdl" in p:
        return "lis2mdl"
    if "third_party/ssd1306" in p:
        return "ssd1306"
    for k, v in (("app/config", "own:config"), ("app/phase2", "own:phase2"), ("drivers/bcm43362", "own:bcm43362"), ("net/", "own:net"),
                 ("sys/", "own:sys"), ("platform/", "own:platform"), ("core/", "own:core"), ("app/main", "own:app-main")):
        if p.startswith(k):
            return v
    return p


def sizes(mapjson):
    d = json.loads((NW / mapjson).read_text())
    tot = collections.defaultdict(lambda: [0, 0])
    for sec, parts in d["contrib"].items():
        for p, n in parts.items():
            if sec in FLASH:
                tot[group(p)][0] += n
            if sec in (".data", ".bss"):
                tot[group(p)][1] += n
    return {k: tuple(v) for k, v in tot.items() if v != [0, 0]}


PORT = sizes("port/map_contrib.json")
BOARD = sizes("variants/p2w_contrib.json")
(NW / "port" / "anteile.json").write_text(json.dumps({"netzabbild": PORT, "boardstand": BOARD}, indent=1))

# ---------------------------------------------------------------- Source-SBOM
OWN = {
    "own:app-main": ("Grundgeruest (edgenode.elf)", ["firmware/app/main.cpp"]),
    "own:core": ("Logging-Kern", "firmware/core/"),
    "own:phase2": ("Sensorik, Anzeige, Automaten, Discovery", "firmware/app/phase2/"),
    "own:config": ("Konfiguration, Speicher, Konsole", "firmware/app/config/"),
    "own:bcm43362": ("WLAN-Hosttreiber und Firmware-Lader", "firmware/drivers/bcm43362/"),
    "own:net": ("lwIP-Anbindung und Netzbetrieb", "firmware/net/"),
    "own:sys": ("SDIO-Bus, Flash, Zufall, SHA-256, Sperranzeige, Netzanwendung", "firmware/sys/"),
    "own:platform": ("STM32F412-Registerschicht, Startcode, Linkerskript", "firmware/platform/stm32f412rg/"),
    "own:build": ("CMake- und Toolchain-Dateien", ["firmware/CMakeLists.txt", "firmware/cmake/phase2.cmake", "firmware/cmake/check_phase2_symbols.sh", "cmake/arm-none-eabi.cmake"]),
    "own:tools": ("Hilfsskripte", "tools/"),
    "own:config-record": ("Datensatz-Werkzeug", ["firmware/tools/config_record.py"]),
    "own:tests-host": ("Host-Tests und Simulatoren", "tests/host/"),
    "own:tests-board": ("RAM-Testprogramme fuer das Board", "tests/board/"),
    "own:tests-misc": ("Messstubs und fruehere Versuchsprogramme", ["tests/measure/", "tests/oled_sensor/", "tests/whoami/"]),
}


def under(sel):
    sels = sel if isinstance(sel, list) else [sel]
    return sorted(p for p in FILES for s in sels if p == s or (s.endswith("/") and p.startswith(s)))


src = []
for ref, (title, sel) in OWN.items():
    fs = under(sel)
    src.append(comp(ref, "library" if not ref.startswith("own:tests") and ref not in ("own:tools", "own:build") else "application",
                    ref[4:], description=title, version=COMMIT[:7], licenses=OWN_LIC, scope="excluded" if ref.startswith("own:tests") or ref in ("own:tools",) else "required",
                    components=[filecomp(p) for p in fs], properties=[prop("herkunft", "eigener Code"), prop("dateien", len(fs))]))

lwip_files = under("firmware/third_party/lwip/")
compiled = {l.split()[0] for l in (NW / "port" / "objects.txt").read_text().splitlines()}
compiled_src = {re.sub(r"^\./CMakeFiles/phase2\.elf\.dir/", "firmware/", o)[:-4] for o in compiled}
src.append(comp("lwip", "library", "lwIP", version="2.2.1", licenses=lic("BSD-3-Clause"),
                copyright="Copyright (c) 2001, 2002 Swedish Institute of Computer Science und weitere laut Dateikoepfen",
                purl="pkg:github/lwip-tcpip/lwip@STABLE-2_2_1_RELEASE",
                externalReferences=[{"type": "vcs", "url": "https://github.com/lwip-tcpip/lwip", "comment": "Commit 77dcd25a72509eb83f72b033d219b1d40cd8eb95 laut NOTICE.md"}],
                pedigree={"notes": "Zwei eigene Fehlerkorrekturen in src/apps/mqtt/mqtt.c, Funktion mqtt_parse_incoming (NOTICE.md). Original-SHA-256 f0049a7c8736fe51eb02667efe065599df8647b6aef8132a89e9abcad41f038a. Nicht an das lwIP-Projekt gemeldet."},
                components=[filecomp(p, [prop("uebersetzt-im-netzabbild", p in compiled_src)]) for p in lwip_files],
                properties=[prop("lizenztext", "firmware/third_party/lwip/COPYING"), prop("ausnahme", "src/include/netif/ppp/ppp_impl.h mit eigenem freizuegigem Text (NOTICE.md), erzeugt keinen Code")]))


def third(ref, name, files, spdx, **kw):
    return comp(ref, "library", name, licenses=lic(spdx), components=[filecomp(p) for p in files], **kw)


st = "firmware/third_party/st-mems/"
MS = [{"type": "vcs", "url": "https://github.com/microsoft/devkit-sdk", "comment": "Commit a02676631eb7... laut NOTICE.md / docs/abhaengigkeiten.md"}]
src.append(third("hts221", "ST HTS221 driver", [st + "HTS221_driver.c", st + "HTS221_driver.h"], "BSD-3-Clause", version="1.1",
                 copyright="Copyright (c) 2016 STMicroelectronics", externalReferences=MS,
                 properties=[prop("geaendert", "HTS221_driver.h (Variante B, NOTICE.md)")]))
src.append(third("lsm6dsl", "ST LSM6DSL driver", [st + "LSM6DSL_acc_gyro_driver.c", st + "LSM6DSL_acc_gyro_driver.h"], "BSD-3-Clause", version="UNBEKANNT",
                 copyright="Copyright (c) 2016 STMicroelectronics", externalReferences=MS))
src.append(third("lis2mdl", "ST lis2mdl-pid", [st + "lis2mdl_reg.c", st + "lis2mdl_reg.h", st + "LICENSE-ST-lis2mdl-pid.txt"], "BSD-3-Clause", version="UNBEKANNT",
                 copyright="Copyright (c) 2019/2021 STMicroelectronics", purl="pkg:github/STMicroelectronics/lis2mdl-pid",
                 properties=[prop("lizenztext", "Datei st-mems/LICENSE-ST-lis2mdl-pid.txt (seit f9e450c im Repository, SHA-256 b54f36a4...), zusaetzlich in st-mems/NOTICE.md und THIRD-PARTY-NOTICES"),
                             prop("upstream-commit", "UNBEKANNT")]))
src.append(third("ssd1306", "stm32-ssd1306 (afiskon, Ursprung 4ilo)", under("firmware/third_party/ssd1306/"), "MIT", version="5499db3a7d6b0101bf8dd096347e6bd541c2ae5d",
                 copyright="Copyright (c) 2018 Aleksander Alekseev; Copyright (c) 2016 Olivier Van den Eede",
                 purl="pkg:github/afiskon/stm32-ssd1306@5499db3a7d6b0101bf8dd096347e6bd541c2ae5d",
                 pedigree={"notes": "HAL entfernt, Port-Schnittstelle eingefuehrt, Schriften auf Font_6x8 reduziert (NOTICE.md)."}))
nv = [l.split() for l in FILES["tests/host/nuttx_ref/nuttx.sha256"].decode().splitlines() if l.strip()]
src.append(comp("nuttx-ref", "library", "Apache NuttX (Vergleichsreferenz, nicht im Repository)", version="baa5099495546c2a960ce028f02ab3277ed99ca7",
                scope="excluded", licenses=lic(name="Apache-2.0 laut NuttX-Projekt; im Repository nicht belegt"),
                externalReferences=[{"type": "vcs", "url": "https://github.com/apache/nuttx"}],
                properties=[prop("verwendung", "nur fuer Differenztests, wird bei Bedarf geholt; %d Dateien mit SHA-256 in tests/host/nuttx_ref/nuttx.sha256" % len(nv))]))
rest = sorted(set(FILES) - {c["name"] for top in src for c in top.get("components", [])})
src.append(comp("docs-und-sonstiges", "data", "Dokumentation und uebrige Dateien", version=COMMIT[:7], scope="excluded",
                components=[filecomp(p) for p in rest]))

DOC = lambda path, comment: {"type": "documentation", "url": path, "comment": comment}
EVID = [{"type": "license", "url": "LICENSE", "comment": "MIT, Copyright (c) 2026 Erik Denzler, Evolved Digital (ADR-08 E1)"},
        DOC("THIRD-PARTY-NOTICES", "Urheber, Quellen und Lizenztexte der Fremdkomponenten"),
        DOC("docs/adr/ADR-08-lizenzpruefung.md", "Lizenzpolitik, Entscheidungen E1 bis E5"),
        DOC("docs/compliance/laufzeit-lizenzen.md", "newlib-Objekte, GCC-Startobjekte, Werbeklausel"),
        DOC("docs/compliance/bcm43362-clean-room.md", "Textvergleich WLAN-Treiber gegen NuttX, Linux brcmfmac, wifi-host-driver"),
        DOC("docs/compliance/wlan-entkopplung.md", "Chip-Firmware ausserhalb des MIT-Baums"),
        DOC("docs/compliance/nvram-variante-b.md", "eigener NVRAM-Stand, alle Werte offen")]
root_src = comp("edgenode-source", "application", "HomeSphere.EdgeNode", version=COMMIT[:7], licenses=OWN_LIC, externalReferences=EVID)
s_bom = bom("source", root_src, src, deps={
    "edgenode-source": [c["bom-ref"] for c in src if c.get("scope") != "excluded"],
    "own:phase2": ["hts221", "lsm6dsl", "lis2mdl", "ssd1306", "own:core", "own:platform"],
    "own:net": ["lwip", "own:bcm43362", "own:config", "own:phase2"],
    "own:sys": ["own:net", "own:config", "own:bcm43362"],
}, extra_props=[prop("dateien-in-HEAD", len(FILES)), prop("stm32-hal", "nicht vorhanden"), prop("cmsis", "nicht vorhanden"),
                 prop("lizenz-eigener-code", "MIT, Rechteinhaber Erik Denzler, Evolved Digital (seit f9e450c; frueher Proprietaer/intern)"),
                 prop("hinweis", "beschreibt den committeten Stand HEAD; Dokumente im Arbeitsbaum, die nicht committet sind, fehlen hier")])

# ---------------------------------------------------------------- Build-SBOM
pkgs = {}
for l in (NW / "tool" / "packages.txt").read_text().splitlines():
    n, v, s = (l.split("|") + ["", ""])[:3]
    pkgs[n] = v
PKG_LIC = {
    "cmake": lic(name="BSD-3-Clause (u. a.), laut /usr/share/doc/cmake/copyright"),
    "ninja-build": lic("Apache-2.0"),
    "make": lic(name="GPL-3.0-or-later laut copyright-Datei"),
    "openocd": lic(name="GPL (mit BSD-3-Clause-Teilen) laut copyright-Datei"),
    "python3.10-minimal": lic("Python-2.0"),
    "gcc-11": lic(name="GPL-3.0-or-later mit GCC Runtime Library Exception 3.1 laut copyright-Datei"),
    "g++-11": lic(name="wie gcc-11"),
    "binutils-arm-none-eabi": lic(name="GPL-3.0-or-later laut copyright-Datei"),
    "coreutils": lic(name="GPL-3.0-or-later laut copyright-Datei"),
    "gcc-arm-none-eabi": lic(name="Paketdatei: GPL (nur Paketierung). Lizenz des Compilers selbst dort nicht belegt: UNBEKANNT"),
    "libstdc++-arm-none-eabi-newlib": lic(name="Paketdatei: GPL (nur Paketierung). Lizenz der Bibliothek selbst dort nicht belegt: UNBEKANNT"),
    "libnewlib-arm-none-eabi": lic(name="Sammlung mehrerer Lizenzen (BSD-artig; Paketdatei nennt auch GPL/LGPL-Teile)"),
}
bld = []
for name, ver in sorted(pkgs.items()):
    ctype = "library" if name.startswith("lib") else "application"
    bld.append(comp("pkg:" + name, ctype, name, version=ver, licenses=PKG_LIC.get(name, UNKNOWN),
                    purl="pkg:deb/ubuntu/%s@%s?arch=armhf&distro=ubuntu-22.04" % (name, ver.replace(":", "%3A").replace("+", "%2B")), properties=[]))
byref = {c["bom-ref"]: c for c in bld}
for l in (NW / "tool" / "versions.txt").read_text().splitlines():
    t, path, ver, pkg = (l.split("|") + [""])[:4]
    target = byref.get("pkg:" + pkg)
    if target is None:
        bld.append(comp("tool:" + t, "application", t, version=ver, licenses=UNKNOWN, properties=[prop("pfad", path), prop("paket", "UNBEKANNT")]))
    else:
        target["properties"].append(prop("werkzeug", "%s | %s | %s" % (t, path, ver)))
seen = set()
for l in (NW / "port" / "linked_libs.txt").read_text().splitlines():
    path, h, pkg = (l.split() + [""])[:3]
    if path in seen:
        continue
    seen.add(path)
    bld.append(comp("linkinput:" + path, "file", path, hashes=[{"alg": "SHA-256", "content": h}],
                    properties=[prop("paket", pkg or "UNBEKANNT"), prop("bytes-im-netzabbild", sum(v[0] for k, v in PORT.items() if k == "lib:" + path.rsplit("/", 1)[-1] or k.startswith("lib:" + path.rsplit("/", 1)[-1] + "(")))]))
for ref, name, ver, note in (("host:git", "git", "2.55.0.windows.5", "Versionsverwaltung auf dem Arbeitsplatz"),
                             ("host:python-pc", "Python (Arbeitsplatz)", "3.12.10", "Auswertung DI-01, nicht Teil des Firmware-Baus"),
                             ("host:plink", "PuTTY plink", "0.83", "Uebertragung zum Baurechner"),
                             ("host:openssh-git-bash", "Git Bash (sh, sed, awk, tar)", "UNBEKANNT", "Aufrufumgebung auf dem Arbeitsplatz"),
                             ("tool:stlink-tools", "stlink-tools", "UNBEKANNT", "in docs/abhaengigkeiten.md gelistet, Installation in DI-01 nicht erhoben"),
                             ("tool:dfu-util", "dfu-util", "UNBEKANNT", "in docs/abhaengigkeiten.md gelistet, Installation in DI-01 nicht erhoben"),
                             ("tool:cyclonedx", "CycloneDX-Werkzeug", "nicht vorhanden", "cyclonedx-py, cyclonedx-cli, syft: nicht installiert"),
                             ("tool:jsonschema", "python3-jsonschema", "UNBEKANNT", "Pruefung der SBOMs gegen das Schema 1.5")):
    bld.append(comp(ref, "application", name, version=ver, licenses=UNKNOWN, scope="excluded", properties=[prop("zweck", note)]))
opts = [prop("cmake-build-type", "Release (C/C++: -O3 -DNDEBUG)"),
        prop("cpu-flags", "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections"),
        prop("cxx-zusatz", "-fno-exceptions -fno-rtti"), prop("standards", "gnu11, gnu++17"),
        prop("link", "--gc-sections --specs=nano.specs --specs=nosys.specs, eigenes Linkerskript"),
        prop("netzabbild", "EDGE_PHASE2=ON EDGE_NET_ENABLE=ON EDGE_NET_PORT=ON EDGE_IWDG_ENABLE=ON"),
        prop("generator", "Ninja"), prop("host-tests", "gcc/g++ 11.4.0, je einmal mit -O1 -g -fsanitize=address,undefined und mit -O2"),
        prop("ram-testprogramme", "tests/board/common/build.sh (eigene Aufrufe von arm-none-eabi-gcc)")]
b_bom = bom("build", comp("edgenode-build", "application", "Bauumgebung HomeSphere.EdgeNode", version=COMMIT[:7]), bld, extra_props=opts)

# ---------------------------------------------------------------- Runtime-SBOM
hashes = {l.split()[2]: (l.split()[0], int(l.split()[1])) for l in (NW / "variants" / "hashes.txt").read_text().splitlines()}
bin_h, bin_n = hashes["port/phase2.bin"]
elf_h, elf_n = hashes["port/phase2.elf"]
NAMES = {
    "own:phase2": ("Sensorik, Anzeige, Automaten, Discovery", OWN_LIC), "own:config": ("Konfiguration, Speicher, Konsole", OWN_LIC),
    "own:bcm43362": ("WLAN-Hosttreiber", OWN_LIC), "own:net": ("lwIP-Anbindung", OWN_LIC), "own:sys": ("Geraeteseite (portabel)", OWN_LIC),
    "own:platform": ("STM32-Registerschicht und Startcode", OWN_LIC), "own:core": ("Logging", OWN_LIC),
    "lwip": ("lwIP 2.2.1 mit MQTT-Client", lic("BSD-3-Clause")), "hts221": ("ST HTS221 driver", lic("BSD-3-Clause")),
    "lsm6dsl": ("ST LSM6DSL driver", lic("BSD-3-Clause")), "lis2mdl": ("ST lis2mdl-pid", lic("BSD-3-Clause")), "ssd1306": ("stm32-ssd1306", lic("MIT")),
    "*fill*": ("Fuellbytes des Linkers", None),
}
ARM = lic(name="BSD-artig, 3 Bedingungen (ARM Ltd, Namensverbot); newlib 3.3.0, Quelltextkopf gelesen")
NEWLIB_LIC = {
    "memcpy.o": ARM, "strcmp.o": ARM,
    "strlen.o": lic("BSD-3-Clause"), "memchr.o": lic("BSD-3-Clause"),
    "ctype_.o": lic("BSD-4-Clause-UC"),
    "init.o": lic(name="CodeSourcery-Freizuegigkeitstext (Vermerk in allen Kopien), newlib 3.3.0"),
    "memcmp.o": lic(name="kein Dateikopf; Sammelhinweis COPYING.NEWLIB (Red Hat, BSD-artig)"),
    "memset.o": lic(name="kein Dateikopf; Sammelhinweis COPYING.NEWLIB (Red Hat, BSD-artig)"),
    "memmove.o": lic(name="kein Dateikopf; Sammelhinweis COPYING.NEWLIB (Red Hat, BSD-artig)"),
}
run = []
for ref, (f, r) in sorted(PORT.items(), key=lambda x: -x[1][0]):
    if ref.startswith("lib:"):
        obj = ref[4:]
        lib = obj.split("(")[0]
        newlib = lib.startswith("libc") or lib in ("libm.a", "libnosys.a", "crt0.o")
        short = obj.split("lib_a-")[-1].rstrip(")") if "lib_a-" in obj else obj
        if newlib:
            li = NEWLIB_LIC.get(short, lic(name="newlib-Sammellizenz; Zuordnung zum einzelnen Objekt UNBEKANNT"))
        elif lib in ("crtbegin.o", "crti.o", "crtn.o", "crtend.o"):
            li = [{"expression": "GPL-3.0-or-later WITH GCC-exception-3.1"}]
        else:
            li = lic(name="GCC-Startobjekt; Lizenz aus den Paketdateien nicht belegt: UNBEKANNT")
        name = obj
    else:
        name, li = NAMES.get(ref, (ref, UNKNOWN))
    run.append(comp("run:" + ref, "library", name, licenses=li, scope="required",
                    properties=[prop("flash-bytes", f), prop("ram-bytes", r), prop("evidenz", "Linker-Map, nachweise/port/firmware.map")] +
                               ([prop("lizenznachweis", "docs/compliance/laufzeit-lizenzen.md, THIRD-PARTY-NOTICES")] if ref.startswith("lib:") else [])))


def ext(ref, ctype, name, props, **kw):
    return comp(ref, ctype, name, scope=kw.pop("scope", "required"), properties=[prop("im-abbild", "nein"), *props], **kw)


run.append(ext("ext:bcm43362-fw", "firmware", "BCM43362 WLAN-Chip-Firmware", [
    prop("dateiname", "43362A2_bin.c (Quelle), daraus Binaerdatei"), prop("bytes", 213732), prop("praesenz", "nicht vorhanden (weder Arbeitsplatz noch Baurechner, Stand 2026-12-16)"),
    prop("speicherort-geplant", "Flash ab 0x08040000 (Sektoren 6, 7), nicht beschrieben"),
    prop("herkunft", "eclipse-threadx/iot-devkit, MXChip/AZ3166/lib/wiced_sdk/binary_build/src/43362A2_bin.c (docs/referenzen.md)"),
    prop("nutzbarkeit-technisch", "Start und drei Leseabfragen auf dem Board belegt (Schritte C, D); Funkbetrieb UNBEKANNT"),
    prop("nutzbarkeit-rechtlich", "UNKLAR: kein Lizenztext (Gate G-B offen)"),
    prop("nicht-teil-von-mit", "ja: weder im MIT-Quellbaum noch im Repository oder in der Historie (ADR-08 E3, Option 1)"),
    prop("einbindung", "extern ueber den Flash-Bereich, Soll-Kopfdatei SYS_BLOB_REF_HEADER; docs/compliance/wlan-entkopplung.md"),
    prop("lizenzstand", "DI-02 F1 bis F3 offen")],
    version="5.90.230.38", hashes=[{"alg": "SHA-256", "content": "bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f"}], licenses=UNKNOWN))
run.append(ext("ext:nvram", "data", "NVRAM-Profil fuer EMW3166, Fassung M", [
    prop("dateiname", "wifi_nvram_image.h (Quelle), daraus Binaerdatei"), prop("bytes", 1066), prop("praesenz", "nicht vorhanden"),
    prop("herkunft", "MXCHIP/mico-os, Commit 9b09de78..., board/AZ3166; bitgleich in microsoft/devkit-sdk (NVRAM.md)"),
    prop("nutzbarkeit-technisch", "Chipstart damit belegt; Funkeignung UNBEKANNT"),
    prop("nutzbarkeit-rechtlich", "UNKLAR: Dateikopf Apache-2.0, gleiche Werte anderswo mit Weitergabeverbot (WIDERSPRUCH, NVRAM.md)"),
    prop("nicht-teil-von-mit", "ja: Herstellerdatei, nicht im Repository"),
    prop("ersatz", "Variante B (eigener NVRAM): docs/compliance/nvram-b.params, alle 27 Schluessel OFFEN, noch nicht verwendbar (ADR-08 E4)")],
    hashes=[{"alg": "SHA-256", "content": "e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4"}], licenses=UNKNOWN))
run.append(ext("ext:config", "data", "Konfigurationsdatensatz EDGC", [
    prop("bytes", 300), prop("sha-256", "entfaellt: entsteht je Geraet und enthaelt Zugangsdaten, wird bewusst nicht gehasht"),
    prop("speicherort", "Flash-Sektoren 10 und 11 (0x080C0000, 0x080E0000)"), prop("herkunft", "Konsole am Geraet oder firmware/tools/config_record.py"),
    prop("praesenz", "UNBEKANNT (Board-Flash nicht gelesen)")]))
run.append(ext("ext:chip-rom", "firmware", "ROM-Code des BCM43362", [prop("bytes", "UNBEKANNT"), prop("herkunft", "im Chip"), prop("lizenz", "mit dem Modul geliefert; Bedingungen UNBEKANNT")], version="UNBEKANNT", licenses=UNKNOWN))
for ref, name, note in (("svc:ap", "WLAN-Zugangspunkt mit WPA2-PSK/AES", "Aushandlung in der Chip-Firmware"),
                        ("svc:dhcp-dns", "DHCP- und DNS-Dienst im Netz", "DHCP entfaellt bei fester Adresse"),
                        ("svc:mqtt", "MQTT-3.1.1-Broker", "ohne TLS (ADR-03)"),
                        ("svc:ha", "Home Assistant (MQTT-Discovery)", "Empfaenger, fuer den Betrieb der Firmware nicht noetig")):
    run.append(ext(ref, "application", name, [prop("art", "externer Dienst"), prop("hinweis", note), prop("version", "UNBEKANNT")], scope="optional" if ref == "svc:ha" else "required"))
rroot = comp("phase2.bin", "firmware", "phase2.bin (EDGE_NET_PORT=ON)", version=COMMIT[:7], hashes=[{"alg": "SHA-256", "content": bin_h}], licenses=OWN_LIC,
             externalReferences=[DOC("THIRD-PARTY-NOTICES", "Lizenztexte der enthaltenen Fremdanteile"),
                                 DOC("docs/compliance/laufzeit-lizenzen.md", "Einzelnachweis der neun libc_nano-Objekte und der Startobjekte"),
                                 DOC("docs/compliance/wlan-entkopplung.md", "Chip-Firmware und NVRAM sind nicht im Abbild")],
             properties=[prop("bytes", bin_n), prop("elf-sha-256", elf_h), prop("elf-bytes", elf_n), prop("ladeadresse", "0x08000000"), prop("ende", "0x0801A9C4"),
                         prop("auf-dem-board", "nein; dort liegt phase2.bin ohne Netzbetrieb, SHA-256 5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4 (Stand laut letzter Messung in Schritt D, in DI-01 nicht gelesen)")])
r_bom = bom("runtime", rroot, run, deps={"phase2.bin": [c["bom-ref"] for c in run]},
            compositions=[{"aggregate": "complete", "assemblies": [c["bom-ref"] for c in run if c["bom-ref"].startswith("run:")]},
                          {"aggregate": "incomplete", "assemblies": [c["bom-ref"] for c in run if not c["bom-ref"].startswith("run:")]}])

for n, d in (("source", s_bom), ("build", b_bom), ("runtime", r_bom)):
    p = OUT / ("edgenode-%s.cdx.json" % n)
    p.write_text(json.dumps(d, indent=1, ensure_ascii=False), encoding="utf-8")
    print(n, len(d["components"]), "Komponenten", p.stat().st_size, "Byte")
print("Netzabbild Flash/RAM:", sum(v[0] for v in PORT.values()), sum(v[1] for v in PORT.values()), "| Board Flash:", sum(v[0] for v in BOARD.values()))
for k, v in sorted(PORT.items(), key=lambda x: -x[1][0]):
    print("  port", k, v)
for k, v in sorted(BOARD.items(), key=lambda x: -x[1][0]):
    print("  board", k, v)
