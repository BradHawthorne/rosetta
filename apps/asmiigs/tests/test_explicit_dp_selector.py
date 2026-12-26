#!/usr/bin/env python3
"""An explicit `<` is the direct-page selector: the operand byte is its low byte.

First-principles plan step 3 / A5, decision D2 (FIRST_PRINCIPLES_2026-10-25.md
section 1.10).

GS/OS GSOS.CDA.src sets D to $BD00 (`pea #gsos_dir_page / pld`) and then reads
`lda <gsos_dir_page,x` with `gsos_dir_page equ $00BD00`.  With D = $BD00 the
direct-page operand is the OFFSET from D, so the instruction is `B5 00`: `<`
selects the direct-page form and the operand byte is the value's low byte.  The
assembler used to treat `<` as an assertion that the value is < $100 and failed
the module under strict-emit.  An explicit `<` is accepted without a diagnostic
in both strict-emit modes; the page-offset arithmetic is the programmer's.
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

SRC = HEAD + """\
page\tequ\t$00BD00
Main\tPROC
\tlda\t<page,x
\tsta\t<page,x
\tlda\t<page
\tlda\t<$1234
\tsta\t<$1234,x
\tlda\t<$12
\tlda\t<page+$34,x
\tENDP
\tEND
"""
WANT = bytes.fromhex(
    "B5 00"      # lda <page,x      (low byte of $BD00)
    "95 00"      # sta <page,x
    "A5 00"      # lda <page
    "A5 34"      # lda <$1234
    "95 34"      # sta <$1234,x
    "A5 12"      # lda <$12         (unchanged)
    "B5 34")     # lda <page+$34,x  (low byte of $BD34)

# An operand with no `<` that does not fit a direct-page field is not DP at all:
# it is absolute, so inference never produces an oversized DP operand.
SRC_IMPLICIT = HEAD + """\
Main\tPROC
\tlda\t$1234
\tlda\t$12
\tENDP
\tEND
"""
WANT_IMPLICIT = bytes.fromhex("AD 34 12 A5 12")


def run(td, name, text, flags, env_extra=None):
    src = os.path.join(td, name + ".s")
    omf = os.path.join(td, name + ".omf")
    if os.path.exists(omf):
        os.remove(omf)
    with open(src, "w", encoding="ascii", newline="\n") as fh:
        fh.write(text)
    env = dict(os.environ)
    env.update(env_extra or {})
    r = subprocess.run([ASM, src, "-o", omf] + flags, capture_output=True,
                       text=True, errors="replace", timeout=60, env=env)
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

    modes = [("default", [], None),
             ("--strict-emit", ["--strict-emit"], None),
             ("ROSETTA_STRICT_EMIT=0", [], {"ROSETTA_STRICT_EMIT": "0"})]
    with tempfile.TemporaryDirectory(prefix="rosetta-dp-selector-") as td:
        for label, flags, env in modes:
            r, by = run(td, "sel", SRC, flags, env)
            out = (r.stdout + r.stderr).strip()
            check("[%s] explicit < assembles" % label, r.returncode == 0, out[-200:])
            check("[%s] no diagnostic" % label,
                  "strict-emit" not in out and "arning" not in out
                  and "exceeds" not in out, out[-200:])
            got = by.get("MAIN")
            check("[%s] bytes" % label, got == WANT,
                  "want %s got %s" % (WANT.hex(" ").upper(),
                                      got.hex(" ").upper() if got is not None else "missing"))
        r, by = run(td, "imp", SRC_IMPLICIT, [])
        check("implicit selection unchanged (abs vs dp)",
              by.get("MAIN") == WANT_IMPLICIT,
              "got %s" % (by.get("MAIN").hex(" ").upper() if by.get("MAIN") is not None else "missing"))

    print()
    if failures:
        print("FAIL: explicit_dp_selector - %d assertion(s)" % len(failures))
        return 1
    print("PASS: explicit_dp_selector")
    return 0


if __name__ == "__main__":
    sys.exit(main())
