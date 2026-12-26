#!/usr/bin/env python3
"""A library named with segment selectors links the members the program needs.  Ledger LNK-libsel.

FolderPriv's makefile (MPW LinkIIgs) links its CDEV as one load segment:

    LinkIIgs -w -x -lib "{CIIGSLibrary}CLib" -lseg $1000:CDev FolderPriv.obj
             "{CIIGSLibrary}Clib"(@main,@~globals,@~arrays) -o FP.Code

so that CLib's members follow FolderPriv's code and data in segment CDev.  Apple's FOLDERPRIV
holds them there, after the data ($1159..$11E7: SaveDB, RestoreDB, ...).

linkiigs took the second CLib as an object with segment selectors.  It placed only segments
whose NAME was main, ~globals or ~arrays -- none: each library member is named after its
routine -- yet harvested every member's exports.  So SaveDB was "defined", the `-l CLib` search
never pulled it, and the load file's `JSL SaveDB` was an INTERSEG to a segment that does not
exist: `JSL $000000`.

A library (an OMF file with a LIBDICT) named with selectors is now searched as a library is:
only the members the link needs, and only through the library search.

Asserted, linking a program that calls SaveDB with MPW's command line:
  * one load segment, CDev;
  * no INTERSEG relocation (nothing points at a segment that is not there);
  * the JSL's operand is the offset of SaveDB's code in the segment, after the program;
  * the same result as the link without the selector input.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """        LONGA ON
        LONGI ON
        EXPORT CDEV
CDEV    PROC
        JSL SaveDB
        PHA
        JSL RestoreDB
        PLA
        RTL
        ENDP
        END
"""
SAVEDB = bytes([0x8B, 0x8B, 0x68, 0x29, 0x00, 0xFF, 0x4B, 0xAB, 0x6B])   # rt_core2.s


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180, errors="replace")


def lconst(path):
    """The first segment's LCONST body of a load file."""
    d = open(path, "rb").read()
    k = d.index(b"\xf2", 0x30)
    n = int.from_bytes(d[k + 1:k + 5], "little")
    return d[k + 5:k + 5 + n]


def link(args, obj, out, selector):
    lib = os.path.abspath(args.clib)
    cmd = [args.linkiigs, "--mpw-library-order", "--loadname-segments", "--load-file", "-x",
           "-L", os.path.dirname(lib), "-l", os.path.basename(lib), "-lseg", "$1000:CDev", obj]
    if selector:
        cmd.append(lib + "(@main,@~globals,@~arrays)")
    cmd += ["-o", out]
    return run(cmd)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--clib", required=True)
    args = ap.parse_args()
    fails: list[str] = []
    with tempfile.TemporaryDirectory() as td:
        s, o = os.path.join(td, "p.s"), os.path.join(td, "p.obj")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", o])
        if r.returncode:
            print(r.stdout + r.stderr)
            return 1
        outs = {}
        for sel in (False, True):
            out = os.path.join(td, "sel.omf" if sel else "plain.omf")
            label = "with the selector input" if sel else "without it (control)"
            r = link(args, o, out, sel)
            if r.returncode:
                fails.append("%s: link failed\n%s%s" % (label, r.stdout, r.stderr))
                continue
            dump = run([args.dumpiigs, out]).stdout
            segs = re.findall(r'segment \d+ .*name="([^"]*)"', dump)
            if segs != ["$1000:CDev"]:
                fails.append("%s: load segments %s, expected one, $1000:CDev" % (label, segs))
            if "INTERSEG" in dump:
                fails.append("%s: an INTERSEG relocation remains (a member not linked)" % label)
            body = lconst(out)
            at = body.find(SAVEDB)
            jsl = int.from_bytes(body[1:4], "little") if body[:1] == b"\x22" else None
            if at < 6 or jsl != at:
                fails.append("%s: JSL SaveDB = %s, SaveDB's code at %s" % (
                    label, None if jsl is None else hex(jsl), hex(at) if at >= 0 else "absent"))
            outs[sel] = body
            print("  %s  %s" % ("PASS" if not any(f.startswith(label) for f in fails) else "FAIL",
                                label))
        if len(outs) == 2 and outs[True] != outs[False]:
            fails.append("the selector input changed the segment (%d vs %d bytes)" % (
                len(outs[True]), len(outs[False])))
    for f in fails:
        print("FAIL:", f)
    print("%d failure(s)" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
