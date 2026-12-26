#!/usr/bin/env python3
"""`IF <expr> GOTO .label` with an undefined symbol is an error that names the symbol.

First-principles unit 18 (gsos61 DECISIONS 2b; motivating file Debugger/debug.aii).

    If ThisIsRAM = 2 goto .ApplSTART

`ThisIsRAM` is a command-line define (the makefile passes `-d ThisIsRam=0/1/2`).  Without it the comparison could not be
evaluated; the assembler took that as "false" and silently assembled BOTH alternatives of every such guard.  The real
cause is a missing define, so the diagnostic names the symbol and says so.

The decision is made on the emit pass, not the first one.  A size assertion legitimately names a label defined LATER
(`if loader_end-procstart = $C80 goto .ok`, P8's MliSrc): on pass 1 that label is not yet known, on pass 2 it is.  Only a
symbol that is STILL undefined on the emit pass is undefined.

usage: ASMIIGS_BIN=... test_if_goto_undefined.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

# a guard on a symbol nobody defined, then a block that only the taken branch skips
GUARD = """\
\tmachine m65816
p\tproc
\tnop
\tif %s goto .skip
\tdc.b $AA
.skip
\tdc.b $BB
\trts
\tendp
\tend
"""

# P8 MliSrc shape: the condition names a symbol that is defined LATER in the file
FORWARD = """\
\tmachine m65816
procstart\tproc
\tnop
\tnop
\tif later = 5 goto .ok
\tdc.b $AA
.ok
\trts
\tendp
later\tequ 5
\tend
"""

def build(td, name, text, *extra):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".omf")
    r = subprocess.run([ASM, *extra, p, "-o", out], capture_output=True, text=True, timeout=120)
    code = segment_code(out) if r.returncode == 0 and os.path.exists(out) else None
    return r, ({n: bytes(d) for n, d in code} if code else None)


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0

    def report(name, ok, detail=""):
        nonlocal bad
        print("%s %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "\n  " + detail))
        bad += not ok

    with tempfile.TemporaryDirectory(prefix="ifgoto_") as td:
        for cond in ("ThisIsRAM = 2", "ThisIsRAM <> 1"):
            r, code = build(td, "undef", GUARD % cond)
            text = r.stdout + r.stderr
            report("undefined symbol in `if %s goto` is an error naming it" % cond,
                   r.returncode != 0 and "ThisIsRAM" in text and "goto" in text.lower(), "rc=%d\n%s" % (r.returncode, text[:400]))
        # the same file with the define: no error; =2 takes the jump, so $AA is skipped
        r, code = build(td, "def2", GUARD % "ThisIsRAM = 2", "-D", "ThisIsRAM=2")
        report("with -D ThisIsRAM=2 the jump is taken (the $AA byte is skipped)",
               r.returncode == 0 and code is not None and code.get("p") == b"\xea\xbb\x60",
               "rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:300]))
        r, code = build(td, "def0", GUARD % "ThisIsRAM = 2", "-D", "ThisIsRAM=0")
        report("with -D ThisIsRAM=0 the jump is not taken (the $AA byte stays)",
               r.returncode == 0 and code is not None and code.get("p") == b"\xea\xaa\xbb\x60",
               "rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:300]))
        # a label defined LATER in the file is not an undefined symbol
        r, code = build(td, "fwd", FORWARD)
        report("a condition naming a symbol defined later in the file is not an error",
               r.returncode == 0 and code is not None and code.get("procstart") == b"\xea\xea\x60",
               "rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:300]))
        # an undefined name inside a skipped block is never evaluated
        skipped = "\tmachine m65816\n\tifdef NOPE\n\tif Undef = 1 goto .x\n.x\n\tendif\np\tproc\n\trts\n\tendp\n\tend\n"
        r, code = build(td, "skipped", skipped)
        report("an `if` inside a false IFDEF block is not evaluated",
               r.returncode == 0 and code is not None, "rc=%d\n%s" % (r.returncode, (r.stdout + r.stderr)[:300]))
    print("\n%s: asmiigs_if_goto_undefined" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

