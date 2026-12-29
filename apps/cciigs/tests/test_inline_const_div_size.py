#!/usr/bin/env python3
"""size/auto use compact generic 32-bit div/mod and skip large specialized helpers.

speed keeps the f8c5dca helper names.  The compact helpers must return the
same quotients and remainders as the speed helpers.
"""
import os, subprocess, sys, tempfile

SRC = r"""
typedef unsigned long u32;
typedef unsigned int u16;
static volatile u32 sink;
static u32 d32(u32 a, u32 b) { return a / b; }
static u32 m32(u32 a, u32 b) { return a % b; }
/* Adjacent assignments to the same local must keep the second result.
 * Specialized and generic divmod helpers emit their stores in opposite
 * orders, so check both orders at each width. */
static u32 q32(u32 x) { u32 r; r = x % 10UL; r = x / 10UL; return r; }
static u32 r32(u32 x) { u32 r; r = x / 10UL; r = x % 10UL; return r; }
static int q16(int x) { int r; r = x % 10; r = x / 10; return r; }
static int r16(int x) { int r; r = x / 7; r = x % 7; return r; }
int main(void) {
    u32 a = 1000003UL;
    if (a / 10UL != 100000UL) return 1;
    if (a % 10UL != 3UL) return 2;
    if (a / 60UL != 16666UL) return 3;
    if (a % 60UL != 43UL) return 4;
    if (a / 7UL != 142857UL) return 5;
    if ((u16)40000u / 7u != 5714u) return 6;
    if (d32(0xFFFFFFF0UL, 0x80000001UL) != 1UL) return 7;
    if (m32(0xFFFFFFF0UL, 0x80000001UL) != 0x7FFFFFEFUL) return 8;
    if (d32(40000UL, 512UL) != 78UL) return 9;
    if (m32(40000UL, 512UL) != 64UL) return 10;
    if (d32(12345UL, 10UL) != 1234UL) return 11;
    sink = d32(a, 3UL);
    if (sink != 333334UL) return 12;
    if (q32(1234UL) != 123UL) return 13;
    if (r32(1234UL) != 4UL) return 14;
    if (q16(-1234) != -123) return 15;
    if (r16(-1234) != -2) return 16;
    return 0;
}
"""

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

def compile_asm(cc, flags, gen):
    td = tempfile.mkdtemp()
    c = os.path.join(td, "t.c")
    s = os.path.join(td, "t.s")
    open(c, "w").write(SRC)
    r = subprocess.run([cc, "--std=c89", "-S", "--gen=" + gen, "-o", s] + flags + [c],
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("compile failed %s %s: %s" % (flags, gen, r.stderr))
    return td, s, open(s).read()

def run_prog(tools, gen, flags):
    cc, asm, link, sim, rt = tools
    td, s, text = compile_asm(cc, flags, gen)
    b_s = os.path.join(td, "b.s")
    b_o = os.path.join(td, "b.omf")
    o = os.path.join(td, "t.omf")
    ex = os.path.join(td, "t.exe")
    open(b_s, "w").write(BOOT)
    subprocess.run([asm, b_s, "-o", b_o], check=True)
    a = subprocess.run([asm, s, "-o", o], capture_output=True, text=True)
    if a.returncode != 0:
        print("FAIL asm", gen, flags, a.stdout, a.stderr)
        return 1
    l = subprocess.run([link, b_o, o, rt, "-o", ex], capture_output=True, text=True)
    if l.returncode != 0:
        print("FAIL link", gen, flags, l.stdout, l.stderr)
        return 1
    res = subprocess.run([sim, "--check-sp", ex, "010000", "030000:16=0000"],
                         capture_output=True, text=True)
    if res.returncode != 0:
        print("FAIL run", gen, flags, res.stdout, res.stderr)
        return 1
    return 0

def main():
    cc = sys.argv[1]
    tools = sys.argv[1:6]
    for gen in ("stack", "acc"):
        speed = compile_asm(cc, ["-O2"], gen)[2]
        auto = compile_asm(cc, ["-O2", "-finline-const-mul=auto"], gen)[2]
        size = compile_asm(cc, ["-O2", "-finline-const-mul=size"], gen)[2]
        osz = compile_asm(cc, ["-Os"], gen)[2]
        if "~UDIV32C" in speed or "~UMOD32C" in speed:
            print("FAIL: speed used compact helpers", gen)
            return 1
        if "~UDIV32C" not in auto or "~UMOD32C" not in auto:
            print("FAIL: auto did not use compact 32-bit helpers", gen)
            return 1
        def norm(t):
            import re
            return re.sub(r"~[0-9a-f]{8}", "~HASH", t)
        if norm(auto) != norm(size) or norm(osz) != norm(auto):
            print("FAIL: size/-Os differ from auto", gen)
            return 1
        if "~UDIVMOD10_32" in auto or "~UDIVMOD60_32" in auto or "~UMOD60_32" in auto:
            print("FAIL: auto kept a specialized 32-bit helper", gen)
            return 1
        if "~UDIVMOD7_16" in auto:
            print("FAIL: auto kept the /7 reciprocal helper", gen)
            return 1
        for flags in (["-O2"], ["-O2", "-finline-const-mul=auto"], ["-Os"]):
            if run_prog(tools, gen, flags):
                return 1
    print("PASS: size-aware constant div/mod helpers")
    return 0

if __name__ == "__main__":
    sys.exit(main())
