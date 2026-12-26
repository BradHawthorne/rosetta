#!/usr/bin/env python3
"""A segment's name is a label, and a private segment's name stays in its file.
Ledger LNK-23.

MPW AsmIIGS writes a PROC as an OMF segment with the private bit in KIND
($4000) and addresses the module through its own segment name: the one MPW
object kept in the GS/OS tree, GSFirmware/Applesoft/Applesoft.obj, has segment
ROMASOFT (KIND $4000, ORG $D000), no GLOBAL records, and 741 LEXPR records of
the form `PushLabel ROMASOFT, Value n, Add`.  Apple linked it with
`LinkIIgs Applesoft.obj -o Applesoft.rel` and `MakeBinIIgs Applesoft.rel -o
Applesoft`; both outputs are in the tree.  linkiigs failed with 741 x
"Undefined symbol 'ROMASOFT'".

The OMF private attribute limits a segment's name to its own object file, so
several files can each have a private segment of the same name (GS/OS
does this: DirectConnect, MIDI and Namer CDEVs each have `main proc`, ATalk's
three sources each have `disp_table proc`).

Checks (synthetic OMF v2 objects, the same layout Apple's tools wrote):
  - a reference to the file's own private segment resolves to that segment;
  - two files with a private segment `tab` each resolve `tab` to their own;
  - a non-private segment's name resolves from another file;
  - a private segment's name does not resolve from another file (undefined);
  - an exported symbol of the same name still wins over a segment name.
And, when the GS/OS tree is present (else this part reports SKIP), linking
Apple's Applesoft.obj and converting it gives exactly Apple's 10240-byte
Applesoft; the linked segment keeps ORG $D000 / length $2800 and has no
relocation records (ledger LNK-24: a fixed-address image).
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

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def pstr(s: str) -> bytes:
    return bytes([len(s)]) + s.encode("ascii")


def lconst(data: bytes) -> bytes:
    return b"\xF2" + struct.pack("<I", len(data)) + data


def lexpr_label(label: str, add: int, size: int = 2) -> bytes:
    """$F3 LEXPR: PushLabel label, Value add, Add, End."""
    return (b"\xF3" + bytes([size]) + b"\x83" + pstr(label) +
            b"\x81" + struct.pack("<I", add) + b"\x01\x00")


def global_rec(name: str, private: int = 0) -> bytes:
    """$E6 GLOBAL at the current location: name, length 0, type 'N', private."""
    return b"\xE6" + pstr(name) + struct.pack("<H", 0) + b"N" + bytes([private])


def segment(name: str, body: list[bytes], length: int, kind: int, segnum: int) -> bytes:
    """One OMF v2 segment (numlen 4, labels as Pascal strings), as MPW wrote it."""
    data = b"".join(body) + b"\x00"
    dispname = 0x2C
    head_names = b"main      " + pstr(name)
    dispdata = dispname + len(head_names)
    bytecnt = dispdata + len(data)
    hdr = struct.pack("<IIIBBBBIHHIIBBHIHH", bytecnt, 0, length, 0, 0, 4, 2,
                      0x10000, kind, 0, 0, 0, 0, 0, segnum, 0, dispname, dispdata)
    assert len(hdr) == dispname
    return hdr + head_names + data


def obj(*segs: bytes) -> bytes:
    return b"".join(segs)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--makebiniigs", required=True, help="scripts/makebiniigs.py")
    a = ap.parse_args()
    link = Path(a.linkiigs).resolve()
    mbin = Path(a.makebiniigs).resolve()

    with tempfile.TemporaryDirectory(prefix="seglabel_") as t:
        tmp = Path(t)

        def run_link(out: str, *objs: str):
            p = tmp / out
            if p.exists():
                p.unlink()
            r = subprocess.run([str(link), *objs, "-o", out, "--format", "binary"],
                               cwd=tmp, capture_output=True, text=True, timeout=60)
            return r, (p.read_bytes() if p.exists() else b"")

        def detail(r):
            return f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-160:]!r}"

        # File A: private `tab` = [word -> tab+2][AA AA]; file B: private `tab`
        # = [word -> tab+2][BB BB].  Each is 4 bytes; A links first at 0, B at 4.
        def tabfile(marker: int) -> bytes:
            return obj(segment("tab", [lexpr_label("tab", 2), lconst(bytes([marker]) * 2)],
                               4, 0x4000, 1))
        (tmp / "a.obj").write_bytes(tabfile(0xAA))
        (tmp / "b.obj").write_bytes(tabfile(0xBB))

        print("a private segment's name resolves inside its own file")
        r, d = run_link("one.bin", "a.obj")
        check("own private segment: word = tab+2 = $0002",
              r.returncode == 0 and d[:4] == b"\x02\x00\xAA\xAA", f"{detail(r)} bytes={d[:8].hex()}")

        r, d = run_link("two.bin", "a.obj", "b.obj")
        check("two files, each private `tab` resolves to its own (A $0002, B $0006)",
              r.returncode == 0 and d[:8] == b"\x02\x00\xAA\xAA\x06\x00\xBB\xBB",
              f"{detail(r)} bytes={d[:8].hex()}")

        print("\nacross files")
        # C: non-private segment `pub` (2 bytes CC CC); D: segment `user` = word -> pub.
        (tmp / "c.obj").write_bytes(obj(segment("pub", [lconst(b"\xCC\xCC")], 2, 0x0000, 1)))
        (tmp / "d.obj").write_bytes(obj(segment("user", [lexpr_label("pub", 0)], 2, 0x0000, 1)))
        r, d = run_link("pub.bin", "c.obj", "d.obj")
        check("non-private segment name resolves from another file (pub = $0000)",
              r.returncode == 0 and d[:4] == b"\xCC\xCC\x00\x00", f"{detail(r)} bytes={d[:8].hex()}")

        (tmp / "e.obj").write_bytes(obj(segment("priv", [lconst(b"\xEE\xEE")], 2, 0x4000, 1)))
        (tmp / "f.obj").write_bytes(obj(segment("user", [lexpr_label("priv", 0)], 2, 0x0000, 1)))
        r, d = run_link("priv.bin", "e.obj", "f.obj")
        check("private segment name does NOT resolve from another file",
              r.returncode != 0 and "priv" in (r.stdout + r.stderr), detail(r))

        print("\nan exported symbol still wins over a segment name")
        # G: segment `tab` (2 bytes 11 11), then segment `other` exporting `tab`
        # at its start (22 22); H: segment `user` = word -> tab.  The GLOBAL wins.
        (tmp / "g.obj").write_bytes(obj(
            segment("tab", [lconst(b"\x11\x11")], 2, 0x0000, 1),
            segment("other", [global_rec("tab"), lconst(b"\x22\x22")], 2, 0x0000, 2)))
        (tmp / "h.obj").write_bytes(obj(segment("user", [lexpr_label("tab", 0)], 2, 0x0000, 1)))
        r, d = run_link("glob.bin", "g.obj", "h.obj")
        check("GLOBAL `tab` (at $0002) wins over segment `tab` ($0000)",
              r.returncode == 0 and d[:6] == b"\x11\x11\x22\x22\x02\x00", f"{detail(r)} bytes={d[:8].hex()}")

        print("\nApple's MPW Applesoft.obj, linked and converted")
        root = corpus_location.find_corpus()
        src = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (src and (src / "Applesoft.obj").is_file() and (src / "Applesoft").is_file()):
            print("  SKIP  GS/OS tree not present (" + corpus_location.missing_message(False).splitlines()[0] + ")")
        else:
            r = subprocess.run([str(link), str(src / "Applesoft.obj"), "-o", "Applesoft.rel"],
                               cwd=tmp, capture_output=True, text=True, timeout=120)
            check("linkiigs links Applesoft.obj", r.returncode == 0, detail(r))
            r2 = subprocess.run([sys.executable, str(mbin), "Applesoft.rel", "-o", "Applesoft"],
                                cwd=tmp, capture_output=True, text=True, timeout=120)
            out = tmp / "Applesoft"
            want = (src / "Applesoft").read_bytes()
            got = out.read_bytes() if out.exists() else b""
            # LNK-23: the 741 references resolve.  LNK-24: the segment is
            # ORG $D000, so the output keeps that ORG, starts there and carries
            # no relocation records -- the whole converted file is Apple's.
            first = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), None)
            check("MakeBinIIgs output equals Apple's Applesoft (10240 bytes, 741 label refs)",
                  r.returncode == 0 and got == want,
                  f"mb rc={r2.returncode} len {len(got)}, first diff at {first}")
            rel = (tmp / "Applesoft.rel").read_bytes()
            org = int.from_bytes(rel[24:28], "little")
            length = int.from_bytes(rel[8:12], "little")
            check("the linked segment keeps ORG $D000 and length $2800 (Apple's `main`)",
                  org == 0xD000 and length == 0x2800, f"org=${org:X} length=${length:X}")
            dump = link.parent.parent / "dumpiigs" / ("dumpiigs" + link.suffix)
            if not dump.exists():
                # Multi-config generators (Visual Studio) put linkiigs in
                # apps/linkiigs/<Config>/ and dumpiigs in apps/dumpiigs/<Config>/.
                dump = (link.parent.parent.parent / "dumpiigs" / link.parent.name /
                        ("dumpiigs" + link.suffix))
            d = subprocess.run([str(dump),
                                str(tmp / "Applesoft.rel")], capture_output=True, text=True, timeout=60)
            relocs = sum(1 for ln in d.stdout.splitlines() if "RELOC" in ln)
            check("no relocation records in the fixed-address image (Apple's has none)",
                  d.returncode == 0 and relocs == 0, f"relocs={relocs}")

    print()
    if failures:
        print(f"FAIL: segment_name_label - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: segment_name_label")
    return 0


if __name__ == "__main__":
    sys.exit(main())
