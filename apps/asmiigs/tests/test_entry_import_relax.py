#!/usr/bin/env python3
"""An ENTRY label that a later PROC also IMPORTs is referenced at its relaxed
address.  Ledger ASM-58.  GSOS61-39: that label is not a public GLOBAL.

Apple's `ControlMgr.asm` declares `ENTRY CMDieHorribly` at the top of
`LoadResource PROC`, defines the label after two forward `bcs CMDieHorribly`,
and `import`s the same name from `ReleaseResource PROC` further down.  asmiigs
reserves a forward conditional branch in its long form and tightens it once the
target is known, shifting every label after the branch by -3; the two branches
in front of `CMDieHorribly` account for 6 bytes.  The listing shows the label
at $51 in every pass and the two `bcs` operands reach $51 -- they resolve
through the per-PROC alias, which IS shifted.  The `$E7 GEQU` record says $57,
and so does the `cINTERSEG` that `jmp CMDieHorribly` emits from the other
segment: a call into the middle of `pea DeathMsg`'s operand.

The mechanism is a fix that moved the freeze rather than removing it.
`symtab_define` used to MULTIDEF a symbol that an `IMPORT` re-declared after
it was defined; the MULTIDEF flag froze the label out of the relaxation shift,
so the fix (recorded in `symbols.c`) marked it `SYMF_IMPORTED` instead -- and
`codegen_shift_symbol_cb` and the layout-settle update skip `SYMF_IMPORTED`
symbols exactly as they skip MULTIDEF ones.  A symbol DEFINED in this
assembly is never imported; the redundant declaration is satisfied locally
and must leave the symbol untouched.

Nothing in the tree could see it: the corpus gates compare hashes against
asmiigs's own earlier output, so the wrong value was baked into the baseline,
and the per-PROC alias kept every in-segment branch correct.  Only the export
and the cross-segment references are wrong -- the parts that leave the object.

Asserted:
  * ENTRY does not emit a GLOBAL for the label (GSOS61-39);
  * the `cINTERSEG` from the importing PROC carries the relaxed offset;
  * the importing PROC's bytes hold it too (the `jmp` operand);
  * without the `import`, the reference was already right -- the fixture
    without it must still pass, so the IMPORT change stays confined.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC_WITH_IMPORT = """LoadResource PROC EXPORT
        ENTRY CMDieHorribly
        longa on
        longi on
        phd
        bcs CMDieHorribly
        pla
        rts
        bcs CMDieHorribly
        pla
        rts
CMDieHorribly
        sta $0B
        rts
        ENDP
ReleaseResource PROC EXPORT
        import CMDieHorribly
        bcc GoodJob
        jmp CMDieHorribly
GoodJob rts
        ENDP
"""

SRC_WITHOUT_IMPORT = SRC_WITH_IMPORT.replace("        import CMDieHorribly\n", "")

# phd(1) bcs(2) pla(1) rts(1) bcs(2) pla(1) rts(1) -> the label sits at $09.
LABEL_OFF = 0x09
# bcc GoodJob (2) / jmp CMDieHorribly (3) / rts (1)
EXPECTED_SEGB = "9003" "4c0900" "60"

# ASM-124: the private GLOBAL (priv=1) MPW writes for an ENTRY label is file scope.
GLOBAL_RE = re.compile(r"GLOBAL\s+sym=CMDieHorribly\s+type=\S+\s+priv=0.*?val=\$([0-9A-Fa-f]+)")
INTER_RE = re.compile(r"cINTERSEG\s+size=2\s+shift=0\s+off=\$0003\s+seg=\d+\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def check(args, src, label, segment_code, fails):
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "entry.s")
        o = os.path.join(td, "entry.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(src)
        r = run([args.asmiigs, s, "-o", o])
        if r.returncode != 0:
            fails.append("%s: fixture did not assemble\n%s%s" % (label, r.stdout, r.stderr))
            return
        dumped = run([args.dumpiigs, o])
        dump = dumped.stdout
        if dumped.returncode != 0:
            fails.append("%s: dump failed\n%s%s" % (label, dump, dumped.stderr))
            return
        # GSOS61-39: ENTRY is file-visible.  The relaxed address is the
        # cINTERSEG and the jmp operand, not a public GLOBAL.
        exports = GLOBAL_RE.findall(dump)
        if exports:
            fails.append("%s: ENTRY label CMDieHorribly was emitted as GLOBAL "
                         "(%d record(s)); it is file-scoped (GSOS61-39)"
                         % (label, len(exports)))
        segs = segment_code(o)
        segb = next((d for n, d in segs if n == "ReleaseResource"), None) if segs else None
        if segb is None:
            fails.append("%s: ReleaseResource not found in the object" % label)
        elif segb.hex() != EXPECTED_SEGB:
            fails.append("%s: ReleaseResource's bytes\n    expected %s\n    got      %s"
                         % (label, EXPECTED_SEGB, segb.hex()))
        m = INTER_RE.search(dump)
        if not m:
            fails.append("%s: `jmp CMDieHorribly` emitted no cINTERSEG at $0003" % label)
        elif int(m.group(1), 16) != LABEL_OFF:
            fails.append("%s: the cINTERSEG for `jmp CMDieHorribly` targets $%s, "
                         "the label is at $%02X" % (label, m.group(1), LABEL_OFF))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    check(args, SRC_WITH_IMPORT, "with IMPORT", segment_code, fails)
    check(args, SRC_WITHOUT_IMPORT, "without IMPORT", segment_code, fails)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: an ENTRY re-declared by a later IMPORT is referenced at its "
          "relaxed address and is not a public GLOBAL")
    return 0


if __name__ == "__main__":
    sys.exit(main())
