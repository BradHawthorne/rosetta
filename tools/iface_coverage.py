#!/usr/bin/env python3
"""iface_coverage.py -- report OWNED interface coverage per tool set.

The instrument for "own everything, retain full compatibility": turns interface
coverage into a number instead of an impression, per tool set and per consumer.

Not to be confused with stdlib/primitives/tools/cidar_coverage_audit.py, which
measures CIDAR primitive-distillation depth (KLOC per primitive) -- a different
axis entirely.

Reads the owned fact spine:
    data/toolsets.tsv   unit <-> tool set
    data/equates.tsv    constants per unit
    data/sigdb.tsv      calls per tool set
    data/structs.tsv    record layouts

and checks what each consumer actually has on disk:
    ASM     interfaces/owned/orca/{E16,M16}.<unit>
    C       apps/cciigs/include/iigs/equates/<unit>.h
    Pascal  apps/pciigs/include/iigs/<unit>.p

Exit status is 0 always unless --gate is passed, in which case a unit that has
facts but no emitted interface for some consumer fails the build.

Usage:
  python tools/iface_coverage.py
  python tools/iface_coverage.py --gate
"""
import os, sys, collections

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
D = lambda *p: os.path.join(ROOT, *p)


def tsv(path, skip_header=None):
    out = []
    if not os.path.exists(path):
        return out
    for line in open(path, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        p = line.rstrip("\n").split("\t")
        if skip_header and p[0] == skip_header:
            continue
        out.append(p)
    return out


def main():
    gate = "--gate" in sys.argv
    units = {p[0]: p[1] for p in tsv(D("data", "toolsets.tsv"), "unit") if len(p) >= 2}
    equ = collections.Counter(p[0] for p in tsv(D("data", "equates.tsv")) if len(p) >= 3)
    calls = collections.Counter()
    gsos = 0
    for p in tsv(D("data", "sigdb.tsv"), "kind"):
        if len(p) < 4:
            continue
        if p[0] == "GSOS":
            gsos += 1
        elif p[1].startswith("0x"):
            calls[p[1].lower()] += 1
    structs = len({p[0] for p in tsv(D("data", "structs.tsv"), "struct")})

    rows, missing = [], []
    for unit in sorted(units):
        ts = units[unit]
        ne = equ.get(unit, 0)
        nc = calls.get(ts.lower(), 0) + (gsos if unit == "GSOS" else 0)
        # A unit with constants gets E16; a unit with calls gets M16.  Either
        # is a present ASM interface -- requiring both would wrongly flag
        # constants-only or calls-only units.
        e16 = os.path.exists(D("interfaces", "owned", "orca", f"E16.{unit}"))
        m16 = os.path.exists(D("interfaces", "owned", "orca", f"M16.{unit}"))
        asm = (e16 or not ne) and (m16 or not nc)
        c = os.path.exists(D("apps", "cciigs", "include", "iigs", "equates",
                             f"{unit.lower()}.h"))
        pas = os.path.exists(D("apps", "pciigs", "include", "iigs", f"{unit}.p"))
        rows.append((unit, ts, ne, nc, asm, c, pas))
        # C constants live in equates/<unit>.h only when the unit HAS constants;
        # its calls are always declared in the shared tbox.h.
        c_ok = c or not ne
        if (ne or nc) and not (asm and c_ok and pas):
            missing.append((unit, asm, c_ok, pas))

    tick = lambda b: "  ok " if b else "  -- "
    print(f"{'unit':<16}{'set':>5}{'equ':>6}{'calls':>7}{'ASM':>6}{'C':>6}{'Pascal':>8}")
    print("-" * 54)
    for unit, ts, ne, nc, a, c, p in rows:
        print(f"{unit:<16}{ts:>5}{ne:>6}{nc:>7}{tick(a):>6}{tick(c):>6}{tick(p):>8}")

    na = sum(1 for r in rows if r[4])
    ncv = sum(1 for r in rows if r[5])
    np_ = sum(1 for r in rows if r[6])
    tot = len(rows)
    print("-" * 54)
    print(f"{'TOTAL':<16}{tot:>5}{sum(r[2] for r in rows):>6}{sum(r[3] for r in rows):>7}"
          f"{na:>6}{ncv:>6}{np_:>8}")
    print()
    print(f"units in spine     : {tot}")
    print(f"ASM  (E16/M16)     : {na}/{tot}  ({100*na//tot if tot else 0}%)")
    print(f"C    (equates/*.h) : {ncv}/{tot}  ({100*ncv//tot if tot else 0}%)")
    print(f"Pascal (*.p)       : {np_}/{tot}  ({100*np_//tot if tot else 0}%)")
    print(f"record layouts     : {structs} structs (shared, not per-unit)")

    if missing:
        print(f"\nunits with facts but incomplete emission: {len(missing)}")
        for unit, a, c, p in missing:
            gaps = [n for n, v in (("ASM", a), ("C", c), ("Pascal", p)) if not v]
            print(f"  {unit:<16} missing: {', '.join(gaps)}")
    else:
        print("\nevery unit with facts is emitted for all three consumers.")

    if gate and missing:
        print("\nGATE FAIL: incomplete interface emission")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
