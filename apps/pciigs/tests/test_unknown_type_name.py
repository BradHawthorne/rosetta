#!/usr/bin/env python3
"""An unknown type name is an error, not a silent `integer`.  Ledger PC-18.

`parse_type`'s final fallback, reached when an identifier resolved to nothing
usable as a type, returned `pc_type_integer()` **without an error**.  So

        type Rec = record x, y, z : integer end;
        var r : R;            { legal shadow, or a typo -- same outcome }

compiled `r` as a 2-byte integer.  Every field access on it then read whatever
followed in the frame, and the program exited 0 with a wrong value.  A typo in
a type name did exactly the same thing.

This was found while writing PC-10's fixtures: my own test program hit it, and
for a while I read the wrong answer as a code-generation defect rather than as
the compiler having quietly accepted a declaration it did not understand.

Both directions are asserted.  Making an unknown name an error is trivially
satisfiable by refusing every name that needs any lookup at all -- a forward
pointer target, a type used earlier in its own `type` block, a type imported
from a unit -- so those three legal programs must still compile.  Without that
half, the fix could be a regression wearing a passing test.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")

REC = "type Rec = record x, y, z : integer end;"

# name -> (source, identifier the diagnostic must name)
BAD = {
    # A plain typo.  Was: a 2-byte integer named `p`.
    "typo": ("program t;\n" + REC + "\nvar p : Poitn;\n"
             "begin p.x := 1 end.\n", "Poitn"),
    # The shadow that found this: a variable of the same name is in scope, and
    # Pascal identifiers are case-insensitive, so `R` is the variable.
    "shadow": ("program t;\n" + REC + "\nvar R : integer;\n"
               "    r2 : R;\nbegin r2.x := 1 end.\n", "R"),
    # A name that exists only as a routine.
    "routine": ("program t;\nfunction f : integer; begin f := 1 end;\n"
                "var v : f;\nbegin v := 1 end.\n", "f"),
}

# Legal programs that must keep compiling.  Each needs a lookup that does not
# resolve immediately, which is what a careless fix would reject.
GOOD = {
    # ISO 7185 6.4.4: a pointer's target may be declared later.
    "forward_pointer":
        "program t;\ntype Link = ^Node;\n"
        "     Node = record v : integer; next : Link end;\n"
        "var p : Link; n : integer;\n"
        "begin new(p); p^.v := 5; p^.next := nil; n := p^.v end.\n",
    # A type used by a later declaration in the same `type` block.
    "same_block":
        "program t;\ntype Inner = record a : integer end;\n"
        "     Outer = record i : Inner end;\n"
        "var o : Outer; n : integer;\n"
        "begin o.i.a := 4; n := o.i.a end.\n",
    # A type that arrives from a unit's `.sym`.
    "unit_import": None,   # handled separately: needs two compilations
}

UNIT_SRC = ("unit U;\ninterface\ntype Pt = record x, y : integer end;\n"
            "implementation\nend.\n")
UNIT_USER = ("program t;\nuses U;\nvar q : Pt; n : integer;\n"
             "begin q.x := 9; n := q.x end.\n")


def main() -> int:
    if not PC or not os.path.exists(PC):
        print("SKIP: PCIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def run(stem, src, cwd=None):
            p = os.path.join(cwd or td, stem + ".pas")
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(src)
            return subprocess.run([PC, p, "-o",
                                   os.path.join(cwd or td, stem + ".s")],
                                  capture_output=True, text=True, timeout=120,
                                  cwd=cwd or td)

        for name, (src, ident) in BAD.items():
            r = run(name, src)
            out = (r.stdout + r.stderr)
            check("%s: refused" % name, r.returncode != 0,
                  "rc=%d %s" % (r.returncode, out.strip()[:100]))
            check("  ...naming '%s'" % ident, ident in out, out.strip()[:100])

        for name, src in GOOD.items():
            if src is None:
                continue
            r = run(name, src)
            check("%s: still compiles" % name, r.returncode == 0,
                  "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:100]))

        # The unit import needs the unit compiled first; pciigs finds `U.sym`
        # by the unit's name, so the unit source is named for it.
        ud = os.path.join(td, "u")
        os.makedirs(ud, exist_ok=True)
        ru = run("U", UNIT_SRC, cwd=ud)
        check("unit_import: the unit compiles", ru.returncode == 0,
              (ru.stdout + ru.stderr).strip()[:100])
        rv = run("main", UNIT_USER, cwd=ud)
        check("unit_import: `uses` sees its type", rv.returncode == 0,
              "rc=%d %s" % (rv.returncode, (rv.stdout + rv.stderr).strip()[:100]))

    print()
    if failures:
        print("FAIL: pciigs_unknown_type_name - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: pciigs_unknown_type_name - unknown type names are refused, "
          "legal forward/imported ones are not")
    return 0


if __name__ == "__main__":
    sys.exit(main())
