#!/usr/bin/env python3
"""`read` and `#include` take MPW colon paths.  Ledger REZ-18.

A.U.G/Finder/main.rez:107 is

    read rFinderExtension (1,Convert,locked) ":KeyboardNav:KeyboardNavRsrc";

MPW names a path relative to the current folder with a leading colon, separates
folders with `:`, and goes up one folder per extra leading colon (`::x` is the
parent's x).  reziigs opened the name as given, so the Finder make, which runs
RezIIGS in the Finder folder where KeyboardNav/KeyboardNavRsrc exists, failed
with "Cannot find file for 'read': :KeyboardNav:KeyboardNavRsrc".  asmiigs
already translates these (filestack.c convert_prodos_path).

Checks (reziigs run in the source folder, no -I):
  - read ":sub:code.bin" reads sub/code.bin;
  - #include ":sub:inc.r" includes sub/inc.r;
  - read "::up.bin" from a nested folder reads the parent's up.bin;
  - a plain name is unchanged;
  - a missing colon path is still an error naming it.

Decoded with `-f binary`: u32 count, then per resource u16 type, u16 attr, u32 id, u32 size, data.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
HEAD = "#define rT $8017\n"


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        os.makedirs(os.path.join(td, "sub"))
        os.makedirs(os.path.join(td, "inner"))
        open(os.path.join(td, "sub", "code.bin"), "wb").write(b"\x01\x02\x03")
        open(os.path.join(td, "up.bin"), "wb").write(b"\x0a\x0b")
        open(os.path.join(td, "plain.bin"), "wb").write(b"\x0c")
        open(os.path.join(td, "sub", "inc.r"), "w", newline="\n").write('read rT (9) ":sub:code.bin";\n')

        def compile_r(text, cwd):
            src, out = os.path.join(cwd, "t.r"), os.path.join(cwd, "t.bin")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(HEAD + text)
            r = subprocess.run([os.path.abspath(REZ), "-f", "binary", "t.r", "-o", "t.bin"],
                               capture_output=True, text=True, timeout=60, cwd=cwd)
            got = {}
            if r.returncode == 0 and os.path.exists(out):
                blob = open(out, "rb").read()
                n, off = struct.unpack_from("<I", blob, 0)[0], 4
                for _ in range(n):
                    t, a, rid, sz = struct.unpack_from("<HHII", blob, off)
                    off += 12
                    got[rid] = blob[off:off + sz]
                    off += sz
            return r, got

        def expect(label, text, cwd, rid, data):
            r, got = compile_r(text, cwd)
            ok = r.returncode == 0 and got.get(rid) == data
            print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else
                                 "   rc=%d %s %r" % (r.returncode, (r.stdout + r.stderr).strip()[-160:], got)))
            if not ok:
                fails.append(label)

        expect('read ":sub:code.bin"', 'read rT (1) ":sub:code.bin";\n', td, 1, b"\x01\x02\x03")
        expect('#include ":sub:inc.r"', '#include ":sub:inc.r"\n', td, 9, b"\x01\x02\x03")
        expect('read "::up.bin" from a nested folder', 'read rT (2) "::up.bin";\n',
               os.path.join(td, "inner"), 2, b"\x0a\x0b")
        expect("a plain name is unchanged", 'read rT (3) "plain.bin";\n', td, 3, b"\x0c")
        r, _ = compile_r('read rT (4) ":sub:none.bin";\n', td)
        ok = r.returncode != 0 and ":sub:none.bin" in (r.stdout + r.stderr)
        print("  %s  a missing colon path is an error naming it" % ("PASS" if ok else "FAIL"))
        if not ok:
            fails.append("missing")
    print("\n%d failure(s)" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
