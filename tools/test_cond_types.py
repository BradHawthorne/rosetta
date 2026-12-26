"""cg06_cond_types: a conditional whose arms differ in type yields one value of the joined type (ledger CG-06).

The C front end widened each arm to a "common" type computed from the arms'
`->type` fields. A call has none, so `gi ? gi : rd0()` (int, long) joined at
`int` and neither arm was converted, while the consumer converted from the
type `cc_typeof_expr` gives the conditional, `long`. One arm pushed 2 bytes,
the consumer popped 4, and the program ran off the stack (BRK). A discarded
conditional popped the width of its left arm.

C11 6.5.15p5: both arms undergo the usual arithmetic conversions to one type.
Every arm is now converted to the conditional's own type, the one consumers
see.

Gates, at -O0, -O1 and -O2: values for each arm of int/long, long/int,
char/long long, unsigned/long, signed char/unsigned, a nested conditional, a
conditional as a call argument and in a comparison, a pointer arm against 0;
discarded mixed conditionals keep the stack balanced (STP with SP back at
its entry value).
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

FIXTURE = """int gi = 5, gz = 0;
long rd0(void) { return 3; }
long long gq = 0x100000002LL;
long take(long v) { return v + 1; }
int hits;
int bump(void) { hits++; return 1; }
void main(void) {
    signed char sc = -3;
    unsigned u = 40000u;
    char *np = 0, *pp = (char *)0x012345L;
    *(volatile int *)0x01B000L = gi ? gi : rd0();
    *(volatile int *)0x01B002L = gz ? gi : rd0();
    *(volatile long *)0x01B004L = gi ? rd0() : gi;
    *(volatile long *)0x01B008L = gz ? rd0() : -gi;
    *(volatile long long *)0x01B00CL = gi ? sc : gq;
    *(volatile long long *)0x01B014L = gz ? sc : gq;
    *(volatile long *)0x01B01CL = gi ? u : -1L;
    *(volatile long *)0x01B020L = gz ? u : -1L;
    *(volatile unsigned *)0x01B024L = gi ? sc : u;
    *(volatile long *)0x01B026L = gi ? (gz ? gi : rd0()) : 7;
    *(volatile long *)0x01B02AL = take(gz ? gi : rd0());
    *(volatile long *)0x01B02EL = take(gi ? gi : rd0());
    *(volatile int *)0x01B032L = (gi ? gi : rd0()) == 5L;
    *(volatile long *)0x01B034L = (long)(gi ? pp : np);
    *(volatile long *)0x01B038L = (long)(gz ? pp : 0);
    gi ? gi : rd0();
    gz ? gi : rd0();
    gi ? bump() : gq;
    gz ? gq : bump();
    *(volatile int *)0x01B03CL = hits;
}
"""
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")
LOAD = 0x2000
ASSERTS = ["1B000:16=0005", "1B002:16=0003", "1B004:32=00000003", "1B008:32=FFFFFFFB",
           "1B00C:32=FFFFFFFD", "1B010:32=FFFFFFFF", "1B014:32=00000002", "1B018:32=00000001",
           "1B01C:32=00009C40", "1B020:32=FFFFFFFF", "1B024:16=FFFD", "1B026:32=00000003",
           "1B02A:32=00000004", "1B02E:32=00000006", "1B032:16=0001", "1B034:32=00012345",
           "1B038:32=00000000", "1B03C:16=0002"]


def sh(cmd, cwd, ok=True):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=300)
    if ok and r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


def lane(a, w: Path, tag, opt, errors):
    c, s = w / f"{tag}.c", w / f"{tag}.s"
    c.write_text(FIXTURE, encoding="utf-8")
    sh([a.cc] + ([opt] if opt else []) + [c, "-o", s], w)
    sh([a.asm, s, "-o", w / f"{tag}.omf"], w)
    if not (w / "wrap.omf").exists():
        (w / "wrap.s").write_text(WRAPPER, encoding="utf-8")
        sh([a.asm, w / "wrap.s", "-o", w / "wrap.omf"], w)
    img = w / f"{tag}.img"
    sh([a.link, w / "wrap.omf", w / f"{tag}.omf", a.rt, "-o", img], w)
    r = sh([a.sim, img, f"{LOAD:X}"] + ASSERTS, w, ok=False)
    m = re.search(r"SIMSTAT stop=(\S+) .* sp=\$(\w+) sp0=\$(\w+)", r.stdout)
    if not m or m.group(1) != "stp" or m.group(2) != m.group(3):
        errors.append(f"{tag}: did not stop cleanly with SP at its entry value: "
                      f"{m.groups() if m else 'no SIMSTAT'}")
    if r.returncode:
        bad = [l.strip() for l in r.stdout.splitlines() if "MISMATCH" in l]
        errors.append(f"{tag}: wrong values\n  " + "\n  ".join(bad or [r.stdout[-600:]]))


def main():
    ap = argparse.ArgumentParser()
    for k in ("cc", "asm", "link", "sim", "rt"):
        ap.add_argument("--" + k, required=True)
    a = ap.parse_args()
    for k in ("cc", "asm", "link", "sim", "rt"):
        setattr(a, k, str(Path(getattr(a, k)).resolve()))
    errors = []
    with tempfile.TemporaryDirectory(prefix="condtypes_") as tmp:
        for tag, opt in (("o0", None), ("o1", "-O1"), ("o2", "-O2")):
            try:
                lane(a, Path(tmp), tag, opt, errors)
            except RuntimeError as e:
                errors.append(f"{tag}: {e}")
    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: mixed-type conditionals yield the joined type at -O0, -O1 and -O2; stack balanced")
    return 0


if __name__ == "__main__":
    sys.exit(main())
