#!/usr/bin/env python3
"""Inside a macro, `SETA` reads a label's value.  Ledger ASM-104.

GSFirmware's FillTo macro (Firmware.macros.aii) computes the fill size as
`&PCadrs SETA *-Rel~Org+Bnk~Org`, where Rel~Org is a label at the top of
`MONITOR PROC ORG $FF7600`.  The macro preprocessor asked the assembler's symbol
callback for `Rel~Org`, and the callback looked only for the unscoped name; labels in
a PROC are stored under a scope key, so every label read 0 (`*` was right).  The
fill size came out negative, FillTo emitted nothing, and MONITOR assembled to $5C35
bytes where the source fills it to $89FE ($FF7600-$FFFFFD).

Checks:
  - in a macro, `SETA label` and `SETA label-label` give the label values, as
    outside a macro;
  - the FillTo pattern pads to the requested address;
  - (GS/OS tree present) GSFirmware/Monitor/Monitor.aii's MONITOR segment is filled
    to exactly $89FE bytes under the firmware branch policy and LASTWORD is 2.
"""
from __future__ import annotations

import argparse
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

SRC = """\t\tMACHINE\tM65816
\t\tMACRO
\t\tM1
\t\tLCLA\t&a
&a\t\tSETA\tRelD
\t\tDC.L\t&a
\t\tMEND
\t\tMACRO
\t\tM2
&b\t\tSETA\tRelD-RelB
\t\tDC.L\t&b
\t\tMEND
\t\tMACRO
\t\tFillTo\t&Addr
\t\tLCLA\t&PCadrs
\t\tLCLC\t&Here
\t\tLCLC\t&expr
&PCadrs\t\tSETA\t*-Rel~Org+Bnk~Org
&Here\t\tSETC\t&I2S(&PCAdrs)
&expr\t\tSETC\t&CONCAT('(',&Addr,')','-',&Here)
&PCadrs\t\tSETA\t&EVAL(&expr)
\tIF &PCadrs > 0 THEN
\t\tDCB.B\t&PCadrs,$EA
\tENDIF
\t\tMEND
Bnk~Org\t\tEQU\t$7600
MONITOR\t\tPROC\tORG $FF7600
Rel~Org:
RelB
\t\tDS\t$10
RelD
\t\tM1
\t\tM2
\t\tFillTo\t$7640
\t\tDC.B\t$AA
\t\tENDP
\t\tEND
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(path: Path) -> dict[str, tuple[int, bytes]]:
    d, out, pos = path.read_bytes(), {}, 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        ln = struct.unpack_from("<I", d, pos + 8)[0]
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        n = pos + dn + 10
        out[d[n + 1:n + 1 + d[n]].decode("latin-1")] = (ln, d[pos + dd:pos + bc])
        pos += bc
    return out


def image(body: bytes) -> bytes:
    """The segment's bytes from its CONST ($01-$DF), LCONST ($F2) and DS ($F1)
    records, skipping GLOBAL/LOCAL; stops at any other record."""
    out, i = bytearray(), 0
    while i < len(body):
        op = body[i]
        if 0x01 <= op <= 0xDF:
            out += body[i + 1:i + 1 + op]
            i += 1 + op
        elif op == 0xF2:
            n = struct.unpack_from("<I", body, i + 1)[0]
            out += body[i + 5:i + 5 + n]
            i += 5 + n
        elif op == 0xF1:
            out += bytes(struct.unpack_from("<I", body, i + 1)[0])
            i += 5
        elif op in (0xE6, 0xEF):    # GLOBAL / LOCAL: name, length(2), type, private
            i += 1 + 1 + body[i + 1] + 4
        else:
            break
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = str(Path(a.asmiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-seta-label-") as t:
        tmp = Path(t)
        (tmp / "s.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "s.aii", "-o", "s.obj"], cwd=tmp, capture_output=True, text=True, timeout=60)
        segs = segments(tmp / "s.obj") if (tmp / "s.obj").exists() else {}
        check("assembles", r.returncode == 0 and "MONITOR" in segs, (r.stderr + r.stdout).strip()[-200:])
        if "MONITOR" in segs:
            ln, body = segs["MONITOR"]
            data = image(body)
            check("  SETA RelD in a macro gives $FF7610",
                  data[0x10:0x14] == struct.pack("<I", 0xFF7610), data[0x10:0x14].hex())
            check("  SETA RelD-RelB in a macro gives $10",
                  data[0x14:0x18] == struct.pack("<I", 0x10), data[0x14:0x18].hex())
            check("  FillTo $7640 pads to $40, then $AA", ln == 0x41 and data[0x18:0x40] == b"\xea" * 0x28
                  and data[0x40:0x41] == b"\xaa", f"length {ln:#x}")

        root = corpus_location.find_corpus()
        fw = Path(root) / "GSFirmware" if root else None
        if not (fw and (fw / "Monitor" / "Monitor.aii").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            w = tmp / "GSFirmware"
            shutil.copytree(fw / "Monitor", w / "Monitor")
            for f in fw.glob("*.aii"):
                shutil.copy2(f, w / f.name)
            # This fixed-address firmware ends at the bank boundary. Expanding
            # its branches can wrap the PC and trip the cross-bank diagnostic.
            r = subprocess.run([asm, "--no-branch-expand", "Monitor.aii", "-o", "monitor.obj"], cwd=w / "Monitor",
                               capture_output=True, text=True, timeout=300)
            ms = segments(w / "Monitor" / "monitor.obj") if (w / "Monitor" / "monitor.obj").exists() else {}
            check("Monitor.aii assembles", r.returncode == 0 and "MONITOR" in ms, (r.stderr or "")[-200:])
            if "MONITOR" in ms:
                check("  MONITOR fills exactly $89FE bytes",
                      ms["MONITOR"][0] == 0x89FE, f"{ms['MONITOR'][0]:#x}")
                check("  LASTWORD is 2 bytes", ms.get("LASTWORD", (0,))[0] == 2)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
