#!/usr/bin/env python3
"""OMF expression records are always evaluated; the off switch is gone.  Ledger LNK-67.

`ROSETTA_EVAL_EXPR=0` skipped the linker's deferred-expression apply pass and
left placeholder zeros where an EXPR/ZEXPR/BEXPR/RELEXPR/LEXPR value belongs,
for every such record, Rosetta's own included (a BRL into another segment is a
RELEXPR since ASM-156).  Nothing set it.  `--eval-expr` turned on what was
already on.  Both are removed: the variable is no longer read, and the option
is refused like `--checksize-fatal` (ASM-193).

Checks, for `BRL Far` then `DC.W $1234` with Far in another segment, linked -x:
  * the default link lands the BRL on Far;
  * `ROSETTA_EVAL_EXPR=0` changes no byte (the pre-LNK-67 linker wrote $0000);
  * `--eval-expr` is refused: non-zero exit and no output file.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("\t\tMACHINE\tM65816\n"
       "First\t\tPROC\tEXPORT\n"
       "\t\tBRL\tFar\n"
       "\t\tDC.W\t$1234\n"
       "\t\tENDP\n"
       "Far\t\tPROC\tEXPORT\n"
       "\t\tRTL\n"
       "\t\tENDP\n"
       "\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_image(d: bytes) -> bytes:
    """Memory image of segment 1 (CONST and LCONST records; GLOBALs skipped)."""
    p, img = struct.unpack_from("<H", d, 42)[0], bytearray()
    end = struct.unpack_from("<I", d, 0)[0]
    while p < end and d[p]:
        op = d[p]
        if op <= 0xDF:
            img += d[p + 1:p + 1 + op]; p += 1 + op
        elif op == 0xF2:
            k = struct.unpack_from("<I", d, p + 1)[0]; img += d[p + 5:p + 5 + k]; p += 5 + k
        elif op == 0xE6:     # GLOBAL: name, length(2), type, private
            p += 2 + d[p + 1] + 4
        else:
            break
    return bytes(img)


def link(lnk: str, tmp: Path, out: str, extra: list[str], env_off: bool):
    env = dict(os.environ)
    env.pop("ROSETTA_EVAL_EXPR", None)
    if env_off:
        env["ROSETTA_EVAL_EXPR"] = "0"
    p = tmp / out
    if p.exists():
        p.unlink()
    r = subprocess.run([lnk, *extra, "-x", "b.obj", "-o", out], cwd=tmp, env=env,
                       capture_output=True, text=True, timeout=60)
    return r, (p.read_bytes() if p.is_file() else None)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk67-") as t:
        tmp = Path(t)
        (tmp / "b.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "b.aii", "-o", "b.obj"], cwd=tmp, capture_output=True,
                           text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        r, base = link(lnk, tmp, "base", [], False)
        check("links", r.returncode == 0 and base is not None, (r.stdout + r.stderr)[-200:])
        if failures:
            print(f"\n{len(failures)} failure(s)")
            return 1
        img = first_image(base)
        lands = 3 + struct.unpack_from("<h", img, 1)[0] if len(img) >= 3 else -1
        far = 5          # First: BRL (3 bytes), DC.W (2); Far follows.  A zero
                         # placeholder would land at 3, so the check has teeth.
        check("the BRL lands on Far", img[:1] == b"\x82" and lands == far,
              f"lands {lands:#x}, image {img.hex()}")
        r, off = link(lnk, tmp, "off", [], True)
        check("ROSETTA_EVAL_EXPR=0 changes no byte", r.returncode == 0 and off == base,
              (r.stdout + r.stderr)[-200:] if off != base else "")
        r, refused = link(lnk, tmp, "flag", ["--eval-expr"], False)
        check("--eval-expr is refused, no output", r.returncode != 0 and refused is None,
              f"rc={r.returncode} " + (r.stdout + r.stderr).strip()[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())