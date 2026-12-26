#!/usr/bin/env python3
"""MSB ON is a source-order mode: strings before it stay plain ASCII.

GS/OS 6.0.1 archive walk, GS.OS/Boot/ProBoot.src.

ProBoot's pb_data segment declares its first three strings and the startup
error string in plain ASCII, then says `msb on` before the three GS/OS
hardware and ROM messages.  Pass 1 leaves the latch on, codegen_reset() did
not clear it, and pass 2 emitted every earlier DC.B string with the high bit
set.  The object assembled and exited 0.  The shipped PRODOS file (the same
ProBoot) has plain ASCII up to the msb directive.

This is the same class as GSOS61-31 (STRING was not re-armed per pass).
"""
from __future__ import annotations

import os
import subprocess
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
GSOS_SRC = os.environ.get("GSOS_SRC")

SRC = """\
\tmachine m65816
\tstring\tasis
test\tPROC
a\tDC.B\t'AB'
\tmsb\ton
b\tDC.B\t'CD'
\tmsb\toff
c\tDC.B\t'EF'
\tmsb\ton
\tENDP
\tEND
"""
# 'AB' plain, 'CD' high bit, 'EF' plain after msb off.
WANT = bytes([0x41, 0x42, 0xC3, 0xC4, 0x45, 0x46])


def assemble(path: str, fmt: str, cwd: str) -> tuple[int, bytes | None, str]:
    out = os.path.join(cwd, "out.bin")
    if os.path.exists(out):
        os.remove(out)
    q = subprocess.run(
        [ASM, path, "--format", fmt, "-o", out],
        cwd=cwd, capture_output=True, text=True, timeout=60,
    )
    data = open(out, "rb").read() if os.path.exists(out) else None
    return q.returncode, data, (q.stderr or "") + (q.stdout or "")


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-msb-") as td:
        p = os.path.join(td, "in.s")
        with open(p, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(SRC)
        rc, data, err = assemble(p, "bin", td)
        check("msb is source order", rc == 0 and data == WANT,
              "exit %s bytes %s" % (rc, data.hex() if data else None))
        if rc != 0:
            print(err[:300])

        # The unchanged Apple file.  Its first string must be plain ASCII and
        # the not_a_gs string must carry the high bit.
        if GSOS_SRC:
            apple = os.path.join(GSOS_SRC, "GS.OS", "Boot", "ProBoot.src")
            if os.path.exists(apple):
                rc, data, err = assemble(apple, "omf", td)
                plain = b"SYSTEM:START.GS.OS"
                high = bytes(c | 0x80 for c in b"GS/OS REQUIRES APPLE IIGS HARDWARE ")
                check("ProBoot.src assembles", rc == 0 and data is not None, "exit %s" % rc)
                if data is not None:
                    check("ProBoot start_path is plain ASCII", plain in data)
                    check("ProBoot not_a_gs is high-bit ASCII", high in data)
            else:
                print("  NOTE  ProBoot.src not found under GSOS_SRC")
        else:
            print("  NOTE  GSOS_SRC not set; Apple-file check skipped")

    if failures:
        print("FAILED %d" % len(failures))
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())