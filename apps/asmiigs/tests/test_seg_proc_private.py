#!/usr/bin/env python3
"""A plain PROC inside a `Seg` section is file-private, as outside one.  Ledger ASM-125.

ASM-77 made a plain PROC/FUNC's name a private GLOBAL (Apple's Applesoft.obj).  The path that
assembles a PROC inside a `Seg 'name'` section (all its modules in one segment) still made the
name public.  A.U.G/Installer: Install.asm and Subroutines.asm are both `Seg` files and each
has its own plain `SetUp PROC`.  Both objects exported SetUp (priv=0), and the link stopped with
"symbol 'SetUp' is defined twice" (register M-dupsym) unless ROSETTA_LINK_ALLOW_DUPLICATE was
set.  Apple's Installer.Load links them, so each SetUp is its own file's.

Within a section the private flag is the module's only.  The segment's KIND is still decided by
its first module (ASM-123): a later plain PROC does not make the segment private.

Checks:
  - in `Seg 'Code'` opening with `first PROC EXPORT`, a later plain `SetUp PROC` is a GLOBAL
    with private 1; `first` stays public; the segment KIND has no $4000;
  - two such files, each with its own plain `SetUp PROC` that it calls, link without
    ROSETTA_LINK_ALLOW_DUPLICATE, and each JSR reaches its own file's SetUp.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

A = ("\t\tMACHINE\tM65816\n\t\tSeg\t'Code'\n"
     "first\t\tPROC\tEXPORT\n\t\tjsr\tSetUp\n\t\tjsl\tsecond\n\t\trtl\n\t\tENDP\n"
     "SetUp\t\tPROC\n\t\tlda\t#$1111\n\t\trts\n\t\tENDP\n\t\tEND\n")
B = ("\t\tMACHINE\tM65816\n\t\tSeg\t'Code'\n"
     "second\t\tPROC\tEXPORT\n\t\tjsr\tSetUp\n\t\trtl\n\t\tENDP\n"
     "SetUp\t\tPROC\n\t\tlda\t#$2222\n\t\trts\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(d: bytes):
    pos = 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        yield pos, bc
        pos += bc


def globals_of(d: bytes):
    """[(segment KIND, name, private)] from GLOBAL records (both layouts start op, len, name)."""
    out = []
    for pos, bc in segments(d):
        kind = struct.unpack_from("<H", d, pos + 0x14)[0]
        dd = struct.unpack_from("<H", d, pos + 0x2A)[0]
        body = d[pos + dd:pos + bc]
        i = 0
        while i < len(body):
            op = body[i]
            if op == 0:
                break
            if 1 <= op <= 0xDF:
                i += 1 + op
            elif op == 0xF2:
                i += 5 + struct.unpack_from("<I", body, i + 1)[0]
            elif op == 0xE6:
                n = body[i + 1]
                name = body[i + 2:i + 2 + n].decode("latin-1")
                # format layout: len(2) type(1) priv(1); house: type(1) priv(1) value(3)
                tail = body[i + 2 + n:i + 2 + n + 5]
                priv = tail[3] if 0x41 <= tail[2] <= 0x5A else tail[1]
                out.append((kind, name, priv))
                i += 2 + n + (4 if 0x41 <= tail[2] <= 0x5A else 5)
            elif op in (0xEB, 0xEC, 0xED, 0xEE, 0xF3):
                # size, [ED: shift / EC,EE: origin], then expression operators to $00
                i += 2 + (1 if op == 0xED else 0) + (4 if op in (0xEC, 0xEE) else 0)
                while i < len(body) and body[i] != 0:
                    o = body[i]
                    if o in (0x81, 0x87):
                        i += 5
                    elif 0x82 <= o <= 0x86:
                        i += 2 + body[i + 1]
                    else:
                        i += 1
                i += 1
            elif op == 0xF6:
                i += 8
            elif op == 0xE2:
                i += 11
            elif op == 0xF5:
                i += 7
            elif op == 0xE3:
                i += 15
            else:
                break
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    a.asmiigs, a.linkiigs = os.path.abspath(a.asmiigs), os.path.abspath(a.linkiigs)
    with tempfile.TemporaryDirectory(prefix="asm125-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(A, encoding="ascii", newline="\n")
        (cwd / "b.aii").write_text(B, encoding="ascii", newline="\n")
        for s in ("a", "b"):
            r = subprocess.run([a.asmiigs, f"{s}.aii", "-o", f"{s}.obj"], cwd=cwd,
                               capture_output=True, text=True, timeout=60)
            if r.returncode:
                print(f"FAIL: {s}.aii did not assemble: {(r.stderr + r.stdout)[-200:]}")
                return 1
        g = globals_of((cwd / "a.obj").read_bytes())
        by = {name.lower(): (kind, priv) for kind, name, priv in g}
        check("plain SetUp PROC inside Seg is a private GLOBAL",
              by.get("setup", (0, 0))[1] == 1, str(g))
        check("first PROC EXPORT stays public", by.get("first", (0, 1))[1] == 0, str(g))
        check("the section's KIND is not private (first module is EXPORT)",
              all(not (kind & 0x4000) for kind, name, _ in g if name.lower() == "first"), str(g))
        env = {k: v for k, v in os.environ.items() if k != "ROSETTA_LINK_ALLOW_DUPLICATE"}
        r = subprocess.run([a.linkiigs, "a.obj", "b.obj", "-o", "app"], cwd=cwd, env=env,
                           capture_output=True, text=True, timeout=60)
        msg = (r.stderr + r.stdout).strip()[-200:]
        check("two files' plain SetUp link without a duplicate", r.returncode == 0, msg)
        data = (cwd / "app").read_bytes() if (cwd / "app").is_file() else b""
        ok = False
        for pos, bc in segments(data):
            dd = struct.unpack_from("<H", data, pos + 0x2A)[0]
            # Positional GLOBALs split the code into several LCONST records.
            code, i, end = b"", pos + dd, pos + bc
            while i < end and data[i] != 0:
                op = data[i]
                if op == 0xF2:
                    n = struct.unpack_from("<I", data, i + 1)[0]
                    code += data[i + 5:i + 5 + n]
                    i += 5 + n
                elif 1 <= op <= 0xDF:
                    code += data[i + 1:i + 1 + op]
                    i += 1 + op
                elif op == 0xE6:
                    n = data[i + 1]
                    i += 2 + n + (4 if 0x41 <= data[i + 2 + n + 2] <= 0x5A else 5)
                elif op == 0xF5:
                    i += 7
                elif op == 0xE2:
                    i += 11
                else:
                    break
            if code:
                s1, s2 = code.find(b"\xa9\x11\x11"), code.find(b"\xa9\x22\x22")
                j1 = code.find(b"\x20")                     # first's jsr
                j2 = code.find(b"\x20", j1 + 1) if j1 >= 0 else -1
                if min(s1, s2, j1, j2) >= 0:
                    t1 = code[j1 + 1] | code[j1 + 2] << 8
                    t2 = code[j2 + 1] | code[j2 + 2] << 8
                    ok = (t1, t2) == (s1, s2)
                    msg = f"jsr {t1:#x}/{t2:#x}, SetUp {s1:#x}/{s2:#x}, code {code.hex()}"
        check("each JSR reaches its own file's SetUp", ok, msg)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
