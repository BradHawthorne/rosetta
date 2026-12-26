#!/usr/bin/env python3
"""#include <name> falls back to the including file's directory (A4d of the 2026-10-26 blocker register).

ORCA/C treats `#include <name>` and `#include "name"` alike; the GS/OS Logon CDEV includes its own project
headers with angle brackets (`#include <resmgr.h>` for a RESMGR.H that sits beside the source), and cciigs said
"cannot find include file".  The fallback comes LAST: a header found on the -I path still wins, so the
project's own 1988 TYPES.H does not shadow ORCACDefs/types.h.

usage: test_include_angle_fallback.py --cc PATH
"""
import os
import subprocess
import sys
import tempfile


def main():
    cc = sys.argv[sys.argv.index("--cc") + 1]
    bad = 0

    def check(ok, what, extra=""):
        nonlocal bad
        print(f"{'PASS' if ok else 'FAIL'} {what}")
        if not ok:
            bad += 1
            if extra:
                print(extra)

    with tempfile.TemporaryDirectory(prefix="angle_") as tmp:
        proj = os.path.join(tmp, "proj")
        sysd = os.path.join(tmp, "sys")
        os.makedirs(proj)
        os.makedirs(sysd)
        open(os.path.join(proj, "only_local.h"), "w").write("int from_local;\n")
        open(os.path.join(proj, "both.h"), "w").write("int from_local_both;\n")
        open(os.path.join(sysd, "both.h"), "w").write("int from_system_both;\n")
        open(os.path.join(proj, "t.c"), "w").write(
            "#include <only_local.h>\n#include <both.h>\nint use(void) { return from_local + from_system_both; }\n")
        r = subprocess.run([cc, "-S", "-I" + sysd, os.path.join(proj, "t.c"), "-o", os.path.join(tmp, "t.s")],
                           capture_output=True, text=True)
        check(r.returncode == 0 and "error" not in r.stderr,
              "<only_local.h> is found beside the includer; <both.h> comes from -I first", r.stderr)
        # a header nobody has is still an error
        open(os.path.join(proj, "u.c"), "w").write("#include <nowhere.h>\n")
        r = subprocess.run([cc, "-S", os.path.join(proj, "u.c"), "-o", os.path.join(tmp, "u.s")],
                           capture_output=True, text=True)
        check(r.returncode != 0 and "cannot find include file 'nowhere.h'" in r.stderr, "a missing header is still an error", r.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
