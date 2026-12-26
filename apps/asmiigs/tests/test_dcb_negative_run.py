#!/usr/bin/env python3
"""A negative DCB count must be reported, not written out as 4 GB of fill.

Pass 1 and the layout-settle walks evaluate counts against a symbol table that is
still moving, so `DCB.B $100-pad,0` can go negative and arrive as a wrapped
uint32.  The location counter takes the wrapped value as a displacement (that is
the estimate the next walk needs), but every walk also WROTE the run: `DCB.B -1,0`
took ~7 s per walk and NuMustang.aii ran for minutes.  The emit side now shares
dir_count_is_bad()'s bound.  Asserts the diagnostic is unchanged, the failure is
fast, and ordinary counts still emit.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")
HEAD = "\tmachine m65816\n\tlonga on\n\tlongi on\n"
BAD = HEAD + "Main\tSTART\n\tnop\n\tDCB.B\t-1,0\n\trts\n\tEND\n"
BADW = BAD.replace("DCB.B", "DCB.W")
BADL = BAD.replace("DCB.B", "DCB.L")
OK = HEAD + "Main\tSTART\n\tnop\n\tDCB.B\t4,$AA\n\tDS.B\t2\n\trts\n\tEND\n"
MAX_SECONDS = 3.0   # was ~7 s per layout walk; now milliseconds

failures = 0


def check(name, ok, detail=""):
    global failures
    print("  %s  %s  %s" % ("PASS" if ok else "FAIL", name, "" if ok else detail))
    if not ok:
        failures += 1


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        env = dict(os.environ)
        s, o = os.path.join(td, "t.s"), os.path.join(td, "t.omf")

        def run(text):
            with open(s, "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)
            if os.path.exists(o):
                os.remove(o)
            t0 = time.time()
            try:
                r = subprocess.run([ASM, "--dialect-orca", s, "-o", o], capture_output=True,
                                   text=True, errors="replace", timeout=60, env=env)
            except subprocess.TimeoutExpired:
                return None, 60.0
            return r, time.time() - t0

        r, dt = run(BAD)
        check("DCB.B -1 completes quickly", r is not None and dt < MAX_SECONDS,
              "took %.1fs (limit %.0fs)" % (dt, MAX_SECONDS))
        check("DCB.B -1 is still an error", r is not None and r.returncode != 0
              and "DCB count too large or negative" in (r.stdout + r.stderr),
              (r.stdout + r.stderr).strip()[-160:] if r else "timeout")
        for nm, text in (("DCB.W -1", BADW), ("DCB.L -1", BADL)):
            r, dt = run(text)
            check("%s completes quickly and is an error" % nm,
                  r is not None and dt < MAX_SECONDS and r.returncode != 0
                  and "count too large" in (r.stdout + r.stderr),
                  "took %.1fs rc=%s" % (dt, r.returncode if r else "timeout"))
        r, dt = run(OK)
        got = b"".join(c for _, c in segment_code(o)) if r and r.returncode == 0 and os.path.exists(o) else None
        want = bytes.fromhex("EA AA AA AA AA 00 00 60")
        check("DCB.B 4,$AA / DS.B 2 still emit", got == want,
              "want %s got %s" % (want.hex(" ").upper(), got.hex(" ").upper() if got else (r.stderr[-120:] if r else "timeout")))
    print()
    if failures:
        print("FAIL: dcb_negative_run - %d assertion(s)" % failures)
        return 1
    print("PASS: dcb_negative_run")
    return 0


if __name__ == "__main__":
    sys.exit(main())