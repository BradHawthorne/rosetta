#!/usr/bin/env python3
"""Arithmetic macro conditions, and live S:LONGA / S:LONGI.

ASM-MACRO-COMPARE: AIF (2+2)=4 took the false branch and exited 0 in the
default, MPW, and ORCA modes. The condition splitter kept "2+2" as text and
compared it to "4".

ASM-MACRO-STATUS: 1+S:LONGI=2 was false at every width, because the live
setting was substituted and the sum was still compared as text. A quoted
S:LONGA in the macro body was rewritten to the digit 1. A quoted parameter
and a SETC character value must keep those characters.
"""
from __future__ import annotations

import os
import subprocess
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

COMPARE = """\
\tmachine m65816
\tmacro
&lab\tprobe
&lab\tANOP
\tAIF (2+2)=4,.a
\tDC.B 0
\tMEXIT
.a
\tAIF (2+2)=5,.b
\tDC.B 1
\tMEXIT
.b
\tDC.B 2
\tMEND
\tmacro
&lab\twider
&lab\tANOP
\tIF (2+3)=5 THEN
\tDC.B 3
\tELSE
\tDC.B 4
\tENDIF
\tAIF (2*3)=6,.m
\tDC.B 5
\tMEXIT
.m
\tAIF (4-1)=3,.s
\tDC.B 6
\tMEXIT
.s
\tDC.B 7
\tMEND
test\tPROC
\tprobe
\twider
\tENDP
\tEND
"""

STATUS = """\
\tmachine m65816
\tmacro
&lab\twidthbyte
&lab\tANOP
\tAIF 1+S:LONGI=2,.wide
\tDC.B 0
\tMEXIT
.wide
\tDC.B 1
\tMEND
\tmacro
&lab\tboth
&lab\tANOP
\tAIF (1+S:LONGA)=2 .AND. (S:LONGI),.yes
\tDC.B 0
\tMEXIT
.yes
\tDC.B 1
\tMEND
\tmacro
&lab\tshow &x
&lab\tANOP
\tDC.B 'S:LONGA'
\tDC.B '&x'
\tLCLC &t
&t\tSETC 'S:LONGI'
\tDC.B '&t'
\tMEND
test\tPROC
\tLONGI ON
\tLONGA ON
\twidthbyte
\tboth
\tLONGI OFF
\twidthbyte
\tboth
\tLONGI ON
\tLONGA OFF
\twidthbyte
\tboth
\tshow S:LONGA
\tENDP
\tEND
"""


def assemble(src: str, flags: tuple[str, ...]) -> tuple[int, bytes | None, str]:
    with tempfile.TemporaryDirectory(prefix="rosetta-macro-arith-") as td:
        with open(os.path.join(td, "in.s"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(src)
        out = os.path.join(td, "out.bin")
        q = subprocess.run(
            [ASM, "in.s", "--format", "bin", "-o", "out.bin", *flags],
            cwd=td, capture_output=True, text=True, timeout=30,
        )
        data = open(out, "rb").read() if os.path.exists(out) else None
        return q.returncode, data, (q.stderr or "") + (q.stdout or "")


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    # True, then the false (2+2)=5 is not taken, then the wider true bytes.
    # 01 03 07. A false (2+2)=4 emits 00 and never reaches the rest.
    want_compare = bytes.fromhex("01 03 07")
    for mode, flags in (
        ("default", ()),
        ("mpw", ("--bind-pipe", "mpw")),
        ("orca", ("--dialect-orca",)),
    ):
        rc, data, err = assemble(COMPARE, flags)
        check(
            "compare " + mode,
            rc == 0 and data == want_compare,
            "exit %s bytes %s" % (rc, data.hex() if data else None),
        )
        if rc != 0:
            print(err[:300])

    # widthbyte, both: ON/ON, OFF/ON, ON/OFF.
    # 01 01  00 00  01 00, then the three quoted spellings.
    literal = b"S:LONGA" + b"S:LONGA" + b"S:LONGI"
    want_status = bytes.fromhex("01 01 00 00 01 00") + literal
    rc, data, err = assemble(STATUS, ())
    check(
        "live width and quoted setting",
        rc == 0 and data == want_status,
        "exit %s bytes %s" % (rc, data.hex() if data else None),
    )
    if rc != 0:
        print(err[:300])

    if failures:
        print("FAILED %d" % len(failures))
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
