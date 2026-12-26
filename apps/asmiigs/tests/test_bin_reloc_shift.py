#!/usr/bin/env python3
"""--format bin and the listing apply the shift of a relocatable operand.  Ledger ASM-251.

A relocatable operand's bytes in the segment body are its unshifted value; the
OMF loader patches them from the RELOC/INTERSEG record, which carries the shift.
A flat binary has no loader, so before this entry `LDA #^label` in a segment at
ORG $FF40C0 shipped the label's low byte ($CE here) where the bank byte ($FF)
belongs, and `DC.W label>>16` / `PEA label>>16` shipped the label's low word.
Found rebuilding the Mark Twain ROM's AD3.5 driver (`LDA #^return ; point to
bank $FF`) and Monitor (`PEA PTRDAINFOTBL>>16`, `DC.W REALCODE>>16`,
`LDA #^MSGTBL`) from the GS/OS 6.0.1 GSFirmware source: with the fix both build
byte-identical to the ROM image's bank $FF.

The listing (-l) showed the same stored, unshifted bytes; it now shows the loaded
bytes too, while the OMF object itself is unchanged (the loader still patches it).
"""
from __future__ import annotations

import argparse, os, re, subprocess, sys, tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


ORGD = """\tMACHINE\tM65816
T\tPROC\tORG $FF40C0
\tLONGA\tOFF
\tLDA\t#^RET
\tLDA\t#(RET>>16)
\tLDA\t#>RET
\tLDA\t#<RET
\tLONGA\tON
\tPEA\tRET>>16
\tLDA\t#^RET
RET\tRTL
\tDC.W\tRET>>16
\tDC.W\tRET
\tDC.L\tRET
\tDC.B\tRET>>8
\tENDP
\tEND
"""
# RET = $FF40C0 + 2+2+2+2 + 3 + 3 = $FF40CE
WANT_ORGD = bytes([0xA9, 0xFF, 0xA9, 0xFF, 0xA9, 0x40, 0xA9, 0xCE,
                   0xF4, 0xFF, 0x00, 0xA9, 0xFF, 0x00, 0x6B,
                   0xFF, 0x00, 0xCE, 0x40, 0xCE, 0x40, 0xFF, 0x00, 0x40])
# listing line number -> loaded bytes
WANT_LST = {4: "A9 FF", 5: "A9 FF", 6: "A9 40", 7: "A9 CE", 9: "F4 FF 00", 10: "A9 FF 00",
            12: "FF 00", 13: "CE 40", 14: "CE 40 FF 00", 15: "40"}

PLAIN = """\tMACHINE\tM65816
T\tPROC
\tLONGA\tON
\tLDA\t#L
\tPEA\tL>>8
L\tRTL
\tDC.W\tL
\tENDP
\tEND
"""
# no ORG: the binary is relative to 0, L = 6
WANT_PLAIN = bytes([0xA9, 0x06, 0x00, 0xF4, 0x00, 0x00, 0x6B, 0x06, 0x00])


def run(asm: str, tmp: str, name: str, text: str, args: list[str]):
    src = os.path.join(tmp, name + ".aii")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    return subprocess.run([asm, *args, src], capture_output=True, text=True, cwd=tmp)


def listing_bytes(lst: str) -> dict[int, str]:
    out = {}
    for row in lst.splitlines():
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)", row)
        if m:
            out[int(m.group(1))] = m.group(3).strip()
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        p = run(a.asmiigs, tmp, "orgd", ORGD, ["--format", "bin", "-o", os.path.join(tmp, "orgd.bin")])
        data = open(os.path.join(tmp, "orgd.bin"), "rb").read() if os.path.exists(os.path.join(tmp, "orgd.bin")) else b""
        check("ORG $FF40C0: rc 0", p.returncode == 0, (p.stdout + p.stderr).strip()[:300])
        check("ORG $FF40C0: #^, #(x>>16), #>, #<, PEA x>>16, 16-bit #^, DC.W x>>16, DC.W, DC.L, DC.B x>>8 "
              "all carry the loaded value", data == WANT_ORGD, data.hex(" ") + " want " + WANT_ORGD.hex(" "))

        p = run(a.asmiigs, tmp, "plain", PLAIN, ["--format", "bin", "-o", os.path.join(tmp, "plain.bin")])
        data = open(os.path.join(tmp, "plain.bin"), "rb").read() if os.path.exists(os.path.join(tmp, "plain.bin")) else b""
        check("no ORG: rc 0", p.returncode == 0, (p.stdout + p.stderr).strip()[:300])
        check("no ORG: relative-to-0 image (shift 0 and >>8)", data == WANT_PLAIN,
              data.hex(" ") + " want " + WANT_PLAIN.hex(" "))

        lst = os.path.join(tmp, "orgd.lst")
        p = run(a.asmiigs, tmp, "orgd", ORGD, ["-o", os.path.join(tmp, "orgd.omf"), "-l", lst])
        rows = listing_bytes(open(lst, encoding="latin-1").read()) if os.path.exists(lst) else {}
        got = {k: rows.get(k) for k in WANT_LST}
        check("listing: every relocated operand shows its loaded bytes", p.returncode == 0 and got == WANT_LST,
              str({k: (got[k], WANT_LST[k]) for k in WANT_LST if got[k] != WANT_LST[k]}))
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())