#!/usr/bin/env python3
"""An -lseg group keeps declaration order; an input's own ORG ahead of the packed position is kept.  Ledger LNK-56.

GS.OS/OS/InitManager/Init1.Src opens with a header PROC placed just below the code:

    init_1_header  PROC  org init_1_org-header_length      ; header_length equ $30
                   DC.W  init_1_end-init_1_start
                   DC.L  init_1_org
                   ...  (37 bytes in all)
    init_1_start   PROC  org init_1_org
    ...
    init_1_dummy   PROC  org init_1_org+$100
    ...
    init_1_end     PROC

and GS.OS/MakeFiles/make.os links it `-lseg init.1 init1.obj`.  Apple's Disk_1 SYSTEM/GS.OS
holds that header as 37 bytes and zeros up to $30, then init_1_start's code: the ORG gap is
filled, and the header's first word is $00E4, init_1_end-init_1_start by the ORG addresses.
linkiigs packed a load segment's inputs end to end, so the packed distance from init_1_start
to init_1_end no longer matched the ORG distance, the expression failed the layout check
(status -5), and the scm link stopped.

Apple's linker keeps the group in declaration order, so the guard that follows init_1_end,
`init_1_dummy PROC org init_1_max, skip`, adds nothing; linkiigs sorted ORG'd inputs first,
which put the guard ahead of the code.

Checks (one -lseg, declared H S R D E G: H PROC ORG $1000, 5 bytes; S PROC ORG $1010, 4 bytes;
R a plain PROC, 2 bytes; D PROC ORG $1018, 1 byte; E an empty PROC; G an empty PROC ORG $1100,
the guard):
  * the link succeeds;
  * S's code starts at offset $10 of the load segment, the gap zero-filled;
  * R, declared after S, follows it at $14 (sorted by ORG it came after D);
  * D's byte is at offset $18;
  * the trailing guard adds nothing: the load segment is $19 bytes;
  * `DC.W E-S` in H spans S, R, the gap and D: 9;
  * inputs with no ORG still pack end to end (a second -lseg of two plain PROCs).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        MACHINE M65816\n"
       "H       PROC    ORG $1000\n"
       "        IMPORT  S,E\n"
       "        DC.W    E-S\n"
       "        DC.B    $AA,$BB,$CC\n"
       "        ENDP\n"
       "S       PROC    ORG $1010\n"
       "        lda     #$5555\n"
       "        rtl\n"
       "        ENDP\n"
       "R       PROC\n"
       "        DC.B    $E1,$E2\n"
       "        ENDP\n"
       "D       PROC    ORG $1018\n"
       "        DC.B    $77\n"
       "        ENDP\n"
       "E       PROC\n"
       "        ENDP\n"
       "G       PROC    ORG $1100\n"
       "        ENDP\n"
       "P1      PROC\n"
       "        DC.B    $11,$12,$13\n"
       "        ENDP\n"
       "P2      PROC\n"
       "        DC.B    $21,$22\n"
       "        ENDP\n"
       "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(data: bytes) -> dict[str, bytes]:
    """name -> code (LCONST/CONST data, other records skipped) of each OMF v2 segment."""
    out, pos = {}, 0
    while pos + 0x2C <= len(data):
        bytecnt = struct.unpack_from("<I", data, pos)[0]
        if bytecnt == 0:
            break
        dispname, dispdata = struct.unpack_from("<HH", data, pos + 0x28)
        n = data[pos + dispname + 10]
        name = data[pos + dispname + 11:pos + dispname + 11 + n].decode("latin-1")
        p, end, code = pos + dispdata, pos + bytecnt, bytearray()
        while p < end and data[p] != 0:
            op = data[p]
            if op == 0xF2:
                k = struct.unpack_from("<I", data, p + 1)[0]
                code += data[p + 5:p + 5 + k]
                p += 5 + k
            elif op <= 0xDF:
                code += data[p + 1:p + 1 + op]
                p += 1 + op
            else:
                break
        out[name] = bytes(code)
        pos += bytecnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-orggap-") as t:
        tmp = Path(t)
        (tmp / "g.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "g.aii", "-o", "g.obj"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        r = subprocess.run([lnk, "-x", "-o", "g.lnk",
                            "-lseg", "INIT", "g.obj(H)", "g.obj(S)", "g.obj(R)", "g.obj(D)",
                            "g.obj(E)", "g.obj(G)",
                            "-lseg", "PLAIN", "g.obj(P1)", "g.obj(P2)"],
                           cwd=tmp, capture_output=True, text=True)
        check("links", r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])
        segs = segments((tmp / "g.lnk").read_bytes()) if (tmp / "g.lnk").is_file() else {}
        init, plain = segs.get("INIT", b""), segs.get("PLAIN", b"")
        check("S's code at offset $10", init[0x10:0x14] == bytes.fromhex("a955556b"), init.hex())
        check("the gap is zero-filled", init[5:0x10] == bytes(11), init[5:0x10].hex())
        check("R, declared after S, follows it", init[0x14:0x16] == b"\xe1\xe2", init[0x14:0x16].hex())
        check("D's byte at offset $18", init[0x16:0x19] == bytes(2) + b"\x77", init[0x16:0x19].hex())
        check("the trailing guard adds nothing: $19 bytes", len(init) == 0x19, hex(len(init)))
        check("DC.W E-S spans S, the gap and D: 9", init[0:2] == b"\x09\x00", init[0:2].hex())
        check("no ORG: inputs pack end to end", plain == bytes.fromhex("1112132122"), plain.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
