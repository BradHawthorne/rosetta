#!/usr/bin/env python3
"""`read` keeps its attributes; `Convert` is the converter bit $0800.  Ledger REZ-13.

The GS/OS CDEVs load their code with `read rCDEVCode (1,Convert) "x.Load";` and
sys.resources.r its control and code resources with
`read rCtlDefProc (0x07FF0001,Convert,locked) "IconButton.Load";`.  reziigs read past
every attribute of a `read` and wrote attr 0.  Apple's sources spell the bit `Convert`;
the attribute table knew only `converter`.

Oracles on the 6.0.1 disk:
  SYSTEM/CDEVS/RAM rCDEVCode $00000001                     attr $0800 (Convert)
  SYS.RESOURCES rCtlDefProc $07FF0001-3, rCodeResource $07FF0001   attr $8800 (Convert, locked)

Decoded with `-f binary`: u32 count, then per resource u16 type, u16 attr, u32 id,
u32 size, data.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
HEAD = "#define rCDEVCode $8018\n#define rCodeResource $8017\n#define rT $8100\ntype rT { hex string; };\n"


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        with open(os.path.join(td, "code.bin"), "wb") as fh:
            fh.write(b"\x01\x02\x03")

        def compile_r(text, *flags):
            src, out = os.path.join(td, "t.r"), os.path.join(td, "t.bin")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(HEAD + text)
            r = subprocess.run([os.path.abspath(REZ), *flags, "-I", td, "-f", "binary", src, "-o", out],
                               capture_output=True, text=True, timeout=60, cwd=td)
            got = {}
            if r.returncode == 0 and os.path.exists(out):
                blob = open(out, "rb").read()
                n, off = struct.unpack_from("<I", blob, 0)[0], 4
                for _ in range(n):
                    t, a, rid, sz = struct.unpack_from("<HHII", blob, off)
                    off += 12
                    got[(t, rid)] = (a, blob[off:off + sz])
                    off += sz
            return r, got

        def expect(label, text, key, attr):
            r, got = compile_r(text)
            ok = r.returncode == 0 and key in got and got[key][0] == attr
            have = "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-160:]) if key not in got \
                else "attr $%04X" % got[key][0]
            print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "   " + have))
            if not ok:
                fails.append(label)

        expect("read rCDEVCode (1,Convert) is attr $0800 (shipped RAM CDEV)",
               'read rCDEVCode (1,Convert) "code.bin";\n', (0x8018, 1), 0x0800)
        expect("read ($07ff0001,Convert,locked) is $8800 (shipped SYS.RESOURCES)",
               'read rCodeResource ($07ff0001,Convert,locked) "code.bin";\n', (0x8017, 0x07FF0001), 0x8800)
        expect("  with a space after the comma, and lower case",
               'read rCDEVCode (2, convert) "code.bin";\n', (0x8018, 2), 0x0800)
        expect("a numeric attribute on read", 'read rCDEVCode (3,$8000) "code.bin";\n', (0x8018, 3), 0x8000)
        expect("a name and attributes on read", 'read rCDEVCode (4,"Code",locked,preload) "code.bin";\n',
               (0x8018, 4), 0x8040)
        expect("resource (..., Convert) is $0800 too", 'resource rT (5, Convert) { $"AA" };\n',
               (0x8100, 5), 0x0800)
        expect("converter, the old spelling, still works", 'resource rT (6, converter) { $"AA" };\n',
               (0x8100, 6), 0x0800)
        r, got = compile_r('read rCDEVCode (7,Bogus) "code.bin";\n', "--strict")
        ok = r.returncode != 0 and "Bogus" in (r.stdout + r.stderr)
        print("  %s  an unknown attribute on read is refused under --strict" % ("PASS" if ok else "FAIL"))
        if not ok:
            fails.append("strict read attr")
        r, got = compile_r('read rCDEVCode (8,Bogus) "code.bin";\n')
        ok = r.returncode == 0 and "Bogus" in (r.stdout + r.stderr) and got.get((0x8018, 8), (None,))[0] == 0
        print("  %s  ...and warned about, not dropped silently, without it" % ("PASS" if ok else "FAIL"))
        if not ok:
            fails.append("warn read attr")
    if fails:
        print("\nFAILED %d: %s" % (len(fails), "; ".join(fails)))
        return 1
    print("\nAll read-attribute checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
