#!/usr/bin/env python3
"""ORCA/C `asm { ... }` inline-assembly statements (A4e of the 2026-10-26 blocker register).

ORCA/C's built-in mini-assembler takes `asm { ... }` as a statement: 65816 mnemonics, `;` comments to the end of the
line (a `}` or an apostrophe inside one is just comment text), `label:` labels, C constant expressions in operands
(`0xe11014`), `dcb`/`dcw`/`dcl` for one/two/four constant bytes, and C identifiers as operands -- an object with static
storage is its assembly label (a file-scope static is `name~tag` in this compiler's output), which is why the text
cannot just be copied through.  cciigs read `asm` as an identifier and stopped at the `{`.

Contract checked here:
  1. the block compiles (-O0, -O1, -O2) and the surrounding C is unaffected;
  2. the instructions reach the output in order, comments dropped, `0xe11014` a long address, labels kept;
  3. `S` (a file-scope static) is spelled with its translation-unit tag in the operand, `G` (external linkage) as is;
  4. dcb/dcw/dcl are one/two/four-byte data (NOT asmiigs' dcb "block of N zeros");
  5. assembled, the bytes are  A0 .. .. A2 .. .. CA D0 FD 22 14 10 E1 .. 00 54 34 12 78 56 34 12;
  6. an automatic variable or a parameter as an operand is its direct-page address in the frame, as ORCA/C's
     Asm.pas resolves a stackFrame/parameter identifier (CC-53; it was an error); forcing `|` on one is an error,
     since it has no absolute address.  The value harness's cc53_asm_frame_operands executes it.

usage: test_asm_block.py --cc PATH --asm PATH
"""
import os
import re
import subprocess
import sys
import tempfile

SRC = r'''
struct Parms { int a; long b; };
static struct Parms S;
extern int Ext;
int G;

void f(void) {
    S.a = 1;
    asm {
        ldy #^S         ;high word of S's address, and a } and a ' in the comment
        ldx #S          ;low word
    again:
        dex
        bne again
        jsl 0xe11014
        lda G+2
        dcb 0x00
        dcb 0x54
        dcw 0x1234
        dcl 0x12345678
    }
    G = 2;
}

int g(void) { return S.a; }
'''

FRAME = r'''
void h(int parm) {
    int local;
    asm {
        lda local
        sta parm
    }
}
'''

BAD = r'''
void h(void) {
    int local;
    asm {
        lda |local
    }
}
'''


def main():
    cc = sys.argv[sys.argv.index("--cc") + 1]
    asm = sys.argv[sys.argv.index("--asm") + 1]
    bad = 0

    def check(ok, what, extra=""):
        nonlocal bad
        print(f"{'PASS' if ok else 'FAIL'} {what}")
        if not ok:
            bad += 1
            if extra:
                print(extra)

    with tempfile.TemporaryDirectory(prefix="asmblk_") as tmp:
        src = os.path.join(tmp, "t.c")
        open(src, "w").write(SRC)
        for lvl in ("-O0", "-O1", "-O2"):
            out = os.path.join(tmp, "t%s.s" % lvl)
            r = subprocess.run([cc, lvl, "-S", src, "-o", out], capture_output=True, text=True)
            ok = r.returncode == 0 and "error" not in r.stderr
            check(ok, f"{lvl}: an asm block compiles", r.stderr)
            if not ok:
                continue
            txt = open(out).read()
            body = [l.strip() for l in txt.splitlines() if l.strip() and not l.strip().startswith(";")]
            j = "\n".join(body)
            m = re.search(r"LDY #\^(S~\w+)\n\s*LDX #(S~\w+)\n", j, re.I)
            check(m is not None and m.group(1) == m.group(2),
                  f"{lvl}: S is spelled with its translation-unit tag", j[:600])
            check(re.search(r"BNE again", j, re.I) is not None and re.search(r"^again\b", j, re.M) is not None,
                  f"{lvl}: label and branch kept")
            check(re.search(r"JSL\s+(\$E11014|0xe11014)", j, re.I) is not None, f"{lvl}: JSL to $E11014")
            check(re.search(r"LDA G\+2", j, re.I) is not None, f"{lvl}: external-linkage G spelled as is")
            check("DC I1'$00'" in j and "DC I1'$54'" in j and "DC I2'$1234'" in j and "DC I4'$12345678'" in j,
                  f"{lvl}: dcb/dcw/dcl are one/two/four byte constants", j)
            check("comment" not in j and "high word" not in j, f"{lvl}: asm comments are dropped")
            if lvl == "-O0":
                o = os.path.join(tmp, "t.omf")
                r2 = subprocess.run([asm, out, "-o", o], capture_output=True, text=True)
                check(r2.returncode == 0, "the output assembles", r2.stdout + r2.stderr)
                if r2.returncode == 0:
                    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"))
                    from corpus_roundtrip import segment_code
                    code = b"".join(bytes(d) for n, d in segment_code(o))
                    pat = re.compile(rb"\xA0..\xA2..\xCA\xD0\xFD\x22\x14\x10\xE1.{1,4}\x00\x54\x34\x12\x78\x56\x34\x12", re.S)
                    check(pat.search(code) is not None, "assembled bytes carry the block", code.hex())

        fsrc = os.path.join(tmp, "f.c")
        fout = os.path.join(tmp, "f.s")
        open(fsrc, "w").write(FRAME)
        r = subprocess.run([cc, "-S", fsrc, "-o", fout], capture_output=True, text=True)
        check(r.returncode == 0, "a local and a parameter as operands compile", r.stderr)
        if r.returncode == 0:
            ftext = open(fout, encoding="latin-1").read()
            ops = re.findall(r"^\s+(lda|sta)\s+(\S+)\s*$", ftext, re.M | re.I)
            ok = (len(ops) == 2 and all(o.isdigit() and int(o) < 256 for _m, o in ops)
                  and ops[0][1] != ops[1][1] and "\x01" not in ftext)
            check(ok, "each is a distinct direct-page address, no placeholder left", repr(ops))

        bsrc = os.path.join(tmp, "b.c")
        open(bsrc, "w").write(BAD)
        r = subprocess.run([cc, "-S", bsrc, "-o", os.path.join(tmp, "b.s")], capture_output=True, text=True)
        check(r.returncode != 0 and "direct-page address only" in r.stderr and "local" in r.stderr,
              "an absolute-forced automatic operand is a diagnosed error", r.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())