#!/usr/bin/env python3
"""No relocation for a 16-bit offset into a bank-relative segment.  Ledger LNK-46.

A.U.G/Finder/Finder.make links `-lseg:$1100 FINDER ...`: the $0100 attribute
makes FINDER bank-relative, so the loader keeps its low 16 bits, and a 2-byte
unshifted reference to it needs no patch.  Apple's SYSTEM/FINDER has none:
no SUPER RELOC2 in FINDER (linkiigs wrote 4,765 sites, about 5,000 bytes), no
2-byte RELOC there, and no SUPER INTERSEG14 (2-byte, to segment 2) in VERIFY,
INFO, MATCH, ALERT or CODE (`pea |c1_pathname`).  A 3-byte or bank-byte
reference still needs its record.

Checks, linking Main (bank-relative or not) and Other, where Main has
`lda #here` (2-byte), `lda >here` (3-byte), `lda #^here` (bank byte) and
Other has `lda #there` and `lda >there` for a label of Main:
  - bank-relative: no 2-byte unshifted site targets Main; the 3-byte and the
    bank-byte sites in Main and Other's 3-byte site remain;
  - not bank-relative: the 2-byte sites are written (control);
  - both images hold the same bytes.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

MAIN = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\nmain\t\tPROC\tEXPORT\n\t\tEXPORT\there\n"
        "\t\tLDA\t#here\n\t\tLDA\t>here\n\t\tLDA\t#^here\nhere\t\tRTL\n\t\tENDP\n\t\tEND\n")
OTHER = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\nother\t\tPROC\n\t\tIMPORT\there\n"
         "\t\tLDA\t#here\n\t\tLDA\t>here\n\t\tRTL\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def sites(path: Path):
    """{segname: (lconst, [(size, shift, target_segnum or 0 for own)])} of a load file."""
    d, pos, out = path.read_bytes(), 0, {}
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        segnum = struct.unpack_from("<H", d, pos + 0x22)[0]
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        n = pos + dn + 10
        name = d[n + 1:n + 1 + d[n]].decode("latin-1")
        i, end, body, recs = pos + dd, pos + bc, b"", []
        while i < end and d[i] != 0:
            op = d[i]
            if op == 0xF2:
                ln = struct.unpack_from("<I", d, i + 1)[0]
                body = d[i + 5:i + 5 + ln]
                i += 5 + ln
            elif op == 0xF5:
                recs.append((d[i + 1], struct.unpack_from("<b", d, i + 2)[0], 0)); i += 7
            elif op == 0xF6:
                recs.append((d[i + 1], struct.unpack_from("<b", d, i + 2)[0], d[i + 5])); i += 8
            elif op == 0xE2:
                recs.append((d[i + 1], struct.unpack_from("<b", d, i + 2)[0], 0)); i += 11
            elif op == 0xE3:
                recs.append((d[i + 1], struct.unpack_from("<b", d, i + 2)[0],
                             struct.unpack_from("<H", d, i + 9)[0])); i += 15
            elif op == 0xF7:
                ln = struct.unpack_from("<I", d, i + 1)[0]
                st, k, stop = d[i + 5], i + 6, i + 5 + ln
                cnt = 0
                while k < stop:
                    c = d[k]; k += 1
                    if c & 0x80:
                        continue
                    cnt += c + 1; k += c + 1
                kind = ((2, 0, 0) if st == 0 else (3, 0, 0) if st == 1 else
                        (3, 0, st - 1) if st <= 13 else (2, 0, st - 13) if st <= 25 else (2, -16, st - 25))
                recs += [kind] * cnt
                i = stop
            else:
                break
        out[name] = (segnum, body, recs)
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk46-") as tmp:
        cwd = Path(tmp)
        for name, src in (("m", MAIN), ("o", OTHER)):
            (cwd / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.aii", "-o", f"{name}.obj"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])
        got = {}
        for tag, lseg in (("bankrel", "-lseg:$1100"), ("plain", "-lseg:$1000")):
            out = cwd / f"{tag}.load"
            r = subprocess.run([str(a.linkiigs), "--load-file", lseg, "Main", "m.obj", "-lseg:$1000", "Other",
                                "o.obj", "-o", out.name, "-t", "S16"], cwd=cwd, capture_output=True, text=True)
            s = sites(out) if out.exists() else {}
            check(f"{tag}: links Main and Other", r.returncode == 0 and "Main" in s and "Other" in s,
                  (r.stdout + r.stderr).strip()[-160:])
            got[tag] = s
        b, p = got.get("bankrel", {}), got.get("plain", {})
        if "Main" in b and "Other" in b and "Main" in p and "Other" in p:
            mnum = b["Main"][0]
            to_main16 = lambda s: ([x for x in s["Main"][2] if x[:2] == (2, 0) and x[2] in (0, mnum)] +
                                   [x for x in s["Other"][2] if x[:2] == (2, 0) and x[2] == mnum])
            check("bankrel: no 2-byte unshifted site targets Main", to_main16(b) == [], f"{to_main16(b)}")
            keep = lambda s: (sum(1 for x in s["Main"][2] if x[0] == 3) >= 1 and
                              sum(1 for x in s["Main"][2] if x[1] == -16) >= 1 and
                              sum(1 for x in s["Other"][2] if x[0] == 3) >= 1)
            check("bankrel: the 3-byte, bank-byte and Other's 3-byte sites remain", keep(b),
                  f"Main {b['Main'][2]} Other {b['Other'][2]}")
            check("plain: the 2-byte sites are written (control)", len(to_main16(p)) == 2, f"{to_main16(p)}")
            check("both images hold the same bytes",
                  b["Main"][1] == p["Main"][1] and b["Other"][1] == p["Other"][1],
                  f"{b['Main'][1].hex()} / {p['Main'][1].hex()}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
