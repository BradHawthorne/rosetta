#!/usr/bin/env python3
"""An ORCA/APW object has no ~MAIN and no GLOBAL for a segment's own name.  Ledger ASM-221.

Asm65816 2.1.0 opens no segment outside START..END, and its FKeep SKLDF (KL0)
keeps no record for the label of START, DATA, PRIVATE or PRIVDATA: ORCA Linker
2.0.3 pass1 DefineSegment defines each segment name itself.  Apple's APW objects
of BusyBox (European disk 0788) start with their first START and carry no
GLOBAL for it.  asmiigs wrote an empty ~MAIN first and a GLOBAL per segment name.
MPW AsmIIGS objects keep both (unchanged), and so does an ORCA object whose
~MAIN is not empty.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

ORCA = ("main     start\n         jsl   sub\n         jsl   priv\n         lda   dat\n         rtl\n"
        "         end\n"
        "sub      start\nsubent   entry\n         rtl\n         end\n"
        "priv     private\n         rtl\n         end\n"
        "dat      data\n         dc    i2'7'\n         end\n")
MPW = ("main     PROC EXPORT\n         jsl   sub\n         rtl\n         ENDP\n"
       "sub      PROC EXPORT\n         rtl\n         ENDP\n         END\n")


def segments(path):
    """[(SEGNUM, name, body bytes)] of an OMF v2 file."""
    d = open(path, "rb").read()
    out, off = [], 0
    while off + 48 <= len(d):
        bc, = struct.unpack_from("<I", d, off)
        if bc == 0:
            break
        b = d[off:off + bc]
        num, = struct.unpack_from("<H", b, 0x22)
        dn, dd = struct.unpack_from("<HH", b, 0x28)
        n = b[dn + 10]
        out.append((num, b[dn + 11:dn + 11 + n].decode("latin1"), b[dd:]))
        off += bc
    return out


def has_global(body, name):
    return (b"\xe6" + bytes([len(name)]) + name.encode()) in body


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        def assemble(text, name, extra):
            src, obj = os.path.join(tmp, name + ".asm"), os.path.join(tmp, name + ".omf")
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = run([a.asmiigs] + extra + [src, "-o", obj])
            return r, obj

        r, obj = assemble(ORCA, "orca", ["--dialect-orca", "-g"])
        check(r.returncode == 0, "ORCA source assembles", (r.stdout + r.stderr).strip())
        segs = segments(obj) if r.returncode == 0 else []
        names = [s[1] for s in segs]
        check(names == ["main", "sub", "priv", "dat"], "ORCA object: no ~MAIN, segments in order", repr(names))
        check([s[0] for s in segs] == [1, 2, 3, 4], "ORCA object: SEGNUMs 1..4", repr([s[0] for s in segs]))
        own = [s[1] for s in segs if has_global(s[2], s[1])]
        check(not own, "ORCA object: no GLOBAL for a segment's own name", repr(own))
        sub = [s for s in segs if s[1] == "sub"]
        check(bool(sub) and has_global(sub[0][2], "subent"), "ORCA object: an ENTRY stays a GLOBAL")
        dbg = [p for p in os.listdir(tmp) if p.endswith(".dbg")]
        text = open(os.path.join(tmp, dbg[0]), encoding="latin1").read() if dbg else ""
        check('segment "main" num 1' in text and "~MAIN" not in text,
              "debug sidecar numbers segments as the object does", repr(dbg) + " " + text[:300])

        out = os.path.join(tmp, "orca.s16")
        r = run([a.linkiigs, obj, "-o", out])
        check(r.returncode == 0 and os.path.exists(out), "ORCA object links (segment names resolve)",
              (r.stdout + r.stderr).strip()[:300])

        lone, lobj = assemble("only     start\n         rtl\n         end\n", "lone", ["--dialect-orca"])
        check(lone.returncode == 0 and [s[1] for s in segments(lobj)] == ["only"],
              "one-segment ORCA object is that segment alone")

        r, mobj = assemble(MPW, "mpw", [])
        mnames = [s[1] for s in segments(mobj)] if r.returncode == 0 else []
        check(mnames[:1] == ["~MAIN"], "MPW object keeps ~MAIN (unchanged)", repr(mnames))
        mseg = [s for s in segments(mobj) if s[1] == "main"] if r.returncode == 0 else []
        check(bool(mseg) and has_global(mseg[0][2], "main"), "MPW object keeps the module's GLOBAL")
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
