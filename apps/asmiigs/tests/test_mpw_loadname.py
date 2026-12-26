#!/usr/bin/env python3
"""A PROC outside a SEG has the LOADNAME `main`.  Ledger ASM-103.

MPW AsmIIGS names the load segment an object segment goes into in its LOADNAME
field.  Apple's GSFirmware/Applesoft/Applesoft.obj (AsmIIGS, no SEG directive) has
one segment, ROMASOFT PROC, with LOADNAME `main` (space-padded), and LinkIIGS
named the load segment of Applesoft.rel `main` from it.  Installer.Load's load
segments Main, StartUp, Standard, Install ... are the `Seg 'name'` names of its
sources, and its `main` segment holds what no SEG named.

asmiigs wrote the segment's own name as its LOADNAME (`ROMASOFT`, `~MAIN`).

Checks (LOADNAME read from the object):
  - a PROC outside any SEG: `main`;
  - the leading implicit ~MAIN: `main`;
  - a `SEG 'Main'` section: `Main` (the section is the segment here);
  - an ORCA `START` segment keeps its own name (ORCA/M semantics are not MPW's);
  - (GS/OS tree present) APPLESOFT.aii: ROMASOFT's LOADNAME is Apple's `main`.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

failures: list[str] = []

PROC = "\t\tMACHINE\tM65816\nalpha\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
SEG = "\t\tMACHINE\tM65816\n\t\tSEG\t'Main'\nbeta\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
START = "\t\tMACHINE\tM65816\ngamma\t\tSTART\n\t\tRTL\n\t\tEND\n"


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def loadnames(path: Path) -> dict[str, str]:
    d, out, pos = path.read_bytes(), {}, 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        n = pos + dn + 10
        name = d[n + 1:n + 1 + d[n]].decode("latin-1")
        out[name] = d[pos + dn:pos + dn + 10].decode("latin-1")
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = str(Path(a.asmiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-loadname-") as t:
        tmp = Path(t)

        def obj(name: str, src: str) -> dict[str, str]:
            s, o = tmp / f"{name}.aii", tmp / f"{name}.obj"
            s.write_text(src, encoding="ascii", newline="\n")
            subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
            return loadnames(o) if o.exists() else {}

        p = obj("p", PROC)
        check("a PROC outside a SEG: LOADNAME `main`", p.get("alpha") == "main      ", p)
        check("the implicit ~MAIN: LOADNAME `main`", p.get("~MAIN") == "main      ", p)
        s = obj("s", SEG)
        check("SEG 'Main': LOADNAME `Main`", s.get("Main") == "Main      ", s)
        g = obj("g", START)
        check("ORCA START keeps its own name", g.get("gamma") == "gamma     ", g)

        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft.obj").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            o = tmp / "Applesoft.obj"
            subprocess.run([asm, str(d / "Applesoft.aii"), "-o", str(o)], capture_output=True,
                           text=True, timeout=120, cwd=d)
            apple = loadnames(d / "Applesoft.obj").get("ROMASOFT")
            ours = loadnames(o).get("ROMASOFT") if o.exists() else None
            check("APPLESOFT.aii: ROMASOFT's LOADNAME is Apple's", apple == "main      " and ours == apple,
                  f"apple {apple!r} ours {ours!r}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
