#!/usr/bin/env python3
"""Input segments are placed in input order.  Ledger LNK-15, LNK-56, LNK-66.

Neither original linker sorts input segments by kind or ORG: ORCA/M 2.0 pp. 184-185 (subroutines are
"taken from this file in the order encountered, linked, and then placed in the load module") and p. 331
(an ORG before a later START is met by inserting zeros); MPW LinkIIGS keeps declaration order
(GSFirmware/Serial/Serial.make: C1SEG, C2SEG, SERIAL with no -lseg become Serial, Serial.2, Serial.3 =
C1xx, C2xx, Serial).  LNK-66 removed linkiigs's kind/ORG sort and ROSETTA_HDR_XSEG, the switch that
turned it off; setting that variable now changes nothing.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def output_segments(path: Path) -> list[tuple[str, bytes]]:
    raw = path.read_bytes()
    segments = []
    at = 0
    while at < len(raw):
        size = struct.unpack_from("<I", raw, at)[0]
        name_at, data_at = struct.unpack_from("<HH", raw, at + 40)
        name_at += at + 10
        name = raw[name_at + 1:name_at + 1 + raw[name_at]].decode("ascii")
        pos = at + data_at
        data = bytearray()
        while raw[pos] != 0:
            op = raw[pos]
            if op <= 0xDF:
                data.extend(raw[pos + 1:pos + 1 + op])
                pos += 1 + op
            elif op == 0xF2:
                count = struct.unpack_from("<I", raw, pos + 1)[0]
                data.extend(raw[pos + 5:pos + 5 + count])
                pos += 5 + count
            elif op == 0xF1:
                count = struct.unpack_from("<I", raw, pos + 1)[0]
                data.extend(bytes(count))
                pos += 5
            else:
                raise AssertionError(f"unexpected load-file record {op:#x}")
        assert size > 0 and at + size <= len(raw)
        segments.append((name, bytes(data)))
        at += size
    assert at == len(raw)
    return segments


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    args = parser.parse_args()
    assembler, linker = args.asmiigs.resolve(), args.linkiigs.resolve()
    # Every case runs with the removed ROSETTA_HDR_XSEG unset and set to 1;
    # the output must be the same (LNK-66).
    env = dict(os.environ)
    env.pop("ROSETTA_HDR_XSEG", None)
    failures = []
    with tempfile.TemporaryDirectory(prefix="link-cli-order-") as td:
        work = Path(td)
        metadata_cases = (
            ("data_first", 0xD1, 1, 0),
            ("code_first", 0xC1, 0, 0),
            ("fixed_high", 0xF2, 0, 0x3000),
            ("fixed_low", 0xF1, 0, 0x2000),
            ("data_second", 0xD2, 1, 0),
            ("code_second", 0xC2, 0, 0),
            ("fixed_low_tie", 0xF3, 0, 0x2000),
        )
        for name, value, kind, org in (("one", 0x11, 0, 0), ("two", 0x22, 0, 0),
                                       *metadata_cases):
            source = f"{name} PROC\n DB ${value:02X}\n ENDP\n"
            (work / f"{name}.s").write_text(source, encoding="utf-8")
            result = subprocess.run([str(assembler), f"{name}.s", "-o", f"{name}.omf"],
                                    cwd=work, capture_output=True, text=True, timeout=60)
            if result.returncode:
                print(f"FAIL: assemble {name}: {result.stdout}{result.stderr}")
                return 1
            # The assembler first writes an empty ~MAIN, then the named PROC.
            # Supply explicit OMF type/origin metadata to test linker priorities.
            obj = bytearray((work / f"{name}.omf").read_bytes())
            proc_at = struct.unpack_from("<I", obj)[0]
            struct.pack_into("<H", obj, proc_at + 20, kind)
            struct.pack_into("<I", obj, proc_at + 24, org)
            if name in ("one", "two"):
                # LNK-30: the output is named by the first input's LOADNAME.  A
                # PROC's is `main` (ASM-103); give these the segment's own name,
                # as an ORCA START has, so the name still shows which came first.
                dispname = struct.unpack_from("<H", obj, proc_at + 0x28)[0]
                obj[proc_at + dispname:proc_at + dispname + 10] = name.encode().ljust(10)
            (work / f"{name}.omf").write_bytes(obj)
        (work / "-input.omf").write_bytes((work / "one.omf").read_bytes())
        (work / "-lseg").write_bytes((work / "two.omf").read_bytes())
        # Distinct payloads expose the entire group/type/ORG/insertion order.
        ordered_inputs = [f"{name}.omf({name})" for name, _, _, _ in metadata_cases]
        cases = [
            ("interleaved", ["-lseg", "FIRST", "one.omf(one)", "-lseg", "SECOND", "two.omf(two)"],
             [("FIRST", b"\x11"), ("SECOND", b"\x22")]),
            # LNK-37: an object named before the first -lseg is its own load
            # segment `main`, as MPW LinkIIGS builds Apple's TOOL016.
            ("object_before_group", ["one.omf(one)", "-lseg", "FIRST", "two.omf(two)"],
             [("main", b"\x11"), ("FIRST", b"\x22")]),
            ("dash_input", ["--", "-input.omf(one)"], [("one", b"\x11")]),
            ("terminator_group", ["-lseg", "FIRST", "--", "-input.omf(one)", "-lseg(two)"],
             [("FIRST", b"\x11\x22")]),
            ("object_then_terminator", ["one.omf(one)", "--", "two.omf(two)"],
             [("one", b"\x11\x22")]),
        ]
        for mode in ("unset", "removed_switch_set"):
            mode_env = env if mode == "unset" else dict(env, ROSETTA_HDR_XSEG="1")
            # Declaration order, with or without -lseg (LNK-56, LNK-66).  F2
            # (ORG $3000) anchors the group; F1 and F3 (ORG $2000) lie behind
            # it, so nothing is zero-filled.  The removed kind/ORG sort gave
            # f1 f3 f2 d1 c1 d2 c2 for the link without -lseg.
            mixed_expected = bytes.fromhex("d1 c1 f2 f1 d2 c2 f3")
            mode_cases = cases + [
                ("priority_origin_ties", ["-lseg", "FIRST", *ordered_inputs,
                                          "-lseg", "SECOND", "two.omf(two)"],
                 [("FIRST", mixed_expected), ("SECOND", b"\x22")]),
                # No -lseg: input order, and a forward ORG is met with zeros
                # (ORCA/M 2.0 p. 331).  The removed sort put the ORG'd segment
                # first and data after code.
                ("no_lseg_forward_org", ["code_first.omf(code_first)", "fixed_low.omf(fixed_low)"],
                 [("main", b"\xc1" + bytes(0x1FFF) + b"\xf1")]),
                ("no_lseg_input_order", ["code_second.omf(code_second)", "data_first.omf(data_first)",
                                         "code_first.omf(code_first)"],
                 [("main", b"\xc2\xd1\xc1")]),
                ("reverse_inputs", ["two.omf(two)", "one.omf(one)"],
                 [("two", b"\x22\x11")]),
            ]
            for name, inputs, expected in mode_cases:
                label = f"{mode}/{name}"
                result = subprocess.run([str(linker), "--load-file", "-o", f"{name}.omf", *inputs],
                                        cwd=work, env=mode_env, capture_output=True, text=True, timeout=60)
                if result.returncode:
                    failures.append(f"{label}: exit {result.returncode}: {result.stdout}{result.stderr}")
                    continue
                try:
                    actual = output_segments(work / f"{name}.omf")
                    if actual != expected:
                        failures.append(f"{label}: expected {expected!r}, got {actual!r}")
                except (AssertionError, IndexError, struct.error) as exc:
                    failures.append(f"{label}: {exc}")
            # An ORG below the bytes already written cannot be met in input
            # order; it is refused with both addresses, not appended (LNK-66).
            result = subprocess.run([str(linker), "--load-file", "-o", "back.omf",
                                     "fixed_high.omf(fixed_high)", "fixed_low.omf(fixed_low)"],
                                    cwd=work, env=mode_env, capture_output=True, text=True, timeout=60)
            text = result.stdout + result.stderr
            if result.returncode == 0 or "$002000" not in text or "$003001" not in text:
                failures.append(f"{mode}/no_lseg_backward_org: expected a refusal naming $002000 and "
                                f"$003001, got rc={result.returncode} {text.strip()[:200]}")
    if failures:
        print("FAIL: " + "\n".join(failures))
        return 1
    blob = linker.read_bytes()
    if b"ROSETTA_HDR_XSEG\0" in blob:
        print("FAIL: linkiigs still reads ROSETTA_HDR_XSEG")
        return 1
    print("PASS: input order is kept with and without -lseg; ROSETTA_HDR_XSEG is gone")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
