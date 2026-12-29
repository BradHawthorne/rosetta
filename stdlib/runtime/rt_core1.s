; rt_core1.s - the shared runtime, part 1 of 2 (integer arithmetic, block moves,
;   indirect calls, Pascal console I/O, the heap, string assign/compare, sets,
;   64-bit integers).
;
; The shared runtime is every routine that is not floating point.  Both runtimes
; assemble it: rt.s = rt_core1.s + rt_sane.s + rt_core2.s (the SANE float layer),
; rt_fixed.s = rt_core1.s + its 16.16 float layer + rt_core2.s.  It is in two
; files only so that rt.s keeps its historical segment order and rt.omf stays
; byte-identical to the single-file build (GSNUX_R0_2026-10-15 section 7).
; Calling conventions, machine state and bank-0 residency: see the rt.s header
; and docs/design/RUNTIME_ABI.md.  This file carries the shared prologue.

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

;=======================================================================
; 16-BIT SIGNED MULTIPLY
; Stack on entry: ret(3) b(2) a(2)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
;=======================================================================
~MUL16  START
        PHD
        TSC
        SEC
        SBC #6
        TCS
        INC A
        TCD
        LDA 14,S            ; a
        STA <0
        LDA 12,S            ; b
        STA <2
        STZ <4              ; res = 0
        LDA <2
        BEQ _done
        BIT #$FF00
        BEQ _loop
        LDA <0
        BEQ _done
        BIT #$FF00
        BNE _loop
        LDY <2
        STA <2              ; smaller 8-bit operand in <2 for <=8 iterations
        STY <0
_loop   LSR <2
        BCC _shift
        LDA <4
        CLC
        ADC <0
        STA <4
        LDA <2
        BEQ _done
_shift  ASL <0
        BRA _loop
_done   LDA <4
        STA 14,S
        TSC
        CLC
        ADC #6
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED MULTIPLY (same algorithm, unsigned is identical)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
;=======================================================================
~UMUL16 START
        PHD
        TSC
        SEC
        SBC #6
        TCS
        INC A
        TCD
        LDA 14,S            ; a
        STA <0
        LDA 12,S            ; b
        STA <2
        STZ <4              ; res = 0
        LDA <2
        BEQ _done
        BIT #$FF00
        BEQ _loop
        LDA <0
        BEQ _done
        BIT #$FF00
        BNE _loop
        LDY <2
        STA <2              ; smaller 8-bit operand in <2 for <=8 iterations
        STY <0
_loop   LSR <2
        BCC _shift
        LDA <4
        CLC
        ADC <0
        STA <4
        LDA <2
        BEQ _done
_shift  ASL <0
        BRA _loop
_done   LDA <4
        STA 14,S
        TSC
        CLC
        ADC #6
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP
;=======================================================================
; 16-BIT SIGNED DIVIDE  a / b
; Stack on entry: ret(3) b(2) a(2)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~DIV16  START
        PHD
        TSC
        SEC
        SBC #8
        TCS
        INC A
        TCD
        LDA 16,S            ; a
        STA <0
        LDA 14,S            ; b
        STA <2
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <0
        BRA _store
_rt06   STZ <6              ; sign
        LDA <0
        BPL _apos
        EOR #$FFFF
        INC A
        STA <0
        INC <6
_apos   LDA <2
        BPL _bpos
        EOR #$FFFF
        INC A
        STA <2
        LDA <6
        EOR #1
        STA <6
_bpos   STZ <4              ; rem = 0
        LDX #16
_dloop  ASL <0
        ROL <4
        BCS _sub
        LDA <4
        CMP <2
        BCC _skip
_sub    LDA <4
        SEC
        SBC <2
        STA <4
        INC <0
_skip   DEX
        BNE _dloop
        LDA <6
        BEQ _store
        LDA <0
        EOR #$FFFF
        INC A
        STA <0
_store  LDA <0
        STA 16,S
        TSC
        CLC
        ADC #8
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP
;=======================================================================
; 16-BIT SIGNED MODULUS  a % b
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~MOD16  START
        PHD
        TSC
        SEC
        SBC #8
        TCS
        INC A
        TCD
        LDA 16,S            ; a
        STA <0
        LDA 14,S            ; b
        STA <2
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <4
        BRA _store
_rt06   STZ <6              ; sign of remainder = sign of dividend
        LDA <0
        BPL _apos
        EOR #$FFFF
        INC A
        STA <0
        INC <6
_apos   LDA <2
        BPL _bpos
        EOR #$FFFF
        INC A
        STA <2
_bpos   STZ <4              ; rem = 0
        LDX #16
_dloop  ASL <0
        ROL <4
        BCS _sub
        LDA <4
        CMP <2
        BCC _skip
_sub    LDA <4
        SEC
        SBC <2
        STA <4
_skip   DEX
        BNE _dloop
        LDA <6
        BEQ _store
        LDA <4
        EOR #$FFFF
        INC A
        STA <4
_store  LDA <4
        STA 16,S
        TSC
        CLC
        ADC #8
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED DIVIDE
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UDIV16 START
        PHD
        TSC
        SEC
        SBC #6
        TCS
        INC A
        TCD
        LDA 14,S            ; a
        STA <0
        LDA 12,S            ; b
        STA <2
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <0
        BRA _done
_rt06   STZ <4              ; rem = 0
        LDX #16
_dloop  ASL <0
        ROL <4
        BCS _sub
        LDA <4
        CMP <2
        BCC _skip
_sub    LDA <4
        SEC
        SBC <2
        STA <4
        INC <0
_skip   DEX
        BNE _dloop
_done   LDA <0
        STA 14,S
        TSC
        CLC
        ADC #6
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED MODULUS
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UMOD16 START
        PHD
        TSC
        SEC
        SBC #6
        TCS
        INC A
        TCD
        LDA 14,S            ; a
        STA <0
        LDA 12,S            ; b
        STA <2
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <4
        BRA _done
_rt06   STZ <4              ; rem = 0
        LDX #16
_dloop  ASL <0
        ROL <4
        BCS _sub
        LDA <4
        CMP <2
        BCC _skip
_sub    LDA <4
        SEC
        SBC <2
        STA <4
_skip   DEX
        BNE _dloop
_done   LDA <4
        STA 14,S
        TSC
        CLC
        ADC #6
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED DIVIDE+MODULUS  (a / b, a % b)
; ABI => S   args 4 (16-bit a, 16-bit b) · SP +0 · in-place 4-byte result
;            result: 1,S = remainder, 3,S = quotient
; IRQ-safe: 2-byte frame via PHA, D = S, scratch at <1 (above S).
;=======================================================================
~UDIVMOD16 START
        PHD
        PHA
        TSC
        TCD
        LDA <8              ; b
        BNE _ok
        LDA #$8001
        STA >~IOError
        STZ <8
        STZ <10
        BRA _done
_ok     STZ <1              ; rem = 0
        LDX #16
_loop   ASL <10             ; shift a/quotient left
        ROL <1              ; into rem
        BCS _sub
        LDA <1
        CMP <8
        BCC _next
_sub    LDA <1
        SEC
        SBC <8
        STA <1
        INC <10
_next   DEX
        BNE _loop
        LDA <1
        STA <8              ; b slot -> remainder (a slot already quotient)
_done   PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED DIVIDE+MODULUS BY 10 (exact Hacker's Delight reciprocal)
; ABI => S   args 2 (16-bit n) · SP +0 · in-place quotient, Y = rem (0..9)
; IRQ-safe: 4-byte frame via PHA;PHA, D = S, scratch at <1/<3 (above S).
;=======================================================================
~UDIVMOD10_16 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <10             ; n
        LSR A
        STA <1              ; n >> 1
        LSR A               ; n >> 2
        CLC
        ADC <1
        STA <1              ; q = (n>>1) + (n>>2)
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1              ; q += q >> 4
        XBA
        AND #$00FF
        CLC
        ADC <1              ; q += q >> 8
        LSR A
        LSR A
        LSR A
        STA <1              ; q >>= 3
        ASL A
        ASL A
        CLC
        ADC <1
        ASL A               ; 10 * q
        STA <3
        LDA <10
        SEC
        SBC <3              ; r = n - 10*q (0..19)
        CMP #10
        BCC _ok
        SEC
        SBC #10
        INC <1
_ok     TAY
        LDA <1
        STA <10
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED MODULUS BY 10 (exact Hacker's Delight reciprocal)
; ABI => S   args 2 (16-bit n) · SP +0 · in-place remainder (0..9)
; IRQ-safe: 4-byte frame via PHA;PHA, D = S, scratch at <1/<3 (above S).
;=======================================================================
~UMOD10_16 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <10
        LSR A
        STA <1
        LSR A
        CLC
        ADC <1
        STA <1
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        XBA
        AND #$00FF
        CLC
        ADC <1
        LSR A
        LSR A
        LSR A
        STA <1
        ASL A
        ASL A
        CLC
        ADC <1
        ASL A
        STA <3
        LDA <10
        SEC
        SBC <3
        CMP #10
        BCC _ok
        SEC
        SBC #10
_ok     STA <10
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED DIVIDE+MODULUS BY 3 (exact Hacker's Delight reciprocal)
; ABI => S   args 2 (16-bit n) · SP +0 · in-place quotient, Y = rem (0..2)
; IRQ-safe: 4-byte frame via PHA;PHA, D = S, scratch at <1/<3 (above S).
;=======================================================================
~UDIVMOD3_16 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <10
        LSR A
        LSR A
        STA <1              ; n >> 2
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1              ; (n>>2) + (n>>4)
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1              ; q += q >> 4
        XBA
        AND #$00FF
        CLC
        ADC <1
        STA <1              ; q += q >> 8
        ASL A
        CLC
        ADC <1              ; 3 * q
        STA <3
        LDA <10
        SEC
        SBC <3              ; r (0..8)
_fix    CMP #3
        BCC _ok
        SEC
        SBC #3
        INC <1
        BRA _fix
_ok     TAY
        LDA <1
        STA <10
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 16-BIT UNSIGNED MODULUS BY 3 (exact Hacker's Delight reciprocal)
; ABI => S   args 2 (16-bit n) · SP +0 · in-place remainder (0..2)
; IRQ-safe: 4-byte frame via PHA;PHA, D = S, scratch at <1/<3 (above S).
;=======================================================================
~UMOD3_16 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <10
        LSR A
        LSR A
        STA <1
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        XBA
        AND #$00FF
        CLC
        ADC <1
        STA <1
        ASL A
        CLC
        ADC <1
        STA <3
        LDA <10
        SEC
        SBC <3
_fix    CMP #3
        BCC _ok
        SEC
        SBC #3
        BRA _fix
_ok     STA <10
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~SDIVMOD16 - 16-bit signed divide + modulo (quot at 3,S; rem at 1,S)
; ABI => S   args 4 · SP +0 · results in place (1,S rem, 3,S quot)
; NOTE  IRQ-safe: D = S, 4-byte frame at <1..<4 (strictly above S).
;=======================================================================
~SDIVMOD16 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <10             ; b
        BNE _ok
        LDA #$8001
        STA >~IOError
        STZ <10
        STZ <12
        BRA _done
_ok     STZ <1              ; qsign = 0
        STZ <3              ; rsign = 0
        LDA <12             ; a
        BPL _apos
        EOR #$FFFF
        INC A
        STA <12
        INC <1
        INC <3
_apos   LDA <10             ; b
        BPL _bpos
        EOR #$FFFF
        INC A
        STA <10
        LDA <1
        EOR #1
        STA <1
_bpos   LDA #0
        LDX #16
_lp     ASL <12
        ROL A
        BCS _sb
        CMP <10
        BCC _nx
_sb     SBC <10
        INC <12
_nx     DEX
        BNE _lp
        STA <10             ; |rem|
        LDA <1
        BEQ _rs
        LDA <12
        EOR #$FFFF
        INC A
        STA <12
_rs     LDA <3
        BEQ _done
        LDA <10
        EOR #$FFFF
        INC A
        STA <10
_done   PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~SDIVMOD10_16 - 16-bit signed /10 (in-place quot, signed rem in Y)
; ABI => S   args 2 · SP +0 · result in place; rem in Y
;=======================================================================
~SDIVMOD10_16 START
        LDA 4,S
        BPL _pos
        EOR #$FFFF
        INC A
        PHA
        JSL ~UDIVMOD10_16
        PLA
        EOR #$FFFF
        INC A
        STA 4,S
        TYA
        EOR #$FFFF
        INC A
        TAY
        RTL
_pos    PHA
        JSL ~UDIVMOD10_16
        PLA
        STA 4,S
        RTL
        ENDP
;=======================================================================
; ~SMOD10_16 - 16-bit signed %10 (in-place remainder)
; ABI => S   args 2 · SP +0 · result in place
;=======================================================================
~SMOD10_16 START
        LDA 4,S
        BPL _pos
        EOR #$FFFF
        INC A
        PHA
        JSL ~UDIVMOD10_16
        PLA
        TYA
        EOR #$FFFF
        INC A
        STA 4,S
        RTL
_pos    PHA
        JSL ~UDIVMOD10_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
;=======================================================================
; ~SDIVMOD3_16 - 16-bit signed /3 (in-place quot, signed rem in Y)
; ABI => S   args 2 · SP +0 · result in place; rem in Y
;=======================================================================
~SDIVMOD3_16 START
        LDA 4,S
        BPL _pos
        EOR #$FFFF
        INC A
        PHA
        JSL ~UDIVMOD3_16
        PLA
        EOR #$FFFF
        INC A
        STA 4,S
        TYA
        EOR #$FFFF
        INC A
        TAY
        RTL
_pos    PHA
        JSL ~UDIVMOD3_16
        PLA
        STA 4,S
        RTL
        ENDP
;=======================================================================
; ~SMOD3_16 - 16-bit signed %3 (in-place remainder)
; ABI => S   args 2 · SP +0 · result in place
;=======================================================================
~SMOD3_16 START
        LDA 4,S
        BPL _pos
        EOR #$FFFF
        INC A
        PHA
        JSL ~UDIVMOD3_16
        PLA
        TYA
        EOR #$FFFF
        INC A
        STA 4,S
        RTL
_pos    PHA
        JSL ~UDIVMOD3_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
;=======================================================================
; ~UDIVMOD5_16 - 16-bit unsigned /5 (in-place quot, rem in Y)
; ABI => S   args 2 · SP +0 · result in place; rem in Y
;=======================================================================
~UDIVMOD5_16 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <10             ; n
        LSR A
        STA <1              ; n >> 1
        LSR A
        CLC
        ADC <1              ; q = (n>>1) + (n>>2)
        STA <1
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        XBA
        AND #$00FF
        CLC
        ADC <1
        LSR A
        LSR A
        STA <1              ; q
        ASL A
        ASL A
        CLC
        ADC <1              ; 5*q
        STA <3
        LDA <10
        SEC
        SBC <3              ; r
_adj    CMP #5
        BCC _ok
        SBC #5
        INC <1
        BRA _adj
_ok     TAY
        LDA <1
        STA <10
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~UMOD5_16 - 16-bit unsigned %5 (in-place remainder)
; ABI => S   args 2 · SP +0 · result in place
;=======================================================================
~UMOD5_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD5_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
;=======================================================================
; ~UDIVMOD60_16 - 16-bit unsigned /60 (in-place quot, rem in Y)
; ABI => S   args 2 · SP +0 · result in place; rem in Y
;=======================================================================
~UDIVMOD60_16 START
        PHD
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA <12             ; x
        AND #$0003
        STA <5              ; lo2
        LDA <12
        LSR A
        LSR A
        STA <1              ; n = x >> 2 (<= 16383)
        LSR A
        LSR A
        LSR A
        LSR A
        STA <3              ; n >> 4
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <3              ; q = (n>>4) + (n>>8)
        STA <3
        XBA
        AND #$00FF
        CLC
        ADC <3
        STA <3              ; q += q >> 8
        ASL A
        ASL A
        ASL A
        ASL A
        SEC
        SBC <3              ; 15*q
        STA <12             ; scratch
        LDA <1
        SEC
        SBC <12             ; r = n - 15*q
_adj    CMP #15
        BCC _ok
        SBC #15
        INC <3
        BRA _adj
_ok     ASL A
        ASL A
        ORA <5
        TAY
        LDA <3
        STA <12
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~UMOD60_16 - 16-bit unsigned %60 (in-place remainder)
; ABI => S   args 2 · SP +0 · result in place
;=======================================================================
~UMOD60_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD60_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
;=======================================================================
; 16-BIT SHIFT LEFT  a << b
; Stack on entry: ret(3) b(2) a(2)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  shift count is masked (AND #$000F), not saturated: x<<16 computes
;       x<<0.
;=======================================================================
~SHL16  START
        LDA 4,S             ; b (shift count)
        AND #$000F           ; clamp to 0-15
        TAX
        LDA 6,S             ; a
        BRA _test
_loop   ASL A
_test   DEX
        BPL _loop
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP

;=======================================================================
; 16-BIT LOGICAL SHIFT RIGHT  a >> b (unsigned)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  shift count is masked (AND #$000F), not saturated: x<<16 computes
;       x<<0.
;=======================================================================
~LSHR16 START
        LDA 4,S             ; b (shift count)
        AND #$000F
        TAX
        LDA 6,S             ; a
        BRA _test
_loop   LSR A
_test   DEX
        BPL _loop
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP

;=======================================================================
; 16-BIT ARITHMETIC SHIFT RIGHT  a >> b (signed)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  shift count is masked (AND #$000F), not saturated: x<<16 computes
;       x<<0.
;=======================================================================
~ASHR16 START
        LDA 4,S             ; b (shift count)
        AND #$000F
        TAX
        LDA 6,S             ; a
        BRA _test
_loop   CMP #$8000           ; carry = sign bit
        ROR A                ; rotate right through carry (preserves sign)
_test   DEX
        BPL _loop
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP

;=======================================================================
; 32-BIT ADD
; Stack on entry: ret(3) b_lo(2) b_hi(2) a_lo(2) a_hi(2)
; Offsets: ret=1, b_lo=4, b_hi=6, a_lo=8, a_hi=10
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~ADD32  START
        LDA 8,S             ; a_lo
        CLC
        ADC 4,S             ; b_lo
        STA 8,S
        LDA 10,S            ; a_hi
        ADC 6,S             ; b_hi (with carry)
        STA 10,S
; Remove b (4 bytes) from stack
        SEP #$20
        LDA 3,S             ; ret bank
        STA 7,S
        REP #$20
        LDA 1,S             ; ret low
        STA 5,S
        PLA
        PLA                  ; SP += 4
        RTL
        ENDP

;=======================================================================
; 32-BIT SUBTRACT  a - b
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~SUB32  START
        LDA 8,S             ; a_lo
        SEC
        SBC 4,S             ; b_lo
        STA 8,S
        LDA 10,S            ; a_hi
        SBC 6,S             ; b_hi (with borrow)
        STA 10,S
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; 32-BIT NEGATE
; Stack on entry: ret(3) a_lo(2) a_hi(2)
; Unary: no operand removal needed
; ABI => S   args 4 · SP +0 · callee cleans; caller removes nothing
;            result: 4 bytes, in place
;=======================================================================
~NEG32  START
        SEC
        LDA #0
        SBC 4,S             ; negate low
        STA 4,S
        LDA #0
        SBC 6,S             ; negate high with borrow
        STA 6,S
        RTL
        ENDP

;=======================================================================
; 32-BIT AND
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~AND32  START
        LDA 8,S
        AND 4,S
        STA 8,S
        LDA 10,S
        AND 6,S
        STA 10,S
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; 32-BIT OR
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~OR32   START
        LDA 8,S
        ORA 4,S
        STA 8,S
        LDA 10,S
        ORA 6,S
        STA 10,S
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; 32-BIT XOR
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~XOR32  START
        LDA 8,S
        EOR 4,S
        STA 8,S
        LDA 10,S
        EOR 6,S
        STA 10,S
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; 32-BIT NOT (unary)
; ABI => S   args 4 · SP +0 · callee cleans; caller removes nothing
;            result: 4 bytes, in place
;=======================================================================
~NOT32  START
        LDA 4,S
        EOR #$FFFF
        STA 4,S
        LDA 6,S
        EOR #$FFFF
        STA 6,S
        RTL
        ENDP

;=======================================================================
; 32-BIT SIGNED COMPARE  a cmp b
; Returns: a 16-bit code ON THE STACK -- $FFFF (a<b) / $0000 (a==b) / $0001 (a>b).
; NOT in A.  ~SCMP (:2306) uses the same relation but returns it in A; the two
; are not interchangeable.  See the ABI line below.
; Stack on entry: ret(3) b_lo(2) b_hi(2) a_lo(2) a_hi(2)
; Need to remove 6 bytes (b=4 + extra a word=2), leave 2-byte result
; ABI => S   args 8 · SP +6 · callee cleans; caller removes nothing
;            result: 2 bytes on stack, -1/0/+1
; NOTE  flags at RTL: only N/Z, and only after the caller's PLA, are
;       meaningful.  C and V are UNDEFINED -- V survives from the internal
;       high-word SEC/SBC on one path and from the caller on the others.
;       gen.c:1226-1262 applies a V-gated EOR #$8000 to this result; that is
;       ledger CG-01.
;=======================================================================
~CMP32  START
; Compare high words first (signed)
        LDA 10,S            ; a_hi
        CMP 6,S             ; b_hi
        BNE _diff
; High words equal, compare low words (unsigned)
        LDA 8,S             ; a_lo
        CMP 4,S             ; b_lo
        BNE _udiff
; Equal
        LDA #0
        BRA _store
_diff
; Signed difference in high words — use SEC/SBC for correct N XOR V check
        LDA 10,S
        SEC
        SBC 6,S
        BVC _nov1
        EOR #$8000           ; invert sign if overflow
_nov1   BMI _less
        LDA #1
        BRA _store
_less   LDA #$FFFF           ; -1
        BRA _store
_udiff
; Unsigned difference in low words (high words were equal)
        BCC _less
        LDA #1
        BRA _store
_store
; Store result where a_hi was (10,S), remove 6 bytes from stack
        STA 10,S
; Move ret up by 6
        SEP #$20
        LDA 3,S
        STA 9,S
        REP #$20
        LDA 1,S
        STA 7,S
        PLA
        PLA
        PLA                  ; SP += 6
        RTL
        ENDP

;=======================================================================
; 32-BIT UNSIGNED COMPARE
; ABI => S   args 8 · SP +6 · callee cleans; caller removes nothing
;            result: 2 bytes on stack, -1/0/+1
; NOTE  flags at RTL: only N/Z, and only after the caller's PLA, are
;       meaningful.  C and V are UNDEFINED -- V survives from the internal
;       high-word SEC/SBC on one path and from the caller on the others.
;       gen.c:1226-1262 applies a V-gated EOR #$8000 to this result; that is
;       ledger CG-01.
;=======================================================================
~CMPU32 START
        LDA 10,S            ; a_hi
        CMP 6,S             ; b_hi
        BNE _diff
        LDA 8,S             ; a_lo
        CMP 4,S             ; b_lo
        BNE _diff
        LDA #0
        BRA _store
_diff   BCC _less
        LDA #1
        BRA _store
_less   LDA #$FFFF
_store  STA 10,S
        SEP #$20
        LDA 3,S
        STA 9,S
        REP #$20
        LDA 1,S
        STA 7,S
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; 32-BIT SIGNED MULTIPLY  a * b
; Stack on entry: ret(3) b_lo(2) b_hi(2) a_lo(2) a_hi(2)
; Uses shift-and-add on absolute values, applies sign at end
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~MUL32  START
        PHD
        TSC
        SEC
        SBC #12
        TCS
        INC A
        TCD
        LDA 22,S            ; a_lo
        STA <0
        LDA 24,S            ; a_hi
        STA <2
        LDA 18,S            ; b_lo
        STA <4
        LDA 20,S            ; b_hi
        STA <6
        STZ <8              ; res_lo = 0
        STZ <10             ; res_hi = 0
        LDA <6              ; b_hi == 0? (16-bit multiplier fast path)
        BNE _chk_ahi
        LDA <4
        BEQ _done
_floop  LSR <4
        BCC _fshift
        LDA <8
        CLC
        ADC <0
        STA <8
        LDA <10
        ADC <2
        STA <10
        LDA <4
        BEQ _done
_fshift ASL <0
        ROL <2
        BRA _floop
_chk_ahi LDA <2             ; a_hi == 0? (16-bit multiplicand fast path)
        BNE _full
        LDA <0
        BEQ _done
_floop2 LSR <0
        BCC _fsh2
        LDA <8
        CLC
        ADC <4
        STA <8
        LDA <10
        ADC <6
        STA <10
        LDA <0
        BEQ _done
_fsh2   ASL <4
        ROL <6
        BRA _floop2
_full   LDA <0
        ORA <2
        BEQ _done
_loop   LSR <2
        ROR <0
        BCC _skip
        LDA <8
        CLC
        ADC <4
        STA <8
        LDA <10
        ADC <6
        STA <10
        LDA <0
        ORA <2
        BEQ _done
_skip   ASL <4
        ROL <6
        BRA _loop
_done   LDA <8
        STA 22,S
        LDA <10
        STA 24,S
        TSC
        CLC
        ADC #12
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED MULTIPLY
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~UMUL32 START
        PHD
        TSC
        SEC
        SBC #12
        TCS
        INC A
        TCD
        LDA 22,S            ; a_lo
        STA <0
        LDA 24,S            ; a_hi
        STA <2
        LDA 18,S            ; b_lo
        STA <4
        LDA 20,S            ; b_hi
        STA <6
        STZ <8              ; res_lo = 0
        STZ <10             ; res_hi = 0
        LDA <6              ; b_hi == 0? (16-bit multiplier fast path)
        BNE _chk_ahi
        LDA <4
        BEQ _done
_floop  LSR <4
        BCC _fshift
        LDA <8
        CLC
        ADC <0
        STA <8
        LDA <10
        ADC <2
        STA <10
        LDA <4
        BEQ _done
_fshift ASL <0
        ROL <2
        BRA _floop
_chk_ahi LDA <2             ; a_hi == 0? (16-bit multiplicand fast path)
        BNE _full
        LDA <0
        BEQ _done
_floop2 LSR <0
        BCC _fsh2
        LDA <8
        CLC
        ADC <4
        STA <8
        LDA <10
        ADC <6
        STA <10
        LDA <0
        BEQ _done
_fsh2   ASL <4
        ROL <6
        BRA _floop2
_full   LDA <0
        ORA <2
        BEQ _done
_loop   LSR <2
        ROR <0
        BCC _skip
        LDA <8
        CLC
        ADC <4
        STA <8
        LDA <10
        ADC <6
        STA <10
        LDA <0
        ORA <2
        BEQ _done
_skip   ASL <4
        ROL <6
        BRA _loop
_done   LDA <8
        STA 22,S
        LDA <10
        STA 24,S
        TSC
        CLC
        ADC #12
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 16x16->32 UNSIGNED MULTIPLY
; ABI => S   args 4 (16-bit a, 16-bit b) · SP +0 · result replaces args
;            result: 4 bytes on stack (1,S = lo, 3,S = hi)
; IRQ-safe: D = S after PHD, only <6 (b/res_lo) and <8 (a/res_hi) touched.
;=======================================================================
~UMUL16X16 START
        PHD
        TSC
        TCD
        LDA <6
        BIT #$FF00
        BEQ _b8
        LDA <8
        BIT #$FF00
        BNE _full16
        LDY <6              ; a < 256 <= b: swap so 8-bit operand is in <6
        STA <6
        STY <8
_b8     LDA #0              ; 8-iteration fast path: b < 256
        LDX #8
        LSR <6
_lp8    BCC _na8
        CLC
        ADC <8
_na8    ROR A
        ROR <6
        DEX
        BNE _lp8
        ; A = (prod_b2 << 8) | prod_b1, <6 = (prod_b0 << 8) | 0
        SEP #$20
        XBA                 ; A = prod_b2, B = prod_b1
        STA <8              ; res_hi.lo = prod_b2
        STZ <9              ; res_hi.hi = 0
        LDA <7              ; prod_b0
        STA <6              ; res_lo.lo = prod_b0
        XBA                 ; A = prod_b1
        STA <7              ; res_lo.hi = prod_b1
        REP #$20
        PLD
        RTL
_full16 LDA #0              ; A = res_hi
        LDX #16
        LSR <6              ; shift out bit 0 of b
_loop   BCC _noadd
        CLC
        ADC <8              ; res_hi += a (carry = bit 16)
_noadd  ROR A
        ROR <6              ; shift carry into res_lo, next bit of b out
        DEX
        BNE _loop
        STA <8              ; res_hi -> a slot (res_lo is already in <6)
        PLD
        RTL
        ENDP
;=======================================================================
; 16x16->32 SIGNED MULTIPLY
; ABI => S   args 4 (16-bit signed a, 16-bit signed b) · SP +0
;            result: 4 bytes on stack (1,S = lo, 3,S = hi)
; IRQ-safe: 2-byte frame at <1 (above S); <8 = b/res_lo, <10 = a/res_hi.
;=======================================================================
~MUL16X16 START
        PHD
        PHA                 ; reserve 2-byte IRQ-safe frame at <1 (above S)
        TSC
        TCD
        LDA <8              ; check if both operands are non-negative
        ORA <10
        BMI _full16
        LDA <8
        BIT #$FF00
        BEQ _b8
        LDA <10
        BIT #$FF00
        BNE _full16
        LDY <8              ; 0 <= a < 256 <= b: swap
        STA <8
        STY <10
_b8     LDA #0              ; 8-iteration fast path for non-negative operands
        LDX #8
        LSR <8
_lp8    BCC _na8
        CLC
        ADC <10
_na8    ROR A
        ROR <8
        DEX
        BNE _lp8
        SEP #$20
        XBA
        STA <10
        STZ <11
        LDA <9
        STA <8
        XBA
        STA <9
        REP #$20
        PLA
        PLD
        RTL
_full16 LDA <8              ; save original b for sign adjustment
        STA <1
        LDA #0              ; A = res_hi
        LDX #16
        LSR <8
_loop   BCC _noadd
        CLC
        ADC <10
_noadd  ROR A
        ROR <8
        DEX
        BNE _loop
        BIT <10             ; if a < 0: res_hi -= orig_b
        BPL _apos
        SEC
        SBC <1
_apos   BIT <1              ; if orig_b < 0: res_hi -= a
        BPL _bpos
        SEC
        SBC <10
_bpos   STA <10
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 32-BIT SIGNED DIVIDE  a / b -> quotient
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~DIV32  START
; In-place operands: the 6-byte stack frame holds the remainder and the
; quotient sign.  D = S, and the byte at address S is the one the next
; push (an interrupt frame) overwrites, so the frame is addressed from
; <1, not <0: <1/<3 remainder, <5 quotient sign.  The operand slots are
; reached DP-relative: <12 b_lo, <14 b_hi, <16 a_lo, <18 a_hi.  The
; quotient is built directly in the a slot, which is where the result
; belongs.  (IRQ safety: fc1521d dropped the INC A that kept <0 at S+1.)
        PHD
        TSC
        SEC
        SBC #6
        TCS
        TCD
        LDA <14             ; b_hi
        ORA <12             ; b_lo
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <16
        STZ <18
        BRL _store
_rt06   STZ <5              ; sign = 0
        LDA <18
        BPL _apos
        SEC
        LDA #0
        SBC <16
        STA <16
        LDA #0
        SBC <18
        STA <18
        INC <5
_apos   LDA <14
        BPL _bpos
        SEC
        LDA #0
        SBC <12
        STA <12
        LDA #0
        SBC <14
        STA <14
        LDA <5
        EOR #1
        STA <5
_bpos   STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <14             ; 16-bit divisor fast path?
        BNE _full32
        LDA <18             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <16
        ROL A
        BCS _s16
        CMP <12
        BCC _n16
_s16    SBC <12
        INC <16
_n16    DEX
        BNE _d16
        STA <1
        BRA _sign
_div32_16 LDA #0
        LDX #16
_d32h   ASL <18
        ROL A
        BCS _s32h
        CMP <12
        BCC _n32h
_s32h   SBC <12
        INC <18
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <16
        ROL A
        BCS _s32l
        CMP <12
        BCC _n32l
_s32l   SBC <12
        INC <16
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _sign
_full32 LDX #32
_dloop  ASL <16
        ROL <18
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <12
        TAY
        LDA <3
        SBC <14
        BCC _dskip
        STA <3
        STY <1
        INC <16
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <12
        STA <1
        LDA <3
        SBC <14
        STA <3
        INC <16
_dskip  DEX
        BNE _dloop
_sign   LDA <5
        BEQ _store
        SEC
        LDA #0
        SBC <16
        STA <16
        LDA #0
        SBC <18
        STA <18
_store  TSC
        CLC
        ADC #6
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED DIVIDE
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UDIV32 START
; In-place operands: the 4-byte stack frame holds only the remainder.
; D = S, and address S is overwritten by the next push (an interrupt
; frame), so the frame is addressed from <1: <1 rem_lo, <3 rem_hi.  The
; caller's operand slots are reached DP-relative: <10 b_lo, <12 b_hi,
; <14 a_lo, <16 a_hi.  The quotient is built directly in the a slot,
; which is where the result belongs.  (IRQ safety, as ~DIV32.)
        PHD
        TSC
        SEC
        SBC #4
        TCS
        TCD
        LDA <12             ; b_hi
        ORA <10             ; b_lo
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <14
        STZ <16
        BRA _done
_rt06   STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <12             ; 16-bit divisor fast path?
        BNE _full32
        LDA <10             ; power-of-two divisor (e.g. block size)?
        DEC A
        BIT <10
        BNE _np2
        LDA <10
        CMP #1
        BEQ _p2dn
        BIT #$FF00
        BEQ _p2lp
        XBA
        AND #$00FF
        TAY
        LDA <14
        XBA
        AND #$00FF
        STA <1
        LDA <16
        XBA
        AND #$FF00
        ORA <1
        STA <14
        LDA <16
        XBA
        AND #$00FF
        STA <16
        TYA
        CMP #1
        BEQ _p2dn
_p2lp   LSR <16
        ROR <14
        LSR A
        CMP #1
        BNE _p2lp
_p2dn   BRA _done
_np2    LDA <16             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <14
        ROL A
        BCS _s16
        CMP <10
        BCC _n16
_s16    SBC <10
        INC <14
_n16    DEX
        BNE _d16
        STA <1
        BRA _done
_div32_16 LDA #0
        LDX #16
_d32h   ASL <16
        ROL A
        BCS _s32h
        CMP <10
        BCC _n32h
_s32h   SBC <10
        INC <16
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <14
        ROL A
        BCS _s32l
        CMP <10
        BCC _n32l
_s32l   SBC <10
        INC <14
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _done
_full32 LDX #32
_dloop  ASL <14
        ROL <16
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <10
        TAY
        LDA <3
        SBC <12
        BCC _dskip
        STA <3
        STY <1
        INC <14
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <10
        STA <1
        LDA <3
        SBC <12
        STA <3
        INC <14
_dskip  DEX
        BNE _dloop
_done   TSC
        CLC
        ADC #4
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT SIGNED MODULUS  a % b -> remainder
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~MOD32  START
; In-place operands, as ~DIV32: frame starts at <1 (address S belongs to
; the next push): remainder <1/<3 and the remainder sign (<5, = sign of
; dividend); D = S, <12 b_lo, <14 b_hi, <16 a_lo, <18 a_hi.
        PHD
        TSC
        SEC
        SBC #6
        TCS
        TCD
        LDA <14             ; b_hi
        ORA <12             ; b_lo
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <16
        STZ <18
        BRL _store
_rt06   STZ <5              ; sign of remainder = sign of dividend
        LDA <18
        BPL _apos
        SEC
        LDA #0
        SBC <16
        STA <16
        LDA #0
        SBC <18
        STA <18
        INC <5
_apos   LDA <14
        BPL _bpos
        SEC
        LDA #0
        SBC <12
        STA <12
        LDA #0
        SBC <14
        STA <14
_bpos   STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <14             ; 16-bit divisor fast path?
        BNE _full32
        LDA <18             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <16
        ROL A
        BCS _s16
        CMP <12
        BCC _n16
_s16    SBC <12
_n16    DEX
        BNE _d16
        STA <1
        BRA _sign
_div32_16 LDA #0
        LDX #16
_d32h   ASL <18
        ROL A
        BCS _s32h
        CMP <12
        BCC _n32h
_s32h   SBC <12
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <16
        ROL A
        BCS _s32l
        CMP <12
        BCC _n32l
_s32l   SBC <12
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _sign
_full32 LDX #32
_dloop  ASL <16
        ROL <18
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <12
        TAY
        LDA <3
        SBC <14
        BCC _dskip
        STA <3
        STY <1
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <12
        STA <1
        LDA <3
        SBC <14
        STA <3
_dskip  DEX
        BNE _dloop
_sign   LDA <1
        STA <16
        LDA <3
        STA <18
        LDA <5
        BEQ _store
        SEC
        LDA #0
        SBC <16
        STA <16
        LDA #0
        SBC <18
        STA <18
_store  TSC
        CLC
        ADC #6
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED MODULUS
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UMOD32 START
; In-place operands, as ~UDIV32: frame starts at <1 (address S belongs to
; the next push): remainder <1/<3, D = S, <11 b_lo, <13 b_hi, <15 a_lo,
; <17 a_hi.
        PHD
        TSC
        SEC
        SBC #4
        TCS
        TCD
        LDA <12             ; b_hi
        ORA <10             ; b_lo
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <14
        STZ <16
        BRA _exit           ; result already 0: skip the remainder copy
_rt06   STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <12             ; 16-bit divisor fast path?
        BNE _full32
        LDA <10             ; power-of-two divisor (e.g. block size)?
        DEC A
        BIT <10
        BNE _np2
        AND <14
        STA <1
        BRA _done
_np2    LDA <16             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <14
        ROL A
        BCS _s16
        CMP <10
        BCC _n16
_s16    SBC <10
_n16    DEX
        BNE _d16
        STA <1
        BRA _done
_div32_16 LDA #0
        LDX #16
_d32h   ASL <16
        ROL A
        BCS _s32h
        CMP <10
        BCC _n32h
_s32h   SBC <10
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <14
        ROL A
        BCS _s32l
        CMP <10
        BCC _n32l
_s32l   SBC <10
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _done
_full32 LDX #32
_dloop  ASL <14
        ROL <16
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <10
        TAY
        LDA <3
        SBC <12
        BCC _dskip
        STA <3
        STY <1
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <10
        STA <1
        LDA <3
        SBC <12
        STA <3
_dskip  DEX
        BNE _dloop
_done   LDA <1
        STA <14
        LDA <3
        STA <16
_exit   TSC
        CLC
        ADC #4
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED DIVIDE+MODULUS  (a / b, a % b)
; ABI => S   args 8 (a, b) · SP +0 · in-place 8-byte result
;            result: 1,S..4,S = remainder, 5,S..8,S = quotient
; IRQ-safe: 4-byte frame via PHA;PHA, D = S, scratch at <1/<3 (above S).
;=======================================================================
~UDIVMOD32 START
        PHD
        PHA
        PHA
        TSC
        TCD
        LDA <12             ; b_hi
        ORA <10             ; b_lo
        BNE _ok
        LDA #$8001
        STA >~IOError
        STZ <10
        STZ <12
        STZ <14
        STZ <16
        BRA _done
_ok     STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <12             ; 16-bit divisor fast path?
        BNE _full32
        LDA <16             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <14
        ROL A
        BCS _s16
        CMP <10
        BCC _n16
_s16    SBC <10
        INC <14
_n16    DEX
        BNE _d16
        STA <1
        BRA _strem
_div32_16 LDA #0
        LDX #16
_d32h   ASL <16
        ROL A
        BCS _s32h
        CMP <10
        BCC _n32h
_s32h   SBC <10
        INC <16
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <14
        ROL A
        BCS _s32l
        CMP <10
        BCC _n32l
_s32l   SBC <10
        INC <14
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _strem
_full32 LDX #32
_dloop  ASL <14
        ROL <16
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <10
        TAY
        LDA <3
        SBC <12
        BCC _dskip
        STA <3
        STY <1
        INC <14
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <10
        STA <1
        LDA <3
        SBC <12
        STA <3
        INC <14
_dskip  DEX
        BNE _dloop
_strem  LDA <1
        STA <10
        LDA <3
        STA <12
_done   PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED DIVIDE+MODULUS BY 10 (exact Hacker's Delight reciprocal)
; ABI => S   args 4 (32-bit n) · SP +0 · in-place quotient, Y = rem (0..9)
; IRQ-safe: 8-byte frame via 4xPHA, D = S, scratch at <1/<3/<5/<7 (> S).
;=======================================================================
~UDIVMOD10_32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA <16             ; n_hi == 0? (16-bit fast path)
        BNE _full32
        LDA <14
        LSR A
        STA <1              ; n >> 1
        LSR A               ; n >> 2
        CLC
        ADC <1
        STA <1              ; q = (n>>1) + (n>>2)
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1              ; q += q >> 4
        XBA
        AND #$00FF
        CLC
        ADC <1              ; q += q >> 8
        LSR A
        LSR A
        LSR A
        STA <1              ; q >>= 3
        ASL A
        ASL A
        CLC
        ADC <1
        ASL A               ; 10 * q
        STA <5
        LDA <14
        SEC
        SBC <5              ; r = n - 10*q (0..19)
        CMP #10
        BCC _ok16
        SEC
        SBC #10
        INC <1
_ok16   TAY                 ; Y = remainder (0..9)
        LDA <1
        STA <14             ; quot_lo (<16 already 0)
        BRA _done
_full32 LDA <16
        LSR A
        STA <3              ; (n>>1)_hi
        LDA <14
        ROR A
        STA <1              ; (n>>1)_lo
        LDA <3
        LSR A
        STA <7              ; (n>>2)_hi
        LDA <1
        ROR A               ; (n>>2)_lo
        CLC
        ADC <1
        STA <1
        LDA <3
        ADC <7
        STA <3              ; q = (n>>1) + (n>>2)
        LDA <1
        STA <5
        LDA <3
        LDX #4
_sh4    LSR A
        ROR <5
        DEX
        BNE _sh4
        STA <7
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3              ; q += q >> 4
        LDA <1
        XBA
        AND #$00FF
        STA <5
        LDA <3
        XBA
        TAY
        AND #$FF00
        ORA <5
        CLC
        ADC <1
        STA <1
        TYA
        AND #$00FF
        ADC <3
        STA <3              ; q += q >> 8
        LDA <1
        CLC
        ADC <3
        STA <1
        BCC _no16c
        INC <3
_no16c  LDA <3
        LSR A
        ROR <1
        LSR A
        ROR <1
        LSR A
        ROR <1
        STA <3              ; q >>= 3
        LDA <1
        ASL A
        ASL A
        CLC
        ADC <1
        ASL A               ; (10 * q_lo) & 0xFFFF
        STA <5
        LDA <14
        SEC
        SBC <5              ; r = n - 10*q (0..19)
        CMP #10
        BCC _ok32
        SEC
        SBC #10
        INC <1
        BNE _ok32
        INC <3
_ok32   TAY                 ; Y = remainder (0..9)
        LDA <1
        STA <14
        LDA <3
        STA <16
_done   PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED MODULUS BY 10 (exact Hacker's Delight reciprocal)
; ABI => S   args 4 (32-bit n) · SP +0 · in-place 32-bit remainder (0..9)
; IRQ-safe: 8-byte frame via 4xPHA, D = S, scratch at <1/<3/<5/<7 (> S).
;=======================================================================
~UMOD10_32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA <16
        BNE _full32
        LDA <14
        LSR A
        STA <1
        LSR A
        CLC
        ADC <1
        STA <1
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        XBA
        AND #$00FF
        CLC
        ADC <1
        LSR A
        LSR A
        LSR A
        STA <1
        ASL A
        ASL A
        CLC
        ADC <1
        ASL A
        STA <5
        LDA <14
        SEC
        SBC <5
        CMP #10
        BCC _st16
        SEC
        SBC #10
_st16   STA <14
        BRA _done
_full32 LDA <16
        LSR A
        STA <3
        LDA <14
        ROR A
        STA <1
        LDA <3
        LSR A
        STA <7
        LDA <1
        ROR A
        CLC
        ADC <1
        STA <1
        LDA <3
        ADC <7
        STA <3
        LDA <1
        STA <5
        LDA <3
        LDX #4
_sh4    LSR A
        ROR <5
        DEX
        BNE _sh4
        STA <7
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3
        LDA <1
        XBA
        AND #$00FF
        STA <5
        LDA <3
        XBA
        TAY
        AND #$FF00
        ORA <5
        CLC
        ADC <1
        STA <1
        TYA
        AND #$00FF
        ADC <3
        STA <3
        LDA <1
        CLC
        ADC <3
        STA <1
        BCC _no16c
        INC <3
_no16c  LDA <3
        LSR A
        ROR <1
        LSR A
        ROR <1
        LSR A
        ROR <1
        STA <3
        LDA <1
        ASL A
        ASL A
        CLC
        ADC <1
        ASL A
        STA <5
        LDA <14
        SEC
        SBC <5
        CMP #10
        BCC _st32
        SEC
        SBC #10
_st32   STA <14
        STZ <16
_done   PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED DIVIDE+MODULUS BY 3 (exact Hacker's Delight reciprocal)
; ABI => S   args 4 (32-bit n) · SP +0 · in-place quotient, Y = rem (0..2)
; IRQ-safe: 8-byte frame via 4xPHA, D = S, scratch at <1/<3/<5/<7 (> S).
;=======================================================================
~UDIVMOD3_32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA <16
        BNE _full32
        LDA <14
        LSR A
        LSR A
        STA <1              ; n >> 2
        LSR A
        LSR A               ; n >> 4
        CLC
        ADC <1
        STA <1
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        XBA
        AND #$00FF
        CLC
        ADC <1
        STA <1              ; q
        ASL A
        CLC
        ADC <1              ; 3 * q
        STA <5
        LDA <14
        SEC
        SBC <5              ; r (0..8)
_fix16  CMP #3
        BCC _ok16
        SEC
        SBC #3
        INC <1
        BRA _fix16
_ok16   TAY
        LDA <1
        STA <14
        BRA _done
_full32 LDA <14
        STA <1
        LDA <16
        LSR A
        ROR <1
        LSR A
        ROR <1
        STA <3              ; q = n >> 2
        LDA <1
        STA <5
        LDA <3
        LSR A
        ROR <5
        LSR A
        ROR <5
        STA <7              ; t = n >> 4
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3              ; q = (n>>2) + (n>>4)
        LDA <1
        STA <5
        LDA <3
        LDX #4
_sh4    LSR A
        ROR <5
        DEX
        BNE _sh4
        STA <7
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3              ; q += q >> 4
        LDA <1
        XBA
        AND #$00FF
        STA <5
        LDA <3
        XBA
        TAY
        AND #$FF00
        ORA <5
        CLC
        ADC <1
        STA <1
        TYA
        AND #$00FF
        ADC <3
        STA <3              ; q += q >> 8
        LDA <1
        CLC
        ADC <3
        STA <1
        BCC _no16c
        INC <3
_no16c  LDA <1
        ASL A
        CLC
        ADC <1              ; (3 * q_lo) & 0xFFFF
        STA <5
        LDA <14
        SEC
        SBC <5              ; r (0..8)
_fix32  CMP #3
        BCC _ok32
        SEC
        SBC #3
        INC <1
        BNE _fix32
        INC <3
        BRA _fix32
_ok32   TAY
        LDA <1
        STA <14
        LDA <3
        STA <16
_done   PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; 32-BIT UNSIGNED MODULUS BY 3 (exact Hacker's Delight reciprocal)
; ABI => S   args 4 (32-bit n) · SP +0 · in-place 32-bit remainder (0..2)
; IRQ-safe: 8-byte frame via 4xPHA, D = S, scratch at <1/<3/<5/<7 (> S).
;=======================================================================
~UMOD3_32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA <16
        BNE _full32
        LDA <14
        LSR A
        LSR A
        STA <1
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        LSR A
        LSR A
        LSR A
        LSR A
        CLC
        ADC <1
        STA <1
        XBA
        AND #$00FF
        CLC
        ADC <1
        STA <1
        ASL A
        CLC
        ADC <1
        STA <5
        LDA <14
        SEC
        SBC <5
_fix16  CMP #3
        BCC _st16
        SEC
        SBC #3
        BRA _fix16
_st16   STA <14
        BRA _done
_full32 LDA <14
        STA <1
        LDA <16
        LSR A
        ROR <1
        LSR A
        ROR <1
        STA <3
        LDA <1
        STA <5
        LDA <3
        LSR A
        ROR <5
        LSR A
        ROR <5
        STA <7
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3
        LDA <1
        STA <5
        LDA <3
        LDX #4
_sh4    LSR A
        ROR <5
        DEX
        BNE _sh4
        STA <7
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3
        LDA <1
        XBA
        AND #$00FF
        STA <5
        LDA <3
        XBA
        TAY
        AND #$FF00
        ORA <5
        CLC
        ADC <1
        STA <1
        TYA
        AND #$00FF
        ADC <3
        STA <3
        LDA <1
        CLC
        ADC <3
        STA <1
        BCC _no16c
        INC <3
_no16c  LDA <1
        ASL A
        CLC
        ADC <1
        STA <5
        LDA <14
        SEC
        SBC <5
_fix32  CMP #3
        BCC _st32
        SEC
        SBC #3
        BRA _fix32
_st32   STA <14
        STZ <16
_done   PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~SDIVMOD32 - 32-bit signed divide + modulo (quot at 5,S; rem at 1,S)
; ABI => S   args 8 · SP +0 · results in place (1,S rem, 5,S quot)
; NOTE  IRQ-safe: D = S, 8-byte frame at <1..<8 (strictly above S).
;=======================================================================
~SDIVMOD32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA <16             ; b_hi
        ORA <14             ; b_lo
        BNE _ok
        LDA #$8001
        STA >~IOError
        STZ <14
        STZ <16
        STZ <18
        STZ <20
        BRL _done
_ok     STZ <5              ; qsign = 0
        STZ <7              ; rsign = 0
        LDA <20             ; a_hi
        BPL _apos
        LDA #0
        SEC
        SBC <18
        STA <18
        LDA #0
        SBC <20
        STA <20
        INC <5
        INC <7
_apos   LDA <16             ; b_hi
        BPL _bpos
        LDA #0
        SEC
        SBC <14
        STA <14
        LDA #0
        SBC <16
        STA <16
        LDA <5
        EOR #1
        STA <5
_bpos   STZ <1              ; rem_lo
        STZ <3              ; rem_hi
        LDA <16             ; 16-bit divisor fast path?
        BNE _full32
        LDA <20             ; 16-bit dividend?
        BNE _d3216
        LDA #0
        LDX #16
_d16    ASL <18
        ROL A
        BCS _s16
        CMP <14
        BCC _n16
_s16    SBC <14
        INC <18
_n16    DEX
        BNE _d16
        STA <1
        BRA _sign
_d3216  LDA #0
        LDX #16
_d32h   ASL <20
        ROL A
        BCS _s32h
        CMP <14
        BCC _n32h
_s32h   SBC <14
        INC <20
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <18
        ROL A
        BCS _s32l
        CMP <14
        BCC _n32l
_s32l   SBC <14
        INC <18
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _sign
_full32 LDX #32
_dloop  ASL <18
        ROL <20
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <14
        TAY
        LDA <3
        SBC <16
        BCC _dskip
        STA <3
        STY <1
        INC <18
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <14
        STA <1
        LDA <3
        SBC <16
        STA <3
        INC <18
_dskip  DEX
        BNE _dloop
_sign   LDA <1
        STA <14
        LDA <3
        STA <16
        LDA <5
        BEQ _rsign
        LDA #0
        SEC
        SBC <18
        STA <18
        LDA #0
        SBC <20
        STA <20
_rsign  LDA <7
        BEQ _done
        LDA #0
        SEC
        SBC <14
        STA <14
        LDA #0
        SBC <16
        STA <16
_done   PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~SDIVMOD10_32 - 32-bit signed /10 (in-place quot, signed rem in Y)
; ABI => S   args 4 · SP +0 · result in place; rem in Y
;=======================================================================
~SDIVMOD10_32 START
        LDA 6,S
        BPL _pos
        LDA #0
        SEC
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD10_32
        PLA
        EOR #$FFFF
        CLC
        ADC #1
        STA 6,S
        PLA
        EOR #$FFFF
        ADC #0
        STA 6,S
        TYA
        EOR #$FFFF
        INC A
        TAY
        RTL
_pos    PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD10_32
        PLA
        STA 6,S
        PLA
        STA 6,S
        RTL
        ENDP
;=======================================================================
; ~SMOD10_32 - 32-bit signed %10 (in-place 32-bit signed remainder)
; ABI => S   args 4 · SP +0 · result in place
;=======================================================================
~SMOD10_32 START
        LDA 6,S
        BPL _pos
        LDA #0
        SEC
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD10_32
        PLA
        PLA
        TYA
        BEQ _zr
        EOR #$FFFF
        INC A
        STA 4,S
        LDA #$FFFF
        STA 6,S
        RTL
_zr     STA 4,S
        STA 6,S
        RTL
_pos    PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD10_32
        PLA
        PLA
        TYA
        STA 4,S
        LDA #0
        STA 6,S
        RTL
        ENDP
;=======================================================================
; ~SDIVMOD3_32 - 32-bit signed /3 (in-place quot, signed rem in Y)
; ABI => S   args 4 · SP +0 · result in place; rem in Y
;=======================================================================
~SDIVMOD3_32 START
        LDA 6,S
        BPL _pos
        LDA #0
        SEC
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD3_32
        PLA
        EOR #$FFFF
        CLC
        ADC #1
        STA 6,S
        PLA
        EOR #$FFFF
        ADC #0
        STA 6,S
        TYA
        EOR #$FFFF
        INC A
        TAY
        RTL
_pos    PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD3_32
        PLA
        STA 6,S
        PLA
        STA 6,S
        RTL
        ENDP
;=======================================================================
; ~SMOD3_32 - 32-bit signed %3 (in-place 32-bit signed remainder)
; ABI => S   args 4 · SP +0 · result in place
;=======================================================================
~SMOD3_32 START
        LDA 6,S
        BPL _pos
        LDA #0
        SEC
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD3_32
        PLA
        PLA
        TYA
        BEQ _zr
        EOR #$FFFF
        INC A
        STA 4,S
        LDA #$FFFF
        STA 6,S
        RTL
_zr     STA 4,S
        STA 6,S
        RTL
_pos    PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD3_32
        PLA
        PLA
        TYA
        STA 4,S
        LDA #0
        STA 6,S
        RTL
        ENDP
;=======================================================================
; ~UDIVMOD5_32 - 32-bit unsigned /5 (in-place quot, rem in Y)
; ABI => S   args 4 · SP +0 · result in place; rem in Y
;=======================================================================
~UDIVMOD5_32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        ; <1..4 q, <5..8 tmp, <9..12 n; caller x at <18 (lo), <20 (hi)
        LDA <20
        BNE _full
        LDA <18
        PHA
        JSL ~UDIVMOD5_16
        PLA
        STA <18
        BRA _ret
_full   STA <11
        LDA <18
        STA <9
        ; q = (n >> 1) + (n >> 2)
        LDA <11
        LSR A
        STA <3
        LDA <9
        ROR A
        STA <1
        LDA <3
        LSR A
        STA <7
        LDA <1
        ROR A
        CLC
        ADC <1
        STA <1
        LDA <7
        ADC <3
        STA <3
        ; q += q >> 4
        LDA <1
        STA <5
        LDA <3
        STA <7
        LDX #4
_s4     LSR <7
        ROR <5
        DEX
        BNE _s4
        LDA <1
        CLC
        ADC <5
        STA <1
        LDA <3
        ADC <7
        STA <3
        ; q += q >> 8
        LDA <1
        XBA
        AND #$00FF
        STA <5
        LDA <3
        XBA
        AND #$FF00
        ORA <5
        CLC
        ADC <1
        STA <1
        LDA <3
        XBA
        AND #$00FF
        ADC <3
        STA <3
        ; q += q >> 16
        LDA <1
        CLC
        ADC <3
        STA <1
        LDA <3
        ADC #0
        STA <3
        ; q >>= 2
        LSR <3
        ROR <1
        LSR <3
        ROR <1
        ; r = n_lo - 5 * q_lo
        LDA <1
        ASL A
        ASL A
        CLC
        ADC <1
        STA <5
        LDA <9
        SEC
        SBC <5
_adj    CMP #5
        BCC _ok
        SBC #5
        INC <1
        BNE _adj
        INC <3
        BRA _adj
_ok     TAY
        LDA <1
        STA <18
        LDA <3
        STA <20
_ret    PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~UMOD5_32 - 32-bit unsigned %5 (in-place remainder)
; ABI => S   args 4 · SP +0 · result in place
;=======================================================================
~UMOD5_32 START
        LDA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD5_32
        PLA
        PLA
        TYA
        STA 4,S
        LDA #0
        STA 6,S
        RTL
        ENDP
;=======================================================================
; ~UDIVMOD60_32 - 32-bit unsigned /60 (in-place quot, rem 0..59 in Y)
; ABI => S   args 4 · SP +0 · result in place; rem in Y
;=======================================================================
~UDIVMOD60_32 START
        PHD
        PHA
        PHA
        PHA
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        ; <1..4 n, <5..8 q, <9..12 tmp, <13 lo2; caller x at <20 (lo), <22 (hi)
        LDA <22
        BNE _full
        LDA <20
        PHA
        JSL ~UDIVMOD60_16
        PLA
        STA <20
        BRL _ret
_full   STA <3
        LDA <20
        AND #$0003
        STA <13             ; lo2 = x & 3
        LDA <20
        STA <1
        LSR <3
        ROR <1
        LSR <3
        ROR <1              ; n = x >> 2
        ; q = (n >> 4) + (n >> 8)
        LDA <1
        STA <5
        LDA <3
        STA <7
        LDX #4
_s4     LSR <7
        ROR <5
        DEX
        BNE _s4
        LDA <1
        XBA
        AND #$00FF
        STA <9
        LDA <3
        XBA
        AND #$FF00
        ORA <9
        CLC
        ADC <5
        STA <5
        LDA <3
        XBA
        AND #$00FF
        ADC <7
        STA <7
        ; q += q >> 8
        LDA <5
        XBA
        AND #$00FF
        STA <9
        LDA <7
        XBA
        AND #$FF00
        ORA <9
        CLC
        ADC <5
        STA <5
        LDA <7
        XBA
        AND #$00FF
        ADC <7
        STA <7
        ; q += q >> 16
        LDA <5
        CLC
        ADC <7
        STA <5
        LDA <7
        ADC #0
        STA <7
        ; r = n_lo - 15 * q_lo
        LDA <5
        ASL A
        ASL A
        ASL A
        ASL A
        SEC
        SBC <5
        STA <9
        LDA <1
        SEC
        SBC <9
_adj    CMP #15
        BCC _ok
        SBC #15
        INC <5
        BNE _adj
        INC <7
        BRA _adj
_ok     ASL A
        ASL A
        ORA <13
        TAY
        LDA <5
        STA <20
        LDA <7
        STA <22
_ret    PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
;=======================================================================
; ~UMOD60_32 - 32-bit unsigned %60 (in-place remainder)
; ABI => S   args 4 · SP +0 · result in place
;=======================================================================
~UMOD60_32 START
        LDA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD60_32
        PLA
        PLA
        TYA
        STA 4,S
        LDA #0
        STA 6,S
        RTL
        ENDP
;=======================================================================
; ~UMOD100_32 - 32-bit unsigned %100 (in-place remainder)
; ABI => S   args 4 · SP +0 · result in place
;=======================================================================
~UMOD100_32 START
        LDA 6,S
        PHA
        LDA 6,S
        PHA
        JSL ~UDIVMOD10_32   ; quot at 1,S..4,S, r0 in Y
        PHY                 ; save r0 at 1,S; quot now at 3,S..6,S
        LDA 5,S
        PHA
        LDA 5,S
        PHA
        JSL ~UDIVMOD10_32   ; r1 in Y
        PLA
        PLA
        ; rem = r1 * 10 + r0
        TYA
        ASL A               ; 2*r1
        STA 3,S             ; reuse dead quot slot
        ASL A
        ASL A               ; 8*r1
        CLC
        ADC 3,S             ; 10*r1
        ADC 1,S             ; + r0 (C=0 since 10*r1 <= 90)
        PLY                 ; pop r0
        PLX                 ; pop dead quot_lo
        PLX                 ; pop dead quot_hi
        STA 4,S
        LDA #0
        STA 6,S
        RTL
        ENDP
;=======================================================================
; 32-BIT SHIFT LEFT  a << b
; Stack on entry: ret(3) count(4) a_lo(2) a_hi(2)
; The shift count occupies a FULL 32-BIT SLOT even though only its low word
; is used (and only the low 5 bits of that).  Corrected here: the line used
; to read "b(2)", which contradicted the offsets on the next line and the
; 8 argument bytes the epilogue removes.
; Offsets: ret=1, count_lo=4, count_hi=6, a_lo=8, a_hi=10
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  shift count is masked (AND #$001F), not saturated: x<<32 computes
;       x<<0.
; NOTE  the shift count occupies a full 32-bit slot (4,S..6,S); operand a is
;       at 8,S..10,S.
;=======================================================================
~SHL32  START
        PHD
        TSC
        TCD
        LDA <6              ; count (4,S before PHD)
        AND #$001F
        CMP #16
        BCC _chk8
        SEC
        SBC #16
        LDY <10             ; a_hi = a_lo, a_lo = 0
        STY <12
        STZ <10
_chk8   CMP #8
        BCC _bits
        SEC
        SBC #8
        TAX                 ; save remaining bit count (0..7)
        SEP #$20
        LDA <12             ; shift 32-bit left by 8 bits
        STA <13
        LDA <11
        STA <12
        LDA <10
        STA <11
        STZ <10
        REP #$20
        BRA _go
_bits   TAX
_go     LDA <12             ; a_hi (10,S before PHD)
        BRA _test
_loop   ASL <10             ; a_lo (8,S before PHD)
        ROL A
_test   DEX
        BPL _loop
        STA <12
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT LOGICAL SHIFT RIGHT (unsigned)
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  shift count is masked (AND #$001F), not saturated: x<<32 computes
;       x<<0.
; NOTE  the shift count occupies a full 32-bit slot (4,S..6,S); operand a is
;       at 8,S..10,S.
;=======================================================================
~LSHR32 START
        PHD
        TSC
        TCD
        LDA <6              ; count
        AND #$001F
        CMP #16
        BCC _chk8
        SEC
        SBC #16
        LDY <12             ; a_lo = a_hi, a_hi = 0
        STY <10
        STZ <12
_chk8   CMP #8
        BCC _bits
        SEC
        SBC #8
        TAX
        SEP #$20
        LDA <11             ; shift 32-bit right by 8 bits
        STA <10
        LDA <12
        STA <11
        LDA <13
        STA <12
        STZ <13
        REP #$20
        BRA _go
_bits   TAX
_go     LDA <12             ; a_hi
        BRA _test
_loop   LSR A
        ROR <10             ; a_lo
_test   DEX
        BPL _loop
        STA <12
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; 32-BIT ARITHMETIC SHIFT RIGHT (signed)
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  shift count is masked (AND #$001F), not saturated: x<<32 computes
;       x<<0.
; NOTE  the shift count occupies a full 32-bit slot (4,S..6,S); operand a is
;       at 8,S..10,S.
;=======================================================================
~ASHR32 START
        PHD
        TSC
        TCD
        LDA <6              ; count
        AND #$001F
        CMP #16
        BCC _chk8
        SEC
        SBC #16
        TAX
        LDA <12             ; a_lo = a_hi, a_hi = sign_ext(a_hi)
        STA <10
        ASL A
        LDA #0
        BCC _s16p
        DEC A               ; $FFFF
_s16p   STA <12
        TXA
_chk8   CMP #8
        BCC _bits
        SEC
        SBC #8
        TAX
        SEP #$20
        LDA <11             ; arithmetic shift right by 8 bits
        STA <10
        LDA <12
        STA <11
        LDA <13
        STA <12
        STZ <13
        BPL _s8p
        DEC <13
_s8p
        REP #$20
        BRA _go
_bits   TAX
_go     LDA <12             ; a_hi
        BRA _test
_loop   CMP #$8000
        ROR A
        ROR <10             ; a_lo
_test   DEX
        BPL _loop
        STA <12
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; BLOCK MOVE  ~BLKMOV
; Stack: ret(3) size(2) src_ptr(4) dst_ptr(4)
; Copies size bytes from src to dst. All params consumed.
; The code generator pushes: dst_ptr, src_ptr, PEA size, JSL ~BLKMOV
; ABI => S   args 10 · SP +10 · callee cleans; caller removes nothing
;            result: none
;=======================================================================
~BLKMOV START
        PHD
        TSC
        TCD
        LDY #0
        LDA <6              ; size (4,S before PHD)
        BEQ _done
        TAX
_loop   SEP #$20
        LDA [<8],Y          ; src (6,S before PHD)
        STA [<12],Y         ; dst (10,S before PHD)
        REP #$20
        INY
        DEX
        BNE _loop
_done   PLD
        SEP #$20
        LDA 3,S
        STA 13,S
        REP #$20
        LDA 1,S
        STA 11,S
        PLA
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; INDIRECT CALL  ~CALLIND
; Stack: ret(3) func_ptr(4)
; Calls through the function pointer. The function pointer is consumed.
; The target function's parameters are below on the stack.
; ABI => S   args 4 · SP +4 · callee cleans; caller removes nothing
;            result: none -- tail-transfers to the pointer; the target's own
;            args sit below
; NOTE  the target's RTL returns directly to ~CALLIND's caller: the return
;       address is slid up over the consumed pointer BEFORE the JML, so
;       exactly one return frame is live.
; NOTE  bank-clean (ledger RT-04, fixed for GSnux R0 (6)): the transfer is an
;       RTL through a pushed frame holding target-1, not JML [abs] (which read
;       its target from bank $00 and failed outside bank 0).
; NOTE  X reaches the target unchanged (ledger CC-78): a long long call
;       passes its result space's address in X.  A and Y are clobbered.
;=======================================================================
~CALLIND START
; Tail-transfer through an RTL frame holding target-1.  GSnux R0 (6) /
; ledger RT-04: this was `JML [_ptr]`, JML [abs], which reads its target
; from bank $00 at _ptr's low 16 bits whatever DBR is, so every indirect
; call made by a program loaded outside bank 0 jumped to garbage.  RTL
; pulls PCL, PCH, PBR and adds 1 to the 16-bit PC without carrying into
; the bank, so target-1 needs no borrow even when the offset is $0000.
; The frame is rebuilt in place, bytes 1-7 = ret(3) ptr(4) becoming
; 2-4 = target-1 and 5-7 = ret, then byte 1 is dropped; each byte is read
; before it is overwritten.
        LDA 4,S             ; ptr offset
        DEC A
        TAY                 ; Y = target offset - 1
        SEP #$20            ; 8-bit A (not X: SEP #$10 would zero X's and Y's high bytes)
        LDA 6,S             ; ptr bank
        STA 4,S             ; byte 4: the target's bank
        LDA 3,S             ; our return bank
        STA 7,S             ; byte 7
        REP #$20
        LDA 1,S             ; our return offset
        STA 5,S             ; bytes 5-6
        TYA
        STA 2,S             ; bytes 2-3: the target's offset - 1
        SEP #$20
        PLA                 ; drop byte 1
        REP #$20
        RTL
        ENDP

;***********************************************************************
;*                                                                     *
;*  PASCAL I/O RUNTIME                                                 *
;*  Uses IIgs Text Tool Set (tool $0C) for console output.             *
;*  When ~IOFile is non-zero, I/O is redirected to a GS/OS file.       *
;*  crt0.s must call TextStartUp ($020C) before any I/O.               *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~IOFile - Global file I/O context pointer (4 bytes)
; When 0, I/O goes to console (TextTools). When non-zero, points to
; a File Control Block (FCB) and I/O goes through GS/OS Read/Write.
; ABI  data segment -- 4-byte global; no calling convention.
;=======================================================================
~IOFile START
        DC  I4'0'
        ENDP

;=======================================================================
; ~IOError - Global I/O error code (2 bytes)
; Set by any GS/OS call that fails. Read and cleared by ioresult.
; ABI  data segment -- 2-byte global; no calling convention.
;=======================================================================
~IOError START
        DC  I2'0'
        ENDP

;=======================================================================
; ~InBack - One character of input pushback.  Ledger PC-24.
; +0 word: the character + $0100, or 0 when empty; +2 long: the ~IOFile
; it came from (0 = console).  ~InputChar hands it back only to a read
; from that same source, the way Pascal's buffer variable f^ belongs to f.
; ABI  data segment -- 6-byte global; no calling convention.
;=======================================================================
~InBack START
        DC  I2'0'
        DC  I4'0'
        ENDP

;=======================================================================
; ~UnreadChar - Hand one character back to the current input source.
; Ledger PC-24.  A number reader stops at the first character that is not
; part of the number (ISO 7185 6.9.1) and must leave it for the next read
; or readln.  A = the character.  One character deep: a second unread
; replaces the first.
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: none (A, X clobbered)
; NOTE  internal helper, not a PC_CUP target.
;=======================================================================
~UnreadChar START
        AND #$00FF
        ORA #$0100
        STA >~InBack
        LDA >~IOFile
        STA >~InBack+2
        LDA >~IOFile+2
        STA >~InBack+4
        RTL
        ENDP

;=======================================================================
; ~InputAtEOF - Is the current input at its end?
; C set when ~IOFile is a file whose FCB eof flag is set or when ~IOError
; is set (~InputChar then returns CR for ever); A = CR then.  The console
; has no end (the machine waits for a key): C clear.  Ledgers PC-24/RT-10:
; the number readers skip line ends and stop here instead of spinning.
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: C flag; A, Y clobbered
; NOTE  internal helper, not a PC_CUP target.
;=======================================================================
~InputAtEOF START
        LDA >~IOFile
        ORA >~IOFile+2
        BEQ _no
        LDA >~IOError
        BNE _yes
        LDA >~IOFile
        STA _fptr
        LDA >~IOFile+2
        STA _fptr+2
; Ledger RT-02: point DP at _fptr for the indirect-long read, then restore.
        PHD
        LDA #_fptr
        TCD
        LDY #4               ; FCB+4 = eof_flag
        LDA [<0],Y
        PLD
        AND #$00FF
        BNE _yes
_no     CLC
        RTL
_yes    LDA #$000D
        SEC
        RTL
_fptr   DS  4
        ENDP

;=======================================================================
; ~OutputChar - Low-level character output routing
; A = character to output (16-bit, low byte used)
; If ~IOFile = 0: TextTools WriteChar ($180C)
; If ~IOFile != 0: GS/OS Write 1 byte to file's refnum
; Preserves all registers except A. Uses JSL calling convention.
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: none -- the character is passed IN A
; NOTE  internal helper, not a PC_CUP target: no stack arguments, char in A.
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~OutputChar START
        PHA                  ; save char
        LDA >~IOFile
        ORA >~IOFile+2
        BNE _file
; Console path: TextTools WriteChar
        PLA                  ; restore char
        PHA                  ; push for WriteChar
        LDX #$180C           ; WriteChar (tool $0C, func $18)
        JSL $E10000
        RTL
_file
; File path: GS/OS Write 1 byte
        PLA                  ; restore char
        SEP #$20
        STA >_buf            ; store byte to write
        REP #$20
; Load refnum from FCB (offset +0)
        LDA >~IOFile
        STA _fptr
        LDA >~IOFile+2
        STA _fptr+2
; Ledger RT-02: point DP at _fptr for the indirect-long read, then restore.
        PHD
        LDA #_fptr
        TCD
        LDA [<0]             ; refnum at FCB+0
        PLD
        STA _wp+2            ; store in pblock refNum field
; GS/OS Write
        JSL $E100A8
        DC  I2'$2013'        ; Write
        DC  I4'_wp'
        BCC _wok
        STA >~IOError        ; store error code
_wok    RTL
_wp     DC  I2'4'            ; pCount = 4
        DC  I2'0'            ; refNum (filled in)
        DC  I4'_buf'         ; dataBuffer
        DC  I4'1'            ; requestCount = 1 byte
        DC  I4'0'            ; transferCount (result)
_buf    DC  I1'0'
_fptr   DS  4
        ENDP

;=======================================================================
; ~InputChar - Low-level character input routing
; If ~IOFile = 0: TextTools ReadChar ($220C)
; If ~IOFile != 0: GS/OS Read 1 byte from file's refnum
; Returns character in A (16-bit, high byte zero).
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: A = character (word, high byte 0); $000D on error or EOF
; NOTE  internal helper, not a PC_CUP target.
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~InputChar START
; Ledger PC-24: a character handed back (~UnreadChar) by a read of this
; same source comes first.
        LDA >~InBack
        BEQ _fresh
        LDA >~InBack+2
        CMP >~IOFile
        BNE _fresh
        LDA >~InBack+4
        CMP >~IOFile+2
        BNE _fresh
        LDA >~InBack
        AND #$00FF
        PHA
        LDA #$0000
        STA >~InBack
        PLA
        RTL
_fresh
        LDA >~IOFile
        ORA >~IOFile+2
        BNE _file
; Console path: TextTools ReadChar(echoFlag): result word, then the flag.
; Ledger RT-09: the flag was missing, so the tool took the result word as
; the flag and left the character two bytes below the PLA, on the caller's
; return address (Apple's Animation/InitSeg.aii pushes both).
        PEA $0000            ; space for result
        PEA $0000            ; echoFlag = 0 (no echo)
        LDX #$220C           ; ReadChar (tool $0C, func $22)
        JSL $E10000
        PLA                  ; character in A
        AND #$00FF
        RTL
_file
; File path: GS/OS Read 1 byte
        LDA >~IOFile
        STA _fptr
        LDA >~IOFile+2
        STA _fptr+2
; Ledger RT-02: point DP at _fptr for the indirect-long read, then restore.
        PHD
        LDA #_fptr
        TCD
        LDA [<0]             ; refnum at FCB+0
        PLD
        STA _rp+2            ; store in pblock refNum field
; GS/OS Read
        JSL $E100A8
        DC  I2'$2012'        ; Read
        DC  I4'_rp'
        BCC _rok
        STA >~IOError        ; store error code
; On error (e.g. EOF), return $000D (CR) to terminate reads gracefully
        LDA #$000D
        RTL
_rok
; Check transferCount — if 0, we hit EOF
        LDA _rp+12           ; transferCount low word
        BNE _gotchar
; EOF: set eof_flag in FCB and return CR
        LDY #4               ; FCB+4 = eof_flag
        LDA #1
; Ledger RT-02: save the value across the LDA that TCD needs.
        PHD
        PHA
        LDA #_fptr
        TCD
        PLA
        STA [<0],Y
        PLD
        LDA #$000D           ; return CR
        RTL
_gotchar
        LDA >_buf
        AND #$00FF
        RTL
_rp     DC  I2'4'            ; pCount = 4
        DC  I2'0'            ; refNum (filled in)
        DC  I4'_buf'         ; dataBuffer
        DC  I4'1'            ; requestCount = 1 byte
        DC  I4'0'            ; transferCount (result)
_buf    DC  I1'0'
_fptr   DS  4
        ENDP

;=======================================================================
; ~WriteChar  - Write a single character
; Stack on entry: ret(3) char(2)
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: none
;=======================================================================
~WriteChar START
        LDA 4,S             ; character value
        JSL ~OutputChar      ; route to console or file
; CUP handler cleans args
        RTL
        ENDP

;=======================================================================
; ~WriteLn  - Write a newline (CR)
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: none
;=======================================================================
~WriteLn START
        LDA #$000D           ; CR character
        JSL ~OutputChar      ; route to console or file
        RTL
        ENDP

;=======================================================================
; ~WriteIntW - Write a 16-bit signed integer right-aligned in a field
; Stack on entry: ret(3) width(2) value(2)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;
; Ledger PC-15.  `write(i:8)` parsed, attached fmt_width, and then dropped it:
; the runtime had no width-aware writer, so every formatted Pascal report came
; out unformatted.  sema.c warned rather than failing, which is honest but does
; not print the report the program asked for.
;
; Counts the characters ~WriteInt is about to emit (digits, plus a minus sign
; for a negative), emits `width - that` leading spaces, and delegates.  ISO 7185:
; a field narrower than the value is NOT truncated, it just overflows.
;=======================================================================
~WriteIntW START
; The caller pushes VALUE first (emit_expr(arg)) then WIDTH, so width is the
; shallower of the two: 4,S is width and 6,S is value.  Getting these the wrong
; way round printed the width as the value and padded by the value.
        REP #$30             ; 16-bit A/X/Y: ~OutputChar and ~WriteInt below may
                             ; leave the accumulator 8-bit, and an 8-bit DEA/BNE
                             ; on _pad loops 256 times per space.
        LDA 6,S              ; value
        STA _v
        LDA 4,S              ; width
        STA _w
; count = 1 for a minus sign
        STZ _n
        LDA _v
        BPL _abs
        LDA #$0001
        STA _n
        LDA _v
        EOR #$FFFF
        INA
_abs    STA _t               ; |value|
; digits: at least one, then one per division by ten
        LDA _n
        INA
        STA _n               ; n = signlen + 1
_cnt    LDA _t
        CMP #$000A
        BCC _padded          ; < 10 -> no more digits to count
        LDX #16
        STZ _r
_dl     ASL _t
        ROL _r
        LDA _r
        SEC
        SBC #$000A
        BCC _ds
        STA _r
        INC _t
_ds     DEX
        BNE _dl
        LDA _n
        INA
        STA _n
        BRA _cnt
_padded
; emit (width - n) spaces, if any
        LDA _w
        SEC
        SBC _n
        BMI _emit
        BEQ _emit
        STA _pad
_sp     LDA #$0020           ; ' '
        JSL ~OutputChar
        REP #$30             ; ~OutputChar may return in 8-bit mode
        LDA _pad
        DEA
        STA _pad
        BNE _sp
_emit
        LDA _v
        PHA
        JSL ~WriteInt
        PLA
        RTL
_v      DS  2
_w      DS  2
_n      DS  2
_t      DS  2
_r      DS  2
_pad    DS  2
        ENDP

;=======================================================================
; ~WriteInt  - Write a 16-bit signed integer as decimal
; Stack on entry: ret(3) value(2)
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: none
;=======================================================================
~WriteInt START
        LDA 4,S             ; value
        STA _val
; Check for negative
        BPL _pos
        LDA #$002D           ; '-'
        JSL ~OutputChar
; Negate
        LDA _val
        EOR #$FFFF
        INA
        STA _val
_pos
; Convert to decimal digits (up to 5 digits for 16-bit)
        STZ _len
        LDA _val
; Division loop: extract digits right-to-left
_cvt    STZ _rem
        LDX #16
_dloop  ASL A
        ROL _rem
        PHA
        LDA _rem
        SEC
        SBC #10
        BCC _dskip
        STA _rem
        PLA
        INA
        BRA _dnext
_dskip  PLA
_dnext  DEX
        BNE _dloop
; A = quotient, _rem = remainder (one digit)
        PHA                  ; save quotient
        LDX _len
        LDA _rem
        ORA #$0030           ; ASCII '0'
        STA _buf,X
        INX
        STX _len
        PLA                  ; restore quotient
        BNE _cvt
; Output digits in reverse order
        LDX _len
        BEQ _done
_out    DEX
        LDA _buf,X
        AND #$00FF
        JSL ~OutputChar
        LDX _len
        DEX
        STX _len
        BNE _out
_done
; CUP handler cleans args
        RTL
_val    DS  2
_rem    DS  2
_len    DS  2
_buf    DS  10
        ENDP

;=======================================================================
; ~WriteLong  - Write a 32-bit signed long as decimal
; Stack on entry: ret(3) lo(2) hi(2)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;=======================================================================
~WriteLong START
        LDA 4,S             ; lo
        STA _val
        LDA 6,S             ; hi
        STA _val+2
; Check negative
        BPL _pos
        LDA #$002D
        JSL ~OutputChar
; Negate 32-bit
        SEC
        LDA #0
        SBC _val
        STA _val
        LDA #0
        SBC _val+2
        STA _val+2
_pos
; Convert to decimal (up to 10 digits for 32-bit)
        STZ _len
_cvt
; 32-bit divide by 10: _val = _val / 10, remainder in _rem
        STZ _rem
        LDX #32
        CLC
_dloop  ROL _val
        ROL _val+2
        ROL _rem
        LDA _rem
        SEC
        SBC #10
        BCC _dskip
        STA _rem
        SEC
        BRA _dset
_dskip  CLC
_dset   DEX
        BNE _dloop
        ROL _val
        ROL _val+2
; _val = quotient, _rem = remainder
        LDX _len
        LDA _rem
        ORA #$0030
        STA _buf,X
        INX
        STX _len
; Check if quotient is zero
        LDA _val
        ORA _val+2
        BNE _cvt
; Output in reverse
        LDX _len
        BEQ _done
_out    DEX
        LDA _buf,X
        AND #$00FF
        JSL ~OutputChar
        LDX _len
        DEX
        STX _len
        BNE _out
_done
; CUP handler cleans args
        RTL
_val    DS  4
_rem    DS  2
_len    DS  2
_buf    DS  20
        ENDP

;=======================================================================
; ~WriteString  - Write a Pascal string (length-prefixed)
; Stack on entry: ret(3) ptr(4)
; ptr points to: [length_byte] [char1] [char2] ...
;
; Saves caller's DP, sets DP to point at this proc's _ptr/_len data
; so the [_ptr] / [_ptr],Y indirect-long loads access the storage at
; DP+0 / DP+0,Y rather than wherever the caller's DP happened to be.
; Without this, callers (pciigs main with DP=frame_base) make our
; DP-indirect loads read garbage.  Restore DP before RTL.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;=======================================================================
~WriteString START
        PHD                  ; save caller's DP
        LDA #_ptr            ; address of this proc's _ptr storage
        TCD                  ; DP = _ptr address (offset 0 = _ptr, +4 = _len)
        LDA 6,S              ; ptr_lo (4,S bumped by PHD's 2 bytes)
        STA <0               ; force DP, offset 0 = _ptr
        LDA 8,S              ; ptr_hi (bank)
        STA <2               ; DP+2 = _ptr+2
; Read length byte
        SEP #$20
        LDA [<0]             ; DP indirect long at offset 0
        REP #$20
        AND #$00FF
        BEQ _done
        STA <4               ; DP+4 = _len
        LDY #1
_loop   SEP #$20
        LDA [<0],Y
        REP #$20
        AND #$00FF
        PHY
        JSL ~OutputChar
        PLY
        INY
        DEC <4               ; DEC _len at DP+4
        BNE _loop
_done
        PLD                  ; restore caller's DP
        RTL
_ptr    DS  4                ; offset 0 within DP — see TCD above
_len    DS  2                ; offset 4
        ENDP

;=======================================================================
; ~WriteBool  - Write "TRUE" or "FALSE"
; Stack on entry: ret(3) value(2)
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: none
;=======================================================================
~WriteBool START
        LDA 4,S
        BEQ _false
; TRUE
        LDA #$0054            ; 'T'
        JSL ~OutputChar
        LDA #$0052            ; 'R'
        JSL ~OutputChar
        LDA #$0055            ; 'U'
        JSL ~OutputChar
        LDA #$0045            ; 'E'
        JSL ~OutputChar
        BRA _done
_false
        LDA #$0046            ; 'F'
        JSL ~OutputChar
        LDA #$0041            ; 'A'
        JSL ~OutputChar
        LDA #$004C            ; 'L'
        JSL ~OutputChar
        LDA #$0053            ; 'S'
        JSL ~OutputChar
        LDA #$0045            ; 'E'
        JSL ~OutputChar
_done
; CUP handler cleans args
        RTL
        ENDP

;=======================================================================
; ~WriteReal  - Write a floating-point value
;
; *** NOT YET IMPLEMENTED — DELIBERATELY DEFERRED ***
;
; Stack on entry: ret(3) val(10)
;
; STATUS: This routine does NOT format the real value.  It emits the
; self-identifying literal "<real:unimpl>" so that any program which
; write()s a real produces output that is UNMISTAKABLY a placeholder
; rather than a plausible-but-wrong number.  (The prior placeholder
; was easy to misread as intentional debug text.)
;
; WHY DEFERRED (not built here): a correct implementation must render
; the 10-byte SANE Extended value to Pascal's default FLOAT format via
; SANE FP816 FB2D (binary->decimal record) + a decform record, then
; format sign/exponent/significand/field-width into ASCII.  That
; formatter is only trustworthy once validated against Apple Numerics
; reference vectors under a 65816 emulator (runiigs), which is not in
; this build loop.  Shipping an untested float formatter risks emitting
; plausible-but-WRONG numbers — strictly worse than a marked placeholder.
; It is intentionally left as a tracked, loud gap; see the structural
; gate check_rt_writereal_new.cmake which asserts this deferral stays
; documented so it cannot silently regress to a fake "done" state.
;
; The routine still consumes its 10-byte argument via the CUP handler,
; so callers remain link- and stack-safe until the real formatter lands.
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: none
;=======================================================================
~WriteReal START
; Emit "<real:unimpl>" — a loud, self-identifying not-implemented marker.
        LDA #$003C            ; '<'
        JSL ~OutputChar
        LDA #$0072            ; 'r'
        JSL ~OutputChar
        LDA #$0065            ; 'e'
        JSL ~OutputChar
        LDA #$0061            ; 'a'
        JSL ~OutputChar
        LDA #$006C            ; 'l'
        JSL ~OutputChar
        LDA #$003A            ; ':'
        JSL ~OutputChar
        LDA #$0075            ; 'u'
        JSL ~OutputChar
        LDA #$006E            ; 'n'
        JSL ~OutputChar
        LDA #$0069            ; 'i'
        JSL ~OutputChar
        LDA #$006D            ; 'm'
        JSL ~OutputChar
        LDA #$0070            ; 'p'
        JSL ~OutputChar
        LDA #$006C            ; 'l'
        JSL ~OutputChar
        LDA #$003E            ; '>'
        JSL ~OutputChar
; CUP handler cleans args (10-byte real consumed by caller convention)
        RTL
        ENDP

;=======================================================================
; ~ReadChar  - Read one character, store via pointer
; Stack on entry: ret(3) ptr(4)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~ReadChar START
        LDA 4,S
        STA _ptr
        LDA 6,S
        STA _ptr+2
; Read one character via ~InputChar (routes to console or file)
        JSL ~InputChar       ; returns char in A (16-bit, low byte)
; Store to pointer.  Ledger RT-02: `STA [_ptr]` names an ABSOLUTE label, and the
; 65816 has no absolute-indirect-long mode, so the assembler encoded
; direct-page-indirect-long with a one-byte operand equal to _ptr's
; segment-relative offset -- storing through DP+$xx, which every compiled
; caller's TSC/TCD prologue has pointed at the CALLER'S STACK FRAME.
; Point DP at _ptr for the dereference and restore it, saving the character
; across the `LDA #_ptr` that TCD needs.
        PHD
        PHA                  ; the character
        LDA #_ptr
        TCD
        PLA
        SEP #$20
        STA [<0]
        REP #$20
        PLD
; CUP handler cleans args
        RTL
_ptr    DS  4
        ENDP

;=======================================================================
; ~ScanInt  - Scan a signed decimal integer from the current input
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: A = low word, X = high word (32-bit, wraps)
; NOTE  internal helper of ~ReadInt and ~ReadLong, not a PC_CUP target.
;
; Ledger RT-10.  ISO 7185 6.9.1: blanks, tabs and line ends are skipped,
; then [+|-] digits; the character after the digits is handed back
; (~UnreadChar, PC-24) for the next read or readln.  ~ReadInt and
; ~ReadLong used to read to the end of the line, skipping every non-digit
; and honouring a '-' anywhere, so `read(i, j)` on "-123 45" stored -12345
; in i and took j from the next line, and a readln after them waited for a
; second line end.  No digits reads 0; at the end of a file it stops.
;=======================================================================
~ScanInt START
        STZ _val
        STZ _val+2
        STZ _neg
_skip   JSL ~InputChar
        CMP #$0020           ; blank
        BEQ _skip
        CMP #$0009           ; tab
        BEQ _skip
        CMP #$000D           ; line end
        BNE _sign
        JSL ~InputAtEOF
        BCC _skip
        BRA _fin             ; end of input: 0, the CR handed back
_sign   CMP #$002D           ; '-'
        BNE _plus
        INC _neg
        BRA _next
_plus   CMP #$002B           ; '+'
        BNE _dig
_next   JSL ~InputChar
_dig    CMP #$0030
        BCC _fin
        CMP #$003A
        BCS _fin
        SEC
        SBC #$0030
        STA _digit
; val = val * 10 + digit (32-bit): val*8 + val*2
        ASL _val
        ROL _val+2
        LDA _val
        STA _tmp
        LDA _val+2
        STA _tmp+2
        ASL _val
        ROL _val+2
        ASL _val
        ROL _val+2
        LDA _val
        CLC
        ADC _tmp
        STA _val
        LDA _val+2
        ADC _tmp+2
        STA _val+2
        LDA _val
        CLC
        ADC _digit
        STA _val
        LDA _val+2
        ADC #0
        STA _val+2
        JSL ~InputChar
        BRA _dig
_fin    JSL ~UnreadChar      ; A = the character after the number
        LDA _neg
        BEQ _ret
        LDA _val             ; 32-bit negate
        EOR #$FFFF
        STA _val
        LDA _val+2
        EOR #$FFFF
        STA _val+2
        INC _val
        BNE _ret
        INC _val+2
_ret    LDA _val
        LDX _val+2
        RTL
_val    DS  4
_neg    DS  2
_digit  DS  2
_tmp    DS  4
        ENDP

;=======================================================================
; ~ReadInt  - Read a decimal integer, store via pointer
; Stack on entry: ret(3) ptr(4)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
; Ledger RT-10: the number is scanned by ~ScanInt.  Ledger RT-02: the
; store points DP at the pointer (PHD / LDA #_x / TCD / [<0] / PLD); an
; absolute `[_x]` encodes as direct-page indirect and lands in the
; caller's frame (asmiigs rejects it, ASM-02).
;=======================================================================
~ReadInt START
        LDA 4,S
        STA _ptr
        LDA 6,S
        STA _ptr+2
        JSL ~ScanInt         ; A = low word
        PHD
        PHA
        LDA #_ptr
        TCD
        PLA
        STA [<0]
        PLD
; CUP handler cleans args
        RTL
_ptr    DS  4
        ENDP

;=======================================================================
; ~ReadLong  - Read a decimal 32-bit integer, store via pointer
; Stack on entry: ret(3) ptr(4)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
; Ledger RT-10: the number is scanned by ~ScanInt.  Ledger RT-02: the
; store points DP at the pointer, as ~ReadInt does.
;=======================================================================
~ReadLong START
        LDA 4,S
        STA _ptr
        LDA 6,S
        STA _ptr+2
        JSL ~ScanInt         ; A = low word, X = high word
        STA _val
        STX _val+2
        PHD
        LDA #_ptr
        TCD
        LDA >_val
        STA [<0]
        LDY #2
        LDA >_val+2
        STA [<0],Y
        PLD
; CUP handler cleans args
        RTL
_ptr    DS  4
_val    DS  4
        ENDP

;=======================================================================
; ~ReadReal  - Read a real number (Pascal read of real/double/extended)
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: SANE extended in ~RealVal; A = its offset, X = its
;            bank (the CG-11 floating-result convention)
;
; Ledger PC-24.  ORCA/Pascal reads a real with ~READREAL and then stores
; the value at the variable's own type (Pascal 2.2.0 call.pas: csp 6/61
; then Store(tattr)); pciigs does the same, so this routine knows nothing
; of real, double or extended -- the caller narrows.
;
; Syntax, ISO 7185 6.9.1: blanks, tabs and line ends are skipped, then
;     [+|-] digits [. digits] [(e|E) [+|-] digits]
; The digits go into a SANE decimal record (sgn word, exp word, sig as a
; length-prefixed string; Apple sane.asm D2B, BgnSgDg = 4) and FP816
; FOD2B ($0009, destination Extended) converts it, correctly rounded.
;   - Leading zeros are not stored; a fraction digit lowers the exponent.
;   - At most 28 significant digits are kept (SigDigLn): a further integer
;     digit raises the exponent, a further fraction digit is dropped.
;   - The character after the number is handed back (~UnreadChar), so the
;     next read or readln sees it.
;   - No digits at all reads 0.  At the end of a file (~InputAtEOF, when
;     a line end is skipped) it stops and reads 0.
; The exponent's own digits stop accumulating at 9999 (SANE saturates far
; below that to infinity or zero).
;=======================================================================
~ReadReal START
        STZ _sgn
        STZ _exp
        STZ _nd
        STZ _eneg
        STZ _eval
_skip   JSL ~InputChar
        CMP #$0020           ; blank
        BEQ _skip
        CMP #$0009           ; tab
        BEQ _skip
        CMP #$000D           ; line end
        BNE _sign
        JSL ~InputAtEOF
        BCC _skip
        BRL _fin             ; end of input: 0, the CR handed back
_sign   CMP #$002D           ; '-'
        BNE _plus
        INC _sgn
        BRA _nsign
_plus   CMP #$002B           ; '+'
        BNE _int
_nsign  JSL ~InputChar
_int    JSR _digit
        BCC _intx
        JSR _keepi
        JSL ~InputChar
        BRA _int
_intx   CMP #$002E           ; '.'
        BNE _expo
        JSL ~InputChar
_frac   JSR _digit
        BCC _expo
        JSR _keepf
        JSL ~InputChar
        BRA _frac
_expo   CMP #$0065           ; 'e'
        BEQ _e
        CMP #$0045           ; 'E'
        BNE _fin
_e      JSL ~InputChar
        CMP #$002D           ; '-'
        BNE _eplus
        INC _eneg
        BRA _enext
_eplus  CMP #$002B           ; '+'
        BNE _edig
_enext  JSL ~InputChar
_edig   JSR _digit
        BCC _eend
        STA _tmp
        LDA _eval
        CMP #1000
        BGE _esat
        ASL A                ; eval = eval * 10 + digit
        STA _eval
        ASL A
        ASL A
        CLC
        ADC _eval
        ADC _tmp
        STA _eval
_esat   JSL ~InputChar
        BRA _edig
_eend   PHA                  ; the terminator
        LDA _eval
        LDX _eneg
        BEQ _eadd
        EOR #$FFFF
        INA
_eadd   CLC
        ADC _exp
        STA _exp
        PLA
_fin    JSL ~UnreadChar      ; A = the character after the number
; The significand: its length byte, or "0" when no digit was kept.
        LDA _nd
        BNE _haved
        LDA #$0030
        STA _sig
        LDA #1
_haved  SEP #$20
        STA _len
        REP #$20
; FOD2B: SrcAddr = the decimal record, DstAddr = _ext, both in the data
; bank (see "SANE OPERAND POINTERS" in rt_sane.s; ledger LOOPA-01).
        PHB
        PHB
        PLA
        AND #$00FF
        PHA
        PER _sgn
        PHA
        PER _ext
        PEA $0009            ; FOD2B, destination Extended ($000)
        LDX #$090A
        JSL $E10000
        LDA _ext
        STA >~RealVal
        LDA _ext+2
        STA >~RealVal+2
        LDA _ext+4
        STA >~RealVal+4
        LDA _ext+6
        STA >~RealVal+6
        LDA _ext+8
        STA >~RealVal+8
        LDA #~RealVal
        LDX #^~RealVal
        RTL

; C set and A = 0..9 when A is an ASCII digit; otherwise C clear, A kept.
_digit  CMP #$0030
        BCC _nodig
        CMP #$003A
        BGE _nodig
        SEC
        SBC #$0030
        SEC
        RTS
_nodig  CLC
        RTS

; An integer-part digit (A = 0..9).
_keepi  LDX _nd
        BNE _ki1
        CMP #0
        BEQ _kret            ; a leading zero
_ki1    CPX #28
        BGE _kover
        ORA #$0030
        SEP #$20
        STA _sig,X
        REP #$20
        INC _nd
_kret   RTS
_kover  INC _exp             ; dropped, so the value scales by ten
        RTS

; A fraction digit (A = 0..9).
_keepf  LDX _nd
        BNE _kf1
        CMP #0
        BNE _kf1
        DEC _exp             ; a leading zero after the point
        RTS
_kf1    CPX #28
        BGE _kfret           ; past SigDigLn: dropped
        ORA #$0030
        SEP #$20
        STA _sig,X
        REP #$20
        INC _nd
        DEC _exp
_kfret  RTS

; The SANE decimal record: sgn, exp, then the significand string.
_sgn    DS  2
_exp    DS  2
_len    DS  1
_sig    DS  28
_ext    DS  10
_nd     DS  2
_eneg   DS  2
_eval   DS  2
_tmp    DS  2
        ENDP

;=======================================================================
; ~ReadString  - Read a line into a Pascal string buffer
; Stack on entry: ret(3) ptr(4)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~ReadString START
        LDA 4,S
        STA _ptr
        LDA 6,S
        STA _ptr+2
        LDY #1               ; start writing at byte 1 (past length)
_loop   PHY
        JSL ~InputChar       ; returns char in A (low byte)
        PLY
        CMP #$000D           ; CR?
        BEQ _done
        CPY #255             ; max Pascal string length
        BGE _loop            ; skip if buffer full
; Ledger RT-02: DP points at the pointer for the dereference, then is restored.
; The character is in A and the index in Y; both must survive the LDA that TCD
; needs, so A goes on the stack and Y is left alone.
        PHD
        PHA
        LDA #_ptr
        TCD
        PLA
        SEP #$20
        STA [<0],Y
        REP #$20
        PLD
        INY
        BRA _loop
_done
; Store length byte
        DEY                  ; length = Y - 1
        TYA
; Ledger RT-02: DP points at the pointer for the dereference, then is restored.
        PHD
        PHA
        LDA #_ptr
        TCD
        PLA
        SEP #$20
        STA [<0]             ; length byte at offset 0
        REP #$20
        PLD
; CUP handler cleans args
        RTL
_ptr    DS  4
        ENDP

;=======================================================================
; ~ReadLn  - Consume input until CR
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: none
;=======================================================================
~ReadLn START
_loop   JSL ~InputChar       ; returns char in A (low byte)
        CMP #$000D
        BNE _loop
        RTL
        ENDP

;***********************************************************************
;*                                                                     *
;*  PASCAL MEMORY & CONTROL                                            *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~NEW  - Allocate heap memory (Pascal new())
; Stack on entry: ret(3) size(2)
; Uses IIgs Memory Manager NewHandle, then dereferences
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: A = pointer low word, X = bank; A=0 X=0 on failure
;=======================================================================
~NEW    START
        LDA 4,S             ; size
        STA _size
; NewHandle: result(4), size(4), userID(2), attributes(2), location(4)
        PEA $0000            ; result space (high)
        PEA $0000            ; result space (low)
        PEA $0000            ; size high (always 0 for 16-bit)
        LDA _size
        PHA                  ; size low
        PEA $0000            ; ownerID = 0 (current app)
        PEA $C005            ; attributes: locked, fixed, noSpecialMem
        PEA $0000            ; location high (anywhere)
        PEA $0000            ; location low
        LDX #$0902           ; NewHandle
        JSL $E10000
        BCS _fail            ; carry set = allocation failed (OOM) — mirror ~malloc
; Handle returned on stack (4 bytes)
        PLA                  ; handle_lo
        STA _handle
        PLA                  ; handle_hi
        STA _handle+2
; Dereference handle to get master pointer.  PHD/TCD wrap so [<0]
; indirect-long resolves correctly — `LDA [_handle]` would otherwise
; truncate the 24-bit absolute address of _handle to an 8-bit DP
; offset (silent garbage; both calls would deref the same DP slot).
        PHD
        LDA #_handle
        TCD
        LDA [<0]             ; A = ptr_lo (16-bit)
        STA _result
        SEP #$20
        LDY #2
        LDA [<0],Y           ; A = ptr_bank (8-bit)
        REP #$20
        AND #$00FF
        TAX                  ; X = ptr_bank
        LDA _result          ; A = ptr_lo (abs — DBR-relative, unaffected by DP)
        PLD                  ; restore caller's DP
; Return: A = lo, X = hi (CUP handler cleans args + pushes result)
        RTL
_fail   PLA                  ; discard NewHandle result space (4 bytes) so SP
        PLA                  ; is balanced across the RTL — without these the
                             ; stack drifts +4 and the caller returns wrong
        LDA #0
        TAX                  ; return NULL (A=0, X=0) — caller detects OOM
        RTL
_size   DS  2
_handle DS  4
_result DS  4
        ENDP

;=======================================================================
; ~DISPOSE  - Free heap memory (Pascal dispose())
; Stack on entry: ret(3) ptr_lo(2) ptr_hi(2)
; Finds the handle for the pointer and disposes it
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;=======================================================================
~DISPOSE START
; Ledger RT-08.  These two guards mirror ~free (:5191) and were missing here.
; Without the NULL test, `dispose(nil)` called FindHandle(0); without the carry
; test, a FindHandle miss left its 4-byte result space on the stack AND handed
; the uninitialised _handle to DisposeHandle.  The stack stayed balanced either
; way, so a bogus disposal was invisible.
        LDA 4,S             ; ptr_lo
        ORA 6,S             ; ptr_hi -- check for NULL
        BEQ _done            ; dispose(nil) is a no-op
        LDA 4,S             ; ptr_lo
        STA _ptr
        LDA 6,S             ; ptr_hi
        STA _ptr+2
; FindHandle: push result(4), push pointer(4)
        PEA $0000
        PEA $0000
        LDA _ptr+2
        PHA
        LDA _ptr
        PHA
        LDX #$1A02           ; FindHandle
        JSL $E10000
        BCS _fhfail          ; not found -- must still pop the result space
        PLA                  ; handle_lo
        STA _handle
        PLA                  ; handle_hi
        STA _handle+2
; DisposeHandle: push handle(4)
        LDA _handle+2
        PHA
        LDA _handle
        PHA
        LDX #$1002           ; DisposeHandle
        JSL $E10000
        BRA _done
_fhfail PLA                  ; discard FindHandle result space (4 bytes)
        PLA                  ; -- without these, SP drifts +4 across RTL
; CUP handler cleans args
_done   RTL
_ptr    DS  4
_handle DS  4
        ENDP


;***********************************************************************
;*                                                                     *
;*  PASCAL STRING COMPARISON                                           *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~STRASSIGN - Bounded Pascal string assignment
; Stack on entry: ret(3) dstmax(2) src(4) dst(4)
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: none
;
; Ledger PC-12.  String assignment was a fixed
; `cg_emit_block_move(type_size(dst))`, which copies the SOURCE's length byte
; verbatim and never clamps it to the destination's declared maximum:
;
;   t : string[80] := 'hello world';  s : string[4] := t
;
; gave `length(s) = 11` while `s` has only 5 bytes of storage, so `s[5..11]`
; read whatever variable followed it.  In the other direction, assigning a
; `string[4]` into a `string[80]` block-moved 81 bytes FROM a 5-byte source --
; a 76-byte over-read.
;
; This copies `min(srclen, dstmax)` characters plus the length byte, so both
; directions are bounded by their own storage.  ISO 7185 truncation semantics.
;
; PHD/TCD wrap so [<0]/[<4] indirect-long works on private _dst/_src pointers,
; the same idiom ~SCMP uses.
; DP layout: _dst@0..3, _src@4..7, _max@8..9, _len@10..11
;=======================================================================
~STRASSIGN START
        PHD
        LDA #_dst
        TCD
        LDA 12,S             ; (10,S before PHD bumped 2) dst lo
        STA <0
        LDA 14,S
        STA <2
        LDA 8,S              ; src lo
        STA <4
        LDA 10,S
        STA <6
        LDA 6,S              ; dstmax
        AND #$00FF
        STA <8
        SEP #$20
        LDA [<4]             ; source length byte
        REP #$20
        AND #$00FF
        STA <10
        CMP <8
        BCC _fits
        BEQ _fits
        LDA <8               ; truncate to the destination's maximum
        STA <10
_fits   SEP #$20
        LDA <10
        STA [<0]             ; store the clamped length
        REP #$20
        LDA <10
        BEQ _done            ; empty string: length byte only
        LDY #1
_loop   SEP #$20
        LDA [<4],Y
        STA [<0],Y
        REP #$20
        INY
        CPY <10
        BEQ _last
        BCC _loop
        BRA _done
_last   SEP #$20
        LDA [<4],Y
        STA [<0],Y
        REP #$20
_done   PLD
        RTL
_dst    DS  4
_src    DS  4
_max    DS  2
_len    DS  2
        ENDP

;=======================================================================
; ~SCMP  - Compare two Pascal strings
; Stack on entry: ret(3) ptr_b(4) ptr_a(4)
; Returns: -1 / 0 / +1 IN A (not on the stack -- contrast ~CMP32 at :638).
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = -1/0/+1 (word)
; CORR  the old header read `-> result(2)`, the same wording ~CMP32 (:638)
;       uses for a value it leaves ON THE STACK.  ~SCMP returns in A and
;       touches the argument stack not at all.  That collision is the
;       documentation defect this notation exists to prevent.
;=======================================================================
~SCMP   START
; PHD/TCD wrap so [<0]/[<4] indirect-long works on private _a/_b ptrs.
; DP layout: _a@0..3, _b@4..7, _alen@8, _blen@9, _alen16@10..11,
;            _blen16@12..13, _minlen@14..15.
        PHD
        LDA #_a
        TCD
        LDA 10,S             ; (8,S after PHD bumped 2) ptr_a lo
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S               ; ptr_b lo
        STA <4
        LDA 8,S
        STA <6
        SEP #$20
        LDA [<0]
        STA <8                ; alen
        LDA [<4]
        STA <9                ; blen
        REP #$20
        LDA <8
        AND #$00FF
        STA <10               ; alen16
        LDA <9
        AND #$00FF
        STA <12               ; blen16
        CMP <10
        BCC _useb
        LDA <10
_useb   STA <14               ; minlen
        LDY #1
_loop   CPY <14
        BEQ _cmp
        BCS _chklen
_cmp    SEP #$20
        LDA [<0],Y
        CMP [<4],Y
        REP #$20
        BEQ _next
        BCC _less
        BRA _greater
_next   INY
        BRA _loop
_chklen
        LDA <10               ; alen16
        CMP <12               ; blen16
        BEQ _equal
        BCC _less
_greater
        PLD
        LDA #1
        BRA _store
_less
        PLD
        LDA #$FFFF
        BRA _store
_equal
        PLD
        LDA #0
_store
        RTL
_a      DS  4
_b      DS  4
_alen   DS  2
_blen   DS  2
_alen16 DS  2
_blen16 DS  2
_minlen DS  2
        ENDP

;***********************************************************************
;*                                                                     *
;*  PASCAL SET OPERATIONS                                              *
;*  Sets are 32-byte (256-bit) bitmaps.                                *
;*  Addresses point to 32-byte buffers.                                *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~SETUNION  - Set union (a OR b)
; Stack on entry: ret(3) b_addr(4) a_addr(4)
; Modifies a's buffer in-place: a := a OR b.
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none -- a's buffer modified in place
;=======================================================================
~SETUNION START
; PHD/TCD wrap so [<0]/[<4] are DP-indirect on our local _a/_b ptrs.
        PHD
        LDA #_a
        TCD
        LDA 10,S             ; (8,S after PHD) a_lo
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S              ; (4,S after PHD) b_lo
        STA <4
        LDA 8,S
        STA <6
        LDY #0
_loop   LDA [<0],Y
        ORA [<4],Y
        STA [<0],Y
        INY
        INY
        CPY #32
        BCC _loop
        PLD
        RTL
_a      DS  4
_b      DS  4
        ENDP

;=======================================================================
; ~SETINTER  - Set intersection (a AND b)
; Stack on entry: ret(3) b_addr(4) a_addr(4)
; Modifies a's buffer in-place: a := a AND b.
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none -- a's buffer modified in place
;=======================================================================
~SETINTER START
        PHD
        LDA #_a
        TCD
        LDA 10,S
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S
        STA <4
        LDA 8,S
        STA <6
        LDY #0
_loop   LDA [<0],Y
        AND [<4],Y
        STA [<0],Y
        INY
        INY
        CPY #32
        BCC _loop
        PLD
        RTL
_a      DS  4
_b      DS  4
        ENDP

;=======================================================================
; ~SETDIFF  - Set difference (a AND NOT b)
; Stack on entry: ret(3) b_addr(4) a_addr(4)
; Modifies a's buffer in-place: a := a AND NOT b.
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none -- a's buffer modified in place
;=======================================================================
~SETDIFF START
        PHD
        LDA #_a
        TCD
        LDA 10,S
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S
        STA <4
        LDA 8,S
        STA <6
        LDY #0
_loop   LDA [<4],Y
        EOR #$FFFF
        AND [<0],Y
        STA [<0],Y
        INY
        INY
        CPY #32
        BCC _loop
        PLD
        RTL
_a      DS  4
_b      DS  4
        ENDP

;=======================================================================
; ~SETEQ  - Set equality test
; Stack on entry: ret(3) b_addr(4) a_addr(4)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = 1 or 0
;=======================================================================
~SETEQ  START
        PHD
        LDA #_a
        TCD
        LDA 10,S
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S
        STA <4
        LDA 8,S
        STA <6
        LDY #0
_loop   LDA [<0],Y
        CMP [<4],Y
        BNE _neq
        INY
        INY
        CPY #32
        BCC _loop
        PLD
        LDA #1
        BRA _store
_neq
        PLD
        LDA #0
_store
        RTL
_a      DS  4
_b      DS  4
        ENDP

;=======================================================================
; ~SETIN  - Set membership test (element IN set)
; Stack on entry: ret(3) set_addr(4) element(2)
; ABI => A   args 6 · SP +0 · CALLER removes the 6 argument bytes
;            result: A = 1 or 0
;=======================================================================
~SETIN  START
        PHD
        LDA #_set
        TCD
        LDA 6,S              ; set_addr lo (4,S after PHD bumped 2)
        STA <0
        LDA 8,S              ; set_addr hi
        STA <2
        LDA 10,S             ; element (0..255) at SP+10 after PHD
        AND #$00FF
        LSR A
        LSR A
        LSR A
        TAY
        LDA 10,S
        AND #$0007
        TAX
        LDA #1
        CPX #0
        BEQ _test
_shl    ASL A
        DEX
        BNE _shl
_test   STA <4               ; mask (DP+4 within our 6-byte block)
        SEP #$20
        LDA [<0],Y           ; set byte
        REP #$20
        AND <4
        BEQ _notfound
        PLD
        LDA #1
        BRA _store
_notfound
        PLD
        LDA #0
_store
        RTL
_set    DS  4
_mask   DS  2
        ENDP

;=======================================================================
; ~SETINCL - Include the range lo..hi in a set, at RUNTIME.  Ledger PC-08.
; Stack on entry: ret(3) set_addr(4) hi(2) lo(2)
; ABI => A   args 8 - SP +0 - CALLER removes the 8 argument bytes
;            result: none -- the set buffer is modified in place
;
; pciigs builds a set constructor as a compile-time bitmap.  Any element it
; could not resolve to a constant was silently SKIPPED, so `c := 'q'; s := [c]`
; produced an EMPTY set and `c in s` was false, with no diagnostic.  The
; compile-time bitmap is still emitted for the constant elements; this routine
; ORs in the ones only known at runtime.  A single element is passed as
; lo = hi.  Elements outside 0..255 are ignored, matching the compile-time path.
;=======================================================================
~SETINCL START
        PHD
        LDA #_set
        TCD
        LDA 6,S              ; set_addr lo
        STA <0
        LDA 8,S              ; set_addr hi
        STA <2
        LDA 12,S             ; lo
        AND #$00FF
        STA <4               ; current element
_loop   LDA 10,S             ; hi
        AND #$00FF
        CMP <4
        BCC _done            ; hi < current -> finished
        LDA <4
        LSR A
        LSR A
        LSR A
        TAY                  ; byte index
        LDA <4
        AND #$0007
        TAX                  ; bit number
        LDA #1
        CPX #0
        BEQ _have
_shl    ASL A
        DEX
        BNE _shl
_have   STA <6               ; mask
        SEP #$20
        LDA [<0],Y
        ORA <6
        STA [<0],Y
        REP #$20
        INC <4
        LDA <4
        CMP #256
        BCS _done
        BRA _loop
_done   PLD
        RTL
_set    DS  4
_cur    DS  2
_mask   DS  2
        ENDP

;=======================================================================
; ~SETSUBSET  - Test if a is subset of b (a <= b): (a AND NOT b) == 0
; Stack on entry: ret(3) b_addr(4) a_addr(4)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = 1 or 0
;=======================================================================
~SETSUBSET START
        PHD
        LDA #_a
        TCD
        LDA 10,S
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S
        STA <4
        LDA 8,S
        STA <6
        LDY #0
_loop   LDA [<0],Y
        STA <8               ; tmp
        LDA [<4],Y
        EOR #$FFFF
        AND <8
        BNE _no
        INY
        INY
        CPY #32
        BCC _loop
        PLD
        LDA #1
        BRA _store
_no
        PLD
        LDA #0
_store
        RTL
_a      DS  4
_b      DS  4
_tmp    DS  2
        ENDP

;=======================================================================
; ~SETSUPSET  - Test if a is superset of b (a >= b): (b AND NOT a) == 0
; Stack on entry: ret(3) b_addr(4) a_addr(4)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = 1 or 0
;=======================================================================
~SETSUPSET START
        PHD
        LDA #_a
        TCD
        LDA 10,S
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S
        STA <4
        LDA 8,S
        STA <6
        LDY #0
_loop   LDA [<4],Y
        STA <8
        LDA [<0],Y
        EOR #$FFFF
        AND <8
        BNE _no
        INY
        INY
        CPY #32
        BCC _loop
        PLD
        LDA #1
        BRA _store
_no
        PLD
        LDA #0
_store
; Result in A — CUP handler cleans args + pushes result
        RTL
_a      DS  4
_b      DS  4
_tmp    DS  2
        ENDP

;***********************************************************************
;*                                                                     *
;*  64-BIT ARITHMETIC                                                  *
;*  Values are 8 bytes: [w0(lo)] [w1] [w2] [w3(hi)]                   *
;*                                                                     *
;*  Binary op stack:                                                   *
;*    ret(3) b[8] a[8] -> result[8]                                    *
;*    Offsets: ret=1, b=4..11, a=12..19                                *
;*    Remove b (8 bytes), result overwrites a                          *
;*                                                                     *
;*  Unary op stack:                                                    *
;*    ret(3) a[8] -> result[8]                                         *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~ADD64  - 64-bit add
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~ADD64  START
        CLC
        LDA 12,S
        ADC 4,S
        STA 12,S
        LDA 14,S
        ADC 6,S
        STA 14,S
        LDA 16,S
        ADC 8,S
        STA 16,S
        LDA 18,S
        ADC 10,S
        STA 18,S
; Remove b (8 bytes): slide ret up 8
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~SUB64  - 64-bit subtract (a - b)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~SUB64  START
        SEC
        LDA 12,S
        SBC 4,S
        STA 12,S
        LDA 14,S
        SBC 6,S
        STA 14,S
        LDA 16,S
        SBC 8,S
        STA 16,S
        LDA 18,S
        SBC 10,S
        STA 18,S
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~NEG64  - 64-bit negate (unary)
; Stack on entry: ret(3) a[8]
; ABI => S   args 8 · SP +0 · callee cleans; caller removes nothing
;            result: 8 bytes, in place
;=======================================================================
~NEG64  START
        SEC
        LDA #0
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
        LDA #0
        SBC 8,S
        STA 8,S
        LDA #0
        SBC 10,S
        STA 10,S
        RTL
        ENDP

;=======================================================================
; ~AND64  - 64-bit bitwise AND
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~AND64  START
        LDA 12,S
        AND 4,S
        STA 12,S
        LDA 14,S
        AND 6,S
        STA 14,S
        LDA 16,S
        AND 8,S
        STA 16,S
        LDA 18,S
        AND 10,S
        STA 18,S
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~OR64  - 64-bit bitwise OR
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~OR64   START
        LDA 12,S
        ORA 4,S
        STA 12,S
        LDA 14,S
        ORA 6,S
        STA 14,S
        LDA 16,S
        ORA 8,S
        STA 16,S
        LDA 18,S
        ORA 10,S
        STA 18,S
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~XOR64  - 64-bit bitwise XOR
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~XOR64  START
        LDA 12,S
        EOR 4,S
        STA 12,S
        LDA 14,S
        EOR 6,S
        STA 14,S
        LDA 16,S
        EOR 8,S
        STA 16,S
        LDA 18,S
        EOR 10,S
        STA 18,S
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~NOT64  - 64-bit bitwise NOT (unary)
; ABI => S   args 8 · SP +0 · callee cleans; caller removes nothing
;            result: 8 bytes, in place
;=======================================================================
~NOT64  START
        LDA 4,S
        EOR #$FFFF
        STA 4,S
        LDA 6,S
        EOR #$FFFF
        STA 6,S
        LDA 8,S
        EOR #$FFFF
        STA 8,S
        LDA 10,S
        EOR #$FFFF
        STA 10,S
        RTL
        ENDP

;=======================================================================
; ~CMP64  - 64-bit signed compare
; Stack on entry: ret(3) b[8] a[8]
; ABI => S   args 16 · SP +14 · callee cleans; caller removes nothing
;            result: 2 bytes on stack, -1/0/+1
; NOTE  flags at RTL: only N/Z, and only after the caller's PLA, are
;       meaningful.  C and V are UNDEFINED -- V survives from the internal
;       high-word SEC/SBC on one path and from the caller on the others.
;       gen.c:1226-1262 applies a V-gated EOR #$8000 to this result; that is
;       ledger CG-01.
;=======================================================================
~CMP64  START
; Compare high words first (signed)
        LDA 18,S            ; a_w3
        CMP 10,S            ; b_w3
        BNE _diff_hi
        LDA 16,S            ; a_w2
        CMP 8,S             ; b_w2
        BNE _diff_u
        LDA 14,S            ; a_w1
        CMP 6,S             ; b_w1
        BNE _diff_u
        LDA 12,S            ; a_w0
        CMP 4,S             ; b_w0
        BNE _diff_u
; Equal
        LDA #0
        BRA _store
_diff_hi
; Signed compare on high word
        LDA 18,S
        SEC
        SBC 10,S
        BVC _nov
        EOR #$8000
_nov    BMI _less
        LDA #1
        BRA _store
_diff_u
; Unsigned compare (high words were equal)
        BCC _less
        LDA #1
        BRA _store
_less   LDA #$FFFF
_store
; Remove 14 bytes (b[8] + a[8] - result[2] = 14), keep result at top
        STA 18,S
        SEP #$20
        LDA 3,S
        STA 17,S
        REP #$20
        LDA 1,S
        STA 15,S
; Adjust SP by 14 (7 PLAs)
        PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~CMPU64  - 64-bit unsigned compare
; ABI => S   args 16 · SP +14 · callee cleans; caller removes nothing
;            result: 2 bytes on stack, -1/0/+1
; NOTE  flags at RTL: only N/Z, and only after the caller's PLA, are
;       meaningful.  C and V are UNDEFINED -- V survives from the internal
;       high-word SEC/SBC on one path and from the caller on the others.
;       gen.c:1226-1262 applies a V-gated EOR #$8000 to this result; that is
;       ledger CG-01.
;=======================================================================
~CMPU64 START
        LDA 18,S
        CMP 10,S
        BNE _diff
        LDA 16,S
        CMP 8,S
        BNE _diff
        LDA 14,S
        CMP 6,S
        BNE _diff
        LDA 12,S
        CMP 4,S
        BNE _diff
        LDA #0
        BRA _store
_diff   BCC _less
        LDA #1
        BRA _store
_less   LDA #$FFFF
_store  STA 18,S
        SEP #$20
        LDA 3,S
        STA 17,S
        REP #$20
        LDA 1,S
        STA 15,S
        PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP

;=======================================================================
; ~MUL64  - 64-bit signed multiply
; Uses shift-and-add on absolute values
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~MUL64  START
        PHD
        TSC
        SEC
        SBC #24
        TCS
        INC A
        TCD
        LDA 38,S            ; a_w0..w3
        STA <0
        LDA 40,S
        STA <2
        LDA 42,S
        STA <4
        LDA 44,S
        STA <6
        LDA 30,S            ; b_w0..w3
        STA <8
        LDA 32,S
        STA <10
        LDA 34,S
        STA <12
        LDA 36,S
        STA <14
        STZ <16             ; res = 0
        STZ <18
        STZ <20
        STZ <22
        LDA <2
        ORA <4
        ORA <6
        BEQ _f16a
        LDA <10
        ORA <12
        ORA <14
        BNE _full
        ; b fits in 16 bits: fast loop shifting <8 right and <0..6 left
        LDA <8
        BEQ _done
_lp16b  LSR <8
        BCC _sk16b
        LDA <16
        CLC
        ADC <0
        STA <16
        LDA <18
        ADC <2
        STA <18
        LDA <20
        ADC <4
        STA <20
        LDA <22
        ADC <6
        STA <22
        LDA <8
        BEQ _done
_sk16b  ASL <0
        ROL <2
        ROL <4
        ROL <6
        BRA _lp16b
_f16a   LDA <0
        BEQ _done
_lp16a  LSR <0
        BCC _sk16a
        LDA <16
        CLC
        ADC <8
        STA <16
        LDA <18
        ADC <10
        STA <18
        LDA <20
        ADC <12
        STA <20
        LDA <22
        ADC <14
        STA <22
        LDA <0
        BEQ _done
_sk16a  ASL <8
        ROL <10
        ROL <12
        ROL <14
        BRA _lp16a
_full   LDA <0
        ORA <2
        ORA <4
        ORA <6
        BEQ _done
_loop   LSR <6
        ROR <4
        ROR <2
        ROR <0
        BCC _skip
        LDA <16
        CLC
        ADC <8
        STA <16
        LDA <18
        ADC <10
        STA <18
        LDA <20
        ADC <12
        STA <20
        LDA <22
        ADC <14
        STA <22
        LDA <0
        ORA <2
        ORA <4
        ORA <6
        BEQ _done
_skip   ASL <8
        ROL <10
        ROL <12
        ROL <14
        BRA _loop
_done   LDA <16
        STA 38,S
        LDA <18
        STA 40,S
        LDA <20
        STA 42,S
        LDA <22
        STA 44,S
        TSC
        CLC
        ADC #24
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~UMUL64  - 64-bit unsigned multiply
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~UMUL64 START
        PHD
        TSC
        SEC
        SBC #24
        TCS
        INC A
        TCD
        LDA 38,S            ; a_w0..w3
        STA <0
        LDA 40,S
        STA <2
        LDA 42,S
        STA <4
        LDA 44,S
        STA <6
        LDA 30,S            ; b_w0..w3
        STA <8
        LDA 32,S
        STA <10
        LDA 34,S
        STA <12
        LDA 36,S
        STA <14
        STZ <16             ; res = 0
        STZ <18
        STZ <20
        STZ <22
        LDA <2
        ORA <4
        ORA <6
        BEQ _f16a
        LDA <10
        ORA <12
        ORA <14
        BNE _full
        ; b fits in 16 bits: fast loop shifting <8 right and <0..6 left
        LDA <8
        BEQ _done
_lp16b  LSR <8
        BCC _sk16b
        LDA <16
        CLC
        ADC <0
        STA <16
        LDA <18
        ADC <2
        STA <18
        LDA <20
        ADC <4
        STA <20
        LDA <22
        ADC <6
        STA <22
        LDA <8
        BEQ _done
_sk16b  ASL <0
        ROL <2
        ROL <4
        ROL <6
        BRA _lp16b
_f16a   LDA <0
        BEQ _done
_lp16a  LSR <0
        BCC _sk16a
        LDA <16
        CLC
        ADC <8
        STA <16
        LDA <18
        ADC <10
        STA <18
        LDA <20
        ADC <12
        STA <20
        LDA <22
        ADC <14
        STA <22
        LDA <0
        BEQ _done
_sk16a  ASL <8
        ROL <10
        ROL <12
        ROL <14
        BRA _lp16a
_full   LDA <0
        ORA <2
        ORA <4
        ORA <6
        BEQ _done
_loop   LSR <6
        ROR <4
        ROR <2
        ROR <0
        BCC _skip
        LDA <16
        CLC
        ADC <8
        STA <16
        LDA <18
        ADC <10
        STA <18
        LDA <20
        ADC <12
        STA <20
        LDA <22
        ADC <14
        STA <22
        LDA <0
        ORA <2
        ORA <4
        ORA <6
        BEQ _done
_skip   ASL <8
        ROL <10
        ROL <12
        ROL <14
        BRA _loop
_done   LDA <16
        STA 38,S
        LDA <18
        STA 40,S
        LDA <20
        STA 42,S
        LDA <22
        STA 44,S
        TSC
        CLC
        ADC #24
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~DIV64  - 64-bit signed divide (a / b -> quotient)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~DIV64  START
        PHD
        TSC
        SEC
        SBC #34
        TCS
        INC A
        TCD
        LDA 48,S            ; a_w0..w3
        STA <0
        LDA 50,S
        STA <2
        LDA 52,S
        STA <4
        LDA 54,S
        STA <6
        LDA 40,S            ; b_w0..w3
        STA <8
        LDA 42,S
        STA <10
        LDA 44,S
        STA <12
        LDA 46,S
        STA <14
        ORA <12
        ORA <10
        ORA <8
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <0
        STZ <2
        STZ <4
        STZ <6
        BRL _store
_rt06   STZ <32             ; sign = 0
        LDA <6
        BPL _apos
        SEC
        LDA #0
        SBC <0
        STA <0
        LDA #0
        SBC <2
        STA <2
        LDA #0
        SBC <4
        STA <4
        LDA #0
        SBC <6
        STA <6
        INC <32
_apos   LDA <14
        BPL _bpos
        SEC
        LDA #0
        SBC <8
        STA <8
        LDA #0
        SBC <10
        STA <10
        LDA #0
        SBC <12
        STA <12
        LDA #0
        SBC <14
        STA <14
        LDA <32
        EOR #1
        STA <32
_bpos   STZ <16             ; rem = 0
        STZ <18
        STZ <20
        STZ <22
        LDA <10
        ORA <12
        ORA <14
        BNE _full64
        LDA #0
        LDX #6
_w16lp  TAY
        BNE _w16go
        LDA <0,X
        BEQ _w16nx
        LDA #0
_w16go  LDY #16
_b16lp  ASL <0,X
        ROL A
        BCS _b16sb
        CMP <8
        BCC _b16nx
_b16sb  SBC <8
        INC <0,X
_b16nx  DEY
        BNE _b16lp
_w16nx  DEX
        DEX
        BPL _w16lp
        STA <16
        JMP _sign
_full64 LDX #64
_dloop  ASL <0
        ROL <2
        ROL <4
        ROL <6
        ROL <16
        ROL <18
        ROL <20
        ROL <22
        BCS _fsub
        LDA <16
        SEC
        SBC <8
        STA <24
        LDA <18
        SBC <10
        STA <26
        LDA <20
        SBC <12
        STA <28
        LDA <22
        SBC <14
        BCC _dskip
        STA <22
        LDA <24
        STA <16
        LDA <26
        STA <18
        LDA <28
        STA <20
        INC <0
        BRA _dskip
_fsub   LDA <16
        SEC
        SBC <8
        STA <16
        LDA <18
        SBC <10
        STA <18
        LDA <20
        SBC <12
        STA <20
        LDA <22
        SBC <14
        STA <22
        INC <0
_dskip  DEX
        BNE _dloop
_sign   LDA <32
        BEQ _store
        SEC
        LDA #0
        SBC <0
        STA <0
        LDA #0
        SBC <2
        STA <2
        LDA #0
        SBC <4
        STA <4
        LDA #0
        SBC <6
        STA <6
_store  LDA <0
        STA 48,S
        LDA <2
        STA 50,S
        LDA <4
        STA 52,S
        LDA <6
        STA 54,S
        TSC
        CLC
        ADC #34
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~UDIV64  - 64-bit unsigned divide
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UDIV64 START
        PHD
        TSC
        SEC
        SBC #32
        TCS
        INC A
        TCD
        LDA 46,S            ; a_w0..w3
        STA <0
        LDA 48,S
        STA <2
        LDA 50,S
        STA <4
        LDA 52,S
        STA <6
        LDA 38,S            ; b_w0..w3
        STA <8
        LDA 40,S
        STA <10
        LDA 42,S
        STA <12
        LDA 44,S
        STA <14
        ORA <12
        ORA <10
        ORA <8
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <0
        STZ <2
        STZ <4
        STZ <6
        BRA _done
_rt06   STZ <16             ; rem = 0
        STZ <18
        STZ <20
        STZ <22
        LDA <10
        ORA <12
        ORA <14
        BNE _full64
        LDA #0
        LDX #6
_w16lp  TAY
        BNE _w16go
        LDA <0,X
        BEQ _w16nx
        LDA #0
_w16go  LDY #16
_b16lp  ASL <0,X
        ROL A
        BCS _b16sb
        CMP <8
        BCC _b16nx
_b16sb  SBC <8
        INC <0,X
_b16nx  DEY
        BNE _b16lp
_w16nx  DEX
        DEX
        BPL _w16lp
        STA <16
        JMP _done
_full64 LDX #64
_dloop  ASL <0
        ROL <2
        ROL <4
        ROL <6
        ROL <16
        ROL <18
        ROL <20
        ROL <22
        BCS _fsub
        LDA <16
        SEC
        SBC <8
        STA <24
        LDA <18
        SBC <10
        STA <26
        LDA <20
        SBC <12
        STA <28
        LDA <22
        SBC <14
        BCC _dskip
        STA <22
        LDA <24
        STA <16
        LDA <26
        STA <18
        LDA <28
        STA <20
        INC <0
        BRA _dskip
_fsub   LDA <16
        SEC
        SBC <8
        STA <16
        LDA <18
        SBC <10
        STA <18
        LDA <20
        SBC <12
        STA <20
        LDA <22
        SBC <14
        STA <22
        INC <0
_dskip  DEX
        BNE _dloop
_done   LDA <0
        STA 46,S
        LDA <2
        STA 48,S
        LDA <4
        STA 50,S
        LDA <6
        STA 52,S
        TSC
        CLC
        ADC #32
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~MOD64  - 64-bit signed modulus (a % b -> remainder)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~MOD64  START
        PHD
        TSC
        SEC
        SBC #34
        TCS
        INC A
        TCD
        LDA 48,S            ; a_w0..w3
        STA <0
        LDA 50,S
        STA <2
        LDA 52,S
        STA <4
        LDA 54,S
        STA <6
        LDA 40,S            ; b_w0..w3
        STA <8
        LDA 42,S
        STA <10
        LDA 44,S
        STA <12
        LDA 46,S
        STA <14
        ORA <12
        ORA <10
        ORA <8
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <16
        STZ <18
        STZ <20
        STZ <22
        BRL _store
_rt06   STZ <32             ; sign of remainder = sign of dividend
        LDA <6
        BPL _apos
        SEC
        LDA #0
        SBC <0
        STA <0
        LDA #0
        SBC <2
        STA <2
        LDA #0
        SBC <4
        STA <4
        LDA #0
        SBC <6
        STA <6
        INC <32
_apos   LDA <14
        BPL _bpos
        SEC
        LDA #0
        SBC <8
        STA <8
        LDA #0
        SBC <10
        STA <10
        LDA #0
        SBC <12
        STA <12
        LDA #0
        SBC <14
        STA <14
_bpos   STZ <16             ; rem = 0
        STZ <18
        STZ <20
        STZ <22
        LDA <10
        ORA <12
        ORA <14
        BNE _full64
        LDA #0
        LDX #6
_w16lp  TAY
        BNE _w16go
        LDA <0,X
        BEQ _w16nx
        LDA #0
_w16go  LDY #16
_b16lp  ASL <0,X
        ROL A
        BCS _b16sb
        CMP <8
        BCC _b16nx
_b16sb  SBC <8
        INC <0,X
_b16nx  DEY
        BNE _b16lp
_w16nx  DEX
        DEX
        BPL _w16lp
        STA <16
        JMP _sign
_full64 LDX #64
_dloop  ASL <0
        ROL <2
        ROL <4
        ROL <6
        ROL <16
        ROL <18
        ROL <20
        ROL <22
        BCS _fsub
        LDA <16
        SEC
        SBC <8
        STA <24
        LDA <18
        SBC <10
        STA <26
        LDA <20
        SBC <12
        STA <28
        LDA <22
        SBC <14
        BCC _dskip
        STA <22
        LDA <24
        STA <16
        LDA <26
        STA <18
        LDA <28
        STA <20
        BRA _dskip
_fsub   LDA <16
        SEC
        SBC <8
        STA <16
        LDA <18
        SBC <10
        STA <18
        LDA <20
        SBC <12
        STA <20
        LDA <22
        SBC <14
        STA <22
_dskip  DEX
        BNE _dloop
_sign   LDA <32
        BEQ _store
        SEC
        LDA #0
        SBC <16
        STA <16
        LDA #0
        SBC <18
        STA <18
        LDA #0
        SBC <20
        STA <20
        LDA #0
        SBC <22
        STA <22
_store  LDA <16
        STA 48,S
        LDA <18
        STA 50,S
        LDA <20
        STA 52,S
        LDA <22
        STA 54,S
        TSC
        CLC
        ADC #34
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~UMOD64  - 64-bit unsigned modulus
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UMOD64 START
        PHD
        TSC
        SEC
        SBC #32
        TCS
        INC A
        TCD
        LDA 46,S            ; a_w0..w3
        STA <0
        LDA 48,S
        STA <2
        LDA 50,S
        STA <4
        LDA 52,S
        STA <6
        LDA 38,S            ; b_w0..w3
        STA <8
        LDA 40,S
        STA <10
        LDA 42,S
        STA <12
        LDA 44,S
        STA <14
        ORA <12
        ORA <10
        ORA <8
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <16
        STZ <18
        STZ <20
        STZ <22
        BRA _done
_rt06   STZ <16             ; rem = 0
        STZ <18
        STZ <20
        STZ <22
        LDA <10
        ORA <12
        ORA <14
        BNE _full64
        LDA #0
        LDX #6
_w16lp  TAY
        BNE _w16go
        LDA <0,X
        BEQ _w16nx
        LDA #0
_w16go  LDY #16
_b16lp  ASL <0,X
        ROL A
        BCS _b16sb
        CMP <8
        BCC _b16nx
_b16sb  SBC <8
        INC <0,X
_b16nx  DEY
        BNE _b16lp
_w16nx  DEX
        DEX
        BPL _w16lp
        STA <16
        JMP _done
_full64 LDX #64
_dloop  ASL <0
        ROL <2
        ROL <4
        ROL <6
        ROL <16
        ROL <18
        ROL <20
        ROL <22
        BCS _fsub
        LDA <16
        SEC
        SBC <8
        STA <24
        LDA <18
        SBC <10
        STA <26
        LDA <20
        SBC <12
        STA <28
        LDA <22
        SBC <14
        BCC _dskip
        STA <22
        LDA <24
        STA <16
        LDA <26
        STA <18
        LDA <28
        STA <20
        BRA _dskip
_fsub   LDA <16
        SEC
        SBC <8
        STA <16
        LDA <18
        SBC <10
        STA <18
        LDA <20
        SBC <12
        STA <20
        LDA <22
        SBC <14
        STA <22
_dskip  DEX
        BNE _dloop
_done   LDA <16
        STA 46,S
        LDA <18
        STA 48,S
        LDA <20
        STA 50,S
        LDA <22
        STA 52,S
        TSC
        CLC
        ADC #32
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~UDIVMOD10_64 - 64-bit unsigned divide by 10 (in-place quot, rem in Y)
; ABI => S   args 8 · SP +0 · result in place (8 bytes); remainder in Y
; NOTE  IRQ-safe: D = S, all accesses at >= <6 (strictly above S).
;=======================================================================
~UDIVMOD10_64 START
        PHD
        TSC
        TCD
        LDA #0
        LDX #6
_w10lp  TAY
        BNE _w10go
        LDA <6,X
        BEQ _w10nx
        LDA #0
_w10go  LDY #16
_b10lp  ASL <6,X
        ROL A
        CMP #10
        BCC _b10nx
        SBC #10
        INC <6,X
_b10nx  DEY
        BNE _b10lp
_w10nx  DEX
        DEX
        BPL _w10lp
        TAY
        PLD
        RTL
        ENDP
;=======================================================================
; ~UMOD10_64 - 64-bit unsigned modulo 10 (in-place 8-byte remainder)
; ABI => S   args 8 · SP +0 · result in place (8 bytes)
; NOTE  IRQ-safe: D = S, all accesses at >= <6 (strictly above S).
;=======================================================================
~UMOD10_64 START
        PHD
        TSC
        TCD
        LDA #0
        LDX #6
_w10lp  TAY
        BNE _w10go
        LDA <6,X
        BEQ _w10nx
        LDA #0
_w10go  LDY #16
_b10lp  ASL <6,X
        ROL A
        CMP #10
        BCC _b10nx
        SBC #10
        INC <6,X
_b10nx  DEY
        BNE _b10lp
_w10nx  DEX
        DEX
        BPL _w10lp
        STA <6
        STZ <8
        STZ <10
        STZ <12
        PLD
        RTL
        ENDP
;=======================================================================
; ~SHL64  - 64-bit shift left
; Stack on entry: ret(3) count(8) a[8]
; CORRECTION: these three lines used to read "count(2)", "Remove count (2
; bytes)" and "a=6..13".  All three were stale -- they describe the layout
; from BEFORE the 2026-07-22 ABI bugfix documented at the top of the body
; below, which moved the operand to 12,S..18,S and the removal to 8 bytes.
; count is a full 64-bit long long (only its low word, masked to 0-63, is
; used); a is 64-bit.  Remove count (8 bytes).
; Offsets: ret=1, count=4..11 (upper words ignored), a=12..19
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  shift count is masked (AND #$003F), not saturated: x<<64 computes
;       x<<0.
;=======================================================================
~SHL64  START
        PHD
        TSC
        TCD
        LDA <6              ; count_w0 (4,S before PHD)
        AND #$003F
_w16    CMP #16
        BCC _chk8
        SEC
        SBC #16
        LDY <18
        STY <20
        LDY <16
        STY <18
        LDY <14
        STY <16
        STZ <14
        BRA _w16
_chk8   CMP #8
        BCC _bits
        SEC
        SBC #8
        TAX
        SEP #$20
        LDA <20
        STA <21
        LDA <19
        STA <20
        LDA <18
        STA <19
        LDA <17
        STA <18
        LDA <16
        STA <17
        LDA <15
        STA <16
        LDA <14
        STA <15
        STZ <14
        REP #$20
        BRA _test
_bits   TAX
        BRA _test
_loop   ASL <14             ; a_w0 (12,S before PHD)
        ROL <16             ; a_w1
        ROL <18             ; a_w2
        ROL <20             ; a_w3
_test   DEX
        BPL _loop
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~LSHR64  - 64-bit logical shift right
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  shift count is masked (AND #$003F), not saturated: x<<64 computes
;       x<<0.
;=======================================================================
~LSHR64 START
        PHD
        TSC
        TCD
        LDA <6              ; count_w0
        AND #$003F
_w16    CMP #16
        BCC _chk8
        SEC
        SBC #16
        LDY <16
        STY <14
        LDY <18
        STY <16
        LDY <20
        STY <18
        STZ <20
        BRA _w16
_chk8   CMP #8
        BCC _bits
        SEC
        SBC #8
        TAX
        SEP #$20
        LDA <15
        STA <14
        LDA <16
        STA <15
        LDA <17
        STA <16
        LDA <18
        STA <17
        LDA <19
        STA <18
        LDA <20
        STA <19
        LDA <21
        STA <20
        STZ <21
        REP #$20
        BRA _test
_bits   TAX
        BRA _test
_loop   LSR <20             ; a_w3
        ROR <18             ; a_w2
        ROR <16             ; a_w1
        ROR <14             ; a_w0
_test   DEX
        BPL _loop
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~ASHR64  - 64-bit arithmetic shift right (signed)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  shift count is masked (AND #$003F), not saturated: x<<64 computes
;       x<<0.
;=======================================================================
~ASHR64 START
        PHD
        TSC
        TCD
        LDA <6              ; count_w0
        AND #$003F
_w16    CMP #16
        BCC _chk8
        SEC
        SBC #16
        TAX
        LDY <16
        STY <14
        LDY <18
        STY <16
        LDA <20
        STA <18
        ASL A
        LDA #0
        BCC _s16p
        DEC A
_s16p   STA <20
        TXA
        BRA _w16
_chk8   CMP #8
        BCC _bits
        SEC
        SBC #8
        TAX
        SEP #$20
        LDA <15
        STA <14
        LDA <16
        STA <15
        LDA <17
        STA <16
        LDA <18
        STA <17
        LDA <19
        STA <18
        LDA <20
        STA <19
        LDA <21
        STA <20
        STZ <21
        BPL _s8p
        DEC <21
_s8p
        REP #$20
        BRA _go
_bits   TAX
_go     LDA <20             ; a_w3
        BRA _test
_loop   CMP #$8000
        ROR A
        ROR <18             ; a_w2
        ROR <16             ; a_w1
        ROR <14             ; a_w0
_test   DEX
        BPL _loop
        STA <20
        PLD
        SEP #$20
        LDA 3,S
        STA 11,S
        REP #$20
        LDA 1,S
        STA 9,S
        PLA
        PLA
        PLA
        PLA
        RTL
        ENDP
;=======================================================================
; ~UDIVMOD7_16 - unsigned 16-bit /7, quotient in place, remainder in Y
; ABI => S   args 2 (16-bit n) · SP +0.  q = (n * $12493) >> 19, exact for all n.
; IRQ-safe: frame via PHA, D = S, scratch above S. Bank-independent.
~UDIVMOD7_16 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA #$2493
        JSR ~UDIVC16_MUL
        LDA <3
        CLC
        ADC <14
        STA <3
        LDA #0
        ROL A
        STA <5
        LDA <3
        STA <1
        LDA <5
        STA <3
        STZ <5
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LDA <1
        STA <7
        LDA <1
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <1
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <14
        SEC
        SBC <7
        TAY
        LDA <1
        STA <14
        PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD7_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD7_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD13_16 - unsigned 16-bit /13, quotient in place, remainder in Y
; ABI => S   args 2 (16-bit n) · SP +0.  q = (n * $4EC5) >> 18, exact for all n.
; IRQ-safe: frame via PHA, D = S, scratch above S. Bank-independent.
~UDIVMOD13_16 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA #$4EC5
        JSR ~UDIVC16_MUL
        LDA <3
        STA <1
        LDA <5
        STA <3
        STZ <5
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LDA <1
        STA <7
        LDA <1
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <14
        SEC
        SBC <7
        TAY
        LDA <1
        STA <14
        PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD13_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD13_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD105_16 - unsigned 16-bit /105, quotient in place, remainder in Y
; ABI => S   args 2 (16-bit n) · SP +0.  q = (n * $4E05) >> 21, exact for all n.
; IRQ-safe: frame via PHA, D = S, scratch above S. Bank-independent.
~UDIVMOD105_16 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA #$4E05
        JSR ~UDIVC16_MUL
        LDA <3
        STA <1
        LDA <5
        STA <3
        STZ <5
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LDA <1
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <14
        SEC
        SBC <7
        TAY
        LDA <1
        STA <14
        PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD105_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD105_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD153_16 - unsigned 16-bit /153, quotient in place, remainder in Y
; ABI => S   args 2 (16-bit n) · SP +0.  q = (n * $358B) >> 21, exact for all n.
; IRQ-safe: frame via PHA, D = S, scratch above S. Bank-independent.
~UDIVMOD153_16 START
        PHD
        PHA
        PHA
        PHA
        PHA
        TSC
        TCD
        LDA #$358B
        JSR ~UDIVC16_MUL
        LDA <3
        STA <1
        LDA <5
        STA <3
        STZ <5
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LSR <5
        ROR <3
        ROR <1
        LDA <1
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <1
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <7
        STA <7
        LDA <14
        SEC
        SBC <7
        TAY
        LDA <1
        STA <14
        PLA
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD153_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD153_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD12_16 - unsigned 16-bit /12 = (n >> 2) / 3
; ABI => S   args 2 · SP +0 · result in place; rem in Y
~UDIVMOD12_16 START
        PHD
        PHA
        PHA
        PHA                     ; third local word keeps <5 clear of the saved DP
        TSC
        TCD
        LDA <12             ; n
        STA <1              ; saved n
        LSR A
        LSR A
        PHA
        JSL ~UDIVMOD3_16
        PLA                 ; q
        STA <3
        LDA <3
        ASL A
        ASL A
        STA <5
        LDA <3
        ASL A
        ASL A
        ASL A
        CLC
        ADC <5
        STA <5
        LDA <1
        SEC
        SBC <5
        TAY
        LDA <3
        STA <12
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD12_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD12_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD24_16 - unsigned 16-bit /24 = (n >> 3) / 3
; ABI => S   args 2 · SP +0 · result in place; rem in Y
~UDIVMOD24_16 START
        PHD
        PHA
        PHA
        PHA                     ; third local word keeps <5 clear of the saved DP
        TSC
        TCD
        LDA <12             ; n
        STA <1              ; saved n
        LSR A
        LSR A
        LSR A
        PHA
        JSL ~UDIVMOD3_16
        PLA                 ; q
        STA <3
        LDA <3
        ASL A
        ASL A
        ASL A
        STA <5
        LDA <3
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <5
        STA <5
        LDA <1
        SEC
        SBC <5
        TAY
        LDA <3
        STA <12
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD24_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD24_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD48_16 - unsigned 16-bit /48 = (n >> 4) / 3
; ABI => S   args 2 · SP +0 · result in place; rem in Y
~UDIVMOD48_16 START
        PHD
        PHA
        PHA
        PHA                     ; third local word keeps <5 clear of the saved DP
        TSC
        TCD
        LDA <12             ; n
        STA <1              ; saved n
        LSR A
        LSR A
        LSR A
        LSR A
        PHA
        JSL ~UDIVMOD3_16
        PLA                 ; q
        STA <3
        LDA <3
        ASL A
        ASL A
        ASL A
        ASL A
        STA <5
        LDA <3
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <5
        STA <5
        LDA <1
        SEC
        SBC <5
        TAY
        LDA <3
        STA <12
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD48_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD48_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD80_16 - unsigned 16-bit /80 = (n >> 4) / 5
; ABI => S   args 2 · SP +0 · result in place; rem in Y
~UDIVMOD80_16 START
        PHD
        PHA
        PHA
        PHA                     ; third local word keeps <5 clear of the saved DP
        TSC
        TCD
        LDA <12             ; n
        STA <1              ; saved n
        LSR A
        LSR A
        LSR A
        LSR A
        PHA
        JSL ~UDIVMOD5_16
        PLA                 ; q
        STA <3
        LDA <3
        ASL A
        ASL A
        ASL A
        ASL A
        STA <5
        LDA <3
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <5
        STA <5
        LDA <1
        SEC
        SBC <5
        TAY
        LDA <3
        STA <12
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD80_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD80_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~UDIVMOD26_16 - unsigned 16-bit /26 = (n >> 1) / 13
; ABI => S   args 2 · SP +0 · result in place; rem in Y
~UDIVMOD26_16 START
        PHD
        PHA
        PHA
        PHA                     ; third local word keeps <5 clear of the saved DP
        TSC
        TCD
        LDA <12             ; n
        STA <1              ; saved n
        LSR A
        PHA
        JSL ~UDIVMOD13_16
        PLA                 ; q
        STA <3
        LDA <3
        ASL A
        STA <5
        LDA <3
        ASL A
        ASL A
        ASL A
        CLC
        ADC <5
        STA <5
        LDA <3
        ASL A
        ASL A
        ASL A
        ASL A
        CLC
        ADC <5
        STA <5
        LDA <1
        SEC
        SBC <5
        TAY
        LDA <3
        STA <12
        PLA
        PLA
        PLA
        PLD
        RTL
        ENDP
; ABI => S   args 2 · SP +0 · result in place
~UMOD26_16 START
        LDA 4,S
        PHA
        JSL ~UDIVMOD26_16
        PLA
        TYA
        STA 4,S
        RTL
        ENDP
; ~SDIVMOD5_16 - 16-bit signed /5 (in-place quot, signed rem in Y)
; ABI => S   args 2 · SP +0 · result in place; rem in Y
~SDIVMOD5_16 START
        LDA 4,S
        BPL _pos
        EOR #$FFFF
        INC A
        PHA
        JSL ~UDIVMOD5_16
        PLA
        EOR #$FFFF
        INC A
        STA 4,S
        TYA
        EOR #$FFFF
        INC A
        TAY
        RTL
_pos    PHA
        JSL ~UDIVMOD5_16
        PLA
        STA 4,S
        RTL
        ENDP
; ~LNIB32 - (a >> b) & $000F when b is a multiple of 4 (nibble extraction).
; ~LBYTE32 - (a >> b) & $00FF when b is a multiple of 8 (byte extraction).
; Same ABI as ~LSHR32: ret(3) b(4) a(4); result replaces a; SP +4.
; b is masked to 5 bits, as ~LSHR32 does. Byte index = b >> 3, loaded
; from the stacked operand with LDA dp,X. IRQ-safe frame above S.
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
~LNIB32 START
        LDY #1
        BRA _lb_start
        ENTRY ~LBYTE32
~LBYTE32
        LDY #0
_lb_start
        PHD
        PHA
        PHA
        TSC
        TCD
        STY <3                  ; 1 = nibble
        LDA <10                 ; count
        AND #$001F
        STA <1
        LSR A
        LSR A
        LSR A                   ; byte index
        CLC
        ADC #14                 ; operand a at <14
        TAX
        LDA <0,X
        AND #$00FF
        SEP #$20
        STA <2                  ; byte slot above S; <0 is at S, <5,<6 hold the saved DP
        REP #$20
        LDA <3
        AND #$00FF
        BEQ _lb_byte
        LDA <1
        AND #$0004
        BEQ _lb_low
        LDA <2
        AND #$00FF
        LSR A
        LSR A
        LSR A
        LSR A
        BRA _lb_store
_lb_low
        LDA <2
        AND #$00FF
        AND #$000F
        BRA _lb_store
_lb_byte
        LDA <2
        AND #$00FF
_lb_store
        STA <14
        STZ <16
        PLA
        PLA
        PLD
        TAX
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        TXA
        TSC
        CLC
        ADC #4
        TCS
        RTL
        ENDP

; ~UDIVC16_MUL - internal: <product> = n * A, n at <14 of the caller's
; 4-word frame. Product low <1, high <3, bit 32 in <5. Same bank (JSR).
; Scratch above S. Clobbers A, X, Y.
~UDIVC16_MUL START
        STA <7                  ; multiplier, shifted out MSB first
        LDA #0
        STA <1                  ; product starts at 0; n stays at <14
        STA <3
        STA <5
        LDX #16
_cm_loop
        ASL <1
        ROL <3
        ROL <5
        ASL <7
        BCC _cm_no
        LDA <1
        CLC
        ADC <14
        STA <1
        LDA <3
        ADC #0
        STA <3
        LDA <5
        ADC #0
        STA <5
_cm_no
        DEX
        BNE _cm_loop
        RTS
        ENDP
