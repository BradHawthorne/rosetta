#!/usr/bin/env python3
"""A corrupt object must not link, and a failed write must not report success.

Ledger LNK-10, both halves.

  * A CONST record whose length overruns the body set `parse_ok = false` with no
    message.  The `!parse_ok` fallback then freed the segment data, zeroed the
    relocation, interseg and symbol counts, and memcpy'd the raw record stream
    in as segment data.  Corrupting one length byte gave rc=0, an output with
    every relocation gone, and zero stderr.

  * Every `fwrite` in `liblink_omf_file_write()` was unchecked and so was the
    `fclose`.  Worse, the function returns `bool` while linkiigs tested
    `write_result < 0` -- so `false` (0) never tripped it.  A failed write
    reported success.  `ROSETTA_LINK_WRITE_FAIL_AT=<n>` is a default-off seam
    that fails the n-th write, because a real short write is not portably
    reproducible.

Each refusal is asserted alongside its valid neighbour, so neither guard can be
satisfied by rejecting everything.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = """        LONGA ON
main    START
        LDA >tbl
        RTL
tbl     DC I4'main'
        DC I4'tbl'
        END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    for tool in (args.asmiigs, args.linkiigs):
        if not Path(tool).exists():
            print("SKIP: %s not present" % tool)
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk10_"))
    (tmp / "m.s").write_text(SRC)
    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    def link(obj, out, env=None):
        run_env = dict(os.environ)
        if env:
            run_env.update(env)
        target = tmp / out
        if target.exists():
            target.unlink()
        r = subprocess.run([args.linkiigs, obj, "-o", out],
                           capture_output=True, text=True, cwd=tmp, env=run_env)
        return r, target

    r = subprocess.run([args.asmiigs, "m.s", "-o", "m.omf"],
                       capture_output=True, text=True, cwd=tmp)
    if r.returncode != 0 or not (tmp / "m.omf").exists():
        print("FAIL: fixture did not assemble (rc=%d)" % r.returncode)
        return 1
    obj = bytearray((tmp / "m.omf").read_bytes())

    r, good = link("m.omf", "good.out")
    check("the untouched object links", r.returncode == 0 and good.exists(),
          "rc=%d" % r.returncode)

    # --- half 1: a CONST length that overruns the segment body ---------------
    # Locate the cRELOC and step back to the CONST count byte that precedes it.
    i = obj.find(bytes([0xF5, 0x03, 0x00]))
    c = i - 14 if i >= 14 else -1
    if c < 0 or not (0x01 <= obj[c] <= 0xDF):
        print("FAIL: fixture has no short CONST record to corrupt")
        return 1
    obj[c] = 0x7F                       # claim 127 bytes in a 13-byte body
    (tmp / "bad.omf").write_bytes(bytes(obj))

    r, bad = link("bad.omf", "bad.out")
    out = r.stdout + r.stderr
    check("a CONST overrun exits non-zero", r.returncode != 0,
          "rc=%d" % r.returncode)
    check("  ...and writes no output", not bad.exists())
    check("  ...and liblink says where parsing stopped",
          "record parsing stopped at byte" in out,
          out.strip().splitlines()[:1])
    check("  ...and names what the fallback discarded",
          "discarding" in out and "reloc" in out)
    r, be = link("bad.omf", "be.out",
                 env={"ROSETTA_LINK_BEST_EFFORT": "1"})
    check("  ...and the documented opt-in still salvages it",
          r.returncode == 0 and be.exists(), "rc=%d" % r.returncode)

    # --- half 2: a failed write must not report success ----------------------
    for n in (0, 2, 4):
        r, w = link("m.omf", "w.out",
                    env={"ROSETTA_LINK_WRITE_FAIL_AT": str(n)})
        out = r.stdout + r.stderr
        check("a write failing at op %d exits non-zero" % n, r.returncode != 0,
              "rc=%d" % r.returncode)
        check("  ...leaves no truncated object behind", not w.exists())
        check("  ...and is reported", "Cannot write output file" in out,
              out.strip().splitlines()[-1:])

    print()
    if failures:
        print("FAIL: linkiigs_degraded_parse - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: linkiigs_degraded_parse - corrupt input and failed writes are loud")
    return 0


if __name__ == "__main__":
    sys.exit(main())
