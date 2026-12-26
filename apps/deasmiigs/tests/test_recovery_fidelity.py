#!/usr/bin/env python3
"""Recovered source is not corrupted by naming.  Ledger DSM-07.

Four independent ways the recovery path produced source that assembles to
different bytes than it came from.  Each one is a *naming* feature -- symbols,
equates, jump-table labels -- corrupting the thing those features exist to make
readable.

1. **Truncation.**  `format_instruction_with_symbols` built the operand in a
   64-byte buffer.  `USYM_NAME_MAX` is 64, so a 63-character user symbol plus
   `,X` needs 66: the index register was silently dropped, `LDA $0900,X` became
   `LDA <symbol>`, and `ad 00 09 bd 00 09 60` reassembled as
   `ad 00 00 ad 00 00 60`.  An operand without its index register is not a
   shorter instruction, it is a different one.

2. **The fabricated equate.**  `symbol_hardware_name_ex` formatted an unknown
   address as `"$C02A"` and returned it AS A NAME.  `lookup_equate_name` passed
   that to `track_equate`, so the emitted source gained a definition line reading
   `$C02A EQU $C02A`, which does not assemble.  33 addresses in `$C000-$C07F`
   are still absent from the table, so this was not a rare path.

3. **The missing force-absolute.**  The symtab and equate paths emit `!name`
   when the operand fits in a byte; the three user-symbol paths did not.  A user
   symbol at `$0024` turned `AD 24 00` (3 bytes, LDA abs) into `a5 24` (2 bytes,
   LDA dp) and shifted every following address.

4. **The RTS jump table.**  An RTS dispatch stores each target minus one.  The
   analysis resolves that (correctly) by adding one, and the data emitter wrote
   the RESOLVED values back out, so `2F 20 31 20 33 20` became
   `30 20 32 20 34 20`.

Where `asmiigs` is available this reassembles the recovered source and compares
bytes, which is the acceptance this row actually asks for.  The individual
assertions are kept as well: a byte comparison tells you something broke, not
which of the four it was.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

DEASM = os.environ.get("DEASMIIGS_BIN")
ASM = os.environ.get("ASMIIGS_BIN")


def main() -> int:
    if not DEASM or not os.path.exists(DEASM):
        print("SKIP: DEASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    def recover(td, tag, image, extra=()):
        binp = os.path.join(td, tag + ".bin")
        with open(binp, "wb") as fh:
            fh.write(image)
        outp = os.path.join(td, tag + ".s")
        r = subprocess.run([DEASM, binp, "--cpu", "6502", "--format", "binary",
                            "--load", "0x0800", "--entry", "0x0800"]
                           + list(extra) + ["-o", outp],
                           capture_output=True, text=True, timeout=180)
        text = ""
        if os.path.exists(outp):
            text = open(outp, encoding="utf-8", errors="replace").read()
        return r, text, outp

    with tempfile.TemporaryDirectory() as td:
        # ---- 1. a long symbol must not eat the index register -------------
        sym = os.path.join(td, "long.sym")
        with open(sym, "w", encoding="ascii") as fh:
            fh.write("0900 0 %s DATA 0\n" % ("S" * 63))
        r, text, _ = recover(td, "trunc",
                             bytes([0xAD, 0x00, 0x09, 0xBD, 0x00, 0x09, 0x60]),
                             ("-s", sym))
        check("long-symbol run completes", r.returncode == 0, "rc=%d" % r.returncode)
        lda = [ln for ln in text.splitlines() if re.match(r"^\s+lda\s", ln)]
        check("both LDA instructions are emitted", len(lda) >= 2, len(lda))
        if len(lda) >= 2:
            check("the indexed form keeps its `,X`",
                  lda[1].rstrip().endswith(",X"), lda[1].strip()[-24:])
            check("  ...so the two lines are NOT identical", lda[0] != lda[1])

        # ---- 2. an unknown I/O address must not become a symbol -----------
        r, text, _ = recover(td, "hw",
                             bytes([0xAD, 0x2A, 0xC0, 0xAD, 0x7E, 0xC0, 0x60]),
                             ("--equates",))
        check("unknown-I/O run completes", r.returncode == 0, "rc=%d" % r.returncode)
        bogus = re.findall(r"^\s*\$?[0-9A-F]{4}\s+EQU\s+\$[0-9A-F]{4}\s*$",
                           text, re.M)
        check("no `$C02A EQU $C02A` definition is emitted", not bogus, bogus[:3])
        check("  ...and the operand is a plain hex literal",
              "$C02A" in text, [l.strip() for l in text.splitlines()
                                if "C02A" in l][:2])

        # ---- 3. a byte-range user symbol keeps force-absolute -------------
        sym2 = os.path.join(td, "dp.sym")
        with open(sym2, "w", encoding="ascii") as fh:
            fh.write("0024 0 DPTARGET DATA 0\n")
        r, text, _ = recover(td, "dp",
                             bytes([0xAD, 0x24, 0x00, 0x60]), ("-s", sym2))
        check("byte-range-symbol run completes", r.returncode == 0,
              "rc=%d" % r.returncode)
        check("the user symbol carries the `!` force-absolute prefix",
              "!DPTARGET" in text,
              [l.strip() for l in text.splitlines() if "DPTARGET" in l][:2])

        # ---- 4. round-trip, which is what the row actually asks for -------
        if not ASM or not os.path.exists(ASM):
            print("  SKIP  reassembly (ASMIIGS_BIN not set)")
        else:
            for tag, image, extra in (
                    ("rt_trunc", bytes([0xAD, 0x00, 0x09, 0xBD, 0x00, 0x09, 0x60]),
                     ("-s", sym)),
                    ("rt_hw", bytes([0xAD, 0x2A, 0xC0, 0xAD, 0x7E, 0xC0, 0x60]),
                     ("--equates",)),
                    ("rt_dp", bytes([0xAD, 0x24, 0x00, 0x60]), ("-s", sym2))):
                r, text, srcp = recover(td, tag, image, extra + ("--clean",))
                if r.returncode != 0 or not text:
                    check("%s: recovered" % tag, False, "rc=%d" % r.returncode)
                    continue
                objp = os.path.join(td, tag + ".bin.out")
                ra = subprocess.run([ASM, srcp, "--cpu", "6502",
                                     "--format", "bin", "-o", objp],
                                    capture_output=True, text=True, timeout=180)
                check("%s: recovered source reassembles" % tag,
                      ra.returncode == 0,
                      (ra.stdout + ra.stderr).strip()[-160:])
                if ra.returncode == 0 and os.path.exists(objp):
                    got = open(objp, "rb").read()
                    check("  %s: byte-identical (%d vs %d)"
                          % (tag, len(image), len(got)), got == image,
                          "%s vs %s" % (image.hex(), got.hex()))

    print()
    if failures:
        print("FAIL: recovery_fidelity - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: recovery_fidelity - naming does not corrupt the bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
