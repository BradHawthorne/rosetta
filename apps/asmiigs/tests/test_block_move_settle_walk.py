#!/usr/bin/env python3
"""A block move naming an import does not fail the layout-settle walk.

Ledger ASM-76.  An undeclared name becomes an import only on the emit pass
(ASM-64), never in a layout-settle walk, and the block-move refusal of an
undefined operand (ASM-63) was gated on `pass == 2` alone, which the walks
also are.  So in `LDY #BRAMBUFFER / MVN $000000,BRAMBUFFER`
(GSFirmware/Diagnostics/DIAG.TESTS.aii:1528-1530) the first walk refused the
MVN, printed "Invalid instruction" for a diagnostic it should not report,
and aborted, which ended the settle loop: the file kept its pass-1 layout
and the assembly exited 0 under an error message.

Checks:
  - that source assembles with exit 0 and prints no error;
  - the settle walk runs (ASM_SETTLE_DBG prints its checksum line);
  - linked against `BRAMBUFFER equ $E102C0` exported by a second module,
    the MVN reads 54 E1 00 (destination bank $E1, source bank $00);
  - an MVN whose operand is used nowhere else is still refused (ASM-63),
    with exit 1.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile

USED = """         MACHINE M65816
P        PROC
         LDY   #BRAMBUFFER
         MVN   $000000,BRAMBUFFER
         STP
         ENDP
         END
"""
EQUATE = """         MACHINE M65816
         EXPORT BRAMBUFFER
BRAMBUFFER equ $E102C0
Q        PROC
         RTL
         ENDP
         END
"""
ONLY = """         MACHINE M65816
P        PROC
         MVN   $000000,NOWHERE
         RTL
         ENDP
         END
"""


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120, env=env)


def write(td, name, text):
    path = os.path.join(td, name)
    with open(path, "w", newline="\n") as fh:
        fh.write(text)
    return path


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory(prefix="rosetta-asm76-") as td:
        env = dict(os.environ, ASM_SETTLE_DBG="1")
        used = os.path.join(td, "used.o")
        r = run([args.asmiigs, write(td, "used.s", USED), "-o", used], env)
        out = r.stdout + r.stderr
        if r.returncode != 0 or re.search(r"(?i)\berror\b", out):
            fails.append("LDY #ext / MVN $0,ext: exit %d\n%s" % (r.returncode, out))
        if "[SETTLE it=" not in out:
            fails.append("the layout-settle walk did not run to a checksum\n" + out)

        eq = os.path.join(td, "eq.o")
        r = run([args.asmiigs, write(td, "eq.s", EQUATE), "-o", eq])
        if r.returncode != 0:
            fails.append("assembly of the equate module failed\n" + r.stdout + r.stderr)
        elif os.path.exists(used):
            image = os.path.join(td, "ok.lnk")
            r = run([args.linkiigs, used, eq, "-o", image])
            if r.returncode != 0:
                fails.append("link failed\n" + r.stdout + r.stderr)
            else:
                r = run([args.sim, image, "2000", "2002:16=0", "2004:16=0"])
                got = dict(re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                                      r.stdout + r.stderr))
                # LDY #$02C0 is A0 C0 02; the MVN follows at $2003: 54 E1 00.
                want = {"002002": 0x5402, "002004": 0x00E1}
                for addr, value in want.items():
                    v = got.get(addr)
                    if v is None or int(v, 16) != value:
                        fails.append("$%s: got %s, want $%04X" % (addr, v, value))

        r = run([args.asmiigs, write(td, "only.s", ONLY), "-o", os.path.join(td, "only.o")])
        out = r.stdout + r.stderr
        if r.returncode != 1 or "Undefined symbol in block move operand" not in out:
            fails.append("an undeclared MVN operand was not refused (exit %d)\n%s" % (r.returncode, out))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: MVN with an import settles, prints no error and links to 54 E1 00; "
          "an undeclared MVN operand is still refused")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
