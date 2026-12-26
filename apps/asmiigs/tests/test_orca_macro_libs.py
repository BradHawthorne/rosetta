#!/usr/bin/env python3
"""ORCA/M macro libraries: MCOPY, MLOAD, MDROP.  Ledger ASM-202.

ORCA/M 2.0 pp. 351-352 (APW: CPW 6-2, 6-3): MCOPY lists a macro library, at
most four at a time; an unidentified op code searches the library in memory
first, then the list; MDROP removes one; MLOAD lists one and loads it.  Where
the manual is silent the Asm65816 2.1.0 source decides (FSntx.asm MCOPY/MDROP,
FMcro.asm SFMAC, File.asm LoadMacros).  MPW 3.0 has none of the three.

Dialect: an ORCA file here has START/END, an MPW file PROC/ENDP.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile


def lib(*macs):
    """A macro file: (name, body lines) pairs, plus raw lines given as str."""
    out = []
    for m in macs:
        if isinstance(m, str):
            out.append(m)
            continue
        name, body = m
        out += ["         macro", "         " + name] + ["         " + b for b in body] + ["         mend"]
    return "\n".join(out) + "\n"


def orca(*body):
    return "main     start\n         longa off\n" + "".join("         %s\n" % b for b in body) + "         end\n"


L1 = lib(("one", ["lda #1"]), ("same", ["lda #$11"]), ("outer", ["inner"]))
L2 = lib(("two", ["lda #2"]), ("same", ["lda #$22"]), ("inner", ["lda #$33"]))

# (name, main file, {other files}, expected flat-binary bytes or None = must fail, must-match)
CASES = [
    ("a library macro expands; a second MCOPY of the same file takes no slot",
     "a.asm", orca("mcopy l1.mac", "mcopy l1.mac", "mcopy l1.mac", "mcopy l1.mac", "mcopy l1.mac",
                   "one", "rtl"), {"l1.mac": L1}, "A9016B", None),
    ("a macro used before its library is listed is not found",
     "b.asm", orca("one", "mcopy l1.mac", "rtl"), {"l1.mac": L1}, None,
     r"(?i)Unknown instruction or macro: one"),
    ("the list is searched in MCOPY order (p. 351)",
     "c.asm", orca("mcopy l1.mac", "mcopy l2.mac", "same", "rtl"),
     {"l1.mac": L1, "l2.mac": L2}, "A9116B", None),
    ("the library in memory is searched first (p. 351, SFMAC)",
     "d.asm", orca("mcopy l1.mac", "mcopy l2.mac", "two", "same", "rtl"),
     {"l1.mac": L1, "l2.mac": L2}, "A902A9226B", None),
    ("MLOAD puts its library in memory (p. 352)",
     "e.asm", orca("mcopy l1.mac", "mload l2.mac", "same", "rtl"),
     {"l1.mac": L1, "l2.mac": L2}, "A9226B", None),
    ("a dropped library is not searched (p. 352)",
     "f.asm", orca("mcopy l1.mac", "one", "mdrop l1.mac", "one", "rtl"), {"l1.mac": L1}, None,
     r"(?i)f\.asm:6\S*: error: Unknown instruction or macro: one"),
    ("MDROP of a file not in the list: Macro File Not In Use (p. 474)",
     "g.asm", orca("mdrop l1.mac", "rtl"), {"l1.mac": L1}, None,
     r"Macro File Not In Use: l1\.mac"),
    ("a fifth library: Too Many MACRO Libs (p. 477); MDROP frees a slot",
     "h.asm", orca("mcopy l1.mac", "mcopy l2.mac", "mcopy l3.mac", "mcopy l4.mac", "mcopy l5.mac", "rtl"),
     {"l1.mac": L1, "l2.mac": L2, "l3.mac": lib(), "l4.mac": lib(), "l5.mac": lib()}, None,
     r"Too Many MACRO Libs: l5\.mac"),
    ("after MDROP a fifth MCOPY fits",
     "i.asm", orca("mcopy l1.mac", "mcopy l2.mac", "mcopy l3.mac", "mcopy l4.mac", "mdrop l3.mac",
                   "mcopy l5.mac", "two", "rtl"),
     {"l1.mac": L1, "l2.mac": L2, "l3.mac": lib(), "l4.mac": lib(), "l5.mac": lib()}, "A9026B", None),
    ("a missing library is reported only when a search reaches it (p. 479)",
     "j.asm", orca("mcopy l1.mac", "mcopy nosuch.mac", "one", "rtl"), {"l1.mac": L1}, "A9016B", None),
    ("a missing library reached by a search is a terminal error (p. 479)",
     "k.asm", orca("mcopy nosuch.mac", "mcopy l1.mac", "one", "rtl"), {"l1.mac": L1}, None,
     r"File Could not be Opened: macro file nosuch\.mac"),
    ("lines outside MACRO..MEND in a library are ignored (LoadMacros)",
     "l.asm", orca("mcopy l9.mac", "one", "rtl"),
     {"l9.mac": "         lda #9\n" + lib(("one", ["lda #1"])) + "         lda #8\n"}, "A9016B", None),
    ("a name a library defines twice resolves to the later definition (LoadMacros)",
     "m.asm", orca("mcopy l9.mac", "one", "rtl"),
     {"l9.mac": lib(("one", ["lda #1"]), ("one", ["lda #7"]))}, "A9076B", None),
    ("inside an expansion only the library in memory is searched (SFMAC)",
     "n.asm", orca("mcopy l1.mac", "mcopy l2.mac", "outer", "rtl"),
     {"l1.mac": L1, "l2.mac": L2}, None, r"(?i)Unknown instruction or macro: inner"),
    ("MPW: MCOPY is not a directive",
     "o.aii", "main     proc\n         mcopy l1.mac\n         rtl\n         endp\n         end\n",
     {"l1.mac": L1}, None, r"MCOPY is not an MPW IIGS directive"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    for name, fn, src, others, want, must in CASES:
        with tempfile.TemporaryDirectory(prefix="asm202_") as td:
            for f, text in [(fn, src)] + list(others.items()):
                with open(os.path.join(td, f), "w", newline="\n") as fh:
                    fh.write(text)
            s = os.path.join(td, fn)
            out = s + ".bin"
            r = subprocess.run([asm, "--format", "bin", s, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            bad = []
            if want is None:
                if r.returncode == 0:
                    bad.append("rc 0, want failure")
            else:
                got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
                if r.returncode != 0:
                    bad.append("rc %d, want 0" % r.returncode)
                if got != want:
                    bad.append("bytes %s, want %s" % (got, want))
                if re.search(r"(?i)warning", o):
                    bad.append("unexpected warning")
            if must and not re.search(must, o):
                bad.append("missing /%s/" % must)
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-500:]))
            else:
                print("  PASS  " + name)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: MCOPY/MLOAD/MDROP follow ORCA/M pp. 351-352 and the 2.1.0 source")
    return 0


if __name__ == "__main__":
    sys.exit(main())