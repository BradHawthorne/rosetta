#!/usr/bin/env python3
"""An OMF object's seed state, `[abs]` operands, exported entries.  Ledger DSM-116.

MliSrc's loader opens `clc / xce / rep #$30` and then returns to emulation;
the MLI after it is 6502 code.  `detect_entry_cpu_state` read the entry
bytes and handed 16/16 -- with `e_flag` still set, a state the CPU cannot
hold -- to every target and heuristic entry of the object, though DSM-107
had chosen emulation from the records of every segment.  The heuristic
entries decoded 16-bit and, in "emulation", ignored each `sep`/`rep`.
`[abs]` (JML) printed its operand as a literal and dropped its relocation
(SCM's `jmp [handler_addr]`).  An exported code label right after a traced
return was reachable only by a misdecode (SCM's `add_fst`).

Checks (default options; the records decide emulation):
  - `Helper PROC` (`phb / phk / plb` prologue, nothing calls it) decodes
    8/8: `lda #$12` then `ldx #$34`;
  - `Disp PROC`'s `jmp [Loc]` keeps a label for its relocated operand;
  - `Next`, an ENTRY of `Lib` after its `rtl`, decodes `lda #$56 /
    sta LTab / rtl`;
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
\t\tEXPORT\tNext
Main\t\tPROC\tEXPORT
\t\tclc
\t\txce
\t\trep\t#$30
\t\tsec
\t\txce
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tlda\t#1
\t\tldx\tTab
\t\tlda\t#2
\t\tldy\tTab+1
\t\tlda\t#3
\t\tsta\tTab+2
\t\tjsl\tDisp
\t\tjsl\tLib
\t\trts
Tab\t\tdc.b\t1,2,3
\t\tENDP
Helper\t\tPROC
\t\tphb
\t\tphk
\t\tplb
\t\tlda\t#$12
\t\tldx\t#$34
\t\tldy\tHTab
\t\tplb
\t\trts
HTab\t\tdc.b\t5
\t\tENDP
Disp\t\tPROC
\t\tjmp\t[Loc]
Loc\t\tdc.l\tMain
\t\tENDP
Lib\t\tPROC
\t\tENTRY\tNext
\t\tlda\t#$01
\t\trtl
Next\t\tlda\t#$56
\t\tsta\tLTab
\t\trtl
LTab\t\tdc.b\t0
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def body(text, name):
    """Code lines of `name PROC` up to its ENDP (comments stripped; a
    leading label is kept as `label:` so entries inside can be found)."""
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
                lab, _, rest = s.partition(" ")
                out.append(lab + ":")
                s = rest.strip()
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
    with tempfile.TemporaryDirectory(prefix="dsm116_") as td:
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
        helper = [x for x in body(text, "Helper") if not x.endswith(":")]
        want = [r"lda\s+#\$12$", r"ldx\s+#\$34$"]
        if len(helper) < 5 or not all(re.match(w, x) for w, x in zip(want, helper[3:5])):
            fails.append("Helper is not decoded 8/8: %r" % helper[:6])
        disp = [x for x in body(text, "Disp") if x.startswith("jml")]
        if not disp or re.match(r"jml\s+\[\$", disp[0]):
            fails.append("Disp's jml [abs] lost its label: %r" % disp[:1])
        lib = body(text, "Lib")
        nxt = lib[lib.index("Next:") + 1:] if "Next:" in lib else []
        if (len(nxt) < 3 or not re.match(r"lda\s+#\$56$", nxt[0]) or
                not nxt[1].startswith("sta") or nxt[2] != "rtl"):
            fails.append("Next is not decoded: %r" % (nxt[:3] or lib))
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
    print("PASS: OMF seeds keep DSM-107's state; [abs] and exported entries hold")
    return 0


if __name__ == "__main__":
    sys.exit(main())
