#!/usr/bin/env python3
"""The ~JumpTable holds only calls from other load segments, and sits before the dynamic ones.  Ledger LNK-35.

GSToolbox/MenuMgr/Makefile links
    -lseg MainTool MenuMgr.asm.obj WCM.asm.obj -lseg:dynamic PopUpProc PopUpProc.asm.obj
Apple's SYSTEM/TOOLS/TOOL015 has segments ~ExpressLoad, MainTool, ~JumpTable, PopUpProc,
and its jump table has ONE entry (PopUpProc+$056C).  linkiigs gave MainTool and
PopUpProc Apple's exact lengths, but wrote 34 entries (every reference INTO the
dynamic segment, including PopUpProc's references to itself, which are plain
same-segment relocations) and put the table last.  All 10 shipped files with a
jump table (TOOL015/016/018, START, INSTALLER, ...) place it after every static
segment and before every dynamic one.

Checks, on `-lseg Main m.obj -lseg:dynamic Dyn d.obj` where Main calls Dyn's entry
and Dyn's two PROCs call and address each other:
  - segments: ~ExpressLoad, Main, ~JumpTable, Dyn;
  - one jump-table entry: Dyn's segment number, offset of the called PROC;
  - (-E and plain) the same, without ~ExpressLoad.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

MAIN = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tJSL\tdyncall\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
DYN = ("\t\tMACHINE\tM65816\n"
       "pad\t\tPROC\n\t\tNOP\n\t\tNOP\n\t\tRTL\n\t\tENDP\n"
       "dyncall\t\tPROC\tEXPORT\n\t\tJSL\thelper\n\t\tLDA\t#helper\n\t\tRTL\n\t\tENDP\n"
       "helper\t\tPROC\n\t\tJSL\tpad\n\t\tRTL\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(path: Path):
    """[(name, kind, segnum, body)] of a load file; body = the LCONST/CONST bytes of the first data record."""
    d, pos, out = path.read_bytes(), 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        kind = struct.unpack_from("<H", d, pos + 0x14)[0]
        segnum = struct.unpack_from("<H", d, pos + 0x22)[0]
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        n = pos + dn + 10
        name = d[n + 1:n + 1 + d[n]].decode("latin-1")
        i = pos + dd
        body = b""
        if d[i] == 0xF2:
            ln = struct.unpack_from("<I", d, i + 1)[0]
            body = d[i + 5:i + 5 + ln]
        out.append((name, kind, segnum, body))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk35-") as tmp:
        cwd = Path(tmp)
        for name, src in (("m", MAIN), ("d", DYN)):
            (cwd / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.aii", "-o", f"{name}.obj"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])
        for flags, want in ((["-E"], ["~ExpressLoad", "Main", "~JumpTable", "Dyn"]),
                            ([], ["Main", "~JumpTable", "Dyn"])):
            tag = "-E" if flags else "plain"
            out = cwd / "o.load"
            if out.exists():
                out.unlink()
            r = subprocess.run([str(a.linkiigs), *flags, "--load-file", "-lseg", "Main", "m.obj",
                                "-lseg:dynamic", "Dyn", "d.obj", "-o", "o.load", "-t", "TOL"],
                               cwd=cwd, capture_output=True, text=True)
            segs = segments(out) if out.exists() else []
            names = [s[0] for s in segs]
            check(f"{tag}: segments {', '.join(want)}", names == want,
                  f"{names} {(r.stdout + r.stderr).strip()[-160:]}")
            jt = next((s for s in segs if s[1] & 0x1F == 2), None)
            dyn = next((s for s in segs if s[0] == "Dyn"), None)
            entries = []
            if jt:
                body, k = jt[3], 8
                while k + 14 <= len(body) and struct.unpack_from("<H", body, k + 2)[0]:
                    entries.append(struct.unpack_from("<HI", body, k + 4))
                    k += 14
            # dyncall follows pad (NOP NOP RTL = 3 bytes) in Dyn
            check(f"{tag}: one jump-table entry, Dyn+$0003",
                  dyn is not None and entries == [(dyn[2], 3)], f"{entries} dyn={dyn[2] if dyn else None}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
