#!/usr/bin/env python3
"""A cross-segment BRL stays a BRL. The linker fills the displacement.

Orchard 6.1 build census, defect P (program plan GSOS61-36).

asmiigs rewrote a resolved cross-segment BRL to JMP absolute and warned
"Cross-segment BRL auto-converted to JMP". JMP absolute uses the program
bank, so a target in another bank is the wrong instruction, and a target
in the same load segment is not the BRL MPW emits. Shipped CHAR.FST has
82 at the ten `brl error_exit` sites.

The displacement is relative to the address after the operand. The linker
writes it when both ends share a load segment and a 64K window, and
refuses the link otherwise. A same-segment BRL is still baked at assembly
and carries no relocation. An address-sized reference (LDA) is unchanged.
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
LINK = os.environ.get("LINKIIGS_BIN")

SAME = """\
\tmachine m65816
main\tstart
\tbrl\tlocal
\tnop
local\trtl
\tend
"""

CROSS = """\
\tmachine m65816
far\tstart
\tnop
\trtl
\tendp
near\tstart
\tbrl\tfar
\tlda\tfar
\trtl
\tendp
\tend
"""

CALL = """\
\tmachine m65816
near\tstart
\timport\tfar
\tbrl\tfar
\trtl
\tend
"""

DEST = """\
\tmachine m65816
far\tstart
\tnop
\trtl
\tend
"""

# `gap` fills the rest of bank 0 so `far` is placed in the next bank.
# Both labels stay relocatable; the linker is what discovers the banks.
BANKS = """\
\tmachine m65816
near\tstart
\tbrl\tfar
\trtl
\tendp
gap\tstart
\tds.b\t65532
\tendp
far\tstart
\tnop
\trtl
\tendp
\tend
"""


def main() -> int:
    for name, path in (("ASMIIGS_BIN", ASM), ("LINKIIGS_BIN", LINK)):
        if not path or not os.path.exists(path):
            print("SKIP: %s not set or missing" % name)
            return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    def asm(td, name, text):
        src = os.path.join(td, name + ".s")
        omf = os.path.join(td, name + ".omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(text)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        return omf, r

    def code_of(path):
        segs = segment_code(path) if os.path.exists(path) else None
        if not segs:
            return None
        return b"".join(chunk for _, chunk in segs)

    with tempfile.TemporaryDirectory(prefix="rosetta-brl-") as td:
        omf, r = asm(td, "same", SAME)
        got = code_of(omf) if r.returncode == 0 else None
        check("same-segment BRL is baked", got == bytes.fromhex("82 01 00 EA 6B"),
              "rc=%d got %s" % (r.returncode,
                                got.hex(" ") if got else (r.stdout + r.stderr)[-160:]))

        omf, r = asm(td, "cross", CROSS)
        got = code_of(omf) if r.returncode == 0 else None
        warn = "auto-converted" in (r.stdout + r.stderr).lower()
        check("cross-segment object keeps BRL",
              r.returncode == 0 and got is not None
              and bytes.fromhex("82 00 00") in got and bytes.fromhex("4C") not in got[:8]
              and not warn,
              "rc=%d got %s warn=%s" % (
                  r.returncode, got.hex(" ") if got else "?", warn))

        img_path = os.path.join(td, "cross.bin")
        lk = subprocess.run([LINK, omf, "-o", img_path, "--format", "binary",
                             "--base", "0x2000"],
                            capture_output=True, text=True, errors="replace",
                            timeout=60)
        img = open(img_path, "rb").read() if os.path.exists(img_path) else None
        # far is 2 bytes at $2000; near follows at $2002. BRL operand is at
        # $2003, so the displacement to $2000 is -5. LDA keeps the address.
        want = bytes.fromhex("EA 6B 82 FB FF AD 00 20 6B")
        check("one load segment links the displacement",
              lk.returncode == 0 and img == want,
              "rc=%d got %s" % (lk.returncode,
                                img.hex(" ") if img else (lk.stdout + lk.stderr)[-200:]))

        call, rc = asm(td, "call", CALL)
        dest, rd = asm(td, "dest", DEST)
        check("extern BRL assembles",
              rc.returncode == 0 and rd.returncode == 0,
              "call %d dest %d" % (rc.returncode, rd.returncode))
        grouped = os.path.join(td, "grouped.omf")
        gl = subprocess.run([LINK, "-lseg", "CODE", call, dest, "-o", grouped],
                            capture_output=True, text=True, errors="replace",
                            timeout=60)
        gcode = code_of(grouped) if gl.returncode == 0 else None
        check("one -lseg group links the displacement",
              gcode == bytes.fromhex("82 01 00 6B EA 6B"),
              "rc=%d got %s" % (gl.returncode,
                                gcode.hex(" ") if gcode else (gl.stdout + gl.stderr)[-200:]))

        split = os.path.join(td, "split.omf")
        sp = subprocess.run([LINK, "-lseg", "ONE", call, "-lseg", "TWO", dest,
                             "-o", split],
                            capture_output=True, text=True, errors="replace",
                            timeout=60)
        sp_text = (sp.stdout + sp.stderr).lower()
        check("two load segments are a link error",
              sp.returncode != 0 and "load segment" in sp_text and not os.path.exists(split),
              "rc=%d %s" % (sp.returncode, (sp.stdout + sp.stderr)[-200:]))

        banks, rb = asm(td, "banks", BANKS)
        bk = subprocess.run([LINK, banks, "-o", os.path.join(td, "banks.bin"),
                             "--format", "binary"],
                            capture_output=True, text=True, errors="replace",
                            timeout=60)
        bk_text = (bk.stdout + bk.stderr).lower()
        check("different banks are a link error",
              rb.returncode == 0 and bk.returncode != 0 and "not inside one bank" in bk_text,
              "asm %d link %d %s" % (rb.returncode, bk.returncode,
                                     (bk.stdout + bk.stderr)[-200:]))

    print()
    if failures:
        print("FAIL: cross_segment_brl - %d assertion(s)" % len(failures))
        return 1
    print("PASS: cross_segment_brl")
    return 0


if __name__ == "__main__":
    sys.exit(main())
