#!/usr/bin/env python3
"""Every label deasmiigs emits must be unique.  Ledger DSM-11.

`deduplicate_name()` looped `for (int suffix = 2; suffix < 100; suffix++)` and
then, per its own comment, "leave[s] the last one" -- which is a name that is
already taken.  `symtab_rename()` compounded it by re-inserting into the new
bucket without checking, so two symbols could carry the same name.

Nothing downstream caught it: asmiigs reports MULTIDEF as a WARNING, freezes at
the first definition and exits 0, so the recovered source reassembles cleanly
into the wrong bytes.

The fixture is a dispatcher of 200 `JSR stub` calls followed by 200 identical
`JMP $FDED` stubs.  Name inference recognises every stub as the Monitor COUT
entry and wants to call all 200 of them `print_char`, so it drives the dedup
path 199 times -- twice past the old bound.
"""
from __future__ import annotations

import argparse
import collections
import re
import subprocess
import sys
import tempfile
from pathlib import Path

N_STUBS = 200
LOAD = 0x0800


def build_fixture(path: Path) -> None:
    stub0 = LOAD + N_STUBS * 3 + 1
    body = bytearray()
    for i in range(N_STUBS):
        target = stub0 + i * 3
        body += bytes([0x20, target & 0xFF, (target >> 8) & 0xFF])  # JSR stub_i
    body += bytes([0x60])                                           # RTS
    body += bytes([0x4C, 0xED, 0xFD]) * N_STUBS                     # JMP $FDED
    path.write_bytes(bytes(body))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not Path(args.deasmiigs).exists():
        print("SKIP: deasmiigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm11_"))
    binary = tmp / "stubs.bin"
    out = tmp / "stubs.s"
    build_fixture(binary)

    r = subprocess.run(
        [args.deasmiigs, str(binary), "--cpu", "6502", "--format", "binary",
         "--load", hex(LOAD), "--entry", hex(LOAD), "--apple2-rom",
         "--equates", "--clean", "-o", str(out)],
        capture_output=True, text=True, cwd=tmp)
    if r.returncode != 0 or not out.exists():
        print("FAIL: deasmiigs rc=%d, output %s" % (r.returncode, out.exists()))
        print((r.stdout + r.stderr)[-2000:])
        return 1

    text = out.read_text(encoding="utf-8", errors="replace")
    labels = [m.group(1) for m in re.finditer(r"(?m)^([A-Za-z_][\w]*)\b", text)]
    counts = collections.Counter(labels)
    dups = {k: v for k, v in counts.items() if v > 1}

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    check("no label is defined twice", not dups,
          sorted(dups.items(), key=lambda kv: -kv[1])[:5])
    check("all %d stubs plus the dispatcher got a label" % N_STUBS,
          len(labels) >= N_STUBS + 1, "%d labels" % len(labels))
    # The old loop stopped at _99, so a suffix above that could not exist.
    high = [n for n in counts
            if re.match(r"^print_char_(1\d\d|[2-9]\d\d)$", n)]
    check("suffixes run past the old 100 cap", bool(high),
          sorted(high)[:3])

    print()
    if failures:
        print("FAIL: deasmiigs_label_uniqueness - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: deasmiigs_label_uniqueness - every emitted label is unique")
    return 0


if __name__ == "__main__":
    sys.exit(main())
