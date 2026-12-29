#!/usr/bin/env python3
"""Regressions for the three v3.2.0 audit miscompiles and one sibling.

1. Fused div/mod stores to the same destination kept the first assignment.
   Both statement orders, signed and unsigned, 16 and 32 bits, constant and
   variable divisors, locals and parameters.
2. Stack byte/nibble mask shortcuts looked only at the low 16 mask bits and
   did not mask the upper word after >> 16.
3. The accumulator generator evaluated a 16-bit multiply operand before the
   size decision rejected the inline, so the call path evaluated it again.
4. Sibling: the accumulator generator narrowed (T)(x >> 8k) to one byte even
   when T was a 16-bit type.

Every program runs with the default generator selection and with --gen=acc
and --gen=stack, at -O0, -O1, -O2, -Os and -Oz, and in the size and auto
constant-multiply modes.
"""
import os
import subprocess
import sys
import tempfile

BOOT = """BOOT    START
        CLC
        XCE
        REP #$30
        PHK
        PLB
        JSL main
        STA >$030000
        STP
        ENDP
"""

DIVMOD = r"""
typedef unsigned long u32;
typedef long s32;
typedef unsigned int u16;
typedef int s16;
static u32 gu;
static s32 gs;

static u32 uq32(u32 x) { u32 r; r = x % 10UL; r = x / 10UL; return r; }
static u32 ur32(u32 x) { u32 r; r = x / 10UL; r = x % 10UL; return r; }
static u32 uq32v(u32 x, u32 d) { u32 r; r = x / d; r = x % d; return r; }
static u32 ur32v(u32 x, u32 d) { u32 r; r = x % d; r = x / d; return r; }
static s32 sq32(s32 x) { s32 r; r = x % 10L; r = x / 10L; return r; }
static s32 sr32(s32 x) { s32 r; r = x / 7L; r = x % 7L; return r; }
static u16 uq16(u16 x) { u16 r; r = x % 10u; r = x / 10u; return r; }
static u16 ur16(u16 x) { u16 r; r = x / 7u; r = x % 7u; return r; }
static s16 sq16(s16 x) { s16 r; r = x % 10; r = x / 10; return r; }
static s16 sr16(s16 x) { s16 r; r = x / 7; r = x % 7; return r; }
static u32 uq32p(u32 r, u32 x) { r = x % 10UL; r = x / 10UL; return r; }
static s16 sr16p(s16 r, s16 x) { r = x / 7; r = x % 7; return r; }
static u32 ug32(u32 x) { gu = x / 10UL; gu = x % 10UL; return gu; }
static s32 sg32(s32 x) { gs = x % 3L; gs = x / 3L; return gs; }
/* Distinct destinations must still fuse correctly. */
static u32 pair32(u32 x) { u32 q, r; q = x / 10UL; r = x % 10UL; return q * 100UL + r; }

int main(void) {
    if (uq32(1234UL) != 123UL) return 1;
    if (ur32(1234UL) != 4UL) return 2;
    if (uq32v(1234UL, 7UL) != 2UL) return 3;
    if (ur32v(1234UL, 7UL) != 176UL) return 4;
    if (sq32(-1234L) != -123L) return 5;
    if (sr32(-1234L) != -2L) return 6;
    if (uq16(61234u) != 6123u) return 7;
    if (ur16(61234u) != 5u) return 8;
    if (sq16(-1234) != -123) return 9;
    if (sr16(-1234) != -2) return 10;
    if (uq32p(0UL, 1234UL) != 123UL) return 11;
    if (sr16p(0, -1234) != -2) return 12;
    if (ug32(1234UL) != 4UL) return 13;
    if (sg32(-1234L) != -411L) return 14;
    if (pair32(1234UL) != 12304UL) return 15;
    return 0;
}
"""

MASKS = r"""
typedef unsigned long u32;
static u32 gx = 0x89ABCDEFUL;

static u32 m_word(u32 x) { return (x >> 16) & 255; }
static u32 m_even(u32 x) { return (x >> 8) & 0x00FF00FFUL; }
static u32 m_mixed(u32 x) { return (x >> 8) & 0x00FF000FUL; }
static u32 m_nib4(u32 x) { return (x >> 4) & 0x00FF000FUL; }
static u32 m_nib12(u32 x) { return (x >> 12) & 0x00FF000FUL; }
static u32 m_hi(u32 x) { return (x >> 8) & 0xFFFF00FFUL; }
static u32 m_word_even(u32 x) { return (x >> 16) & 0x00FF00FFUL; }
static u32 m_use(u32 x) { return ((x >> 16) & 255) + ((x >> 8) & 0x00FF00FFUL); }
static unsigned short c_u16_8(u32 x) { return (unsigned short)(x >> 8); }
static short c_s16_16(u32 x) { return (short)(x >> 16); }
static unsigned int c_uint_16(u32 x) { return (unsigned int)(x >> 16); }
static unsigned char c_u8_16(u32 x) { return (unsigned char)(x >> 16); }
static unsigned short c_store(u32 x) { unsigned short t = (unsigned short)(x >> 8); return t; }

int main(void) {
    u32 v = gx;
    if (m_word(v) != 0x000000ABUL) return 1;
    if (m_even(v) != 0x008900CDUL) return 2;
    if (m_mixed(v) != 0x0089000DUL) return 3;
    if (m_nib4(v) != 0x009A000EUL) return 4;
    if (m_nib12(v) != 0x0008000CUL) return 5;
    if (m_hi(v) != 0x008900CDUL) return 6;
    if (m_word_even(v) != 0x000000ABUL) return 7;
    if (m_use(v) != 0x00890178UL) return 8;
    if (c_u16_8(v) != 0xABCDU) return 9;
    if (c_s16_16(v) != (short)0x89AB) return 10;
    if (c_uint_16(v) != 0x89ABU) return 11;
    if (c_u8_16(v) != 0xAB) return 12;
    if (c_store(v) != 0xABCDU) return 13;
    return 0;
}
"""

SIDE = r"""
unsigned count;
unsigned pulse(void) { return ++count; }
unsigned long lcount;
unsigned long pulse32(void) { lcount++; return 7UL; }

static unsigned bin_mul(void) { return pulse() * 194u; }
static unsigned plan_mul(void) { return 25u * pulse(); }
static unsigned big_mul(void) { return pulse() * 1000u; }
static int sgn_mul(void) { return (int)pulse() * 365; }
static unsigned expr_mul(void) { return (pulse() + 1u) * 127u; }
static unsigned long wide_mul(void) { return pulse32() * 1000000UL; }

int main(void) {
    unsigned r;
    count = 0; r = bin_mul();
    if (r != 194u || count != 1u) return 1;
    count = 0; r = plan_mul();
    if (r != 25u || count != 1u) return 2;
    count = 0; r = big_mul();
    if (r != 1000u || count != 1u) return 3;
    count = 0;
    if (sgn_mul() != 365 || count != 1u) return 4;
    count = 0; r = expr_mul();
    if (r != 254u || count != 1u) return 5;
    lcount = 0;
    if (wide_mul() != 7000000UL || lcount != 1UL) return 6;
    count = 0;
    if (pulse() / 194u != 0u || count != 1u) return 7;
    count = 0;
    if (pulse() % 194u != 1u || count != 1u) return 8;
    return 0;
}
"""

GENS = ("default", "acc", "stack")
MODES = (("-O0",), ("-O1",), ("-O2",), ("-Os",), ("-Oz",),
         ("-O2", "-finline-const-mul=size"), ("-O2", "-finline-const-mul=auto"))


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)


def main():
    cc, asm, link, sim, rt = sys.argv[1:6]
    failures = 0
    checked = 0
    with tempfile.TemporaryDirectory() as td:
        b_s = os.path.join(td, "b.s")
        b_o = os.path.join(td, "b.omf")
        with open(b_s, "w") as f:
            f.write(BOOT)
        if run([asm, b_s, "-o", b_o]).returncode != 0:
            print("FAIL: cannot assemble boot stub")
            return 1
        for name, src in (("divmod", DIVMOD), ("masks", MASKS), ("side", SIDE)):
            c_p = os.path.join(td, name + ".c")
            with open(c_p, "w") as f:
                f.write(src)
            for gen in GENS:
                for mode in MODES:
                    flags = list(mode) + ([] if gen == "default" else ["--gen=" + gen])
                    label = "%s %s %s" % (name, gen, " ".join(mode))
                    s_p = os.path.join(td, "t.s")
                    o_p = os.path.join(td, "t.omf")
                    ex = os.path.join(td, "t.exe")
                    c = run([cc, "--std=c89", "-S"] + flags + [c_p, "-o", s_p])
                    if c.returncode != 0:
                        print("FAIL compile", label, c.stderr.strip())
                        failures += 1
                        continue
                    a = run([asm, s_p, "-o", o_p])
                    l = run([link, b_o, o_p, rt, "-o", ex]) if a.returncode == 0 else a
                    if a.returncode != 0 or l.returncode != 0:
                        print("FAIL build", label, (a.stdout + a.stderr + l.stdout + l.stderr).strip())
                        failures += 1
                        continue
                    res = run([sim, "--check-sp", ex, "010000", "030000:16=0000"])
                    checked += 1
                    if res.returncode != 0:
                        print("FAIL", label)
                        print(res.stdout.strip())
                        failures += 1
    if failures:
        print("FAIL: audit miscompile regressions: %d failing runs" % failures)
        return 1
    print("PASS: audit miscompile regressions (%d runs)" % checked)
    return 0


if __name__ == "__main__":
    sys.exit(main())
