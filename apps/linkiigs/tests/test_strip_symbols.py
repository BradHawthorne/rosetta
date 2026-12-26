#!/usr/bin/env python3
"""linkiigs -s / --strip is advertised as "Strip symbol information" but is a no-op.

Ledger LNK-76. options.strip_symbols is set (main.c) and hashed into the
incremental cache (linker.c) but is never consulted when writing the output.
Apple's LinkIIGS -s is a listing modifier used with -l (GSOS61-72), not a
strip switch; Rosetta's -s/--strip is a Rosetta-native extra. Whether to
implement the advertised strip or remove the switch is reserved for
linkiigs's owner. This test is not a change to linker.c.

The advertised effect, as tested here: -s should omit GLOBAL/ENTRY/EXPR
symbol records the way -apw / --load-file already does, so --verify accepts
the file as a GS/OS load file. Today -s leaves those records; the output
matches a link without -s, and --verify fails.

usage: test_strip_symbols.py --asmiigs PATH --linkiigs PATH
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = (
    "        LONGA ON\n"
    "        LONGI ON\n"
    "MAIN    START\n"
    "        EXPORT Foo\n"
    "Foo     LDA #$1234\n"
    "        RTL\n"
    "        END\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def run(exe, *a, cwd=None):
    return subprocess.run([str(exe), *a], capture_output=True, text=True,
                          cwd=cwd, timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    asm = Path(args.asmiigs).resolve()
    link = Path(args.linkiigs).resolve()
    with tempfile.TemporaryDirectory(prefix="lnk76_strip_") as t:
        tmp = Path(t)
        (tmp / "m.s").write_text(SRC, encoding="ascii")
        r = run(asm, "m.s", "-o", "m.obj", cwd=tmp)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        if r.returncode != 0:
            print("FAIL: " + "; ".join(failures))
            return 1

        def link_to(name, *flags):
            out = tmp / name
            cmd = [str(link), "-o", str(out), *flags, str(tmp / "m.obj")]
            rr = run(*cmd, cwd=tmp)
            return rr, out

        r0, plain = link_to("plain.omf")
        check("links without -s", r0.returncode == 0, (r0.stdout + r0.stderr).strip()[-200:])
        rs, stripped = link_to("strip.omf", "-s")
        check("links with -s", rs.returncode == 0, (rs.stdout + rs.stderr).strip()[-200:])
        rlong, stripped_long = link_to("strip_long.omf", "--strip")
        check("links with --strip", rlong.returncode == 0,
              (rlong.stdout + rlong.stderr).strip()[-200:])
        ra, apw = link_to("apw.omf", "-apw")
        check("links with -apw", ra.returncode == 0, (ra.stdout + ra.stderr).strip()[-200:])

        if not all(p.exists() for p in (plain, stripped, stripped_long, apw)):
            print("FAIL: " + "; ".join(failures) or "missing output")
            return 1

        def verify(path):
            return run(link, "--verify", str(path), cwd=tmp)

        v_plain = verify(plain)
        v_s = verify(stripped)
        v_long = verify(stripped_long)
        v_apw = verify(apw)
        def tail(r):
            return (r.stdout + r.stderr).strip()[-220:]
        check("plain output has GLOBAL/ENTRY (--verify fails; the object has symbols to strip)",
              v_plain.returncode != 0, tail(v_plain))
        check("-apw output passes --verify (control: this is what strip should match)",
              v_apw.returncode == 0, tail(v_apw))
        check("-s output passes --verify (advertised: strip symbol information)",
              v_s.returncode == 0, tail(v_s))
        check("--strip output passes --verify",
              v_long.returncode == 0, tail(v_long))
        if plain.read_bytes() == stripped.read_bytes() == stripped_long.read_bytes():
            print("  note  -s/--strip output is byte-identical to a link without -s (the flag is a no-op)")

    if failures:
        print("FAIL: " + "; ".join(failures))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
