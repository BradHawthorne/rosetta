#!/usr/bin/env python3
"""Source-Recovery Regression Test Suite

Validates the source recovery pipeline features:
- Equate substitution (hardware, ROM, zero-page, DP inferred)
- String directives (ASC/DB)
- Data typing (DB, DS, DW)
- Name inference (pattern-based + propagation)
- Quality metrics
- Round-trip validation (disassemble -> reassemble -> binary compare)

Usage: python test_cidar_regression.py [--deasmiigs PATH] [--asmiigs PATH]
"""

import argparse
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import tempfile


def find_tools(args):
    """Locate deasmiigs and asmiigs executables."""
    # Try common build paths
    base = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    candidates_dasm = [
        args.deasmiigs if args.deasmiigs else None,
        os.path.join(base, "build", "deasmiigs", "Release", "deasmiigs.exe"),
        os.path.join(base, "build", "deasmiigs", "deasmiigs.exe"),
        os.path.join(base, "build", "deasmiigs", "deasmiigs"),
    ]
    candidates_asm = [
        args.asmiigs if args.asmiigs else None,
        os.path.join(base, "build", "asmiigs", "Release", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "asmiigs.exe"),
        os.path.join(base, "build", "asmiigs", "asmiigs"),
    ]
    dasm = next((c for c in candidates_dasm if c and os.path.exists(c)), None)
    asm = next((c for c in candidates_asm if c and os.path.exists(c)), None)
    if not dasm:
        print("ERROR: Cannot find deasmiigs executable")
        sys.exit(1)
    if not asm:
        print("ERROR: Cannot find asmiigs executable")
        sys.exit(1)
    return dasm, asm


def create_test_binary(tmpdir):
    """Create a minimal raw 6502 binary that exercises key features."""
    # A small 6502 binary with known patterns:
    # - Code at $0800 (entry point)
    # - JSR to subroutine
    # - Hardware access ($C030 speaker, $C000 keyboard)
    # - String data
    # - Zero-fill region
    # - Jump table
    code = bytearray()
    # $0800: LDX #$00
    code += bytes([0xA2, 0x00])
    # $0802: JSR $0820 (call subroutine)
    code += bytes([0x20, 0x20, 0x08])
    # $0805: LDA $C000 (read keyboard)
    code += bytes([0xAD, 0x00, 0xC0])
    # $0808: CMP #$8D (compare with RETURN)
    code += bytes([0xC9, 0x8D])
    # $080A: BNE $0805 (loop back)
    code += bytes([0xD0, 0xF9])
    # $080C: STA $C010 (clear keyboard strobe)
    code += bytes([0x8D, 0x10, 0xC0])
    # $080F: JMP $0805 (main loop)
    code += bytes([0x4C, 0x05, 0x08])
    # $0812-$081F: String data "HELLO WORLD\r\0"
    hello = b"\xC8\xC5\xCC\xCC\xCF\xA0\xD7\xCF\xD2\xCC\xC4\x8D\x00"
    code += hello
    code += bytes([0x00] * (0x20 - 0x12 - len(hello)))  # pad to $0820
    # $0820: Subroutine - toggle speaker
    # LDA $C030
    code += bytes([0xAD, 0x30, 0xC0])
    # $0823: RTS
    code += bytes([0x60])
    # $0824-$082F: Zero-fill region
    code += bytes([0x00] * 12)
    # $0830: Jump table (3 entries)
    code += struct.pack("<HHH", 0x0800, 0x0805, 0x0820)
    # $0836: More data
    code += bytes([0xFF] * 10)

    path = os.path.join(tmpdir, "test_recovery.bin")
    with open(path, "wb") as f:
        f.write(bytes(code))
    return path


def _build_omf_segment(seg_name, seg_num, data, entry=0, relocs=None):
    """Build a minimal OMF v2.1 segment blob."""
    if relocs is None:
        relocs = []

    name_bytes = seg_name.encode("ascii")
    if len(name_bytes) > 255:
        raise ValueError("segment name too long")
    load_name = name_bytes[:10].ljust(10, b" ")

    body = bytearray()
    if len(data) <= 0xDF:
        body.append(len(data))  # CONST short record
        body.extend(data)
    else:
        body.append(0xF2)  # LCONST
        body.extend(struct.pack("<I", len(data)))
        body.extend(data)

    for size, shift, offset, value in relocs:
        body.append(0xF5)  # cRELOC: size(1) + shift(1) + offset(2) + value(2)
        body.append(size & 0xFF)
        body.append(shift & 0xFF)
        body.extend(struct.pack("<H", offset & 0xFFFF))
        body.extend(struct.pack("<H", value & 0xFFFF))

    body.append(0x00)  # END

    # Canonical OMF v2.1 header: 44 fixed bytes + 10-byte LOADNAME + Pascal
    # SEGNAME (1 length byte + name). DISPNAME/DISPDATA are the displacements to
    # the LOADNAME and the body (matches lib65816/omf.c + liblink).
    disp_name = 44                                   # LOADNAME follows the header
    disp_data = 44 + 10 + 1 + len(name_bytes)        # body follows the SEGNAME
    byte_count = disp_data + len(body)
    header = bytearray()
    header.extend(struct.pack("<I", byte_count))     # 0x00 BYTECNT
    header.extend(struct.pack("<I", 0))              # 0x04 RESSPC
    header.extend(struct.pack("<I", len(data)))      # 0x08 LENGTH
    header.append(0)                                 # 0x0C reserved
    header.append(0)                                 # 0x0D LABLEN
    header.append(4)                                 # 0x0E NUMLEN
    header.append(2)                                 # 0x0F VERSION (v2)
    header.extend(struct.pack("<I", 0x00010000))     # 0x10 BANKSIZE
    header.extend(struct.pack("<H", 0x0000))         # 0x14 KIND (code)
    header.extend(struct.pack("<H", 0))              # 0x16 reserved
    header.extend(struct.pack("<I", 0))              # 0x18 ORG
    header.extend(struct.pack("<I", 0))              # 0x1C ALIGN
    header.append(0)                                 # 0x20 NUMSEX
    header.append(0)                                 # 0x21 LCBANK
    header.extend(struct.pack("<H", seg_num))        # 0x22 SEGNUM
    header.extend(struct.pack("<I", entry))          # 0x24 ENTRY
    header.extend(struct.pack("<H", disp_name))      # 0x28 DISPNAME
    header.extend(struct.pack("<H", disp_data))      # 0x2A DISPDATA  (=44 here)
    header.extend(load_name)                         # 0x2C LOADNAME (10)
    header.append(len(name_bytes))                   # Pascal SEGNAME length
    header.extend(name_bytes)                        # SEGNAME

    return bytes(header + body)


def create_reloc_multiseg_omf(tmpdir):
    """Create a 2-segment OMF fixture with a segment-local cRELOC target.

    Segment 0 provides the entry point (RTS at offset 0).
    Segment 1 contains hidden code at offset $50 and a cRELOC at $10
    pointing to that hidden code. This exercises relocation-based heuristic
    entry discovery with non-zero segment base offsets.
    """
    seg1 = bytearray([0x60] + [0x00] * 31)  # 32 bytes
    seg2 = bytearray([0x00] * 120)

    ptr_off = 0x10
    hidden_off = 0x50
    seg2[ptr_off:ptr_off + 2] = struct.pack("<H", hidden_off)
    seg2[hidden_off:hidden_off + 3] = bytes([0xA9, 0x2A, 0x60])  # LDA #$2A ; RTS

    blob = (
        _build_omf_segment("~SEG1", 1, bytes(seg1), entry=0, relocs=[]) +
        _build_omf_segment("~SEG2", 2, bytes(seg2), entry=0,
                           relocs=[(2, 0, ptr_off, hidden_off)])
    )

    path = os.path.join(tmpdir, "reloc_multiseg.omf")
    with open(path, "wb") as f:
        f.write(blob)

    hidden_addr = len(seg1) + hidden_off  # base_address defaults to 0
    return path, hidden_addr


def run(cmd, check=True):
    """Run a command and return (returncode, stdout, stderr)."""
    r = subprocess.run(cmd, capture_output=True, text=True)
    if check and r.returncode != 0:
        print(f"  Command failed: {' '.join(cmd)}")
        print(f"  stderr: {r.stderr[:500]}")
    return r.returncode, r.stdout, r.stderr


def extract_omf_code(path):
    """Extract code bytes from an OMF segment.

    Tries record parsing first (CONST/LCONST/DS). Falls back to raw
    DISPDATA..DISPDATA+LENGTH for simple fixture-style OMF payloads.
    Returns (bytes, None) on success or (None, error_message) on failure.
    """
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as e:
        return None, f"cannot read OMF: {e}"

    if len(data) < 60:
        return None, "OMF too small (<60 bytes)"

    try:
        byte_count = struct.unpack_from("<I", data, 0)[0]
        declared_len = struct.unpack_from("<I", data, 8)[0]
    except struct.error:
        return None, "OMF header unpack failed"

    limit = len(data)
    if 0 < byte_count <= len(data):
        limit = byte_count

    # Try OMF record parsing first (works for asmiigs output).
    # Canonical OMF v2.1: the body follows the 44-byte fixed header + a 10-byte
    # LOADNAME + a Pascal SEGNAME (1 length byte + name). DISPNAME (u16 @ 0x28)
    # is the displacement from the segment start to the LOADNAME field.
    if len(data) >= 44:
        dispname = struct.unpack_from("<H", data, 0x28)[0]
        segname_off = dispname + 10
        if 0 < segname_off < len(data):
            pos = segname_off + 1 + data[segname_off]
        else:
            pos = 0
    else:
        pos = 0

    code = bytearray()
    parse_ok = True
    saw_records = False
    while pos > 0 and pos < limit:
        rec = data[pos]
        pos += 1
        if rec == 0x00:  # END
            saw_records = True
            break
        if 0x01 <= rec <= 0xDF:  # short CONST
            saw_records = True
            count = rec
            if pos + count > limit:
                parse_ok = False
                break
            code.extend(data[pos:pos + count])
            pos += count
            continue
        if rec == 0xF1:  # DS: reserve count(u32) zero bytes (no data follows)
            saw_records = True
            if pos + 4 > limit:
                parse_ok = False
                break
            count = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            code.extend(b"\x00" * count)
            continue
        if rec == 0xF2:  # LCONST
            saw_records = True
            if pos + 4 > limit:
                parse_ok = False
                break
            count = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            if pos + count > limit:
                parse_ok = False
                break
            code.extend(data[pos:pos + count])
            pos += count
            continue
        if rec == 0xF4:  # ENTRY symbol: name_len(1) + name + type(2) + value(3)
            saw_records = True
            if pos >= limit:
                parse_ok = False
                break
            name_len = data[pos]
            pos += 1 + name_len + 2 + 3
            if pos > limit:
                parse_ok = False
                break
            continue
        if rec == 0xE2:  # RELOC: size(1) + shift(1) + offset(4) + value(4)
            saw_records = True
            if pos + 10 > limit:
                parse_ok = False
                break
            pos += 10
            continue
        if rec == 0xE3:  # INTERSEG: size(1) + shift(1) + offset(4) + file(2) + seg(2) + target(4)
            saw_records = True
            if pos + 14 > limit:
                parse_ok = False
                break
            pos += 14
            continue
        if rec == 0xF5:  # cRELOC: size(1) + shift(1) + offset(2) + value(2)
            saw_records = True
            if pos + 6 > limit:
                parse_ok = False
                break
            pos += 6
            continue
        if rec == 0xF6:  # cINTERSEG: size(1) + shift(1) + offset(2) + seg(1) + target(2)
            saw_records = True
            if pos + 7 > limit:
                parse_ok = False
                break
            pos += 7
            continue
        if rec == 0xE6:  # GLOBAL: name_len(1) + name + type(2) + value(3)
            saw_records = True
            if pos >= limit:
                parse_ok = False
                break
            name_len = data[pos]
            pos += 1 + name_len + 2 + 3
            if pos > limit:
                parse_ok = False
                break
            continue
        if rec == 0xF7:  # SUPER: body_len(4) + body
            saw_records = True
            if pos + 4 > limit:
                parse_ok = False
                break
            body_len = struct.unpack_from("<I", data, pos)[0]
            pos += 4 + body_len
            if pos > limit:
                parse_ok = False
                break
            continue

        # Unknown/unsupported record for this parser.
        parse_ok = False
        break

    if parse_ok and saw_records and len(code) > 0:
        return bytes(code), None

    # Fallback: simple fixture OMF stores body directly at DISPDATA
    # (canonical OMF v2.1: DISPDATA is a u16 at offset 0x2A).
    try:
        disp = struct.unpack_from("<H", data, 0x2A)[0]
    except struct.error:
        return None, "OMF DISPDATA unpack failed"

    if disp >= len(data):
        return None, f"DISPDATA out of range: {disp} >= {len(data)}"
    if declared_len == 0:
        return None, "OMF LENGTH is zero"
    end = disp + declared_len
    if end > len(data):
        return None, f"OMF LENGTH out of range: {end} > {len(data)}"
    raw = data[disp:end]
    if len(raw) == 0:
        return None, "extracted code length is zero"
    return raw, None


def test_basic_disassembly(dasm, asm, test_bin, tmpdir):
    """Test 1: Basic disassembly and reassembly (no equates)."""
    print("Test 1: Basic disassembly + round-trip (no equates)...")
    out_s = os.path.join(tmpdir, "test1.s")
    out_omf = os.path.join(tmpdir, "test1.omf")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    if not os.path.exists(out_s):
        print("  FAIL: output file not created")
        return False

    # Check output has code
    with open(out_s) as f:
        content = f.read()
    if "lda" not in content.lower() and "jsr" not in content.lower():
        print("  FAIL: output has no instructions")
        return False

    # Reassemble
    rc, _, _ = run([asm, out_s, "-o", out_omf])
    if rc != 0:
        print("  FAIL: asmiigs returned error")
        return False

    with open(test_bin, "rb") as f:
        orig_code = f.read()
    if len(orig_code) == 0:
        print("  FAIL: source binary is empty")
        return False
    rebuilt_code, err = extract_omf_code(out_omf)
    if err:
        print(f"  FAIL: rebuilt OMF parse failed: {err}")
        return False
    if len(orig_code) != len(rebuilt_code):
        print(f"  FAIL: round-trip size mismatch ({len(orig_code)} != {len(rebuilt_code)})")
        return False
    if orig_code != rebuilt_code:
        diffs = sum(1 for i in range(len(orig_code)) if orig_code[i] != rebuilt_code[i])
        print(f"  FAIL: round-trip mismatch ({diffs} byte differences)")
        return False

    print("  PASS")
    return True


def test_equate_output(dasm, asm, test_bin, tmpdir):
    """Test 2: Equate substitution mode."""
    print("Test 2: Equate substitution...")
    out_s = os.path.join(tmpdir, "test2.s")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--apple2-rom",
                    "--equates",
                    "--clean",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s) as f:
        content = f.read()

    # Check for EQU block
    if "EQU" not in content:
        print("  FAIL: no EQU directives in output")
        return False

    # Check for hardware equate substitution
    has_hw = any(name in content for name in ["KBD", "SPKR", "KBDSTRB", "M2KBD", "M2SPKR", "M2KBDSTRB"])
    if not has_hw:
        print("  FAIL: no hardware equate names found")
        return False

    print("  PASS")
    return True


def test_quality_report(dasm, test_bin, tmpdir):
    """Test 3: Quality metrics report."""
    print("Test 3: Quality metrics report...")
    out_s = os.path.join(tmpdir, "test3.s")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--apple2-rom",
                    "--equates",
                    "--clean",
                    "--quality-report",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s) as f:
        content = f.read()

    if "Source Recovery Quality Report" not in content:
        print("  FAIL: no quality report in output")
        return False

    # Check report has expected fields
    for field in ["Binary:", "Labels:", "Functions:", "Overall:"]:
        if field not in content:
            print(f"  FAIL: missing field '{field}' in quality report")
            return False

    print("  PASS")
    return True


def test_quality_report_has_no_critical_markers(dasm, test_bin, tmpdir):
    """Test: Quality report has no critical/unresolved markers."""
    print("Test 3b: Quality report critical marker gate...")
    out_s = os.path.join(tmpdir, "test3b.s")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--apple2-rom",
                    "--equates",
                    "--clean",
                    "--quality-report",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s, encoding="utf-8", errors="ignore") as f:
        content = f.read()

    if re.search(r"\b(CRITICAL|UNRESOLVED|FATAL)\b", content, re.IGNORECASE):
        print("  FAIL: quality report contains critical/unresolved/fatal marker")
        return False

    m = re.search(r"Overall:\s+\[[^\]]*\]\s+\((\d+)/(\d+)\)", content)
    if not m:
        print("  FAIL: quality report overall score line missing")
        return False
    score = int(m.group(1))
    max_score = int(m.group(2))
    if max_score <= 0 or score < 3:
        print(f"  FAIL: quality score gate failed ({score}/{max_score})")
        return False

    print("  PASS")
    return True


def test_deterministic_output_hash(dasm, test_bin, tmpdir):
    """Test: repeated runs produce identical assembly output hash."""
    print("Test 3c: Deterministic output hash...")
    out_a = os.path.join(tmpdir, "deterministic_a.s")
    out_b = os.path.join(tmpdir, "deterministic_b.s")
    cmd = [dasm,
           "--cpu", "6502",
           "--format", "binary",
           "--load", "0x0800",
           "--entry", "0x0800",
           "--apple2-rom",
           "--equates",
           "--clean",
           "--quality-report"]
    rc, _, _ = run(cmd + ["-o", out_a, test_bin])
    if rc != 0:
        print("  FAIL: first deterministic run failed")
        return False
    rc, _, _ = run(cmd + ["-o", out_b, test_bin])
    if rc != 0:
        print("  FAIL: second deterministic run failed")
        return False
    with open(out_a, "rb") as f:
        hash_a = hashlib.sha256(f.read()).hexdigest()
    with open(out_b, "rb") as f:
        hash_b = hashlib.sha256(f.read()).hexdigest()
    if hash_a != hash_b:
        print("  FAIL: deterministic hash mismatch across repeated runs")
        return False
    print(f"  PASS ({hash_a[:12]})")
    return True


def test_string_directives(dasm, test_bin, tmpdir):
    """Test 4: String directive output (ASC/DB)."""
    print("Test 4: String directives...")
    out_s = os.path.join(tmpdir, "test4.s")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s) as f:
        content = f.read()

    # Should have data directives (DB, DS, or ASC)
    has_data = ("DB " in content or "DS " in content or "ASC " in content)
    if not has_data:
        print("  FAIL: no data directives found (DB/DS/ASC)")
        return False

    print("  PASS")
    return True


def test_data_typing(dasm, test_bin, tmpdir):
    """Test 5: Data region typing (DS for zero-fill)."""
    print("Test 5: Data typing (DS/DB)...")
    out_s = os.path.join(tmpdir, "test5.s")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s) as f:
        content = f.read()

    # For this fixture, zero-fill region is intentional and should emit DS.
    if "DS " not in content:
        print("  FAIL: expected DS directive for zero-fill region")
        return False

    print("  PASS (DS directive found)")
    return True


def test_round_trip_equates(dasm, asm, test_bin, tmpdir):
    """Test 6: Round-trip with equates (validates ! prefix fix)."""
    print("Test 6: Round-trip with equates...")
    out_s = os.path.join(tmpdir, "test6.s")
    out_omf = os.path.join(tmpdir, "test6.omf")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--apple2-rom",
                    "--equates",
                    "--clean",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    rc, _, _ = run([asm, out_s, "-o", out_omf])
    if rc != 0:
        print("  FAIL: asmiigs returned error")
        return False

    with open(test_bin, "rb") as f:
        orig_code = f.read()
    if len(orig_code) == 0:
        print("  FAIL: source binary is empty")
        return False
    reasm_code, err = extract_omf_code(out_omf)
    if err:
        print(f"  FAIL: rebuilt OMF parse failed: {err}")
        return False

    if len(orig_code) == 0 or len(reasm_code) == 0:
        print("  FAIL: extracted zero-length code stream")
        return False
    if len(orig_code) != len(reasm_code):
        print(f"  FAIL: length mismatch (orig={len(orig_code)} rebuilt={len(reasm_code)})")
        return False

    diffs = sum(1 for i in range(len(orig_code)) if orig_code[i] != reasm_code[i])
    if diffs == 0:
        print(f"  PASS: {len(orig_code)} bytes identical")
        return True
    print(f"  FAIL: {diffs} byte differences in {len(orig_code)} bytes")
    return False


def test_cpu_6502_mode(dasm, tmpdir):
    """Test 7: CPU 6502 strict mode rejects 65816 opcodes."""
    print("Test 7: CPU 6502 strict mode...")
    # Create a raw binary with a 65816 opcode (PEA = $F4)
    binary = bytes([0xF4, 0x00, 0x00, 0x60])  # PEA $0000; RTS
    bin_path = os.path.join(tmpdir, "test7.bin")
    with open(bin_path, "wb") as f:
        f.write(binary)

    out_s = os.path.join(tmpdir, "test7.s")
    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x1000",
                    "--entry", "0x1000",
                    "--clean",
                    "-o", out_s,
                    bin_path])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s) as f:
        content = f.read()

    # PEA should be emitted as DB (data), not as an instruction
    if "pea" in content.lower():
        print("  FAIL: 65816 opcode PEA not rejected in 6502 mode")
        return False

    if "DB" in content:
        print("  PASS (65816 opcode treated as data)")
        return True

    print("  FAIL: expected rejected opcode to be emitted as DB")
    return False


def test_ir_json_output(dasm, test_bin, tmpdir):
    """Test 8: IR JSON output mode produces structured output."""
    print("Test 8: IR JSON output...")
    out_json = os.path.join(tmpdir, "test8_ir.json")
    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--ir",
                    "--ir-json",
                    "-o", out_json,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error in IR mode")
        return False
    if not os.path.exists(out_json):
        print("  FAIL: IR JSON output file not created")
        return False
    try:
        with open(out_json, encoding="utf-8") as f:
            ir_obj = json.load(f)
    except Exception as e:
        print(f"  FAIL: IR JSON parse failed: {e}")
        return False
    functions = ir_obj.get("functions")
    if not isinstance(functions, list):
        print("  FAIL: IR JSON missing/invalid functions list")
        return False
    if len(functions) == 0:
        print("  FAIL: IR JSON has empty functions list")
        return False
    print("  PASS")
    return True


def test_inspect_compare_modes(dasm, asm, test_bin, tmpdir):
    """Test 9: inspect/compare CLI modes for OMF inputs."""
    print("Test 9: Inspect/Compare modes...")
    out_s = os.path.join(tmpdir, "test9.s")
    omf_a = os.path.join(tmpdir, "test9_a.omf")
    omf_b = os.path.join(tmpdir, "test9_b.omf")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: failed to generate ASM fixture")
        return False

    rc, _, _ = run([asm, out_s, "-o", omf_a])
    if rc != 0:
        print("  FAIL: failed to assemble OMF fixture")
        return False
    with open(omf_a, "rb") as src, open(omf_b, "wb") as dst:
        dst.write(src.read())

    rc, out, _ = run([dasm, "--inspect", "--inspect-json", omf_a])
    if rc != 0:
        print("  FAIL: inspect mode returned error")
        return False
    try:
        inspect_obj = json.loads(out)
    except Exception as e:
        print(f"  FAIL: inspect JSON parse failed: {e}")
        return False
    if inspect_obj.get("valid") is not True:
        print("  FAIL: inspect JSON missing valid=true")
        return False

    rc, out, _ = run([dasm, "--compare", omf_b, "--compare-json", omf_a])
    if rc != 0:
        print("  FAIL: compare mode returned error for identical files")
        return False
    try:
        compare_obj = json.loads(out)
    except Exception as e:
        print(f"  FAIL: compare JSON parse failed: {e}")
        return False
    if compare_obj.get("identical") is not True:
        print("  FAIL: compare JSON missing identical=true")
        return False

    print("  PASS")
    return True


def test_export_failures_are_errors(dasm, test_bin, tmpdir):
    """Test 10: explicit export requests fail hard on write errors."""
    print("Test 10: Export failures return error...")
    out_s = os.path.join(tmpdir, "test10.s")
    bad_target = os.path.join(tmpdir, "export_target_dir")
    os.makedirs(bad_target, exist_ok=True)

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "--export-symbols", bad_target,
                    "-o", out_s,
                    test_bin], check=False)
    if rc == 0:
        print("  FAIL: export-symbols succeeded with invalid output target")
        return False

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "--export-analysis", bad_target,
                    "-o", out_s,
                    test_bin], check=False)
    if rc == 0:
        print("  FAIL: export-analysis succeeded with invalid output target")
        return False

    print("  PASS")
    return True


def test_xref_exports_fail_fast(dasm, test_bin, tmpdir):
    """Test 11: xref export succeeds on files and fails on invalid targets."""
    print("Test 11: Xref exports fail fast...")
    out_s = os.path.join(tmpdir, "test11.s")
    xref_json = os.path.join(tmpdir, "test11_xref.json")
    xref_html = os.path.join(tmpdir, "test11_xref.html")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "--xref-json", xref_json,
                    "--xref-html", xref_html,
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: xref exports failed for valid output files")
        return False

    if not os.path.exists(xref_json) or os.path.getsize(xref_json) == 0:
        print("  FAIL: xref JSON file missing or empty")
        return False
    if not os.path.exists(xref_html) or os.path.getsize(xref_html) == 0:
        print("  FAIL: xref HTML file missing or empty")
        return False

    try:
        with open(xref_json, "r", encoding="utf-8") as f:
            xref_obj = json.load(f)
    except Exception as e:
        print(f"  FAIL: xref JSON parse failed: {e}")
        return False
    refs = xref_obj.get("references")
    stats = xref_obj.get("statistics")
    if not isinstance(refs, list) or not isinstance(stats, dict):
        print("  FAIL: xref JSON missing expected sections")
        return False
    if len(refs) == 0:
        print("  FAIL: xref JSON has empty references list")
        return False

    with open(xref_html, "r", encoding="utf-8") as f:
        html_text = f.read()
    if "Cross-Reference Report" not in html_text:
        print("  FAIL: xref HTML missing report header")
        return False

    bad_target = os.path.join(tmpdir, "xref_bad_target")
    os.makedirs(bad_target, exist_ok=True)

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "--xref-json", bad_target,
                    "-o", out_s,
                    test_bin], check=False)
    if rc == 0:
        print("  FAIL: xref JSON export succeeded with invalid target")
        return False

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "--xref-html", bad_target,
                    "-o", out_s,
                    test_bin], check=False)
    if rc == 0:
        print("  FAIL: xref HTML export succeeded with invalid target")
        return False

    print("  PASS")
    return True


def test_export_analysis_recovery_section(dasm, test_bin, tmpdir):
    """Test 12: export-analysis emits recovery mechanics section."""
    print("Test 12: export-analysis includes recovery section...")
    out_s = os.path.join(tmpdir, "test12.s")
    out_json = os.path.join(tmpdir, "test12_analysis.json")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "binary",
                    "--load", "0x0800",
                    "--entry", "0x0800",
                    "--clean",
                    "--export-analysis", out_json,
                    "-o", out_s,
                    test_bin])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    try:
        with open(out_json, "r", encoding="utf-8") as f:
            payload = json.load(f)
    except Exception as e:
        print(f"  FAIL: analysis JSON parse failed: {e}")
        return False

    recovery = payload.get("recovery")
    if not isinstance(recovery, dict):
        print("  FAIL: analysis JSON missing recovery object")
        return False

    for field in ["visited_bytes", "heuristic_targets", "inline_sites", "synthetic_entries"]:
        if field not in recovery:
            print(f"  FAIL: recovery field missing: {field}")
            return False

    print("  PASS")
    return True


def test_relocation_heuristic_multisegment(dasm, tmpdir):
    """Test 13: relocation heuristic finds code in later OMF segment."""
    print("Test 13: relocation heuristic recovers multi-segment target...")
    omf_path, hidden_addr = create_reloc_multiseg_omf(tmpdir)
    out_s = os.path.join(tmpdir, "test13.s")
    out_json = os.path.join(tmpdir, "test13_analysis.json")

    rc, _, _ = run([dasm,
                    "--cpu", "6502",
                    "--format", "omf",
                    "--raw",
                    "--addresses",
                    "--clean",
                    "--export-analysis", out_json,
                    "-o", out_s,
                    omf_path])
    if rc != 0:
        print("  FAIL: deasmiigs returned error")
        return False

    with open(out_s, "r", encoding="utf-8") as f:
        asm_text = f.read()

    addr_tag = f"{hidden_addr:06X}"
    if not re.search(rf"^{addr_tag}\s+.*\bLDA\b", asm_text, re.IGNORECASE | re.MULTILINE):
        print(f"  FAIL: expected recovered LDA at address {addr_tag} not found")
        return False

    try:
        with open(out_json, "r", encoding="utf-8") as f:
            payload = json.load(f)
    except Exception as e:
        print(f"  FAIL: analysis JSON parse failed: {e}")
        return False

    recovery = payload.get("recovery", {})
    heur = recovery.get("heuristic_targets")
    if not isinstance(heur, int) or heur < 1:
        print("  FAIL: recovery.heuristic_targets did not report discovered targets")
        return False

    print("  PASS")
    return True


def main():
    parser = argparse.ArgumentParser(description="Source-Recovery Regression Test Suite")
    parser.add_argument("--deasmiigs", help="Path to deasmiigs executable")
    parser.add_argument("--asmiigs", help="Path to asmiigs executable")
    parser.add_argument("--json", help="Write machine-readable audit report JSON to this path")
    args = parser.parse_args()

    dasm, asm = find_tools(args)
    print(f"deasmiigs: {dasm}")
    print(f"asmiigs:   {asm}")
    print()

    with tempfile.TemporaryDirectory(prefix="recovery_test_") as tmpdir:
        test_bin = create_test_binary(tmpdir)
        print(f"Test binary: {test_bin}")
        print()

        tests = [
            ("basic_disassembly_roundtrip", lambda: test_basic_disassembly(dasm, asm, test_bin, tmpdir)),
            ("equate_output", lambda: test_equate_output(dasm, asm, test_bin, tmpdir)),
            ("quality_report", lambda: test_quality_report(dasm, test_bin, tmpdir)),
            ("quality_report_critical_gate", lambda: test_quality_report_has_no_critical_markers(dasm, test_bin, tmpdir)),
            ("deterministic_output_hash", lambda: test_deterministic_output_hash(dasm, test_bin, tmpdir)),
            ("string_directives", lambda: test_string_directives(dasm, test_bin, tmpdir)),
            ("data_typing", lambda: test_data_typing(dasm, test_bin, tmpdir)),
            ("round_trip_equates", lambda: test_round_trip_equates(dasm, asm, test_bin, tmpdir)),
            ("cpu_6502_mode", lambda: test_cpu_6502_mode(dasm, tmpdir)),
            ("ir_json_output", lambda: test_ir_json_output(dasm, test_bin, tmpdir)),
            ("inspect_compare_modes", lambda: test_inspect_compare_modes(dasm, asm, test_bin, tmpdir)),
            ("export_failures_are_errors", lambda: test_export_failures_are_errors(dasm, test_bin, tmpdir)),
            ("xref_exports_fail_fast", lambda: test_xref_exports_fail_fast(dasm, test_bin, tmpdir)),
            ("export_analysis_recovery_section", lambda: test_export_analysis_recovery_section(dasm, test_bin, tmpdir)),
            ("relocation_heuristic_multisegment", lambda: test_relocation_heuristic_multisegment(dasm, tmpdir)),
        ]
        details = []
        for name, fn in tests:
            ok = fn()
            details.append({"name": name, "passed": bool(ok)})

        print()
        passed = sum(1 for r in details if r["passed"])
        total = len(details)
        print(f"Results: {passed}/{total} tests passed")
        if args.json:
            report = {
                "suite": "recovery_regression",
                "deasmiigs": dasm,
                "asmiigs": asm,
                "passed": passed,
                "total": total,
                "all_passed": passed == total,
                "tests": details,
            }
            with open(args.json, "w", encoding="utf-8") as f:
                json.dump(report, f, indent=2)

        if passed == total:
            print("ALL TESTS PASSED")
            return 0
        else:
            print("SOME TESTS FAILED")
            return 1


if __name__ == "__main__":
    sys.exit(main())
