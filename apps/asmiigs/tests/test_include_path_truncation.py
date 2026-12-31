#!/usr/bin/env python3
"""An include name or search path that does not fit is refused, never cut.

External audit 2026-12-17, ledger EXT-07.  filestack.c joined each search
directory and the include name with snprintf into a 1024-byte buffer and
opened whatever fit: a long -I directory plus the name was cut at byte 1023,
and the cut path could name a different file (a decoy is planted at exactly
that spot here).  The INCLUDE operand was also copied into a 256-byte buffer
and silently cut, and a cut that ended in a directory ("./") opened the
directory, read nothing, and the assembly "succeeded" without the include.

Cases:
  cut-join    -I <760-byte dir> + a 255-byte name whose 1023-byte prefix is
              <dir>/./././.../decoy.inc   -> must fail, decoy not assembled
  long-name   INCLUDE name of 300 bytes   -> must fail naming the limit
  dir-name    INCLUDE of a directory      -> must fail (Cannot include file)
  control     the same decoy named exactly -> assembles ($4321 emitted)
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
MAIN = "\tinclude '%s'\nMain\tproc\n\tdc.w Val\n\tendp\n"
DECOY = b"\x21\x43"


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("FAIL: ASMIIGS_BIN not set or missing")
        return 1
    fails = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            fails.append(label)

    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "src")
        os.makedirs(src)

        def build(name, inc, tag):
            path = os.path.join(src, tag + ".asm")
            with open(path, "w", newline="\n") as fh:
                fh.write(MAIN % name)
            out = os.path.join(td, tag + ".omf")
            cmd = [ASM, path, "-o", out]
            if inc:
                cmd[1:1] = ["-I", inc]
            r = subprocess.run(cmd, capture_output=True, text=True, cwd=src)
            data = open(out, "rb").read() if os.path.exists(out) else b""
            return r, data, (r.stdout + r.stderr)

        # A search directory long enough that dir + "/" + name passes 1023.
        inc = os.path.join(td, "a" * 250, "b" * 250, "c" * 250, "e" * 30)
        need = 1023 - (len(inc) + 1 + len("decoy.inc"))
        if need % 2:
            inc += "d"
            need -= 1
        os.makedirs(inc)
        with open(os.path.join(inc, "decoy.inc"), "w", newline="\n") as fh:
            fh.write("Val\tequ $4321\n")
        name = "./" * (need // 2) + "decoy.inc" + "Z" * 8
        if len(name) > 255:
            print("FAIL: fixture: the include name is %d bytes" % len(name))
            return 1

        # Windows: the ~800-byte search directory is past MAX_PATH, and the
        # CRT's fopen does not open such paths unless the executable is
        # longPathAware, so the control could not open the decoy there.  A
        # directory junction at a short path reaches the same directory; the
        # truncation cases keep the long spelling.  (Not the 8.3 short name:
        # GitHub's windows-latest runners have 8.3 name creation disabled, so
        # GetShortPathNameW returned the long path there.)
        control_inc = inc
        if os.name == "nt":
            import _winapi
            control_inc = os.path.join(td, "ctl")
            try:
                _winapi.CreateJunction(inc, control_inc)
            except OSError as e:
                print("FAIL: fixture: cannot create a junction to the long search directory: %s" % e)
                return 1
            if not os.path.isfile(os.path.join(control_inc, "decoy.inc")):
                print("FAIL: fixture: the junction does not reach the decoy")
                return 1
        r, d, out = build("decoy.inc", control_inc, "control")
        check("control: the decoy named exactly assembles",
              r.returncode == 0 and DECOY in d, "rc=%d %s" % (r.returncode, out.strip()[-120:]))

        r, d, out = build(name, inc, "cutjoin")
        check("cut-join: a search path cut at 1023 bytes is not opened",
              DECOY not in d, "rc=%d" % r.returncode)
        check("cut-join: the include fails", r.returncode != 0,
              "rc=%d %s" % (r.returncode, out.strip()[-160:]))
        check("cut-join: the diagnostic says the path is too long",
              "too long" in out, out.strip()[-200:])

        long_name = "L" * 300 + ".inc"
        r, d, out = build(long_name, inc, "longname")
        check("long-name: a 304-byte INCLUDE name fails", r.returncode != 0,
              "rc=%d" % r.returncode)
        check("long-name: the diagnostic names the 255-character limit",
              "255" in out and "too long" in out, out.strip()[-200:])

        os.makedirs(os.path.join(src, "adir"))
        r, d, out = build("adir", None, "dirname")
        check("dir-name: INCLUDE of a directory fails", r.returncode != 0,
              "rc=%d %s" % (r.returncode, out.strip()[-120:]))
        check("dir-name: reported as Cannot include file",
              "Cannot include file" in out, out.strip()[-160:])

        nested = os.path.join(td, "Tools", "Defs")
        os.makedirs(nested)
        with open(os.path.join(nested, "Vals.inc"), "w", newline="\n") as fh:
            fh.write("Val\tequ $4321\n")
        r, d, out = build("::tools:DEFS:vals.inc", None, "mixedcase")
        check("mixed-case parent directories in a classic path",
              r.returncode == 0 and DECOY in d, out.strip()[-150:])
        r, d, out = build("tools/defs/VALS.INC", td, "searchpath")
        check("mixed-case components under an absolute include root",
              r.returncode == 0 and DECOY in d, out.strip()[-150:])
        r, d, out = build("::Tools:defs", None, "folddir")
        check("case-folded directory is never accepted as an include",
              r.returncode != 0 and "Cannot include file" in out, out.strip()[-150:])

        if not os.path.exists(os.path.join(nested, "VALS.inc")):
            with open(os.path.join(nested, "VALS.inc"), "w", newline="\n") as fh:
                fh.write("Val\tequ $1122\n")
            r, d, out = build("::tools:defs:Vals.inc", None, "preferexact")
            check("exact leaf wins beneath a folded parent",
                  r.returncode == 0 and DECOY in d, out.strip()[-150:])
            r, d, out = build("::tools:defs:vals.inc", None, "ambiguous")
            check("ambiguous spelling does not depend on enumeration order",
                  r.returncode != 0 and "Cannot include file" in out, out.strip()[-150:])

        # A 300-byte name whose 255-byte prefix ends in "./": the old copy cut
        # it there, opened the directory and read nothing.
        cut_dir = "./" * 150 + "x.inc"
        r, d, out = build(cut_dir, None, "cutdir")
        check("cut-dir: a name cut to './' does not assemble silently",
              r.returncode != 0, "rc=%d %s" % (r.returncode, out.strip()[-120:]))

    print("test_include_path_truncation: %d failure(s)" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
