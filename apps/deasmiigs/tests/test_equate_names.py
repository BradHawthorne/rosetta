#!/usr/bin/env python3
"""Equate names are clean at source, and the generator has no repair map.

Ledger DSM-13 and BLD-02.

41 symbol names in `luma_equates.c` and `prodos8.c` carried an "ESSION"
substitution -- `RNDL` as `RESSION`, `TXTTAB` as `REMESSION`, `AN0OFF` as
`ANESSION0`, `IRQSAVLO` as `IRESSION` next to a correctly-spelled `IRQSAVHI`.

The interesting part is not the corruption; it is where it was patched.
`scripts/generate_equates.py` carried a hand-written 47-entry `NAME_CORRECTIONS`
map applied at *generation* time.  So the shipped `.equ` files looked mostly
right while **deasmiigs itself emitted the corruption at runtime** -- it reads the
C tables directly.  A repair downstream of a defect fixes exactly one consumer
and hides the defect from the only place anyone looks.

It did not even fix that one consumer completely: the map covered 23 of the 41,
and `SESSION EQU $00E117` reached `stdlib/include/iigs.equ`.  (That one turned
out to be correct -- GS/OS session flags -- which is why this test names it as
the single permitted exception rather than banning the substring outright.)

**BLD-02** is the reason this went unnoticed for so long: the generator resolved
its inputs against a pre-`apps/` path and exited 1 on its first file lookup, so
it had never been run since that move.  Regenerating corrected 28 missing
Applesoft entries, one wrong symbol name (`FONE` -> `SNGFLT`) and five wrong ROM
addresses (`RND`, `COS`, `SIN`, `TAN`, `ATN`, each shifted).

This test therefore asserts three separable things: the sources are clean, the
generator runs, and its output matches what is checked in.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(os.environ.get("ROSETTA_ROOT", Path(__file__).resolve().parents[3]))

SOURCES = [
    ROOT / "apps" / "deasmiigs" / "src" / "luma_equates.c",
    ROOT / "apps" / "deasmiigs" / "src" / "prodos8.c",
]
GENERATOR = ROOT / "scripts" / "generate_equates.py"
SHIPPED = ROOT / "stdlib" / "include"
EQU_FILES = ["apple2.equ", "apple2rom.equ", "prodos.equ", "iigs.equ"]

# The one legitimate name containing the substring: GS/OS session flags.
# Named explicitly so that a re-corrupted `SESSION`-shaped name elsewhere still
# fails, rather than being waved through by a blanket exemption.
ALLOWED = {(0x00E117, "SESSION")}

# A sample of repaired names that must be present, spread across every table the
# corruption touched, so a partial revert is caught.
MUST_HAVE = {
    "luma_equates.c": ["RNDL", "TXTTAB", "AN0OFF", "MOUXLO", "STATEREG",
                       "IOUDIS", "IRQSAVLO", "DEVLST", "BASICWARM", "NMIHND"],
    "prodos8.c": ["GBASL", "SPNT", "DSTTBL", "NEGOP", "CLEAR"],
}


def main() -> int:
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    # ---- 1. the C sources carry no corrupted name ------------------------
    for path in SOURCES:
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError as exc:
            check("%s is readable" % path.name, False, exc)
            continue
        bad = []
        for m in re.finditer(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*"([^"]*ESSION[^"]*)"', text):
            key = (int(m.group(1), 16), m.group(2))
            if key not in ALLOWED:
                bad.append("$%06X %s" % key)
        check("%s has no corrupted name" % path.name, not bad, bad[:6])
        for name in MUST_HAVE[path.name]:
            check("  %s defines %s" % (path.name, name),
                  ('"%s"' % name) in text)

    # ---- 1b. no name is defined at two addresses -------------------------
    # Ledger DSM-14.  42 names differed between the two tables and 32 named two
    # different addresses.  `apple2rom.equ` is generated from prodos8.c ONLY, so
    # for the Monitor range that table silently won every collision -- and it was
    # the wrong half for `COUT`, `COUT1`, `PRBYTE`, `PRHEX` and `RDKEY`.  A
    # hand-written `JSR COUT` therefore assembled to $FDAD.  This is a defect that
    # reaches USER source, not just recovered source, which is why the property
    # asserted here is the strong one: one name, one address, tree-wide.
    def table(path, cat):
        text = path.read_text(encoding="utf-8", errors="replace")
        seen, dup = {}, []
        rx = r'\{(0x[0-9A-Fa-f]+)\s*,\s*"([^"]+)"\s*,\s*"[^"]*"\s*,\s*(%s_\w+)' % cat
        for m in re.finditer(rx, text):
            nm, a = m.group(2), int(m.group(1), 16)
            if nm in seen and seen[nm] != a:
                dup.append('%s $%06X/$%06X' % (nm, seen[nm], a))
            seen.setdefault(nm, a)
        return seen, dup

    luma, luma_dup = table(SOURCES[0], 'EQ_CAT')
    pro, pro_dup = table(SOURCES[1], 'ROM_CAT')
    check('luma_equates.c defines each name once', not luma_dup, luma_dup[:4])
    check('prodos8.c defines each name once', not pro_dup, pro_dup[:4])
    cross = [n for n in sorted(set(luma) & set(pro))
             if (luma[n] & 0xFFFF) != (pro[n] & 0xFFFF)]
    check('the two tables never disagree about a name', not cross, cross[:6])
    check('  ...and the check is not vacuous', len(set(luma) & set(pro)) >= 8,
          '%d shared names' % len(set(luma) & set(pro)))

    # The five values this ledger row names, plus the two the owned Apple source
    # under docs/api/gsos/ independently contradicted.
    CANONICAL = {'COUT': 0xFDED, 'COUT1': 0xFDF0, 'PRBYTE': 0xFDDA,
                 'PRHEX': 0xFDE3, 'RDKEY': 0xFD0C, 'BELL1': 0xFBDD,
                 'CLREOL': 0xFC9C, 'COUTZ': 0xFDF6, 'OUTPORT': 0xFE95}
    rom = SHIPPED / 'apple2rom.equ'
    shipped = rom.read_text(encoding='utf-8', errors='replace') if rom.exists() else ''
    for nm, want in sorted(CANONICAL.items()):
        m = re.search(r'^%s\s+EQU \$([0-9A-F]{4})' % nm, shipped, re.M)
        got = int(m.group(1), 16) if m else None
        check('apple2rom.equ: %-8s = $%04X' % (nm, want), got == want,
              'got %s' % (('$%04X' % got) if got is not None else 'absent'))

    # ---- 2. the generator has no repair map ------------------------------
    try:
        gen = GENERATOR.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        check("the generator is readable", False, exc)
        gen = ""
    check("the generator has no NAME_CORRECTIONS map",
          "NAME_CORRECTIONS = {" not in gen)
    check("the generator has no DESC_CORRECTIONS map",
          "DESC_CORRECTIONS = {" not in gen)

    # ---- 3. the generator runs, and its output matches what is shipped ----
    with tempfile.TemporaryDirectory() as td:
        r = subprocess.run([sys.executable, str(GENERATOR), "--output-dir", td],
                           capture_output=True, text=True, timeout=180,
                           cwd=str(ROOT))
        # BLD-02: this exited 1 on its first file lookup, so a green suite said
        # nothing about whether the shipped equates matched their source.
        check("the generator runs", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[-200:]))
        if r.returncode == 0:
            for name in EQU_FILES:
                fresh = Path(td) / name
                ship = SHIPPED / name
                if not fresh.exists() or not ship.exists():
                    check("%s exists in both places" % name, False)
                    continue
                a = fresh.read_text(encoding="utf-8", errors="replace")
                b = ship.read_text(encoding="utf-8", errors="replace")
                # Compare content, not line endings: .gitattributes normalises.
                check("%s matches its source" % name,
                      a.replace("\r\n", "\n") == b.replace("\r\n", "\n"),
                      "regenerating changes it")
                check("  ...and carries no corrupted name",
                      not re.search(r"^(?!SESSION\b)\w*ESSION\w*\s+EQU", b,
                                    re.M))

    print()
    if failures:
        print("FAIL: equate_names - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: equate_names - sources are clean and the equates are in sync")
    return 0


if __name__ == "__main__":
    sys.exit(main())
