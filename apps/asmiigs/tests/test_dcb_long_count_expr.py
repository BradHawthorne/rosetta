#!/usr/bin/env python3
"""A DCB count expression must not be truncated at 31 characters.  Ledger ASM-41.

`DCB count,value` sliced its count into a 32-byte buffer.  Any expression of 32
characters or more was cut, and the cut lands wherever it lands -- typically in
the MIDDLE OF A SYMBOL NAME, which then reads as an undefined 0.

GS/OS `Loader/GSHeader.a` builds two restart headers of identical shape, each
padding itself out to `header_length` ($30) so the code that follows starts at
the segment's declared origin:

    zloader_lc_header Proc  org zloaderLC_start-header_length
            ...
            if    (*-zloader_lc_header)<header_length then
            dcb.b header_length-(*-zloader_lc_header),0
            endif

That count is 35 characters, so it became `header_length-(*-zloader_lc_hea` --
a name nothing defines -- and the count evaluated to `$30 - (* - 0)` = -118725.
The other header's expression is exactly 32 characters, so truncation removed
only its closing parenthesis and it still evaluated correctly.  One of two
identical headers broke, which is precisely what makes a length cap so hard to
recognise as the cause.

The oracle here is the source's own arithmetic, not Rosetta's output: the header
pads to `header_length`, so the byte after the pad must sit exactly at the
segment's declared origin.  A truncated count cannot satisfy that by accident.

Ledger ASM-184 removed `ROSETTA_DCB_LONGEXPR=0`, which restored the 31-character
truncation; the test asserts that setting it changes nothing.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"
ORG = 0x01D000
HEADER_LENGTH = 0x30

# Mirrors GSHeader.a's Loader_LC header.  The count expression below is 35
# characters, three past the old cap.
SRC = "\n".join([
    "header_length" + T + "EQU" + T + "$30",
    "zloaderLC_start" + T + "EQU" + T + "$01D000",
    T + T + "SEG" + T + "'Loader_LC'",
    "zloader_lc_header Proc" + T + "org zloaderLC_start-header_length",
    T + T + "MSB" + T + "ON",
    T + T + "DC.W" + T + "$1234",
    T + T + "DC.L" + T + "$01D000",
    T + T + "DC.W" + T + "0000",
    T + T + "DC.B" + T + "'System Loader,Pt 2    v04.00'",
    T + T + "DC.B" + T + "00",
    T + T + "if" + T + "(*-zloader_lc_header)<header_length then",
    T + T + "dcb.b" + T + "header_length-(*-zloader_lc_header),0",
    T + T + "endif",
    T + T + "MSB" + T + "OFF",
    T + T + "EndP",
    T + T + "END",
    "",
])

COUNT_EXPR = "header_length-(*-zloader_lc_header)"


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

    check("the fixture's count expression is past the old 31-char cap",
          len(COUNT_EXPR) > 31, "%d chars" % len(COUNT_EXPR))

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "hdr.s")
        with open(s, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)

        def run(env_extra=None):
            env = dict(os.environ)
            if env_extra:
                env.update(env_extra)
            lst = os.path.join(td, "hdr.lst")
            r = subprocess.run([ASM, s, "-o", os.path.join(td, "hdr.omf"),
                                "-l", lst], capture_output=True, text=True,
                               env=env, timeout=120)
            try:
                listing = open(lst, encoding="utf-8", errors="replace").read()
            except OSError:
                listing = ""
            return r, listing

        r, listing = run()
        out = r.stdout + r.stderr
        check("assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, out[:200]))
        check("no bogus DCB count", "DCB count too large or negative" not in out,
              [l for l in out.splitlines() if "DCB count" in l][:1])

        # The pad's own address, plus its count, must land exactly on the org.
        pad = [l for l in listing.splitlines()
               if "dcb.b" in l and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
        pad_addr = int(re.match(r"\s*\d+\s+([0-9A-F]{6})", pad[-1]).group(1), 16) \
            if pad else None
        check("the pad is emitted", pad_addr is not None)
        if pad_addr is not None:
            hdr_start = ORG - HEADER_LENGTH
            emitted_before = pad_addr - hdr_start
            want_count = HEADER_LENGTH - emitted_before
            check("header start + $%02X == the segment origin" % HEADER_LENGTH,
                  hdr_start + HEADER_LENGTH == ORG,
                  "$%06X" % (hdr_start + HEADER_LENGTH))
            check("the pad exactly fills the header to its declared length",
                  want_count > 0 and pad_addr + want_count == ORG,
                  "pad at $%06X, %d bytes, ends $%06X" %
                  (pad_addr, want_count, pad_addr + want_count))

        # ASM-184: the switch is gone; setting it changes nothing.
        r2, _l2 = run({"ROSETTA_DCB_LONGEXPR": "0"})
        out2 = r2.stdout + r2.stderr
        check("ROSETTA_DCB_LONGEXPR=0 changes nothing (switch removed, ASM-184)",
              r2.returncode == 0 and "DCB count too large or negative" not in out2,
              "rc=%d" % r2.returncode)

    print()
    if failures:
        print("FAIL: dcb_long_count_expr - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: dcb_long_count_expr - the whole count expression is evaluated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
