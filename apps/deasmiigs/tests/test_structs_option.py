#!/usr/bin/env python3
"""`--structs FILE` changes the output.  Ledger DSM-09.

`disasm.c` loaded the file into `ctx->custom_struct_db`, printed a count under
`--verbose`, and freed it.  **Nothing ever read it** -- the option could not
change a byte of output.  A documented flag that provably does nothing is the
worst of the three states: worse than the feature being absent, because a reader
who passes it believes their definitions were applied.

The wiring emits `Name_field EQU offset` for every field, plus `Name_SIZE`.  That
is what a structure definition is *for* in recovered source -- naming offsets --
and it assembles, so the definitions survive a re-edit.

It is deliberately **not** an inference feature.  Deciding which struct a given
`LDA (ptr),Y` walks is not something the tool can know, and guessing would put
confident wrong names in the artefact -- the failure mode DSM-12 and DSM-07 are
about.

The assertions that matter are the offsets: a wiring that emitted the field
*names* but computed offsets by field index rather than by accumulated size would
pass a "does the output mention PBlock" check and be useless.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

DEASM = os.environ.get("DEASMIIGS_BIN")
ASM = os.environ.get("ASMIIGS_BIN")

DEF = """# exercised by deasmiigs_structs_option
struct PBlock {
    Word pcount;
    Long pathname;
    Word access;
    Byte fileType;
}
struct Small {
    Byte a;
    Byte b;
}
"""

# offsets accumulate by SIZE, not by index -- the point of the test.
EXPECT = {
    "PBlock_pcount": 0x0000,
    "PBlock_pathname": 0x0002,
    "PBlock_access": 0x0006,
    "PBlock_fileType": 0x0008,
    "PBlock_SIZE": 0x0009,
    "Small_a": 0x0000,
    "Small_b": 0x0001,
    "Small_SIZE": 0x0002,
}

IMAGE = bytes([0xA9, 0x01, 0x8D, 0x00, 0x20, 0x60])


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

    with tempfile.TemporaryDirectory() as td:
        binp = os.path.join(td, "t.bin")
        with open(binp, "wb") as fh:
            fh.write(IMAGE)
        defp = os.path.join(td, "s.def")
        with open(defp, "w", encoding="ascii") as fh:
            fh.write(DEF)

        def run(tag, extra):
            outp = os.path.join(td, tag + ".s")
            r = subprocess.run([DEASM, binp, "--cpu", "6502", "--format",
                                "binary", "--load", "0x0800", "--entry",
                                "0x0800"] + list(extra) + ["-o", outp],
                               capture_output=True, text=True, timeout=180)
            text = ""
            if os.path.exists(outp):
                text = open(outp, encoding="utf-8", errors="replace").read()
            return r, text, outp

        r0, without, _ = run("without", ())
        r1, with_, withp = run("with", ("--structs", defp))
        check("both runs complete", r0.returncode == 0 and r1.returncode == 0,
              "rc=%d/%d" % (r0.returncode, r1.returncode))

        # The whole point of the row.
        check("--structs changes the output", without != with_,
              "identical output, %d bytes" % len(with_))
        check("  ...and the run without it is unaffected",
              "PBlock" not in without)

        for name, off in sorted(EXPECT.items()):
            m = re.search(r"^%s\s+EQU\s+\$([0-9A-F]{4})" % name, with_, re.M)
            got = int(m.group(1), 16) if m else None
            check("%-18s EQU $%04X" % (name, off), got == off,
                  ("got $%04X" % got) if got is not None else "absent")

        check("field types are named", "; Word, 2 bytes" in with_)
        check("the source file is named in the header", "s.def" in with_)

        # It has to assemble: an equate block that does not is not usable.
        if not ASM or not os.path.exists(ASM):
            print("  SKIP  reassembly (ASMIIGS_BIN not set)")
        else:
            r2, clean, cleanp = run("clean", ("--structs", defp, "--clean"))
            objp = os.path.join(td, "clean.out")
            ra = subprocess.run([ASM, cleanp, "--cpu", "6502",
                                 "--format", "bin", "-o", objp],
                                capture_output=True, text=True, timeout=180)
            check("the emitted equates assemble", ra.returncode == 0,
                  (ra.stdout + ra.stderr).strip()[-200:])
            if ra.returncode == 0 and os.path.exists(objp):
                got = open(objp, "rb").read()
                check("  ...and the image still round-trips", got == IMAGE,
                      "%s vs %s" % (IMAGE.hex(), got.hex()))

    print()
    if failures:
        print("FAIL: structs_option - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: structs_option - --structs reaches the output")
    return 0


if __name__ == "__main__":
    sys.exit(main())
