#!/usr/bin/env python3
"""With no -lseg, MPW LinkIIGS makes one load segment per LOADNAME.  Ledger LNK-38.

A.U.G/Installer/MakeFile links six AsmIIGS objects with no -lseg.  The sources name their
load segments with `Seg 'Main'` / `SegAttr Static`, `Seg 'StartUp'` / `SegAttr Dynamic`, ...
Apple's Installer (A.U.G/Installer/Objects/Installer.Load and the shipped INSTALLER) has the
segments ~ExpressLoad, Main, ~direct, main, ~JumpTable, StartUp, Standard, Custom, BuildList,
Install: one per LOADNAME, the static ones first in the order they first place bytes, then the
jump table, then the dynamic ones.  `Main` and the library's `main` are different segments.
Each takes the KIND of its first input segment that places bytes.  linkiigs linked everything
into one segment `Main`.

Checks, on `m.obj d.obj u.obj` where m.aii (Seg 'Main') calls d.aii's dynamic entry
(Seg 'Dyn', SegAttr Dynamic) and u.aii's static one (Seg 'Util'):
  - segments: ~ExpressLoad, Main, Util, ~JumpTable, Dyn (-E) and Main, Util, ~JumpTable, Dyn;
  - Dyn's KIND has the dynamic bit and Main's and Util's do not;
  - one jump-table entry, Dyn+$0000;
  - Main's JSL to Util is relocated into Util (an INTERSEG, not a same-segment address);
  - control: the same three objects all in `Seg 'Main'` still link to one segment Main.
  - without --loadname-segments (linkiigs's default, ORCA objects) the three link to one segment.
The rule is MPW LinkIIGS's; mpwmake passes --loadname-segments for LinkIIGS lines.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

M = ("\t\tMACHINE\tM65816\n\t\tSEG\t'Main'\n\t\tSEGATTR\tSTATIC\n"
     "main\t\tPROC\n\t\tJSL\tdyncall\n\t\tJSL\tutil\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
D = ("\t\tMACHINE\tM65816\n\t\tSEG\t'Dyn'\n\t\tSEGATTR\tDYNAMIC\n"
     "dyncall\t\tPROC\tEXPORT\n\t\tNOP\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
U = ("\t\tMACHINE\tM65816\n\t\tSEG\t'Util'\n\t\tSEGATTR\tSTATIC\n"
     "util\t\tPROC\tEXPORT\n\t\tNOP\n\t\tNOP\n\t\tRTL\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(path: Path):
    """[(name, kind, segnum, body, records)] of a load file; body = the first LCONST's bytes."""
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
        out.append((name, kind, segnum, body, d[pos + dd:pos + bc]))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk38-") as tmp:
        cwd = Path(tmp)

        def asm(name: str, src: str) -> None:
            (cwd / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.aii", "-o", f"{name}.obj"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])

        def link(flags, objs):
            out = cwd / "o.load"
            if out.exists():
                out.unlink()
            r = subprocess.run([str(a.linkiigs), *flags, "--load-file", "--loadname-segments", *objs, "-o", "o.load", "-t", "S16"],
                               cwd=cwd, capture_output=True, text=True)
            return (segments(out) if out.exists() else []), (r.stdout + r.stderr).strip()[-160:]

        asm("m", M)
        asm("d", D)
        asm("u", U)
        for flags, want in ((["-E"], ["~ExpressLoad", "Main", "Util", "~JumpTable", "Dyn"]),
                            ([], ["Main", "Util", "~JumpTable", "Dyn"])):
            tag = "-E" if flags else "plain"
            segs, msg = link(flags, ["m.obj", "d.obj", "u.obj"])
            names = [s[0] for s in segs]
            check(f"{tag}: segments {', '.join(want)}", names == want, f"{names} {msg}")
            by = {s[0]: s for s in segs}
            ok = all(k in by for k in ("Main", "Util", "Dyn"))
            check(f"{tag}: Dyn is dynamic, Main and Util are static",
                  ok and by["Dyn"][1] & 0x8000 and not by["Main"][1] & 0x8000 and not by["Util"][1] & 0x8000,
                  str({k: "$%04X" % v[1] for k, v in by.items()}))
            jt = next((s for s in segs if s[1] & 0x1F == 2), None)
            entries = []
            if jt:
                body, k = jt[3], 8
                while k + 14 <= len(body) and struct.unpack_from("<H", body, k + 2)[0]:
                    entries.append(struct.unpack_from("<HI", body, k + 4))
                    k += 14
            check(f"{tag}: one jump-table entry, Dyn+$0000",
                  "Dyn" in by and entries == [(by["Dyn"][2], 0)], f"{entries}")
            # Main: JSL jt-entry (4) / JSL util (4) / RTL.  The second JSL's operand is Util+0.
            main_body = by["Main"][3] if "Main" in by else b""
            recs = by["Main"][4] if "Main" in by else b""
            check(f"{tag}: Main is 9 bytes and carries an inter-segment relocation",
                  len(main_body) == 9 and main_body[4] == 0x22 and
                  any(op in recs for op in (b"\xe3", b"\xf6", b"\xf7")),
                  f"len={len(main_body)} body={main_body.hex()}")
        # Control: one load name -> one segment.
        asm("d2", D.replace("'Dyn'", "'Main'").replace("DYNAMIC", "STATIC"))
        asm("u2", U.replace("'Util'", "'Main'"))
        out = cwd / "o.load"
        out.unlink()
        r = subprocess.run([str(a.linkiigs), "--load-file", "m.obj", "d.obj", "u.obj", "-o", "o.load",
                            "-t", "S16"], cwd=cwd, capture_output=True, text=True)
        n = len(segments(out)) if out.exists() else 0
        check("default (no --loadname-segments): one segment", n == 1, (r.stdout + r.stderr).strip()[-160:])
        segs, msg = link([], ["m.obj", "d2.obj", "u2.obj"])
        check("control: one LOADNAME links to one segment Main", [s[0] for s in segs] == ["Main"],
              f"{[s[0] for s in segs]} {msg}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
