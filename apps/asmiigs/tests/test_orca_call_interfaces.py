#!/usr/bin/env python3
"""Byte-level contracts for ORCA's direct, inline and debugger interfaces.

Reference contracts: ORCA AInclude M16.GSOS, M16.ProDOS, M16.MIDI and
M16.QuickDraw; GS/OS class-0/class-1 dispatch uses $E100A8 followed by
the 16-bit call number and a 32-bit parameter-block address. M16.Debug's NAME
macro preserves the routine label and optionally emits the $7771 name marker.
"""
from pathlib import Path
import argparse
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--layer", type=Path, default=ROOT / "stdlib/orca-compat")
    args = parser.parse_args()
    cases = [
        ("M16.GSOS", "_OpenGS $123456", "22 a8 00 e1 10 20 56 34 12 00"),
        ("M16.GSOS", "_ReadGS $987654", "22 a8 00 e1 12 20 54 76 98 00"),
        ("M16.ProDOS", "_OPEN $123456", "22 a8 00 e1 10 00 56 34 12 00"),
        ("M16.ProDOS", "_CLOSEPD $987654", "22 a8 00 e1 14 00 54 76 98 00"),
        ("M16.MIDI", "_MidiInputPoll", "22 b2 01 e1"),
        ("M16.QuickDraw", "_QDBootInit $123456", "22 a8 00 e1 04 01 56 34 12 00"),
        ("M16.Debug", "DebugSymbols GEQU 0\nroutine name\n NOP", "ea"),
        ("M16.Debug", "DebugSymbols GEQU 1\nroutine name\n NOP", "82 0a 00 71 77 07 72 6f 75 74 69 6e 65 ea"),
    ]
    failures = []
    with tempfile.TemporaryDirectory(prefix="orca-call-contract-") as folder:
        work = Path(folder)
        for i, (include, macro, expected) in enumerate(cases):
            source, obj = work / f"case{i}.s", work / f"case{i}.omf"
            # An ORCA/M source: MCOPY is ORCA/M's and APW's, not MPW's (ledger ASM-202).
            source.write_text(f"Case{i} START\n LONGA ON\n LONGI ON\n MCOPY {include}\n"
                              f"{macro if include == 'M16.Debug' else ' ' + macro}\n END\n")
            result = subprocess.run([str(args.asmiigs.resolve()), str(source), "-o", str(obj),
                                     "-I", str(args.layer.resolve())], capture_output=True,
                                    text=True, errors="replace", timeout=30)
            if result.returncode or "Cannot include file:" in result.stderr:
                failures.append(f"{macro}: assembly failed: {result.stderr.strip()}")
                continue
            actual = b"".join(data for _, data in segment_code(str(obj)))
            if actual != bytes.fromhex(expected):
                failures.append(f"{macro}: expected {expected}; got {actual.hex(' ')}")
    for failure in failures:
        print("FAIL:", failure)
    if failures:
        return 1
    print(f"PASS: {len(cases)} ORCA direct, inline and debugger interfaces match their byte contracts")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
