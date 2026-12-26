#!/usr/bin/env python3
"""linkiigs refuses an ORG outside the 65816's 24-bit address space (EXT-03).

External audit 2026-12-17, ledger EXT-03.  A 297-byte object whose segment
header ORG is $FFFF1C06 made linkiigs zero-fill a "placement gap" up to that
address: about 4 GB, so the kernel killed it (with a 600 MB cap it failed with
"cannot allocate segment placement gap"; on a large machine it could write a
4 GB file).  Nothing checked that an ORG, or ORG + length, fits $000000-$FFFFFF.

The objects are assembled here by asmiigs, then the ORG field of the segment
header (+$18) is rewritten, so no binary fixture is committed.

Checks:
  * ORG $FFFF00 + 256 bytes (ends exactly at $1000000) links;
  * ORG $FFFFF0 + 32 bytes (crosses $1000000) is refused, no output written;
  * ORG $1000000 is refused;
  * a second segment ORG'd at $1000000 after one at $1000 is refused (the old
    linker zero-filled the 16 MB gap and wrote it);
  * the audit's ORG $FFFF1C06 is refused quickly -- run only when the bounded
    cases already refuse, so a linker without the check is never asked to
    allocate 4 GB.
"""
import argparse
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

failures = []


def check(label, ok, detail=""):
    print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail and not ok else ""))
    if not ok:
        failures.append(label)


def src(*procs):
    lines = ["        MACHINE M65816"]
    for name, nbytes in procs:
        lines.append(f"{name:<8}PROC    ORG $1000")
        lines.append("        DS      " + str(nbytes - 1))
        lines.append("        DC.B    $EA")
        lines.append("        ENDP")
    lines.append("        END")
    return "\n".join(lines) + "\n"


def set_orgs(obj, orgs):
    """Rewrite the header ORG (+$18) of the segments named in orgs {name: org}."""
    d, pos, done = bytearray(obj), 0, set()
    while pos + 0x2C <= len(d):
        bytecnt = struct.unpack_from("<I", d, pos)[0]
        if bytecnt == 0:
            break
        dispname = struct.unpack_from("<H", d, pos + 0x28)[0]
        n = d[pos + dispname + 10]
        name = d[pos + dispname + 11:pos + dispname + 11 + n].decode("latin-1").strip()
        if name in orgs:
            struct.pack_into("<I", d, pos + 0x18, orgs[name])
            done.add(name)
        pos += bytecnt
    if done != set(orgs):
        raise SystemExit(f"segments not found: {set(orgs) - done}")
    return bytes(d)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-org24-") as t:
        tmp = Path(t)

        def build(name, procs, orgs):
            (tmp / (name + ".aii")).write_text(src(*procs), encoding="ascii", newline="\n")
            r = subprocess.run([asm, name + ".aii", "-o", name + ".raw"], cwd=tmp,
                               capture_output=True, text=True)
            if r.returncode != 0:
                print(r.stdout, r.stderr)
                raise SystemExit(2)
            raw = (tmp / (name + ".raw")).read_bytes()
            (tmp / (name + ".obj")).write_bytes(
                set_orgs(raw, {p[0]: org for p, org in zip(procs, orgs)}))
            return name + ".obj"

        def link(obj, out):
            t0 = time.monotonic()
            r = subprocess.run([lnk, obj, "-o", out], cwd=tmp, capture_output=True, text=True,
                               timeout=120)
            return r, time.monotonic() - t0

        o = build("fits", [("TOP", 256)], [0xFFFF00])
        r, _ = link(o, "fits.out")
        check("ORG $FFFF00 + 256 bytes links", r.returncode == 0, r.stderr[-300:])

        bounded_ok = True
        for label, procs, orgs in (
                ("ORG $FFFFF0 + 32 bytes (crosses $1000000)", [("CROSS", 32)], [0xFFFFF0]),
                ("ORG $1000000", [("HIGH", 4)], [0x1000000]),
                ("a second segment at $1000000 after one at $1000",
                 [("LOW", 2), ("HIGH2", 4)], [0x1000, 0x1000000])):
            o = build("c" + str(abs(hash(label)) % 100000), procs, orgs)
            out = tmp / (o + ".out")
            r, _ = link(o, out.name)
            ok = r.returncode != 0 and "24-bit" in r.stderr
            bounded_ok &= ok
            check(label + " is refused naming the 24-bit space", ok,
                  f"rc={r.returncode} {r.stderr.strip()[-300:]}")
            check(label + ": no output file", not out.exists() or out.stat().st_size == 0,
                  f"{out.stat().st_size if out.exists() else 0} bytes")

        if bounded_ok:
            o = build("audit", [("C7SEG", 47), ("ATSEG", 4)], [0x00C700, 0xFFFF1C06])
            r, dt = link(o, "audit.out")
            check("the audit's ORG $FFFF1C06 is refused", r.returncode != 0 and "24-bit" in r.stderr,
                  f"rc={r.returncode} {r.stderr.strip()[-300:]}")
            check("... in under 10 s (no 4 GB fill)", dt < 10, f"{dt:.1f} s")
        else:
            check("the audit's ORG $FFFF1C06 case (not run: the bounded cases are not refused, "
                  "so this linker would try to allocate about 4 GB)", False)

    print(f"{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
