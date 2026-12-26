#!/usr/bin/env python3
"""ASM-253: UTF-8 U+2260 in IF &mode≠'' is not the empty-string relop.

Apple's GS/OS 6.0.1 BLaunch.Macros (IIGS.601.SRC/GS.OS/Common/BLaunch.Macros)
defines `native` as:

    MACRO
    native  &mode
            IF &mode≠'' THEN
            clc
            xce
            &mode
            ELSE
            long
            FIN
            MEND

MPW stored ≠ as Mac Roman 0xAD. The tree copy is UTF-8 U+2260 (E2 89 A0).
asmiigs's empty-string IF tokenizer (macro_preproc.c) only breaks on 0xAD;
mp_relop_at already recognises UTF-8 ≠ on the numeric/expression path.
After substituting an omitted &mode, the condition becomes the non-empty
string `≠''` and is taken as TRUE, so THEN emits only CLC/XCE and ELSE
`long` (REP #$30 / LONGA ON / LONGI ON) is skipped.

Sel.Alt.n (machine m65816, no makefile LONGA/LONGI or start-emulation
flag) has two bare `native` sites. The first is followed by `and #$00ff`.
After `emulation`, MPW, and asmiigs with 0xAD or ASCII `<>`, emit:

    38 FB 18 FB C2 30 29 FF 00

asmiigs with UTF-8 ≠ emits:

    38 FB 18 FB 29 FF

That is the 7-byte Sel.Alt shortfall (5 at the first site, 2 at the
second). Default M/X at the start of a 65816 segment is not the defect:
after `shortm`, both the shipped P8 and asmiigs encode `ldx #$200` as
A2 00 02 (16-bit X). `native long` still emits REP under UTF-8 macros
because the THEN path runs `&mode`.

No assembler change in this entry. WILL_FAIL is not set: the gate stays
red until the empty-string IF path accepts UTF-8 ≠ the way mp_relop_at
already does.

usage: test_macro_if_utf8_ne.py --asmiigs PATH
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

failures: list[str] = []

# SEC/XCE (emulation) / CLC/XCE / REP #$30 / AND #$00FF
WANT_LONG_AND = bytes.fromhex("38 FB 18 FB C2 30 29 FF 00")
# SEC/XCE / CLC/XCE / AND #$FF (8-bit; ELSE long skipped)
GOT_SHORT_AND = bytes.fromhex("38 FB 18 FB 29 FF")


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def macros(neq: str) -> str:
    # Shape of BLaunch.Macros: CLC/XCE always, then IF &mode relop '' THEN &mode ELSE long ENDIF.
    return "\n".join([
        "\t\tMACRO",
        "\t\tlong",
        "\t\trep\t#$30",
        "\t\tlonga\ton",
        "\t\tlongi\ton",
        "\t\tMEND",
        "\t\tMACRO",
        "\t\temulation",
        "\t\tsec",
        "\t\txce",
        "\t\tlonga\toff",
        "\t\tlongi\toff",
        "\t\tMEND",
        "\t\tMACRO",
        "\t\tnative\t&mode",
        "\t\tclc",
        "\t\txce",
        f"\t\tIF &mode{neq}'' THEN",
        "\t\t&mode",
        "\t\tELSE",
        "\t\tlong",
        "\t\tENDIF",
        "\t\tMEND",
        "",
    ])


HDR = "\n".join([
    "\t\tMACHINE\tm65816",
    "T\t\tPROC\tORG $1000",
    "",
])

TAIL = "\n".join([
    "\t\tend",
    "\t\tendp",
    "",
])

# Bare native after emulation, then and #$00ff (Sel.Alt.n:195-197 shape).
BARE = "\t\temulation\n\t\tnative\n\t\tand\t#$00ff\n"

# native long still has to emit REP even when the IF uses UTF-8 ≠.
WITH_LONG = "\t\temulation\n\t\tnative\tlong\n\t\tand\t#$00ff\n"


def assemble_bin(asmiigs: str, text: str, work: str, name: str) -> tuple[int, bytes, str]:
    src = os.path.join(work, name + ".aii")
    raw = os.path.join(work, name + ".bin")
    with open(src, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)
    r = subprocess.run([asmiigs, src, "-o", raw, "--format", "bin", "-w"],
                       capture_output=True, text=True, encoding="utf-8", errors="replace",
                       cwd=work)
    data = b""
    if os.path.isfile(raw):
        data = open(raw, "rb").read()
    log = (r.stdout + r.stderr).strip()[-240:]
    return r.returncode, data, log


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="asm-utf8-ne-") as tmp:
        # 1. UTF-8 U+2260, omitted &mode: must match MPW (WANT_LONG_AND).
        rc, data, log = assemble_bin(
            a.asmiigs, HDR + macros("\u2260") + BARE + TAIL, tmp, "utf8_bare")
        check("UTF-8 bare native assembles", rc == 0, log)
        check(
            "UTF-8 bare native emits SEC/XCE, CLC/XCE, REP #$30, AND #$00FF",
            data == WANT_LONG_AND,
            f"got {data.hex(' ')} want {WANT_LONG_AND.hex(' ')}"
            + ("" if data != GOT_SHORT_AND else " (8-bit AND; ELSE long was skipped)"),
        )

        # 2. Control: Mac Roman 0xAD, the encoding MPW stored.
        # Write this source as latin-1 so the file contains a literal 0xAD.
        src_ad = os.path.join(tmp, "ad_bare.aii")
        raw_ad = os.path.join(tmp, "ad_bare.bin")
        ad_text = HDR + macros("\u00ad") + BARE + TAIL
        open(src_ad, "w", encoding="latin-1", newline="\n").write(ad_text)
        r = subprocess.run(
            [a.asmiigs, src_ad, "-o", raw_ad, "--format", "bin", "-w"],
            capture_output=True, text=True, encoding="utf-8", errors="replace", cwd=tmp)
        data_ad = open(raw_ad, "rb").read() if os.path.isfile(raw_ad) else b""
        check("Mac Roman 0xAD bare native assembles", r.returncode == 0,
              (r.stdout + r.stderr).strip()[-200:])
        check(
            "Mac Roman 0xAD bare native emits SEC/XCE, CLC/XCE, REP #$30, AND #$00FF",
            data_ad == WANT_LONG_AND,
            f"got {data_ad.hex(' ')} want {WANT_LONG_AND.hex(' ')}",
        )

        # 3. Control: ASCII <> (accepted by both MPW and asmiigs).
        rc, data_ne, log = assemble_bin(
            a.asmiigs, HDR + macros("<>") + BARE + TAIL, tmp, "ascii_ne")
        check("ASCII <> bare native assembles", rc == 0, log)
        check(
            "ASCII <> bare native emits SEC/XCE, CLC/XCE, REP #$30, AND #$00FF",
            data_ne == WANT_LONG_AND,
            f"got {data_ne.hex(' ')} want {WANT_LONG_AND.hex(' ')}",
        )

        # 4. UTF-8 native long must still emit REP (THEN path runs &mode).
        rc, data_nl, log = assemble_bin(
            a.asmiigs, HDR + macros("\u2260") + WITH_LONG + TAIL, tmp, "utf8_long")
        check("UTF-8 native long assembles", rc == 0, log)
        check(
            "UTF-8 native long still emits SEC/XCE, CLC/XCE, REP #$30, AND #$00FF",
            data_nl == WANT_LONG_AND,
            f"got {data_nl.hex(' ')} want {WANT_LONG_AND.hex(' ')}",
        )

    if failures:
        print(f"FAIL  {len(failures)} check(s): " + "; ".join(failures))
        return 1
    print("PASS  asmiigs_macro_if_utf8_ne")
    return 0


if __name__ == "__main__":
    sys.exit(main())
