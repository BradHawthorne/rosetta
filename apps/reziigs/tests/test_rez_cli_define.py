#!/usr/bin/env python3
"""Standalone reziigs implements Apple Rez -d[efine] name[=value].  Ledger REZ-19.

Apple MPW 3.0 Reference Volume 2, Chapter 11 (Rez), printed p. 285:

    -d[efine] macro[=data]
    Define the macro variable macro to have the value data. If data is
    omitted, macro is set to the null string-note that this still means
    that macro is defined. Using the -d option is the same as writing
    #define macro [data] at the beginning of the input.

The Rez help synopsis in the same volume lists
`-d[efine] name [=value]` as "equivalent to: #define macro [value]".
DeRez documents the same -d[efine] form and says the option may be
repeated.

A.U.G/Installer/MakeFile compiles the shipping resource fork with

    rezIIGS  Installer.r  -o {Obj}Installer.Res  -d  SystemSoftware
    #define this so Easy Update is activated

mpwmake already translates a makefile `-d NAME[=VALUE]` into a prelude
that #defines the name and then #includes the source (GSOS61-63, REZ-12).
Standalone reziigs.exe currently treats `-d` as debug mode and does not
consume a name, so `reziigs -d SystemSoftware t.r -o t.bin` errors with
"Multiple input files not supported".  This test is the gate for the
standalone CLI; it does not go through mpwmake.

Checks (standalone reziigs, default resource output, no prelude file):
  - `-d SystemSoftware t.r` compiles a resource guarded by
    `#if defined SystemSoftware` and does not compile the `#else` resource;
  - `-d Flag=1 t.r` compiles a resource guarded by `#if Flag == 1`;
  - `t.r` with no `-d` does not define SystemSoftware (the `#else`
    resource is present, the `#if defined` resource is not).

Decoded with `-f binary`: u32 count, then per resource u16 type, u16 attr,
u32 id, u32 size, data.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")

SRC_DEFINED = """\
#define rT $8006
type rT { pstring; };
#if defined SystemSoftware
resource rT (1) { "on"; };
#else
resource rT (2) { "off"; };
#endif
"""

SRC_FLAG = """\
#define rT $8006
type rT { pstring; };
#if Flag == 1
resource rT (1) { "one"; };
#endif
#if !defined Flag
resource rT (2) { "undef"; };
#endif
"""


def compile_r(td, text, extra_args):
    src = os.path.join(td, "t.r")
    out = os.path.join(td, "t.bin")
    if os.path.exists(out):
        os.remove(out)
    with open(src, "w", encoding="ascii", newline="\n") as fh:
        fh.write(text)
    cmd = [os.path.abspath(REZ)] + extra_args + ["-f", "binary", "t.r", "-o", "t.bin"]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=60, cwd=td)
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


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:

        def expect(label, text, extra, want_ids):
            r, got = compile_r(td, text, extra)
            ok = r.returncode == 0 and list(got.keys()) == list(want_ids.keys())
            if ok:
                for rid, data in want_ids.items():
                    if got.get(rid) != data:
                        ok = False
                        break
            print("  %s  %s%s" % (
                "PASS" if ok else "FAIL", label,
                "" if ok else "   rc=%d ids=%s %s" % (
                    r.returncode, {k: v.hex() for k, v in got.items()},
                    (r.stdout + r.stderr).strip()[-200:])))
            if not ok:
                fails.append(label)

        # pstring: length byte plus characters, no terminator
        expect("-d SystemSoftware defines the name (null value)",
               SRC_DEFINED, ["-d", "SystemSoftware"],
               {1: b"\x02on"})
        expect("-d Flag=1 assigns the value",
               SRC_FLAG, ["-d", "Flag=1"],
               {1: b"\x03one"})
        expect("no -d leaves SystemSoftware undefined",
               SRC_DEFINED, [],
               {2: b"\x03off"})

    if fails:
        print("%d check(s) failed" % len(fails))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
