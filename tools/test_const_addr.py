"""cg03_const_addr: loads and stores through a constant address (ledger CG-03).

`*(volatile T *)0xADDR` is how C reaches soft switches and fixed memory. The
address is known at compile time, so the access is one long-absolute
instruction per word: `STA >$00C030`, `LDA >$00C000`. It used to build the
pointer at run time in direct-page scratch and go through `[$02]`, 19
instructions and 83 cycles for a one-byte store, where ORCA/C 2.2 takes 8
(`GenStoCpi`, CC.2.2.0 Gen.pas, through `dworkLoc`). The address and the
access are unchanged, so the bus sees the same single write.

Per C line, through sim_runner --profile and tools/lineprofile.py, at -O0 and -O2:
  * the constant stores take exactly the ideal instruction count
    (byte 4: SEP/LDA #/STA >/REP; word 2; long 4; a 16-bit int constant
    address is bank 0);
  * every value lands where the generic path put it: one byte for a char
    store and nothing next to it, low word first for a long (sim --writes);
  * the loads read the right bytes at the right width: char sign extends,
    a negative int constant address sign extends to bank $FF, exactly as
    the run-time conversion did;
  * negative control for the peephole: two consecutive volatile reads of
    $00C000 stay two I/O reads, one on each line. The -O2 peephole deletes
    a repeated `LDA abs`, and a numeric long operand must be exempt.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

FIXTURE = """int peek2(void) {
    int a = *(volatile char *)0x00C000L;
    int b = *(volatile char *)0x00C000L;
    return a + b + (*(volatile int *)0x00C010L - *(volatile int *)0x00C010L);
}
int peekfar(void) {
    return *(volatile char *)-16384;
}
void main(void) {
    *(volatile char *)0x01B000L = 0x12;
    *(volatile int *)0x01B002L = 0x3456;
    *(volatile long *)0x01B004L = 0x789ABCDEL;
    *(volatile int *)0x01B008L = *(volatile int *)0x01B002L + 1;
    *(volatile long *)0x01B00CL = *(volatile long *)0x01B004L;
    *(volatile char *)0x01B010L = *(volatile char *)0x01B000L;
    *(volatile int *)0x01B012L = peek2();
    *(volatile int *)0x01B014L = peekfar();
    *(volatile char *)0xB020 = 7;
}
"""
WRAPPER = ("        LONGA ON\n        LONGI ON\n"
           "start   START\n        IMPORT main\n        PHK\n        PLB\n"
           "        JSL main\n        STP\n        END\n")
LOAD = 0x2000
# Per-execution instruction counts of the ideal shapes.
EXACT = {10: 4, 11: 2, 12: 4, 18: 4}
# $00C000 reads $A5 (-91 as char), $FFC000 reads $5C.
PATCHES = ["00C000=A5", "FFC000=5C"]
ASSERTS = ["1B000:8=12", "1B002:16=3456", "1B004:32=789ABCDE", "1B008:16=3457",
           "1B00C:32=789ABCDE", "1B010:8=12", "1B012:16=FF4A", "1B014:16=005C",
           "B020:8=07"]
WINDOW = range(0x01B000, 0x01B020)
WRITTEN = {0x01B000, *range(0x01B002, 0x01B00A), *range(0x01B00C, 0x01B011),
           *range(0x01B012, 0x01B016)}


def sh(cmd, cwd, ok=True):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=300)
    if ok and r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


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
    prof, writes = w / f"{tag}.prof.json", w / f"{tag}.writes.ndjson"
    r = sh([a.sim, f"--profile={prof}", f"--writes={writes}"] + [f"--patch={p}" for p in PATCHES]
           + [img, f"{LOAD:X}"] + ASSERTS, w, ok=False)
    if r.returncode:
        errors.append(f"{tag}: wrong values\n{r.stdout}{r.stderr}")
    hit = set()
    for row in writes.read_text(encoding="utf-8").splitlines():
        addr = int(json.loads(row)["addr"].lstrip("$"), 16)   # one byte per event
        if addr in WINDOW:
            hit.add(addr)
    if hit != WRITTEN:
        errors.append(f"{tag}: bytes written in $01B000-$01B01F differ: extra "
                      f"{sorted(map(hex, hit - WRITTEN))}, missing {sorted(map(hex, WRITTEN - hit))}")
    j = sh([sys.executable, "-I", Path(a.root) / "tools" / "lineprofile.py", "--profile", prof,
            "--debug", dbg, "--compiler-assembly", s, "--place", f"1@{LOAD:06X}"], w, ok=False)
    if j.returncode:
        errors.append(f"{tag}: lineprofile refused: {j.stderr}")
        return
    lines = {l["line"]: l for l in json.loads(j.stdout)["lines"] if l["file"].endswith(".c")}
    for ln, want in EXACT.items():
        got = lines.get(ln, {}).get("instructions")
        if got != want:
            errors.append(f"{tag}: line {ln} takes {got} instructions, the ideal is {want}")
    # I/O bytes read per line: a char read is 1, a word read 2. Line 4 reads
    # the same word twice back to back (LDA >a / PHA / LDA >a), the shape the
    # -O2 redundant-load pass deletes for a label operand.
    for ln, want in ((2, 1), (3, 1), (4, 4)):
        if lines.get(ln, {}).get("io") != want:
            errors.append(f"{tag}: line {ln} read {lines.get(ln, {}).get('io')} I/O bytes, want "
                          f"{want} (a volatile read must never be merged or dropped)")


def main():
    ap = argparse.ArgumentParser()
    for k in ("cc", "asm", "link", "sim", "rt", "root"):
        ap.add_argument("--" + k, required=True)
    a = ap.parse_args()
    for k in ("cc", "asm", "link", "sim", "rt", "root"):
        setattr(a, k, str(Path(getattr(a, k)).resolve()))
    errors = []
    with tempfile.TemporaryDirectory(prefix="constaddr_") as tmp:
        for tag, opt in (("o0", None), ("o2", "-O2")):
            try:
                lane(a, Path(tmp), tag, opt, errors)
            except RuntimeError as e:
                errors.append(f"{tag}: {e}")
    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: constant-address loads and stores are single long-absolute accesses at -O0 "
          "and -O2, values and widths exact, volatile reads kept")
    return 0


if __name__ == "__main__":
    sys.exit(main())
