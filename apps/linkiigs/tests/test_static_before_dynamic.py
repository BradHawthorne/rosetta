#!/usr/bin/env python3
"""Static load segments come before the ~JumpTable and the dynamic ones, whatever the -lseg order.  Ledger LNK-59.

GSToolbox/QDAux/MakeFile links

    -lseg MAINPart ...  -lseg:Dynamic Pictures ...  -lseg CopyBits ...
    -lseg:DYNAMIC SeedFill ...  -lseg:DYNAMIC PixelMap2Rgn ...

Apple's SYSTEM/TOOLS/TOOL018 has segments ~ExpressLoad, MAINPart, CopyBits, ~JumpTable, Pictures,
SeedFill, PixelMap2Rgn: the static CopyBits, declared after the dynamic Pictures, comes before it.
linkiigs kept the -lseg order (MAINPart, ~JumpTable, Pictures, CopyBits, ...); LNK-35 put the
table before the first dynamic segment, assuming every static one came earlier.

Checks, on `-lseg Main m.obj -lseg:dynamic Dyn d.obj -lseg Late l.obj` where Main calls Dyn's
entry:
  - (-E) segments ~ExpressLoad, Main, Late, ~JumpTable, Dyn; (plain) Main, Late, ~JumpTable, Dyn;
  - the jump-table entry names Dyn's segment number as written (after the move);
  - Late's bytes are intact;
  - with statics already first (`-lseg Main -lseg Late -lseg:dynamic Dyn`) the order is the same.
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
       "dyncall\t\tPROC\tEXPORT\n\t\tNOP\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
LATE = "\t\tMACHINE\tM65816\nlate\t\tPROC\n\t\tDC.B\t$5A,$A5\n\t\tENDP\n\t\tEND\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(path: Path):
    """[(name, kind, segnum, body)]; body = the bytes of the first LCONST record."""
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
    with tempfile.TemporaryDirectory(prefix="lnk59-") as tmp:
        cwd = Path(tmp)
        for name, src in (("m", MAIN), ("d", DYN), ("l", LATE)):
            (cwd / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.aii", "-o", f"{name}.obj"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])
        interleaved = ["-lseg", "Main", "m.obj", "-lseg:dynamic", "Dyn", "d.obj", "-lseg", "Late", "l.obj"]
        ordered = ["-lseg", "Main", "m.obj", "-lseg", "Late", "l.obj", "-lseg:dynamic", "Dyn", "d.obj"]
        for tag, flags, groups, want in (
                ("-E interleaved", ["-E"], interleaved, ["~ExpressLoad", "Main", "Late", "~JumpTable", "Dyn"]),
                ("plain interleaved", [], interleaved, ["Main", "Late", "~JumpTable", "Dyn"]),
                ("plain, statics first", [], ordered, ["Main", "Late", "~JumpTable", "Dyn"])):
            out = cwd / "o.load"
            if out.exists():
                out.unlink()
            r = subprocess.run([str(a.linkiigs), *flags, "--load-file", *groups, "-o", "o.load", "-t", "TOL"],
                               cwd=cwd, capture_output=True, text=True)
            segs = segments(out) if out.exists() else []
            names = [s[0] for s in segs]
            check(f"{tag}: segments {', '.join(want)}", names == want,
                  f"{names} {(r.stdout + r.stderr).strip()[-160:]}")
            jt = next((s for s in segs if s[1] & 0x1F == 2), None)
            dyn = next((s for s in segs if s[0] == "Dyn"), None)
            late = next((s for s in segs if s[0] == "Late"), None)
            entries = []
            if jt:
                body, k = jt[3], 8
                while k + 14 <= len(body) and struct.unpack_from("<H", body, k + 2)[0]:
                    entries.append(struct.unpack_from("<HI", body, k + 4))
                    k += 14
            check(f"{tag}: the jump-table entry names Dyn's segment number",
                  dyn is not None and entries == [(dyn[2], 0)], f"{entries} dyn={dyn[2] if dyn else None}")
            check(f"{tag}: Late's bytes intact", late is not None and late[3] == b"\x5a\xa5",
                  repr(late[3] if late else None))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
