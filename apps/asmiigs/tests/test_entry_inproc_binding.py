#!/usr/bin/env python3
"""An ENTRY inside a PROC binds the next label of that name, in that PROC.

First-principles unit X1 (GSToolbox/WindMgr/WDefProc.asm, `bra setLong`).

WDefProc.asm declares `ENTRY setLong` among ~100 file-scope ENTRY lines, then
defines the name three times:

    hSetScroll PROC   ... setLong sta [<w_wind],y     ; plain label, PROC-private
    hSetPage   PROC   ldy #vpage ; bra setLong
    hSetInfoDraw PROC ... ENTRY setLong / setLong     ; the public definition

The shipped TOOL014 bytes are the oracle: the two `bra setLong` are `80 08` and
`80 03`, which land on hSetInfoDraw's label (hSetInfoRefCon and hSetInfoDraw's
`ldy #imm` sit between), not on hSetScroll's.  Getting the bytes right takes two
things: the binding above, and the displacement of a short branch into a LATER
PROC, which counts every PROC between in the packed OMF order (a PROC that has
not been walked yet in this pass, and the rest of the current one, have their
complete length from the previous walk).  The rule that gives this:

  * A bare label is local to its PROC (ORCA/APW).
  * `ENTRY name` inside a PROC makes the next label `name` of THAT PROC the
    public definition of the name.  Another PROC's same-named label is private.
  * A file-scope `ENTRY name` is only a declaration.  When no PROC carries an
    in-PROC `ENTRY name`, the first definition in the file is the public one
    (unchanged: the file-scope lists of toolbox sources name PROC-internal labels).

Asserted from the linked image's bytes (long index registers on, so `ldy #n` is 3 bytes);
since ASM-137 a branch into another PROC is a RELEXPR the linker resolves.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

HEAD = "\tmachine m65816\n\tlongi on\n"

# The WDefProc shape, reduced.
WDEF = HEAD + """\
\tENTRY setLong
hMax\tPROC
\tldy #1
\tjsr setLong
\trts
\tENDP
hScroll\tPROC
\tldy #2
setLong\tnop
\tbra setLong
\tENDP
hPage\tPROC
\tldy #3
\tbra setLong
\tENDP
hRef\tPROC
\tldy #5
\tbra setLong
\tENDP
hInfo\tPROC
\tldy #4
;   a comment block, as in the original
\tENTRY setLong
setLong\tnop
\trts
\tENDP
\tEND
"""

# Only an in-PROC ENTRY; the same-named label in an EARLIER PROC is private.
INPROC_ONLY = HEAD + """\
Q\tPROC
N\tnop
\trts
\tENDP
P\tPROC
\tENTRY N
N\tnop
\trts
\tENDP
R\tPROC
\tbra N
\tENDP
\tEND
"""

# Only a file-scope declaration: the first definition is the public one.
FILE_ONLY = HEAD + """\
\tENTRY X
P1\tPROC
X\tnop
\trts
\tENDP
P2\tPROC
X\tnop
\trts
\tENDP
R\tPROC
\tbra X
\tENDP
\tEND
"""

# A short branch into a LATER PROC: the PROCs are packed in OMF order, so the
# displacement counts the whole of the current PROC, including the bytes that
# follow the branch (they are not yet emitted while the branch is encoded).
FORWARD = HEAD + """\
\tENTRY T
A\tPROC
\tbra T
\tnop
\tENDP
B\tPROC
\tnop
T\tnop
\trts
\tENDP
\tEND
"""


def assemble(src, td, name):
    s = os.path.join(td, name + ".asm")
    o = os.path.join(td, name + ".omf")
    lst = os.path.join(td, name + ".lst")
    with open(s, "w", newline="\n") as fh:
        fh.write(src)
    r = subprocess.run([ASM, s, "-o", o, "-l", lst], capture_output=True,
                       text=True, errors="replace", timeout=60)
    listing = open(lst, encoding="utf-8", errors="replace").read() if os.path.exists(lst) else ""
    return r.returncode, r.stdout + r.stderr, listing


LINK = os.environ.get("LINKIIGS_BIN")


def bra_bytes(listing, target, td=None, name=None):
    """Operand bytes of every BRA, in order, as hex strings, from the LINKED image.

    Ledger ASM-137: a short branch into another PROC is a RELEXPR the linker
    resolves (the object and listing hold 00 there), so the displacement the
    shipped TOOL014 shows exists only after linking.  The fixtures contain no
    other $80 byte, so every `80 xx` pair of the flat image is a BRA."""
    if td is None or not LINK:
        out = []
        for m in re.finditer(r"\b80 ([0-9A-Fa-f]{2})\s+bra\s+" + re.escape(target) + r"\b", listing):
            out.append(m.group(1).upper())
        return out
    o = os.path.join(td, name + ".omf")
    b = os.path.join(td, name + ".bin")
    r = subprocess.run([LINK, o, "--format", "binary", "-o", b], capture_output=True,
                       text=True, errors="replace", timeout=60)
    if r.returncode != 0 or not os.path.exists(b):
        return ["link failed: " + (r.stdout + r.stderr).strip()[-160:]]
    img = open(b, "rb").read()
    return ["%02X" % img[i + 1] for i in range(len(img) - 1) if img[i] == 0x80]


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        rc, text, lst = assemble(WDEF, td, "wdef")
        if rc != 0:
            fails.append("wdef: assembly failed\n" + text)
        b = bra_bytes(lst, "setLong", td, "wdef")
        # hScroll's own bra is backwards onto its private label (FD).  hPage's bra
        # lands on hInfo's label: hRef (5 bytes) and hInfo's `ldy #4` (3) lie between
        # (08); hRef's lands 3 bytes on (03).  These are the shipped TOOL014 bytes
        # (`80 08`, `80 03`) for hSetPage / hSetInfoRefCon.
        if b != ["FD", "08", "03"]:
            fails.append("wdef: bra operands %r, want ['FD', '08', '03'] (private label in "
                         "hScroll, public in hInfo)\n%s" % (b, lst))
        if "MULTIDEF" in text:
            fails.append("wdef: spurious MULTIDEF\n" + text)

        rc, text, lst = assemble(INPROC_ONLY, td, "inproc")
        b = bra_bytes(lst, "N", td, "inproc")
        if rc != 0 or b != ["FC"]:
            fails.append("inproc: rc=%d bra operands %r, want ['FC'] (P's N, not Q's)\n%s%s"
                         % (rc, b, text, lst))

        rc, text, lst = assemble(FILE_ONLY, td, "fileonly")
        b = bra_bytes(lst, "X", td, "fileonly")
        if rc != 0 or b != ["FA"]:
            fails.append("fileonly: rc=%d bra operands %r, want ['FA'] (first definition)\n%s%s"
                         % (rc, b, text, lst))
        rc, text, lst = assemble(FORWARD, td, "forward")
        b = bra_bytes(lst, "T", td, "forward")
        if rc != 0 or b != ["02"]:
            fails.append("forward: rc=%d bra operands %r, want ['02'] (A is 3 bytes, B's nop, "
                         "then T)\n%s%s" % (rc, b, text, lst))
    if fails:
        print("FAIL: " + "\n".join(fails))
        return 1
    print("PASS: an in-PROC ENTRY binds the next label of that name in that PROC")
    return 0


if __name__ == "__main__":
    sys.exit(main())