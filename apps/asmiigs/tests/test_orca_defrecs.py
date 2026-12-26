#!/usr/bin/env python3
"""ORCA object definition records: LOCAL, EQU, GEQU, GLOBAL and USING.  Ledger ASM-227.

Asm65816 2.1.0 FKeep SKLDF keeps a line's label when the line is inside a segment and
the label is global (GEQU, ENTRY) or the segment is a data area: EQU $F0 (data area
only), GEQU $E7, ENTRY $E6, otherwise $EF LOCAL; then the name, the length attribute
(the line's bytes), the type (LLBT) and the PRIVATE flag, and for EQU/GEQU the value
(KL6: $81 value $00).  FSntx PFLDR/SKDAT writes USING as $E4 + name where the line
sits.  Outside START..END (ENDF) nothing is kept.  The expected records are the ones
the shipped ORCA/M 2.0 SysLib carries for SysLib's own cd.asm COMMON, mm.asm ~common
and io.asm ~_IOCOMMON data areas.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        n = [0]

        def assemble(text, orca=True):
            n[0] += 1
            src, obj = os.path.join(tmp, "t%d.asm" % n[0]), os.path.join(tmp, "t%d.omf" % n[0])
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", obj])
            d = open(obj, "rb").read() if r.returncode == 0 and os.path.exists(obj) else b""
            return r, d

        def out(r):
            return (r.stdout + r.stderr).strip()[:200]

        # SysLib 2.2.0 cd.asm `Common privdata` (shipped SysLib: COMMON).
        common = ("         case  on\n"
                  "Common   privdata\n"
                  "lineAddrs anop\n"
                  "         dc    a'$400,$480'\n"
                  "ASCFS    equ   $1C\n"
                  "ch       ds    2\n"
                  "chMask   dc    i'$80'\n"
                  "here     equ   ch\n"
                  "         end\n"
                  "user     start\n"
                  "         using Common\n"
                  "x        equ   4\n"
                  "lbl      lda   ch\n"
                  "         rtl\n"
                  "         end\n")
        r, d = assemble(common)
        check(r.returncode == 0 and d.find(b"\xef\x09lineAddrs\x00\x00N\x01") >= 0,
              "anop label: LOCAL len 0 type N private 1", out(r) or d.hex())
        check(b"\xf0\x05ASCFS\x00\x00G\x01\x81\x1c\x00\x00\x00\x00" in d,
              "data-area EQU: $F0 len 0 type G, $81 value", d.hex())
        check(b"\xef\x02ch\x02\x00S\x01" in d, "ds 2: LOCAL len 2 type S", d.hex())
        check(b"\xef\x06chMask\x02\x00I\x01" in d, "dc i: LOCAL len 2 type I", d.hex())
        check(b"\xf0\x04here\x00\x00G\x01\x87\x04\x00\x00\x00\x00" in d,
              "EQU of a data-area label: $87 displacement", d.hex())
        i = d.find(b"\xef\x09lineAddrs")
        check(i >= 0 and d[i + 15:i + 16] == b"\x04" and d.find(b"\xef\x02ch") > i,
              "records sit where their lines are", d.hex())
        check(b"\xe4\x06Common" in d, "USING writes $E4 + name", d.hex())
        check(b"\x01x" not in d and b"\x03lbl" not in d,
              "a code segment keeps neither EQU nor a code label", d.hex())

        # SysLib 2.2.0 mm.asm `~common privdata`: GEQUs, then the ENTRY GLOBALs.
        r, d = assemble("         case  on\n"
                        "~common  privdata\n"
                        "~headersize gequ 4\n"
                        "~blocks  entry\n"
                        "         dc    i4'0'\n"
                        "         end\n"
                        "main     start\n"
                        "~cg      gequ  $1234\n"
                        "         rtl\n"
                        "         end\n")
        g = d.find(b"\xe7\x0b~headersize\x00\x00G\x01\x81\x04\x00\x00\x00\x00")
        e = d.find(b"\xe6\x07~blocks\x00\x00N\x01")
        check(r.returncode == 0 and 0 <= g < e, "GEQU then ENTRY GLOBAL, in source order",
              out(r) or d.hex())
        check(d.count(b"~blocks") == 1, "the ENTRY GLOBAL is written once", d.hex())
        check(b"\xe7\x03~cg\x00\x00G\x00\x81\x34\x12\x00\x00\x00" in d,
              "GEQU in a code segment: $E7, private 0", d.hex())

        # io.asm `~_IOCOMMON data`: private 0; DC type letters (FSntx TYPEC).
        r, d = assemble("~_IOCOMMON data\n"
                        "SDEVTYPE ds    2\n"
                        "rr       dc    2i2'0'\n"
                        "kk       dc    r'lib'\n"
                        "cc       dc    c'ab'\n"
                        "ll       dc    s2'0'\n"
                        "mm       lda   #1\n"
                        "         end\n")
        check(r.returncode == 0 and b"\xef\x08SDEVTYPE\x02\x00S\x00" in d,
              "DATA: private 0", out(r) or d.hex())
        check(b"\xef\x02rr\x04\x00I\x00" in d, "dc 2i2: type I, len 4", d.hex())
        check(b"\xef\x02kk\x00\x00K\x00" in d, "dc r: type K, len 0 (ASM-228)", d.hex())
        check(b"\xef\x02cc\x02\x00C\x00" in d, "dc c: type C", d.hex())
        check(b"\xef\x02ll\x02\x00L\x00" in d, "dc s: type L", d.hex())
        check(b"\xef\x02mm\x03\x00M\x00" in d, "instruction: type M, its bytes", d.hex())

        # FKeep SKLDF: nothing is kept outside START..END (ENDF), as busybox.equ's GEQUs.
        r, d = assemble("before   gequ  1\n"
                        "main     start\n"
                        "         rtl\n"
                        "         end\n"
                        "between  gequ  2\n"
                        "s2       start\n"
                        "         rtl\n"
                        "         end\n")
        check(r.returncode == 0 and b"before" not in d and b"between" not in d,
              "a GEQU outside a segment is not kept", out(r) or d.hex())

        r, d = assemble(common, orca=False)
        check(r.returncode == 0 and b"\xef\x02ch" not in d and b"\xe4\x06Common" not in d,
              "non-ORCA output writes none of them", out(r) or d.hex())
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())