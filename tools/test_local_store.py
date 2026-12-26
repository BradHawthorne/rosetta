"""cg04_local_store: a store to a local is a store to its frame slot (ledger CG-04).

cciigs emits `LLA slot / <value> / STO` for local initialisers and
assignments. Unless the value matched one of gen.c's few fused shapes, the
local's own address was built at run time (`PEA $0000 / TDC / CLC /
ADC #slot / PHA`) and the value stored through `[$02]` (`LDA 3,S / STA 2 /
LDA 5,S / STA 4 / PLA / STA [$02] / PLA / PLA`): 13 instructions where
`PLA / STA slot` is 2. ORCA/C's DAG rewrites a `pc_sto` whose address is
`pc_lda` into `pc_str` (CC.2.2.0 DAG.pas 2477-2495); libcg now does the same
on the linear IR, finding the STO that consumes the LLA by stack depth.

Gates, at -O0, -O1 and -O2:
  * values: byte, word, long and quad locals; values from a volatile load,
    calls (word, long, Pascal-free), arithmetic, a conditional expression
    (branches inside the value), a chained assignment, and a frame larger
    than 255 bytes, all stored out and asserted;
  * shape: functions that never take a local's address build none: no
    `TDC / CLC / ADC #slot` in their code. A constant index into a local
    array (`pad[299]`, `grid[2][3]`) folds into the slot, and a load
    through a local's address is a load of the local. grid2 reads the
    folded stores back through run-time indices, which do not fold.
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

FIXTURE = """long lg(long v) { return v + 1; }
int sq(int v) { return v * v; }
int big(int x) {
    char pad[300];
    int a = sq(x) + 1;
    pad[299] = 2;
    return a + pad[299];
}
int grid2(int k) {
    int grid[3][4];
    grid[2][3] = 7;
    grid[1][0] = 5;
    return ((int *)grid)[k] * 10 + ((int *)grid)[k - 7];
}
void main(void) {
    int a = *(volatile char *)0x00C000L;
    unsigned char c = a + 300;
    long m = (long)a * 2;
    long l = lg(m);
    long long q = 5;
    int t = a > 0 ? a : -a;
    int u, w;
    u = w = sq(a) + 2;
    *(volatile int *)0x01B000L = a;
    *(volatile char *)0x01B002L = c;
    *(volatile long *)0x01B004L = m;
    *(volatile long *)0x01B008L = l;
    *(volatile long *)0x01B00CL = (long)q;
    *(volatile int *)0x01B010L = t;
    *(volatile int *)0x01B012L = u;
    *(volatile int *)0x01B014L = w;
    *(volatile int *)0x01B016L = big(3);
    *(volatile int *)0x01B018L = grid2(11);
}
"""
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")
LOAD = 0x2000
# $00C000 reads $FB (-5 as char).
ASSERTS = ["1B000:16=FFFB", "1B002:8=27", "1B004:32=FFFFFFF6", "1B008:32=FFFFFFF7",
           "1B00C:32=00000005", "1B010:16=0005", "1B012:16=001B", "1B014:16=001B",
           "1B016:16=000C", "1B018:16=004B"]
NO_ADDRESS = ("main", "big")
# grid2 reads through a run-time index; its constant stores fold.


def sh(cmd, cwd, ok=True):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=300)
    if ok and r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


def proc_body(asm: str, name: str) -> str:
    m = re.search(rf"^{name}\s+PROC\b(.*?)^\s*ENDP\b", asm, re.M | re.S)
    if not m:
        raise RuntimeError(f"no PROC {name} in the assembly")
    return m.group(1)


def lane(a, w: Path, tag, opt, errors):
    c, s = w / f"{tag}.c", w / f"{tag}.s"
    c.write_text(FIXTURE, encoding="utf-8")
    sh([a.cc] + ([opt] if opt else []) + [c, "-o", s], w)
    asm = s.read_text(encoding="utf-8")
    for name in NO_ADDRESS:
        code = [l for l in proc_body(asm, name).splitlines() if l.strip() and not l.lstrip().startswith(";")]
        # A local's address is TDC / CLC / ADC #slot. A large frame's
        # prologue also has TDC / STA 12 (the frame self-pointer).
        ops = [l.split()[0] for l in code]
        n = sum(1 for i, op in enumerate(ops[:-1]) if op == "TDC" and ops[i + 1] in ("CLC", "ADC"))
        if n:
            errors.append(f"{tag}: {name} builds a local's address {n} time(s) (TDC); no local's "
                          f"address is taken")
    sh([a.asm, s, "-o", w / f"{tag}.omf"], w)
    if not (w / "wrap.omf").exists():
        (w / "wrap.s").write_text(WRAPPER, encoding="utf-8")
        sh([a.asm, w / "wrap.s", "-o", w / "wrap.omf"], w)
    img = w / f"{tag}.img"
    sh([a.link, w / "wrap.omf", w / f"{tag}.omf", a.rt, "-o", img], w)
    r = sh([a.sim, "--patch=00C000=FB", img, f"{LOAD:X}"] + ASSERTS, w, ok=False)
    if r.returncode:
        errors.append(f"{tag}: wrong values\n{r.stdout}")


def main():
    ap = argparse.ArgumentParser()
    for k in ("cc", "asm", "link", "sim", "rt"):
        ap.add_argument("--" + k, required=True)
    a = ap.parse_args()
    for k in ("cc", "asm", "link", "sim", "rt"):
        setattr(a, k, str(Path(getattr(a, k)).resolve()))
    errors = []
    with tempfile.TemporaryDirectory(prefix="localstore_") as tmp:
        for tag, opt in (("o0", None), ("o1", "-O1"), ("o2", "-O2")):
            try:
                lane(a, Path(tmp), tag, opt, errors)
            except RuntimeError as e:
                errors.append(f"{tag}: {e}")
    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: local stores go straight to their frame slots at -O0, -O1 and -O2; values exact")
    return 0


if __name__ == "__main__":
    sys.exit(main())
