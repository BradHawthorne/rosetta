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
        LDA 6,S             ; a
        STA _work
        LDA 4,S             ; b
        STA _work+2
        STZ _work+4          ; result = 0
        LDX #16
_loop   LSR _work            ; shift a right
        BCC _skip
        LDA _work+4
        CLC
        ADC _work+2
        STA _work+4
_skip   ASL _work+2          ; b <<= 1
        DEX
        BNE _loop
; Store result and remove b from stack
        LDA _work+4
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_work   DS  16
        ENDP

;=======================================================================
; 16-BIT UNSIGNED MULTIPLY (same algorithm, unsigned is identical)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
;=======================================================================
~UMUL16 START
        LDA 6,S
        STA _work
        LDA 4,S
        STA _work+2
        STZ _work+4
        LDX #16
_loop   LSR _work
        BCC _skip
        LDA _work+4
        CLC
        ADC _work+2
        STA _work+4
_skip   ASL _work+2
        DEX
        BNE _loop
        LDA _work+4
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_work   DS  16
        ENDP

;=======================================================================
; 16-BIT SIGNED DIVIDE  a / b
; Stack on entry: ret(3) b(2) a(2)
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~DIV16  START
; Handle signs: compute abs values, track sign of result
        LDA 6,S             ; a
        STA _work
        LDA 4,S             ; b
        STA _work+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _work+2          ; divisor
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _work            ; dividend := 0
        LDA #1
        STA _work+2          ; divisor  := 1  -> quotient/remainder 0
_rt06   ANOP
        STZ _work+6          ; sign flag
; Make a positive
        LDA _work
        BPL _apos
        EOR #$FFFF
        INA
        STA _work
        LDA _work+6
        EOR #1
        STA _work+6
_apos
; Make b positive
        LDA _work+2
        BPL _bpos
        EOR #$FFFF
        INA
        STA _work+2
        LDA _work+6
        EOR #1
        STA _work+6
_bpos
; Unsigned divide
        JSR _udiv16
; Apply sign
        LDA _work+6
        BEQ _done
        LDA _work+4          ; negate quotient
        EOR #$FFFF
        INA
        STA _work+4
_done   LDA _work+4
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL

; Internal unsigned 16-bit divide: _work / _work+2 -> quotient _work+4, remainder _work+8
_udiv16 STZ _work+4          ; quotient = 0
        STZ _work+8          ; remainder = 0
        LDX #16
_dloop  ASL _work            ; shift dividend left into remainder
        ROL _work+8
        LDA _work+8
        SEC
        SBC _work+2          ; try subtract divisor
        BCC _dskip
        STA _work+8
        SEC                  ; quotient bit = 1
        BRA _dset
_dskip  CLC                  ; quotient bit = 0
_dset   ROL _work+4          ; shift carry into quotient
        DEX
        BNE _dloop
        RTS

_work   DS  16
        ENDP

;=======================================================================
; 16-BIT SIGNED MODULUS  a % b
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~MOD16  START
        LDA 6,S             ; a
        STA _work
        LDA 4,S             ; b
        STA _work+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _work+2          ; divisor
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _work            ; dividend := 0
        LDA #1
        STA _work+2          ; divisor  := 1  -> quotient/remainder 0
_rt06   ANOP
        STZ _work+6          ; sign of remainder = sign of dividend
; Make a positive, track sign
        LDA _work
        BPL _apos
        EOR #$FFFF
        INA
        STA _work
        INC _work+6
_apos
; Make b positive
        LDA _work+2
        BPL _bpos
        EOR #$FFFF
        INA
        STA _work+2
_bpos
; Unsigned divide to get remainder
        STZ _work+4          ; quotient (unused)
        STZ _work+8          ; remainder
        LDX #16
_dloop  ASL _work
        ROL _work+8
        LDA _work+8
        SEC
        SBC _work+2
        BCC _dskip
        STA _work+8
_dskip  DEX
        BNE _dloop
; Apply sign of dividend to remainder
        LDA _work+6
        BEQ _done
        LDA _work+8
        EOR #$FFFF
        INA
        STA _work+8
_done   LDA _work+8
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_work   DS  16
        ENDP

;=======================================================================
; 16-BIT UNSIGNED DIVIDE
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UDIV16 START
        LDA 6,S
        STA _work
        LDA 4,S
        STA _work+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _work+2          ; divisor
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _work            ; dividend := 0
        LDA #1
        STA _work+2          ; divisor  := 1  -> quotient/remainder 0
_rt06   ANOP
        STZ _work+4          ; quotient
        STZ _work+8          ; remainder
        LDX #16
_dloop  ASL _work
        ROL _work+8
        LDA _work+8
        SEC
        SBC _work+2
        BCC _dskip
        STA _work+8
        SEC
        BRA _dset
_dskip  CLC
_dset   ROL _work+4
        DEX
        BNE _dloop
        LDA _work+4
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_work   DS  16
        ENDP

;=======================================================================
; 16-BIT UNSIGNED MODULUS
; ABI => S   args 4 · SP +2 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UMOD16 START
        LDA 6,S
        STA _work
        LDA 4,S
        STA _work+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _work+2          ; divisor
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _work            ; dividend := 0
        LDA #1
        STA _work+2          ; divisor  := 1  -> quotient/remainder 0
_rt06   ANOP
        STZ _work+8          ; remainder
        LDX #16
_dloop  ASL _work
        ROL _work+8
        LDA _work+8
        SEC
        SBC _work+2
        BCC _dskip
        STA _work+8
_dskip  DEX
        BNE _dloop
        LDA _work+8
        STA 6,S
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_work   DS  16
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
; Copy operands to work area
        LDA 8,S
        STA _a
        LDA 10,S
        STA _a+2
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
; Track sign
        STZ _sign
        LDA _a+2
        BPL _apos
        SEC
        LDA #0
        SBC _a
        STA _a
        LDA #0
        SBC _a+2
        STA _a+2
        INC _sign
_apos   LDA _b+2
        BPL _bpos
        SEC
        LDA #0
        SBC _b
        STA _b
        LDA #0
        SBC _b+2
        STA _b+2
        LDA _sign
        EOR #1
        STA _sign
_bpos
; 32x32 multiply (truncated to 32 bits): result = a * b
        STZ _res
        STZ _res+2
        LDX #32
_loop   LSR _a+2
        ROR _a              ; shift a right
        BCC _skip
        LDA _res
        CLC
        ADC _b
        STA _res
        LDA _res+2
        ADC _b+2
        STA _res+2
_skip   ASL _b
        ROL _b+2            ; shift b left
        DEX
        BNE _loop
; Apply sign
        LDA _sign
        BEQ _done
        SEC
        LDA #0
        SBC _res
        STA _res
        LDA #0
        SBC _res+2
        STA _res+2
_done
; Store result
        LDA _res
        STA 8,S
        LDA _res+2
        STA 10,S
; Remove b (4 bytes)
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
_a      DS  4
_b      DS  4
_res    DS  4
_sign   DS  2
        ENDP

;=======================================================================
; 32-BIT UNSIGNED MULTIPLY
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~UMUL32 START
        LDA 8,S
        STA _a
        LDA 10,S
        STA _a+2
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        STZ _res
        STZ _res+2
        LDX #32
_loop   LSR _a+2
        ROR _a
        BCC _skip
        LDA _res
        CLC
        ADC _b
        STA _res
        LDA _res+2
        ADC _b+2
        STA _res+2
_skip   ASL _b
        ROL _b+2
        DEX
        BNE _loop
        LDA _res
        STA 8,S
        LDA _res+2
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
_a      DS  4
_b      DS  4
_res    DS  4
        ENDP

;=======================================================================
; 32-BIT SIGNED DIVIDE  a / b -> quotient
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~DIV32  START
        LDA 8,S
        STA _a
        LDA 10,S
        STA _a+2
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2             ; divisor  := 1
_rt06   ANOP
        STZ _sign
; Make a positive
        LDA _a+2
        BPL _apos
        SEC
        LDA #0
        SBC _a
        STA _a
        LDA #0
        SBC _a+2
        STA _a+2
        INC _sign
_apos
; Make b positive
        LDA _b+2
        BPL _bpos
        SEC
        LDA #0
        SBC _b
        STA _b
        LDA #0
        SBC _b+2
        STA _b+2
        LDA _sign
        EOR #1
        STA _sign
_bpos
; Unsigned 32-bit divide
        JSR _udiv32
; Apply sign to quotient
        LDA _sign
        BEQ _done
        SEC
        LDA #0
        SBC _quot
        STA _quot
        LDA #0
        SBC _quot+2
        STA _quot+2
_done   LDA _quot
        STA 8,S
        LDA _quot+2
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

; Internal: unsigned 32/32 -> quotient in _quot, remainder in _rem
_udiv32 STZ _quot
        STZ _quot+2
        STZ _rem
        STZ _rem+2
        LDX #32
_dloop  ASL _a              ; shift dividend left into remainder
        ROL _a+2
        ROL _rem
        ROL _rem+2
; Try subtract divisor from remainder
        LDA _rem
        SEC
        SBC _b
        TAY                  ; save low result
        LDA _rem+2
        SBC _b+2
        BCC _dskip           ; remainder < divisor, skip
        STA _rem+2
        STY _rem            ; commit subtraction
        SEC                  ; quotient bit = 1
        BRA _dset
_dskip  CLC                  ; quotient bit = 0
_dset   ROL _quot
        ROL _quot+2
        DEX
        BNE _dloop
        RTS

_a      DS  4
_b      DS  4
_quot   DS  4
_rem    DS  4
_sign   DS  2
        ENDP

;=======================================================================
; 32-BIT UNSIGNED DIVIDE
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UDIV32 START
        LDA 8,S
        STA _a
        LDA 10,S
        STA _a+2
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2             ; divisor  := 1
_rt06   ANOP
        STZ _quot
        STZ _quot+2
        STZ _rem
        STZ _rem+2
        LDX #32
_dloop  ASL _a
        ROL _a+2
        ROL _rem
        ROL _rem+2
        LDA _rem
        SEC
        SBC _b
        TAY
        LDA _rem+2
        SBC _b+2
        BCC _dskip
        STA _rem+2
        STY _rem
        SEC
        BRA _dset
_dskip  CLC
_dset   ROL _quot
        ROL _quot+2
        DEX
        BNE _dloop
        LDA _quot
        STA 8,S
        LDA _quot+2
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
_a      DS  4
_b      DS  4
_quot   DS  4
_rem    DS  4
        ENDP

;=======================================================================
; 32-BIT SIGNED MODULUS  a % b -> remainder
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~MOD32  START
        LDA 8,S
        STA _a
        LDA 10,S
        STA _a+2
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2             ; divisor  := 1
_rt06   ANOP
        STZ _sign            ; sign of remainder = sign of dividend
; Make a positive
        LDA _a+2
        BPL _apos
        SEC
        LDA #0
        SBC _a
        STA _a
        LDA #0
        SBC _a+2
        STA _a+2
        INC _sign
_apos
; Make b positive
        LDA _b+2
        BPL _bpos
        SEC
        LDA #0
        SBC _b
        STA _b
        LDA #0
        SBC _b+2
        STA _b+2
_bpos
; Unsigned divide
        STZ _rem
        STZ _rem+2
        LDX #32
_dloop  ASL _a
        ROL _a+2
        ROL _rem
        ROL _rem+2
        LDA _rem
        SEC
        SBC _b
        TAY
        LDA _rem+2
        SBC _b+2
        BCC _dskip
        STA _rem+2
        STY _rem
_dskip  DEX
        BNE _dloop
; Apply sign to remainder
        LDA _sign
        BEQ _done
        SEC
        LDA #0
        SBC _rem
        STA _rem
        LDA #0
        SBC _rem+2
        STA _rem+2
_done   LDA _rem
        STA 8,S
        LDA _rem+2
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
_a      DS  4
_b      DS  4
_rem    DS  4
_sign   DS  2
        ENDP

;=======================================================================
; 32-BIT UNSIGNED MODULUS
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UMOD32 START
        LDA 8,S
        STA _a
        LDA 10,S
        STA _a+2
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2             ; divisor  := 1
_rt06   ANOP
        STZ _rem
        STZ _rem+2
        LDX #32
_dloop  ASL _a
        ROL _a+2
        ROL _rem
        ROL _rem+2
        LDA _rem
        SEC
        SBC _b
        TAY
        LDA _rem+2
        SBC _b+2
        BCC _dskip
        STA _rem+2
        STY _rem
_dskip  DEX
        BNE _dloop
        LDA _rem
        STA 8,S
        LDA _rem+2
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
_a      DS  4
_b      DS  4
_rem    DS  4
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
; ABI BUGFIX 2026-07-22: the count is passed as a full 32-bit long (4 bytes),
; consistent with ~ADD32 and every other 32-bit binary op -- cciigs promotes the
; shift RHS to long. This routine previously read the count as 1 word and then
; took a_lo/a_hi from 6,S/8,S (the count's HIGH word and a_lo), corrupting the
; operand, and removed only 2 bytes, imbalancing the stack. Correct layout:
;   4,S count_lo   6,S count_hi(ignored, count is clamped 0-31)
;   8,S a_lo      10,S a_hi
        LDA 4,S             ; count (low word; high word 6,S ignored)
        AND #$001F           ; clamp to 0-31
        TAX
        LDA 8,S             ; a_lo
        STA _lo
        LDA 10,S            ; a_hi
        BRA _test
_loop   ASL _lo
        ROL A                ; shift through carry
_test   DEX
        BPL _loop
        STA 10,S            ; result_hi
        LDA _lo
        STA 8,S             ; result_lo
; Remove count (4 bytes), same cleanup as ~ADD32
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
_lo     DS  2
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
; ABI BUGFIX 2026-07-22: see ~SHL32. Count is a full long; operand at 8,S/10,S;
; remove 4 bytes.
        LDA 4,S             ; count (low word; high word 6,S ignored)
        AND #$001F
        TAX
        LDA 8,S             ; a_lo
        STA _lo
        LDA 10,S            ; a_hi
        BRA _test
_loop   LSR A                ; shift high right
        ROR _lo             ; rotate into low
_test   DEX
        BPL _loop
        STA 10,S            ; result_hi
        LDA _lo
        STA 8,S             ; result_lo
; Remove count (4 bytes)
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
_lo     DS  2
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
; ABI BUGFIX 2026-07-22: see ~SHL32. Count is a full long; operand at 8,S/10,S;
; remove 4 bytes.
        LDA 4,S             ; count (low word; high word 6,S ignored)
        AND #$001F
        TAX
        LDA 8,S             ; a_lo
        STA _lo
        LDA 10,S            ; a_hi
        BRA _test
_loop   CMP #$8000           ; carry = sign bit
        ROR A                ; rotate right preserving sign
        ROR _lo
_test   DEX
        BPL _loop
        STA 10,S            ; result_hi
        LDA _lo
        STA 8,S             ; result_lo
; Remove count (4 bytes)
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
_lo     DS  2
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
; Read parameters.  Save caller's DP and set DP to our local _size
; storage so [_src]/[_dst] indirect-long actually reads/writes through
; OUR _src/_dst pointers — they're DP slots, not abs addresses.
; Without this, `STA [_dst],Y` reads a DP offset (low byte of _dst's
; linked address) interpreted against caller's DP — silent garbage.
        PHD                  ; save caller's DP   (frame: 4,S→6,S etc.)
        LDA #_size
        TCD                  ; DP = address of _size; offset 0 = _size,
                             ;       2 = _src, 6 = _dst
        LDA 6,S              ; size  (4,S after PHD bumped 2)
        STA <0
        LDA 8,S              ; src_lo
        STA <2
        LDA 10,S             ; src_hi
        STA <4
        LDA 12,S             ; dst_lo
        STA <6
        LDA 14,S             ; dst_hi
        STA <8
; Simple byte copy loop
        LDY #0
        LDA <0               ; size
        BEQ _done
        TAX
_loop   SEP #$20
        LDA [<2],Y           ; src
        STA [<6],Y           ; dst
        REP #$20
        INY
        DEX
        BNE _loop
_done
        PLD                  ; restore caller's DP
; Remove all params (2+4+4=10 bytes) from stack.
; Move ret address up by 10
        SEP #$20
        LDA 3,S
        STA 13,S
        REP #$20
        LDA 1,S
        STA 11,S
; Adjust SP by 10 (5 x PLA)
        PLA
        PLA
        PLA
        PLA
        PLA
        RTL
_size   DS  2
_src    DS  4
_dst    DS  4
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
; Copy operands
        LDA 12,S
        STA _a
        LDA 14,S
        STA _a+2
        LDA 16,S
        STA _a+4
        LDA 18,S
        STA _a+6
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        LDA 8,S
        STA _b+4
        LDA 10,S
        STA _b+6
; Track sign
        STZ _sign
        LDA _a+6
        BPL _apos
        JSR _neg_a
        INC _sign
_apos   LDA _b+6
        BPL _bpos
        JSR _neg_b
        LDA _sign
        EOR #1
        STA _sign
_bpos
; Multiply
        STZ _res
        STZ _res+2
        STZ _res+4
        STZ _res+6
        LDX #64
_loop   LSR _a+6
        ROR _a+4
        ROR _a+2
        ROR _a
        BCC _skip
        CLC
        LDA _res
        ADC _b
        STA _res
        LDA _res+2
        ADC _b+2
        STA _res+2
        LDA _res+4
        ADC _b+4
        STA _res+4
        LDA _res+6
        ADC _b+6
        STA _res+6
_skip   ASL _b
        ROL _b+2
        ROL _b+4
        ROL _b+6
        DEX
        BNE _loop
; Apply sign
        LDA _sign
        BEQ _done
        SEC
        LDA #0
        SBC _res
        STA _res
        LDA #0
        SBC _res+2
        STA _res+2
        LDA #0
        SBC _res+4
        STA _res+4
        LDA #0
        SBC _res+6
        STA _res+6
_done
; Store result over a, remove b
        LDA _res
        STA 12,S
        LDA _res+2
        STA 14,S
        LDA _res+4
        STA 16,S
        LDA _res+6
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

_neg_a  SEC
        LDA #0
        SBC _a
        STA _a
        LDA #0
        SBC _a+2
        STA _a+2
        LDA #0
        SBC _a+4
        STA _a+4
        LDA #0
        SBC _a+6
        STA _a+6
        RTS

_neg_b  SEC
        LDA #0
        SBC _b
        STA _b
        LDA #0
        SBC _b+2
        STA _b+2
        LDA #0
        SBC _b+4
        STA _b+4
        LDA #0
        SBC _b+6
        STA _b+6
        RTS

_a      DS  8
_b      DS  8
_res    DS  8
_sign   DS  2
        ENDP

;=======================================================================
; ~UMUL64  - 64-bit unsigned multiply
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~UMUL64 START
        LDA 12,S
        STA _a
        LDA 14,S
        STA _a+2
        LDA 16,S
        STA _a+4
        LDA 18,S
        STA _a+6
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        LDA 8,S
        STA _b+4
        LDA 10,S
        STA _b+6
        STZ _res
        STZ _res+2
        STZ _res+4
        STZ _res+6
        LDX #64
_loop   LSR _a+6
        ROR _a+4
        ROR _a+2
        ROR _a
        BCC _skip
        CLC
        LDA _res
        ADC _b
        STA _res
        LDA _res+2
        ADC _b+2
        STA _res+2
        LDA _res+4
        ADC _b+4
        STA _res+4
        LDA _res+6
        ADC _b+6
        STA _res+6
_skip   ASL _b
        ROL _b+2
        ROL _b+4
        ROL _b+6
        DEX
        BNE _loop
        LDA _res
        STA 12,S
        LDA _res+2
        STA 14,S
        LDA _res+4
        STA 16,S
        LDA _res+6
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
_a      DS  8
_b      DS  8
_res    DS  8
        ENDP

;=======================================================================
; ~DIV64  - 64-bit signed divide (a / b -> quotient)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~DIV64  START
        LDA 12,S
        STA _a
        LDA 14,S
        STA _a+2
        LDA 16,S
        STA _a+4
        LDA 18,S
        STA _a+6
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        LDA 8,S
        STA _b+4
        LDA 10,S
        STA _b+6
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2
        ORA _b+4
        ORA _b+6             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2
        STZ _a+4
        STZ _a+6             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2
        STZ _b+4
        STZ _b+6             ; divisor  := 1
_rt06   ANOP
        STZ _sign
        LDA _a+6
        BPL _apos
        JSR _neg_a
        INC _sign
_apos   LDA _b+6
        BPL _bpos
        JSR _neg_b
        LDA _sign
        EOR #1
        STA _sign
_bpos   JSR _udiv64
        LDA _sign
        BEQ _done
        JSR _neg_q
_done   LDA _quot
        STA 12,S
        LDA _quot+2
        STA 14,S
        LDA _quot+4
        STA 16,S
        LDA _quot+6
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

; Internal 64/64 unsigned divide
_udiv64 STZ _quot
        STZ _quot+2
        STZ _quot+4
        STZ _quot+6
        STZ _rem
        STZ _rem+2
        STZ _rem+4
        STZ _rem+6
        LDX #64
_dloop  ASL _a
        ROL _a+2
        ROL _a+4
        ROL _a+6
        ROL _rem
        ROL _rem+2
        ROL _rem+4
        ROL _rem+6
; Try subtract b from rem
        SEC
        LDA _rem
        SBC _b
        STA _tmp
        LDA _rem+2
        SBC _b+2
        STA _tmp+2
        LDA _rem+4
        SBC _b+4
        STA _tmp+4
        LDA _rem+6
        SBC _b+6
        BCC _dskip
; Commit subtraction
        STA _rem+6
        LDA _tmp+4
        STA _rem+4
        LDA _tmp+2
        STA _rem+2
        LDA _tmp
        STA _rem
        SEC
        BRA _dset
_dskip  CLC
_dset   ROL _quot
        ROL _quot+2
        ROL _quot+4
        ROL _quot+6
        DEX
        BNE _dloop
        RTS

_neg_a  SEC
        LDA #0
        SBC _a
        STA _a
        LDA #0
        SBC _a+2
        STA _a+2
        LDA #0
        SBC _a+4
        STA _a+4
        LDA #0
        SBC _a+6
        STA _a+6
        RTS

_neg_b  SEC
        LDA #0
        SBC _b
        STA _b
        LDA #0
        SBC _b+2
        STA _b+2
        LDA #0
        SBC _b+4
        STA _b+4
        LDA #0
        SBC _b+6
        STA _b+6
        RTS

_neg_q  SEC
        LDA #0
        SBC _quot
        STA _quot
        LDA #0
        SBC _quot+2
        STA _quot+2
        LDA #0
        SBC _quot+4
        STA _quot+4
        LDA #0
        SBC _quot+6
        STA _quot+6
        RTS

_a      DS  8
_b      DS  8
_quot   DS  8
_rem    DS  8
_tmp    DS  8
_sign   DS  2
        ENDP

;=======================================================================
; ~UDIV64  - 64-bit unsigned divide
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UDIV64 START
        LDA 12,S
        STA _a
        LDA 14,S
        STA _a+2
        LDA 16,S
        STA _a+4
        LDA 18,S
        STA _a+6
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        LDA 8,S
        STA _b+4
        LDA 10,S
        STA _b+6
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2
        ORA _b+4
        ORA _b+6             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2
        STZ _a+4
        STZ _a+6             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2
        STZ _b+4
        STZ _b+6             ; divisor  := 1
_rt06   ANOP
        STZ _quot
        STZ _quot+2
        STZ _quot+4
        STZ _quot+6
        STZ _rem
        STZ _rem+2
        STZ _rem+4
        STZ _rem+6
        LDX #64
_dloop  ASL _a
        ROL _a+2
        ROL _a+4
        ROL _a+6
        ROL _rem
        ROL _rem+2
        ROL _rem+4
        ROL _rem+6
        SEC
        LDA _rem
        SBC _b
        STA _tmp
        LDA _rem+2
        SBC _b+2
        STA _tmp+2
        LDA _rem+4
        SBC _b+4
        STA _tmp+4
        LDA _rem+6
        SBC _b+6
        BCC _dskip
        STA _rem+6
        LDA _tmp+4
        STA _rem+4
        LDA _tmp+2
        STA _rem+2
        LDA _tmp
        STA _rem
        SEC
        BRA _dset
_dskip  CLC
_dset   ROL _quot
        ROL _quot+2
        ROL _quot+4
        ROL _quot+6
        DEX
        BNE _dloop
        LDA _quot
        STA 12,S
        LDA _quot+2
        STA 14,S
        LDA _quot+4
        STA 16,S
        LDA _quot+6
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
_a      DS  8
_b      DS  8
_quot   DS  8
_rem    DS  8
_tmp    DS  8
        ENDP

;=======================================================================
; ~MOD64  - 64-bit signed modulus (a % b -> remainder)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~MOD64  START
        LDA 12,S
        STA _a
        LDA 14,S
        STA _a+2
        LDA 16,S
        STA _a+4
        LDA 18,S
        STA _a+6
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        LDA 8,S
        STA _b+4
        LDA 10,S
        STA _b+6
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2
        ORA _b+4
        ORA _b+6             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2
        STZ _a+4
        STZ _a+6             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2
        STZ _b+4
        STZ _b+6             ; divisor  := 1
_rt06   ANOP
        STZ _sign
        LDA _a+6
        BPL _apos
        SEC
        LDA #0
        SBC _a
        STA _a
        LDA #0
        SBC _a+2
        STA _a+2
        LDA #0
        SBC _a+4
        STA _a+4
        LDA #0
        SBC _a+6
        STA _a+6
        INC _sign
_apos   LDA _b+6
        BPL _bpos
        SEC
        LDA #0
        SBC _b
        STA _b
        LDA #0
        SBC _b+2
        STA _b+2
        LDA #0
        SBC _b+4
        STA _b+4
        LDA #0
        SBC _b+6
        STA _b+6
_bpos
; Unsigned divide
        STZ _rem
        STZ _rem+2
        STZ _rem+4
        STZ _rem+6
        LDX #64
_dloop  ASL _a
        ROL _a+2
        ROL _a+4
        ROL _a+6
        ROL _rem
        ROL _rem+2
        ROL _rem+4
        ROL _rem+6
        SEC
        LDA _rem
        SBC _b
        STA _tmp
        LDA _rem+2
        SBC _b+2
        STA _tmp+2
        LDA _rem+4
        SBC _b+4
        STA _tmp+4
        LDA _rem+6
        SBC _b+6
        BCC _dskip
        STA _rem+6
        LDA _tmp+4
        STA _rem+4
        LDA _tmp+2
        STA _rem+2
        LDA _tmp
        STA _rem
_dskip  DEX
        BNE _dloop
; Apply sign of dividend to remainder
        LDA _sign
        BEQ _done
        SEC
        LDA #0
        SBC _rem
        STA _rem
        LDA #0
        SBC _rem+2
        STA _rem+2
        LDA #0
        SBC _rem+4
        STA _rem+4
        LDA #0
        SBC _rem+6
        STA _rem+6
_done   LDA _rem
        STA 12,S
        LDA _rem+2
        STA 14,S
        LDA _rem+4
        STA 16,S
        LDA _rem+6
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
_a      DS  8
_b      DS  8
_rem    DS  8
_tmp    DS  8
_sign   DS  2
        ENDP

;=======================================================================
; ~UMOD64  - 64-bit unsigned modulus
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  divisor 0 leaves an all-ones quotient, silently (ledger RT-06).
;=======================================================================
~UMOD64 START
        LDA 12,S
        STA _a
        LDA 14,S
        STA _a+2
        LDA 16,S
        STA _a+4
        LDA 18,S
        STA _a+6
        LDA 4,S
        STA _b
        LDA 6,S
        STA _b+2
        LDA 8,S
        STA _b+4
        LDA 10,S
        STA _b+6
; Ledger RT-06.  A zero divisor used to succeed every trial subtract, so the
; quotient filled with ones: 100u/0u gave $FFFF and the 64-bit form gave
; $FFFFFFFFFFFFFFFF, silently.  C leaves the result undefined so garbage is
; legal there, but Pascal requires a detectable runtime error and pciigs has no
; guard of its own -- an all-ones answer was the worst of both.
; Now: ~IOError := $8001 (RT_ERR_DIVZERO -- outside the GS/OS code range, so it
; cannot be confused with one), and the operands are replaced with 0/1 so the
; existing loop yields a DEFINED quotient and remainder of 0.  Pascal sees it
; through `ioresult`; C programs that ignore it get 0 instead of all-ones.
        LDA _b
        ORA _b+2
        ORA _b+4
        ORA _b+6             ; divisor == 0 ?
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ _a
        STZ _a+2
        STZ _a+4
        STZ _a+6             ; dividend := 0
        LDA #1
        STA _b
        STZ _b+2
        STZ _b+4
        STZ _b+6             ; divisor  := 1
_rt06   ANOP
        STZ _rem
        STZ _rem+2
        STZ _rem+4
        STZ _rem+6
        LDX #64
_dloop  ASL _a
        ROL _a+2
        ROL _a+4
        ROL _a+6
        ROL _rem
        ROL _rem+2
        ROL _rem+4
        ROL _rem+6
        SEC
        LDA _rem
        SBC _b
        STA _tmp
        LDA _rem+2
        SBC _b+2
        STA _tmp+2
        LDA _rem+4
        SBC _b+4
        STA _tmp+4
        LDA _rem+6
        SBC _b+6
        BCC _dskip
        STA _rem+6
        LDA _tmp+4
        STA _rem+4
        LDA _tmp+2
        STA _rem+2
        LDA _tmp
        STA _rem
_dskip  DEX
        BNE _dloop
        LDA _rem
        STA 12,S
        LDA _rem+2
        STA 14,S
        LDA _rem+4
        STA 16,S
        LDA _rem+6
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
_a      DS  8
_b      DS  8
_rem    DS  8
_tmp    DS  8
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
; ABI BUGFIX 2026-07-22: the count is passed as a full 64-bit long long (8
; bytes), consistent with ~ADD64. Operand a is at 12,S..18,S (not 6,S..12,S),
; and 8 bytes must be removed (not 2). Previously read a from the count's upper
; words + a's low words -> garbage, and imbalanced the stack.
;   4,S count_w0  6,S/8,S/10,S count upper (ignored, clamped 0-63)
;   12,S a_w0  14,S a_w1  16,S a_w2  18,S a_w3
        LDA 4,S             ; count (low word)
        AND #$003F           ; clamp to 0-63
        TAX
        LDA 12,S
        STA _w0
        LDA 14,S
        STA _w1
        LDA 16,S
        STA _w2
        LDA 18,S
        STA _w3
        BRA _test
_loop   ASL _w0
        ROL _w1
        ROL _w2
        ROL _w3
_test   DEX
        BPL _loop
        LDA _w0
        STA 12,S
        LDA _w1
        STA 14,S
        LDA _w2
        STA 16,S
        LDA _w3
        STA 18,S
; Remove count (8 bytes), same cleanup as ~ADD64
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
_w0     DS  2
_w1     DS  2
_w2     DS  2
_w3     DS  2
        ENDP

;=======================================================================
; ~LSHR64  - 64-bit logical shift right
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  shift count is masked (AND #$003F), not saturated: x<<64 computes
;       x<<0.
;=======================================================================
~LSHR64 START
; ABI BUGFIX 2026-07-22: see ~SHL64. Count is a full long long; operand at
; 12,S..18,S; remove 8 bytes.
        LDA 4,S
        AND #$003F
        TAX
        LDA 12,S
        STA _w0
        LDA 14,S
        STA _w1
        LDA 16,S
        STA _w2
        LDA 18,S
        STA _w3
        BRA _test
_loop   LSR _w3
        ROR _w2
        ROR _w1
        ROR _w0
_test   DEX
        BPL _loop
        LDA _w0
        STA 12,S
        LDA _w1
        STA 14,S
        LDA _w2
        STA 16,S
        LDA _w3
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
_w0     DS  2
_w1     DS  2
_w2     DS  2
_w3     DS  2
        ENDP

;=======================================================================
; ~ASHR64  - 64-bit arithmetic shift right (signed)
; ABI => S   args 16 · SP +8 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
; NOTE  shift count is masked (AND #$003F), not saturated: x<<64 computes
;       x<<0.
;=======================================================================
~ASHR64 START
; ABI BUGFIX 2026-07-22: see ~SHL64. Count is a full long long; operand at
; 12,S..18,S; remove 8 bytes.
        LDA 4,S
        AND #$003F
        TAX
        LDA 12,S
        STA _w0
        LDA 14,S
        STA _w1
        LDA 16,S
        STA _w2
        LDA 18,S
        STA _w3
        BRA _test
_loop   LDA _w3
        CMP #$8000           ; carry = sign bit
        ROR _w3
        ROR _w2
        ROR _w1
        ROR _w0
_test   DEX
        BPL _loop
        LDA _w0
        STA 12,S
        LDA _w1
        STA 14,S
        LDA _w2
        STA 16,S
        LDA _w3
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
_w0     DS  2
_w1     DS  2
_w2     DS  2
_w3     DS  2
        ENDP

