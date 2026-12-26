#!/usr/bin/env python3
"""Every SANE call in rt_sane.s must carry Apple's opword.  Ledgers RT-01, LOOPA-01.

`rt.s` converts between the 10-byte Extended working format and in-memory
single/double/comp/integer/longint, and calls ELEMS816 for the transcendentals.
The opwords are checked against APPLE'S encoding, not against a document
written from the runtime:

  FP816 ($090A).  GSToolbox/SANE/sane.asm `Eight16`: `pla / sta opword / xba /
  tay / and #$7` -- the operand format is bits 8-10 -- and `and #$1f` on the
  word for the operation.  ORCA's AInclude/E16.SANE names the formats
      FFEXT $000  FFDBL $100  FFSGL $200  FFLNG $300  FFINT $400  FFCOMP $500
  and the conversions FOZ2X $0E (to Extended; the SOURCE has the format) and
  FOX2Z $10 (from Extended; the DESTINATION has it), e.g. FI2X = $040E,
  FX2L = $0310 (M16.SANE).

  ELEMS816 ($0B0A).  GSToolbox/SANE/elems.asm ELEMSTAB, indexed by opcode/2:
  LNX $00 ... EXPX $08 ... ATANX $18, SINX $1A, COSX $1C, TANX $1E; E16.SANE
  agrees.

History.  RT-01 (2026-08-29) checked `base + (fmt << 5)` with LongInt = 5 and
Comp = 3, from docs/api/toolbox/SANE.md, and the simulator's SANE model was
written from rt.s itself -- so the runtime, the model and this check agreed
with each other and all were wrong: the real SANE read every conversion as
Extended, and every float result in a GS/OS-launched program came back 0
(closed-loop audit A06, ledger LOOPA-01).  The ELEMS table was one slot off
the same way (sin computed atan, cos sin, atan tan).

This is a static check of the encodings; the value harness executes them
against the simulator model, which now decodes the same Apple encoding, and
scripts/differential/gsos_float_gate.py runs a compiled program on real SANE
under GSSquared.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

FMT = {"X": 0x000, "D": 0x100, "S": 0x200, "L": 0x300, "I": 0x400, "C": 0x500}
FMT_NAME = {0x000: "Extended", 0x100: "Double", 0x200: "Single",
            0x300: "LongInt", 0x400: "Integer", 0x500: "Comp"}
FOZ2X, FOX2Z = 0x000E, 0x0010

# routine -> (expected opword, what it is), for the FIRST opword of that kind
CONVERSIONS = {
    "~S2X":  ("FOZ2X", "S"), "~X2S":  ("FOX2Z", "S"),
    "~D2X":  ("FOZ2X", "D"), "~X2D":  ("FOX2Z", "D"),
    "~ITOF": ("FOZ2X", "I"), "~FTOI": ("FOX2Z", "I"),
    "~LTOF": ("FOZ2X", "L"), "~FTOL": ("FOX2Z", "L"),
    "~QTOF": ("FOZ2X", "C"), "~FTOQ": ("FOX2Z", "C"),
    "~X2C":  ("FOX2Z", "C"),          # CG-13: comp store, rounds (no FOTTI)
    "~Round": ("FOX2Z", "I"),
}
ELEMS = {"~Ln": (0x0000, "FOLNX"), "~Exp": (0x0008, "FOEXPX"),
         "~Arctan": (0x0018, "FOATANX"), "~Sin": (0x001A, "FOSINX"),
         "~Cos": (0x001C, "FOCOSX")}

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--rt", required=True)
    args = ap.parse_args()
    src = Path(args.rt)
    if not src.exists():
        print(f"SKIP: {src} not present")
        return 0
    lines = src.read_text(encoding="utf-8", errors="replace").splitlines()

    routine_re = re.compile(r"^(~[A-Za-z0-9]+)\s+START")
    pea_re = re.compile(r"^\s+PEA\s+\$([0-9A-Fa-f]{4})")
    ldx_re = re.compile(r"^\s+LDX\s+#\$([0-9A-Fa-f]{4})")
    cur = None
    last_pea = None
    conv_seen, elems_seen = set(), set()
    for ln in lines:
        m = routine_re.match(ln)
        if m:
            cur, last_pea = m.group(1), None
            continue
        if ln.startswith("        ENDP"):
            cur = None
            continue
        if not cur:
            continue
        m = pea_re.match(ln)
        if m:
            last_pea = int(m.group(1), 16)
            if cur in CONVERSIONS and cur not in conv_seen and \
                    (last_pea & 0x1F) == (FOZ2X if CONVERSIONS[cur][0] == "FOZ2X" else FOX2Z) \
                    and (last_pea & 0xF800) == 0:
                conv_seen.add(cur)
                kind, f = CONVERSIONS[cur]
                base = FOZ2X if kind == "FOZ2X" else FOX2Z
                want = base | FMT[f]
                check(f"{cur} is {kind} + {FMT_NAME[FMT[f]]}", last_pea == want,
                      f"opword ${last_pea:04X}, want ${want:04X}"
                      + ("" if (last_pea & 0xE0) == 0 else
                         " (bits 5-7 set: Eight16 never reads them)"))
            continue
        m = ldx_re.match(ln)
        if m and int(m.group(1), 16) == 0x0B0A and cur in ELEMS and last_pea is not None:
            elems_seen.add(cur)
            want, name = ELEMS[cur]
            check(f"{cur} calls ELEMS816 {name}", last_pea == want,
                  f"opword ${last_pea:04X}, want ${want:04X}")

    # Ledger P-sane-dec: MPW Num2Str/Str2Num.  (opword, tool set) per SANE call, in order, from
    # GSToolbox/SANE/sane.asm: FX2DEC = FFEXT+FOB2D $000B and FDEC2X = FFEXT+FOD2B $0009 (FP816
    # table2 slot (op-1)/2), FODEC2STR 1 and FOPSTR2DEC 0 (DecStr816).
    decimal = {"Num2Str": [(0x000B, 0x090A), (0x0001, 0x0A0A)],
               "Str2Num": [(0x0000, 0x0A0A), (0x0009, 0x090A)]}
    seen = {k: [] for k in decimal}
    cur = None
    last_pea = None
    for ln in lines:
        m = re.match(r"^(\w+)\s+START", ln)
        if m:
            cur, last_pea = m.group(1), None
            continue
        if ln.startswith("        ENDP"):
            cur = None
            continue
        if cur not in decimal:
            continue
        m = pea_re.match(ln)
        if m:
            last_pea = int(m.group(1), 16)
            continue
        m = ldx_re.match(ln)
        if m and last_pea is not None:
            seen[cur].append((last_pea, int(m.group(1), 16)))
    for k, want in decimal.items():
        check(f"{k} calls SANE with Apple's opwords", seen[k] == want,
              f"got {[(f'${a:04X}', f'${b:04X}') for a, b in seen[k]]}")
    check(f"all {len(CONVERSIONS)} conversions were found",
          conv_seen == set(CONVERSIONS), f"found {sorted(conv_seen)}")
    check(f"all {len(ELEMS)} ELEMS816 calls were found",
          elems_seen == set(ELEMS), f"found {sorted(elems_seen)}")

    print()
    if failures:
        print(f"FAIL: sane_format_codes - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: sane_format_codes - every SANE opword is Apple's encoding")
    return 0


if __name__ == "__main__":
    sys.exit(main())
