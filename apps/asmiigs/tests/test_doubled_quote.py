#!/usr/bin/env python3
"""A doubled quote in a DC.B string is one apostrophe, including under STRING PASCAL.

Orchard 6.1 build census, defect B (program plan GSOS61-31).

'won''t use' assembled to the eight bytes of "wont use", exit 0. The length
byte in front of it, `DC.B m28end-m28string`, followed the short string, so
ERROR.MSG's counted strings were each one byte short and missing the
apostrophe. Under `string Pascal` the same literal also dropped the length
byte: the parser treated the doubled quote as the end of one string and the
start of the next, so the operand was no longer "one quoted literal".

' File ' under string Pascal already carries its length. A list
(`'a''b',$0D`) must not gain one. `DC C'a''b'` already kept the apostrophe
and must stay that way.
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
test\tPROC
\tDC.B\t$11
m28text\tDC.B\tm28end-m28string
m28string\tDC.B\t'won''t use'
m28end
\tDC.B\t'a''b'
\tDC.B\t''''
\tDC\tC'a''b'
\tstring\tPascal
a\tDC.B\t' File '
b\tDC.B\t'won''t'
\tstring\tasis
c\tDC.B\t'xy'
d\tDC.B\t'a''b'
\tstring\tPascal
\tDC.B\t'a''b',$0D
\tENDP
\tEND
"""

WANT = bytes.fromhex(
    "11"                    # dc.b $11
    "09"                    # m28end-m28string
    "77 6F 6E 27 74 20 75 73 65"  # won't use
    "61 27 62"              # a'b
    "27"                    # '''' -> one apostrophe
    "61 27 62"              # DC C'a''b'
    "06 20 46 69 6C 65 20"  # Pascal ' File '
    "05 77 6F 6E 27 74"     # Pascal 'won''t'
    "78 79"                 # asis 'xy'
    "61 27 62"              # asis 'a''b'
    "61 27 62 0D"           # Pascal mode, but a list: no length byte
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

    with tempfile.TemporaryDirectory(prefix="rosetta-quote-") as td:
        src = os.path.join(td, "quote.s")
        omf = os.path.join(td, "quote.omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        text = (r.stdout + r.stderr).strip()
        segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
        got = b"".join(chunk for _, chunk in segs) if segs else None
        check("assembles", r.returncode == 0 and got is not None,
              "rc=%d %s" % (r.returncode, text[-200:]))
        check("no warning", "arning" not in text.lower(), text[-200:])
        check("bytes", got == WANT,
              "want %s got %s" % (
                  WANT.hex(" ").upper(),
                  got.hex(" ").upper() if got is not None else "missing"))

    print()
    if failures:
        print("FAIL: doubled_quote - %d assertion(s)" % len(failures))
        return 1
    print("PASS: doubled_quote")
    return 0


if __name__ == "__main__":
    sys.exit(main())
