; rt.s - Minimal C Runtime Library for cciigs/pciigs
;
; Provides runtime support functions called by the libcg code generator.
; Functions use the ~ prefix (ORCA private convention) and are called
; via JSL from compiled code. Operands are passed on the hardware stack.
;
; Full contract, with rationale and authority citations:
;   docs/design/RUNTIME_ABI.md
;
;=======================================================================
; CALLING CONVENTIONS -- TWO OF THEM, AND THEY ARE NOT INTERCHANGEABLE
;=======================================================================
;
; Every routine below carries an `ABI =>` line naming which one it uses.
; Before this notation existed, both were written `-> result(2)`, and that
; collision is a recorded documentation defect (ledger RT-05): ~CMP32
; leaves its word ON THE STACK while ~SCMP returns the identically-shaped
; word IN A and never touches the stack.  Reading ~SCMP's result off the
; stack yields $20FD where -1 is correct.
;
; ABI => A   REGISTER RETURN, CALLER CLEANS.
;            The routine returns its value in A (A = low word and X = high
;            word/bank for a 32-bit result), leaves every argument byte
;            where the caller put it, and returns with SP unchanged apart
;            from the RTL.  THE CALLER REMOVES THE ARGUMENTS.
;            Compiler side: PC_CUP, libs/libcg/src/gen.c:1554-1608, emitted
;            by cg_emit_call() (libs/libcg/src/ir.c:625-632).
;
; ABI => S   STACK RETURN, CALLEE CLEANS.
;            The routine writes its result over part of the argument area,
;            copies the 3-byte return address up over the bytes it drops,
;            adds that count to SP, and RTLs.  The result is then the top
;            of the stack.  THE CALLER REMOVES NOTHING.
;            Compiler side: a bare cg_emit_jsl() whose result is consumed
;            directly -- e.g. gen.c:1194 (JSL ~CMP32) then gen.c:1195 (PLA).
;
; Reading the numbers on an ABI line:
;   args N    bytes the caller pushed above the 3-byte return address, so
;             the lowest argument byte is at 4,S on entry.
;   SP +K     change in SP from just before the JSL to just after the RTL.
;             K = N - (result bytes left in the argument region).  K is
;             NEGATIVE for the widening conversions (~ITOF, ~LTOF, ~QTOF,
;             ~S2X, ~D2X), which consume a narrow argument and leave 10
;             bytes.  For every => A routine K is 0.
;   K is countable from the source: the callee-cleans epilogue is always
;   `LDA 3,S / STA (3+K),S` + `LDA 1,S / STA (1+K),S` then K/2 PLAs, or
;   `TSC / CLC / ADC #K / TCS`.  ~CMP32 is the canonical instance.
;
;=======================================================================
; MACHINE STATE
;=======================================================================
;
; Required on entry, and true on return, for every routine:
;   E=0 (native), M=0 and X=0 (16-bit A, X and Y).  Routines that narrow
;   to 8 bits for byte work always restore 16-bit before the RTL.
;
; Direct page: UNCONSTRAINED and PRESERVED.  Routines that need DP-relative
;   addressing save the caller's D, repoint it at their own storage, and
;   restore it (PHD / LDA #_x / TCD / ... / PLD -- see ~BLKMOV).  A compiled
;   caller's frame pointer, set by TSC/TCD in the PC_ENT prologue
;   (libs/libcg/src/gen.c:238-249), therefore survives every call here.
;   Twelve routines violated this by dereferencing a DP-truncated pointer;
;   all twelve were converted on 2026-08-29 (ledger RT-02) and rt.s now
;   assembles with zero such operands.  asmiigs rejects a new one (ASM-02).
;
; Flags: NOTHING IS GUARANTEED.  In particular the comparators leave C and
;   V UNDEFINED -- see the note on ~CMP32.  Ledger CG-01.
;
; X and Y: freely clobbered (X additionally carries the high word of a
;   32-bit => A result).
;
; DBR: never set by this file and never set by crt0.s.
;
;=======================================================================
; BANK-0 RESIDENCY -- AN UNENFORCED REQUIREMENT (ledger RT-04)
;=======================================================================
;
; These segments must link into bank $00, and DBR must be $00 on entry.
; Nothing checks either.  Four independent dependencies:
;   (a) all private scratch is addressed absolutely, DBR-relative
;       (`STA _work` assembles to 8D 38 00);
;   (b) `LDA #_x / TCD` puts DP at the label's LOW 16 BITS in bank $00,
;       because the direct page always lives in bank $00;
;   (c) FIXED (ledger LOOPA-01): every SANE operand pointer was pushed with
;       `PEA $0000` as its bank, so float computed 0 in any program GS/OS
;       loaded outside bank $00; the bank word is now $00:DBR, the bank the
;       routine staged its operands in (see rt_sane.s);
;   (d) FIXED (GSnux R0 (6)): ~CALLIND's `JML [_ptr]` was JML [abs], which
;       always read its 3-byte target from bank $00; it now tail-transfers
;       through an RTL frame and is bank-clean.
; By contrast the GS/OS parameter blocks use relocatable `DC I4` long
; addresses and are bank-clean.  crt0.s executes no PHK/PLB.
;
;=======================================================================
; REENTRANCY
;=======================================================================
;
; Integer arithmetic/shifts (16/32/64-bit), ~BLKMOV, ~CALLIND, and the C
; heap/memory/string helpers in rt_core1.s/rt_core2.s (~malloc/~malloc32/~free,
; ~strlen/~strcmp/~strcpy/~memcpy/~memset/~memcpy32/~memset32, ~MOVELEFT/
; ~MOVERIGHT/~FILLCHAR, strncpy/c2pstr/p2cstr) use stack-framed bank-$00 Direct
; Page scratch and are bank-independent (DBR != $00 safe) and IRQ-reentrant.
; Remaining Pascal I/O, set, string-return (~COPY/~RETBUF), and SANE float
; helpers still use static storage and are NOT reentrant.  Previously:
; NO routine here is reentrant or interrupt-safe.  All working storage is
; static and statically allocated inside each segment, so an interrupt
; handler that itself performs floating point corrupts an in-flight ~FADD.
; ~COPY and ~RETBUF hand back the address of a static buffer and therefore
; alias across nested calls.
;
; Assemble with: asmiigs rt.s -o rt.omf

; The source is split three ways (see rt_core1.s); this file assembles them in
; the original order, so rt.omf is byte-identical to the single-file build:
        COPY rt_core1.s
        COPY rt_sane.s
        COPY rt_core2.s

        END
