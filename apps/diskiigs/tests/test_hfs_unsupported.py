#!/usr/bin/env python3
"""GSOS61-09: refuse an HFS catalog read.

Disk 7 of the 6.0.1 set is HFS. This tree does not read an HFS catalog.
`list`, `stat`, `extract`, and `extract-all` on a volume whose block 2 begins
with the HFS signature BD ($4244) must exit non-zero and print
"HFS unsupported". A same-sized image without that signature keeps the
generic ProDOS/DOS refusal and must not use the HFS message.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path


def image(signature: bytes | None) -> bytes:
    data = bytearray(8 * 512)
    if signature is not None:
        data[1024:1024 + len(signature)] = signature
    return bytes(data)


def run(tool: str, args: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run([tool, *args], capture_output=True, text=True,
                          timeout=20)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--diskiigs", required=True)
    args = parser.parse_args()
    tool = args.diskiigs
    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        hfs = root / "hfs.po"
        plain = root / "plain.po"
        hfs.write_bytes(image(b"\x42\x44"))
        plus = root / "hfsplus.po"
        plus.write_bytes(image(b"\x48\x2B"))
        plain.write_bytes(image(None))
        out = root / "out.bin"
        dest = root / "files"

        listed = run(tool, ["list", str(hfs)])
        text = (listed.stdout or "") + (listed.stderr or "")
        if listed.returncode == 0 or "HFS unsupported" not in text:
            print("FAIL  list", listed.returncode, text.strip())
            failed = True

        extracted = run(tool, ["extract", str(hfs), "FILE", str(out)])
        text = (extracted.stdout or "") + (extracted.stderr or "")
        if (extracted.returncode == 0 or "HFS unsupported" not in text
                or out.exists()):
            print("FAIL  extract", extracted.returncode, text.strip(),
                  "wrote" if out.exists() else "no-file")
            failed = True

        dumped = run(tool, ["extract-all", str(hfs), str(dest)])
        text = (dumped.stdout or "") + (dumped.stderr or "")
        if dumped.returncode == 0 or "HFS unsupported" not in text:
            print("FAIL  extract-all", dumped.returncode, text.strip())
            failed = True

        plus_list = run(tool, ["list", str(plus)])
        text = (plus_list.stdout or "") + (plus_list.stderr or "")
        if plus_list.returncode == 0 or "HFS unsupported" not in text:
            print("FAIL  hfs+", plus_list.returncode, text.strip())
            failed = True

        stated = run(tool, ["stat", str(hfs), "FILE"])
        text = (stated.stdout or "") + (stated.stderr or "")
        if stated.returncode == 0 or "HFS unsupported" not in text:
            print("FAIL  stat", stated.returncode, text.strip())
            failed = True

        other = run(tool, ["list", str(plain)])
        text = (other.stdout or "") + (other.stderr or "")
        if (other.returncode == 0 or "HFS unsupported" in text
                or "Not a ProDOS" not in text):
            print("FAIL  plain", other.returncode, text.strip())
            failed = True

    if failed:
        return 1
    print("PASS  HFS unsupported")
    return 0


if __name__ == "__main__":
    sys.exit(main())
