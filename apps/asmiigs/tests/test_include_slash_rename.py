#!/usr/bin/env python3
"""INCLUDE of a name that carries '/' finds the file whose '/' became '_'.

GS.OS/Drivers/SCSI.Drivers/SCSI Filter control includes 'SCSI Set Vol/Disk'.
On the Mac that '/' is an ordinary name character; in the archive the file is
`SCSI Set Vol_Disk` (a '/' cannot be a name character on the host).  On a
host the '/' reads as a directory separator, so the lookup was
`SCSI Set Vol` + `Disk` and the include failed.  Missing-library audit
2026-10-25: the file was never missing, only renamed.

The fallback runs only AFTER every normal lookup failed, so a real
directory/file pair still wins (asserted), and a name with no such file still
fails with the include named.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    fails = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + detail) if detail else ""))
        if not ok:
            fails.append(label)

    with tempfile.TemporaryDirectory() as td:
        def w(rel, text):
            p = os.path.join(td, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "w", newline="\n") as fh:
                fh.write(text)

        def build(src, name):
            w(name + ".asm", src)
            out = os.path.join(td, name + ".omf")
            r = subprocess.run([ASM, os.path.join(td, name + ".asm"), "-o", out],
                               capture_output=True, text=True, cwd=td)
            data = open(out, "rb").read() if os.path.exists(out) else b""
            return r, data

        MAIN = "\tinclude '%s'\nMain\tproc\n\tdc.w Val\n\tendp\n"

        w("Vol_Disk", "Val\tequ $1234\n")
        r, d = build(MAIN % "Vol/Disk", "a")
        check("'Vol/Disk' resolves to the file `Vol_Disk`",
              r.returncode == 0 and b"\x34\x12" in d,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-80:]))

        w("My Vol_Disk", "Val\tequ $2345\n")
        r, d = build(MAIN % "My Vol/Disk", "b")
        check("a name with a space and '/' resolves the same way",
              r.returncode == 0 and b"\x45\x23" in d,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-80:]))

        # a real directory/file pair wins over the rename
        w("Dir/Real", "Val\tequ $4321\n")
        w("Dir_Real", "Val\tequ $9999\n")
        r, d = build(MAIN % "Dir/Real", "c")
        check("a real subdirectory file wins over the `_` rename",
              r.returncode == 0 and b"\x21\x43" in d and b"\x99\x99" not in d,
              "rc=%d" % r.returncode)

        # nothing matches: still an error naming the include
        r, d = build(MAIN % "Nope/Nothing", "d")
        check("no such file under either spelling still fails",
              r.returncode != 0 and "Nope" in (r.stdout + r.stderr),
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-80:]))

    print()
    if fails:
        print("FAIL: include_slash_rename - %d: %s" % (len(fails), fails))
        return 1
    print("PASS: include_slash_rename")
    return 0


if __name__ == "__main__":
    sys.exit(main())