"""cg07_field_carry: a member reached through a pointer is addressed with a 32-bit add (ledger CG-07).

`p->c` added the member offset to the pointer's low word with a word ADI, so
the bank byte never received the carry: with `p` = $01FFFE, `p->c` (offset 3)
read $010001 instead of $020001. ORCA/C adds every member displacement with
`pc_inc` on cgULong, a 32-bit increment (CC 2.2.0 Expression.pas 3028-3035,
4704-4735). The direct-page `[dp],Y` fusion already carried; global
pointers, constant pointers and every other shape did not.

Gates, at -O0, -O1 and -O2, with a struct at $01FFFE straddling the bank:
loads through a global pointer, a local pointer, a constant pointer,
`(*p).m`, `p[0].m` and a nested member; stores through the same; a local
struct's members still direct. Values exact; the bytes at $010000-$010007
(the wrong bank's image of the struct) untouched.
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

FIXTURE = """struct In { int x; long y; };
struct S { char a; int b; long c; unsigned char d; struct In in; };
struct S *gp = (struct S *)0x01FFFEL;
void main(void) {
    struct S *lp = gp;
    struct S loc;
    *(volatile long *)0x01B000L = gp->c;
    *(volatile long *)0x01B004L = lp->c;
    *(volatile long *)0x01B008L = ((struct S *)0x01FFFEL)->c;
    *(volatile unsigned char *)0x01B00CL = (*gp).d;
    *(volatile unsigned char *)0x01B00DL = gp[0].d;
    *(volatile long *)0x01B00EL = gp->in.y;
    *(volatile int *)0x01B012L = lp->in.x;
    gp->b = 0x1111;
    lp->in.x = 0x2222;
    ((struct S *)0x01FFFEL)->d = 0x33;
    (*gp).in.y = 0x44444444L;
    loc.b = 7; loc.c = 70000L; loc.in.y = 9;
    *(volatile int *)0x01B016L = loc.b;
    *(volatile long *)0x01B018L = loc.c + loc.in.y;
}
"""
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")
LOAD = 0x2000
# struct S at $01FFFE: a $01FFFE, b $01FFFF, c $020001, d $020005,
# in.x $020006, in.y $020008.  Seed bank 2 with distinct bytes and bank 1's
# wrapped image ($010000-$01000B) with a different pattern.
PATCHES = ["--patch=020000=00A1A2A3A4B1C1C2C3C4C5C6", "--patch=010000=EEEEEEEEEEEEEEEEEEEEEEEE"]
ASSERTS = ["1B000:32=A4A3A2A1", "1B004:32=A4A3A2A1", "1B008:32=A4A3A2A1",
           "1B00C:8=B1", "1B00D:8=B1", "1B00E:32=C6C5C4C3", "1B012:16=C2C1",
           "01FFFF:8=11", "020000:8=11", "020006:16=2222", "020005:8=33",
           "020008:32=44444444", "1B016:16=0007", "1B018:32=00011179",
           "010000:32=EEEEEEEE", "010004:32=EEEEEEEE", "010008:32=EEEEEEEE"]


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
    r = sh([a.sim] + PATCHES + [img, f"{LOAD:X}"] + ASSERTS, w, ok=False)
    if r.returncode or "stop=stp" not in r.stdout:
        bad = [l.strip() for l in r.stdout.splitlines() if "MISMATCH" in l]
        errors.append(f"{tag}: wrong values or no clean stop\n  " + "\n  ".join(bad or [r.stdout[-600:]]))


def main():
    ap = argparse.ArgumentParser()
    for k in ("cc", "asm", "link", "sim", "rt"):
        ap.add_argument("--" + k, required=True)
    a = ap.parse_args()
    for k in ("cc", "asm", "link", "sim", "rt"):
        setattr(a, k, str(Path(getattr(a, k)).resolve()))
    errors = []
    with tempfile.TemporaryDirectory(prefix="fieldcarry_") as tmp:
        for tag, opt in (("o0", None), ("o1", "-O1"), ("o2", "-O2")):
            try:
                lane(a, Path(tmp), tag, opt, errors)
            except RuntimeError as e:
                errors.append(f"{tag}: {e}")
    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: members through pointers carry into the bank at -O0, -O1 and -O2")
    return 0


if __name__ == "__main__":
    sys.exit(main())
