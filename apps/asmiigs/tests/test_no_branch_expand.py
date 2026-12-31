#!/usr/bin/env python3
"""`--no-branch-expand` is MPW AsmIIGS's branch rule through every pass.  Ledger ASM-105.

MPW AsmIIGS never grows a branch: a Bcc/BRA is two bytes, and only a branch out of
range in the final layout is an error.  asmiigs's --no-branch-expand promised that,
but pass 1 still reserved 5 bytes for every forward branch and its out-of-range path
still chose the long form, so the provisional layout was the expanding one and the
final pass reported in-range branches as errors -- GSFirmware Monitor: 100 errors.
In the default (expanding) mode, Monitor's `BEQ GETNUM` and `BPL X_LF` stay long, and
every entry point after them sits 2-3 bytes past the address Apple annotated.

Checks:
  - a forward branch whose target is 120 bytes away assembles to 2 bytes;
  - a forward branch 200 bytes away is an error that names the range;
  - (GS/OS tree present) Monitor.aii with the flag: MONITOR is $89FE bytes, and every
    `LABEL EQU * ;Maintained entry point $XXXX` in autostart.aii lands on its address;
  - (GS/OS tree present) APPLESOFT.aii with the flag, linked -E, is byte-identical to
    Apple's Applesoft.rel.
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def src(gap: int) -> str:
    return (f"\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tBEQ\tfar\n\t\tDS\t{gap}\nfar\t\tRTL\n"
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
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-nbe-") as t:
        tmp = Path(t)
        (tmp / "n.aii").write_text(src(120), encoding="ascii", newline="\n")
        r = subprocess.run([asm, "--no-branch-expand", "n.aii", "-o", "n.obj"], cwd=tmp,
                           capture_output=True, text=True, timeout=60)
        ln = seg_len(tmp / "n.obj", "main") if (tmp / "n.obj").exists() else None
        check("120-byte forward branch: 2 bytes (segment 2+120+1)", r.returncode == 0 and ln == 123,
              f"rc={r.returncode} len={ln} {(r.stderr or '').strip()[-120:]}")
        (tmp / "f.aii").write_text(src(200), encoding="ascii", newline="\n")
        r = subprocess.run([asm, "--no-branch-expand", "f.aii", "-o", "f.obj"], cwd=tmp,
                           capture_output=True, text=True, timeout=60)
        msg = r.stdout + r.stderr
        check("200-byte forward branch: an out-of-range error", r.returncode != 0 and "out of range" in msg,
              msg.strip()[-160:])

        root = corpus_location.find_corpus()
        fw = Path(root) / "GSFirmware" if root else None
        if not (fw and (fw / "Monitor" / "Monitor.aii").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            w = tmp / "GSFirmware"
            shutil.copytree(fw / "Monitor", w / "Monitor")
            for f in fw.glob("*.aii"):
                shutil.copy2(f, w / f.name)
            md = w / "Monitor"
            r = subprocess.run([asm, "--no-branch-expand", "Monitor.aii", "-o", "m.obj", "-l", "m.lst"],
                               cwd=md, capture_output=True, text=True, timeout=300)
            check("Monitor.aii assembles with --no-branch-expand", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-160:])
            ln = seg_len(md / "m.obj", "MONITOR") if (md / "m.obj").exists() else None
            check("  MONITOR is $89FE bytes ($FF7600-$FFFFFD)", ln == 0x89FE, f"{ln:#x}" if ln else "none")
            lines = (md / "m.lst").read_text(errors="replace").splitlines() if (md / "m.lst").exists() else []
            ann = re.compile(r"^\s*\d+\s+(\S+)\s+EQU\s+\*\s*;\s*Maintained entry point \$([0-9A-Fa-f]{4})")
            addr = re.compile(r"^\s*\d*\s+FF([0-9A-F]{4}) [0-9A-F]{2}")
            good = bad = 0
            for i, line in enumerate(lines):
                m = ann.match(line)
                if not m:
                    continue
                for nxt in lines[i + 1:i + 12]:
                    x = addr.match(nxt)
                    if x:
                        if int(x.group(1), 16) == int(m.group(2), 16):
                            good += 1
                        else:
                            bad += 1
                            print(f"        {m.group(1)}: annotated ${m.group(2)}, at ${x.group(1)}")
                        break
            check("  every 'Maintained entry point' lands on its annotated address",
                  good >= 60 and bad == 0, f"{good} match, {bad} differ")

            ad = fw / "Applesoft"
            source = ad / "APPLESOFT.aii"
            if not source.is_file():
                source = ad / "Applesoft.aii"
            r = subprocess.run([asm, "--no-branch-expand", str(source), "-o", str(tmp / "as.obj")],
                               cwd=ad, capture_output=True, text=True, timeout=300)
            subprocess.run([lnk, "-E", "--load-file", str(tmp / "as.obj"), "-o", str(tmp / "as.rel")],
                           capture_output=True, text=True, timeout=120)
            ours = (tmp / "as.rel").read_bytes() if (tmp / "as.rel").exists() else b""
            check("APPLESOFT.aii with --no-branch-expand links byte-identical to Applesoft.rel",
                  ours == (ad / "Applesoft.rel").read_bytes(), f"{len(ours)} bytes")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
