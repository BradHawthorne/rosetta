#!/usr/bin/env python3
"""Round-trip validation: disassemble → reassemble → binary compare.

Usage:
    python roundtrip_test.py [--deasmiigs PATH] [--asmiigs PATH] [binary ...]

If no binaries specified, runs the built-in test suite.
"""

import argparse
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


class RoundTripTest:
    """Test case for one binary."""

    def __init__(self, name, path, load_addr, entry_addr, cpu="6502", extra_flags=None):
        self.name = name
        self.path = path
        self.load_addr = load_addr
        self.entry_addr = entry_addr
        self.cpu = cpu
        self.extra_flags = extra_flags or []


def extract_omf_code(omf_path):
    """Extract code body from OMF file.

    Handles the common case: single segment with LCONST record.
    Returns bytes or None on failure.
    """
    with open(omf_path, "rb") as f:
        data = f.read()

    if len(data) < 0x2C:
        return None

    # Canonical OMF v2.1 segment header (was a stale lib65816 49-byte layout with
    # name_len@49 + wrong record sizes — the same self-consistent-but-spec-wrong
    # class as omf_image_diff.py/omf_compare.py). BYTECNT@0 (u32) = total segment
    # size; DISPDATA@0x2A (u16) = offset to the body (past LOADNAME + Pascal SEGNAME).
    byte_count = struct.unpack_from("<I", data, 0)[0]
    if byte_count > len(data):
        return None
    body_start = struct.unpack_from("<H", data, 0x2A)[0]  # DISPDATA
    if body_start < 0x2C or body_start > byte_count:
        return None

    # Walk OMF records starting at the body
    code = bytearray()
    pos = body_start
    while pos < byte_count:
        if pos >= len(data):
            break
        rec_type = data[pos]
        pos += 1

        if rec_type == 0x00:  # END
            break
        elif rec_type == 0xF2:  # LCONST (4-byte length)
            if pos + 4 > len(data):
                break
            count = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            if pos + count > len(data):
                break
            code.extend(data[pos:pos + count])
            pos += count
        elif rec_type == 0xF1:  # CONST (1-byte length)
            if pos >= len(data):
                break
            count = data[pos]
            pos += 1
            if pos + count > len(data):
                break
            code.extend(data[pos:pos + count])
            pos += count
        elif rec_type == 0xF4:  # DS (define storage — zeros)
            if pos + 4 > len(data):
                break
            count = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            code.extend(b"\x00" * count)
        # Record-body sizes are AFTER the opcode byte (already consumed above):
        #   $E2 full RELOC     = size+shift+off(4)+val(4)              = 10
        #   $E3 full INTERSEG  = size+shift+off(4)+file(2)+seg(2)+t(4) = 14
        #   $F5 cRELOC         = size+shift+off(2)+val(2)              =  6
        #   $F6 cINTERSEG      = size+shift+off(2)+seg(1)+off(2)       =  7
        elif rec_type == 0xE2:  # full RELOC
            pos += 10
        elif rec_type == 0xE3:  # full INTERSEG
            pos += 14
        elif rec_type == 0xF5:  # cRELOC
            pos += 6
        elif rec_type == 0xF6:  # cINTERSEG
            pos += 7
        elif rec_type == 0xF7:  # SUPER: 4-byte length then that many body bytes
            if pos + 4 > len(data):
                break
            count = struct.unpack_from("<I", data, pos)[0]
            pos += 4 + count
        elif rec_type in (0xE6, 0xF4):  # GLOBAL ($E6) / ENTRY ($F4): Pascal name + type + value
            if pos >= len(data):
                break
            slen = data[pos]
            pos += 1 + slen + 5
        else:
            print(f"  Warning: unknown OMF record 0x{rec_type:02X} at offset {pos - 1}")
            break

    return bytes(code)


def run_roundtrip(test, deasmiigs, asmiigs, tmpdir, verbose=False, fail_on_warnings=True):
    """Run a single round-trip test. Returns (passed, message)."""

    if not os.path.exists(test.path):
        return False, f"Binary not found: {test.path}"

    asm_path = os.path.join(tmpdir, f"{test.name}.s")
    omf_path = os.path.join(tmpdir, f"{test.name}.omf")

    # Step 1: Disassemble
    cmd = [
        deasmiigs,
        "--cpu", test.cpu,
        "--format", "binary",
        "--load", f"0x{test.load_addr:04X}",
        "--entry", f"0x{test.entry_addr:04X}",
        "--apple2-rom",
        "--equates",
        *test.extra_flags,
        test.path,
        "-o", asm_path,
    ]
    if verbose:
        print(f"  Disassemble: {' '.join(cmd)}")

    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        return False, f"Disassembly failed: {result.stderr.strip()}"

    if not os.path.exists(asm_path):
        return False, "Disassembly produced no output"

    # Step 2: Reassemble
    cmd = [asmiigs, asm_path, "-o", omf_path]
    if verbose:
        print(f"  Assemble: {' '.join(cmd)}")

    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        return False, f"Assembly failed: {result.stderr.strip()}"

    # Treat assembler diagnostics as failures by default so validation
    # doesn't report pass on warning-laden output.
    diagnostics = [l for l in result.stderr.splitlines() if "Warning" in l or "Error" in l]
    if diagnostics:
        if verbose:
            for d in diagnostics:
                print(f"    {d}")
        has_error = any("Error" in d for d in diagnostics)
        if has_error or fail_on_warnings:
            kind = "diagnostics" if has_error else "warnings"
            joined = "; ".join(diagnostics[:5])
            return False, f"Assembly emitted {kind}: {joined}"

    if not os.path.exists(omf_path):
        return False, "Assembly produced no output"

    # Step 3: Extract code from OMF
    code = extract_omf_code(omf_path)
    if code is None:
        return False, "Failed to extract code from OMF"

    # Step 4: Compare
    with open(test.path, "rb") as f:
        original = f.read()

    if len(original) != len(code):
        return False, f"Size mismatch: original={len(original)} reassembled={len(code)}"

    if original == code:
        return True, f"PASS ({len(original)} bytes identical)"

    # Find differences
    diffs = []
    for i in range(len(original)):
        if original[i] != code[i]:
            diffs.append(i)

    msg = f"FAIL: {len(diffs)} byte differences"
    if verbose:
        for d in diffs[:10]:
            addr = test.load_addr + d
            msg += f"\n    ${addr:04X} (offset {d}): orig=${original[d]:02X} got=${code[d]:02X}"
        if len(diffs) > 10:
            msg += f"\n    ... and {len(diffs) - 10} more"

    return False, msg


def find_tool(name, build_dir):
    """Find a tool executable in the build directory."""
    candidates = [
        os.path.join(build_dir, name, "Release", f"{name}.exe"),
        os.path.join(build_dir, name, f"{name}.exe"),
        os.path.join(build_dir, name, name),
        os.path.join(build_dir, name, "Release", name),
    ]
    for c in candidates:
        if os.path.exists(c):
            return c
    return None


def main():
    parser = argparse.ArgumentParser(description="Round-trip validation test suite")
    parser.add_argument("--deasmiigs", help="Path to deasmiigs executable")
    parser.add_argument("--asmiigs", help="Path to asmiigs executable")
    parser.add_argument("--build-dir", default="build", help="Build directory (default: build)")
    parser.add_argument("--verbose", "-v", action="store_true", help="Show detailed output")
    parser.add_argument(
        "--allow-warnings",
        action="store_true",
        help="Allow assembler warnings without failing the test"
    )
    parser.add_argument("binaries", nargs="*", help="Additional binaries to test (format: name:path:load:entry)")
    args = parser.parse_args()

    # Find tools
    script_dir = os.path.dirname(os.path.abspath(__file__))
    project_dir = os.path.dirname(script_dir)
    build_dir = os.path.join(project_dir, args.build_dir)

    deasmiigs = args.deasmiigs or find_tool("deasmiigs", build_dir)
    asmiigs = args.asmiigs or find_tool("asmiigs", build_dir)

    if not deasmiigs or not os.path.exists(deasmiigs):
        print(f"Error: deasmiigs not found (tried {deasmiigs})")
        sys.exit(1)
    if not asmiigs or not os.path.exists(asmiigs):
        print(f"Error: asmiigs not found (tried {asmiigs})")
        sys.exit(1)

    # Built-in test suite
    tests = []

    # ABM (Anti-Ballistic Missile) — 6502 Apple II game
    abm_path = os.path.join(
        os.environ.get("TEMP", "/tmp"), "claude",
        "D--Projects-rosetta-v2",
        "5439a5de-5b0a-43de-b972-282df3c9ae17",
        "scratchpad", "cp2test", "ABM#06080f"
    )
    if os.path.exists(abm_path):
        tests.append(RoundTripTest("ABM", abm_path, 0x0800, 0x0800, "6502"))

    # Add user-specified binaries
    for spec in args.binaries:
        parts = spec.split(":")
        if len(parts) != 4:
            print(f"Warning: invalid binary spec '{spec}' (expected name:path:load:entry)")
            continue
        name, path, load, entry = parts
        tests.append(RoundTripTest(name, path, int(load, 0), int(entry, 0), "6502"))

    if not tests:
        print("No test binaries found. Specify with: name:path:load_addr:entry_addr")
        sys.exit(1)

    # Run tests
    print(f"Round-Trip Validation Suite")
    print(f"==========================")
    print(f"deasmiigs: {deasmiigs}")
    print(f"asmiigs:   {asmiigs}")
    print(f"Tests:     {len(tests)}")
    print()

    passed = 0
    failed = 0

    with tempfile.TemporaryDirectory(prefix="roundtrip_") as tmpdir:
        for test in tests:
            print(f"  [{test.name}] ", end="", flush=True)
            ok, msg = run_roundtrip(
                test,
                deasmiigs,
                asmiigs,
                tmpdir,
                args.verbose,
                fail_on_warnings=not args.allow_warnings,
            )
            if ok:
                passed += 1
                print(msg)
            else:
                failed += 1
                print(msg)

    print()
    print(f"Results: {passed} passed, {failed} failed, {passed + failed} total")
    sys.exit(0 if failed == 0 else 1)


if __name__ == "__main__":
    main()
