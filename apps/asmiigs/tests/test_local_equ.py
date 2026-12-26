#!/usr/bin/env python3
"""An EQU of @-local labels keeps the enclosing label's scope.

Orchard 6.1 build census, defect J (program plan GSOS61-34).

`sizeA equ @end-@start` assembled as 0, exit 0, no diagnostic, while the same
expression written as `dc.l @end-@start` assembled as 8. Resource.a's
`templateSize equ @endMap-@resFileTemplate` is that shape: four uses shipped
as $01CA and rebuilt as 0. ApTalk's `diac_count equ @upper-@lower` and
Glib's `AnimPtr equ @unused1+4` are the other two sites.

The EQU name was advancing the @-local scope before its operand was
evaluated, so the operand looked the labels up in a scope that did not
contain them. A real code label must still open a new scope.

Revised by the first-principles plan, step 1: an EQU name now ends the @ scope
AFTER its operand is evaluated (see test_at_equ_scope.py), so the former
`mid equ 1` between @span0 and @span1 would hide @span0 from the `span`
equate.  That fixture line now sits before the @ pair; the GSOS61-34 shape
(`name equ @end-@start`) is unchanged.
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

SRC = """\
\tmachine m65816
\tlonga on
\tlongi on
Main\tPROC
\tpea\tsizeA
\tpea\tsizeB
\tpea\tspan
\trts
@start\tdc.l\t1
\tdc.l\t2
@end
sizeA\tequ\t@end-@start
\tdc.l\tsizeA
\tdc.w\t$EEEE
@s2\tdc.l\t3
@e2\tdc.w\t0
sizeB\tequ\t@e2-@s2
\tdc.l\tsizeB
mid\tequ\t1
@span0\tdc.b\t1,2,3,4
@span1
span\tequ\t@span1-@span0
\tdc.w\tspan
@u\tdc.b\t$AA
AnimPtr\tequ\t@u+4
\tdc.w\tAnimPtr
\tdc.w\tmid
\tENDP
Next\tPROC
@start\tdc.b\t$11
@end
sizeN\tequ\t@end-@start
\tdc.w\tsizeN
\tENDP
\tEND
"""

# Main: forward PEA of each equate, the stored differences, an EQU between
# two @ labels, and `name equ @label+4` (the AnimPtr shape).
MAIN = bytes.fromhex(
    "F4 08 00"          # pea sizeA          @end-@start = 8
    "F4 04 00"          # pea sizeB          @e2-@s2 = 4
    "F4 04 00"          # pea span           @span1-@span0 = 4
    "60"                # rts
    "01 00 00 00"       # @start dc.l 1
    "02 00 00 00"       # dc.l 2
    "08 00 00 00"       # dc.l sizeA
    "EE EE"             # dc.w $EEEE
    "03 00 00 00"       # @s2 dc.l 3
    "00 00"             # @e2 dc.w 0
    "04 00 00 00"       # dc.l sizeB
    "01 02 03 04"       # @span0
    "04 00"             # dc.w span
    "AA"                # @u at $28
    "2C 00"             # dc.w AnimPtr       @u+4 = $2C
    "01 00"             # dc.w mid
)
NEXT = bytes.fromhex(
    "11"                # @start
    "01 00"             # dc.w sizeN         this PROC's @ pair, not Main's
)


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

    with tempfile.TemporaryDirectory(prefix="rosetta-local-equ-") as td:
        src = os.path.join(td, "localequ.s")
        omf = os.path.join(td, "localequ.omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        text = (r.stdout + r.stderr).strip()
        check("assembles", r.returncode == 0 and os.path.exists(omf),
              "rc=%d %s" % (r.returncode, text[-200:]))
        segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
        by_name = {name.upper(): chunk for name, chunk in segs}
        check("no warning", "arning" not in text.lower(), text[-200:])
        for name, want in (("MAIN", MAIN), ("NEXT", NEXT)):
            got = by_name.get(name)
            check(name, got == want,
                  "want %s got %s" % (
                      want.hex(" ").upper(),
                      got.hex(" ").upper() if got is not None else
                      "missing (have %s)" % ", ".join(by_name)))

    print()
    if failures:
        print("FAIL: local_equ - %d assertion(s)" % len(failures))
        return 1
    print("PASS: local_equ")
    return 0


if __name__ == "__main__":
    sys.exit(main())
