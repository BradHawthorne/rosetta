#!/usr/bin/env python3
"""A `_name` or `~name` label ends the `@` scope, like any other non-@ label.

`@` labels are scoped to the nearest preceding non-@ label (MPW/APW rule).  `_` and `~` are ordinary label characters:
ORCA/M's own scanner says "_ and ~ are considered alphabetic" (Asm65816 2.1.0 Forml.asm:120), and nothing in ORCA/M or MPW
makes a `_name` label something that does not delimit an `@` scope.  The assembler used to treat them as locals that do
not end a scope, so the same `@done` in two `_routine`s was a duplicate definition ("MULTIDEF ... value FROZEN at
first-def") and every `bra @done` in the second routine went to the first routine's label.

Measured on Window.a (A.U.G/VideoKeyboard, `_null`/`_mouseUp`/`_mouseDown` each with its own `@done`): assembling the
original equals assembling a mirror in which every `@name` is renamed to a unique ordinary label per non-@ label
(scope_oracle.py's reading) with 0 differing instruction rows when `_`/`~` end the scope, and 95 differing rows (the
`bra @done` targets, and every address after the first one that changed size) when they do not.

The labels stay PROC-local symbols; only the @ scope boundary moved.  MPW 3.0 Assembler Reference p. 17: an @-label's
scope extends "to the nearest label that doesn't begin with @".  Ledger ASM-192 removed the
ROSETTA_UNDERSCORE_ENDS_SCOPE=0 opt-out that restored the earlier reading; setting it now changes nothing.

usage: ASMIIGS_BIN=... test_underscore_ends_scope.py
"""
import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
T = "\t"


def src(*lines):
    return "\n".join(l.replace("^", T) for l in lines) + "\n"


# bra @done (scope 1) / @done / _mid / bra @done (scope 2) / @done   -> each bra reaches its own @done
TWO = ["^MACHINE 65816", "start^START", "^bra @done", "@done^nop", "%s^nop", "^bra @done", "@done^nop", "^END"]
CASES = {
    "underscore": (src(*[l % "_mid" if "%s" in l else l for l in [x.replace("%s", "%s") for x in TWO]]), "80 00 EA EA 80 00 EA", False),
    "tilde": (src(*[l % "~mid" if "%s" in l else l for l in TWO]), "80 00 EA EA 80 00 EA", False),
    # control: an ordinary label already ended the scope
    "plain": (src(*[l % "mid" if "%s" in l else l for l in TWO]), "80 00 EA EA 80 00 EA", False),
    # an @ label still does not end it: this is ONE scope, so the second @done is a duplicate definition
    "at_label_does_not": (src(*[l % "@mid" if "%s" in l else l for l in TWO]), None, True),
}


def assemble(td, name, text, env_extra=None):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".bin")
    env = dict(os.environ)
    env.pop("ROSETTA_UNDERSCORE_ENDS_SCOPE", None)
    env.update(env_extra or {})
    r = subprocess.run([ASM, p, "--format", "bin", "-o", out], capture_output=True, text=True, timeout=120, env=env)
    data = open(out, "rb").read() if r.returncode == 0 and os.path.exists(out) else None
    return r, data


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0

    def report(name, ok, detail=""):
        nonlocal bad
        print("%s %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "\n  " + detail))
        bad += not ok

    with tempfile.TemporaryDirectory(prefix="uscope_") as td:
        for name, (text, want, expect_multidef) in CASES.items():
            r, data = assemble(td, name, text)
            warned = "MULTIDEF" in (r.stdout + r.stderr)
            got = " ".join("%02X" % b for b in data) if data is not None else "(no output) " + (r.stderr or r.stdout).strip()[:200]
            if want is not None:
                report(name, got == want and not warned, "want %s without MULTIDEF; got %s (MULTIDEF=%s)" % (want, got, warned))
            else:
                report(name, warned == expect_multidef, "MULTIDEF warning expected=%s got=%s" % (expect_multidef, warned))
        # ASM-192: the opt-out is gone; `_mid` ends the scope even with the old variable set
        base_r, base = assemble(td, "rule", CASES["underscore"][0])
        r, data = assemble(td, "legacy", CASES["underscore"][0], {"ROSETTA_UNDERSCORE_ENDS_SCOPE": "0"})
        report("the removed ROSETTA_UNDERSCORE_ENDS_SCOPE=0 changes nothing",
               data is not None and data == base and "MULTIDEF" not in (r.stdout + r.stderr),
               (r.stderr or r.stdout).strip()[:200])
        # an `_` label is still a PROC-local symbol that code can branch to
        r, data = assemble(td, "ref", src("^MACHINE 65816", "start^START", "^bra _mid", "_mid^nop", "^END"))
        report("a `_name` label can still be a branch target",
               data is not None and " ".join("%02X" % b for b in data) == "80 00 EA", str(data))
    print("\n%s: asmiigs_underscore_ends_scope" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())