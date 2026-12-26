; rt_sane.s - the SANE float layer of rt.s (IEEE 754 through the FP816 tool set):
;   the arithmetic, compare and conversion routines, the storage conversions,
;   ~Round/~Cround and the six transcendentals.  rt_fixed.s supplies the same
;   25 routines in 16.16 fixed point.  Assembled only by rt.s, between
;   rt_core1.s and rt_core2.s; see rt_core1.s.

;***********************************************************************
;*                                                                     *
;*  FLOATING-POINT OPERATIONS (SANE IEEE 754)                          *
;*  All float values are SANE Extended (10 bytes, 80-bit).             *
;*  Binary ops: stack (a b -- result)                                  *
;*  Unary ops:  stack (a -- result)                                    *
;*  SANE FP816 tool dispatch via LDX #$090A; JSL $E10000              *
;*                                                                     *
;***********************************************************************

;=======================================================================
; SANE OPERAND POINTERS -- THE BANK IS THE DATA BANK (ledger LOOPA-01)
;
; Each routine stages its operands in private scratch with absolute
; `STA _dst` -- DBR-relative -- and hands FP816/ELEMS816 4-byte pointers to
; that scratch: the low word from `PER _x`, the high word `$00bb`.  The bank
; byte bb MUST be the bank those STAs wrote, i.e. DBR, which crt0 sets to the
; program bank with PHK/PLB.
;
; It was `PEA $0000` -- bank $00 -- at all 41 pointer sites.  That is
; correct only for a program that lives in bank $00, which the GS/OS loader
; never promises: the closed-loop audit (A06) found a program loaded in bank
; $04, where SANE read and wrote $00:_dst while the routine read $04:_dst
; back, so every float result was 0 with SANE reporting success.  The
; value harness could not see it because it loaded at $00/2000 behind a
; wrapper that left DBR = 0; its `_bank04` cases now run the shipped crt0
; at $04/2000 under the GS/OS launch convention (sim_runner --gsos).
;
; The bank word is computed from DBR (PHB / PHB / PLA / AND #$00FF), not
; taken from a `^_x` relocation, so the pointer names exactly the bytes the
; STAs wrote whatever DBR holds.  A is free at every site: the operands are
; already staged, and SANE returns its error code in A.  The argument
; layout and the routine ABIs are unchanged.
;=======================================================================

;=======================================================================
; FLOAT ADD   a + b
; Stack on entry: ret(3) b(10) a(10)
; SANE FOADD: _dst := _dst + _src
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (SANE Extended)
;=======================================================================
~FADD   START
; Copy b (source, S+4) to _src
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
        LDA 12,S
        STA _src+8
; Copy a (destination, S+14) to _dst
        LDA 14,S
        STA _dst
        LDA 16,S
        STA _dst+2
        LDA 18,S
        STA _dst+4
        LDA 20,S
        STA _dst+6
        LDA 22,S
        STA _dst+8
; SANE FP816: push SrcAddr, DstAddr, OPWORD
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $0000               ; FOADD Extended
        LDX #$090A
        JSL $E10000
; Copy result back to stack (overwrite a at S+14)
        LDA _dst
        STA 14,S
        LDA _dst+2
        STA 16,S
        LDA _dst+4
        STA 18,S
        LDA _dst+6
        STA 20,S
        LDA _dst+8
        STA 22,S
; Remove b (10 bytes): shift return address up by 10
        SEP #$20
        LDA 3,S
        STA 13,S
        REP #$20
        LDA 1,S
        STA 11,S
        TSC
        CLC
        ADC #10
        TCS
        RTL
_dst    DS  10
_src    DS  10
        ENDP

;=======================================================================
; FLOAT SUBTRACT   a - b
; Stack on entry: ret(3) b(10) a(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (SANE Extended)
;=======================================================================
~FSUB   START
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
        LDA 12,S
        STA _src+8
        LDA 14,S
        STA _dst
        LDA 16,S
        STA _dst+2
        LDA 18,S
        STA _dst+4
        LDA 20,S
        STA _dst+6
        LDA 22,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $0002               ; FOSUB Extended
        LDX #$090A
        JSL $E10000
        LDA _dst
        STA 14,S
        LDA _dst+2
        STA 16,S
        LDA _dst+4
        STA 18,S
        LDA _dst+6
        STA 20,S
        LDA _dst+8
        STA 22,S
        SEP #$20
        LDA 3,S
        STA 13,S
        REP #$20
        LDA 1,S
        STA 11,S
        TSC
        CLC
        ADC #10
        TCS
        RTL
_dst    DS  10
_src    DS  10
        ENDP

;=======================================================================
; FLOAT MULTIPLY   a * b
; Stack on entry: ret(3) b(10) a(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (SANE Extended)
;=======================================================================
~FMUL   START
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
        LDA 12,S
        STA _src+8
        LDA 14,S
        STA _dst
        LDA 16,S
        STA _dst+2
        LDA 18,S
        STA _dst+4
        LDA 20,S
        STA _dst+6
        LDA 22,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $0004               ; FOMUL Extended
        LDX #$090A
        JSL $E10000
        LDA _dst
        STA 14,S
        LDA _dst+2
        STA 16,S
        LDA _dst+4
        STA 18,S
        LDA _dst+6
        STA 20,S
        LDA _dst+8
        STA 22,S
        SEP #$20
        LDA 3,S
        STA 13,S
        REP #$20
        LDA 1,S
        STA 11,S
        TSC
        CLC
        ADC #10
        TCS
        RTL
_dst    DS  10
_src    DS  10
        ENDP

;=======================================================================
; FLOAT DIVIDE   a / b
; Stack on entry: ret(3) b(10) a(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (SANE Extended)
;=======================================================================
~FDIV   START
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
        LDA 12,S
        STA _src+8
        LDA 14,S
        STA _dst
        LDA 16,S
        STA _dst+2
        LDA 18,S
        STA _dst+4
        LDA 20,S
        STA _dst+6
        LDA 22,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $0006               ; FODIV Extended
        LDX #$090A
        JSL $E10000
        LDA _dst
        STA 14,S
        LDA _dst+2
        STA 16,S
        LDA _dst+4
        STA 18,S
        LDA _dst+6
        STA 20,S
        LDA _dst+8
        STA 22,S
        SEP #$20
        LDA 3,S
        STA 13,S
        REP #$20
        LDA 1,S
        STA 11,S
        TSC
        CLC
        ADC #10
        TCS
        RTL
_dst    DS  10
_src    DS  10
        ENDP
;=======================================================================
; FLOAT NEGATE   -a
; Stack on entry: ret(3) a(10)
; Flip sign bit (bit 15 of sign/exponent word at S+12)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
;=======================================================================
~FNEG   START
        LDA 12,S
        EOR #$8000
        STA 12,S
        RTL
        ENDP

;=======================================================================
; FLOAT ABSOLUTE VALUE   |a|
; Stack on entry: ret(3) a(10)
; Clear sign bit (bit 15 of sign/exponent word at S+12)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
;=======================================================================
~FABS   START
        LDA 12,S
        AND #$7FFF
        STA 12,S
        RTL
        ENDP

;=======================================================================
; FLOAT COMPARE   a <=> b
; Stack on entry: ret(3) b(10) a(10)
; Returns -1 (a<b), 0 (a==b), or +1 (a>b) as 16-bit signed word.
; Uses SANE FOSUB to compute a-b, then checks sign of result.
; ABI => S   args 20 · SP +18 · callee cleans; caller removes nothing
;            result: 2 bytes on stack, -1/0/+1
; NOTE  flags at RTL: only N/Z, and only after the caller's PLA, are
;       meaningful.  C and V are UNDEFINED -- V survives from the internal
;       high-word SEC/SBC on one path and from the caller on the others.
;       gen.c:1226-1262 applies a V-gated EOR #$8000 to this result; that is
;       ledger CG-01.
;=======================================================================
~FCMP   START
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
        LDA 12,S
        STA _src+8
        LDA 14,S
        STA _dst
        LDA 16,S
        STA _dst+2
        LDA 18,S
        STA _dst+4
        LDA 20,S
        STA _dst+6
        LDA 22,S
        STA _dst+8
; SANE FOSUB: _dst := a - b
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $0002               ; FOSUB Extended
        LDX #$090A
        JSL $E10000
; Check magnitude before sign: both +0.0 and -0.0 compare equal.
        LDA _dst+8              ; sign/exponent word
        AND #$7FFF
        ORA _dst
        ORA _dst+2
        ORA _dst+4
        ORA _dst+6
        BEQ _equal
        LDA _dst+8
        BMI _less               ; nonzero negative result -> a < b
        LDA #1                  ; a > b
        BRA _store
_less   LDA #$FFFF              ; a < b (-1)
        BRA _store
_equal  LDA #0
_store
; Store result at S+22, shift ret up by 18, adjust SP
        STA 22,S
        SEP #$20
        LDA 3,S
        STA 21,S
        REP #$20
        LDA 1,S
        STA 19,S
        TSC
        CLC
        ADC #18
        TCS
        RTL
_dst    DS  10
_src    DS  10
        ENDP
;=======================================================================
; INTEGER TO FLOAT   int(2) -> extended(10)
; Stack grows by 8 bytes. Uses SANE FOZ2X + Integer format.
; ABI => S   args 2 · SP -8 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 8)
;=======================================================================
~ITOF   START
; Save return address and integer value
        LDA 1,S
        STA _ret
        SEP #$20
        LDA 3,S
        STA _ret+2
        REP #$20
        LDA 4,S
        STA _src
; Remove ret(3) + int(2) = 5 bytes from stack
        TSC
        CLC
        ADC #5
        TCS
; SANE FOZ2X: Integer -> Extended
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $040E               ; FI2X:  FOZ2X + FFINT  ($400)
        LDX #$090A
        JSL $E10000
; Push Extended result (high word first)
        LDA _dst+8
        PHA
        LDA _dst+6
        PHA
        LDA _dst+4
        PHA
        LDA _dst+2
        PHA
        LDA _dst
        PHA
; Push return address back (bank first, then addr)
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_dst    DS  10
_src    DS  2
_ret    DS  4
        ENDP

;=======================================================================
; FLOAT TO INTEGER   extended(10) -> int(2)
; Stack shrinks by 8 bytes. FOTTI truncates, FOX2Z converts.
; ABI => S   args 10 · SP +8 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
;=======================================================================
~FTOI   START
; Copy Extended from S+4 to _ext
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
; Truncate to integral value (FOTTI $0016, 1-address)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PEA $0016               ; FOTTI
        LDX #$090A
        JSL $E10000
; Convert Extended to Integer (FOX2Z, 2-address)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _int
        PEA $0410               ; FX2I:  FOX2Z + FFINT  ($400)
        LDX #$090A
        JSL $E10000
; Store result at S+12, shift ret up by 8
        LDA _int
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        TSC
        CLC
        ADC #8
        TCS
        RTL
_ext    DS  10
_int    DS  2
        ENDP

;=======================================================================
; LONG TO FLOAT   long(4) -> extended(10)
; Stack grows by 6 bytes. Uses SANE FOZ2X + LongInt format.
; ABI => S   args 4 · SP -6 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 6)
;=======================================================================
~LTOF   START
        LDA 1,S
        STA _ret
        SEP #$20
        LDA 3,S
        STA _ret+2
        REP #$20
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
; Remove ret(3) + long(4) = 7 bytes
        TSC
        CLC
        ADC #7
        TCS
; SANE FOZ2X: LongInt -> Extended
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $030E               ; FL2X:  FOZ2X + FFLNG  ($300)
        LDX #$090A
        JSL $E10000
        LDA _dst+8
        PHA
        LDA _dst+6
        PHA
        LDA _dst+4
        PHA
        LDA _dst+2
        PHA
        LDA _dst
        PHA
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_dst    DS  10
_src    DS  4
_ret    DS  4
        ENDP

;=======================================================================
; FLOAT TO LONG   extended(10) -> long(4)
; Stack shrinks by 6 bytes. FOTTI truncates, FOX2Z converts.
; ABI => S   args 10 · SP +6 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~FTOL   START
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
; Truncate (FOTTI)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PEA $0016
        LDX #$090A
        JSL $E10000
; Convert to LongInt (FOX2Z)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _lng
        PEA $0310               ; FX2L:  FOX2Z + FFLNG  ($300)
        LDX #$090A
        JSL $E10000
; Store result at S+10 (4 bytes), shift ret up by 6
        LDA _lng
        STA 10,S
        LDA _lng+2
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 9,S
        REP #$20
        LDA 1,S
        STA 7,S
        TSC
        CLC
        ADC #6
        TCS
        RTL
_ext    DS  10
_lng    DS  4
        ENDP

;=======================================================================
; QUAD TO FLOAT   quad(8) -> extended(10)
; Stack grows by 2 bytes. Uses SANE FOZ2X + Comp format.
; ABI => S   args 8 · SP -2 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 2)
;=======================================================================
~QTOF   START
        LDA 1,S
        STA _ret
        SEP #$20
        LDA 3,S
        STA _ret+2
        REP #$20
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
; Remove ret(3) + quad(8) = 11 bytes
        TSC
        CLC
        ADC #11
        TCS
; SANE FOZ2X: Comp -> Extended
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $050E               ; FC2X:  FOZ2X + FFCOMP ($500)
        LDX #$090A
        JSL $E10000
        LDA _dst+8
        PHA
        LDA _dst+6
        PHA
        LDA _dst+4
        PHA
        LDA _dst+2
        PHA
        LDA _dst
        PHA
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_dst    DS  10
_src    DS  8
_ret    DS  4
        ENDP

;=======================================================================
; FLOAT TO QUAD   extended(10) -> quad(8)
; Stack shrinks by 2 bytes. FOTTI truncates, FOX2Z converts.
; ABI => S   args 10 · SP +2 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~FTOQ   START
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
; Truncate (FOTTI)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PEA $0016
        LDX #$090A
        JSL $E10000
; Convert to Comp (FOX2Z)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _qad
        PEA $0510               ; FX2C:  FOX2Z + FFCOMP ($500)
        LDX #$090A
        JSL $E10000
; Store result at S+6 (8 bytes), shift ret up by 2
        LDA _qad
        STA 6,S
        LDA _qad+2
        STA 8,S
        LDA _qad+4
        STA 10,S
        LDA _qad+6
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_ext    DS  10
_qad    DS  8
        ENDP

;=======================================================================
; EXTENDED TO COMP   extended(10) -> comp(8)
; Stack shrinks by 2 bytes.  SANE FOX2Z + Comp ($0510, FX2C) and nothing
; else: comp is one of SANE's real types, so a value stored into it ROUNDS
; in the current rounding direction, as ~X2S/~X2D do.  ~FTOQ, the integer
; cast, truncates first (FOTTI).  Ledger CG-13: libcg converted between
; extended and comp with nothing at all.
; ABI => S   args 10 · SP +2 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~X2C    START
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _qad
        PEA $0510               ; FX2C:  FOX2Z + FFCOMP ($500)
        LDX #$090A
        JSL $E10000
; Store result at S+6 (8 bytes), shift ret up by 2
        LDA _qad
        STA 6,S
        LDA _qad+2
        STA 8,S
        LDA _qad+4
        STA 10,S
        LDA _qad+6
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_ext    DS  10
_qad    DS  8
        ENDP

;=======================================================================
;*  Float STORAGE conversions: extended working format <-> in-memory
;*  IEEE single/double.  A `float`/`double` variable is 4/8 bytes in
;*  memory but computes in 10-byte SANE Extended on the stack, so a load
;*  widens (S2X/D2X) and a store narrows (X2S/X2D).
;*
;*  SANE OPWORDS, AS APPLE DECODES THEM (ledger LOOPA-01).  FP816's
;*  Eight16 (GSToolbox/SANE/sane.asm) takes the operation from bits 0-4
;*  and the format of the non-Extended operand from bits 8-10; ORCA's
;*  AInclude/E16.SANE names them
;*      FFEXT $000  FFDBL $100  FFSGL $200  FFLNG $300  FFINT $400
;*      FFCOMP $500
;*  so with FOZ2X = $0E (to Extended) and FOX2Z = $10 (from Extended):
;*      Single  $020E / $0210     Double  $010E / $0110
;*      LongInt $030E / $0310     Integer $040E / $0410
;*      Comp    $050E / $0510
;*  -- ORCA's FS2X ... FX2C macros (M16.SANE).
;*
;*  History.  RT-01 (2026-08-29) encoded these as `$0E + (fmt << 5)` with
;*  LongInt = 5 and Comp = 3, from docs/api/toolbox/SANE.md.  Eight16 never
;*  reads bits 5-7, so on the real SANE EVERY conversion ran as Extended:
;*  a store wrote 10 bytes, a load read 10, and (int)337.0 read the low
;*  word of a significand -- 0.  The simulator's SANE model had been
;*  written from this file and agreed with it, as did rt_sane_format_codes,
;*  so the only witness was GSSquared running a GS/OS-launched program
;*  (closed-loop audit A06).  The model and the check now follow Apple's
;*  code, and scripts/differential/gsos_float_gate.py runs a compiled
;*  program on the real SANE.
;=======================================================================

;=======================================================================
; SINGLE TO EXTENDED   single(4) -> extended(10)
; Stack grows by 6 bytes. SANE FOZ2X + Single ($020E, FS2X).  Mirrors ~LTOF.
; ABI => S   args 4 · SP -6 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 6)
;=======================================================================
~S2X    START
        LDA 1,S
        STA _ret
        SEP #$20
        LDA 3,S
        STA _ret+2
        REP #$20
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
; Remove ret(3) + single(4) = 7 bytes
        TSC
        CLC
        ADC #7
        TCS
; SANE FOZ2X: Single -> Extended
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
; Ledgers RT-01 / LOOPA-01: $000E and then $004E both reached SANE as
; FOZ2X + Extended (bits 8-10 = 0), reading 10 bytes from the 4-byte _src.
        PEA $020E               ; FS2X:  FOZ2X + FFSGL  ($200)
        LDX #$090A
        JSL $E10000
        LDA _dst+8
        PHA
        LDA _dst+6
        PHA
        LDA _dst+4
        PHA
        LDA _dst+2
        PHA
        LDA _dst
        PHA
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_dst    DS  10
_src    DS  4
_ret    DS  4
        ENDP

;=======================================================================
; EXTENDED TO SINGLE   extended(10) -> single(4)
; Stack shrinks by 6 bytes. SANE FOX2Z + Single ($0210, FX2S).  Mirrors ~FTOL
; but with NO FOTTI -- narrowing rounds, it does not truncate to integer.
; ABI => S   args 10 · SP +6 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~X2S    START
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
; Convert to Single (FOX2Z)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _sgl
; Ledgers RT-01 / LOOPA-01: $0010 and then $0050 both reached SANE as
; FOX2Z + Extended, writing 10 bytes into the 4-byte _sgl -- the LAST storage
; in this segment, so the 6-byte overrun landed in whatever the linker placed
; next.
        PEA $0210               ; FX2S:  FOX2Z + FFSGL  ($200)
        LDX #$090A
        JSL $E10000
; Store result at S+10 (4 bytes), shift ret up by 6
        LDA _sgl
        STA 10,S
        LDA _sgl+2
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 9,S
        REP #$20
        LDA 1,S
        STA 7,S
        TSC
        CLC
        ADC #6
        TCS
        RTL
_ext    DS  10
_sgl    DS  4
        ENDP

;=======================================================================
; DOUBLE TO EXTENDED   double(8) -> extended(10)
; Stack grows by 2 bytes. SANE FOZ2X + Double ($010E, FD2X).  Mirrors ~QTOF.
; ABI => S   args 8 · SP -2 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 2)
;=======================================================================
~D2X    START
        LDA 1,S
        STA _ret
        SEP #$20
        LDA 3,S
        STA _ret+2
        REP #$20
        LDA 4,S
        STA _src
        LDA 6,S
        STA _src+2
        LDA 8,S
        STA _src+4
        LDA 10,S
        STA _src+6
; Remove ret(3) + double(8) = 11 bytes
        TSC
        CLC
        ADC #11
        TCS
; SANE FOZ2X: Double -> Extended
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _src
        PHA                     ; same bank (LOOPA-01)
        PER _dst
        PEA $010E               ; FD2X:  FOZ2X + FFDBL  ($100)
        LDX #$090A
        JSL $E10000
        LDA _dst+8
        PHA
        LDA _dst+6
        PHA
        LDA _dst+4
        PHA
        LDA _dst+2
        PHA
        LDA _dst
        PHA
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_dst    DS  10
_src    DS  8
_ret    DS  4
        ENDP

;=======================================================================
; EXTENDED TO DOUBLE   extended(10) -> double(8)
; Stack shrinks by 2 bytes. SANE FOX2Z + Double ($0110, FX2D).  Mirrors ~FTOQ
; but with NO FOTTI.
; ABI => S   args 10 · SP +2 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~X2D    START
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
; Convert to Double (FOX2Z)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _dbl
        PEA $0110               ; FX2D:  FOX2Z + FFDBL  ($100)
        LDX #$090A
        JSL $E10000
; Store result at S+6 (8 bytes), shift ret up by 2
        LDA _dbl
        STA 6,S
        LDA _dbl+2
        STA 8,S
        LDA _dbl+4
        STA 10,S
        LDA _dbl+6
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_ext    DS  10
_dbl    DS  8
        ENDP

;***********************************************************************
;*  Pascal math functions (SANE FP816 + ELEMS816)                      *
;***********************************************************************

;=======================================================================
; ROUND   extended(10) -> int(2)
; Uses FOX2Z with default rounding (round to nearest).
; Stack shrinks by 8 bytes.
; ABI => S   args 10 · SP +8 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,LONG), i.e.
;       as => A, so the caller pops 10 more after this routine already popped
;       8 -- the stack ends 8 bytes high.  Emit it the way ~FTOI/~FTOL are
;       emitted instead.
; NOTE  rt_fixed.s ~Round keeps this same contract (args 10, SP +8, a 2-byte
;       integer) since burn-down RT-09; it returned 4 bytes at SP +6 before.
;=======================================================================
~Round  START
        LDA 4,S
        STA _ext
        LDA 6,S
        STA _ext+2
        LDA 8,S
        STA _ext+4
        LDA 10,S
        STA _ext+6
        LDA 12,S
        STA _ext+8
; Convert Extended to Integer with rounding (FOX2Z, no truncation)
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _ext
        PHA                     ; same bank (LOOPA-01)
        PER _int
        PEA $0410               ; FX2I:  FOX2Z + FFINT  ($400)
        LDX #$090A
        JSL $E10000
; Store result at S+12, shift ret up by 8
        LDA _int
        STA 12,S
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        TSC
        CLC
        ADC #8
        TCS
        RTL
_ext    DS  10
_int    DS  2
        ENDP

;=======================================================================
; C ROUND   round(x), roundf(x), rounding step for lround/lroundf
; Round an Extended value to integral magnitude, with halfway cases away
; from zero. Work directly on the significand so the SANE rounding mode
; cannot affect the result, and values beyond the integer range survive.
; Signed zero, infinities and NaN payloads are preserved.
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
;=======================================================================
~Cround START
        LDA 12,S               ; sign/exponent
        STA _se
        AND #$7FFF
        CMP #$3FFE             ; exponent -1: magnitudes in [0.5, 1)
        BCC _zero
        BEQ _one
        CMP #$403E             ; exponent >=63: already integral (or Inf/NaN)
        BCS _done
        SEC
        SBC #$3FFF             ; unbiased exponent, 0..62
        STA _bits
        LDA #63
        SEC
        SBC _bits
        STA _bits              ; number of fractional significand bits, 1..63
        TAX
        LDA 4,S
        STA _sig
        LDA 6,S
        STA _sig+2
        LDA 8,S
        STA _sig+4
        LDA 10,S
        STA _sig+6
; Shift out the fractional bits. The last bit shifted out is the half bit;
; rounding up whenever it is set implements halfway-away for both signs.
_right  LSR _sig+6
        ROR _sig+4
        ROR _sig+2
        ROR _sig
        DEX
        BNE _right
        BCC _restore
        INC _sig
        BNE _restore
        INC _sig+2
        BNE _restore
        INC _sig+4
        BNE _restore
        INC _sig+6
_restore
        LDX _bits
_left   ASL _sig
        ROL _sig+2
        ROL _sig+4
        ROL _sig+6
        BCS _carry
        DEX
        BNE _left
        BRA _store
; Rounding can carry into the next power of two (e.g. 65535.5 -> 65536).
_carry  INC _se
        LDA #$8000
        STA _sig+6
        STZ _sig+4
        STZ _sig+2
        STZ _sig
_store  LDA _sig
        STA 4,S
        LDA _sig+2
        STA 6,S
        LDA _sig+4
        STA 8,S
        LDA _sig+6
        STA 10,S
        LDA _se
        STA 12,S
_done   RTL
_zero   LDA _se
        AND #$8000             ; retain the input sign on zero
        STA 12,S
        LDA #0
        STA 4,S
        STA 6,S
        STA 8,S
        STA 10,S
        RTL
_one    LDA _se
        AND #$8000
        ORA #$3FFF
        STA 12,S
        LDA #$8000
        STA 10,S
        LDA #0
        STA 4,S
        STA 6,S
        STA 8,S
        RTL
_sig    DS 8
_se     DS 2
_bits   DS 2
        ENDP

;=======================================================================
; SINE   sin(x)
; Stack on entry: ret(3) x(10)
; ELEMS816 FOSINX ($001A -- was $0018, which is FOATANX; LOOPA-01), 1-address unary operation.
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result.  The
;       compiler is the side to change: a 10-byte value has no register to
;       return in.
;=======================================================================
~Sin    START
        LDA 4,S
        STA _dst
        LDA 6,S
        STA _dst+2
        LDA 8,S
        STA _dst+4
        LDA 10,S
        STA _dst+6
        LDA 12,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _dst
        PEA $001A               ; FOSINX
        LDX #$0B0A              ; ELEMS816
        JSL $E10000
        LDA _dst
        STA 4,S
        LDA _dst+2
        STA 6,S
        LDA _dst+4
        STA 8,S
        LDA _dst+6
        STA 10,S
        LDA _dst+8
        STA 12,S
        RTL
_dst    DS  10
        ENDP

;=======================================================================
; COSINE   cos(x)
; ELEMS816 FOCOSX ($001C -- was $001A, which is FOSINX; LOOPA-01)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result.  The
;       compiler is the side to change: a 10-byte value has no register to
;       return in.
;=======================================================================
~Cos    START
        LDA 4,S
        STA _dst
        LDA 6,S
        STA _dst+2
        LDA 8,S
        STA _dst+4
        LDA 10,S
        STA _dst+6
        LDA 12,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _dst
        PEA $001C               ; FOCOSX
        LDX #$0B0A
        JSL $E10000
        LDA _dst
        STA 4,S
        LDA _dst+2
        STA 6,S
        LDA _dst+4
        STA 8,S
        LDA _dst+6
        STA 10,S
        LDA _dst+8
        STA 12,S
        RTL
_dst    DS  10
        ENDP

;=======================================================================
; SQUARE ROOT   sqrt(x)
; FP816 FOSQRT ($0012), 1-address unary operation.
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result.  The
;       compiler is the side to change: a 10-byte value has no register to
;       return in.
;=======================================================================
~Sqrt   START
        LDA 4,S
        STA _dst
        LDA 6,S
        STA _dst+2
        LDA 8,S
        STA _dst+4
        LDA 10,S
        STA _dst+6
        LDA 12,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _dst
        PEA $0012               ; FOSQRT
        LDX #$090A              ; FP816 (not ELEMS)
        JSL $E10000
        LDA _dst
        STA 4,S
        LDA _dst+2
        STA 6,S
        LDA _dst+4
        STA 8,S
        LDA _dst+6
        STA 10,S
        LDA _dst+8
        STA 12,S
        RTL
_dst    DS  10
        ENDP

;=======================================================================
; EXPONENTIAL   exp(x) = e^x
; ELEMS816 FOEXPX ($0008)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result.  The
;       compiler is the side to change: a 10-byte value has no register to
;       return in.
;=======================================================================
~Exp    START
        LDA 4,S
        STA _dst
        LDA 6,S
        STA _dst+2
        LDA 8,S
        STA _dst+4
        LDA 10,S
        STA _dst+6
        LDA 12,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _dst
        PEA $0008               ; FOEXPX
        LDX #$0B0A
        JSL $E10000
        LDA _dst
        STA 4,S
        LDA _dst+2
        STA 6,S
        LDA _dst+4
        STA 8,S
        LDA _dst+6
        STA 10,S
        LDA _dst+8
        STA 12,S
        RTL
_dst    DS  10
        ENDP

;=======================================================================
; NATURAL LOG   ln(x)
; ELEMS816 FOLNX ($0000)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result.  The
;       compiler is the side to change: a 10-byte value has no register to
;       return in.
;=======================================================================
~Ln     START
        LDA 4,S
        STA _dst
        LDA 6,S
        STA _dst+2
        LDA 8,S
        STA _dst+4
        LDA 10,S
        STA _dst+6
        LDA 12,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _dst
        PEA $0000               ; FOLNX
        LDX #$0B0A
        JSL $E10000
        LDA _dst
        STA 4,S
        LDA _dst+2
        STA 6,S
        LDA _dst+4
        STA 8,S
        LDA _dst+6
        STA 10,S
        LDA _dst+8
        STA 12,S
        RTL
_dst    DS  10
        ENDP

;=======================================================================
; ARCTANGENT   arctan(x)
; ELEMS816 FOATANX ($0018 -- was $001E, which is FOTANX; LOOPA-01)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result.  The
;       compiler is the side to change: a 10-byte value has no register to
;       return in.
;=======================================================================
~Arctan START
        LDA 4,S
        STA _dst
        LDA 6,S
        STA _dst+2
        LDA 8,S
        STA _dst+4
        LDA 10,S
        STA _dst+6
        LDA 12,S
        STA _dst+8
        PHB                     ; operand pointer bank word = $00:DBR
        PHB                     ;   (see "SANE OPERAND POINTERS" above;
        PLA                     ;   ledger LOOPA-01, was PEA $0000)
        AND #$00FF
        PHA
        PER _dst
        PEA $0018               ; FOATANX
        LDX #$0B0A
        JSL $E10000
        LDA _dst
        STA 4,S
        LDA _dst+2
        STA 6,S
        LDA _dst+4
        STA 8,S
        LDA _dst+6
        STA 10,S
        LDA _dst+8
        STA 12,S
        RTL
_dst    DS  10
        ENDP

;=======================================================================
; Num2Str(f: DecForm; x: Extended; var s: DecStr) -- MPW's SANE unit.
; Ledger P-sane-dec (GSCalc: `Num2Str(theFormat, MyReal2, DataString)`).
; FX2DEC then Dec2Str, with Apple's operands (GSToolbox/SANE/sane.asm):
;   B2D pops the decimal record, the source, the format, so the format is
;   pushed first; Dec2Str pulls the string, the decimal, the format.
;   FX2DEC = FFEXT+FOB2D = $000B (table2 slot (11-1)/2 = B2D); FODEC2STR = 1.
; f and x are on the stack, in bank $00, so SANE reads them in place:
;   4,S @s (4)   8,S x (10)   18,S f (4)
; The decimal record (sgn word, exp word, sig string[28]) is private
; scratch, its pointer bank DBR ("SANE OPERAND POINTERS" above).
; ABI => A   args 18 · SP +0 · CALLER removes the 18 argument bytes
;=======================================================================
Num2Str START
        PEA $0000               ; f: bank $00 (the stack)
        TSC
        CLC
        ADC #20                 ; f at 18,S + the 2 bytes pushed
        PHA
        PEA $0000               ; x: bank $00
        TSC
        CLC
        ADC #14                 ; x at 8,S + 6 pushed
        PHA
        PHB                     ; decimal record: bank DBR
        PHB
        PLA
        AND #$00FF
        PHA
        PER _n2s_dec
        PEA $000B               ; FX2DEC
        LDX #$090A              ; FP816
        JSL $E10000
        PEA $0000               ; f again
        TSC
        CLC
        ADC #20
        PHA
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _n2s_dec
        LDA 14,S                ; @s bank word (6,S + 8 pushed)
        PHA
        LDA 14,S                ; @s offset (4,S + 10 pushed)
        PHA
        PEA $0001               ; FODEC2STR
        LDX #$0A0A              ; DecStr816
        JSL $E10000
        RTL
_n2s_dec DS 34
        ENDP

;=======================================================================
; Str2Num(s: DecStr): Extended -- MPW's SANE unit.  Ledger P-sane-dec
; (GSCalc: `MyReal2 := Str2Num(DataString)`).  Str2Dec from index 1, then
; FDEC2X.  Str2Dec saves its return and pulls validPrefix, decimal, index
; and the string pointer, so they are pushed in that reverse order
; (FOPSTR2DEC = 0); D2B pops the destination then the decimal record
; (FDEC2X = FFEXT+FOD2B = $0009).  The result is returned as pciigs
; returns a 10-byte value: A:X the address of a stable copy.
;   4,S @s (4)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;             result: A:X = address of 10-byte Extended (_s2n_res)
;=======================================================================
Str2Num START
        LDA #1
        STA _s2n_idx
        LDA 6,S                 ; @s bank word
        PHA
        LDA 6,S                 ; @s offset (4,S + 2 pushed)
        PHA
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _s2n_idx
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _s2n_dec
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _s2n_vp
        PEA $0000               ; FOPSTR2DEC
        LDX #$0A0A              ; DecStr816
        JSL $E10000
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _s2n_dec
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _s2n_res
        PEA $0009               ; FDEC2X
        LDX #$090A              ; FP816
        JSL $E10000
        PHB                     ; X = bank word of the result
        PHB
        PLA
        AND #$00FF
        TAX
        PER _s2n_res
        PLA
        RTL
_s2n_idx DS 2
_s2n_vp  DS 2
_s2n_dec DS 34
_s2n_res DS 10
        ENDP
