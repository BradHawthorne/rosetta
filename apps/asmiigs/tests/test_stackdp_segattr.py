#!/usr/bin/env python3
"""MPW STACKDP, `SegAttr Bank`, and the first module's private bit under `Seg`.  Ledger ASM-123.

A.U.G/Installer/Data.asm opens its direct-page/stack segment with

        SegAttr Bank $00
Stack   StackDP
        ds.b 4096
        EndS

and every Installer source names its load segment with `Seg 'Main'` / `SegAttr Static` or
`Seg 'StartUp'` / `SegAttr Dynamic`.  Apple's INSTALLER (LNK-38) has a segment `~direct` of
KIND $4812 (DP/stack $12, absolute bank $0800 at ORG bank $00, private $4000) and gives each
load segment the KIND of its first module: Main, BuildList and Install begin with a plain
`PROC` (private, ASM-77) and are $4000/$C000/$C000; StartUp, Standard and Custom begin with
`PROC EXPORT` and are $8000.  asmiigs read STACKDP as a section named after its operand
("CODE"; Finder's `stack STACKDP EXPORT` gave "EXPORT"), parsed `Bank $00` as a number, and
left the private bit off the section segments.

Checks (one source):
  - `SegAttr Bank $00` / `Stack StackDP` / `ds.b 256` / `EndS`: a segment `~direct` (segment
    and load name), KIND $4812, LENGTH 256;
  - `Seg 'Main'` / `SegAttr Static` whose first module is a plain PROC: KIND $4000;
  - `Seg 'Dyn'` / `SegAttr Dynamic` whose first module is `PROC EXPORT`: KIND $8000;
  - `Seg 'Dyn2'` / `SegAttr Dynamic` whose first module is a plain PROC: KIND $C000;
  - a second source, Finder's form `stack STACKDP EXPORT` with no SegAttr: `~direct`, KIND $0012.

usage: ASMIIGS_BIN=... test_stackdp_segattr.py
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tMACHINE\tM65816
\tSegAttr\tBank $00
Stack\tStackDP
\tds.b\t256
\tEndS
\tSeg\t'Main'
\tSegAttr\tStatic
first\tPROC
\tRTL
\tENDP
second\tPROC\tEXPORT
\tRTL
\tENDP
\tSeg\t'Dyn'
\tSegAttr\tDynamic
dynx\tPROC\tEXPORT
\tRTL
\tENDP
\tSeg\t'Dyn2'
\tSegAttr\tDynamic
dyny\tPROC
\tRTL
\tENDP
\tEND
"""
SRC2 = "\tMACHINE\tM65816\nstack\tSTACKDP\tEXPORT\n\tDS.L\t64\n\tENDS\n\tEND\n"


def segs(path):
    """{load name: (segment name, kind, length)} of an object file."""
    d, pos, out = open(path, "rb").read(), 0, {}
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        ln = struct.unpack_from("<I", d, pos + 8)[0]
        kind = struct.unpack_from("<H", d, pos + 0x14)[0]
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        load = d[pos + dn:pos + dn + 10].decode("latin-1").rstrip(" \0")
        n = pos + dn + 10
        name = d[n + 1:n + 1 + d[n]].decode("latin-1")
        out[load] = (name, kind, ln)
        pos += bc
    return out


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    fails = 0

    def check(label, ok, detail=""):
        nonlocal fails
        print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "  " + detail))
        fails += not ok

    with tempfile.TemporaryDirectory(prefix="stackdp_") as td:
        got = {}
        for name, src in (("s", SRC), ("f", SRC2)):
            p = os.path.join(td, name + ".asm")
            with open(p, "w", newline="\n", encoding="ascii") as f:
                f.write(src)
            out = os.path.join(td, name + ".obj")
            r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
            got[name] = segs(out) if r.returncode == 0 and os.path.exists(out) else {}
            if r.returncode:
                print((r.stdout + r.stderr)[-300:])
        s, f = got["s"], got["f"]
        check("StackDP after SegAttr Bank $00: ~direct, KIND $4812, LENGTH 256",
              s.get("~direct") == ("~direct", 0x4812, 256), str(s))
        check("Seg 'Main' whose first module is a plain PROC: KIND $4000",
              s.get("Main", (0, -1))[1] == 0x4000, str(s.get("Main")))
        check("Seg 'Dyn' (Dynamic) whose first module is PROC EXPORT: KIND $8000",
              s.get("Dyn", (0, -1))[1] == 0x8000, str(s.get("Dyn")))
        check("Seg 'Dyn2' (Dynamic) whose first module is a plain PROC: KIND $C000",
              s.get("Dyn2", (0, -1))[1] == 0xC000, str(s.get("Dyn2")))
        check("stack STACKDP EXPORT: ~direct, KIND $0012, LENGTH 256",
              f.get("~direct") == ("~direct", 0x0012, 256), str(f))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
