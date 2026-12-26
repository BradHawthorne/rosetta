#!/usr/bin/env python3
"""Build the ORCA/MPW Pascal interface units to .sym, in dependency order.  Ledger P-iface.

apps/pciigs/include/orca/*.p (tools/gen_orca_p.py) are the MPW-named interface units GS/OS's
Pascal sources `USES` (Types, QuickDraw, Controls ...).  pciigs resolves `uses X` through
X.sym, so the units are compiled once, at build time, into OUT; pciigs searches OUT after
its -I paths (PCIIGS_SYSTEM_UNIT_DIR, apps/pciigs/CMakeLists.txt).  Each unit is compiled
after the units its own `Uses` line names.  A unit that does not compile stops the build,
naming it.

Usage: build_orca_units.py --pciigs PCIIGS --src apps/pciigs/include/orca --out DIR
"""
import argparse
import os
import re
import subprocess
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pciigs", required=True)
    ap.add_argument("--src", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    deps = {}
    for f in sorted(os.listdir(a.src)):
        if not f.endswith(".p"):
            continue
        text = open(os.path.join(a.src, f), encoding="utf-8").read()
        m = re.search(r"^Uses\s+([^;]*);", text, re.M | re.I)
        deps[f[:-2]] = [u.strip() for u in m.group(1).split(",")] if m else []
    done, order = set(), []

    def visit(u, path=()):
        if u in done:
            return
        if u in path:
            sys.exit(f"build_orca_units: unit cycle {' -> '.join(path + (u,))}")
        for d in deps.get(u, []):
            if d not in deps:
                sys.exit(f"build_orca_units: {u} uses {d}, which is not in {a.src}")
            visit(d, path + (u,))
        done.add(u)
        order.append(u)

    for u in sorted(deps):
        visit(u)
    for u in order:
        r = subprocess.run([a.pciigs, "-I", a.out, "-o", os.path.join(a.out, u + ".s"),
                            os.path.join(a.src, u + ".p")], capture_output=True, text=True)
        if r.returncode != 0 or not os.path.isfile(os.path.join(a.out, u + ".sym")):
            sys.stderr.write(r.stdout + r.stderr)
            sys.exit(f"build_orca_units: unit {u} does not compile")
    print(f"build_orca_units: {len(order)} units -> {a.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
