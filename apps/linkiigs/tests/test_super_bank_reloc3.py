#!/usr/bin/env python3
"""Load-file relocations pack as MPW LinkIIGS packs them.  Ledger LNK-32.

Apple's SYSTEM/TOOLS/TOOL028 (the List Manager, linked by MPW LinkIIGS) has no
single relocation records: SUPER RELOC2, then SUPER RELOC3 holding the 4-byte
`DC.L label` sites of the dispatch table, then SUPER INTERSEG $1B holding the
`LDA #^label` bank references -- a 2-byte, shift -16 reference to the file's own
segment 2 -- whose patch fields keep the unshifted value ($0EB6).  linkiigs left
both kinds as cRELOC records: 24 size-4 and 5 size-2 shift -16, and wrote the
shifted value 0 into the bank fields, the only 10 code bytes in which listmgr.asm
(with GSOS61-68) differed from TOOL028.

Checks (a PROC with three `DC.L label` and three `LDA #^label`, linked
`-E --load-file`):
  - no cRELOC ($F5) record remains;
  - SUPER subtypes are, in order, RELOC2 ($00) if any, RELOC3 ($01), INTERSEG26 ($1B);
  - each bank field holds the label's unshifted offset;
  - each DC.L field holds the offset in 3 bytes and a zero fourth byte;
  - (GS/OS tree and ROSETTA_GSOS_REFERENCE present) listmgr.asm builds
    byte-identical to Apple's shipped TOOL028.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

SRC = """\t\tMACHINE\tM65816
main\t\tPROC
\t\tDC.L\tt1
\t\tDC.L\tt2
\t\tDC.L\tt3
\t\tLDA\t#^t1
\t\tLDA\t#^t2
\t\tLDA\t#^t3
\t\tRTL
t1\t\tDC.W\t1
t2\t\tDC.W\t2
t3\t\tDC.W\t3
\t\tENDP
\t\tEND
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main_seg(path: Path) -> tuple[bytes, bytes]:
    d, pos = path.read_bytes(), 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        n = pos + dn + 10
        if d[n + 1:n + 1 + d[n]].decode("latin-1") == "main":
            i = pos + dd
            ln = struct.unpack_from("<I", d, i + 1)[0]
            return d[i + 5:i + 5 + ln], d[i + 5 + ln:pos + bc]
        pos += bc
    return b"", b""


def records(tail: bytes) -> list[tuple[int, int]]:
    """(opcode, SUPER subtype or -1) for each record up to END."""
    out, i = [], 0
    while i < len(tail):
        op = tail[i]
        if op == 0x00:
            break
        if op == 0xF7:
            ln = struct.unpack_from("<I", tail, i + 1)[0]
            out.append((op, tail[i + 5]))
            i += 5 + ln
        elif op == 0xF5:
            out.append((op, -1))
            i += 7
        elif op == 0xF6:
            out.append((op, -1))
            i += 8
        else:
            out.append((op, -1))
            break
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-super-bank-") as t:
        tmp = Path(t)
        (tmp / "s.aii").write_text(SRC, encoding="ascii", newline="\n")
        subprocess.run([asm, "--no-branch-expand", "s.aii", "-o", "s.obj"], cwd=tmp,
                       capture_output=True, text=True, timeout=60)
        r = subprocess.run([lnk, "-E", "--load-file", "s.obj", "-o", "s.Load"], cwd=tmp,
                           capture_output=True, text=True, timeout=60)
        img, tail = main_seg(tmp / "s.Load") if (tmp / "s.Load").exists() else (b"", b"")
        check("links", r.returncode == 0 and bool(img), (r.stderr or "").strip()[-160:])
        recs = records(tail)
        check("no cRELOC record remains", all(op != 0xF5 for op, _ in recs), recs)
        subs = [st for op, st in recs if op == 0xF7]
        check("SUPER subtypes in order: RELOC3 ($01), then INTERSEG26 ($1B)",
              [s for s in subs if s != 0x00] == [0x01, 0x1B] and subs == sorted(subs), [hex(s) for s in subs])
        check("  image is $1C bytes", len(img) == 0x1C, hex(len(img)))
        if len(img) >= 0x1C:
            t1, t2, t3 = 0x16, 0x18, 0x1A    # 12 bytes DC.L, 9 bytes LDA, 1 RTL
            for k, (off, tgt) in enumerate(((0, t1), (4, t2), (8, t3))):
                check(f"  DC.L t{k+1}: offset in 3 bytes, zero fourth byte",
                      img[off:off + 4] == struct.pack("<I", tgt), img[off:off + 4].hex())
            for k, (off, tgt) in enumerate(((0x0D, t1), (0x10, t2), (0x13, t3))):
                check(f"  LDA #^t{k+1}: field holds the unshifted offset",
                      img[off:off + 2] == struct.pack("<H", tgt), img[off:off + 2].hex())
        listmgr_vs_tool028(asm, lnk, tmp)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


def listmgr_vs_tool028(asm: str, lnk: str, tmp: Path) -> None:
    """With the GS/OS tree and ROSETTA_GSOS_REFERENCE (a directory of shipped
    System 6.0.1 files holding TOOL028, or SYSTEM/TOOLS/TOOL028): listmgr.asm
    assembled with MPW's branch rule and linked as its makefile links it is
    byte-identical to TOOL028."""
    root = corpus_location.find_corpus()
    ref = os.environ.get("ROSETTA_GSOS_REFERENCE", "").strip()
    ship = None
    for cand in (Path(ref) / "TOOL028", Path(ref) / "SYSTEM" / "TOOLS" / "TOOL028") if ref else ():
        if cand.is_file():
            ship = cand
            break
    if not (root and ship):
        print("  SKIP  listmgr.asm vs TOOL028 (needs the GS/OS tree and ROSETTA_GSOS_REFERENCE)")
        return
    src = Path(root) / "GSToolbox" / "ListMgr" / "listmgr.asm"
    lib = Path(corpus_location.repo_root()) / "external" / "ORCA" / "Libraries"
    incs: list[str] = list(corpus_location.orca_utility_argument_flags(str(lib)))
    g = Path(root)
    # The corpus sweep's include order (gsos61 evidence/harness/corpus_sweep.py ORDER):
    # the toolbox call macros (_SelectMember ...) come from these macro folders.
    for d in (lib / "AInclude", lib / "AppleUtil", lib / "m2defs", g / "GS.OS" / "Common",
              g / "A.U.G" / "Finder", g / "GS.OS" / "NetBoot" / "Console", g / "GS.OS" / "NetBoot" / "Logon",
              g, g / "GSToolbox", Path(corpus_location.repo_root()) / "external" / "APW" / "AInclude",
              g / "GSFirmware", src.parent):
        if d.is_dir():
            incs += ["-I", str(d)]
    obj, out = tmp / "listmgr.obj", tmp / "Tool028"
    r = subprocess.run([asm, "--no-branch-expand", str(src), "-o", str(obj), *incs], cwd=tmp,
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0:
        print("        " + "\n        ".join(l for l in (r.stdout + r.stderr).splitlines() if "error" in l.lower())[:600])
    subprocess.run([lnk, "-E", "--load-file", str(obj), "-o", str(out), "-t", "TOL"],
                   capture_output=True, text=True, timeout=120)
    ours = out.read_bytes() if out.exists() else b""
    want = ship.read_bytes()
    diff = sum(1 for x, y in zip(ours, want) if x != y) + abs(len(ours) - len(want))
    check("listmgr.asm builds byte-identical to Apple's TOOL028", ours == want,
          f"{len(ours)} vs {len(want)} bytes, {diff} differ")


if __name__ == "__main__":
    sys.exit(main())
