#!/usr/bin/env python3
"""A type cast of a variable is a variable reference.

First-principles unit 4b (P2).  ORCA/APW/TML Pascal: `T(v)` where v is a variable
reinterprets v's storage as a T.  It can be read, selected from (`T(v).f`), indexed
(`T(v)[i]`), assigned to and passed by VAR -- the only way
`OptionListBuf(optionList^).theData.typeCreatorStr` can be written.  pciigs only
knew the cast as a value conversion, so every designator built on it failed with
"expression is not assignable".

The oracle is the compiler itself, with no new model: a cast of storage must
generate exactly the code the same expression generates when the variable is
DECLARED with the target type.  Each pair below is compiled twice and the
instruction streams must be identical (only the `DS` size of the cast variable
differs).  A cast of a non-variable expression remains a value conversion and is
refused as a variable reference.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")
failures = 0


def check(name, ok, detail=""):
    global failures
    print("  %s  %s  %s" % ("PASS" if ok else "FAIL", name, "" if ok else detail))
    if not ok:
        failures += 1


def compile_(td, name, src):
    p = os.path.join(td, name + ".pas")
    with open(p, "w", newline="\n") as fh:
        fh.write(src)
    out = os.path.join(td, name + ".s")
    r = subprocess.run([PC, p, "-o", out], capture_output=True, text=True)
    return r, (open(out).read() if os.path.exists(out) else "")


def code(asm):
    # Storage declarations differ by construction (the cast variable is the
    # source type); the instruction stream must not.
    return [l.rstrip() for l in asm.splitlines() if not re.match(r"\s*\S+\s+DS\s", l)]


# (name, declarations, statements)  -- `{V}` is the variable under test, declared
# as `integer` (or the smaller type) in the cast form and as the target type in
# the oracle form; `{E}` is the expression: `T(v)` vs `v`.
PAIRS = {
    "record field read":
        ("type Rec = record a, b, c: integer end;", "Rec", "integer",
         "x := {E}.b"),
    "record field write":
        ("type Rec = record a, b, c: integer end;", "Rec", "integer",
         "{E}.c := 7"),
    "whole record to record":
        ("type Rec = record a, b, c: integer end;", "Rec", "integer",
         "h := {E}"),
    "array element read":
        ("type Rec = record a, b, c: integer end; Arr = array[1..4] of integer;",
         "Arr", "integer", "x := {E}[3]"),
    "array element write":
        ("type Rec = record a, b, c: integer end; Arr = array[1..4] of integer;",
         "Arr", "integer", "{E}[2] := x"),
    "nested record field":
        ("type Inr = record s: integer; t: longint end; Rec = record a: integer; i: Inr end;",
         "Rec", "integer", "{E}.i.t := 1"),
    "cast of a cast":
        ("type Rec = record a, b, c: integer end; Mid = record m, n: integer end;",
         "Rec", "integer", "x := Rec(Mid({V})).b"),
}


def pair(td, name, decls, target, src_t, stmt):
    base = ("program P;\n%s\nvar {V}: {T}; h: Rec; x: integer;\n"
            "procedure Pr(var q: {T});\nbegin\n%s\nend;\n"
            "begin\n%s;\n Pr({V});\nend.\n")
    h_decl = decls if "Rec" in decls else decls + " Rec = record a, b, c: integer end;"
    results = []
    for form in ("cast", "oracle"):
        v = "g"
        # cast form: variable is src_t, expression is Target(v);
        # oracle form: variable is the target type, expression is v.
        t_decl = src_t if form == "cast" else target
        e = ("%s(%s)" % (target, v)) if form == "cast" else v
        qe = ("%s(q)" % target) if form == "cast" else "q"
        body = stmt.replace("{E}", e)
        if "Rec(Mid(" in body:
            body = (("x := Rec(Mid(g)).b") if form == "cast" else "x := g.b")
        pbody = stmt.replace("{E}", qe)
        if "Rec(Mid(" in pbody:
            pbody = (("x := Rec(Mid(q)).b") if form == "cast" else "x := q.b")
        src = (base % (h_decl, pbody, body)).replace("{V}", v).replace("{T}", t_decl)
        results.append(compile_(td, "%s_%s" % (re.sub(r"\W", "_", name), form), src))
    return results


def main():
    if not PC or not os.path.exists(PC):
        print("SKIP: PCIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        # The repro from Teach/uImport: `if Buf(q).theData.s <> 'WORDMACA'`.
        r, _ = compile_(td, "repro",
            "unit UC;\ninterface\ntype B8 = packed array[1..8] of char; "
            "Inner = record s: B8 end; Buf = record theData: Inner end;\n"
            "procedure Baz(var q: integer);\nimplementation\n"
            "procedure Baz(var q: integer);\nvar a: integer;\nbegin\n"
            "if Buf(q).theData.s <> 'WORDMACA' then a := 1;\nend;\nend.\n")
        check("uImport shape compiles", r.returncode == 0, (r.stdout + r.stderr)[-200:])

        for name, (decls, target, src_t, stmt) in PAIRS.items():
            (rc, ac), (ro, ao) = pair(td, name, decls, target, src_t, stmt)
            ok = rc.returncode == 0 and ro.returncode == 0
            check("compiles: " + name, ok, ((rc.stdout + rc.stderr) + (ro.stdout + ro.stderr))[-300:])
            if ok:
                cc, oc = code(ac), code(ao)
                diff = [l for l in cc if l not in oc][:3] + [l for l in oc if l not in cc][:3]
                check("same code as declared-type oracle: " + name, cc == oc and len(cc) > 20,
                      "\n".join(diff))

        # A cast of a non-variable is a value conversion, not storage.
        for label, expr in (("arithmetic", "Rec(1 + 2).b"), ("function result", "Rec(F).b")):
            r, _ = compile_(td, "neg",
                "program P;\ntype Rec = record a, b, c: integer end;\nvar x: integer;\n"
                "function F: integer;\nbegin\nF := 1;\nend;\nbegin\nx := %s;\nend.\n" % expr)
            out = r.stdout + r.stderr
            check("refused: cast of %s as a designator" % label,
                  r.returncode != 0 and "not a variable reference" in out, out.strip()[-200:])
    print()
    if failures:
        print("FAIL: typecast_lvalue - %d assertion(s)" % failures)
        return 1
    print("PASS: typecast_lvalue")
    return 0


if __name__ == "__main__":
    sys.exit(main())
