"""cg05_volatile_access: every access to a volatile object happens (ledger CG-05).

C11 5.1.2.3p6: accesses to volatile objects are evaluated strictly by the
rules of the abstract machine. Three optimisations used to delete them:
  * the -O2 native peephole deleted the reload in `vg = 5; h = vg;`
    (opt_store_load_abs; opt_store_load_dp for a local; and the
    cross-instruction opt_extended_redundant_load);
  * the -O1 p-code pass dropped a discarded read, `vg;` (LOD/LDO + POP);
  * the -O2 SSA pass replaced a read of a local with the constant last
    stored to it.
ORCA/C 2.2 keeps them by turning those optimisations off once a volatile
qualifier has been seen (CGI.pas `volatile`, set in Parser.pas; DAG.pas
SideEffects, Native.pas's duplicate-STZ rule). cciigs did the same per
function until ledger TST-21; it now names the volatile objects themselves
(globals by symbol, locals and parameters by frame range, and any object a
volatile access takes the address of), and only loads of those are kept.

The oracle counts the accesses themselves. sim_runner --watch counts, per
instruction, the data bytes read and written inside a window; the windows are
the volatile global `vg` (from the linked sidecar's symbol table) and the
volatile local `v` (its address, which the program stores to a pointer, is
read from the --writes trace of a first run). Joined per C line by
tools/lineprofile.py, at -O0, -O1 and -O2, each line must read exactly the
bytes its source reads. A non-volatile control (`h`) still has its reload
deleted at -O2, in a function of its own and in one that also accesses a
volatile object (`mix`), so the gate is not passing by switching optimisation
off everywhere or in every function that touches hardware.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

FIXTURE = """volatile int vg;
int h, g2;
int *vp;
void p1(void) {
    vg = 5;
    h = vg;
}
void f1(void) {
    vg = 7;
    *(volatile int *)0x01B000L = vg;
}
int p3(void) {
    vg;
    return 0;
}
int p4(void) {
    volatile int v;
    vp = (int *)&v;
    v = 9;
    return v + v;
}
void ctl(void) {
    h = 3;
    g2 = h;
}
int g3;
volatile struct { int a, b; } vs;
int *vq;
void mix(void) {
    h = 4;
    g2 = h;
    vg = g2;
}
int p6(void) {
    *(volatile int *)&g3 = 2;
    return *(volatile int *)&g3 + *(volatile int *)&g3;
}
int p7(void) {
    vs.b = 3;
    return vs.b + vs.b;
}
int p8(volatile int x) {
    vq = (int *)&x;
    x = 5;
    return x + x;
}
void main(void) {
    p1();
    f1();
    p3();
    ctl();
    mix();
    *(volatile int *)0x01B002L = p4();
    *(volatile int *)0x01B004L = p6();
    *(volatile int *)0x01B006L = p7();
    *(volatile int *)0x01B008L = p8(1);
}
"""
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")
LOAD = 0x2000
ASSERTS = ["1B000:16=0007", "1B002:16=0012", "1B004:16=0004", "1B006:16=0006",
           "1B008:16=000A"]
# C line -> watched bytes read on that line, per window.
VG_READS = {6: 2, 10: 2, 13: 2}
V_READS = {20: 4}
G3_READS = {36: 4}         # *(volatile int *)&g3, twice
VSB_READS = {40: 4}        # vs.b, twice
X_READS = {45: 4}          # the volatile parameter x, twice
CONTROL_LINES = (24, 31)   # g2 = h;  the reload of the non-volatile h, in
                           # ctl and in mix (which also writes vg)


def sh(cmd, cwd, ok=True):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=300)
    if ok and r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


def symbol_addr(dbg: Path, name: str) -> int:
    m = re.search(rf'symbol "{name}" .* segnum 1 offset \$([0-9A-Fa-f]+)', dbg.read_text(encoding="utf-8"))
    if not m:
        raise RuntimeError(f"{dbg.name}: no symbol {name}")
    return LOAD + int(m.group(1), 16)


def lines_of(a, w, s, dbg, prof):
    j = sh([sys.executable, "-I", Path(a.root) / "tools" / "lineprofile.py", "--profile", prof,
            "--debug", dbg, "--compiler-assembly", s, "--place", f"1@{LOAD:06X}"], w)
    return {l["line"]: l for l in json.loads(j.stdout)["lines"] if l["file"].endswith(".c")}


def lane(a, w: Path, tag, opt, errors):
    c, s = w / f"{tag}.c", w / f"{tag}.s"
    c.write_text(FIXTURE, encoding="utf-8")
    sh([a.cc] + ([opt] if opt else []) + ["-g", c, "-o", s], w)
    sh([a.asm, "-g", s, "-o", w / f"{tag}.omf"], w)
    if not (w / "wrap.omf").exists():
        (w / "wrap.s").write_text(WRAPPER, encoding="utf-8")
        sh([a.asm, w / "wrap.s", "-o", w / "wrap.omf"], w)
    img, dbg = w / f"{tag}.img", w / f"{tag}.link.dbg"
    sh([a.link, "-g", "--debug-file", dbg, w / "wrap.omf", w / f"{tag}.omf", a.rt, "-o", img], w)
    vg, vp = symbol_addr(dbg, "vg"), symbol_addr(dbg, "vp")

    # Run 1: where does v live?  p4 stores &v to vp.
    writes = w / f"{tag}.w"
    r = sh([a.sim, f"--writes={writes}", img, f"{LOAD:X}"] + ASSERTS, w, ok=False)
    if r.returncode:
        errors.append(f"{tag}: wrong values\n{r.stdout}")
        return
    got = {}
    for row in writes.read_text(encoding="utf-8").splitlines():
        ev = json.loads(row)
        got[int(ev["addr"].lstrip("$"), 16)] = int(ev["val"].lstrip("$"), 16)
    v = got[vp] | got[vp + 1] << 8 | got[vp + 2] << 16
    vq = symbol_addr(dbg, "vq")
    x = got[vq] | got[vq + 1] << 8 | got[vq + 2] << 16
    g3, vs = symbol_addr(dbg, "g3"), symbol_addr(dbg, "vs")

    def run(window, label):
        prof = w / f"{tag}.{label}.json"
        sh([a.sim, f"--profile={prof}", f"--watch={window[0]:X}-{window[1]:X}", img,
            f"{LOAD:X}"] + ASSERTS, w)
        return lines_of(a, w, s, dbg, prof)

    for label, window, want in (("vg", (vg, vg + 1), VG_READS), ("v", (v, v + 1), V_READS),
                                ("g3", (g3, g3 + 1), G3_READS),
                                ("vs.b", (vs + 2, vs + 3), VSB_READS),
                                ("x", (x, x + 1), X_READS)):
        lines = run(window, label)
        for ln, n in want.items():
            if lines.get(ln, {}).get("watch_reads") != n:
                errors.append(f"{tag}: line {ln} read {label} {lines.get(ln, {}).get('watch_reads')} "
                              f"bytes, the source reads {n} (a volatile access was deleted)")
    if opt == "-O2":
        h = symbol_addr(dbg, "h")
        lines = run((h, h + 1), "h")
        for ln in CONTROL_LINES:
            if lines.get(ln, {}).get("watch_reads") != 0:
                errors.append(f"{tag}: control: the reload of non-volatile h on line {ln} "
                              f"was kept; the volatile rule is not scoped to volatile objects")


def main():
    ap = argparse.ArgumentParser()
    for k in ("cc", "asm", "link", "sim", "rt", "root"):
        ap.add_argument("--" + k, required=True)
    a = ap.parse_args()
    for k in ("cc", "asm", "link", "sim", "rt", "root"):
        setattr(a, k, str(Path(getattr(a, k)).resolve()))
    errors = []
    with tempfile.TemporaryDirectory(prefix="volatile_") as tmp:
        for tag, opt in (("o0", None), ("o1", "-O1"), ("o2", "-O2")):
            try:
                lane(a, Path(tmp), tag, opt, errors)
            except RuntimeError as e:
                errors.append(f"{tag}: {e}")
    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: every volatile access is performed at -O0, -O1 and -O2; "
          "the non-volatile control is still optimised")
    return 0


if __name__ == "__main__":
    sys.exit(main())
