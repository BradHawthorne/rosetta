#!/usr/bin/env python3
"""IRQ-safety test for the 32-bit divide/remainder runtime helpers.

GS/NUX reported that ~UDIV32/~UMOD32/~DIV32/~MOD32 kept their remainder
scratch at direct-page offset <0 with D = S.  Address S is the byte the next
push writes, so a native-mode interrupt (which pushes PBR, PCH, PCL and P)
overwrote the low remainder byte and decimal conversion printed corrupted
numbers.

This test links each helper into a program that runs with DBR = $02, a
non-zero caller direct page and IRQs enabled, and uses sim_runner's IRQ
injection (--irq-sweep, restricted to the helper's address range with
--irq-window) to fire one IRQ before every instruction index of the run,
all offsets in one process.
The handler lives in bank $00, saves A/X/Y/DBR/D, reserves 8 bytes below S
and fills them with $5A, counts the interrupt at $00:02F0, restores and RTIs.
Every run must stop normally, keep the stack balanced, take exactly the
interrupts expected, and return the exact quotient or remainder.

It also runs every case under --check-below-sp without IRQs: no helper may
read or write a bank-$00 byte at or below S.
"""
import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

# Native-mode handler at $00:0300 (see module docstring).
HANDLER = bytes.fromhex(
    "C230" "48" "DA" "5A" "8B" "0B"
    "3B" "38" "E90800" "1B"
    "E220" "A95A" "8301" "8302" "8303" "8304" "8305" "8306" "8307" "8308"
    "C230" "AFF00200" "1A" "8FF00200"
    "3B" "18" "690800" "1B"
    "2B" "AB" "7A" "FA" "68" "40")

RESULT = 0x030000
COUNTER = 0x0002F0

CASES = [
    # helper, dividend, divisor: 16/16 fast path, 32/16 fast path, full 32-bit
    # path with the divisor's high bit set, and 16-bit dividends with a
    # 32-bit divisor.
    ("~UDIV32", 12345, 10),
    ("~UDIV32", 1000000, 10),
    ("~UDIV32", 0xFFFFFFF0, 0x80000001),
    ("~UDIV32", 40000, 0x00010000),
    ("~UMOD32", 12345, 10),
    ("~UMOD32", 1000000, 10),
    ("~UMOD32", 0xFFFFFFF0, 0x80000001),
    ("~UMOD32", 40000, 0x00010000),
    ("~DIV32", -12345, 10),
    ("~DIV32", 1000000, -7),
    ("~DIV32", 0x70000000, -3),
    ("~DIV32", -123456789, 0x80000001),
    ("~MOD32", -12345, 10),
    ("~MOD32", 1000000, -7),
    ("~MOD32", -0x70000000, -3),
    ("~MOD32", -123456789, 0x80000001),
    ("~UMUL16X16", 0xFFFF, 0xFFFF),
    ("~UMUL16X16", 1234, 5678),
    ("~MUL16X16", -32768, -32768),
    ("~MUL16X16", -1234, 5678),
    ("~UDIVMOD32", 12345, 10),
    ("~UDIVMOD32", 1000000, 13),
    ("~UDIVMOD32", 0xFFFFFFF0, 0x80000001),
    ("~UDIVMOD10_32", 12345, 0),
    ("~UDIVMOD10_32", 0xFFFFFFFF, 0),
    ("~UMOD10_32", 12345, 0),
    ("~UMOD10_32", 0xFFFFFFFF, 0),
    ("~UDIVMOD3_32", 12345, 0),
    ("~UDIVMOD3_32", 0xFFFFFFFF, 0),
    ("~UMOD3_32", 12345, 0),
    ("~UMOD3_32", 0xFFFFFFFF, 0),
    ("~UDIVMOD16", 12345, 7),
    ("~UDIVMOD16", 65535, 13),
    ("~UDIVMOD10_16", 65535, 0),
    ("~UMOD10_16", 65535, 0),
    ("~UDIVMOD3_16", 65535, 0),
    ("~UMOD3_16", 65535, 0),
    ("~UDIVMOD10_64", 0x0123456789ABCDEF, 0),
    ("~UMOD10_64", 0x0123456789ABCDEF, 0),
    ("~UDIV64", 0x0123456789ABCDEF, 1000),
    ("~UMOD64", 0x0123456789ABCDEF, 65535),
    ("~UDIV32", 0x12345678, 512),
    ("~UMOD32", 0x12345678, 4096),
    ("~SDIVMOD16", -12345, 13),
    ("~SDIVMOD10_16", -32768, 0),
    ("~SMOD10_16", -32768, 0),
    ("~SDIVMOD3_16", -32768, 0),
    ("~SMOD3_16", -32768, 0),
    ("~UDIVMOD5_16", 65535, 0),
    ("~UMOD5_16", 65534, 0),
    ("~UDIVMOD60_16", 65535, 0),
    ("~UMOD60_16", 65535, 0),
    ("~SDIVMOD32", -1234567, 13),
    ("~SDIVMOD10_32", -2147483648, 0),
    ("~SMOD10_32", -2147483648, 0),
    ("~SDIVMOD3_32", -2147483648, 0),
    ("~SMOD3_32", -2147483648, 0),
    ("~UDIVMOD5_32", 0xFFFFFFFF, 0),
    ("~UMOD5_32", 123456789, 0),
    ("~UDIVMOD60_32", 0xFFFFFFFF, 0),
    ("~UMOD60_32", 0xFFFFFFFF, 0),
    ("~UMOD100_32", 0xFFFFFFFF, 0),
    ("~UMUL16X16", 12345, 194),
    ("~UMUL16X16", 37, 1043),
    ("~MUL16X16", 1234, 93),
    ("~MUL16X16", 42, 1043),
    ("~UDIVMOD7_16", 65535, 0),
    ("~UMOD7_16", 50000, 0),
    ("~UDIVMOD12_16", 65535, 0),
    ("~UMOD12_16", 50000, 0),
    ("~UDIVMOD13_16", 65535, 0),
    ("~UMOD13_16", 50000, 0),
    ("~UDIVMOD24_16", 65535, 0),
    ("~UMOD24_16", 50000, 0),
    ("~UDIVMOD48_16", 65535, 0),
    ("~UMOD48_16", 50000, 0),
    ("~UDIVMOD80_16", 65535, 0),
    ("~UMOD80_16", 50000, 0),
    ("~SDIVMOD5_16", -32768, 0),
    ("~LNIB32", 0x1234ABCD, 20),
    ("~LBYTE32", 0x1234ABCD, 8),
]


def s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def expected(sym, a, b):
    if sym.startswith('~UDIVMOD') and sym.endswith('_16') and sym not in ('~UDIVMOD10_16', '~UDIVMOD3_16', '~UDIVMOD5_16', '~UDIVMOD60_16', '~UDIVMOD16'):
        d = int(sym[len('~UDIVMOD'):-3])
        u = a & 0xFFFF
        return ((u // d) ^ (u % d)) & 0xFFFF
    if sym.startswith('~UMOD') and sym.endswith('_16') and sym not in ('~UMOD10_16', '~UMOD3_16', '~UMOD5_16', '~UMOD60_16', '~UMOD16'):
        d = int(sym[len('~UMOD'):-3])
        return ((a & 0xFFFF) % d) & 0xFFFF
    if sym == '~SDIVMOD5_16':
        x = s16(a)
        q = -(abs(x) // 5) if x < 0 else (abs(x) // 5)
        r = -(abs(x) % 5) if x < 0 else (abs(x) % 5)
        return ((q & 0xFFFF) ^ (r & 0xFFFF)) & 0xFFFF
    if sym in ('~LNIB32', '~LBYTE32'):
        c = b & 31
        r = (a & 0xFFFFFFFF) >> c
        r &= 0x0F if sym == '~LNIB32' else 0xFF
        return r & 0xFFFFFFFF
    if sym == "~UMUL16X16":
        return ((a & 0xFFFF) * (b & 0xFFFF)) & 0xFFFFFFFF
    if sym == "~MUL16X16":
        return (s16(a) * s16(b)) & 0xFFFFFFFF
    if sym == "~UDIVMOD32":
        return (((a // b) ^ (a % b)) & 0xFFFFFFFF)
    if sym == "~UDIVMOD10_32":
        return (((a // 10) ^ (a % 10)) & 0xFFFFFFFF)
    if sym == "~UMOD10_32":
        return (a % 10) & 0xFFFFFFFF
    if sym == "~UDIVMOD3_32":
        return (((a // 3) ^ (a % 3)) & 0xFFFFFFFF)
    if sym == "~UMOD3_32":
        return (a % 3) & 0xFFFFFFFF
    if sym == "~UDIVMOD16":
        return (((a & 0xFFFF) // (b & 0xFFFF)) ^ ((a & 0xFFFF) % (b & 0xFFFF))) & 0xFFFF
    if sym == "~UDIVMOD10_16":
        return (((a & 0xFFFF) // 10) ^ ((a & 0xFFFF) % 10)) & 0xFFFF
    if sym == "~UMOD10_16":
        return ((a & 0xFFFF) % 10) & 0xFFFF
    if sym == "~UDIVMOD3_16":
        return (((a & 0xFFFF) // 3) ^ ((a & 0xFFFF) % 3)) & 0xFFFF
    if sym == "~UMOD3_16":
        return ((a & 0xFFFF) % 3) & 0xFFFF
    if sym == "~UDIVMOD10_64":
        q = a // 10
        return ((q & 0xFFFFFFFF) ^ ((q >> 32) & 0xFFFFFFFF) ^ (a % 10)) & 0xFFFFFFFF
    if sym == "~UMOD10_64":
        return (a % 10) & 0xFFFFFFFF
    if sym == "~UDIV64":
        q = a // b
        return ((q & 0xFFFFFFFF) ^ ((q >> 32) & 0xFFFFFFFF)) & 0xFFFFFFFF
    if sym == "~UMOD64":
        r = a % b
        return ((r & 0xFFFFFFFF) ^ ((r >> 32) & 0xFFFFFFFF)) & 0xFFFFFFFF
    if sym == "~SDIVMOD16":
        x, y = s16(a), s16(b)
        q = -(abs(x) // abs(y)) if (x < 0) != (y < 0) else (abs(x) // abs(y))
        r = -(abs(x) % abs(y)) if x < 0 else (abs(x) % abs(y))
        return ((q & 0xFFFF) ^ (r & 0xFFFF)) & 0xFFFF
    if sym in ("~SDIVMOD10_16", "~SDIVMOD3_16"):
        d = 10 if "10" in sym else 3
        x = s16(a)
        q = -(abs(x) // d) if x < 0 else (abs(x) // d)
        r = -(abs(x) % d) if x < 0 else (abs(x) % d)
        return ((q & 0xFFFF) ^ (r & 0xFFFF)) & 0xFFFF
    if sym in ("~SMOD10_16", "~SMOD3_16"):
        d = 10 if "10" in sym else 3
        x = s16(a)
        r = -(abs(x) % d) if x < 0 else (abs(x) % d)
        return r & 0xFFFF
    if sym in ("~UDIVMOD5_16", "~UDIVMOD60_16"):
        d = 5 if "5" in sym else 60
        u = a & 0xFFFF
        return ((u // d) ^ (u % d)) & 0xFFFF
    if sym in ("~UMOD5_16", "~UMOD60_16"):
        d = 5 if "5" in sym else 60
        return ((a & 0xFFFF) % d) & 0xFFFF
    if sym == "~SDIVMOD32":
        x, y = s32(a), s32(b)
        q = -(abs(x) // abs(y)) if (x < 0) != (y < 0) else (abs(x) // abs(y))
        r = -(abs(x) % abs(y)) if x < 0 else (abs(x) % abs(y))
        return ((q & 0xFFFFFFFF) ^ (r & 0xFFFFFFFF)) & 0xFFFFFFFF
    if sym in ("~SDIVMOD10_32", "~SDIVMOD3_32"):
        d = 10 if "10" in sym else 3
        x = s32(a)
        q = -(abs(x) // d) if x < 0 else (abs(x) // d)
        r = -(abs(x) % d) if x < 0 else (abs(x) % d)
        return ((q & 0xFFFFFFFF) ^ (r & 0xFFFF)) & 0xFFFFFFFF
    if sym in ("~SMOD10_32", "~SMOD3_32"):
        d = 10 if "10" in sym else 3
        x = s32(a)
        r = -(abs(x) % d) if x < 0 else (abs(x) % d)
        return r & 0xFFFFFFFF
    if sym in ("~UDIVMOD5_32", "~UDIVMOD60_32"):
        d = 5 if "5" in sym else 60
        u = a & 0xFFFFFFFF
        return ((u // d) ^ (u % d)) & 0xFFFFFFFF
    if sym in ("~UMOD5_32", "~UMOD60_32", "~UMOD100_32"):
        d = 5 if "5_" in sym else (60 if "60" in sym else 100)
        return ((a & 0xFFFFFFFF) % d) & 0xFFFFFFFF
    if sym == "~UDIV32":
        return (a // b) & 0xFFFFFFFF
    if sym == "~UMOD32":
        return (a % b) & 0xFFFFFFFF
    x, y = s32(a), s32(b)
    if sym == "~DIV32":
        q = abs(x) // abs(y)
        return (-q if (x < 0) != (y < 0) else q) & 0xFFFFFFFF
    r = abs(x) % abs(y)
    return (-r if x < 0 else r) & 0xFFFFFFFF


def program(sym, a, b):
    mask = 0xFFFFFFFFFFFFFFFF if sym in ("~UDIVMOD10_64", "~UMOD10_64", "~UDIV64", "~UMOD64") else 0xFFFFFFFF
    a &= mask
    b &= mask
    return "\n".join([
        "        MACHINE 65816",
        "        LONGA   ON",
        "        LONGI   ON",
        "MAIN    START",
        "        PEA $0202",
        "        PLB",
        "        PLB                 ; DBR = $02",
        "        LDA #$0420",
        "        TCD                 ; non-zero caller DP",
        "        CLI",
        *(
            ["        PEA $%04X" % (a & 0xFFFF), "        PEA $%04X" % (b & 0xFFFF)]
            if sym in ("~UMUL16X16", "~MUL16X16", "~UDIVMOD16", "~SDIVMOD16") else
            ["        PEA $%04X" % (a & 0xFFFF)]
            if sym in ("~UDIVMOD10_16", "~UMOD10_16", "~UDIVMOD3_16", "~UMOD3_16", "~SDIVMOD10_16", "~SMOD10_16", "~SDIVMOD3_16", "~SMOD3_16", "~UDIVMOD5_16", "~UMOD5_16", "~UDIVMOD60_16", "~UMOD60_16", "~UDIVMOD7_16", "~UDIVMOD12_16", "~UDIVMOD13_16", "~UDIVMOD24_16", "~UDIVMOD48_16", "~UDIVMOD80_16", "~SDIVMOD5_16", "~UMOD7_16", "~UMOD12_16", "~UMOD13_16", "~UMOD24_16", "~UMOD48_16", "~UMOD80_16") else
            ["        PEA $%04X" % (a >> 16), "        PEA $%04X" % (a & 0xFFFF)]
            if sym in ("~UDIVMOD10_32", "~UMOD10_32", "~UDIVMOD3_32", "~UMOD3_32", "~SDIVMOD10_32", "~SMOD10_32", "~SDIVMOD3_32", "~SMOD3_32", "~UDIVMOD5_32", "~UMOD5_32", "~UDIVMOD60_32", "~UMOD60_32", "~UMOD100_32") else
            [
                "        PEA $%04X" % ((a >> 48) & 0xFFFF),
                "        PEA $%04X" % ((a >> 32) & 0xFFFF),
                "        PEA $%04X" % ((a >> 16) & 0xFFFF),
                "        PEA $%04X" % (a & 0xFFFF),
            ]
            if sym in ("~UDIVMOD10_64", "~UMOD10_64") else
            [
                "        PEA $%04X" % ((a >> 48) & 0xFFFF),
                "        PEA $%04X" % ((a >> 32) & 0xFFFF),
                "        PEA $%04X" % ((a >> 16) & 0xFFFF),
                "        PEA $%04X" % (a & 0xFFFF),
                "        PEA $%04X" % ((b >> 48) & 0xFFFF),
                "        PEA $%04X" % ((b >> 32) & 0xFFFF),
                "        PEA $%04X" % ((b >> 16) & 0xFFFF),
                "        PEA $%04X" % (b & 0xFFFF),
            ]
            if sym in ("~UDIV64", "~UMOD64") else
            [
                "        PEA $%04X" % (a >> 16),
                "        PEA $%04X" % (a & 0xFFFF),
                "        PEA $%04X" % (b >> 16),
                "        PEA $%04X" % (b & 0xFFFF),
            ]
            if sym in ("~LNIB32", "~LBYTE32") else
            [
                "        PEA $%04X" % (a >> 16),
                "        PEA $%04X" % (a & 0xFFFF),
                "        PEA $%04X" % (b >> 16),
                "        PEA $%04X" % (b & 0xFFFF),
            ]
        ),
        "        JSL %s" % sym,
        *(
            [
                "        PLA",
                "        STA >$030000",
                "        PLA",
                "        STA >$030002",
                "        PLA",
                "        EOR >$030000",
                "        STA >$030000",
                "        PLA",
                "        EOR >$030002",
                "        STA >$030002",
            ]
            if sym in ("~UDIVMOD32", "~SDIVMOD32") else
            [
                "        TYA",
                "        STA >$030000",
                "        PLA",
                "        EOR >$030000",
                "        STA >$030000",
                "        PLA",
                "        STA >$030002",
            ]
            if sym in ("~UDIVMOD10_32", "~UDIVMOD3_32", "~SDIVMOD10_32", "~SDIVMOD3_32", "~UDIVMOD5_32", "~UDIVMOD60_32") else
            [
                "        PLA",
                "        STA >$030000",
                "        PLA",
                "        EOR >$030000",
                "        STA >$030000",
                "        LDA #$0000",
                "        STA >$030002",
            ]
            if sym in ("~UDIVMOD16", "~SDIVMOD16") else
            [
                "        TYA",
                "        STA >$030000",
                "        PLA",
                "        EOR >$030000",
                "        STA >$030000",
                "        LDA #$0000",
                "        STA >$030002",
            ]
            if sym in ("~UDIVMOD10_16", "~UDIVMOD3_16", "~SDIVMOD10_16", "~SDIVMOD3_16", "~UDIVMOD5_16", "~UDIVMOD60_16", "~UDIVMOD7_16", "~UDIVMOD12_16", "~UDIVMOD13_16", "~UDIVMOD24_16", "~UDIVMOD48_16", "~UDIVMOD80_16", "~SDIVMOD5_16") else
            [
                "        PLA",
                "        STA >$030000",
                "        LDA #$0000",
                "        STA >$030002",
            ]
            if sym in ("~UMOD10_16", "~UMOD3_16", "~SMOD10_16", "~SMOD3_16", "~UMOD5_16", "~UMOD60_16", "~UMOD7_16", "~UMOD12_16", "~UMOD13_16", "~UMOD24_16", "~UMOD48_16", "~UMOD80_16") else
            [
                "        PLA",
                "        STA >$030000",
                "        PLA",
                "        STA >$030002",
                "        PLA",
                "        EOR >$030000",
                "        STA >$030000",
                "        PLA",
                "        EOR >$030002",
                "        STA >$030002",
                "        TYA",
                "        EOR >$030000",
                "        STA >$030000",
            ]
            if sym == "~UDIVMOD10_64" else
            [
                "        PLA",
                "        STA >$030000",
                "        PLA",
                "        STA >$030002",
                "        PLA",
                "        EOR >$030000",
                "        STA >$030000",
                "        PLA",
                "        EOR >$030002",
                "        STA >$030002",
            ]
            if sym in ("~UMOD10_64", "~UDIV64", "~UMOD64") else
            [
                "        PLA",
                "        STA >$030000",
                "        PLA",
                "        STA >$030002",
            ]
        ),
        "        PHB",
        "        PHB",
        "        PLA",
        "        AND #$00FF",
        "        CMP #$0002",
        "        BNE _bad",
        "        TDC",
        "        CMP #$0420",
        "        BNE _bad",
        "        STP",
        "_bad    BRK $EE",
        "        ENDP",
        "",
    ])


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def must(cmd):
    r = run(cmd)
    if r.returncode != 0:
        raise RuntimeError("command failed (rc=%d): %s\n%s%s" % (
            r.returncode, " ".join(map(str, cmd)), r.stdout, r.stderr))
    return r


def helper_range(map_text, sym, load):
    if sym == "~LBYTE32":
        sym = "~LNIB32"   # ENTRY inside the ~LNIB32 segment
    m = re.search(r"^%s\s+\$[0-9A-Fa-f]+\s+\$([0-9A-Fa-f]+)\s+\$([0-9A-Fa-f]+)"
                  % re.escape(sym), map_text, re.M)
    if not m:
        raise RuntimeError("map has no segment %s" % sym)
    return load + int(m.group(1), 16), load + int(m.group(2), 16)


class Harness:
    def __init__(self, args, tmp):
        self.args = args
        self.tmp = tmp
        self.load = 0x010000

    def build(self, sym, a, b):
        src = self.tmp / "case.s"
        obj = self.tmp / "case.omf"
        img = self.tmp / "case.s16"
        mp = self.tmp / "case.map"
        src.write_text(program(sym, a, b))
        must([self.args.asm, str(src), "-o", str(obj)])
        must([self.args.ln, str(obj), self.args.rt, "-o", str(img), "-m", str(mp)])
        return img, helper_range(mp.read_text(), sym, self.load)

    def sim(self, img, extra, exp, count):
        cmd = [self.args.sim, "--check-sp",
               "--patch=FFEE=0003",
               "--patch=0300=" + HANDLER.hex().upper(),
               "--patch=02F0=0000"] + extra + [
            str(img), "%06X" % self.load,
            "%06X:32=%08X" % (RESULT, exp),
            "%06X:16=%04X" % (COUNTER, count)]
        return run(cmd)


def stat(out, key):
    m = re.search(r"\b%s=(\d+)" % key, out)
    return int(m.group(1)) if m else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--as", dest="asm", required=True)
    ap.add_argument("--ln", required=True)
    ap.add_argument("--sim", required=True)
    ap.add_argument("--rt", required=True)
    args = ap.parse_args()

    failures = []
    runs = 0
    irq_runs = 0
    with tempfile.TemporaryDirectory(prefix="rt_div_irq_") as td:
        h = Harness(args, pathlib.Path(td))
        for sym, a, b in CASES:
            img, (lo, hi) = h.build(sym, a, b)
            exp = expected(sym, a, b)
            signed = sym in ("~DIV32", "~MOD32")
            label = "%s %d/%d" % (sym, s32(a) if signed else a, s32(b) if signed else b)

            r = h.sim(img, ["--check-below-sp"], exp, 0)
            runs += 1
            if r.returncode != 0:
                failures.append("%s: no-IRQ run failed\n%s%s" % (label, r.stdout, r.stderr))
                continue
            total = stat(r.stdout, "insns")

            window = "--irq-window=%06X-%06X" % (lo, hi)
            hits = 0
            bad = 0
            # One sim_runner process covers every instruction index, restoring
            # the loaded state between trials.  Coverage is still every index.
            r = h.sim(img, ["--irq-sweep", "--irq-count-addr=0002F0", window], exp, 1)
            runs += 1
            trials = re.findall(
                r"SIMSWEEP n=(\d+) injected=(\d+) first_pc=\$([0-9A-Fa-f]+) rc=(\d+)",
                r.stdout)
            if len(trials) != total:
                failures.append("%s: IRQ sweep reported %d trials, expected %d\n%s%s"
                                % (label, len(trials), total, r.stdout[-2000:], r.stderr))
                bad += 1
            seen = set()
            for ns, inj_s, pcs, rc_s in trials:
                n = int(ns)
                injected = int(inj_s)
                pc = int(pcs, 16)
                trc = int(rc_s)
                seen.add(n)
                if injected == 0:
                    # Instruction n is outside the helper: the sweep still
                    # checks the result and that the IRQ counter stayed 0.
                    if trc != 0:
                        bad += 1
                        if bad <= 3:
                            failures.append("%s: run without injection at insn %d failed"
                                            % (label, n))
                    continue
                irq_runs += 1
                if injected != 1 or not (lo <= pc <= hi):
                    bad += 1
                    failures.append("%s: insn %d injected=%d pc=$%06X outside helper"
                                    % (label, n, injected, pc))
                    continue
                hits += 1
                if trc != 0:
                    bad += 1
                    if bad <= 3:
                        failures.append("%s: IRQ before insn %d (pc $%06X) failed"
                                        % (label, n, pc))
            if trials and seen != set(range(1, total + 1)):
                failures.append("%s: IRQ sweep did not cover every instruction index" % label)
                bad += 1
            if r.returncode != 0 and bad == 0:
                bad += 1
                failures.append("%s: IRQ sweep failed\n%s%s" % (label, r.stdout[-2000:], r.stderr))
            if hits == 0:
                failures.append("%s: no IRQ landed inside the helper" % label)
            print("%s: helper $%06X-$%06X, %d instruction slots, %d IRQs inside helper, %d bad"
                  % (label, lo, hi, total, hits, bad))

    if failures:
        print("FAIL: %d problem(s)" % len(failures))
        for f in failures[:20]:
            print(f)
        return 1
    print("PASS: %d sim_runner runs, %d with an IRQ inside a divide helper" % (runs, irq_runs))
    return 0


if __name__ == "__main__":
    sys.exit(main())
