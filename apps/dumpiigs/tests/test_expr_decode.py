#!/usr/bin/env python3
"""dumpiigs decodes EXPR records, and all three modes agree.  DMP-01 + TST-07.

**DMP-01 — the dumper could not read its own toolchain's objects.**  Two causes,
both in `apps/dumpiigs/src/dump.c`:

1. Its EXPR operand table disagreed with `omf_expr_eval`
   (`libs/lib65816/src/omf.c:924-956`), the evaluator that actually computes these
   expressions.  `$80` was listed with a 4-byte operand (it is PCounter and takes
   none), `$87` with none (SegDisp takes four), `$81` was mislabelled, and `$88`
   was accepted at all where the evaluator rejects it.  Reading four bytes that
   are not there desynchronises the rest of the walk.  Measured: the body
   `80 81 10 00 00 00 01 00` printed `PushAbs value=$00001081 / End` -- it ate the
   `$81`, dropped the `Add`, and exited 0.  **Silently losing an operation is
   worse than aborting**, because the output still looks like an answer.

2. asmiigs writes extern references in a house framing --
   `83 <shift> <offset:4> <size> <name_len> <name>`, documented at `omf.c:2480` --
   which is not a generic postfix expression.  Walked as one, the shift byte is
   read as a name length and the walk desynchronises at once.  Measured before the
   fix: `dumpiigs build/stdlib/crt0.omf` reported `aborted=true`, rc=1, and 104 of
   1375 objects across the build tree aborted, **100% of them on `$EB`**.

**TST-07 — the baseline could not have caught it.**  The walk sat inside the
`DUMP_MODE_JSON` / `DUMP_MODE_TEXT` branches, so `--histogram` never called it and
never set `aborted` -- and the histogram is what the blessed baseline compares.
`crt0.omf` reported aborted=true rc=1 in text and JSON and aborted=false rc=0
under `--histogram`, on the same bytes.

The mode-agreement assertions below are the load-bearing ones.  A dumper whose
three modes disagree about whether a file parsed is worse than one that fails
consistently: the mode a harness happens to use decides what it can see.
"""
from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time

DUMP = os.environ.get("DUMPIIGS_BIN")
MODES = [("text", []), ("json", ["--json"]), ("histogram", ["--histogram"])]


def omf_with_body(body: bytes) -> bytes:
    """A minimal single-segment OMF v2.1 object whose body is `body`."""
    h = bytearray()
    h += struct.pack("<I", 0)            # BYTECNT, patched below
    h += struct.pack("<I", 0)            # RESSPC
    h += struct.pack("<I", len(body))    # LENGTH
    h += bytes([0])                      # UNDEFINED
    h += bytes([0])                      # LABLEN (0: names carry a length byte)
    h += bytes([4])                      # NUMLEN
    h += bytes([2])                      # VERSION  (offset 15, not 14)
    h += struct.pack("<I", 0)            # BANKSIZE
    h += struct.pack("<H", 0x1000)       # KIND
    h += struct.pack("<H", 0)            # UNDEFINED2
    h += struct.pack("<I", 0)            # ORG
    h += struct.pack("<I", 0)            # ALIGN
    h += bytes([0])                      # NUMSEX
    h += bytes([0])                      # LCBANK
    h += struct.pack("<H", 1)            # SEGNUM
    h += struct.pack("<I", 0)            # ENTRY
    h += struct.pack("<H", 0x2C)         # DISPNAME
    h += struct.pack("<H", 0x2C + 20)    # DISPDATA
    h += b"LOADNAME  "
    h += b"\x09SEGNAME  "   # L65-21: LABLEN 0, Pascal SEGNAME
    blob = bytes(h) + body
    return struct.pack("<I", len(blob)) + blob[4:]


# A well-formed house-framed extern reference: PushLabel "main", shift 0,
# offset $1F, size 3.  This is the shape crt0.omf contains.
HOUSE_OK = omf_with_body(
    bytes([0xEB, 0x00])                       # $EB, length patched below
    + b"")
_house_body = (bytes([0x83, 0x00])            # PushLabel, shift 0
               + struct.pack("<I", 0x1F)      # offset
               + bytes([3])                   # size
               + bytes([4]) + b"main")        # name_len, name
HOUSE_OK = omf_with_body(bytes([0xEB, len(_house_body) + 1, 0x00]) + _house_body)

# The exact body DMP-01 measured: PCounter, Value $10, Add, End.
# Ledger L65-01: written in the SPEC framing -- `$EB numbytes <expr> $00`,
# numbytes being the count of bytes to PATCH.  It used to carry the house
# `length, op_size` pair, which is the framing no OMF producer emits.
GENERIC_OK = omf_with_body(
    bytes([0xEB, 2, 0x80, 0x81, 0x10, 0x00, 0x00, 0x00, 0x01, 0x00]))

# Ledger L65-02.  A GEQU written EXACTLY as libs/lib65816/src/omf_records.c
# `enc_equ_at` writes it:  namelen name lenattr(2) type(1) priv(1) EXPRESSION.
# dump.c and liblink.c used to read `type(1) priv(1) value(4)` -- taking the two
# LENGTH-attribute bytes for type and priv, and striding FOUR BYTES SHORT.  A
# short stride does not fail: it resumes mid-record and reads the tail of one
# record as the head of the next.  Two records follow the GEQU here so that a
# desync has something to corrupt and cannot pass unnoticed.
_gequ = (bytes([0xE7, 4]) + b"GEQU"
         + struct.pack("<H", 2)          # LENGTH attribute
         + bytes([ord("N"), 0])          # TYPE, PRIVATE
         + bytes([0x81]) + struct.pack("<I", 0xDEAD) + bytes([0x00]))
GEQU_OK = omf_with_body(
    _gequ
    + bytes([0xE8]) + struct.pack("<I", 0x40)     # MEM: u32, not a name
    + bytes([0x02, 0xAA, 0xBB]))                  # CONST 2 -- the desync canary

# An opcode the authoritative evaluator rejects.  Must abort in every mode.
# Spec framing, so $FF is read as an expression operand and not as an op_size.
MALFORMED = omf_with_body(bytes([0xEB, 2, 0xFF, 0x00]))


def main() -> int:
    if not DUMP or not os.path.exists(DUMP):
        print("SKIP: DUMPIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    def run(path, flags):
        return subprocess.run([DUMP] + flags + [path], capture_output=True,
                              text=True, timeout=120)

    with tempfile.TemporaryDirectory() as td:
        for name, blob, want_ok in (("house_extern", HOUSE_OK, True),
                                    ("generic", GENERIC_OK, True),
                                    ("gequ_mem", GEQU_OK, True),
                                    ("malformed", MALFORMED, False)):
            path = os.path.join(td, name + ".omf")
            with open(path, "wb") as fh:
                fh.write(blob)

            codes = {}
            for mode, flags in MODES:
                r = run(path, flags)
                codes[mode] = r.returncode
                if mode == "text":
                    text = r.stdout + r.stderr

            # (1) all three modes must agree.  TST-07: they did not.
            check("%s: the three modes agree" % name,
                  len(set(codes.values())) == 1, codes)
            # (2) and agree on the right answer.
            check("  %s: %s" % (name, "parses" if want_ok else "is refused"),
                  all((c == 0) == want_ok for c in codes.values()), codes)

            if name == "house_extern" and want_ok:
                check("  the house extern ref is decoded, not walked generically",
                      "ExternRef" in text, text.strip()[-160:])
                check("  ...and names the symbol", "main" in text)
            if name == "gequ_mem" and want_ok:
                # L65-02: the symbol, its value, and -- the load-bearing part --
                # the two records AFTER it, which only survive a correct stride.
                check("  the GEQU symbol is read", "GEQU" in text,
                      text.strip()[-200:])
                check("  ...with the expression value $0000DEAD",
                      "DEAD" in text.upper())
                check("  MEM is a 4-byte reservation, not a name",
                      "reserve=$00000040" in text, text.strip()[-200:])
                check("  ...and the record after it survives the stride",
                      "CONST" in text)

            if name == "generic" and want_ok:
                # DMP-01: $80 takes no operand, so the Add must survive.
                check("  $80 is PCounter and takes no operand",
                      "PCounter" in text, text.strip()[-160:])
                check("  ...so the following Value is not swallowed",
                      "Value" in text)
                check("  ...and the Add is not dropped", "Add" in text)
                check("  ...and no operand is fabricated",
                      "$00001081" not in text)

        # (3) the real article: every object this build produced.
        built = []
        for root, _d, files in os.walk(os.path.dirname(os.path.dirname(DUMP))):
            for f in files:
                if f.endswith((".omf", ".o")):
                    full = os.path.join(root, f)
                    # Host compiler objects are .o on Unix (ELF) and .obj on
                    # Windows; only OMF objects are dumpiigs input.  Walking
                    # the ELF .o files failed this check on Linux and macOS
                    # (CI 2026-11-23).
                    try:
                        with open(full, "rb") as fh:
                            magic = fh.read(4)
                    except OSError:
                        continue
                    if magic[:4] == b"\x7fELF" or magic[:4] in (b"\xfe\xed\xfa\xce", b"\xce\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"):
                        continue
                    # Release builds enable LTO (CMakeLists.txt).  AppleClang
                    # then writes LLVM bitcode objects, not Mach-O: raw bitcode
                    # starts "BC\xc0\xde", and a bitcode file wrapped for the
                    # linker starts 0x0B17C0DE.  macOS Release CI failed here on
                    # directive_table.c.o, parser.c.o and others.
                    if magic[:4] == b"BC\xc0\xde" or magic[:4] == b"\xde\xc0\x17\x0b":
                        continue
                    built.append(full)
        built = built[:200]
        if built:
            bad = []
            snap = tempfile.mkdtemp(prefix="exprdecode_")
            for i, f in enumerate(built):
                # Decode a private copy.  Under ctest -j another test can be
                # rewriting its own scratch object while this walk reads it
                # (2026-12-15: geqdef.omf under apps/asmiigs/_scope2, rewritten
                # by asmiigs_symbol_scope2, failed here once and passed alone).
                # A copy that fails is retried only if the source changed under
                # it; a stable object that fails to decode is still a failure.
                q = os.path.join(snap, "%04d_%s" % (i, os.path.basename(f)))
                failed = False
                for _attempt in range(3):
                    try:
                        with open(f, "rb") as fh:
                            data = fh.read()
                    except OSError:
                        data = None
                        break
                    with open(q, "wb") as fh:
                        fh.write(data)
                    failed = run(q, ["--json"]).returncode != 0
                    if not failed:
                        break
                    time.sleep(0.2)
                    try:
                        with open(f, "rb") as fh:
                            if fh.read() == data:
                                break
                    except OSError:
                        failed = False
                        break
                if data is not None and failed:
                    bad.append(os.path.relpath(f, os.path.dirname(os.path.dirname(DUMP))))
            shutil.rmtree(snap, ignore_errors=True)
            check("every object in the build tree decodes (%d checked)" % len(built),
                  not bad, bad[:5])
        else:
            print("  SKIP  no built objects found next to the binary")

    print()
    if failures:
        print("FAIL: expr_decode - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: expr_decode - EXPR decodes and all three modes agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
