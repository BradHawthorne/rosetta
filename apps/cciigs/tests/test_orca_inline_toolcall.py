#!/usr/bin/env python3
"""ORCA/C `inline(code, addr)` toolbox declarators (A4 of the 2026-10-26 blocker register).

Every ORCACDefs tool header declares its calls as
    extern pascal Word QDVersion(void) inline(0x0404,dispatcher);
with `#define dispatcher 0xE10000L`.  cciigs stopped at the `inline` ("expected ';'") and every later
declaration cascaded into 'unknown type' errors, so ~11 GS/OS C roots failed.

Contract checked here:
  1. the declarator suffix parses (also `inline (x, y)` with a space, a constant expression, and a macro address);
  2. a call lowers to the toolbox shape: result space reserved FIRST (one PHA per result word), the arguments
     pushed left to right, then `LDX #code ; JSL addr`, and no `JSL <name>`;
  3. a void/no-result call reserves nothing; a long result reserves two words;
  4. an address other than $E10000 (hyperxcmd.h's _CallBackVector $E10220) is honoured.

  5. freestanding mode preserves explicit dispatch but leaves ordinary calls to the program.

usage: test_orca_inline_toolcall.py --cc PATH
"""
import os
import re
import subprocess
import sys
import tempfile

SRC = r'''
#define dispatcher 0xE10000L
#define _CallBackVector 0x00E10220L
typedef unsigned int Word;
typedef unsigned long LongWord;
extern pascal void QDBootInit(void) inline(0x0104,dispatcher);
extern pascal void QDStartUp(Word, Word, Word, Word) inline(0x0204,dispatcher);
extern pascal Word QDVersion(void) inline(0x0404,dispatcher);
extern pascal LongWord GetAddress(Word) inline (0x090E, dispatcher);
extern pascal void SetAbsClamp(Word, Word, Word, Word) inline(0x2A00+0x03,dispatcher);
extern pascal void HXCall(Word) inline(0x0001,_CallBackVector);
typedef struct Box { Word a; Word b; } Box;      /* declarations after the inline ones must not cascade */

void use(void) {
    Word v, w;
    LongWord l;
    QDBootInit();
    QDStartUp(1, 2, 3, 4);
    QDVersion();
    GetAddress(5);
    SetAbsClamp(1, 2, 3, 4);
    HXCall(7);
    v = QDVersion();
    l = GetAddress(5);
    w = v;
}
'''


def main():
    cc = sys.argv[sys.argv.index("--cc") + 1]
    bad = 0

    def check(ok, what, extra=""):
        nonlocal bad
        print(f"{'PASS' if ok else 'FAIL'} {what}")
        if not ok:
            bad += 1
            if extra:
                print(extra)

    with tempfile.TemporaryDirectory(prefix="orcainl_") as tmp:
        src = os.path.join(tmp, "t.c")
        out = os.path.join(tmp, "t.s")
        open(src, "w").write(SRC)
        # The sequences below are the stack generator's lowering, which still
        # takes every function the accumulator generator does not cover; the
        # accumulator generator's is cciigs_acc_inline's (CG-acc-default).
        r = subprocess.run([cc, "--gen=stack", "-S", src, "-o", out], capture_output=True, text=True)
        errs = [l for l in r.stderr.splitlines() if "error" in l]
        check(r.returncode == 0 and not errs, "inline(code,addr) declarators parse and compile", r.stderr)
        if r.returncode != 0:
            return 1
        asm = open(out).read()
        lines = [l.strip() for l in asm.splitlines() if l.strip() and not l.strip().startswith(";")]
        txt = "\n".join(lines)
        check("JSL QDVersion" not in txt and "JSL QDStartUp" not in txt and "JSL GetAddress" not in txt,
              "no JSL to the declared name (the tool is reached through its address)")
        for code in (0x0104, 0x0204, 0x0404, 0x090E, 0x2A03, 0x0001):
            check(re.search(r"LDX\s+#\$?0*%X\b" % code, txt, re.I) is not None or
                  re.search(r"LDX\s+#%d\b" % code, txt) is not None,
                  f"call code ${code:04X} loaded into X")
        check(len(re.findall(r"JSL\s+\$?E10000\b", txt, re.I)) + len(re.findall(r"JSL\s+\$?0*E10000\b", txt, re.I)) >= 5
              or txt.count("JSL $E10000") >= 5, "five calls go through $E10000")
        check(re.search(r"JSL\s+\$?E10220\b", txt, re.I) is not None, "_CallBackVector call goes through $E10220")

        check("PHA\nLDX #$0404\nJSL $E10000\nPLA\n" in txt,
              "QDVersion(): one result word reserved first, discarded after the call")
        check("PHA\nPHA\nPEA #$0005\nLDX #$090E\nJSL $E10000\nTSC\nCLC\nADC #$0004\nTCS\n" in txt,
              "GetAddress(5): two result words reserved before the argument, four bytes discarded after")
        check("\nLDX #$0104\nJSL $E10000\nPEA" in txt and "PHA\nLDX #$0104" not in txt,
              "QDBootInit(): no result space")
        check("PEA #$0001\nPEA #$0002\nPEA #$0003\nPEA #$0004\nLDX #$0204\nJSL $E10000" in txt,
              "QDStartUp arguments pushed 1,2,3,4 left to right")
        check(re.search(r"LDX #\$0404\nJSL \$E10000\nLDA 3,S\nSTA 2\nLDA 5,S\nSTA 4\nPLA\nSTA \[\$02\]", txt) is not None,
              "v = QDVersion(): the reserved result is the stored value")
        for lvl in ("-O1", "-O2"):
            out2 = os.path.join(tmp, "o%s.s" % lvl)
            r2 = subprocess.run([cc, lvl, "-S", src, "-o", out2], capture_output=True, text=True)
            t2 = open(out2).read() if r2.returncode == 0 else ""
            check(r2.returncode == 0 and t2.count("JSL $E10000") >= 7 and "JSL QDVersion" not in t2,
                  f"{lvl}: inline calls survive the optimizer", r2.stderr)

        # Spelling alone must not select a firmware or library ABI in a
        # freestanding program, even if the prototype happens to match.
        with open(src, "w") as f:
            f.write("""
extern void DisposeHandle(void **);
extern unsigned GetFileInfoGS(void *);
extern pascal void Explicit(void) inline(0x0102, 0xE10220L);
void run(void **h) { DisposeHandle(h); GetFileInfoGS(h); Explicit(); }
#if !defined(__STDC_HOSTED__)
#error missing hosted predefine
#elif !__STDC_HOSTED__
extern int NewHandle(int);
extern int sin(int);
extern int free(int);
int other(void) { free(2); return NewHandle(sin(3)); }
#endif
""")
        for flags, hosted in (([], True), (["-ffreestanding"], False),
                              (["-ffreestanding", "-fhosted"], True),
                              (["-fhosted", "-ffreestanding"], False)):
            for gen in ("stack", "acc"):
                cmd = [cc, "--gen=" + gen, "-O2", *flags, "-S", src, "-o", out]
                r = subprocess.run(cmd, capture_output=True, text=True)
                mode = " ".join([gen, *flags])
                check(r.returncode == 0 and "unknown option" not in r.stderr,
                      mode + ": compile dispatch probe", r.stderr)
                if r.returncode != 0:
                    continue
                with open(out) as f:
                    targets = set(re.findall(r"^\s*JSL\s+(\S+)", f.read(), re.M))
                ordinary = {"DisposeHandle", "GetFileInfoGS", "NewHandle", "sin", "free"}
                firmware = {"$E10000", "$E100A8"}
                expected, excluded = (firmware, ordinary) if hosted else (ordinary, firmware)
                check(expected <= targets and not targets.intersection(excluded),
                      mode + ": inferred dispatch follows hosting mode", sorted(targets))
                check("$E10220" in targets and "Explicit" not in targets,
                      mode + ": explicit inline dispatch preserved", sorted(targets))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
