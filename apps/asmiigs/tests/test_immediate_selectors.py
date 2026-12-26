#!/usr/bin/env python3
"""Execute ORCA immediate selectors on imported addresses at different load bases.

ORCA/M 2.1 FSntx.asm, SOPND/LB3--LB6: #< leaves the address unshifted,
#> shifts by eight and #^ by sixteen; LONGA/LONGI choose the emitted width.
This differs from the byte-valued unary operators inside data expressions.
"""
from __future__ import annotations
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "scripts"))
from corpus_roundtrip import segment_code


def main() -> int:
    ap = argparse.ArgumentParser()
    for name in ("asmiigs", "linkiigs", "sim"):
        ap.add_argument("--" + name, type=Path, required=True)
    args = ap.parse_args()
    tools = {name: getattr(args, name).resolve() for name in ("asmiigs", "linkiigs", "sim")}
    failures = []
    with tempfile.TemporaryDirectory(prefix="immediate-selectors-") as td:
        work = Path(td)

        def run(tool, *command):
            result = subprocess.run([str(tools[tool]), *map(str, command)], cwd=work,
                                    capture_output=True, text=True, errors="replace", timeout=60)
            if result.returncode:
                failures.append(f"{tool} {' '.join(map(str, command))}: {result.stdout}{result.stderr}")
            return result.returncode == 0

        cases = []
        source = [" MACHINE 65816", "Main PROC", " IMPORT helper,ABSVAL"]
        address = 0x4000
        for bits in (16, 8):
            source += [" REP #$30" if bits == 16 else " SEP #$30",
                       " LONGA ON" if bits == 16 else " LONGA OFF",
                       " LONGI ON" if bits == 16 else " LONGI OFF"]
            for target in ("helper", "helper+$123", "helper-$234", "local_target",
                           "ABSVAL", "ABSVAL+$123", "ABSVAL-$234", "$123456"):
                for selector, shift in (("<", 0), (">", 8), ("^", 16)):
                    source += [f" LDA #{selector}{target}", f" STA >${address:06X}"]
                    cases.append((address, bits, target, shift))
                    address += 2
            # The X register obeys LONGI independently of the selector too.
            for selector, shift in (("<", 0), (">", 8), ("^", 16)):
                source += [f" LDX #{selector}helper", " TXA", f" STA >${address:06X}"]
                cases.append((address, bits, "helper", shift))
                address += 2
        source += [" STP", "local_target NOP"]
        data_cases = []
        data_size = 0
        for target in ("helper+$123", "helper-$234", "ABSVAL+$123", "ABSVAL-$234"):
            for directive, size in (("DC I1'{}'", 1), ("DC I2'{}'", 2),
                                    ("DC I3'{}'", 3), ("DC I4'{}'", 4),
                                    ("DW {}", 2), ("ADR {}", 3), ("DC.L {}", 4)):
                source.append(" " + directive.format(target))
                data_cases.append((data_size, size, target))
                data_size += size
        source += [" ENDP"]
        (work / "main.s").write_text("\n".join(source) + "\n")
        (work / "helper.s").write_text(
            " MACHINE 65816\nProvider PROC\n"
            " EXPORT helper\n"  # cross-file; ENTRY is file-scoped (GSOS61-39)
            " DS $123\nhelper NOP\n RTL\n ENDP\n"
            "Constants PROC\n ENTRY ABSVAL\nABSVAL GEQU $123456\n ENDP\n")
        if not run("asmiigs", "main.s", "-o", "main.omf") or not run("asmiigs", "helper.s", "-o", "helper.omf"):
            print("FAIL: " + "\n".join(failures)); return 1
        main_size = sum(len(data) for _, data in segment_code(str(work / "main.omf")))
        for link_base in (0x2000, 0x231200):
            for mode, flags in (("object", []), ("load", ["--load-file"])):
                if not run("linkiigs", "main.omf", "helper.omf", "--base", hex(link_base),
                           *flags, "-o", "linked.omf"):
                    continue
                # Put helper just below a bank boundary in the second run:
                # +$123 must carry into the bank before #> / #^ selects it.
                for load_base in (0x4800, 0x45FFF0 - main_size - 0x123):
                    helper = load_base + main_size + 0x123
                    values = {"helper": helper, "helper+$123": helper + 0x123,
                              "helper-$234": helper - 0x234,
                              "local_target": load_base + main_size - data_size - 1,
                              "ABSVAL": 0x123456, "ABSVAL+$123": 0x123579,
                              "ABSVAL-$234": 0x123222, "$123456": 0x123456}
                    assertions = []
                    for at, bits, target, shift in cases:
                        value = values[target]
                        value = (value >> shift) & ((1 << bits) - 1)
                        assertions.append(f"{at:X}:{bits}={value:0{bits // 4}X}")
                    for offset, size, target in data_cases:
                        for b in range(size):
                            at = load_base + main_size - data_size + offset + b
                            value = (values[target] >> (8 * b)) & 0xFF
                            assertions.append(f"{at:X}:8={value:02X}")
                    run("sim", "linked.omf", f"{load_base:X}", *assertions)
        # Apple's AD35driver stores the selected high byte for #>return,
        # even when an explicit relocation retains the full address target.
        # Pin both widths without requiring the external firmware tree.
        (work / "local.s").write_text(
            "Code PROC\n LONGA ON\n LDA #>target\n LONGA OFF\n"
            " LDA #>target\n DS $123\ntarget NOP\n ENDP\n")
        if run("asmiigs", "local.s", "-o", "local.omf"):
            raw = b"".join(data for _, data in segment_code(str(work / "local.omf")))
            if raw[:5] != bytes.fromhex("A9 01 00 A9 01"):
                failures.append(f"local high-byte placeholder changed: {raw[:5].hex()}")
        # Keep value operators in data expressions byte-valued.
        (work / "data.s").write_text("Data PROC\n DW <$123456,>$123456,^$123456\n ENDP\n")
        if run("asmiigs", "data.s", "-o", "data.omf"):
            raw = b"".join(data for _, data in segment_code(str(work / "data.omf")))
            if raw != bytes.fromhex("56 00 34 00 12 00"):
                failures.append(f"data expression selectors changed: {raw.hex()}")
    if failures:
        print("FAIL: " + "\n".join(failures)); return 1
    print("PASS: 432 executed selector values and 608 data bytes across widths, local labels, imports, signed addends, and load bases; stored high bytes and data expressions verified")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
