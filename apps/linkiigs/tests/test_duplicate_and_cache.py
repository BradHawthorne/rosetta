#!/usr/bin/env python3
"""Two linker defects that both end in a silently wrong object.

Ledger LNK-07 and LNK-09.

  * LNK-07.  A symbol defined by two objects was resolved first-wins with the
    warning gated behind `--verbose`, while `generate_output()` re-emitted one
    `$E6` per INPUT symbol and looked the value up BY NAME -- so the second
    object's symbol shipped with the first object's address.  Any relink against
    that output binds to the wrong address, non-deterministically by record
    order.

  * LNK-09.  `--load-file` strips the GLOBAL/ENTRY/EXPR records a final GS/OS
    load file must not carry, so it changes the output -- but it was not part of
    the incremental-cache signature.  `--incremental`, then `--incremental
    --load-file`, reported "up-to-date" and handed back the previous relinkable
    object, symbol records and all.

Both opt-outs are exercised too: a guard whose escape hatch does not work is not
a guard the caller can live with.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

A_SRC = """        LONGA ON
aseg    START
        EXPORT dup
dup     RTL
        END
"""

B_SRC = """        LONGA ON
bseg    START
        EXPORT dup
        NOP
        NOP
dup     RTL
        END
"""

MAIN_SRC = """        LONGA ON
main    START
        LDA >tbl
        RTL
tbl     DC I4'main'
        END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()
    for tool in (args.asmiigs, args.linkiigs, args.dumpiigs):
        if not Path(tool).exists():
            print("SKIP: %s not present" % tool)
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk0709_"))
    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    def run(cmd, env=None):
        run_env = dict(os.environ)
        if env:
            run_env.update(env)
        return subprocess.run(cmd, capture_output=True, text=True,
                              cwd=tmp, env=run_env)

    for name, src in (("a", A_SRC), ("b", B_SRC), ("main", MAIN_SRC)):
        (tmp / (name + ".s")).write_text(src)
        r = run([args.asmiigs, name + ".s", "-o", name + ".omf"])
        if r.returncode != 0:
            print("FAIL: %s.s did not assemble (rc=%d)" % (name, r.returncode))
            print((r.stdout + r.stderr)[-1200:])
            return 1

    print("LNK-07: a symbol defined by two objects")
    out = tmp / "dup.out"
    if out.exists():
        out.unlink()
    r = run([args.linkiigs, "a.omf", "b.omf", "-o", out.name])
    combined = r.stdout + r.stderr
    check("linking both definitions exits non-zero", r.returncode != 0,
          "rc=%d" % r.returncode)
    check("  ...and writes no output", not out.exists())
    check("  ...and names the symbol", "'dup'" in combined,
          combined.strip().splitlines()[:1])
    check("  ...and reports BOTH addresses",
          "defined twice" in combined and combined.count("$") >= 2,
          combined.strip().splitlines()[:1])
    r = run([args.linkiigs, "a.omf", "b.omf", "-o", "dup2.out"],
            env={"ROSETTA_LINK_ALLOW_DUPLICATE": "1"})
    check("  ...and the documented opt-in restores first-wins",
          r.returncode == 0 and (tmp / "dup2.out").exists(),
          "rc=%d" % r.returncode)
    r = run([args.linkiigs, "a.omf", "-o", "one.out"])
    check("  ...while one definition still links", r.returncode == 0,
          "rc=%d" % r.returncode)

    print("\nLNK-09: --load-file must invalidate the incremental cache")
    inc = tmp / "inc.out"
    r = run([args.linkiigs, "--verbose", "--incremental", "main.omf",
             "-o", inc.name])
    check("the first incremental link succeeds", r.returncode == 0,
          "rc=%d" % r.returncode)
    # Negative control: an UNCHANGED relink must report up-to-date, otherwise
    # the assertion below passes for the wrong reason (caching never engaged).
    # `--verbose` is required -- the up-to-date line is printed only under it.
    r = run([args.linkiigs, "--verbose", "--incremental", "main.omf",
             "-o", inc.name])
    check("  ...and an unchanged relink IS reported up-to-date",
          "up-to-date" in (r.stdout + r.stderr).lower(),
          (r.stdout + r.stderr).strip()[:80])
    r = run([args.linkiigs, "--verbose", "--incremental", "--load-file",
             "main.omf", "-o", inc.name])
    combined = r.stdout + r.stderr
    check("adding --load-file does NOT report up-to-date",
          "up-to-date" not in combined.lower(), combined.strip()[:90])
    check("  ...and the relink succeeds", r.returncode == 0,
          "rc=%d" % r.returncode)
    d = run([args.dumpiigs, inc.name])
    check("  ...and the load file carries no GLOBAL/ENTRY records",
          "GLOBAL" not in d.stdout and "ENTRY" not in d.stdout,
          [l for l in d.stdout.splitlines() if "GLOBAL" in l or "ENTRY" in l][:2])

    print()
    if failures:
        print("FAIL: linkiigs_duplicate_and_cache - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: linkiigs_duplicate_and_cache")
    return 0


if __name__ == "__main__":
    sys.exit(main())
