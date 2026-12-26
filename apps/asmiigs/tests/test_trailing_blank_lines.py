#!/usr/bin/env python3
"""Trailing blanks are not part of a source line's length.

First-principles plan step 3 / A3 (FIRST_PRINCIPLES_2026-10-25.md section 1.8).

The reader refuses a physical line longer than its 1023-character buffer
(ledger ASM-01: the tail would otherwise be assembled as a separate line).  Two
shipped GS/OS sources (CloseView Core.aii:4890, NDA.aii:1402) carry an `END`
line followed by ~1,280 blanks: five characters of content and a line that is
"too long" only because of whitespace.  Blanks before the line terminator are
layout, not content, so they are dropped before the length check.  A line whose
CONTENT is too long still fails, and its tail must still not be assembled as a
separate line.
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
HEAD = "\tmachine m65816\n\tlonga on\n\tlongi on\n"


def build(pad_end, pad_data, eol):
    body = (HEAD + "Main\tPROC\n"
            "\tdc.b\t1" + pad_data + "\n"
            "\tdc.b\t2\n"
            "\tENDP\n"
            "\tEND" + pad_end + "\n")
    return body.replace("\n", eol)


def run(asm, td, name, text):
    src = os.path.join(td, name + ".s")
    omf = os.path.join(td, name + ".omf")
    with open(src, "w", encoding="ascii", newline="") as fh:
        fh.write(text)
    r = subprocess.run([asm, src, "-o", omf], capture_output=True, text=True,
                       errors="replace", timeout=60)
    segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
    return r, {n.upper(): c for n, c in segs}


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

    want = bytes([1, 2])
    with tempfile.TemporaryDirectory(prefix="rosetta-trailing-blanks-") as td:
        cases = [
            ("END + 1500 blanks (LF)", build(" " * 1500, "", "\n")),
            ("END + 1500 blanks (CRLF)", build(" " * 1500, "", "\r\n")),
            ("END + 1500 blanks (CR)", build(" " * 1500, "", "\r")),
            ("END + 1500 tabs", build("\t" * 1500, "", "\n")),
            ("data line + 1100 mixed blanks", build("", " \t" * 550, "\n")),
            ("blanks fill the buffer exactly",
             build("", " " * (1023 - len("\tdc.b\t1")), "\n")),
            ("one blank past the buffer",
             build("", " " * (1024 - len("\tdc.b\t1")), "\n")),
        ]
        for i, (label, text) in enumerate(cases):
            r, by = run(ASM, td, "c%d" % i, text)
            out = (r.stdout + r.stderr).strip()
            check(label + ": assembles", r.returncode == 0, out[-160:])
            check(label + ": bytes", by.get("MAIN") == want,
                  "got %s" % (by.get("MAIN").hex(" ") if by.get("MAIN") is not None else "missing"))
            check(label + ": no 'exceeds' diagnostic", "exceeds" not in out, out[-160:])

        # Content (not blanks) past the limit is still an error, and its tail
        # is not assembled as a separate line.
        long_data = "\tdc.b\t1" + " ;" + "x" * 1200
        text = HEAD + "Main\tPROC\n" + long_data + "\n\tdc.b\t2\n\tENDP\n\tEND\n"
        r, by = run(ASM, td, "long", text)
        out = (r.stdout + r.stderr)
        check("content past the limit still fails", r.returncode != 0,
              "rc=%d" % r.returncode)
        check("...with the length diagnostic", "exceeds" in out, out[-160:])

    print()
    if failures:
        print("FAIL: trailing_blank_lines - %d assertion(s)" % len(failures))
        return 1
    print("PASS: trailing_blank_lines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
