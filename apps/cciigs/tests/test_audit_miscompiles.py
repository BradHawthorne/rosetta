#!/usr/bin/env python3
"""Regressions for v3.2.0 and v3.2.1 audit miscompiles.

1. Fused div/mod stores to the same destination kept the first assignment.
   Both statement orders, signed and unsigned, 16 and 32 bits, constant and
   variable divisors, locals and parameters.
2. Stack byte/nibble mask shortcuts looked only at the low 16 mask bits and
   did not mask the upper word after >> 16.
3. The accumulator generator evaluated a 16-bit multiply operand before the
   size decision rejected the inline, so the call path evaluated it again.
4. Sibling: the accumulator generator narrowed (T)(x >> 8k) to one byte even
   when T was a 16-bit type.
5. After fusing a remainder expression with a later in-place division,
   assignments and branches reused a stale accumulator as the quotient.
6. Byte extraction ignored signed conversions on the mask operand.
7. Size and auto modes inlined 32-bit multiplication by a power of two,
   including x * 256UL, where the call is smaller.
8. Division fusion moved the quotient ahead of a read or write of the
   dividend through a pointer, including a pointer to a parameter whose
   address was taken, a pointer saved earlier or in a global, and a local
   dividend in the stack generator.
9. Exact four-byte record results were rejected as initialization and assignment sources.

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

/* The fused quotient lives in x, even when A holds another value. */
static u16 copy16(u16 x) {
    u16 r, s;
    r = x % 10u + 48u; x /= 10u; s = x;
    return s + r;
}
static s16 gap16(s16 x, s16 y) {
    s16 r, s;
    r = x % 10; y = 9; x /= 10; s = x;
    return s + r + y;
}
static s32 copy32(s32 x) {
    s32 r, s;
    r = x % 10L + 48L; x /= 10L; s = x;
    return s + r;
}
static u32 branch32(u32 x) {
    u32 r;
    r = x % 10UL + 48UL; x /= 10UL;
    if (x) return r;
    return 2UL;
}


/* Later uses of a fused quotient or remainder: assignment, expression, branch. */
static u16 expr16(u16 x) {
    u16 r, s;
    r = x % 10u + 48u; x /= 10u; s = x + 1u;
    return s + r;
}
static s16 br16(s16 x) {
    s16 r;
    r = x % 10; x /= 10;
    if (x) return r;
    return 7;
}
static u32 expr32(u32 x) {
    u32 r, s;
    r = x % 10UL + 48UL; x /= 10UL; s = x + 1UL;
    return s + r;
}
static u16 pair_after16(u16 x) {
    u16 q, r, s;
    q = x / 10u; r = x % 10u;
    s = r; if (q == 123u) s = s + q;
    if (r) s = s + 1u;
    return s;
}
static u16 pair_after16b(u16 x) {
    u16 q, r, s;
    r = x % 10u; q = x / 10u;
    s = q; if (r) s = s + r;
    if (q) s = s + 1u;
    return s;
}
static u32 pair_after32(u32 x) {
    u32 q, r, s;
    q = x / 10UL; r = x % 10UL;
    s = r; if (q) s = s + q;
    if (r == 4UL) s = s + 1UL;
    return s;
}
static s32 pair_after32b(s32 x) {
    s32 q, r, s;
    r = x % 10L; q = x / 10L;
    s = q + 1L; if (r) s = s + r;
    if (q < 0L) s = s - 1L;
    return s;
}
u32 plain_div10(u32 x) {
    u32 r;
    r = x % 10UL; x /= 10UL;
    return r + x;
}
u32 plain_local_div10(u32 a) {
    u32 r, x = a;
    r = x % 10UL; x /= 10UL;
    return r + x;
}
u32 plain_twice_div10(u32 x) {
    u32 r, s;
    r = x % 10UL; x /= 10UL;
    s = x % 10UL; x /= 10UL;
    return r + s + x;
}
/* The remainder is stored back into the dividend before the division. */
static u32 alias_selfmod32(u32 x) {
    x = x % 10UL;
    x /= 10UL;
    return x + 5UL;
}
static u32 alias_selfmod_local32(u32 a) {
    u32 x = a;
    x = x % 10UL;
    x /= 10UL;
    return x + 5UL;
}
/* The dividend can be read or replaced through a pointer before /=. */
static u16 alias_write16(u16 x) {
    u16 *p = &x, r;
    r = x % 10u; *p = 32u; x /= 10u;
    return r + x;
}
static u32 alias_read32(u32 x) {
    u32 *p = &x, r, s;
    r = x % 10UL; s = *p; x /= 10UL;
    return r + s + x;
}
static u32 alias_write32(u32 x) {
    u32 *p = &x, r;
    r = x % 10UL; *p = 32UL; x /= 10UL;
    return r + x;
}
/* Siblings: the address is taken in an earlier statement, the pointer is
 * kept in a global, the pointer is volatile, the access increments, the
 * dividend is signed, and (stack generator) the dividend is a local. */
static u16 alias_earlier16(u16 x) {
    u16 *p, r;
    p = &x;
    r = 0u;
    r = x % 10u; *p = 32u; x /= 10u;
    return r + x;
}
static u32 *alias_saved;
static u32 alias_saved32(u32 x) {
    u32 r;
    alias_saved = &x;
    r = x % 10UL; *alias_saved = 32UL; x /= 10UL;
    return r + x;
}
static u32 alias_volatile32(u32 x) {
    volatile u32 *p = &x, r;
    r = x % 3UL; *p = 32UL; x /= 3UL;
    return r + x;
}
static s16 alias_inc16(s16 x) {
    s16 *p = &x, r;
    r = x % 10; (*p)++; x /= 10;
    return r + x;
}
static s32 alias_signed32(s32 x) {
    s32 *p = &x, r;
    r = x % 10L; *p = 32L; x /= 10L;
    return r + x;
}
static u32 alias_local32(u32 a) {
    u32 x = a, *p = &x, r;
    r = x % 10UL; *p = 32UL; x /= 10UL;
    return r + x;
}
static u32 alias_local_earlier32(u32 a) {
    u32 x = a, *p, r;
    p = &x;
    r = 0UL;
    r = x % 3UL; (*p)++; x /= 3UL;
    return r + x;
}
static u16 cmp_after(u16 x, u16 y) {
    u16 s;
    if (x < y) s = 1u; else s = 2u;
    s = s + x;
    if (s == x + 1u) return s;
    return 0u;
}
static u32 cmp_after32(u32 x, u32 y) {
    u32 s;
    if (x >= y) s = y; else s = x;
    s = s + 1UL;
    if (s > y) return s;
    return s + 100UL;
}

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
    if (copy16(1234u) != 175u) return 16;
    if (gap16(-1234, 10) != -118) return 17;
    if (copy32(-1234L) != -79L) return 18;
    if (branch32(9UL) != 2UL) return 19;
    if (branch32(19UL) != 57UL) return 20;
    if (expr16(1234u) != 176u) return 21;
    if (br16(9) != 7) return 22;
    if (br16(1234) != 4) return 23;
    if (expr32(1234UL) != 176UL) return 24;
    if (pair_after16(1234u) != 128u) return 25;
    if (pair_after16b(1234u) != 128u) return 26;
    if (pair_after32(1234UL) != 128UL) return 27;
    if (pair_after32b(-1234L) != -127L) return 28;
    if (cmp_after(3u, 5u) != 4u) return 29;
    if (cmp_after32(9UL, 4UL) != 5UL) return 30;
    if (alias_write16(1234u) != 7u) return 31;
    if (alias_read32(1234UL) != 1361UL) return 32;
    if (alias_write32(1234UL) != 7UL) return 33;
    if (alias_earlier16(1234u) != 7u) return 34;
    if (alias_saved32(1234UL) != 7UL) return 35;
    if (alias_volatile32(1234UL) != 11UL) return 36;
    if (alias_inc16(1234) != 127) return 37;
    if (alias_signed32(1234L) != 7L) return 38;
    if (alias_local32(1234UL) != 7UL) return 39;
    if (alias_local_earlier32(1234UL) != 412UL) return 40;
    if (plain_div10(1234UL) != 127UL) return 41;
    if (plain_local_div10(1234UL) != 127UL) return 42;
    if (plain_twice_div10(1234UL) != 19UL) return 43;
    if (alias_selfmod32(1234UL) != 5UL) return 44;
    if (alias_selfmod_local32(1234UL) != 5UL) return 45;
    return 0;
}
"""

MASKS = r"""
typedef unsigned long u32;
static u32 gx = 0x89ABCDEFUL;

/* On this target (signed char)255 promotes to -1, not 255. */
static u32 m_sbyte(void) { return (u32)(signed char)255; }
static u32 m_const16(u32 x) { return (x >> 16) & (signed char)255; }
static u32 m_ubyte16(u32 x) { return (x >> 16) & (unsigned char)255; }
static u32 m_const(u32 x) { return (x >> 8) & (signed char)255; }
static u32 m_index(u32 x, unsigned i) { return (x >> (8 * i)) & (signed char)255; }
static u32 m_ubyte(u32 x) { return (x >> 8) & (unsigned char)255; }
static u32 m_nibble(u32 x) { return (x >> 4) & (signed char)255; }
static u32 m_char(u32 x) { return (x >> 8) & (char)255; }
static u32 m_scast(u32 x) { return (x >> 8) & (unsigned long)(signed char)255; }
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
    if (m_sbyte() != 0xFFFFFFFFUL) return 14;
    if (m_ubyte(v) != 0xCDUL) return 15;
    if (m_const(v) != 0x89ABCDUL) return 16;
    if (m_index(v, 1) != 0x89ABCDUL) return 17;
    if (m_const16(v) != 0x89ABUL) return 18;
    if (m_ubyte16(v) != 0xABUL) return 19;
    if (m_nibble(v) != 0x89ABCDEUL) return 20;
    if (m_char(v) != 0x89ABCDUL) return 21;
    if (m_scast(v) != 0x89ABCDUL) return 22;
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

SIZEPOW = r"""
unsigned long g(unsigned long x) { return x * 257UL; }
unsigned long f(unsigned long x) { return x * 256UL; }
unsigned long r(unsigned long x) { return 256UL * x; }
unsigned long h(unsigned long x) { return x * 8UL; }
"""

RECORDS = r"""
typedef struct { int a, b; } Pair;
typedef union { unsigned long value; int low; } Word;
struct Box { int left; Pair item; int right; };
static int calls;
static Pair make(int x, int y) {
    Pair r;
    ++calls;
    r.a = x;
    r.b = y;
    return r;
}
static Word pack(unsigned long v) {
    Word w;
    w.value = v;
    return w;
}
static Pair store(volatile Pair *p) {
    return *p = make(-51, 678);
}
int main(void) {
    Pair (*fp)(int, int) = make;
    const Pair first = make(-3, 125);
    Pair a, out[2], *ptr = out;
    Pair b;
    struct Box box = {11, make(9, -4), 22};
    Word w = pack(0xcdef1234UL);
    if (first.a != -3 || first.b != 125) return 1;
    if (box.item.a != 9 || box.item.b != -4) return 2;
    if (w.value != 0xcdef1234UL) return 3;
    b = make(17, -88);
    if (b.a != 17 || b.b != -88) return 4;
    box.item = make(-999, 334);
    if (box.item.a != -999 || box.item.b != 334) return 5;
    if (box.left != 11 || box.right != 22 || calls != 4) return 6;
    w = pack(0x56780000UL);
    if (w.value != 0x56780000UL) return 7;
    a = b = make(111, 112);
    if (a.a != 111 || a.b != 112 || b.a != 111 || b.b != 112) return 8;
    *ptr++ = fp(200, -5);
    if (ptr != out + 1 || out[0].a != 200 || out[0].b != -5) return 9;
    a = calls == 6 ? make(1, 2) : make(3, 4);
    if (a.a != 1 || a.b != 2) return 10;
    a = (++calls, make(5, 6));
    if (a.a != 5 || a.b != 6) return 11;
    a = store(&b);
    if (a.a != -51 || a.b != 678 || b.a != -51 || b.b != 678) return 12;
    return calls != 10;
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
        for name, src in (("divmod", DIVMOD), ("masks", MASKS), ("side", SIDE),
                          ("records", RECORDS)):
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
                    if name == "divmod" and gen == "stack" and mode == ("-O2",):
                        with open(s_p) as f:
                            asm_text = f.read()
                        for fn, count in (("plain_div10", 1), ("plain_local_div10", 1),
                                          ("plain_twice_div10", 2)):
                            body = asm_text.partition("\n" + fn + " PROC")[2].partition("ENDP")[0]
                            if body.count("JSL ~UDIVMOD10_32") != count or "JSL ~UMOD10_32" in body:
                                print("FAIL", label, fn, "unaliased quotient assignment lost fusion")
                                failures += 1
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
        # Size policy: in size/auto a power-of-two multiply whose inline shift
        # is larger than the call must call, for both operand orders.
        c_p = os.path.join(td, "sizepow.c")
        with open(c_p, "w") as f:
            f.write(SIZEPOW)
        for gen in GENS:
            for mode in (("-Os",), ("-Oz",), ("-O2", "-finline-const-mul=size"),
                         ("-O2", "-finline-const-mul=auto")):
                flags = list(mode) + ([] if gen == "default" else ["--gen=" + gen])
                label = "sizepow %s %s" % (gen, " ".join(mode))
                s_p = os.path.join(td, "t.s")
                c = run([cc, "--std=c89", "-S"] + flags + [c_p, "-o", s_p])
                checked += 1
                if c.returncode != 0:
                    print("FAIL compile", label, c.stderr.strip())
                    failures += 1
                    continue
                text = open(s_p).read()
                bad = []
                for fn in ("f", "r", "h"):
                    marker = "\n" + fn + " PROC"
                    body = text.split(marker)[1].split("ENDP")[0] if marker in text else ""
                    if "JSL" not in body:
                        bad.append(fn + " inlined")
                if bad:
                    print("FAIL", label, ", ".join(bad))
                    failures += 1
    if failures:
        print("FAIL: audit miscompile regressions: %d failing runs" % failures)
        return 1
    print("PASS: audit miscompile regressions (%d runs)" % checked)
    return 0


if __name__ == "__main__":
    sys.exit(main())
