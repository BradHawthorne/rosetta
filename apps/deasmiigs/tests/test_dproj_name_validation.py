#!/usr/bin/env python3
"""A `.dproj` sidecar cannot inject source lines.  Ledger DSM-05.

`user_symbols.c` checks every name from `-s SYMFILE` through
`usym_is_valid_name()`.  `project.c` checked nothing, and substituted a
`.dproj` `user_name` into operands verbatim -- so a name holding a semicolon, a
newline and an instruction injected arbitrary lines into the recovered assembly
and silently changed the bytes it reassembles to.

Two things make that worse than a malformed-input bug.  `<input>.dproj` is
auto-loaded with no opt-in, and deasmiigs *writes one next to the input by
default*, so the file is likely to exist and is not necessarily something the
user typed or reviewed.

The second assertion is the one that keeps the fix honest: a *valid* name must
still be applied.  Rejecting everything would pass the first assertion alone.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

BIN = bytes([0xA9, 0x01, 0x8D, 0x30, 0xC0, 0x60])   # LDA #$01 / STA $C030 / RTS
INJECTION = "2 BAD; NAME\nLDA $C030"

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not Path(args.deasmiigs).exists():
        print("SKIP: deasmiigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm05_"))

    def scenario(stem: str, name: str):
        (tmp / f"{stem}.bin").write_bytes(BIN)
        (tmp / f"{stem}.bin.dproj").write_text(json.dumps(
            {"version": 1, "tool": "deasmiigs",
             "annotations": [{"address": "$000800", "user_name": name,
                              "comment": "from the sidecar"}]}, indent=2))
        r = subprocess.run(
            [args.deasmiigs, f"{stem}.bin", "--format", "binary",
             "--load", "0x0800", "--entry", "0x0800", "-o", f"{stem}.s"],
            capture_output=True, text=True, cwd=tmp)
        return r, (tmp / f"{stem}.s").read_text(errors="replace")

    print("DSM-05: an invalid sidecar name is rejected, not substituted")
    r, src = scenario("bad", INJECTION)
    check("the name is reported as invalid",
          "ignoring invalid symbol name" in r.stderr,
          r.stderr.strip().splitlines()[:1])
    check("no injected line reaches the recovered source",
          "LDA $C030" not in src and "2 BAD" not in src,
          [l for l in src.splitlines() if "2 BAD" in l or "LDA $C030" in l][:2])

    print("\nDSM-05: a valid sidecar name is still applied")
    r, src = scenario("good", "my_entry")
    check("the valid name appears in the source", "my_entry" in src)
    check("and it is not reported as invalid",
          "ignoring invalid symbol name" not in r.stderr)

    print("\nDSM-05: the automatic sidecar load is announced")
    check("auto-load is reported on stderr at default verbosity",
          "Auto-loaded project" in r.stderr,
          r.stderr.strip().splitlines()[:1])

    print()
    if failures:
        print(f"FAIL: dproj_name_validation - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: dproj_name_validation - sidecar names are identifiers or are dropped")
    return 0


if __name__ == "__main__":
    sys.exit(main())
