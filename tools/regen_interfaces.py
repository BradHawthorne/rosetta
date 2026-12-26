#!/usr/bin/env python3
# regen_interfaces.py -- regenerate every owned ORCA interface from the fact spine.
#
# Reads data/toolsets.tsv (unit -> tool set) and drives gen_orca_iface.py for
# each unit that has equates in data/equates.tsv.  Output is byte-deterministic,
# so a regen diff is reviewable and an unchanged spine produces no diff at all.
#
# Units whose toolset is 0x00 have no $E10000 tool-frame dispatch; they get an
# E16 equate file and no M16 macro file (gen_orca_iface.py already skips macro
# emission when a toolset has no calls in sigdb.tsv).
#
# Usage:
#   python tools/regen_interfaces.py            # regenerate in place
#   python tools/regen_interfaces.py --dry-run  # report what would change

import os, sys, subprocess, collections

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TOOLSETS = os.path.join(ROOT, "data", "toolsets.tsv")
EQU = os.path.join(ROOT, "data", "equates.tsv")
OUT = os.path.join(ROOT, "interfaces", "owned", "orca")
GEN = os.path.join(HERE, "gen_orca_iface.py")


def load_toolsets():
    rows = []
    with open(TOOLSETS, encoding="utf-8") as f:
        for line in f:
            s = line.rstrip("\n")
            if s.startswith("#") or not s.strip():
                continue
            p = s.split("\t")
            if len(p) < 2 or p[0] == "unit":
                continue
            rows.append((p[0], p[1]))
    return rows


def units_with_equates():
    seen = set()
    with open(EQU, encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            p = line.split("\t")
            if len(p) > 1:
                seen.add(p[0])
    return seen


def toolsets_with_calls():
    """Tool sets that have at least one call in sigdb.

    A unit with calls but NO constants still needs its M16 macro file. Keying
    regeneration off equates alone silently skipped such units -- Scheduler
    (0 equates, 8 calls) got no ASM interface at all.
    """
    seen = set()
    path = os.path.join(ROOT, "data", "sigdb.tsv")
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            p = line.rstrip("\n").split("\t")
            if len(p) > 1 and p[1].startswith("0x"):
                seen.add(p[1].lower())
    return seen


def main():
    dry = "--dry-run" in sys.argv
    have = units_with_equates()
    have_calls = toolsets_with_calls()
    rows = load_toolsets()

    before = {n: open(os.path.join(OUT, n), "rb").read()
              for n in (os.listdir(OUT) if os.path.isdir(OUT) else [])}

    done, skipped = 0, []
    for unit, ts in rows:
        if unit not in have and ts.lower() not in have_calls:
            skipped.append(unit)
            continue
        r = subprocess.run([sys.executable, GEN, unit, ts, OUT],
                           capture_output=True, text=True)
        if r.returncode != 0:
            print(f"  FAIL {unit}: {r.stderr.strip()}")
            continue
        done += 1

    after = {n: open(os.path.join(OUT, n), "rb").read() for n in os.listdir(OUT)}
    added = sorted(set(after) - set(before))
    changed = sorted(n for n in set(after) & set(before) if after[n] != before[n])
    same = sorted(n for n in set(after) & set(before) if after[n] == before[n])

    print(f"units generated : {done}")
    if skipped:
        print(f"units skipped   : {len(skipped)} (no equates) -> {', '.join(skipped)}")
    print(f"files added     : {len(added)}")
    print(f"files changed   : {len(changed)}")
    print(f"files identical : {len(same)}")
    if added:
        print("\nadded:")
        for n in added:
            print(f"  + {n}")
    if changed:
        print("\nchanged:")
        for n in changed:
            print(f"  ~ {n}")

    if dry:
        for n, b in before.items():
            with open(os.path.join(OUT, n), "wb") as f:
                f.write(b)
        for n in added:
            os.remove(os.path.join(OUT, n))
        print("\n(dry run -- output restored)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
