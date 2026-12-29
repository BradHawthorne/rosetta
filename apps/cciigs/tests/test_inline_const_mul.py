#!/usr/bin/env python3
"""-finline-const-mul=speed|size|auto and -Os.

speed is the -O2 default. size and auto keep a large constant multiply as a
call. -Os defaults to auto. An explicit speed flag overrides -Os.
"""
import subprocess, sys, tempfile, os

SRC = r"""
unsigned long mul_big(unsigned long x) { return x * 1000000UL; }
unsigned long mul_small(unsigned long x) { return x * 10UL; }
unsigned long div_86400(unsigned long x) { return x / 86400UL; }
unsigned div_1000(unsigned x) { return x / 1000u; }
unsigned count;
unsigned pulse(void) { return ++count; }
unsigned binary(void) { return pulse() * 194u; }
unsigned planned(void) { return 25u * pulse(); }
"""

def asm(cc, flags):
    with tempfile.TemporaryDirectory() as td:
        c = os.path.join(td, "t.c")
        s = os.path.join(td, "t.s")
        open(c, "w").write(SRC)
        r = subprocess.run([cc, "--std=c89", "-S", "-o", s] + flags + [c], capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit("compile failed %s: %s" % (flags, r.stderr))
        return open(s).read()

def main():
    cc = sys.argv[1]
    bad = subprocess.run([cc, "-finline-const-mul=bogus", "-S", "-o", "/dev/null", "/dev/null"], capture_output=True, text=True)
    if bad.returncode == 0 or "speed, size or auto" not in bad.stderr:
        print("FAIL: invalid mode was accepted")
        return 1
    speed = asm(cc, ["-O2"])
    explicit = asm(cc, ["-O2", "-finline-const-mul=speed"])
    auto = asm(cc, ["-O2", "-finline-const-mul=auto"])
    size = asm(cc, ["-O2", "-finline-const-mul=size"])
    osz = asm(cc, ["-Os"])
    osz_speed = asm(cc, ["-Os", "-finline-const-mul=speed"])
    # A rejected inline plan must not emit the operand before the call path.
    for mode, output in (("-Os", osz), ("-O2", speed), ("size", size), ("auto", auto)):
        for fn in ("binary", "planned"):
            body = output.split(fn + " PROC", 1)[-1].split("ENDP", 1)[0]
            if body.count("JSL pulse") != 1:
                print(f"FAIL: {mode} {fn} should evaluate pulse() exactly once")
                return 1
    if speed != explicit:
        print("FAIL: -O2 differs from -finline-const-mul=speed")
        return 1
    if auto == speed:
        print("FAIL: auto did not change output")
        return 1
    if size != auto:
        print("FAIL: size and auto differ")
        return 1
    if osz != auto:
        print("FAIL: -Os did not default to auto")
        return 1
    if osz_speed != speed:
        print("FAIL: explicit speed did not override -Os")
        return 1
    if "JSL ~UMUL32" not in auto and "JSL ~MUL32" not in auto:
        print("FAIL: auto did not emit the multiply call")
        return 1
    if "86400" in speed or "UDIVMOD60_32" in auto:
        if "~UDIVMOD60_32" in auto or "~UDIVMOD3_32" in auto:
            print("FAIL: auto kept the large /86400 sequence")
            return 1
    if "~UDIVMOD60_32" not in speed:
        print("FAIL: speed did not keep the /86400 sequence")
        return 1
    if "~UDIVMOD10_16" in auto:
        print("FAIL: auto kept the repeated /1000 sequence")
        return 1
    if "~UDIVMOD10_16" not in speed:
        print("FAIL: speed did not keep the /1000 sequence")
        return 1
    print("PASS: inline-const-mul modes")
    return 0

if __name__ == "__main__":
    sys.exit(main())
