#!/usr/bin/env python3
"""An ambiguous record walk must be decided by evidence, not by preference.

Ledger L65-14.

`omf_probe_sym_tail` picks between the two `$E6`/`$EF` symbol layouts by walking
the segment body with each stride and keeping whichever lands exactly on the END
record.  When BOTH land on END the fit says nothing, and the tie was broken by
trying the house layout first.  So a conformant object whose walk happens to fit
the house stride was read with a symbol layout it does not have, and the three
bytes taken as the symbol's address were its type byte and whatever followed.

Silent by construction: the walk still ends on END, so every structural check in
the tree passes and the object reports `aborted=false`.

The evidence was already named in the source, in `rd_global`'s own comment --
*"the type is an ASCII letter, so its POSITION discriminates"*:

    format : name  length(2) type(1) private(1)      type at name+2
    house  : name  type(1)   private(1) value(3)     type at name+0

Measured on ORCA's shipped libraries, the only format-layout objects available:
**124 of 124** `$E6`/`$EF` records carry an ASCII letter at name+2 and all but
one carry a non-letter at name+0.  Across `ORCALib`, `PasLib` and `BASICLib`,
four segments were ambiguous *and* carried symbols -- **17 symbols**, including
the real exports `strtoumax`, `~strtoull` and `factor_second32` -- and every one
of the 17 was given an address outside its own segment (`$05004E`, `$2F004E`,
`$01014E`).  Those libraries cannot be shipped here, so this fixture is that
shape in nineteen bytes.

The fixture, and why each byte:

    $05 AA AA AA AA AA         CONST, 5 bytes -- so the symbol's address is 5
    $E6 03 'mid' 00 00 4E 00   GLOBAL, FORMAT layout: length(2) type(1) priv(1)
    $02 01 BB                  CONST, 2 bytes
    $00                        END

Under the format stride the GLOBAL is 9 bytes and the walk lands on END.  Under
the house stride it is 10, swallowing the `$02` opcode; the next byte `$01` then
reads as a one-byte CONST and the walk lands on the *same* END.  Both fit, which
is the whole point -- and `$00` sits where house expects a type while `$4E` ('N')
sits where format does.

Asserted through the LINKER, not the dumper.  `dumpiigs` prints `val=$000000`
for a format record by design -- the record has no value field -- so it cannot
distinguish a correct positional read from a broken one.  The linker resolves
the symbol to an address, which is the thing that is either 5 or nonsense.
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

PRE = 5

BODY = (bytes([PRE]) + bytes([0xAA]) * PRE
        + bytes([0xE6, 0x03]) + b"mid" + bytes([0x00, 0x00, 0x4E, 0x00])
        + bytes([0x02, 0x01, 0xBB])
        + bytes([0x00]))

# What the house misreading produces: u24le of (type, private, next opcode).
HOUSE_MISREAD = 0x02004E

SYM_RE = re.compile(r"(?:GLOBAL|GEQU|LOCAL)\s+sym=mid\b.*?val=\$([0-9A-Fa-f]+)")


def segment(body: bytes) -> bytes:
    segname = b"AMBIG"
    name_field = b" " * 10 + bytes([len(segname)]) + segname
    dispname = 48
    dispdata = dispname + len(name_field)
    h = bytearray(48)
    struct.pack_into("<I", h, 0, dispdata + len(body))    # BYTECNT
    struct.pack_into("<I", h, 8, PRE + 2)                 # LENGTH
    h[13], h[14], h[15] = 0, 4, 2     # LABLEN NUMLEN VERSION (ORCALib: v2, LABLEN 0; L65-21)
    struct.pack_into("<I", h, 16, 0x10000)                # BANKSIZE
    struct.pack_into("<H", h, 20, 0x0000)                 # KIND = code
    struct.pack_into("<H", h, 34, 1)                      # SEGNUM
    struct.pack_into("<H", h, 40, dispname)
    struct.pack_into("<H", h, 42, dispdata)
    return bytes(h) + name_field + body


def walk_fits(body: bytes, sym_tail: int) -> bool:
    """Does a record walk with this symbol stride land exactly on END?

    Deliberately open-coded and tiny: it only has to handle the four opcodes
    this fixture uses.  Its job is to prove the FIXTURE is still ambiguous, so
    that a passing result cannot come from a fixture that stopped reproducing
    the defect.
    """
    i = 0
    while i < len(body):
        op = body[i]
        if op == 0x00:
            return i + 1 == len(body)
        if 1 <= op <= 0xDF:
            i += 1 + op
        elif op in (0xE6, 0xEF):
            i += 2 + body[i + 1] + sym_tail
        else:
            return False
        if i > len(body):
            return False
    return False


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []

    # The fixture must still be ambiguous, or this test proves nothing.
    if not walk_fits(BODY, 4):
        fails.append("the fixture no longer walks cleanly with the FORMAT "
                     "stride, so it is not a conformant object any more")
    if not walk_fits(BODY, 5):
        fails.append("the fixture no longer walks cleanly with the HOUSE "
                     "stride, so the probe is not ambiguous and the tie-break "
                     "this test exists for is never reached (L65-14)")

    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "ambig.omf")
        out = os.path.join(td, "ambig.lnk")
        with open(omf, "wb") as fh:
            fh.write(segment(BODY))

        r = subprocess.run([args.linkiigs, omf, "-o", out],
                           capture_output=True, text=True, timeout=120,
                           errors="replace", cwd=td)
        if r.returncode != 0:
            fails.append("the ambiguous object did not link: %s"
                         % (r.stdout + r.stderr).strip()[-160:])
        else:
            dump = subprocess.run([args.dumpiigs, out], capture_output=True,
                                  text=True, timeout=120,
                                  errors="replace", cwd=td).stdout
            m = SYM_RE.search(dump)
            if not m:
                fails.append("`mid` is not in the linked image at all; "
                             "symbols: %r"
                             % [l.strip() for l in dump.splitlines()
                                if "sym=" in l][:4])
            else:
                got = int(m.group(1), 16)
                if got == HOUSE_MISREAD:
                    fails.append("`mid` resolved to $%06X -- the probe chose "
                                 "the HOUSE layout for a FORMAT record and "
                                 "read the type byte as part of the address "
                                 "(L65-14).  Expected $%06X." % (got, PRE))
                elif got != PRE:
                    fails.append("`mid` resolved to $%06X, expected $%06X: the "
                                 "layout may be right but the positional "
                                 "address is not being computed from the "
                                 "record's place in the body" % (got, PRE))

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: an ambiguous symbol layout is decided by the type byte's "
          "position, and the symbol resolves to its true offset")
    return 0


if __name__ == "__main__":
    sys.exit(main())
