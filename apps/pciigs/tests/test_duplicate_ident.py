#!/usr/bin/env python3
"""An identifier declared twice in one region is refused.  Ledger PC-22.

ISO 7185 6.2.2.7: no identifier may have more than one defining point in a
region.  ORCA/Pascal's EnterId reports error 30, "identifier declared twice",
for any name already entered at the current display level (Pascal 2.2.0
symbols.asm).  pciigs entered every declaration without looking, so
`var x: integer; X: longint;` compiled with rc 0, and
`type PL = ^L; var pl: PL;` compiled and stopped on BRK with the stack 28 bytes
off when run.

The acceptances matter as much: each is a legal neighbour that a check which
looks too far, or at the wrong kind of entry, would refuse -- an inner
declaration shadowing an outer one, a FORWARD routine and its body, a pointer
type naming a type declared after it, a unit's interface heading and its
implementation, a record field named like a variable, and a required
identifier redefined by the program (ISO puts those in an enclosing region).
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")

REJECT = {
    "var_var": """program t;
var x: integer; X: longint;
begin x := 1 end.
""",
    "type_var": """program t;
type T1 = integer;
var t1: T1;
begin t1 := 1 end.
""",
    "ptrtype_var": """program t;
type L = array[1..3] of longint; PL = ^L;
var pl: PL;
begin end.
""",
    "const_var": """program t;
const c = 1;
var c: integer;
begin end.
""",
    "const_const": """program t;
const k = 1; K = 2;
begin end.
""",
    "type_type": """program t;
type A = integer; a = char;
begin end.
""",
    "enum_var": """program t;
type Color = (Red, Green);
var green: integer;
begin end.
""",
    "proc_proc": """program t;
procedure p; begin end;
procedure P; begin end;
begin end.
""",
    "proc_var": """program t;
var p: integer;
procedure p; begin end;
begin end.
""",
    "param_param": """program t;
procedure f(a: integer; a: char); begin end;
begin end.
""",
    "param_local": """program t;
procedure f(x: integer);
var x: integer;
begin end;
begin end.
""",
    "local_local": """program t;
procedure f;
var y: integer; y: char;
begin end;
begin end.
""",
}

ACCEPT = {
    "shadow_global": """program t;
var x: integer;
procedure p;
var x: char;
begin x := 'a' end;
procedure q(x: longint);
begin x := 3 end;
begin x := 1; p; q(2) end.
""",
    "same_param_names": """program t;
procedure f(a: integer); begin end;
procedure g(a: integer); begin end;
begin f(1); g(2) end.
""",
    "forward": """program t;
procedure p(n: integer); forward;
procedure q; begin p(1) end;
procedure p; begin end;
begin q end.
""",
    "forward_pointer": """program t;
type P = ^Node;
     Node = record v: integer; next: P end;
var h: P;
begin h := nil end.
""",
    "field_named_like_var": """program t;
type R = record x: integer; y: integer end;
var x: R; y: integer;
begin x.x := 1; y := 2; with x do y := 3 end.
""",
    "func_local_named_like_func": """program t;
function f(n: integer): integer;
begin f := n + 1 end;
var g: integer;
begin g := f(1) end.
""",
    "enum_in_inner_scope": """program t;
type Color = (Red, Green);
procedure p;
var red: integer;
begin red := 1 end;
begin p end.
""",
    "redefine_required": """program t;
var odd: integer;
begin odd := 3 end.
""",
}

UNIT = """unit u;
interface
procedure p(n: integer);
function f: integer;
implementation
procedure p(n: integer); begin end;
function f: integer; begin f := 1 end;
end.
"""


def compile_src(tmp: str, name: str, src: str) -> subprocess.CompletedProcess:
    path = os.path.join(tmp, name + ".pas")
    with open(path, "w", newline="\n") as fh:
        fh.write(src)
    return subprocess.run([PC, path, "-o", os.path.join(tmp, name + ".s")],
                          capture_output=True, text=True, timeout=60)


def main() -> int:
    if not PC or not os.path.exists(PC):
        print("SKIP: PCIIGS_BIN not set")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory() as tmp:
        for name, src in REJECT.items():
            r = compile_src(tmp, name, src)
            out = r.stdout + r.stderr
            if r.returncode == 0 or "declared twice" not in out:
                print(f"FAIL {name}: expected 'identifier declared twice', rc={r.returncode}\n{out}")
                bad += 1
            else:
                print(f"ok   refused {name}")
        for name, src in list(ACCEPT.items()) + [("unit", UNIT)]:
            r = compile_src(tmp, name, src)
            if r.returncode != 0:
                print(f"FAIL {name}: a legal program was refused, rc={r.returncode}\n{r.stdout}{r.stderr}")
                bad += 1
            else:
                print(f"ok   accepted {name}")
    print("FAIL" if bad else "PASS", f"{bad} problem(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
