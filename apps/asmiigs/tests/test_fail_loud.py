#!/usr/bin/env python3
"""Things asmiigs used to accept silently.  Ledger ASM-10 through ASM-27 (plus ASM-22/23).

Fifteen defects with one shape: the assembler detected a problem, had no
implementation for something, or classified a symbol wrongly, and carried on
with exit 0.

  ASM-10  `100/0` and `100%0` returned the NUMERATOR.  The three guards in
          `parse_factor()` called `set_error()`, whose string nothing reads, and
          left `left` unmodified -- so `LDA #100/0` assembled to `A9 64 00`.
  ASM-11  `macro_expand()` refuses past 64 levels and returns -1; both call sites
          discarded it.  A self-recursive macro assembled to 199 bytes with rc=0.
          An unterminated `MACRO` at EOF was accepted too.
  ASM-12  `report_error()` in the directive layer was `{ (void)gen; (void)msg; }`.
          Everything routed through it -- `WITH` with no operand, unmatched
          `ENDWITH`, WITH-nesting overflow -- produced no output at all.
  ASM-13  Six directives were named and/or whitelisted with no dispatch: `CSTR`,
          `STRL`, `EVEN`, `ODD`, `ADDR`, `DBYTE`.  They emitted nothing, so a
          label after them sat at the wrong address.
  ASM-14  `HEX` stopped at the first non-pair and reported success: `HEX ABC`
          gave `ab`, and `HEX 01,02,03` -- standard Merlin syntax -- gave `01`.
  ASM-15  `DB` branched on the first character, so `DB "AB",$0D,$0A` emitted only
          the string and `DB $01,"CD"` folded the string to one character.
  ASM-16  `DS -1` (which arrives as 0xFFFFFFFF) reserved nothing, silently, so
          every label after it was at the wrong address.
  ASM-17  Strings truncated at 256 bytes and unterminated literals were accepted,
          both returning success.
  ASM-18  An anonymous `SCOPE` used a file-static counter that was never reset, so
          every settle walk minted new symbols and the fixpoint was unreachable
          by construction -- a five-line file burned 64 passes.
  ASM-19  Non-convergence warned that the output "should NOT be trusted as
          byte-exact" and shipped it with rc=0; it also fired on any source with a
          hard error, training the reader to filter the real message.
  ASM-20  A discontiguous `ORG` inside a segment was refused under `--format bin`
          and accepted under OMF, where it misplaces every later relocation.
  ASM-21  `*` in a directive operand was the PHYSICAL pc, so `DW l1,*` inside a
          PHASE block emitted one logical address and one physical one.
  ASM-25  A user macro did NOT override a same-named directive, so the ORCA
          stack-frame template (`RoutinePtr LONG` -> `&lab equ DummyPC`) defined
          a relocatable code label instead of a direct-page offset, and
          `lda [RoutinePtr],y` dereferenced a truncated pointer.
  ASM-26  `SET`/`SETA`/`LCLA` symbols were defined with flags 0, so the
          evaluator derived `is_relocatable` for every macro counter.
  ASM-27  Macro arguments split on a comma inside a quoted string, so
          `STR 'v1.0, Media Control'` arrived as an unterminated literal.
  ASM-22  Corrected against ORCA/M FSntx.asm, SOPND/LB3--LB6: immediate
          selectors choose the shift while LONGA/LONGI choose the width.
          The former expected zero-extension of one byte was incorrect.
  ASM-23  `LDA ($10,S)` -- a mode the 65816 does not have -- silently encoded
          as `LDA ($10,S),Y` (`B3 10`).
  ASM-24  The directive hash inserted at the bucket head, so for a name with
          two rows the LAST won.  `ENDF` therefore reached DIR_ENDF, whose
          handler bumps the PC by one byte for an RTS it never emits, in both
          passes -- skewing every later symbol and relocation by +1.

The byte-level cases assert the EMITTED BYTES, not just a zero exit: "accepted"
was never the problem, "accepted and emitted the wrong thing" was.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


Q = chr(34)          # the shell/heredoc tooling used on this repo mangles quotes
SQ = chr(39)
HEAD = "        LONGA ON\nt       START\n"
TAIL = "        END\n"
REC = "R       RECORD 0\nf1      DS 2\n        ENDR\n"
DIV_DATA = "        DC I2" + SQ + "100/0" + SQ + "\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    args = ap.parse_args()
    if not Path(args.asmiigs).exists():
        print("SKIP: asmiigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="asmfl_"))
    seq = [0]

    def asm(src: str, fmt_bin: bool = False, env: dict | None = None):
        seq[0] += 1
        stem = "t%d" % seq[0]
        (tmp / (stem + ".s")).write_text(src)
        out = tmp / (stem + (".bin" if fmt_bin else ".omf"))
        if out.exists():
            out.unlink()
        cmd = [args.asmiigs, stem + ".s", "-o", out.name]
        if fmt_bin:
            cmd += ["--format", "bin"]
        run_env = dict(os.environ)
        if env:
            run_env.update(env)
        r = subprocess.run(cmd, capture_output=True, text=True, cwd=tmp, env=run_env)
        return r, (out.read_bytes() if out.exists() else None)

    print("ASM-10: division and modulus by zero are errors")
    for expr in ("#100/0", "#100%0"):
        r, data = asm(HEAD + "        LDA " + expr + "\n        RTL\n" + TAIL)
        check("LDA " + expr + " exits non-zero", r.returncode != 0,
              "rc=%d" % r.returncode)
        check("  ...and writes no object", data is None)
    r, _ = asm(HEAD + DIV_DATA + TAIL)
    check("a data operand dividing by zero is an error", r.returncode != 0,
          "rc=%d" % r.returncode)
    r, data = asm(HEAD + "        LDA #100/4\n        RTL\n" + TAIL, fmt_bin=True)
    check("a legitimate division still assembles",
          r.returncode == 0 and data is not None, "rc=%d" % r.returncode)

    print("\nASM-11: runaway and unterminated macros are errors")
    r, data = asm("        LONGA ON\nloop    MACRO\n        LDA   #1\n"
                  "        loop\n        MEND\nt       START\n"
                  "        loop\n        RTS\n" + TAIL)
    check("a self-recursive macro is refused", r.returncode != 0,
          "rc=%d" % r.returncode)
    check("  ...and says why", "nesting" in (r.stdout + r.stderr).lower(),
          (r.stdout + r.stderr).strip().splitlines()[:1])
    r, _ = asm("        LONGA ON\nm1      MACRO\n        LDA #1\nt       START\n"
               "        RTS\n" + TAIL)
    check("an unterminated MACRO at EOF is refused", r.returncode != 0,
          "rc=%d" % r.returncode)
    r, data = asm("        LONGA ON\nm2      MACRO\n        LDA #1\n        MEND\n"
                  "t       START\n        m2\n        RTS\n" + TAIL, fmt_bin=True)
    check("a well-formed macro still expands",
          r.returncode == 0 and data is not None, "rc=%d" % r.returncode)

    print("\nASM-12: the directive layer's diagnostics reach the exit code")
    cases = (
        ("WITH with no operand", REC + HEAD + "        WITH\n        RTL\n" + TAIL),
        ("ENDWITH without WITH", HEAD + "        ENDWITH\n        RTL\n" + TAIL),
        ("WITH nesting overflow",
         REC + HEAD + "        WITH R\n" * 10 + "        RTL\n" + TAIL),
    )
    for name, src in cases:
        r, data = asm(src)
        check(name + " is reported and fails",
              r.returncode != 0 and data is None, "rc=%d" % r.returncode)

    print("\nASM-13: the six directives emit the bytes they promise")
    r, data = asm(HEAD + "c       CSTR " + Q + "Hi" + Q + "\n"
                       + "l       STRL " + Q + "Hi" + Q + "\n"
                       + "        DW c\n        DW l\n" + TAIL, fmt_bin=True)
    check("CSTR + STRL emit content and place their labels",
          data == bytes.fromhex("48690002000000486900000300"),
          data.hex() if data else "no output")
    r, data = asm(HEAD + "a       ASCIIZ " + Q + "Hi" + Q + "\n" + TAIL, fmt_bin=True)
    check("the ASCIIZ alias works", data == bytes.fromhex("486900"),
          data.hex() if data else "no output")
    r, data = asm(HEAD + "        DB $01\n        EVEN\nlbl     DB $02\n"
                         "        ADDR $12345678\n        DBYTE $1234\n"
                         "        DW lbl\n" + TAIL, fmt_bin=True)
    check("EVEN pads, ADDR is little-endian, DBYTE is big-endian",
          data == bytes.fromhex("0100027856341212340200"),
          data.hex() if data else "no output")

    print("\nASM-14: HEX reports truncation instead of performing it")
    r, _ = asm(HEAD + "        HEX 010203G4FF\n" + TAIL)
    check("a stray character is an error", r.returncode != 0, "rc=%d" % r.returncode)
    r, _ = asm(HEAD + "        HEX ABC\n" + TAIL)
    check("an odd digit count is an error", r.returncode != 0, "rc=%d" % r.returncode)
    r, data = asm(HEAD + "        HEX 01,02,03\n" + TAIL, fmt_bin=True)
    check("comma-separated HEX is accepted (Merlin syntax)",
          data == bytes.fromhex("010203"), data.hex() if data else "no output")

    print("\nASM-15: DB takes a LIST whose items may be strings or expressions")
    r, data = asm(HEAD
                  + "a       DB " + Q + "AB" + Q + ",$0D,$0A\n"
                  + "b       DB $01," + Q + "CD" + Q + "\n" + TAIL, fmt_bin=True)
    check("mixed string/expression operands emit every item",
          data == bytes.fromhex("41420d0a014344"),
          data.hex() if data else "no output")

    print("\nASM-16: DS with a negative count is an error, not a no-op")
    r, _ = asm(HEAD + "        DS 4,$AA\n        DS -1\n        DB $FF\n" + TAIL)
    check("`DS -1` is refused", r.returncode != 0, "rc=%d" % r.returncode)
    r, data = asm(HEAD + "        DS 4,$AA\n        DB $FF\n" + TAIL, fmt_bin=True)
    check("a valid DS still reserves", data == bytes.fromhex("aaaaaaaaff"),
          data.hex() if data else "no output")

    print("\nASM-17: over-long and unterminated literals are errors")
    long300 = "x" * 300
    r, _ = asm(HEAD + "        DB " + Q + long300 + Q + "\n" + TAIL)
    check("a 300-character DB string is refused", r.returncode != 0,
          "rc=%d" % r.returncode)
    r, _ = asm(HEAD + "        DB " + Q + "abc\n" + TAIL)
    check("an unterminated literal is refused", r.returncode != 0,
          "rc=%d" % r.returncode)
    r, _ = asm(HEAD + "        PSTR " + Q + long300 + Q + "\n" + TAIL)
    check("an over-long PSTR is refused", r.returncode != 0, "rc=%d" % r.returncode)
    r, _ = asm("        string pascal\n" + HEAD
               + "        dc.b " + SQ + long300 + SQ + "\n" + TAIL)
    check("an over-long Pascal dc.b is refused", r.returncode != 0,
          "rc=%d" % r.returncode)
    r, data = asm(HEAD + "        DB " + Q + "abc" + Q + "\n" + TAIL, fmt_bin=True)
    check("a well-formed string still assembles", data == b"abc",
          data.hex() if data else "no output")

    print("\nASM-18: an anonymous SCOPE does not prevent convergence")
    r, data = asm("        ORG $2000\n        SCOPE\n        DB $01\n"
                  "        ENDSCOPE\n" + TAIL, fmt_bin=True)
    check("an anonymous SCOPE assembles", r.returncode == 0 and data == b"\x01",
          data.hex() if data else "no output")
    check("  ...without the non-convergence banner",
          "settle passes" not in (r.stdout + r.stderr),
          [l for l in (r.stdout + r.stderr).splitlines() if "settle" in l][:1])

    print("\nASM-19: non-convergence fails, and does not fire on a failed assembly")
    r, _ = asm("        ORG $2000\n        NOSUCHTHING\n" + TAIL)
    check("a hard error exits non-zero", r.returncode != 0, "rc=%d" % r.returncode)
    check("  ...and does NOT print the settle banner",
          "settle passes" not in (r.stdout + r.stderr),
          [l for l in (r.stdout + r.stderr).splitlines() if "settle" in l][:1])
    # Non-convergence is hard to provoke on demand -- the ledger's own reproducer
    # (ASM-18) converges now -- so a documented test hook forces the branch.
    r, data = asm("        ORG $2000\n        DB $01\n" + TAIL, fmt_bin=True,
                  env={"ASM_SETTLE_FORCE_NONCONVERGENCE": "1"})
    check("forced non-convergence exits non-zero", r.returncode != 0,
          "rc=%d" % r.returncode)
    check("  ...and writes no output", data is None)
    r, data = asm("        ORG $2000\n        DB $01\n" + TAIL, fmt_bin=True,
                  env={"ASM_SETTLE_FORCE_NONCONVERGENCE": "1",
                       "ASM_SETTLE_NONCONVERGENCE": "warn"})
    check("the documented opt-out downgrades it to a warning",
          r.returncode == 0 and data == b"\x01",
          "rc=%d" % r.returncode)

    print("\nASM-20: a discontiguous ORG inside a segment is refused in every format")
    disc = ("        LONGA ON\nseg1    START\n        DB $11\n        ORG $3000\n"
            "lbl     DB $22\n        DW lbl\n" + TAIL)
    r, data = asm(disc)
    check("--format omf refuses it", r.returncode != 0, "rc=%d" % r.returncode)
    check("  ...and says a gap is left", "leaves a gap" in (r.stdout + r.stderr),
          (r.stdout + r.stderr).strip().splitlines()[:1])
    r, data = asm(disc, fmt_bin=True)
    check("--format bin still refuses it", r.returncode != 0, "rc=%d" % r.returncode)
    r, data = asm("        LONGA ON\nseg1    START\n        ORG $3000\n"
                  "        DB $11\nlbl     DB $22\n        DW lbl\n" + TAIL)
    check("a leading ORG (the legal form) still assembles", r.returncode == 0,
          "rc=%d" % r.returncode)

    print("\nASM-21: `*` in a directive operand is the LOGICAL pc under PHASE")
    r, data = asm("        ORG $2000\n        PHASE $8000\nl1      NOP\n"
                  "        DW l1,*\n        DEPHASE\n" + TAIL, fmt_bin=True)
    check("DW l1,* emits two logical addresses",
          data == bytes.fromhex("ea00800180"),
          data.hex() if data else "no output")

    # ------------------------------------------------------------------
    # ASM-25 / ASM-26 / ASM-27 came out of the Apple GS/OS + ORCA corpus
    # (`asmiigs_gsos_corpus`), which needs two licensed trees this repo cannot
    # ship.  These reproduce all three from source that fits on a screen, so the
    # regressions are caught on a bare checkout too.
    # ------------------------------------------------------------------
    STACK_FRAME = (
        "        MACRO\n        DefineStack\nDummyPC SET 1\n        MEND\n"
        "        MACRO\n&lab    LONG\n&lab    equ DummyPC\n"
        "DummyPC SET DummyPC+4\n        MEND\n"
    )

    print("\nASM-25: a user macro overrides a same-named DIRECTIVE")
    r, data = asm(STACK_FRAME + "t       START\n        LONGA ON\n"
                  "        DefineStack\nCurPtr  LONG\nRoutinePtr LONG\n"
                  "        nop\n        dc i2" + SQ + "CurPtr" + SQ + "\n"
                  "        dc i2" + SQ + "RoutinePtr" + SQ + "\n"
                  "        dc i2" + SQ + "DummyPC" + SQ + "\n" + TAIL, fmt_bin=True)
    check("`name LONG` takes the macro, not the ORCA width directive",
          data == bytes.fromhex("ea010005000900"),
          data.hex() if data else "no output")
    r, data = asm(STACK_FRAME + "t       START\n        LONGA ON\n"
                  "        DefineStack\nCurPtr  LONG\nRoutinePtr LONG\n"
                  "        lda [RoutinePtr],y\n" + TAIL, fmt_bin=True)
    check("  ...so [RoutinePtr],y is a one-byte DP offset, not a code address",
          r.returncode == 0 and data == bytes.fromhex("b705"),
          data.hex() if data else (r.stdout + r.stderr).strip().splitlines()[:1])
    # ASM-188: whether a macro may replace a directive is the dialect's rule,
    # not a switch.  ORCA/M searches macros only for an unidentified op code
    # (ORCA/M 2.0 p. 334), so in an ORCA file its own DS stays the directive.
    r, data = asm("        MACRO\n&l      DS &n\n        dc i1" + SQ + "$99" + SQ + "\n"
                  "        MEND\n" + HEAD + "        DS 2\n" + TAIL, fmt_bin=True)
    check("ORCA file: a macro named DS does not replace the ORCA/M directive",
          r.returncode == 0 and data == bytes.fromhex("0000"),
          data.hex() if data else (r.stdout + r.stderr).strip().splitlines()[:1])
    # MPW IIGS lets the macro win (ASM-25, the 6.0.1 sources depend on it).
    r, data = asm("        MACRO\n&l      DS &n\n        dc.b $99\n        ENDM\n"
                  "t       PROC\n        DS 2\n        ENDP\n        END\n", fmt_bin=True)
    check("MPW file: the same macro replaces DS",
          r.returncode == 0 and data == bytes.fromhex("99"),
          data.hex() if data else (r.stdout + r.stderr).strip().splitlines()[:1])
    r2, data2 = asm("        MACRO\n&l      DS &n\n        dc.b $99\n        ENDM\n"
                    "t       PROC\n        DS 2\n        ENDP\n        END\n", fmt_bin=True,
                    env={"ROSETTA_NO_MACRO_OVERRIDE": "1"})
    check("  ...and the removed ROSETTA_NO_MACRO_OVERRIDE changes nothing",
          r2.returncode == 0 and data2 == data,
          data2.hex() if data2 else "rc=%d" % r2.returncode)
    # `IF` is reserved: conditional assembly decides which lines reach the
    # assembler at all, so a macro of that name must not capture it.
    r, data = asm("        MACRO\n        IF &c\n        dc i1" + SQ + "$99" + SQ + "\n"
                  "        MEND\n" + HEAD + "        dc i1" + SQ + "$11" + SQ + "\n"
                  "        IF 0\n        dc i1" + SQ + "$22" + SQ + "\n"
                  "        ENDIF\n" + TAIL, fmt_bin=True)
    check("a macro may NOT take over conditional assembly (IF)",
          r.returncode == 0 and data == bytes.fromhex("11"),
          data.hex() if data else "rc=%d" % r.returncode)

    print("\nASM-26: SET / SETA / LCLA symbols are ABSOLUTE, not relocatable")
    r, data = asm(HEAD + "foo     SET 5\n        lda [foo],y\n" + TAIL, fmt_bin=True)
    check("a SET symbol is a legal one-byte DP operand",
          r.returncode == 0 and data == bytes.fromhex("b705"),
          data.hex() if data else (r.stdout + r.stderr).strip().splitlines()[:1])
    r, data = asm(HEAD + "bar     SET 5\nfoo     equ bar\n        lda [foo],y\n" + TAIL,
                  fmt_bin=True)
    check("  ...and so is an EQU derived from one",
          r.returncode == 0 and data == bytes.fromhex("b705"),
          data.hex() if data else (r.stdout + r.stderr).strip().splitlines()[:1])
    r, data = asm(HEAD + "lbl     DS 4\n        lda [lbl],y\n" + TAIL, fmt_bin=True)
    check("  ...while a genuinely relocatable operand is still refused",
          r.returncode != 0, "rc=%d" % r.returncode)

    print("\nASM-27: a comma inside a quoted macro argument does not split it")
    r, data = asm("        MACRO\n        MY &s\n        DC.B &s\n        MEND\n"
                  + HEAD + "        MY " + SQ + "a,b" + SQ + "\n" + TAIL, fmt_bin=True)
    check("MY 'a,b' passes ONE argument",
          data == bytes.fromhex("612c62"), data.hex() if data else "no output")
    r, data = asm("        MACRO\n        MY2 &a,&b\n        DC.B &a\n        DC.B &b\n"
                  "        MEND\n" + HEAD + "        MY2 " + SQ + "x" + SQ + ","
                  + SQ + "y" + SQ + "\n" + TAIL, fmt_bin=True)
    check("  ...and two real arguments still split",
          data == bytes.fromhex("7879"), data.hex() if data else "no output")


    # ORCA/M 2.1 FSntx.asm lines 4674--4719: #< keeps CODE+1/CODE+2;
    # #> takes CODE+2/CODE+3. LONGA chooses one or two operand bytes.
    print("\nASM-22: ORCA immediate selectors retain the register width")
    for longa, want_lo, want_hi in (("ON", "a95634", "a93412"),
                                    ("OFF", "a956", "a934")):
        r, data = asm("        LONGA " + longa + "\nt       START\n"
                      "        lda #<$123456\n" + TAIL, fmt_bin=True)
        check("LONGA " + longa + ": lda #<$123456", data == bytes.fromhex(want_lo),
              data.hex() if data else "no output")
        r, data = asm("        LONGA " + longa + "\nt       START\n"
                      "        lda #>$123456\n" + TAIL, fmt_bin=True)
        check("  ...and its partner lda #>$123456 shifts eight bits",
              data == bytes.fromhex(want_hi), data.hex() if data else "no output")
    r, data = asm(HEAD + "        ldx #<$1234\n" + TAIL, fmt_bin=True)
    check("the X-width immediate takes it too", data == bytes.fromhex("a23412"),
          data.hex() if data else "no output")
    r, data = asm(HEAD + "        lda #$1234\n" + TAIL, fmt_bin=True)
    check("a plain immediate is untouched", data == bytes.fromhex("a93412"),
          data.hex() if data else "no output")
    # ORCA/MPW `PEA #<symbol` pushes the low WORD; that idiom must not change.
    r, data = asm(HEAD + "        pea #<$1234\n" + TAIL, fmt_bin=True)
    check("PEA #<expr still pushes the low WORD", data == bytes.fromhex("f43412"),
          data.hex() if data else "no output")

    print("\nASM-23: `(d,S)` has no encoding and is refused")
    r, data = asm(HEAD + "        lda ($10,S)\n" + TAIL, fmt_bin=True)
    check("lda ($10,S) is a located error",
          r.returncode != 0 and data is None, "rc=%d" % r.returncode)
    r, data = asm(HEAD + "        lda ($10,S),Y\n" + TAIL, fmt_bin=True)
    check("  ...while lda ($10,S),Y still encodes B3", data == bytes.fromhex("b310"),
          data.hex() if data else "no output")
    r, data = asm(HEAD + "        lda $10,S\n" + TAIL, fmt_bin=True)
    check("  ...and stack-relative lda $10,S still encodes A3",
          data == bytes.fromhex("a310"), data.hex() if data else "no output")


    print("\nASM-24: the FIRST directive-table row wins, not the last")
    # `ENDF` has two rows: {"ENDF", DIR_ENDP} (row 45) and {"ENDF", DIR_ENDF}
    # (row 525).  Bucket-head insertion made the second win, and DIR_ENDF's
    # handler advances the PC by one byte for an implicit RTS it never emits --
    # in BOTH passes -- so every symbol and relocation after an `endf` was
    # permanently +1 against the emitted image.
    base = "        ORG $2000\nt       START\n        nop\n"
    tail = "        dc i2" + SQ + "*" + SQ + "\n" + TAIL
    r, want = asm(base + tail, fmt_bin=True)
    check("a segment with no terminator is the baseline",
          want == bytes.fromhex("ea0100"), want.hex() if want else "no output")
    for spelling in ("endf", ".endf", "endfunc", "endp"):
        r, data = asm(base + "        " + spelling + "\n" + tail, fmt_bin=True)
        check("`" + spelling + "` does not skew the PC", data == want,
              data.hex() if data else "no output")


    # Ledger ASM-189.  RECORD/ENDR follow MPW IIGS, the only original assembler
    # that has them (ORCA/M 2.0 and the APW Assembler Reference have none):
    # an operandless RECORD is a data module -- storage -- and a template always
    # has an operand (MPW 3.0 Assembler Reference pp. 64, 76).
    print("\nASM-189: RECORD follows MPW; ORCA/APW have none")
    mpw_data = ("        longa on\nGlob    record\nflag    dc.w $4742\n        endr\n"
                "main    proc\n        with Glob\n        lda flag\n        rtl\n        endp\n")
    # OMF, not --format bin: a data module and a code module are two segments.
    r, data = asm(mpw_data)
    check("an operandless RECORD emits its storage (MPW data module)",
          r.returncode == 0 and data is not None and bytes.fromhex("4247") in data,
          "rc=%d %s" % (r.returncode, data.hex() if data else "no output"))
    for val in ("0", "1"):
        r2, data2 = asm(mpw_data, env={"ROSETTA_MPW_RECORDS": val})
        check("  ...and the removed ROSETTA_MPW_RECORDS=" + val + " changes nothing",
              data2 == data, data2.hex() if data2 else "no output")
    r, data = asm("        longa on\nGlob    record\nflag    ds.w 1\n        lda #1\n"
                  "        endr\nmain    proc\n        rtl\n        endp\n", fmt_bin=True)
    check("an instruction inside a RECORD is an error (records hold only directives)",
          r.returncode != 0 and "inside RECORD" in (r.stdout + r.stderr),
          "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:200]))
    # The file's dialect is the ASM-178 per-file vote, which counts RECORD and
    # ENDR as MPW words: a file reads as ORCA only when its ORCA words are at
    # least four times its MPW words (8 to 2 here); a closer vote is undecided
    # and the main input then defaults to MPW IIGS.
    orca_head = "        keep t\n" + "".join("x%d      gequ %d\n" % (k, k) for k in range(6))
    r, data = asm(orca_head + "t       start\n        rtl\n        end\n"
                  "Glob    record\nflag    ds 2\n        endr\n", fmt_bin=True)
    check("RECORD in an ORCA-dialect file is an error (ORCA/M and APW have no RECORD)",
          r.returncode != 0 and "not an ORCA/M or APW directive" in (r.stdout + r.stderr),
          "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:200]))


    # Ledger ASM-191.  AIF/AGO outside a macro.  ORCA/M 2.0 Assembler Reference
    # pp. 343, 347-348 and the APW Assembler Reference pp. 6-20/6-21: the
    # target is a sequence symbol searched forward to the end of the source
    # file, then backward, never in a COPY or APPEND file; not found is
    # "Sequence Symbol Not Found".  MPW has no AIF/AGO, and outside a macro its
    # GOTO jumps only forward (MPW 3.0 Assembler Reference p. 176).  Every
    # open-code AIF but `C:` used to be ignored, so both arms assembled.
    print("\nASM-191: open-code AIF/AGO per dialect")
    ohead = "Main     start\n"
    oend = "         end\n"
    out = lambda r: (r.stdout + r.stderr).strip()[:200]
    for cond, want in (("1=1", "02"), ("1=2", "0102")):
        r, data = asm(ohead + "         aif   " + cond + ",.ok\n         dc    i1" + SQ + "1" + SQ +
                      "\n.ok\n         dc    i1" + SQ + "2" + SQ + "\n" + oend, fmt_bin=True)
        check("ORCA `aif " + cond + ",.ok` branches only when nonzero",
              r.returncode == 0 and data == bytes.fromhex(want),
              "rc=%d %s" % (r.returncode, data.hex() if data else out(r)))
    r, data = asm(ohead + "         aif   1,.nowhere\n         dc    i1" + SQ + "1" + SQ + "\n" + oend,
                  fmt_bin=True)
    check("an AIF whose sequence symbol is in no line of the file is a located error",
          r.returncode != 0 and data is None and "Sequence Symbol Not Found" in out(r)
          and ".s:2:" in out(r), "rc=%d %s" % (r.returncode, out(r)))
    (tmp / "inc191.s").write_text("         aif   1,.out\n         dc    i1" + SQ + "9" + SQ + "\n")
    r, data = asm(ohead + "         copy  inc191.s\n.out\n         dc    i1" + SQ + "8" + SQ + "\n" + oend,
                  fmt_bin=True)
    check("the search does not leave a COPY file for its includer",
          r.returncode != 0 and "inc191.s:1:" in out(r) and "Sequence Symbol Not Found" in out(r),
          "rc=%d %s" % (r.returncode, out(r)))
    r, data = asm(ohead + "         ago   nowhere\n" + oend, fmt_bin=True)
    check("an open-code AGO operand that is not a sequence symbol is an error",
          r.returncode != 0 and "not a sequence symbol" in out(r), "rc=%d %s" % (r.returncode, out(r)))
    r, data = asm(ohead + ".l\n         ago   .l\n" + oend, fmt_bin=True)
    check("an open-code loop that never ends stops with an error (tool limit)",
          r.returncode != 0 and "backward branches" in out(r), "rc=%d %s" % (r.returncode, out(r)))
    for d in ("aif   1,.ok", "ago   .ok"):
        r, data = asm("         proc\n         " + d + "\n         dc.b 1\n.ok\n         dc.b 2\n"
                      "         endp\n         end\n", fmt_bin=True)
        check("`" + d.split()[0] + "` in an MPW file is a located error (MPW has none)",
              r.returncode != 0 and data is None and "not an MPW IIGS directive" in out(r)
              and ".s:2:" in out(r), "rc=%d %s" % (r.returncode, out(r)))
    r, data = asm("         proc\n.top\n         dc.b 1\n         IF 1=1 GOTO .top\n"
                  "         endp\n         end\n", fmt_bin=True)
    check("a backward MPW GOTO outside a macro is an error at the GOTO",
          r.returncode != 0 and data is None and ".s:4:" in out(r) and "only forward" in out(r),
          "rc=%d %s" % (r.returncode, out(r)))

    # Ledger ASM-192.  Four rules the originals state, with the switches that
    # chose another reading removed: no escapes in a character constant
    # (ORCA/M 2.0 p. 315; AsmIIGS on Apple's Installer); a second EQU of a
    # different value keeps the first (ORCA/M 2.0 p. 472, CPW p. E-2, MPW 3.0
    # p. 68); `_name` ends an @ scope (MPW 3.0 p. 17); a RECORD label is the
    # offset where it stands, settled on every pass (MPW 3.0 p. 76).
    print("\nASM-192: cited rules, no switches")
    mh = "        machine 65816\n        longa on\n        longi on\n"
    gone = ("ROSETTA_CHAR_ESCAPES", "ROSETTA_EQU_REDEF", "ROSETTA_UNDERSCORE_ENDS_SCOPE",
            "ROSETTA_RECORD_LABEL_SETTLE")
    cases192 = (
        ("a backslash in a character constant is the character itself",
         mh + "main    proc\n        lda #'\\n'\n        dc.b '\\t\\\\'\n        rtl\n        endp\n",
         "a96e5c5c745c5c6b"),
        ("a RECORD label after a forward ORG has its final offset",
         mh + "T       record 0\na       ds.w 1\n        org fw\nmark\n        endr\nmain    proc\n"
              "        lda #T.mark\nfw      equ 6\n        rtl\n        endp\n",
         "a906006b"),
    )
    for name, text, want in cases192:
        r, data = asm(text, fmt_bin=True)
        check(name, r.returncode == 0 and data == bytes.fromhex(want),
              "rc=%d %s" % (r.returncode, data.hex() if data else out(r)))
        for v in ("0", "1"):
            r2, data2 = asm(text, fmt_bin=True, env={k: v for k in gone})
            check("  ...and every removed switch =%s changes nothing" % v, data2 == data,
                  "%s vs %s" % (data2.hex() if data2 else out(r2), data.hex() if data else None))
    # Ledger ASM-194: in an MPW file a second EQU of another value is a
    # located error (MPW 3.0 pp. 16, 68); the first value is the one kept.
    # ASM-192 had pinned the kept value with exit 0.
    t194 = mh + "main    proc\nv       equ 1\n        lda #v\nv       equ 2\n        lda #v\n        rtl\n        endp\n"
    r, data = asm(t194, fmt_bin=True)
    check("a second EQU of another value is a located error (ASM-194)",
          r.returncode != 0 and data is None and ".s:7: error: EQU 'v' is already defined" in out(r)
          and "MPW 3.0 pp. 16, 68" in out(r), "rc=%d %s" % (r.returncode, out(r)))
    for v in ("0", "1"):
        r2, data2 = asm(t194, fmt_bin=True, env={k: v for k in gone})
        check("  ...and every removed switch =%s changes nothing" % v,
              r2.returncode == r.returncode and data2 == data, "rc=%d %s" % (r2.returncode, out(r2)))


    print()
    if failures:
        print("FAIL: asmiigs_fail_loud - %d assertion(s): %s" % (len(failures), failures))
        return 1
    print("PASS: asmiigs_fail_loud - detected problems reach the exit code")
    return 0


if __name__ == "__main__":
    sys.exit(main())
