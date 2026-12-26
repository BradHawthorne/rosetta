#!/usr/bin/env python3
"""A difference of two labels is an absolute constant, never a relocation.

ASM-SYMDIFF-ABS, found walking GS.OS/Boot/ProBoot.src.

`lda #p8_jump_end-p8_jumper` must load the distance between the labels.  A
DSM-33 branch in codegen.c added a size-2 cRELOC to every two-label immediate
difference, so the linker added the segment's load address to a length:
$0014 became $2410 at base $2000 (the Apple file's `mvn` then copies 9,232
bytes).  The shipped PRODOS file (ProBoot linked and made at $2000) holds
$0014.

Measurement (docs/internal/ASM_SYMDIFF_ABS_MEASUREMENT.md): of 193 label
differences in GS.OS, GSToolbox and A.U.G sources whose code context is found
uniquely in the shipped 6.0.1 load files (system disk, tools, drivers, FSTs,
CDEVs), none carries a relocation.  That includes Scrap Manager
`ldx #displayTableEnd-displayTable-4` and `cmp #actionEnd-actionTable`.

@-local differences (`ldx #@nakend-@nak-2`, six sites in CtlPanel, Sound/Finder
request tables, Desk, WindMgr) were mis-classified by a separate lookup gap in
expr_lookup_reloc; the five that are located in shipped files carry no
relocation either.

Controls: a lone label immediate (`ldx #jumper`) and a label with a constant
(`lda #jumper+1`) stay relocated, so the base shows up in the linked operand.
"""
from __future__ import annotations

import os
import subprocess
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
LNK = os.environ.get("LINKIIGS_BIN")
GSOS_SRC = os.environ.get("GSOS_SRC")

SRC = """\
\tmachine m65816
test\tPROC
\tlongi on
\tlonga on
\tldx #jumper
\tlda #jend-jumper
\tlda #jend-jumper-1
\tlda #jumper+1
\tlda #jstart-jend
\trts
jstart\tnop
jumper\tldx #5
\tnop
\tnop
jend
\tENDP
\tEND
"""

# @-local labels follow the same rule (WindMgr `ldx #@nakend-@nak-2`; shipped
# TOOL014 has no relocation there).  The -2 form is the DSM-33 comment's own case.
SRC_ATL = """\
\tmachine m65816
atl\tPROC
\tlongi on
\tlonga on
\tlda #@e-@a
\tlda #@e-@a-2
\tlda #@a
@a\tnop
\tnop
@e\trts
\tENDP
\tEND
"""


def run(cmd, cwd):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=120)


def link(omf: str, td: str, base: int) -> bytes | None:
    out = os.path.join(td, "o%x.bin" % base)
    q = run([LNK, omf, "--format", "binary", "--base", hex(base), "-o", out], td)
    if q.returncode != 0 or not os.path.exists(out):
        print((q.stderr or q.stdout)[:300])
        return None
    return open(out, "rb").read()


def main() -> int:
    if not ASM or not os.path.exists(ASM) or not LNK or not os.path.exists(LNK):
        print("SKIP: ASMIIGS_BIN or LINKIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-symdiff-") as td:
        p = os.path.join(td, "in.s")
        with open(p, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(SRC)
        q = run([ASM, p, "-o", os.path.join(td, "in.omf")], td)
        check("fixture assembles", q.returncode == 0, "exit %s" % q.returncode)
        for base in (0x2000, 0x8000):
            b = link(os.path.join(td, "in.omf"), td, base)
            if b is None:
                check("links at $%04X" % base, False)
                continue
            # 0: ldx #jumper (3)  3: lda #jend-jumper (3)  6: lda #jend-jumper-1
            # 9: lda #jumper+1   12: lda #jstart-jend   15: rts   16: nop
            # 17: jumper
            j = 17
            want = bytes([0xA2, (base + j) & 0xFF, (base + j) >> 8,
                          0xA9, 0x05, 0x00,
                          0xA9, 0x04, 0x00,
                          0xA9, (base + j + 1) & 0xFF, (base + j + 1) >> 8])
            got = b[:15]
            check("jend-jumper stays 5 at $%04X" % base, got[3:6] == bytes([0xA9, 5, 0]),
                  "got %s" % got[3:6].hex())
            check("jend-jumper-1 stays 4 at $%04X" % base, got[6:9] == bytes([0xA9, 4, 0]),
                  "got %s" % got[6:9].hex())
            check("jstart-jend stays negative at $%04X" % base, got[12:15] == bytes([0xA9, 0xFA, 0xFF]),
                  "got %s" % got[12:15].hex())
            check("ldx #jumper is relocated at $%04X" % base, got[0:3] == want[0:3],
                  "got %s want %s" % (got[0:3].hex(), want[0:3].hex()))
            check("lda #jumper+1 is relocated at $%04X" % base, got[9:12] == want[9:12],
                  "got %s want %s" % (got[9:12].hex(), want[9:12].hex()))

        pa = os.path.join(td, "atl.s")
        with open(pa, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(SRC_ATL)
        q = run([ASM, pa, "-o", os.path.join(td, "atl.omf")], td)
        check("@-local fixture assembles", q.returncode == 0, "exit %s" % q.returncode)
        for base in (0x2000, 0x8000):
            b = link(os.path.join(td, "atl.omf"), td, base)
            if b is None:
                check("@-local fixture links at $%04X" % base, False)
                continue
            check("#@e-@a stays 2 at $%04X" % base, b[0:3] == bytes([0xA9, 2, 0]),
                  "got %s" % b[0:3].hex())
            check("#@e-@a-2 stays 0 at $%04X" % base, b[3:6] == bytes([0xA9, 0, 0]),
                  "got %s" % b[3:6].hex())
            want_a = base + 9
            check("lda #@a is relocated at $%04X" % base,
                  b[6:9] == bytes([0xA9, want_a & 0xFF, want_a >> 8]),
                  "got %s want %04x" % (b[6:9].hex(), want_a))

        if GSOS_SRC:
            apple = os.path.join(GSOS_SRC, "GS.OS", "Boot", "ProBoot.src")
            if os.path.exists(apple):
                q = run([ASM, apple, "-o", os.path.join(td, "pb.omf")], td)
                b = link(os.path.join(td, "pb.omf"), td, 0x2000) if q.returncode == 0 else None
                check("ProBoot.src assembles and links", b is not None)
                if b is not None and len(b) > 0x4A0:
                    # lda #p8_jump_end-p8_jumper ; mvn 0,0 ; jmp $0200
                    seq = b[0x499:0x4A2]
                    check("ProBoot lda #p8_jump_end-p8_jumper is $0014",
                          seq == bytes.fromhex("a914005400004c0002"),
                          "got %s" % b[0x499:0x4A2].hex())
            else:
                print("  NOTE  ProBoot.src not found under GSOS_SRC")
        else:
            print("  NOTE  GSOS_SRC not set; Apple-file check skipped")

    if failures:
        print("FAILED %d" % len(failures))
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())