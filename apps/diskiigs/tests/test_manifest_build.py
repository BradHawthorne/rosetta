#!/usr/bin/env python3
"""GSOS61-51: diskiigs build --manifest and verify.

Two builds of one manifest are byte-identical. Data and resource forks
round-trip through extract / extract --rsrc. verify fails when the
manifest's aux type does not match the volume, and names the file.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

EPOCH = "1700000000"

MANIFEST = """{
  "volume": "MANIFEST",
  "blocks": 1600,
  "bootable": true,
  "files": [
    {"path": "HELLO", "data": "hello.bin", "type": "04", "aux": "0800"},
    {"path": "DIR/FORKED", "data": "data.bin", "rsrc": "rsrc.bin", "type": "B3", "aux": "0001"}
  ]
}
"""

WRONG_AUX = MANIFEST.replace('"aux": "0001"', '"aux": "0002"')


def run(cmd: list[str], env: dict[str, str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=60)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--diskiigs", type=Path, required=True)
    args = parser.parse_args()
    if not args.diskiigs.is_file():
        print(f"FAIL  diskiigs exists  {args.diskiigs}")
        return 1

    env = os.environ.copy()
    env["SOURCE_DATE_EPOCH"] = EPOCH
    hello = b"HELLO-BYTES"
    data = b"DATA-BYTES"
    rsrc = b"RSRC-BYTES"

    with tempfile.TemporaryDirectory(prefix="manifest-build-") as tmp:
        cwd = Path(tmp)
        (cwd / "hello.bin").write_bytes(hello)
        (cwd / "data.bin").write_bytes(data)
        (cwd / "rsrc.bin").write_bytes(rsrc)
        (cwd / "m.json").write_text(MANIFEST, encoding="ascii", newline="\n")
        (cwd / "wrong.json").write_text(WRONG_AUX, encoding="ascii", newline="\n")

        first = run([
            str(args.diskiigs), "build",
            "--manifest", str(cwd / "m.json"),
            "-o", str(cwd / "a.po"),
        ], env)
        if first.returncode != 0 or not (cwd / "a.po").is_file():
            detail = (first.stderr or first.stdout).strip()
            print(f"FAIL  build --manifest  {detail[:400]}")
            return 1

        second = run([
            str(args.diskiigs), "build",
            "--manifest", str(cwd / "m.json"),
            "-o", str(cwd / "b.po"),
        ], env)
        if second.returncode != 0:
            print(f"FAIL  second build  {(second.stderr or second.stdout).strip()[:400]}")
            return 1
        a = (cwd / "a.po").read_bytes()
        b = (cwd / "b.po").read_bytes()
        if a != b or not a:
            print(f"FAIL  two builds differ  {len(a)} vs {len(b)}")
            return 1
        if a[:4] != bytes([0x01, 0x38, 0xB0, 0x00]):
            print(f"FAIL  boot block  {a[:4].hex()}")
            return 1

        def extract(prodos: str, out: str, rsrc_fork: bool) -> bytes:
            cmd = [str(args.diskiigs), "extract"]
            if rsrc_fork:
                cmd.append("--rsrc")
            cmd.extend([str(cwd / "a.po"), prodos, str(cwd / out)])
            result = run(cmd, env)
            if result.returncode != 0:
                raise AssertionError((result.stderr or result.stdout).strip()[:300])
            return (cwd / out).read_bytes()

        try:
            got_hello = extract("HELLO", "hello.out", False)
            got_data = extract("DIR/FORKED", "data.out", False)
            got_rsrc = extract("DIR/FORKED", "rsrc.out", True)
        except AssertionError as exc:
            print(f"FAIL  extract round trip  {exc}")
            return 1
        if got_hello != hello or got_data != data or got_rsrc != rsrc:
            print("FAIL  extract bytes differ from the manifest inputs")
            return 1

        ok = run([
            str(args.diskiigs), "verify",
            "--manifest", str(cwd / "m.json"),
            str(cwd / "a.po"),
        ], env)
        if ok.returncode != 0:
            print(f"FAIL  verify matching manifest  {(ok.stderr or ok.stdout).strip()[:400]}")
            return 1

        bad = run([
            str(args.diskiigs), "verify",
            "--manifest", str(cwd / "wrong.json"),
            str(cwd / "a.po"),
        ], env)
        detail = (bad.stderr or bad.stdout).strip()
        if bad.returncode == 0 or "DIR/FORKED" not in detail or "aux" not in detail.lower():
            print(f"FAIL  wrong aux was not named  rc={bad.returncode} {detail[:300]}")
            return 1

    print("PASS: manifest build is deterministic and verify names a wrong aux")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
