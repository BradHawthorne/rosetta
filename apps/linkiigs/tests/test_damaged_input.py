#!/usr/bin/env python3
"""A damaged object must not link to an empty program.  Ledger LNK-05.

`liblink_omf_file_read_mem()` walked segments with
`if (bytecnt < 48 || p + bytecnt > end) break;` -- breaking **without** setting
`has_error`, so a corrupt file came back as a valid file with a silently
shortened segment list.  And nothing on the linker side looked at `has_error`:
grepping for it across `apps/linkiigs/` found exactly one hit, inside
`link_get_error()`, which `main.c` never calls.

So four different damaged inputs each produced **rc=0 and a 63-byte image**
holding only the empty `~MAIN` segment.  The program was gone and nothing said
so -- the worst shape a linker failure can take, because the output looks like a
successful build.

The fifth case is the one the header check cannot see: a file cut *mid-segment*
leaves fewer than 48 bytes after the last complete segment, so the loop ends
normally and the truncation is indistinguishable from "no more segments".  An
OMF file is a sequence of segments with nothing after them, so trailing bytes
are themselves the evidence.

The final assertion -- that an undamaged object still links -- is what keeps the
guard from being satisfied by rejecting everything.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        LONGA ON\n"
       "OSEG    START\n"
       "        ORG $1000\n"
       "ofunc   LDA #$01\n"
       "        DC.L ofunc\n"
       "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "linkiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk05_"))
    (tmp / "org.s").write_text(SRC)
    r = subprocess.run([args.asmiigs, "org.s", "-o", "org.omf"],
                       capture_output=True, text=True, cwd=tmp)
    if r.returncode != 0:
        print(f"FAIL: assembling the fixture -> rc={r.returncode}\n{r.stdout}{r.stderr}")
        return 1
    good = (tmp / "org.omf").read_bytes()

    # -- the four damaged shapes ------------------------------------------
    (tmp / "trunc.omf").write_bytes(good[:100])          # cut mid-segment
    (tmp / "zero.omf").write_bytes(b"\x00" * 128)        # all zeroes
    d = bytearray(good); struct.pack_into("<I", d, 0, 0xFFFFFFF0)
    (tmp / "bigbc.omf").write_bytes(bytes(d))            # absurd BYTECNT
    d = bytearray(good); struct.pack_into("<H", d, 40, 0xFFFF)
    (tmp / "baddn.omf").write_bytes(bytes(d))            # DISPNAME past the end

    def link(name: str):
        out = tmp / "out.omf"
        if out.exists():
            out.unlink()
        r = subprocess.run([args.linkiigs, name, "-o", "out.omf"],
                           capture_output=True, text=True, cwd=tmp)
        return r, (out.stat().st_size if out.exists() else None)

    print("LNK-05: each damaged input is refused, loudly, with no output")
    for name in ("trunc.omf", "zero.omf", "bigbc.omf", "baddn.omf"):
        r, size = link(name)
        text = r.stdout + r.stderr
        check(f"{name} exits non-zero", r.returncode != 0, f"rc={r.returncode}")
        check(f"  ...and writes no output", size is None,
              f"wrote {size} bytes" if size is not None else "")
        check(f"  ...and says why", "error" in text.lower(),
              text.strip().splitlines()[-1][:80] if text.strip() else "(silent)")

    print("\nLNK-05: an undamaged object still links")
    r, size = link("org.omf")
    check("valid input exits 0", r.returncode == 0, f"rc={r.returncode}")
    # LNK-24/LNK-27: a fixed image at the ORG, holding the segment's 7 bytes
    # (it was padded from 0 while asmiigs's empty ~MAIN defeated the rule).
    out = (tmp / "out.omf").read_bytes() if size else b""
    hdr = (struct.unpack_from("<I", out, 8)[0], struct.unpack_from("<I", out, 24)[0]) if len(out) >= 44 else None
    check("  ...and writes a real image", hdr == (7, 0x1000),
          f"{size} bytes, length/org {hdr}")

    print()
    if failures:
        print(f"FAIL: damaged_input - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: damaged_input - a damaged object is refused, not silently emptied")
    return 0


if __name__ == "__main__":
    sys.exit(main())
