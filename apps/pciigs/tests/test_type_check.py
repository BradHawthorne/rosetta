#!/usr/bin/env python3
"""Assignment is type-checked.  Ledger PC-14.

`pc_type_compatible` began `if (a->kind == b->kind) return true;`, which made
**any two records, any two enums, any two arrays and any two pointers mutually
assignable**, and lumped every numeric kind together so an enum could reach an
integer and back.  `pc_type_assignable` was an alias for it, and **nothing called
either on the assignment path** -- so even a correct predicate would have changed
nothing.

Measured before the fix, all three compiled with rc 0:

    i := c      enum -> integer
    c := i      integer -> enum, with no range check
    s := i      integer -> string[10], which block-moves 11 bytes FROM THE VALUE
                of `i` treated as an address -- reading arbitrary memory

The rejections below are the point of the row.  The **acceptances** are the point
of the test: a checker bolted onto a working compiler has exactly one way to do
real damage, which is rejecting programs that used to build.  Every valid
neighbour here is a shape the naive strict reading gets wrong --

  * `c := Green` -- an enum constant and its variable used to hold *different*
    `pc_type_t` objects, because `parse_type_decl` resolves a named type by
    copying into a placeholder (`*placeholder = *t`).  Pointer identity, which is
    what ISO 7185 6.4.5 actually calls for, rejected this -- so PC-14 shipped
    with STRUCTURAL comparison and accepted the false negatives.  **PC-17 closed
    that split** (`pc_symtab_retype` re-points the constants after the copy), so
    enums and records are nominal again and the twin cases below are refused.
  * `r := i` -- integer widens to real; the reverse needs trunc/round.
  * `l := i`, `i := l` -- integer and longint are one family.
  * `b := i > 3` -- a comparison is boolean whatever its operands are.
  * `p := nil` -- NIL types as a base-less pointer and fits any pointer.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")

# Each rejected case is a whole program, so one failure cannot mask another.
REJECT = {
    "enum_to_int":   ("i := c;",  "cannot assign Color to Integer"),
    "int_to_enum":   ("c := i;",  "cannot assign Integer to Color"),
    "int_to_string": ("s := i;",  "cannot assign Integer to String"),
    "rec_to_rec":    ("q := r2;", "type mismatch"),
    # Ledger PC-17.  Rec and RecTwin have IDENTICAL fields, so this is refused
    # only under NOMINAL identity -- ISO 7185 6.4.5.  It was accepted while
    # types compared structurally, which they had to while `parse_type_decl`
    # left one declared type as two pc_type_t objects.
    "twin_records":  ("q := tw;", "type mismatch"),
    "twin_enums":    ("c := c2;", "type mismatch"),
    "real_to_int":   ("i := x;",  "type mismatch"),
}

ACCEPT = [
    "i := 5;",
    "i := l;",
    "l := i;",
    "x := i;",
    "c := Green;",
    "c := Red;",
    "b := i > 3;",
    "b := (i = 3) and (l < 9);",
    "a[1] := i;",
    "i := a[2];",
    "s := 'hi';",
    "s := t;",
    "p := nil;",
    "q := q2;",
    "i := ord(c);",
]

# Ledger LOOPA-03.  An argument is an assignment to its formal, so a VALUE
# argument gets the assignment rule above, and a VAR argument the stricter
# ISO 7185 6.6.3.3 rule: the callee writes through the address at the FORMAL's
# width, so `rl(i)` with `var a : longint` overwrote the two bytes after `i`.
# Measured before the fix, every one of these compiled with rc 0, and a real
# passed to an integer formal pushed ten bytes into a two-byte slot.
ARG_REJECT = {
    "var_int_to_long":  ("rl(i);",  "VAR argument 1 of 'rl'"),
    "var_long_to_int":  ("ri(l);",  "VAR argument 1 of 'ri'"),
    "var_int_to_real":  ("rr(i);",  "VAR argument 1 of 'rr'"),
    "val_real_to_int":  ("vi(x);",  "cannot pass Real to a parameter of type Integer"),
    "val_char_to_long": ("vl(ch);", "cannot pass Char to a parameter of type Longint"),
    "val_enum_to_int":  ("vi(c);",  "cannot pass Color to a parameter of type Integer"),
    "val_int_to_enum":  ("vc(i);",  "cannot pass Integer to a parameter of type Color"),
}

# The valid neighbours: integer, longint and integer subranges are one family
# for a VALUE argument in both directions (narrowing truncates, as ORCA/Pascal
# does with range checking off), integer widens to real, and a VAR argument of
# exactly the formal's type is of course fine.
ARG_ACCEPT = [
    "vl(i);", "vl(5);", "vl(l);", "vl(sm);", "vl(i + l);",
    "vi(l);", "vi(sm);", "vi(ord(ch));",
    "vr(i);", "vr(l);", "vr(x);",
    "vc(Green);", "vch(ch);", "vch('a');",
    "ri(i);", "rl(l);", "rr(x);",
]

ARG_TEMPLATE = """program T;
type Color = (Red, Green, Blue);
     Small = 1..10;
var i : integer;
    l : longint;
    x : real;
    c : Color;
    ch : char;
    sm : Small;
procedure vl(a : longint); begin end;
procedure vi(a : integer); begin end;
procedure vr(a : real); begin end;
procedure vc(a : Color); begin end;
procedure vch(a : char); begin end;
procedure rl(var a : longint); begin end;
procedure ri(var a : integer); begin end;
procedure rr(var a : real); begin end;
begin
%s
end.
"""

TEMPLATE = """program T;
type Color = (Red, Green, Blue);
     Hue   = (Cyan, Gold, Jade);           { same shape as Color, distinct type }
     Rec   = record f : integer; g : integer; end;
     RecTwin = record f : integer; g : integer; end;  { identical to Rec }
     Rec2  = record h : longint; end;
var i : integer;
    l : longint;
    x : real;
    c : Color;
    s : string[10];
    t : string[10];
    b : boolean;
    a : array[1..4] of integer;
    p : ^integer;
    q, q2 : Rec;
    tw : RecTwin;
    c2 : Hue;
    r2 : Rec2;
begin
%s
end.
"""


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

    def compile_body(td, body, tag, template=TEMPLATE):
        src = os.path.join(td, tag + ".pas")
        with open(src, "w", encoding="ascii") as fh:
            fh.write(template % ("  " + body))
        r = subprocess.run([PC, src, "-o", os.path.join(td, tag + ".s")],
                           capture_output=True, text=True, timeout=120)
        return r.returncode, r.stdout + r.stderr

    # ---- Ledger PC-10 / PC-10a ----------------------------------------
    # A record larger than the shared result buffer used to return the address
    # of the result slot IN THE CALLEE'S FRAME -- which PC_RET reclaims on the
    # very next instruction: a use-after-free that compiled clean and exited 0.
    # That became a diagnosed limit (PC-10), tested against the fixed 256-byte
    # `~RETBUF`.
    #
    # PC-10a: the buffer is now emitted by the COMPILER at the size the program
    # needs, so a 320-byte record return is over no limit at all -- both
    # fixtures below COMPILE, and the assertions are inverted to say so.
    #
    # There is no frame limit either.  A boundary that looked exactly like one
    # -- a 232-byte record return computing 42 and a 234-byte one computing 0,
    # reproducibly, with every size in between bisected -- was `sim_runner`
    # starting the stack at $01FF and giving programs 512 bytes of it.  With a
    # realistic stack, 602-byte records return by value correctly.  A guard was
    # briefly written against that boundary and removed once it was explained:
    # it would have refused programs that work.
    BIG = """program T;
type Big = record
  f0 : array[1..40] of integer;
  f1 : array[1..40] of integer;
  f2 : array[1..40] of integer;
  f3 : array[1..40] of integer;
end;
var b : Big;
function mk : Big;
begin
end;
begin
  b := mk;
end.
"""

    # Over the frame limit: the record AND a local copy of it.
    BIG_FRAME = """program T;
type Big = record
  pad : array[1..316] of char;
  v   : integer
end;
var b : Big;
function mk : Big;
var t : Big;
begin t.v := 1; mk := t end;
begin
  b := mk;
end.
"""
    SMALL = """program T;
type Small = record a, b, c : integer; end;
var s : Small;
function mk : Small;
begin
  mk.a := 1;
end;
begin
  s := mk;
end.
"""

    with tempfile.TemporaryDirectory() as td:
        for tag, (body, fragment) in sorted(REJECT.items()):
            rc, out = compile_body(td, body, tag)
            check("%-14s %-10s is refused" % (tag, body), rc != 0,
                  "rc=%d" % rc)
            check("  ...naming the types", fragment in out,
                  "want %r, got %r" % (fragment, out.strip()[:110]))

        # Every valid neighbour in one program: if the checker has become
        # trigger-happy anywhere, this fails and names the line.
        rc, out = compile_body(td, "\n  ".join(ACCEPT), "accept")
        check("all %d valid assignments still compile" % len(ACCEPT), rc == 0,
              out.strip()[:400])

        # And individually, so a failure points at one line.
        if rc != 0:
            for n, body in enumerate(ACCEPT):
                rc1, out1 = compile_body(td, body, "ok%d" % n)
                if rc1 != 0:
                    check("  %-24s compiles" % body, False,
                          out1.strip()[:110])

        # LOOPA-03: arguments are checked like assignments, VAR ones strictly.
        for tag, (body, fragment) in sorted(ARG_REJECT.items()):
            rc, out = compile_body(td, body, tag, ARG_TEMPLATE)
            check("%-16s %-8s is refused" % (tag, body), rc != 0,
                  "rc=%d" % rc)
            check("  ...naming the argument and types", fragment in out,
                  "want %r, got %r" % (fragment, out.strip()[:130]))

        rc, out = compile_body(td, "\n  ".join(ARG_ACCEPT), "arg_accept",
                               ARG_TEMPLATE)
        check("all %d valid arguments still compile" % len(ARG_ACCEPT),
              rc == 0, out.strip()[:400])
        if rc != 0:
            for n, body in enumerate(ARG_ACCEPT):
                rc1, out1 = compile_body(td, body, "argok%d" % n, ARG_TEMPLATE)
                if rc1 != 0:
                    check("  %-24s compiles" % body, False,
                          out1.strip()[:110])

        # PC-10: the oversize record return is refused, and says the numbers.
        for tag, src, want_fail, frag in (
                ("pc10a_big_ok", BIG, False, None),
                ("pc10a_big_with_local", BIG_FRAME, False, None),
                ("pc10_small", SMALL, False, None)):
            p = os.path.join(td, tag + ".pas")
            with open(p, "w", encoding="ascii") as fh:
                fh.write(src)
            r = subprocess.run([PC, p, "-o", os.path.join(td, tag + ".s")],
                               capture_output=True, text=True, timeout=120)
            out = r.stdout + r.stderr
            check("%s: %s" % (tag, "refused" if want_fail else "compiles"),
                  (r.returncode != 0) == want_fail, "rc=%d" % r.returncode)
            if frag:
                check("  ...naming what overflowed", frag in out and
                      "direct-page" in out, out.strip()[:140])

    print()
    if failures:
        print("FAIL: pc_type_check - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: pc_type_check - assignment is checked, and only where it should be")
    return 0


if __name__ == "__main__":
    sys.exit(main())
