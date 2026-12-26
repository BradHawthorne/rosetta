#!/usr/bin/env python3
"""~JumpTable entries are numbered in the order of their references.  Ledger LNK-47.

A.U.G/Finder/Main.aii FinderShutDown disposes the About window's handles,
which live in ABOUT, a dynamic segment:

        lda finderVersionHandle+2 / pha / lda finderVersionHandle / pha
        lda systemVersionHandle+2 / pha / lda systemVersionHandle / pha

Apple's FINDER gives them jump-table entries in that order (ABOUT+$2BE, +$2BC,
+$2C6, +$2C4).  linkiigs collected a segment's interseg records before its
extern references, so the two `+2` references took the first two entries
(+$2BE, +$2C6, +$2BC, +$2C4): two swapped operand pairs in FINDER and two
swapped entries in ~JumpTable.

Checks, on `-lseg Main m.obj -lseg:dynamic Dyn d.obj` where Main loads
X+2, X, Y+2, Y and Dyn holds pad (3 bytes), X (dc.l), Y (dc.l):
  - four entries, in reference order: Dyn+5, Dyn+3, Dyn+9, Dyn+7;
  - Main's four operands address the entries' JSLs (entry + 10), in order.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

MAIN = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\nmain\t\tPROC\n\t\tIMPORT\tX\n\t\tIMPORT\tY\n"
        "\t\tLDA\tX+2\n\t\tLDA\tX\n\t\tLDA\tY+2\n\t\tLDA\tY\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
DYN = ("\t\tMACHINE\tM65816\n"
       "pad\t\tPROC\n\t\tNOP\n\t\tNOP\n\t\tRTL\n\t\tENDP\n"
       "data\t\tPROC\n\t\tEXPORT\tX\n\t\tEXPORT\tY\nX\t\tDC.L\t0\nY\t\tDC.L\t0\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(path: Path):
    """[(name, kind, segnum, body)] of a load file; body = the LCONST bytes of the first data record."""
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
    with tempfile.TemporaryDirectory(prefix="lnk47-") as tmp:
        cwd = Path(tmp)
        for name, src in (("m", MAIN), ("d", DYN)):
            (cwd / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.aii", "-o", f"{name}.obj"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])
        r = subprocess.run([str(a.linkiigs), "--load-file", "-lseg", "Main", "m.obj",
                            "-lseg:dynamic", "Dyn", "d.obj", "-o", "o.load", "-t", "S16"],
                           cwd=cwd, capture_output=True, text=True)
        out = cwd / "o.load"
        segs = segments(out) if out.exists() else []
        check("links", r.returncode == 0 and bool(segs), (r.stdout + r.stderr).strip()[-160:])
        jt = next((s for s in segs if s[1] & 0x1F == 2), None)
        dyn = next((s for s in segs if s[0] == "Dyn"), None)
        mn = next((s for s in segs if s[0] == "Main"), None)
        entries, offs = [], []
        if jt:
            body, k = jt[3], 8
            while k + 14 <= len(body) and struct.unpack_from("<H", body, k + 2)[0]:
                entries.append(struct.unpack_from("<HI", body, k + 4))
                offs.append(k)
                k += 14
        dn = dyn[2] if dyn else None
        check("entries in reference order: Dyn+5, Dyn+3, Dyn+9, Dyn+7",
              entries == [(dn, 5), (dn, 3), (dn, 9), (dn, 7)], f"{entries} dyn={dn}")
        ops = [struct.unpack_from("<H", mn[3], 1 + 3 * i)[0] for i in range(4)] if mn and len(mn[3]) >= 12 else []
        # an operand addresses its entry's JSL, 10 bytes into the entry
        check("Main's operands address the entries' JSLs in order", ops == [o + 10 for o in offs] and len(ops) == 4,
              f"ops={[hex(o) for o in ops]} entries at {[hex(o) for o in offs]}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
