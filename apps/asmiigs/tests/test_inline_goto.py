#!/usr/bin/env python3
"""`IF cond GOTO label` must actually branch.  Ledger ASM-33.

MPW/ORCA open code has two IF forms:

    IF cond THEN            ; block form, closed by ENDIF
    IF cond GOTO label      ; inline branch, no ENDIF

asmiigs detected the inline form only to avoid pushing the block stack, then
`return 0`-ed.  The BRANCH NEVER HAPPENED, so every line the programmer guarded
assembled unconditionally, with no diagnostic.  The corpus uses this form almost
exclusively for two things, and both went wrong:

  * DEBUG GUARDS.  `IF debug_on=0 GOTO .nobug` in GS/OS ExpressLoad wrapped
    116 bytes of instrumentation -- including `sta >Rom_debug+2`, a write to a
    ROM address -- straight into the shipping loader.  The NetBoot console's
    `IF NoDebug GOTO .NoCrash` compiled in a `Brk` debug trap on the Delete key.
  * SIZE ASSERTIONS.  P8's MliSrc closes its loader with
        if loader_end-procstart = $C80 goto .loader_ok
        if loader_end-procstart < $C80 goto .loader_pad
        aerror 'P8 ERROR: loader overflows $2C80'
    so Apple's own assertion fired on a loader that is exactly the right size,
    and the `ds.b` pad that exists to avoid it ran in the branch below it.

Asserted here:

 1. a TAKEN branch skips the guarded lines (they must not reach the output);
 2. a NOT-TAKEN branch leaves them in -- without this the fix could be
    "skip everything", which is just the mirror-image bug;
 3. the target label is consumed as preprocessor control flow, not defined as
    an assembler symbol that later collides;
 4. AERROR still reports.  The companion change defers AERROR to the FINAL
    layout (pass 1 sizes every forward branch long, so a size assertion read on
    that layout is answering about a layout that will not be emitted -- and a
    pass-1 error disables the settle walk that would have tightened it), so this
    asserts the deferral did not simply mute the directive.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = "\n".join([
    "         MACHINE 65816",
    "         LONGA OFF",
    "         LONGI OFF",
    "NoDebug  EQU 1",
    "Zero     EQU 0",
    "         START",
    "         SEI",
    "         IF NoDebug GOTO .skipdbg",
    "         BRK",
    "         NOP",
    ".skipdbg",
    "         IF Zero GOTO .never",
    "         CLC",
    ".never",
    "         RTS",
    "         END",
    "",
])

# sei=$78, clc=$18, rts=$60.  brk=$00 and nop=$EA must be absent.
WANT_PRESENT = [("SEI", "78"), ("CLC", "18"), ("RTS", "60")]
WANT_ABSENT = [("BRK", "00"), ("NOP", "EA")]

AERROR_SRC = "\n".join([
    "         MACHINE 65816",
    "One      EQU 1",
    "         START",
    "         IF One GOTO .past",
    "         AERROR 'skipped assertion must not fire'",
    ".past",
    "         AERROR 'reached assertion must fire'",
    "         RTS",
    "         END",
    "",
])


def run(asm, td, name, text, extra=()):
    s = os.path.join(td, name + ".s")
    with open(s, "w", encoding="ascii", newline="\n") as fh:
        fh.write(text)
    obj = os.path.join(td, name + ".omf")
    lst = os.path.join(td, name + ".lst")
    r = subprocess.run([asm, s, "-o", obj, "-l", lst] + list(extra),
                       capture_output=True, text=True, timeout=120)
    try:
        listing = open(lst, "r", encoding="utf-8", errors="replace").read()
    except OSError:
        listing = ""
    return r, listing, obj


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        r, listing, _ = run(ASM, td, "goto", SRC)
        out = r.stdout + r.stderr
        check("assembles", r.returncode == 0, "rc=%d %s" % (r.returncode, out[:160]))

        # An emitted line in the listing has an address column followed by hex.
        emitted = []
        for row in listing.splitlines():
            m = re.match(r"\s*\d+\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)", row)
            if m:
                emitted.append((m.group(2).replace(" ", ""), row.strip()))
        body = "".join(h for h, _ in emitted)

        for mnem, _byte in WANT_ABSENT:
            hit = [row for _h, row in emitted
                   if re.search(r"\b%s\b" % mnem, row, re.I)]
            check("taken branch skips %s" % mnem, not hit, hit[:1])
        for mnem, _byte in WANT_PRESENT:
            hit = [row for _h, row in emitted
                   if re.search(r"\b%s\b" % mnem, row, re.I)]
            check("not-taken/unguarded %s survives" % mnem, bool(hit))

        # 78 (sei) 18 (clc) 60 (rts), with nothing between them.
        check("emitted body is exactly SEI CLC RTS", "781860" in body,
              body[:32])

        # The GOTO target must not become a machine symbol that then collides.
        check("no MULTIDEF from the branch targets",
              "MULTIDEF" not in out, [l for l in out.splitlines()
                                      if "MULTIDEF" in l][:2])

        # AERROR still reports, and only the reached one.
        r2, _l2, _o2 = run(ASM, td, "aerr", AERROR_SRC)
        out2 = r2.stdout + r2.stderr
        check("AERROR still fails the assembly", r2.returncode != 0,
              "rc=%d" % r2.returncode)
        check("the reached AERROR is reported",
              "reached assertion must fire" in out2)
        check("the branched-over AERROR is not",
              "skipped assertion must not fire" not in out2,
              [l for l in out2.splitlines() if "skipped assertion" in l][:1])

    print()
    if failures:
        print("FAIL: inline_goto - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: inline_goto - IF cond GOTO label branches, and AERROR still bites")
    return 0


if __name__ == "__main__":
    sys.exit(main())
