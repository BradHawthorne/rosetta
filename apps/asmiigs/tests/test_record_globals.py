#!/usr/bin/env python3
"""RECORD/DSECT members must not leak into the object as OMF globals.  Ledger ASM-09.

A template member is an assembly-time OFFSET.  It has no address, no storage and
nothing for a linker to resolve.  Three sites marked one SYMF_EXPORTED anyway --
`define_record_member` (dir_data.c), `define_record_meta` (dir_structure.c) and
the qualified-EQU path (dir_symbol.c, via `SYM_GLOBAL`) -- so every field became
an `$E6` GLOBAL in `~MAIN`.

Measured on `AD35driver`: `~MAIN` grew from 61 to 2,699 bytes and from 1 to 104
globals.  A six-byte program produced a 251-byte object.  Two modules that share
a template header emit the whole set twice, and when their definitions disagree
the linker silently keeps one value with rc=0 and no message (ledger LNK-06),
which is why the shared-header fixture below uses two modules rather than one.

The offsets are pinned byte for byte, so a fix that dropped the globals but
changed an offset fails.  ROSETTA_EXPORT_RECORD_MEMBERS, the opt-in that
exported the members again, was removed by ledger ASM-186: with it set, the
object and the code must be what they are without it.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--fixtures", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "dumpiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0
    fx = Path(args.fixtures)
    tmp = Path(tempfile.mkdtemp(prefix="asm09_"))

    def assemble(src: str, out: str, fmt: list[str], export: bool):
        env = dict(os.environ)
        if export:
            env["ROSETTA_EXPORT_RECORD_MEMBERS"] = "1"
        else:
            env.pop("ROSETTA_EXPORT_RECORD_MEMBERS", None)
        r = subprocess.run(
            [args.asmiigs, str(fx / src), "-o", out, "-I", str(fx), *fmt],
            capture_output=True, text=True, cwd=tmp, env=env)
        if r.returncode != 0:
            print(f"FAIL: assembling {src} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
            sys.exit(1)
        return (tmp / out).read_bytes()

    def globals_of(omf: str) -> list[str]:
        out = subprocess.run([args.dumpiigs, omf], capture_output=True,
                             text=True, cwd=tmp).stdout
        # Ledger L65-04: an exported symbol is a `$E7` GEQU -- the record the
        # format provides for a global whose value is GIVEN.  `$E6` GLOBAL has
        # no value field (its address is the record's position), which is why
        # Rosetta's house GLOBAL was unreadable.  Match both so the test says
        # what is exported, not which opcode carries it.
        return re.findall(r"(?:GLOBAL|GEQU)\s+sym=(\S+)", out)

    print("ASM-09: a shared template header exports nothing")
    for mod, expect in (("a", "modA"), ("b", "modB")):
        assemble(f"record_shared_{mod}.s", f"rs{mod}.omf", [], export=False)
        g = globals_of(f"rs{mod}.omf")
        check(f"mod{mod.upper()} exports only its own entry point", g == [expect], g)
        check(f"  ...no IOREC.* members", not any("IOREC" in n for n in g),
              [n for n in g if "IOREC" in n][:4])

    print("\nASM-09: the same header still resolves to the same offsets")
    plain = assemble("record_shared_a.s", "rsa.bin", ["--format", "bin"], export=False)
    check("modA assembles to the documented offsets",
          plain == bytes([0xA5, 0x10, 0xA5, 0x12, 0xA9, 0x15, 0x00, 0x6B]),
          plain.hex())
    plainb = assemble("record_shared_b.s", "rsb.bin", ["--format", "bin"], export=False)
    check("modB assembles to the documented offsets",
          plainb == bytes([0xA5, 0x14, 0xA9, 0x15, 0x00, 0x6B]), plainb.hex())

    print("\nASM-186: the removed opt-in changes nothing")
    assemble("record_shared_a.s", "rxa.omf", [], export=True)
    g = globals_of("rxa.omf")
    check("ROSETTA_EXPORT_RECORD_MEMBERS=1 exports no member",
          g == ["modA"], g)
    exported = assemble("record_shared_a.s", "rxa.bin", ["--format", "bin"], export=True)
    check("and the emitted code is byte-identical either way",
          exported == plain, f"{plain.hex()} vs {exported.hex()}")

    print()
    if failures:
        print(f"FAIL: record_globals - {len(failures)} assertion(s): {failures}")
        return 1
    print("ASM-09 PASS: record_globals - template offsets stay out of the object")
    return 0


if __name__ == "__main__":
    sys.exit(main())
