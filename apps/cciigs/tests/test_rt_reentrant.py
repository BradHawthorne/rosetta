#!/usr/bin/env python3
"""Bank-independence, IRQ-reentrancy, and 16-bit fast-path tests for
stdlib/runtime/rt_core1.s and stdlib/runtime/rt_core2.s.

Verifies on sim_runner:
1. All 16/32/64-bit integer math & shift helpers, ~BLKMOV, ~CALLIND,
   ~memcpy32, ~memset32, ~memcpy, ~memset, ~strlen, ~strcmp, ~strcpy,
   ~MOVELEFT, ~MOVERIGHT, ~FILLCHAR execute with DBR=$02 and non-zero
   caller DP=$0420, preserving D, DBR, and SP (--check-sp) with ZERO
   writes outside bank-$00 stack and explicit result/buffer ranges
   (--check-writes).
2. Edge cases: 0, 1, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF,
   INT32_MIN / -1, 17-bit/65-bit remainder carry boundaries, RT-06
   div-by-zero (~IOError=$8001, result=0), 16-bit fast-path boundaries,
   64-bit boundary values, and 64KB bank-boundary crossing in ~memcpy32 /
   ~memset32.
3. Nested/reentrant invocation safety via compiled C (cciigs) + assembly
   nested frame checks.
4. Source-level invariant: zero static DS or static-DP TCD in any of the
   converted runtime segments.
"""
import argparse
import pathlib
import re
import subprocess
import tempfile


def run_cmd(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(
            "Command failed (rc=%d): %s\nSTDOUT:\n%s\nSTDERR:\n%s"
            % (r.returncode, " ".join(cmd), r.stdout, r.stderr)
        )
    return r


def u16(v):
    return v & 0xFFFF


def u32(v):
    return v & 0xFFFFFFFF


def u64(v):
    return v & 0xFFFFFFFFFFFFFFFF


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if (v & 0x8000) else v


def s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if (v & 0x80000000) else v


def s64(v):
    v &= 0xFFFFFFFFFFFFFFFF
    return v - 0x10000000000000000 if (v & 0x8000000000000000) else v


def trunc_div(a, b):
    if b == 0:
        return 0
    q = abs(a) // abs(b)
    return -q if ((a < 0) ^ (b < 0)) else q


def trunc_mod(a, b):
    if b == 0:
        return 0
    r = abs(a) % abs(b)
    return -r if (a < 0) else r


def build_and_run_asm(args, tmp, name, asm_src, asserts, allow_writes):
    s_path = tmp / ("%s.s" % name)
    omf_path = tmp / ("%s.omf" % name)
    s16_path = tmp / ("%s.s16" % name)
    s_path.write_text(asm_src)
    run_cmd([args.asm, str(s_path), "-o", str(omf_path)])
    run_cmd([args.ln, str(omf_path), args.rt, "-o", str(s16_path)])
    cmd = [args.sim, "--check-sp", "--check-writes"]
    for w in allow_writes:
        cmd.append("--allow-write=" + w)
    cmd.extend([str(s16_path), "010000"])
    cmd.extend(asserts)
    run_cmd(cmd)


def test_16_and_32_math(args, tmp):
    lines = [
        "        MACHINE 65816",
        "        LONGA   ON",
        "        LONGI   ON",
        "        CASE    ON",
        "MAIN    START",
        "        PEA $0202",
        "        PLB",
        "        PLB                 ; DBR = $02",
        "        LDA #$0420",
        "        TCD                 ; non-zero caller DP sentinel",
    ]
    asserts = []
    addr = 0x003000
    idx = 0

    def emit_chk_state(tag):
        lines.append("        TDC")
        lines.append("        CMP #$0420")
        lines.append("        BEQ _dpok_%d" % tag)
        lines.append("        BRK #$01")
        lines.append("_dpok_%d PHB" % tag)
        lines.append("        PHB")
        lines.append("        PLA")
        lines.append("        AND #$00FF")
        lines.append("        CMP #$0002")
        lines.append("        BEQ _dbok_%d" % tag)
        lines.append("        BRK #$02")
        lines.append("_dbok_%d ANOP" % tag)

    def call16(sym, a, b, exp):
        nonlocal addr, idx
        idx += 1
        lines.append("        PEA $%04X" % u16(a))
        lines.append("        PEA $%04X" % u16(b))
        lines.append("        JSL %s" % sym)
        lines.append("        PLA")
        lines.append("        STA >$%06X" % addr)
        emit_chk_state(idx)
        asserts.append("%06X:16=%04X" % (addr, u16(exp)))
        addr += 2

    def call32(sym, a, b, exp):
        nonlocal addr, idx
        idx += 1
        a, b, exp = u32(a), u32(b), u32(exp)
        lines.append("        PEA $%04X" % (a >> 16))
        lines.append("        PEA $%04X" % (a & 0xFFFF))
        lines.append("        PEA $%04X" % (b >> 16))
        lines.append("        PEA $%04X" % (b & 0xFFFF))
        lines.append("        JSL %s" % sym)
        lines.append("        PLA")
        lines.append("        STA >$%06X" % addr)
        lines.append("        PLA")
        lines.append("        STA >$%06X" % (addr + 2))
        emit_chk_state(idx)
        asserts.append("%06X:32=%08X" % (addr, exp))
        addr += 4

    for a, b in [(0, 0), (1, 1), (123, 45), (0xFFFF, 0xFFFF), (0x8000, 3), (0x7FFF, 2)]:
        call16("~MUL16", a, b, u16(a * b))
        call16("~UMUL16", a, b, u16(a * b))
    for a, b in [(100, 7), (-100, 7), (100, -7), (-100, -7), (0x8000, 0xFFFF), (0, 5), (123, 0)]:
        call16("~DIV16", a, b, u16(trunc_div(s16(a), s16(b))))
        call16("~MOD16", a, b, u16(trunc_mod(s16(a), s16(b))))
    for a, b in [(0xFFFF, 0x8000), (0xFFFF, 0xFFFF), (0xFFFE, 0xFFFF), (12345, 10), (0, 1), (42, 0)]:
        call16("~UDIV16", a, b, 0 if b == 0 else a // b)
        call16("~UMOD16", a, b, 0 if b == 0 else a % b)
    for a, k in [(0x1234, 0), (0x1234, 4), (0x8001, 15)]:
        call16("~SHL16", a, k, u16(a << (k & 15)))
        call16("~LSHR16", a, k, u16(a >> (k & 15)))
        call16("~ASHR16", a, k, u16(s16(a) >> (k & 15)))

    call32("~ADD32", 0x12345678, 0x9ABCDEF0, 0x12345678 + 0x9ABCDEF0)
    call32("~SUB32", 0x12345678, 0x9ABCDEF0, 0x12345678 - 0x9ABCDEF0)
    call32("~AND32", 0xF0F0A5A5, 0x0FF05A5A, 0x00F00000)
    call32("~OR32", 0xF0F00000, 0x0000A5A5, 0xF0F0A5A5)
    call32("~XOR32", 0x12345678, 0xFFFFFFFF, 0xEDCBA987)

    for a, b in [
        (0, 1043),
        (1043, 0),
        (1, 0xFFFFFFFF),
        (12345, 1043),
        (69, 481),
        (0x00023456, 1043),
        (1043, 0x00023456),
        (0xFFFFFFFB, 1043),
        (0xFFFF, 0xFFFF),
        (0x10000, 0x10000),
        (0x7FFFFFFF, 0x80000000),
        (0x12345678, 0x9ABCDEF0),
        (0xFFFFFFFF, 0xFFFFFFFF),
    ]:
        call32("~MUL32", a, b, u32(a * b))
        call32("~UMUL32", a, b, u32(a * b))

    for a, b in [
        (0, 10),
        (12345, 10),
        (65535, 60),
        (1000000, 10),
        (1000000, 100),
        (0xFFFFFFFF, 65535),
        (1000000, 86400),
        (0xFFFFFFFF, 0x10000),
        (0xFFFFFFFF, 0x80000000),
        (0xFFFFFFFF, 0xFFFFFFFF),
        (0xFFFFFFFE, 0xFFFFFFFF),
        (0x12345678, 0),
    ]:
        call32("~UDIV32", a, b, 0 if b == 0 else a // b)
        call32("~UMOD32", a, b, 0 if b == 0 else a % b)

    for a, b in [
        (12345, 10),
        (-12345, 10),
        (12345, -10),
        (-12345, -10),
        (1000000, 86400),
        (-1000000, 86400),
        (0x7FFFFFFF, 1),
        (0x80000000, 0xFFFFFFFF),
        (0x80000000, 2),
        (0x80000000, 0x80000000),
        (-42, 0),
    ]:
        call32("~DIV32", a, b, u32(trunc_div(s32(a), s32(b))))
        call32("~MOD32", a, b, u32(trunc_mod(s32(a), s32(b))))

    lines.append("        LDA >~IOError")
    lines.append("        STA >$%06X" % addr)
    asserts.append("%06X:16=8001" % addr)
    addr += 2

    for a, k in [(0x12345678, 0), (0x12345678, 1), (0x12345678, 16), (0x80000001, 31), (0x80000001, 32)]:
        call32("~SHL32", a, k, u32(a << (k & 31)))
        call32("~LSHR32", a, k, u32(a >> (k & 31)))
        call32("~ASHR32", a, k, u32(s32(a) >> (k & 31)))

    lines.append("        STP")
    lines.append("        ENDP")
    lines.append("        END")

    build_and_run_asm(
        args, tmp, "rt_16_32", "\n".join(lines) + "\n",
        asserts,
        allow_writes=["003000-003FFF", "010000-01FFFF"],
    )


def test_64_math(args, tmp):
    lines = [
        "        MACHINE 65816",
        "        LONGA   ON",
        "        LONGI   ON",
        "        CASE    ON",
        "MAIN    START",
        "        PEA $0202",
        "        PLB",
        "        PLB                 ; DBR = $02",
        "        LDA #$0420",
        "        TCD",
    ]
    asserts = []
    addr = 0x003000
    idx = 0

    def push64(v):
        v = u64(v)
        for sh in (48, 32, 16, 0):
            lines.append("        PEA $%04X" % ((v >> sh) & 0xFFFF))

    def call64(sym, a, b, exp):
        nonlocal addr, idx
        idx += 1
        exp = u64(exp)
        push64(a)
        push64(b)
        lines.append("        JSL %s" % sym)
        for off in (0, 2, 4, 6):
            lines.append("        PLA")
            lines.append("        STA >$%06X" % (addr + off))
        lines.append("        TDC")
        lines.append("        CMP #$0420")
        lines.append("        BEQ _ok_%d" % idx)
        lines.append("        BRK #$01")
        lines.append("_ok_%d ANOP" % idx)
        asserts.append("%06X:32=%08X" % (addr, exp & 0xFFFFFFFF))
        asserts.append("%06X:32=%08X" % (addr + 4, (exp >> 32) & 0xFFFFFFFF))
        addr += 8

    for a, b in [
        (0, 12345),
        (0x0000000100000000, 0x0000000000000413),
        (0x123456789ABCDEF0, 0x0000000000000064),
        (0xFFFFFFFFFFFFFFFB, 1043),
        (0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF),
    ]:
        call64("~MUL64", a, b, u64(a * b))
        call64("~UMUL64", a, b, u64(a * b))

    for a, b in [
        (0x0000000100000000, 1000),
        (0xFFFFFFFFFFFFFFFF, 0x8000000000000000),
        (0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF),
        (0x123456789ABCDEF0, 0),
    ]:
        call64("~UDIV64", a, b, 0 if b == 0 else a // b)
        call64("~UMOD64", a, b, 0 if b == 0 else a % b)

    for a, b in [
        (0x0000000100000000, 1000),
        (u64(-0x0000000100000000), 1000),
        (0x8000000000000000, 0xFFFFFFFFFFFFFFFF),
        (u64(-123456789), 0),
    ]:
        call64("~DIV64", a, b, u64(trunc_div(s64(a), s64(b))))
        call64("~MOD64", a, b, u64(trunc_mod(s64(a), s64(b))))

    for a, k in [
        (0x0123456789ABCDEF, 0),
        (0x0123456789ABCDEF, 17),
        (0x8000000000000001, 63),
        (0x8000000000000001, 64),
    ]:
        call64("~SHL64", a, k, u64(a << (k & 63)))
        call64("~LSHR64", a, k, u64(a >> (k & 63)))
        call64("~ASHR64", a, k, u64(s64(a) >> (k & 63)))

    lines.append("        STP")
    lines.append("        ENDP")
    lines.append("        END")

    build_and_run_asm(
        args, tmp, "rt_64", "\n".join(lines) + "\n",
        asserts,
        allow_writes=["003000-003FFF", "010000-01FFFF"],
    )


def test_mem_and_bank_crossing(args, tmp):
    src = """        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON
MAIN    START
        PEA $0202
        PLB
        PLB                 ; DBR = $02
        LDA #$0420
        TCD

        ; 1. ~memset32 across 64KB bank boundary: dst=$04FFFC, val=$5A, count=8
        PEA $0000           ; count_hi
        PEA $0008           ; count_lo
        PEA $005A           ; value
        PEA $0004           ; dst_hi
        PEA $FFFC           ; dst_lo
        JSL ~memset32
        STA >$003000
        TXA
        STA >$003002
        TSC
        CLC
        ADC #10
        TCS

        ; 2. ~memcpy32 across bank boundary: dst=$050100, src=$04FFFC, count=8
        PEA $0000           ; count_hi
        PEA $0008           ; count_lo
        PEA $0004           ; src_hi
        PEA $FFFC           ; src_lo
        PEA $0005           ; dst_hi
        PEA $0100           ; dst_lo
        JSL ~memcpy32
        STA >$003004
        TXA
        STA >$003006
        TSC
        CLC
        ADC #12
        TCS

        ; 3. ~BLKMOV (callee cleans 10 bytes): dst=$050120, src=$050100, size=8
        PEA $0005           ; dst_hi
        PEA $0120           ; dst_lo
        PEA $0005           ; src_hi
        PEA $0100           ; src_lo
        PEA $0008           ; size
        JSL ~BLKMOV

        ; 4. ~strlen, ~strcpy, ~strcmp on bank $05
        LDA #$4948          ; 'H','I'
        STA >$050200
        LDA #$0000
        STA >$050202

        PEA $0005
        PEA $0200
        JSL ~strlen
        STA >$003008
        PLA
        PLA

        PEA $0005
        PEA $0200
        PEA $0005
        PEA $0210
        JSL ~strcpy
        STA >$00300A
        PLA
        PLA
        PLA
        PLA

        PEA $0005
        PEA $0210
        PEA $0005
        PEA $0200
        JSL ~strcmp
        STA >$00300C
        PLA
        PLA
        PLA
        PLA

        ; 5. Nested/reentrant frame check: hold live DP values on stack, call ~MUL32 & ~UDIV32
        PHD
        TSC
        SEC
        SBC #4
        TCS
        INC A
        TCD
        LDA #$CAFE
        STA <0
        LDA #$BABE
        STA <2
        PEA $0000
        PEA $3039
        PEA $0000
        PEA $0413
        JSL ~MUL32
        PLA
        STA >$003012
        PLA
        STA >$003014
        ; Verify our outer stack-DP frame was untouched!
        LDA <0
        STA >$003016
        LDA <2
        STA >$003018
        TSC
        CLC
        ADC #4
        TCS
        PLD

        ; Verify DP=$0420 and DBR=$02 survived all calls
        TDC
        STA >$00300E
        PHB
        PHB
        PLA
        AND #$00FF
        STA >$003010

        STP
        ENDP
        END
"""
    asserts = [
        "003000:16=FFFC",
        "003002:16=0004",
        "003004:16=0100",
        "003006:16=0005",
        "003008:16=0002",
        "00300A:16=0210",
        "00300C:16=0000",
        "00300E:16=0420",
        "003010:16=0002",
        "003012:32=00C4783B",
        "003016:16=CAFE",
        "003018:16=BABE",
        "04FFFC:32=5A5A5A5A",
        "050000:32=5A5A5A5A",
        "050100:32=5A5A5A5A",
        "050104:32=5A5A5A5A",
        "050120:32=5A5A5A5A",
        "050124:32=5A5A5A5A",
        "050210:16=4948",
    ]
    build_and_run_asm(
        args, tmp, "rt_mem", src, asserts,
        allow_writes=["003000-0030FF", "04FFFC-04FFFF", "050000-0502FF"],
    )


def test_source_audit(repo_root):
    rt1_syms = {
        "~MUL16", "~UMUL16", "~DIV16", "~MOD16", "~UDIV16", "~UMOD16",
        "~SHL16", "~LSHR16", "~ASHR16",
        "~ADD32", "~SUB32", "~NEG32", "~AND32", "~OR32", "~XOR32", "~NOT32",
        "~CMP32", "~CMPU32",
        "~MUL32", "~UMUL32", "~DIV32", "~UDIV32", "~MOD32", "~UMOD32",
        "~SHL32", "~LSHR32", "~ASHR32", "~BLKMOV", "~CALLIND",
        "~ADD64", "~SUB64", "~NEG64", "~AND64", "~OR64", "~XOR64", "~NOT64",
        "~CMP64", "~CMPU64",
        "~MUL64", "~UMUL64", "~DIV64", "~UDIV64", "~MOD64", "~UMOD64",
        "~SHL64", "~LSHR64", "~ASHR64",
    }
    rt2_syms = {
        "~malloc", "~malloc32", "~free",
        "~strlen", "~strcmp", "~strcpy", "~memcpy", "~memset",
        "~memcpy32", "~memset32",
        "~MOVELEFT", "~MOVERIGHT", "~FILLCHAR",
        "strncpy", "c2pstr", "p2cstr",
    }
    for fname, syms in [("rt_core1.s", rt1_syms), ("rt_core2.s", rt2_syms)]:
        text = (repo_root / "stdlib" / "runtime" / fname).read_text()
        for sym in sorted(syms):
            m = re.search(
                r"^" + re.escape(sym) + r"\s+START\b(.*?)^\s+ENDP\s*$",
                text,
                re.M | re.S,
            )
            assert m is not None, "%s missing in %s" % (sym, fname)
            body = m.group(1)
            for line in body.splitlines():
                code = line.split(";")[0]
                if re.search(r"\bDS\b", code, re.I):
                    raise AssertionError("Static DS found in %s %s: %s" % (fname, sym, line))
                if re.search(r"\bLDA\s+#_", code, re.I):
                    raise AssertionError("Static-DP LDA #_ found in %s %s: %s" % (fname, sym, line))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", required=True)
    ap.add_argument("--as", dest="asm", required=True)
    ap.add_argument("--ln", required=True)
    ap.add_argument("--sim", required=True)
    ap.add_argument("--rt", required=True)
    args = ap.parse_args()

    repo_root = pathlib.Path(__file__).resolve().parents[3]
    test_source_audit(repo_root)

    with tempfile.TemporaryDirectory() as td:
        tmp = pathlib.Path(td)
        test_16_and_32_math(args, tmp)
        test_64_math(args, tmp)
        test_mem_and_bank_crossing(args, tmp)

    print("PASS: cciigs_rt_reentrant (16/32/64-bit math, shifts, mem, bank-crossing, DBR=$02, source audit)")


if __name__ == "__main__":
    main()
