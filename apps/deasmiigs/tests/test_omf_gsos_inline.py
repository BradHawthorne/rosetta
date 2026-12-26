#!/usr/bin/env python3
"""GS/OS inline calls, and a call target's traced width.  Ledger DSM-118.

The tracer skipped only the ProDOS 8 inline form (`jsr $BF00` + 3 bytes);
after a GS/OS call (`jsl $E100A8 / DC.W call / DC.L params`) it walked into
the call number and stopped, so the code after every GS/OS call in GQuit's
`setup` was reached only by gap recovery, and gap recovery's fall-through
test, reading the call's last operand byte as an opcode, decoded the call
number as code (`bpl / DL` for `DW $2010 / ADRL`).  Call-site analysis
walked the same bytes as instructions, lost the grid, and never registered
the next GS/OS call, which printed `DB $12,$20 / DL`.  And every collected call
target was traced again in the object's prior state, which is no evidence:
ATResponder's `PrepareConsole`, called after `rep #$30`, gained an 8/8 trace
beside its 16/16 one and printed `lda #$C9 / bra` for `lda #$80C9 / sta`.

Checks (default options; the object enters `clc / xce`, then `sep #$30`):
  - each GS/OS call is followed by `DW $20xx` and its `ADRL`;
  - the code between the calls decodes as written (`ldx #$5678`);
  - `Prep` (after `sep #$30 / plp / rts`, called after `rep #$30`) decodes
    `lda #$80C9 / sta Var` (DSM-120: the `sta` was printed `DB` because
    DSM-70's instruction-start walk kept its own 8-bit width after the `rts`
    and judged `Var`'s record against `lda #$C9 / bra`);
  - the decompile reassembles to the same code bytes.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """\t\tMACHINE\tM65816
Main\t\tPROC\tEXPORT
\t\tclc
\t\txce
\t\tphp
\t\tsep\t#$30
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tlda\t#1
\t\tldx\tTab
\t\tlda\t#2
\t\tldy\tTab+1
\t\trep\t#$30
\t\tLONGA\tON
\t\tLONGI\tON
\t\tjsl\t$E100A8
\t\tdc.w\t$2010
\t\tdc.l\tParms
\t\tbcs\tOut
\t\tldx\t#$5678
\t\tstx\t$10
\t\tjsl\t$E100A8
\t\tdc.w\t$2012
\t\tdc.l\tParms
\t\tbcs\tOut
\t\tjsr\tPrep
Out\t\tsep\t#$30
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tlda\tTab
\t\tplp
\t\trts
\t\tLONGA\tON
\t\tLONGI\tON
Prep\t\tlda\t#$80C9
\t\tsta\tVar
\t\trts
Tab\t\tdc.b\t1,2,3
Var\t\tdc.w\t0
Parms\t\tdc.w\t2,0,0
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def body(text, name):
    """Code lines of `name PROC` up to its ENDP (comments and labels stripped)."""
    out, on = [], False
    for l in text.splitlines():
        if re.match(r"^%s\s+PROC\b" % re.escape(name), l):
            on = True
            continue
        if on and re.match(r"^\s+ENDP\b", l):
            break
        if on:
            s = re.sub(r"\s*;.*$", "", l).strip()
            if l[:1] not in ("", " ", "\t"):
                s = re.sub(r"^\S+\s*", "", s)
            if s and not s.startswith("LONG"):
                out.append(s)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm118_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        m = body(text, "Main")
        calls = [i for i, x in enumerate(m) if re.match(r"jsl\s+>?\$E100A8$", x, re.I)]
        if len(calls) != 2:
            fails.append("expected two GS/OS calls, got %d" % len(calls))
        for i, (k, num) in enumerate(zip(calls, ("2010", "2012"))):
            nxt = m[k + 1:k + 3]
            if len(nxt) < 2 or not re.match(r"DW\s+\$%s$" % num, nxt[0], re.I) \
                    or not nxt[1].startswith("ADRL"):
                fails.append("GS/OS call %d is not followed by DW/ADRL: %r" % (i, nxt))
        if not any(re.match(r"ldx\s+#\$5678$", x, re.I) for x in m):
            fails.append("the code between the calls is not decoded: %r" %
                         [x for x in m if x.startswith(("ldx", "lsr", "bpl"))][:3])
        k = [i for i, x in enumerate(m) if re.match(r"lda\s+#\$80C9$", x, re.I)]
        if not k:
            fails.append("Prep is not decoded 16-bit: %r" %
                         [x for x in m if re.match(r"lda\s+#\$(80)?C9", x, re.I)][:2])
        elif k[0] + 1 >= len(m) or not m[k[0] + 1].startswith("sta"):
            fails.append("the store after Prep's lda is not decoded: %r" %
                         m[k[0] + 1:k[0] + 3])
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        elif [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
            fails.append("code bytes differ after the round trip")

    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: GS/OS inline calls skipped; call targets keep their traced width")
    return 0


if __name__ == "__main__":
    sys.exit(main())
