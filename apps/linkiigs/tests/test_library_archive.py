#!/usr/bin/env python3
"""A library archive must actually resolve a symbol.  Ledger LNK-03.

The three `add_symbol(ctx, ...)` sites in `load_input_files()` iterate
`seg->symbols[]` -- OMF GLOBAL $E6 / ENTRY $F4 / LOCAL $EF records.  IMPORTS do
not arrive there.  They arrive in `seg->extern_refs[]`, which is the only form
asmiigs emits for `EXTERN`, and nothing ever added them to `ctx->symbols`.

`resolve_libraries()` then scanned `ctx->symbols` for `external && !defined`,
found nothing, and pulled no member: the archive was located, opened, and never
queried.  A spec-shaped `my.lib` whose LIBDICT names `libfn` linked as
`Opened library: my` followed by `error: unresolved external symbol 'libfn'`.

Nothing caught it because **no registered test linked an archive**.  `rt.omf` is
passed positionally as an input object, and no test name contained "librar" --
while `docs/STATUS.md` listed "Multi-segment + library linking ... ctest green".

This test builds the archive itself rather than shipping a binary fixture: the
LIBDICT layout is part of what is being asserted, and a checked-in `.lib` would
hide a change to it.  The final assertion runs the linked program in the
simulator, because "the link succeeded" and "the right code was pulled in" are
different claims.
"""
from __future__ import annotations

import argparse
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

LIBMOD = ("        LONGA ON\n"
          "LIBSEG  START\n"
          "        EXPORT libfn\n"
          "libfn   LDA   #$0042\n"
          "        RTL\n"
          "        END\n")

PROG = ("        LONGA ON\n"
        "MAIN    START\n"
        "        IMPORT libfn\n"
        "        EXPORT main\n"
        "        EXPORT result\n"
        "main     EXPORT\n"
        "        JSL   libfn\n"
        "        STA   >result\n"
        "        RTL\n"
        "result  DS    2\n"
        "        END\n")

# A two-segment member: SEGA's entry point calls into SEGB, which is an INTERSEG
# reference inside the member.  Ledger LNK-04: the archive path extracted ONE
# segment and never remapped INTERSEG targets, so this could not work at all --
# SEGB was never pulled, and SEGA's reference kept the archive's local numbering.
LIBMOD2 = """        LONGA ON
SEGA    START
        EXPORT libfn2
libfn2  JSL   helper
        RTL
        END
SEGB    START
        EXPORT helper
helper  LDA   #$0084
        RTL
        END
"""

PROG2 = """        LONGA ON
MAIN2   START
        IMPORT libfn2
        EXPORT main
        EXPORT result2
main     ENTRY
        JSL   libfn2
        STA   >result2
        RTL
result2 DS    2
        END
"""

WRAP = ("        LONGA ON\n        LONGI ON\n"
        "start   START\n        IMPORT main\n        JSL main\n"
        "        STP\n        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def libdict_segment(entries, segnum=0) -> bytes:
    """One OMF v2 segment with KIND=$0008 (LIBDICT); its body is the dictionary.

    Each entry is `[private_flag(1)][name_len(1)][name][file_num(2)][seg_num(2)]`,
    which is what `parse_libdict()` in libs/liblink/src/archive.c reads.
    """
    body = b""
    for name, file_num, seg_num in entries:
        nb = name.encode("ascii")
        body += bytes([0, len(nb)]) + nb + struct.pack("<HH", file_num, seg_num)
    segname = b"~LIBDICT"
    dispname = 48
    name_field = b" " * 10 + bytes([len(segname)]) + segname   # LOADNAME + SEGNAME
    dispdata = dispname + len(name_field)
    bytecnt = dispdata + len(body)
    h = bytearray(48)
    struct.pack_into("<I", h, 0, bytecnt)
    struct.pack_into("<I", h, 8, len(body))
    h[13], h[14], h[15] = 0, 4, 2             # variable LABLEN, NUMLEN, VERSION
    struct.pack_into("<I", h, 16, 0x10000)    # BANKSIZE
    struct.pack_into("<H", h, 20, 0x0008)     # KIND = LIBDICT
    struct.pack_into("<H", h, 34, segnum)
    struct.pack_into("<H", h, 40, dispname)
    struct.pack_into("<H", h, 42, dispdata)
    return bytes(h) + name_field + body


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "linkiigs", "dumpiigs", "sim"):
        ap.add_argument(f"--{t}", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "linkiigs", "dumpiigs", "sim"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk03_"))

    def run(exe, *a):
        return subprocess.run([exe, *a], capture_output=True, text=True, cwd=tmp)

    for name, src in (("libmod", LIBMOD), ("libmod2", LIBMOD2),
                      ("prog", PROG), ("prog2", PROG2), ("wrap", WRAP)):
        (tmp / f"{name}.s").write_text(src)
        r = run(args.asmiigs, f"{name}.s", "-o", f"{name}.omf")
        if r.returncode != 0:
            print(f"FAIL: assembling {name} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
            return 1

    # Each member numbers its own segments from 1, so the segment number alone is
    # ambiguous once there is more than one member -- the LIBDICT's file_num (1-based)
    # is what says which member.  Member 1 is libmod (~MAIN=1, LIBSEG=2); member 2 is
    # libmod2 (~MAIN=1, SEGA=2, SEGB=3).
    (tmp / "libmy.lib").write_bytes(
        libdict_segment([("libfn", 1, 2), ("libfn2", 2, 2)])
        + (tmp / "libmod.omf").read_bytes()
        + (tmp / "libmod2.omf").read_bytes())

    print("LNK-03: the archive is queried and the member is pulled")
    r = run(args.linkiigs, "wrap.omf", "prog.omf", "-o", "out.omf",
            "-L", ".", "-l", "my", "-v")
    text = r.stdout + r.stderr
    check("link exits 0", r.returncode == 0, f"rc={r.returncode}")
    check("no unresolved external", "unresolved external" not in text,
          [l for l in text.splitlines() if "unresolved" in l][:1])
    check("the linker says it resolved the symbol from the library",
          "Resolved 'libfn'" in text,
          [l.strip() for l in text.splitlines() if "librar" in l.lower()][:2])
    out = tmp / "out.omf"
    check("an image was written", out.exists() and out.stat().st_size > 100,
          f"{out.stat().st_size} bytes" if out.exists() else "no file")

    print("\nLNK-03: the pulled member is the code that actually runs")
    dump = run(args.dumpiigs, "out.omf").stdout
    # Ledger L65-04: an export is a `$E7` GEQU now -- the record the format
    # provides for a global whose VALUE is given.  `$E6` GLOBAL has no value
    # field at all (its address is the record's position).  Match both.
    m = re.search(r"(?:GLOBAL|GEQU)\s+sym=result.*?val=\$([0-9A-Fa-f]+)", dump)
    if not m:
        check("`result` is in the linked image", False, "symbol not found")
    else:
        addr = 0x2000 + int(m.group(1), 16)
        r = run(args.sim, "out.omf", "2000", f"{addr:X}:16=42")
        check("the program returns the library member's value (0x42)",
              r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[-1][:80]
              if (r.stdout + r.stderr).strip() else "")

    print("\nLNK-04: a multi-segment member is pulled whole, with its INTERSEG remapped")
    r = run(args.linkiigs, "wrap.omf", "prog2.omf", "-o", "out2.omf",
            "-L", ".", "-l", "my", "-v")
    text = r.stdout + r.stderr
    check("link exits 0", r.returncode == 0, f"rc={r.returncode}")
    check("no unresolved external", "unresolved external" not in text,
          [l for l in text.splitlines() if "unresolved" in l][:1])
    dump2 = run(args.dumpiigs, "out2.omf").stdout
    # The linker merges everything into one segment named for the first body,
    # so later segment names do not survive.
    # `helper` is defined only in SEGB, so its GLOBAL being present is the
    # evidence that the second segment of the member was pulled at all.
    check("the member's SECOND segment was pulled (helper is defined)",
          "sym=helper" in dump2,
          [l.strip() for l in dump2.splitlines() if "GLOBAL" in l][:4])
    m2 = re.search(r"(?:GLOBAL|GEQU)\s+sym=result2.*?val=\$([0-9A-Fa-f]+)", dump2)
    if not m2:
        check("`result2` is in the linked image", False, "symbol not found")
    else:
        addr2 = 0x2000 + int(m2.group(1), 16)
        r = run(args.sim, "out2.omf", "2000", f"{addr2:X}:16=84")
        check("the cross-segment call inside the member reaches SEGB (0x84)",
              r.returncode == 0,
              (r.stdout + r.stderr).strip().splitlines()[-1][:80]
              if (r.stdout + r.stderr).strip() else "")

    print("\nLNK-13: -l finds an extensionless library (ProDOS has no suffixes)")
    # Every library ORCA ships is extensionless -- `ORCALib`, `SysLib`, `PasLib` --
    # because ProDOS filenames have no extension.  The search tried only
    # `NAME.lib`, `NAME.a` and `libNAME.lib`, so `-l ORCALib` found none of them.
    # Same archive bytes, no suffix: if this resolves, the bare name is tried.
    (tmp / "bare").write_bytes((tmp / "libmy.lib").read_bytes())
    r = run(args.linkiigs, "wrap.omf", "prog.omf", "-o", "out3.omf",
            "-L", ".", "-l", "bare", "-v")
    text = r.stdout + r.stderr
    check("an extensionless library is located and queried",
          "Opened library: bare" in text and "Resolved 'libfn'" in text,
          [l.strip() for l in text.splitlines()
           if "librar" in l.lower() or "Resolved" in l][:2])
    check("linking against it succeeds", r.returncode == 0, f"rc={r.returncode}")

    print()
    if failures:
        print(f"FAIL: library_archive - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: library_archive - an archive member is found, pulled, linked and run")
    return 0


if __name__ == "__main__":
    sys.exit(main())
