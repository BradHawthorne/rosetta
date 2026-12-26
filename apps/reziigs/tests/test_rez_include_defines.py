#!/usr/bin/env python3
"""One preprocessor state across #include.  Ledger REZ-12.

Each included file was read by a new lexer with its own table of defined names, so

  * a `#define` made before `#include "x.r"` was invisible to `#if` inside x.r, and
  * a `#define` made inside x.r was forgotten by the `#if`s after the include.

Rez, like C, has one preprocessor state.  MPW's `RezIIGS -d NAME=VALUE` (NetworkCDEV's
makefile: `OPTIONS = -d Ethernet=0`) is a define ahead of the source.  mpwmake gives it
to reziigs as a prelude that defines and then includes, which is the first case.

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
TYPES = "#define rPString $8006\ntype rPString { pstring; };\n"


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        def put(name, text):
            with open(os.path.join(td, name), "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)

        def strings(name):
            out = os.path.join(td, "o.bin")
            if os.path.exists(out):
                os.remove(out)
            r = subprocess.run([os.path.abspath(REZ), "-I", td, "-f", "binary", os.path.join(td, name), "-o", out],
                               capture_output=True, text=True, timeout=60, cwd=td)
            if r.returncode or not os.path.exists(out):
                return "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-200:])
            blob = open(out, "rb").read()
            n, off, got = struct.unpack_from("<I", blob, 0)[0], 4, {}
            for _ in range(n):
                _t, _a, rid, sz = struct.unpack_from("<HHII", blob, off)
                off += 12
                got[rid] = blob[off + 1:off + sz].decode("ascii")
                off += sz
            return got

        def expect(label, name, want):
            got = strings(name)
            ok = got == want
            print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "   got %r want %r" % (got, want)))
            if not ok:
                fails.append(label)

        put("types.r", TYPES)
        put("arm.r", '#include "types.r"\n#if Flag\nresource rPString (1) { "on" };\n'
                     '#else\nresource rPString (1) { "off" };\n#endif\n'
                     '#ifdef Flag\nresource rPString (2) { "defined" };\n#endif\n')
        put("pre1.r", '#define Flag 1\n#include "arm.r"\n')
        put("pre0.r", '#define Flag 0\n#include "arm.r"\n')
        put("none.r", '#include "arm.r"\n')
        expect("a #define before #include reaches #if in the included file", "pre1.r",
               {1: "on", 2: "defined"})
        expect("  #define Flag 0 is defined and false there", "pre0.r", {1: "off", 2: "defined"})
        expect("  with no define, the #else arm and no #ifdef body", "none.r", {1: "off"})

        put("sets.r", '#define Mode 2\n')
        put("after.r", '#include "types.r"\n#include "sets.r"\n#if Mode == 2\n'
                       'resource rPString (3) { "two" };\n#else\nresource rPString (3) { "other" };\n'
                       '#endif\n#ifdef Mode\nresource rPString (4) { "seen" };\n#endif\n')
        expect("a #define inside an included file reaches #if after the include", "after.r",
               {3: "two", 4: "seen"})
    if fails:
        print("\nFAILED %d: %s" % (len(fails), "; ".join(fails)))
        return 1
    print("\nAll #include preprocessor-state checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
