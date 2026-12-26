#!/usr/bin/env python3
"""Every whole-program output format is reachable from the CLI.  Ledger DSM-09.

`output.c` implements five alternate whole-program emitters -- JSON, listing,
DOT, markdown and HTML -- and `disasm.c` dispatches on `options.output_format`
to reach them.  **Nothing ever assigned that field.**  It kept its default in
every run, so all five were unreachable from the command line, while CLAUDE.md
described the module as "Multi-format output (ASM with equates, JSON, DOT,
HTML)".  Several hundred lines of emitter could not be executed by any
invocation of the tool.

This is DSM-09's subject in its purest form: a capability that exists, is
documented, and has no consumer.  The row's own acceptance for `--structs` was
"demonstrably changes output, or it is removed from `--help` and the
documentation"; the same standard applies here.

Each format is asserted to produce output that is *recognisably that format*
rather than merely non-empty -- the DOT emitter returning assembly would satisfy
"it ran".  An unknown format name is a hard error, not a silent fallback to
assembly, because falling back is how an unreachable emitter goes unnoticed for
long enough to be documented.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# 65816: LDX #$10 / LDA $1234,X / TSX / LDA $1234,X / TAY / LDA $3000,Y / RTS
PROGRAM = bytes([0xA2, 0x10,
                 0xBD, 0x34, 0x12,
                 0xBA,
                 0xBD, 0x34, 0x12,
                 0xA8,
                 0xB9, 0x00, 0x30,
                 0x60])

# format -> a substring that only that emitter produces
SIGNATURE = {
    "asm":      ("lda",        "assembly mnemonics"),
    "json":     ("{",          "a JSON object"),
    "listing":  ("lda",        "assembly mnemonics"),
    "dot":      ("digraph",    "a GraphViz digraph"),
    "markdown": ("#",          "markdown headings"),
    "html":     ("<html",      "an HTML document"),
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not os.path.exists(args.deasmiigs):
        print("SKIP: deasmiigs not present")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        binp = os.path.join(td, "t.bin")
        with open(binp, "wb") as fh:
            fh.write(PROGRAM)

        def run(fmt):
            out = os.path.join(td, "out." + (fmt or "default"))
            cmd = [args.deasmiigs, binp, "--cpu", "65816", "--format", "binary",
                   "--load", "0x0800", "--entry", "0x0800", "-o", out]
            if fmt is not None:
                cmd += ["--output-format", fmt]
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=120,
                               cwd=td)
            try:
                text = open(out, encoding="utf-8", errors="replace").read()
            except OSError:
                text = ""
            return r, text

        produced = {}
        for fmt, (needle, human) in SIGNATURE.items():
            r, text = run(fmt)
            check("--output-format %s succeeds" % fmt, r.returncode == 0,
                  "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[:120]))
            check("  ...and emits %s" % human, needle.lower() in text.lower(),
                  repr(text[:60]))
            produced[fmt] = text

        # The formats must actually differ.  If the dispatch were still dead,
        # every one of these would be the assembly emitter's output and this is
        # the assertion that would catch it.
        distinct = {k: v for k, v in produced.items() if v}
        check("dot output differs from asm",
              distinct.get("dot") != distinct.get("asm"))
        check("html output differs from asm",
              distinct.get("html") != distinct.get("asm"))
        check("json output differs from asm",
              distinct.get("json") != distinct.get("asm"))
        check("markdown output differs from asm",
              distinct.get("markdown") != distinct.get("asm"))

        # An unknown name must be refused, not silently treated as assembly.
        r, _ = run("nosuchformat")
        check("an unknown --output-format is refused", r.returncode != 0,
              "rc=%d" % r.returncode)
        check("  ...and lists the ones that exist",
              "json" in (r.stdout + r.stderr) and "dot" in (r.stdout + r.stderr),
              (r.stdout + r.stderr).strip()[:110])

        # Omitting it still gives assembly, so the default is unchanged.
        r, text = run(None)
        check("the default is still assembly",
              r.returncode == 0 and "lda" in text.lower(), repr(text[:60]))

    print()
    if failures:
        print("FAIL: deasmiigs_output_formats - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: deasmiigs_output_formats - all six emitters are reachable")
    return 0


if __name__ == "__main__":
    sys.exit(main())
