#!/usr/bin/env python3
"""A global named like the program must not alias the program body.

ISO 7185 6.10: the program-heading identifier has no significance inside the
program, so `program t; var t : string[80];` is legal.  pciigs emitted the
program body as `t PROC` (so a custom wrapper can call it by name) AND the
global as `t DS 80`.  asmiigs warned MULTIDEF and kept the FIRST definition,
so the variable `t` resolved to the address of the program's own code: every
store to it overwrote executed instructions.  The value harness's
pc12_string_truncates case did exactly that and still computed its answer;
it surfaced only when sim_runner began to check the write footprint
(LOOPX-03).

Each program below must assemble with no MULTIDEF, and the variable must be
defined exactly once.  A program whose name collides with nothing keeps its
name as the body's label (the wrapper ABI), which is checked too.

Usage: test_program_name_collision.py --pciigs P --asmiigs A
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile


def arg(flag):
    if flag not in sys.argv:
        print(f"FATAL: {flag} is required", file=sys.stderr)
        sys.exit(2)
    p = os.path.abspath(sys.argv[sys.argv.index(flag) + 1])
    if not os.path.exists(p):
        print(f"FATAL: {flag} {p!r} does not exist", file=sys.stderr)
        sys.exit(2)
    return p


PC, AS = arg("--pciigs"), arg("--asmiigs")

# (name, source, label that must be defined exactly once, label the body uses)
CASES = [
    ("var_named_like_program", """program t;
var
  t : string[80];
  n : integer;
begin
  t := 'hello world';
  n := length(t)
end.
""", "t", "main"),
    ("procedure_named_like_program", """program t;
var n : integer;
procedure t;
begin
  n := 5
end;
begin
  t
end.
""", "t", "main"),
    # case-insensitive: Pascal identifiers are
    ("var_named_like_program_case", """program Prog;
var PROG : integer;
begin
  prog := 3
end.
""", "PROG", "main"),
    # no collision: the program name stays the body's label
    ("no_collision_keeps_name", """program t;
var n : integer;
begin
  n := 1
end.
""", "t", "t"),
]

LABEL = re.compile(r"^([A-Za-z_~][A-Za-z0-9_~]*)\s+(PROC|START|ENTRY|DS|DC|EQU|GEQU)\b",
                   re.IGNORECASE)


def main():
    tmp = tempfile.mkdtemp(prefix="pnc_")
    failures = 0
    try:
        for name, src, once, body in CASES:
            p = os.path.join(tmp, name + ".pas")
            s = os.path.join(tmp, name + ".s")
            o = os.path.join(tmp, name + ".o")
            with open(p, "w", newline="\n") as f:
                f.write(src)
            problems = []
            r = subprocess.run([PC, p, "-o", s], capture_output=True, text=True)
            if r.returncode:
                problems.append(f"pciigs rc={r.returncode}: {r.stderr.strip()}")
            else:
                a = subprocess.run([AS, s, "-o", o], capture_output=True, text=True)
                text = a.stdout + a.stderr
                if a.returncode:
                    problems.append(f"asmiigs rc={a.returncode}: {text.strip()}")
                if "MULTIDEF" in text:
                    problems.append("asmiigs reported MULTIDEF: " +
                                    next(l for l in text.splitlines() if "MULTIDEF" in l))
                defs = {}
                with open(s) as f:
                    for line in f:
                        m = LABEL.match(line)
                        if m:
                            defs.setdefault(m.group(1).lower(), []).append(m.group(2).upper())
                if len(defs.get(once.lower(), [])) != 1:
                    problems.append(f"label {once!r} defined {len(defs.get(once.lower(), []))} "
                                    f"times ({defs.get(once.lower())}), want exactly 1")
                if "PROC" not in defs.get(body.lower(), []) and \
                   "START" not in defs.get(body.lower(), []):
                    problems.append(f"program body is not labelled {body!r} "
                                    f"(defs: {defs.get(body.lower())})")
            if problems:
                failures += 1
                print(f"FAIL {name}: " + "; ".join(problems))
            else:
                print(f"PASS {name}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\npciigs_program_name_collision: {len(CASES) - failures}/{len(CASES)} correct")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
