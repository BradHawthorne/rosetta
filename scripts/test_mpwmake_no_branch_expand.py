#!/usr/bin/env python3
"""An MPW AsmIIGS step assembles with MPW's never-expand branch rule.  GSOS61-68.

MPW AsmIIGS never grows a branch (ASM-105).  asmiigs grows an out-of-range branch
into an inverted branch + BRL by default, and its settle walks can leave in-range
forward branches long.  Measured with asmiigs directly: GSToolbox/ListMgr/listmgr.asm
linked -E gives a code image of $1BD7 bytes, 2416 of them different from Apple's
shipped SYSTEM/TOOLS/TOOL028; with --no-branch-expand the image is $1BD4, Apple's
length, and 10 bytes differ.  GSFirmware Monitor lands all 126 annotated entry points
only with the flag.

Checks:
  - a makefile `AsmIIGS b.aii` with a 120-byte forward branch gives a 2-byte branch
    (segment 2+120+1);
  - the same with a 200-byte branch fails, naming the range, instead of silently
    growing the branch;
  - ASM-112: a size-less `DS 3` reserves 3 words, as in MPW AsmIIGS (mpwmake passes
    --ds-words): segment 1+6+1.  The branch sources say DS.B;
  - ASM-113: `mvp $FF,$FF` assembles 44 00 00, bits 16-23 of each operand, as in MPW
    AsmIIGS (mpwmake passes --mv-long-banks).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def src(gap: int) -> str:
    return (f"\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tBEQ\tfar\n\t\tDS.B\t{gap}\nfar\t\tRTL\n"
            "\t\tENDP\n\t\tEND\n")


def seg_len(path: Path, name: str) -> int | None:
    d, pos = path.read_bytes(), 0
    while pos + 0x2C <= len(d):
        bc, _, ln = struct.unpack_from("<III", d, pos)
        if bc == 0 or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        n = pos + dn + 10
        if d[n + 1:n + 1 + d[n]].decode("latin-1") == name:
            return ln
        pos += bc
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-nbe-") as tmp:
        cwd = Path(tmp)
        (cwd / "n.aii").write_text(src(120), encoding="ascii", newline="\n")
        (cwd / "f.aii").write_text(src(200), encoding="ascii", newline="\n")
        (cwd / "w.aii").write_text("\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tRTL\n\t\tDS\t3\n"
                                   "\t\tRTL\n\t\tENDP\n\t\tEND\n", encoding="ascii", newline="\n")
        (cwd / "m.aii").write_text("\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tMVP\t$FF,$FF\n"
                                   "\t\tRTL\n\t\tENDP\n\t\tEND\n", encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "m.aii.obj ƒ m.aii\n    AsmIIGS m.aii\n"
            "w.aii.obj ƒ w.aii\n    AsmIIGS w.aii\n"
            "n.aii.obj ƒ n.aii\n    AsmIIGS n.aii\n"
            "f.aii.obj ƒ f.aii\n    AsmIIGS f.aii\n", encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        r = run("n.aii.obj")
        ln = seg_len(cwd / "n.aii.obj", "main") if (cwd / "n.aii.obj").exists() else None
        check("120-byte forward branch: 2 bytes (segment 2+120+1)", r.returncode == 0 and ln == 123,
              f"len={ln} {(r.stderr + r.stdout).strip()[-120:]}")
        r = run("f.aii.obj")
        msg = r.stdout + r.stderr
        check("200-byte forward branch: refused as out of range, not grown",
              r.returncode != 0 and "out of range" in msg, msg.strip()[-160:])
        r = run("w.aii.obj")
        ln = seg_len(cwd / "w.aii.obj", "main") if (cwd / "w.aii.obj").exists() else None
        check("size-less DS 3 reserves 3 words (segment 1+6+1, ASM-112)", r.returncode == 0 and ln == 8,
              f"len={ln} {(r.stderr + r.stdout).strip()[-120:]}")
        r = run("m.aii.obj")
        obj = (cwd / "m.aii.obj").read_bytes() if (cwd / "m.aii.obj").exists() else b""
        check("mvp $FF,$FF assembles 44 00 00 (bits 16-23, ASM-113)",
              r.returncode == 0 and b"\x44\x00\x00\x6b" in obj and b"\x44\xff\xff" not in obj,
              (r.stderr + r.stdout).strip()[-120:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
