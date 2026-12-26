#!/usr/bin/env python3
"""JSR/JMP to a constant target in another bank takes the long form.

Orchard 6.1 build census, defect C (program plan GSOS61-32; ceilings Appendix A1).

`deref equ $01FC38` / `jsr deref` assembled `20 38 FC` -- a JSR to $xx/FC38 in
whatever bank the caller runs in -- with exit 0 and no diagnostic, and
`jmp far` (far equ $E10000) assembled `4C 00 00`.  JSR and JMP have no
absolute-long opcode of their own, so the generic "value exceeds 16 bits ->
absolute long" promotion that `LDA`/`STA` get found nothing to promote to.

What MPW AsmIIGS does is settled by Apple's shipped bytes, not by this file:

  * Character FST (GS.OS/FSTs/Character/Character.FST) calls `deref` seven
    times, six as `jsl deref` and once, line 604, as `jsr deref`.  The shipped
    SYSTEM/FSTS/CHAR.FST of System 6.0.1 contains `22 38 FC 01` seven times and
    `20 38 FC` zero times.
  * HS.FST's `jsr unlock_mem` / `jsr alloc_seg` / `jsr release_seg` (all
    $01FCxx equates): the shipped HS.FST counts match the promoted form exactly.
  * mm.asm's `jsr Search` / `jsr CheckFit` / `jmp CleanUp` ($E116xx vectors):
    the IIgs ROM 3 image holds `22 90 16 E1` x5, `22 94 16 E1` x9 and
    `5C 8C 16 E1` x35 -- the exact counts the fixed assembler emits -- and no
    3-byte `20 90 16` / `4C 8C 16` anywhere.

Both directions are asserted, because "promote JSR" is satisfiable by
promoting everything: a bank-0 constant, a `|`-forced operand, a label in
the same segment, an external, and the indirect forms must all stay 16-bit.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

# One source line per case, and the exact bytes that line must produce.
CASES = [
    # promoted: a resolved constant whose bank byte is non-zero
    ("jsr\tderef",        "22 38 FC 01", "jsr long equate -> JSL"),
    ("jmp\tfar",          "5C 00 00 E1", "jmp long equate -> JML"),
    ("jsr\t$01FC38",      "22 38 FC 01", "jsr long literal -> JSL"),
    ("jmp\t$E11690",      "5C 90 16 E1", "jmp long literal -> JML"),
    ("jsr\tlater",        "22 38 FC 01", "jsr FORWARD long equate -> JSL"),
    ("jsr\t>near",        "22 90 16 00", "explicit > still JSL (control)"),
    ("jsl\tderef",        "22 38 FC 01", "jsl unchanged (control)"),
    # not promoted
    ("jsr\tnear",         "20 90 16",    "bank-0 equate stays JSR"),
    ("jmp\tnear",         "4C 90 16",    "bank-0 equate stays JMP"),
    ("jsr\t|far",         "20 00 00",    "| forces absolute: stays JSR"),
    ("jmp\t(far)",        "6C 00 00",    "jmp (abs) is not promoted"),
    ("jsr\t(far,x)",      "FC 00 00",    "jsr (abs,x) is not promoted"),
    ("jsr\tlocal",        "20 03 00",    "same-segment label stays JSR"),
    ("jsr\textern",       "20 00 00",    "external stays JSR (linker's bank)"),
]

HEAD = ["\tmachine m65816", "deref\tequ\t$01FC38", "far\tequ\t$E10000",
        "near\tequ\t$1690", "\timport\textern", "test\tPROC"]
TAIL = ["local\trtl", "\tENDP", "later\tequ\t$01FC38", "\tEND", ""]


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    # Each case is its own fixture, so one wrong size cannot misalign the
    # rest: the object must be exactly the case's bytes followed by `local
    # rtl` -- which also proves the instruction was sized the same in both
    # passes (no drift between the layout and the emitted bytes).
    with tempfile.TemporaryDirectory(prefix="rosetta-jsr-long-") as td:
        for n, (line, hexp, label) in enumerate(CASES):
            want = bytes.fromhex(hexp) + b"\x6b"
            src = os.path.join(td, "t%02d.s" % n)
            omf = os.path.join(td, "t%02d.omf" % n)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write("\n".join(HEAD + ["\t" + line] + TAIL))
            r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                               text=True, errors="replace", timeout=60)
            segs = segment_code(omf) if (r.returncode == 0 and
                                         os.path.exists(omf)) else None
            got = b"".join(chunk for _, chunk in segs) if segs else None
            detail = ("want %s got %s" % (want.hex(" ").upper(),
                                          got.hex(" ").upper())
                      if got is not None else
                      "rc=%d %s" % (r.returncode,
                                    (r.stdout + r.stderr).strip()[-160:]))
            check("%-14s %s" % (line.replace("\t", " "), label), got == want,
                  detail)

    print()
    if failures:
        print("FAIL: jsr_long_promotion - %d assertion(s)" % len(failures))
        return 1
    print("PASS: jsr_long_promotion")
    return 0


if __name__ == "__main__":
    sys.exit(main())
