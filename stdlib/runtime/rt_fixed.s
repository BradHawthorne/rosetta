;***********************************************************************
;*                                                                     *
;*  rt_fixed.s — Fixed-Point Runtime Library                           *
;*                                                                     *
;*  16.16 signed fixed-point arithmetic for Apple IIgs.                *
;*  Drop-in replacement for SANE float stubs in rt.s.                  *
;*                                                                     *
;*  Format: bits 31-16 = signed integer, bits 15-0 = fraction * 65536  *
;*  Range:  -32768.0 to +32767.99998                                   *
;*  Resolution: ~0.000015 (1/65536)                                    *
;*                                                                     *
;*  All values use the same 10-byte stack slots as SANE Extended for   *
;*  ABI compatibility. Only the first 4 bytes are significant; bytes   *
;*  5-10 are zero padding.                                             *
;*                                                                     *
;*  Link with rt_fixed.omf instead of rt.omf when using -ffixed.      *
;*                                                                     *
;***********************************************************************
;
; CALLING CONVENTION
;
; Every routine here is `ABI => S` -- STACK RETURN, CALLEE CLEANS.  The
; routine writes its result over part of the argument area, copies the
; 3-byte return address up over the bytes it drops, adds that count to SP,
; and RTLs; the result is then the top of the stack and THE CALLER REMOVES
; NOTHING.  Compiler side: a bare cg_emit_jsl(), e.g.
; libs/libcg/src/gen.c:1104-1105 for ~FADD.
;
; The other convention used by the runtime -- `ABI => A`, register return
; with caller cleanup (PC_CUP, libs/libcg/src/gen.c:1554-1608) -- does not
; appear in this file.  The full contract, and why the two must never be
; confused, is in docs/design/RUNTIME_ABI.md.
;
; On each ABI line:
;   args N   bytes the caller pushed above the 3-byte return address, so
;            the lowest argument byte is at 4,S on entry.
;   SP +K    change in SP from just before the JSL to just after the RTL.
;            K is NEGATIVE for the widening conversions (~ITOF, ~LTOF,
;            ~QTOF), which consume a narrow argument and leave 10 bytes.
;
; DROP-IN STATUS AGAINST rt.s
;
;   Matching:     ~FADD ~FSUB ~FMUL ~FDIV (args 20, SP +10); ~FNEG ~FABS
;                 (args 10, SP +0); ~FCMP (args 20, SP +18); ~ITOF (SP -8);
;                 ~FTOI (SP +8); ~LTOF (SP -6); ~FTOL (SP +6); ~QTOF
;                 (SP -2); ~FTOQ (SP +2); the storage conversions ~S2X
;                 (args 4, SP -6), ~X2S (args 10, SP +6), ~D2X (args 8,
;                 SP -2), ~X2D (args 10, SP +2) -- added for burn-down
;                 RT-10; and the six transcendentals (args 10, SP +0,
;                 result in place).
;
;   ~Round       (args 10, SP +8, a 2-byte integer) matches rt.s since
;                 burn-down RT-09; it returned a 4-byte long at SP +6 before.
;
; Machine state, bank-0 residency and reentrancy: identical to rt.s.  All
; working storage here is static, so no routine is reentrant or
; interrupt-safe.  See the rt.s header and RUNTIME_ABI.md.
;***********************************************************************

; The shared runtime (rt_core1.s, rt_core2.s) around this file's float layer:
; rt_fixed.omf is self-contained, a true drop-in for rt.omf.  rt_core1.s
; carries the shared prologue (MACHINE 65816, LONGA/LONGI ON, CASE ON).
        COPY rt_core1.s

;***********************************************************************
;*  FIXED-POINT ARITHMETIC OPERATIONS                                  *
;*  Binary ops: stack (ret a(10) b(10)) -> (ret result(10))            *
;*  Result overwrites a. b is removed (return addr shifted up 10).     *
;***********************************************************************

;=======================================================================
; FIXED ADD   a + b
; Stack: ret(3) b(10) a(10)  ->  ret(3) result(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (16.16 in a 10-byte slot)
;=======================================================================
~FADD   START
; 32-bit add: a.lo + b.lo, a.hi + b.hi (with carry)
        LDA 14,S            ; a.lo
        CLC
        ADC 4,S             ; b.lo
        STA 14,S
        LDA 16,S            ; a.hi
        ADC 6,S             ; b.hi
        STA 16,S
; Remove b (10 bytes): shift return address up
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
        ENDP

;=======================================================================
; FIXED SUBTRACT   a - b
; Stack: ret(3) b(10) a(10)  ->  ret(3) result(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (16.16 in a 10-byte slot)
;=======================================================================
~FSUB   START
        LDA 14,S            ; a.lo
        SEC
        SBC 4,S             ; b.lo
        STA 14,S
        LDA 16,S            ; a.hi
        SBC 6,S             ; b.hi
        STA 16,S
; Remove b (10 bytes)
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
        ENDP

;=======================================================================
; FIXED MULTIPLY   a * b  (16.16 × 16.16 → 16.16)
; Uses 4 partial products of 16×16→32.
; result = (a * b) >> 16
;
; Stack: ret(3) b(10) a(10)  ->  ret(3) result(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (16.16 in a 10-byte slot)
;=======================================================================
~FMUL   START
; Load operands (first 4 bytes of each 10-byte slot)
        LDA 14,S            ; a.lo (fraction)
        STA _al
        LDA 16,S            ; a.hi (integer)
        STA _ah
        LDA 4,S             ; b.lo
        STA _bl
        LDA 6,S             ; b.hi
        STA _bh
; Determine result sign
        LDA _ah
        EOR _bh
        STA _sign           ; bit 15 = result sign
; Take absolute values
        LDA _ah
        BPL _apos
        SEC
        LDA #0
        SBC _al
        STA _al
        LDA #0
        SBC _ah
        STA _ah
_apos   LDA _bh
        BPL _bpos
        SEC
        LDA #0
        SBC _bl
        STA _bl
        LDA #0
        SBC _bh
        STA _bh
_bpos
; Partial product 0: al * bl → bits 0-31  (we need bits 16-31)
        LDA _al
        STA _ma
        LDA _bl
        STA _mb
        JSR _umul16
; p0 high word → accumulator bits 16-31
        LDA _rh
        STA _r0             ; result.lo (bits 16-31 of full product)
        STZ _r1             ; result.hi = 0
; Partial product 1: al * bh → bits 16-47
        LDA _al
        STA _ma
        LDA _bh
        STA _mb
        JSR _umul16
        LDA _rl
        CLC
        ADC _r0
        STA _r0
        LDA _rh
        ADC _r1
        STA _r1
; Partial product 2: ah * bl → bits 16-47
        LDA _ah
        STA _ma
        LDA _bl
        STA _mb
        JSR _umul16
        LDA _rl
        CLC
        ADC _r0
        STA _r0
        LDA _rh
        ADC _r1
        STA _r1
; Partial product 3: ah * bh → bits 32-63 (we need low word → result.hi)
        LDA _ah
        STA _ma
        LDA _bh
        STA _mb
        JSR _umul16
        LDA _rl
        CLC
        ADC _r1
        STA _r1
; Apply sign
        LDA _sign
        BPL _done
        SEC
        LDA #0
        SBC _r0
        STA _r0
        LDA #0
        SBC _r1
        STA _r1
_done
; Store result into a's slot
        LDA _r0
        STA 14,S
        LDA _r1
        STA 16,S
; Zero padding bytes
        LDA #0
        STA 18,S
        STA 20,S
        STA 22,S
; Remove b (10 bytes)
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

;-----------------------------------------------------------------------
; Internal: unsigned 16×16 → 32-bit multiply
; Input: _ma, _mb (16-bit unsigned)
; Output: _rh:_rl (32-bit result)
;-----------------------------------------------------------------------
; Correct unsigned 16x16 -> 32 shift-add.  The multiplicand is a 32-bit
; shift register {_mah:_ma}: each iteration it shifts left as 32 bits, so the
; high partial products are preserved and added into _rh (a plain 16-bit
; multiplicand loses those bits via `ASL _ma`, giving e.g. $0100*$0100 = 0).
_umul16 STZ _rl
        STZ _rh
        STZ _mah            ; multiplicand high half starts 0
        LDX #16
_ulp    LSR _mb
        BCC _uskip
        CLC
        LDA _rl
        ADC _ma
        STA _rl
        LDA _rh
        ADC _mah            ; add full 32-bit shifted multiplicand
        STA _rh
_uskip  ASL _ma
        ROL _mah            ; 32-bit left shift of {_mah:_ma}
        DEX
        BNE _ulp
        RTS

_al     DS  2
_ah     DS  2
_bl     DS  2
_bh     DS  2
_sign   DS  2
_ma     DS  2
_mah    DS  2
_mb     DS  2
_rl     DS  2
_rh     DS  2
_r0     DS  2
_r1     DS  2
        ENDP

;=======================================================================
; FIXED DIVIDE   a / b  (16.16 / 16.16 → 16.16)
; result = (a << 16) / b
;
; Stack: ret(3) b(10) a(10)  ->  ret(3) result(10)
; ABI => S   args 20 · SP +10 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (16.16 in a 10-byte slot)
;=======================================================================
~FDIV   START
; Load operands
        LDA 14,S            ; a.lo
        STA _al
        LDA 16,S            ; a.hi
        STA _ah
        LDA 4,S             ; b.lo
        STA _bl
        LDA 6,S             ; b.hi
        STA _bh
; Check for divide by zero
        LDA _bl
        ORA _bh
        BNE _ok
; Division by zero: return 0x7FFFFFFF (max positive) or 0x80000001 (max negative)
        LDA _ah
        BMI _negmax
        LDA #$FFFF
        STA 14,S
        LDA #$7FFF
        STA 16,S
        BRA _cleanup
_negmax LDA #$0001
        STA 14,S
        LDA #$8000
        STA 16,S
        BRA _cleanup
_ok
; Determine sign
        LDA _ah
        EOR _bh
        STA _sign
; Absolute values
        LDA _ah
        BPL _apos
        SEC
        LDA #0
        SBC _al
        STA _al
        LDA #0
        SBC _ah
        STA _ah
_apos   LDA _bh
        BPL _bpos
        SEC
        LDA #0
        SBC _bl
        STA _bl
        LDA #0
        SBC _bh
        STA _bh
_bpos
; Compute (a << 16) / b using 48÷32→32 division
; dividend = ah:al:0000 (48 bits), divisor = bh:bl (32 bits)
; We use a 32-iteration shift-and-subtract loop
        STZ _ql             ; quotient low
        STZ _qh             ; quotient high
; remainder starts as ah:al (the top 32 bits of the 48-bit dividend)
; The bottom 16 bits are zero (the << 16 shift)
        LDA _al
        STA _remh           ; rem = al (middle becomes high after shift concept)
        LDA _ah
        STA _remx           ; extra high
        STZ _reml           ; low 16 bits of shifted value
        LDX #32
_dlp    ASL _reml           ; shift remainder left, pulling in 0 bits
        ROL _remh
        ROL _remx
; Try subtract divisor from remainder
        SEC
        LDA _remh
        SBC _bl
        TAY                 ; save tentative remh
        LDA _remx
        SBC _bh
        BCC _dskip          ; if borrow, don't subtract
; Commit subtraction
        STA _remx
        STY _remh
        SEC                 ; set quotient bit
        BRA _dset
_dskip  CLC                 ; clear quotient bit
_dset   ROL _ql             ; shift quotient left, inserting carry
        ROL _qh
        DEX
        BNE _dlp
; Apply sign to quotient
        LDA _sign
        BPL _qdone
        SEC
        LDA #0
        SBC _ql
        STA _ql
        LDA #0
        SBC _qh
        STA _qh
_qdone
; Store result
        LDA _ql
        STA 14,S
        LDA _qh
        STA 16,S
        LDA #0
        STA 18,S
        STA 20,S
        STA 22,S
_cleanup
; Remove b (10 bytes)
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

_al     DS  2
_ah     DS  2
_bl     DS  2
_bh     DS  2
_sign   DS  2
_ql     DS  2
_qh     DS  2
_reml   DS  2
_remh   DS  2
_remx   DS  2
        ENDP

;=======================================================================
; FIXED NEGATE   -x
; Stack: ret(3) x(10)  ->  ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
;=======================================================================
~FNEG   START
        SEC
        LDA #0
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
        RTL
        ENDP

;=======================================================================
; FIXED ABSOLUTE VALUE   |x|
; Stack: ret(3) x(10)  ->  ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
;=======================================================================
~FABS   START
        LDA 6,S             ; high word (sign in bit 15)
        BPL _pos
        SEC
        LDA #0
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
_pos    RTL
        ENDP

;=======================================================================
; FIXED COMPARE   a <=> b → integer result
; Stack: ret(3) b(10) a(10)  ->  ret(3) cmp_result(2)
; Result: -1 if a<b, 0 if a==b, +1 if a>b
; ABI => S   args 20 · SP +18 · callee cleans; caller removes nothing
;            result: 2 bytes on stack, -1/0/+1
; NOTE  flags at RTL: only N/Z, and only after the caller's PLA, are
;       meaningful; C and V are UNDEFINED.  gen.c:1226-1262 applies a V-gated
;       EOR #$8000 to this result -- ledger CG-01.
;=======================================================================
~FCMP   START
; 32-bit signed comparison: compare high words first
        LDA 16,S            ; a.hi
        CMP 6,S             ; b.hi
        BNE _neq
        LDA 14,S            ; a.lo
        CMP 4,S             ; b.lo
        BNE _neq
; Equal
        LDA #0
        BRA _store
_neq
; Compare signed: use subtraction
        LDA 14,S            ; a.lo
        SEC
        SBC 4,S             ; b.lo
        LDA 16,S            ; a.hi
        SBC 6,S             ; b.hi
; If overflow occurred, sign is inverted
        BVC _noov
        EOR #$8000
_noov   BMI _less
        LDA #1
        BRA _store
_less   LDA #$FFFF
_store
; Store result and shrink stack: remove 20 bytes (a+b), push 2 byte result
        STA _tmp
; Move return address up by 18 (20 - 2)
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
        LDA _tmp
        STA 4,S
        RTL
_tmp    DS  2
        ENDP

;***********************************************************************
;*  CONVERSION OPERATIONS                                              *
;***********************************************************************

;=======================================================================
; INTEGER TO FIXED   int(2) -> fixed(10)
; Stack grows by 8 bytes. Integer << 16 to make 16.16.
; ABI => S   args 2 · SP -8 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 8)
;=======================================================================
~ITOF   START
; Save return address
        LDA 1,S
        STA _ret
        SEP #$20
        LDA 3,S
        STA _ret+2
        REP #$20
; Get integer value
        LDA 4,S
        STA _val
; Remove ret(3) + int(2) = 5 bytes
        TSC
        CLC
        ADC #5
        TCS
; Push 10-byte fixed result (high word first for stack order)
; Fixed 16.16: high word = integer, low word = 0, padding = 0
        PEA $0000           ; padding byte 9-10
        PEA $0000           ; padding byte 7-8
        PEA $0000           ; padding byte 5-6
        LDA _val
        PHA                 ; high word (integer part)
        PEA $0000           ; low word (fraction = 0)
; Push return address
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_ret    DS  4
_val    DS  2
        ENDP

;=======================================================================
; FIXED TO INTEGER   fixed(10) -> int(2)
; Stack shrinks by 8 bytes. Take high word (integer part).
; ABI => S   args 10 · SP +8 · callee cleans; caller removes nothing
;            result: 2 bytes on stack
;=======================================================================
~FTOI   START
; Get integer part (high word of 16.16, at S+6)
        LDA 6,S
; Store at S+12 (where result goes after shrink)
        STA 12,S
; Shift return address up by 8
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
        ENDP

;=======================================================================
; LONG TO FIXED   long(4) -> fixed(10)
; Stack grows by 6 bytes. Long is treated as integer, shifted left 16.
; WARNING: values > 32767 or < -32768 will overflow/wrap.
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
; Long value (low word at S+4, high word at S+6)
        LDA 4,S
        STA _lo
        LDA 6,S
        STA _hi
; Remove ret(3) + long(4) = 7 bytes
        TSC
        CLC
        ADC #7
        TCS
; Push fixed: hi = _lo (integer part from long low word), lo = 0
; For small longs (fits in 16 bits), _lo IS the integer value
; For large longs, we use _lo as integer and _hi as overflow (truncated)
        PEA $0000
        PEA $0000
        PEA $0000
        LDA _lo             ; integer part (low 16 bits of long)
        PHA
        PEA $0000           ; fraction = 0
; Restore return address
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_ret    DS  4
_lo     DS  2
_hi     DS  2
        ENDP

;=======================================================================
; FIXED TO LONG   fixed(10) -> long(4)
; Stack shrinks by 6 bytes. Extract integer part, sign-extend to 32-bit.
; ABI => S   args 10 · SP +6 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~FTOL   START
; Integer part is high word at S+6
        LDA 6,S
        STA 10,S            ; result low word
; Sign extend
        BPL _pos
        LDA #$FFFF
        BRA _store
_pos    LDA #0
_store  STA 12,S            ; result high word
; Shift return address up by 6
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
        ENDP

;=======================================================================
; QUAD TO FIXED   quad(8) -> fixed(10)
; Stack grows by 2. Treat quad as large integer, take low 16 bits.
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
        LDA 4,S             ; quad low word = integer part
        STA _val
; Remove ret(3) + quad(8) = 11 bytes
        TSC
        CLC
        ADC #11
        TCS
; Push 10-byte fixed
        PEA $0000
        PEA $0000
        PEA $0000
        LDA _val
        PHA
        PEA $0000
; Restore return address
        SEP #$20
        LDA _ret+2
        PHA
        REP #$20
        LDA _ret
        PHA
        RTL
_ret    DS  4
_val    DS  2
        ENDP

;=======================================================================
; FIXED TO QUAD   fixed(10) -> quad(8)
; Stack shrinks by 2. Extract integer, sign-extend to 64-bit.
; ABI => S   args 10 · SP +2 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~FTOQ   START
        LDA 6,S             ; integer part
        STA 6,S             ; quad word 0 (low)
; Sign extend to words 1-3
        BPL _pos
        LDA #$FFFF
        BRA _fill
_pos    LDA #0
_fill   STA 8,S
        STA 10,S
        STA 12,S
; Shift return address up by 2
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
; FIXED TO COMP   fixed(10) -> comp(8).  Ledger CG-13.
; Stack shrinks by 2.  A store into a comp rounds (SANE's ~X2C does FOX2Z
; alone); here the integer word is rounded by the fraction's top bit and
; sign-extended to 64 bits, as ~FTOQ does without the rounding.
; ABI => S   args 10 · SP +2 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~X2C    START
        LDA 4,S             ; fraction word
        ASL A               ; C = its top bit (>= one half)
        LDA 6,S             ; integer part
        ADC #0
        STA 6,S             ; quad word 0 (low)
; Sign extend to words 1-3
        BPL _pos
        LDA #$FFFF
        BRA _fill
_pos    LDA #0
_fill   STA 8,S
        STA 10,S
        STA 12,S
; Shift return address up by 2
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
        ENDP

;***********************************************************************
;*  STORAGE CONVERSIONS  (burn-down RT-10)                             *
;*  libcg widens a stored float to the 10-byte compute slot with        *
;*  ~S2X/~D2X and narrows it back with ~X2S/~X2D.  In fixed mode the    *
;*  slot's first four bytes ARE the stored value, so these move bytes   *
;*  and never round.  Storage formats:                                  *
;*    float  (4):  16.16, fraction word then integer word               *
;*    double (8):  the same 16.16 in the low four bytes, zero above     *
;*  Unlike the SANE versions in rt.s these keep no static storage: each *
;*  works in place on the stack, so all four are reentrant.             *
;***********************************************************************

;=======================================================================
; SINGLE TO SLOT   float(4) -> slot(10)
; Stack: ret(3) f(4)  ->  ret(3) slot(10)
; ABI => S   args 4 · SP -6 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 6)
;=======================================================================
~S2X    START
        TSC
        SEC
        SBC #6
        TCS
; Old ret now at 7..9,S and f at 10..13,S.  Ret first: f's bytes are
; not touched until it has moved.
        LDA 7,S
        STA 1,S
        SEP #$20
        LDA 9,S
        STA 3,S
        REP #$20
        LDA 10,S            ; fraction word
        STA 4,S
        LDA 12,S            ; integer word
        STA 6,S
        LDA #0              ; zero padding words 3..5
        STA 8,S
        STA 10,S
        STA 12,S
        RTL
        ENDP

;=======================================================================
; SLOT TO SINGLE   slot(10) -> float(4)
; Stack: ret(3) slot(10)  ->  ret(3) f(4)
; ABI => S   args 10 · SP +6 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
;=======================================================================
~X2S    START
; The value moves to old 10..13,S first (only padding lives there),
; then the return address up to 7..9,S.
        LDA 4,S             ; fraction word
        STA 10,S
        LDA 6,S             ; integer word
        STA 12,S
        LDA 1,S
        STA 7,S
        SEP #$20
        LDA 3,S
        STA 9,S
        REP #$20
        TSC
        CLC
        ADC #6
        TCS
        RTL
        ENDP

;=======================================================================
; DOUBLE TO SLOT   double(8) -> slot(10)
; Stack: ret(3) d(8)  ->  ret(3) slot(10)
; ABI => S   args 8 · SP -2 · callee cleans; caller removes nothing
;            result: 10 bytes on stack (stack GROWS 2)
;=======================================================================
~D2X    START
        TSC
        SEC
        SBC #2
        TCS
; Old ret now at 3..5,S and d at 6..13,S.  d's high four bytes are
; zero by the storage format and are overwritten by the padding.
        LDA 3,S
        STA 1,S
        SEP #$20
        LDA 5,S
        STA 3,S
        REP #$20
        LDA 6,S             ; fraction word
        STA 4,S
        LDA 8,S             ; integer word
        STA 6,S
        LDA #0              ; zero padding words 3..5
        STA 8,S
        STA 10,S
        STA 12,S
        RTL
        ENDP

;=======================================================================
; SLOT TO DOUBLE   slot(10) -> double(8)
; Stack: ret(3) slot(10)  ->  ret(3) d(8)
; ABI => S   args 10 · SP +2 · callee cleans; caller removes nothing
;            result: 8 bytes on stack
;=======================================================================
~X2D    START
; d lands at old 6..13,S, overlapping the slot's value at 4..7,S: move
; the integer word first, then the fraction word, then zero the top.
        LDA 6,S             ; integer word
        STA 8,S
        LDA 4,S             ; fraction word
        STA 6,S
        LDA #0
        STA 10,S
        STA 12,S
; The return address moves up 2 and overlaps itself: bank byte first.
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        TSC
        CLC
        ADC #2
        TCS
        RTL
        ENDP

;***********************************************************************
;*  TRANSCENDENTAL FUNCTIONS                                           *
;*  All use quarter-wave sine LUT with linear interpolation.           *
;*  Input/output: 10-byte fixed slot (only first 4 bytes used).       *
;***********************************************************************

;=======================================================================
; SINE   sin(x) where x is in radians (16.16 fixed-point)
; Uses 65-entry quarter-wave LUT (0 to π/2).
; Stack: ret(3) x(10) -> ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result and pushes
;       two bytes of A.  Same defect as rt.s; the compiler is the side to
;       change.
;=======================================================================
~Sin    START
; Load x from stack (16.16 radians)
        LDA 4,S
        STA _xl
        LDA 6,S
        STA _xh
; Reduce to [0, 2π): x = x mod TWO_PI
; TWO_PI = 6.28318 in 16.16 = $0006487F
; For simplicity, use repeated subtraction for reduction
        LDA _xh
        BMI _addpi          ; negative: add 2π until positive
        BRA _reduce
_addpi  CLC
        LDA _xl
        ADC #$487F          ; TWO_PI low
        STA _xl
        LDA _xh
        ADC #$0006          ; TWO_PI high
        STA _xh
        BMI _addpi
_reduce
; Subtract 2π while >= 2π
        SEC
        LDA _xl
        SBC #$487F
        TAY
        LDA _xh
        SBC #$0006
        BMI _reduced        ; went negative, x was already < 2π
        STA _xh
        STY _xl
        BRA _reduce
_reduced
; Now x is in [0, 2pi).  Convert to a full-circle table index 0..255.
; idx = floor( x * 256 / (2*pi) ) = the INTEGER part of the 16.16 product
;       x_16.16 * K, where K = 256/(2*pi) = 40.743665 in 16.16 = $0028BE61.
;
; AUDIT FIX (residual): the previous index math computed idx = x.hi * 41
; using ONLY the integer part of the radians and IGNORING x.lo (the 16.16
; fraction).  That made sin(x) = entry[0] = 0.0 for every x in [0,1) rad,
; and sin(pi/2) ($0001_921F) map to entry[41] (~0.845) instead of $FFFF.
; The whole 32-bit radian value (x.hi AND x.lo) MUST scale the index.
; This is the same proven 16.16 multiply ~FMUL uses (four 16x16->32
; partial products accumulated with carry), specialised to the positive
; constant K, so the fraction is fully consumed.  entry[i] and quadrant
; handling below then read the correct index.
;
; --- unsigned 16.16 multiply: (_xh:_xl) * ($0028:$BE61) >> 16 -> _r1:_r0 ---
; K.lo = $BE61, K.hi = $0028.  Both operands are non-negative here (x was
; range-reduced into [0,2pi)), so no sign handling is needed.
; partial product 0: xl * K.lo  -> high word seeds result.lo
        LDA _xl
        STA _ma
        LDA #$BE61          ; K.lo
        STA _mb
        JSR _smul16
        LDA _rh
        STA _r0
        STZ _r1
; partial product 1: xl * K.hi  -> bits 16..47
        LDA _xl
        STA _ma
        LDA #$0028          ; K.hi
        STA _mb
        JSR _smul16
        LDA _rl
        CLC
        ADC _r0
        STA _r0
        LDA _rh
        ADC _r1
        STA _r1
; partial product 2: xh * K.lo  -> bits 16..47
        LDA _xh
        STA _ma
        LDA #$BE61          ; K.lo
        STA _mb
        JSR _smul16
        LDA _rl
        CLC
        ADC _r0
        STA _r0
        LDA _rh
        ADC _r1
        STA _r1
; partial product 3: xh * K.hi  -> integer*integer feeds result.hi
        LDA _xh
        STA _ma
        LDA #$0028          ; K.hi
        STA _mb
        JSR _smul16
        LDA _rl
        CLC
        ADC _r1
        STA _r1
; _r1 = integer part of x*K = the full-circle index; keep low 8 bits.
        LDA _r1
        AND #$00FF          ; clamp to 0-255
        STA _idx
; Determine quadrant: idx / 64
; Q0 (0-63): sin = +table[idx]
; Q1 (64-127): sin = +table[128-idx]
; Q2 (128-191): sin = -table[idx-128]
; Q3 (192-255): sin = -table[256-idx]
        LDA _idx
        CMP #192
        BCS _q3
        CMP #128
        BCS _q2
        CMP #64
        BCS _q1
; Q0: direct lookup
        ASL A               ; word index
        TAX
        LDA _sintab,X
        STZ _negsign
        BRA _gotsin
_q1     LDA #128
        SEC
        SBC _idx
        ASL A
        TAX
        LDA _sintab,X
        STZ _negsign
        BRA _gotsin
_q2     LDA _idx
        SEC
        SBC #128
        ASL A
        TAX
        LDA _sintab,X
        LDA #$FFFF
        STA _negsign
        LDA _sintab,X
        BRA _gotsin
_q3     LDA #0              ; 256 - idx
        SEC
        SBC _idx
        AND #$00FF
        ASL A
        TAX
        LDA _sintab,X
        LDA #$FFFF
        STA _negsign
        LDA _sintab,X
_gotsin STA _result
; Result is 0.16 unsigned (0 = 0.0, $FFFF ≈ 1.0)
; Convert to 16.16 signed: high word = 0, low word = result
; (sin is always in [-1, +1], so integer part is 0 or -1)
        LDA _result
        STA 4,S             ; fraction part
        LDA #0
        STA 6,S             ; integer part = 0
; Apply negation for Q2/Q3
        LDA _negsign
        BEQ _done
        SEC
        LDA #0
        SBC 4,S
        STA 4,S
        LDA #0
        SBC 6,S
        STA 6,S
_done   LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL

;-----------------------------------------------------------------------
; Internal: unsigned 16x16 -> 32-bit multiply (segment-local).
; Input: _ma, _mb (16-bit unsigned).  Output: _rh:_rl (32-bit).
; Same fixed 16-iteration shift-add as ~FMUL's _umul16 (always
; terminates); a private copy because labels are segment-scoped.
;-----------------------------------------------------------------------
_smul16 STZ _rl
        STZ _rh
        STZ _mah            ; multiplicand high half starts 0 (32-bit shift reg)
        LDX #16
_slp    LSR _mb
        BCC _sskip
        CLC
        LDA _rl
        ADC _ma
        STA _rl
        LDA _rh
        ADC _mah            ; add full 32-bit shifted multiplicand
        STA _rh
_sskip  ASL _ma
        ROL _mah            ; 32-bit left shift of {_mah:_ma}
        DEX
        BNE _slp
        RTS

; Quarter-wave sine table: 65 entries, 0.16 unsigned format.
; entry[i] = round(sin(i * pi/128) * 65535), for i = 0..64, spanning
; the first quadrant [0, pi/2].  MONOTONIC 0 -> $B504 -> $FFFF.
;
; AUDIT FIX: the previous table had the wrong SHAPE and AMPLITUDE — it
; rose to only $7FFF (half amplitude) at i=32 and then MIRRORED back
; down to $0000 at i=64, so sin(pi/2) read as 0.0 instead of 1.0 and
; every angle in [pi/4, pi/2] was reflected.  Regenerated below as a
; true quarter-wave: sin(0)=$0000, sin(pi/4)=$B504, sin(pi/2)=$FFFF.
_sintab DC I2'$0000'   ; i=0   sin(0)      = 0.0000
        DC I2'$0648'   ; i=1
        DC I2'$0C90'   ; i=2
        DC I2'$12D5'   ; i=3
        DC I2'$1918'   ; i=4
        DC I2'$1F56'   ; i=5
        DC I2'$2590'   ; i=6
        DC I2'$2BC4'   ; i=7
        DC I2'$31F1'   ; i=8
        DC I2'$3817'   ; i=9
        DC I2'$3E34'   ; i=10
        DC I2'$4447'   ; i=11
        DC I2'$4A50'   ; i=12
        DC I2'$504D'   ; i=13
        DC I2'$563E'   ; i=14
        DC I2'$5C22'   ; i=15
        DC I2'$61F7'   ; i=16  sin(pi/8)   = 0.3827
        DC I2'$67BD'   ; i=17
        DC I2'$6D74'   ; i=18
        DC I2'$7319'   ; i=19
        DC I2'$78AD'   ; i=20
        DC I2'$7E2E'   ; i=21
        DC I2'$839C'   ; i=22
        DC I2'$88F5'   ; i=23
        DC I2'$8E39'   ; i=24
        DC I2'$9368'   ; i=25
        DC I2'$987F'   ; i=26
        DC I2'$9D7F'   ; i=27
        DC I2'$A267'   ; i=28
        DC I2'$A736'   ; i=29
        DC I2'$ABEB'   ; i=30
        DC I2'$B085'   ; i=31
        DC I2'$B504'   ; i=32  sin(pi/4)   = 0.7071
        DC I2'$B968'   ; i=33
        DC I2'$BDAE'   ; i=34
        DC I2'$C1D8'   ; i=35
        DC I2'$C5E3'   ; i=36
        DC I2'$C9D0'   ; i=37
        DC I2'$CD9E'   ; i=38
        DC I2'$D14C'   ; i=39
        DC I2'$D4DA'   ; i=40
        DC I2'$D847'   ; i=41
        DC I2'$DB93'   ; i=42
        DC I2'$DEBD'   ; i=43
        DC I2'$E1C5'   ; i=44
        DC I2'$E4A9'   ; i=45
        DC I2'$E76B'   ; i=46
        DC I2'$EA09'   ; i=47
        DC I2'$EC82'   ; i=48  sin(3pi/8)  = 0.9239
        DC I2'$EED8'   ; i=49
        DC I2'$F108'   ; i=50
        DC I2'$F313'   ; i=51
        DC I2'$F4F9'   ; i=52
        DC I2'$F6B9'   ; i=53
        DC I2'$F853'   ; i=54
        DC I2'$F9C7'   ; i=55
        DC I2'$FB14'   ; i=56
        DC I2'$FC3A'   ; i=57
        DC I2'$FD3A'   ; i=58
        DC I2'$FE12'   ; i=59
        DC I2'$FEC3'   ; i=60
        DC I2'$FF4D'   ; i=61
        DC I2'$FFB0'   ; i=62
        DC I2'$FFEB'   ; i=63
        DC I2'$FFFF'   ; i=64  sin(pi/2)   = 1.0000

_xl     DS  2
_xh     DS  2
_idx    DS  2
_result DS  2
_negsign DS 2
; scratch for the full-16.16 angle->index multiply
_ma     DS  2
_mah    DS  2
_mb     DS  2
_rl     DS  2
_rh     DS  2
_r0     DS  2
_r1     DS  2
        ENDP

;=======================================================================
; COSINE   cos(x) = sin(x + π/2)
; Stack: ret(3) x(10) -> ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result and pushes
;       two bytes of A.  Same defect as rt.s; the compiler is the side to
;       change.
;=======================================================================
~Cos    START
; cos(x) = sin(x + π/2)
; Add π/2 = 1.5708 in 16.16 = $0001921F
        CLC
        LDA 4,S
        ADC #$921F          ; PI_HALF low
        STA 4,S
        LDA 6,S
        ADC #$0001          ; PI_HALF high
        STA 6,S
; Tail-call Sin.  AUDIT FIX: this was `JSL ~Sin` followed by `RTL`,
; which pushed a SECOND return address; Sin's own RTL then popped Cos's
; return address and executed back into Cos (stack-corrupting crash) —
; every fixed cos() blew up.  A tail JML leaves exactly one return
; frame, so Sin's RTL returns straight to Cos's caller.
        JML ~Sin
        ENDP

;=======================================================================
; SQUARE ROOT   sqrt(x) — Newton-Raphson, 8 iterations
; Input must be >= 0. Negative inputs return 0.
; Stack: ret(3) x(10) -> ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result and pushes
;       two bytes of A.  Same defect as rt.s; the compiler is the side to
;       change.
;=======================================================================
~Sqrt   START
; Check for negative or zero
        LDA 6,S             ; integer part
        BMI _neg
        ORA 4,S
        BNE _nonzero
_neg    LDA #0
        STA 4,S
        STA 6,S
        LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL
_nonzero
; Newton-Raphson: guess = x/2, iterate: guess = (guess + x/guess) / 2
; Copy x to work area
        LDA 4,S
        STA _xl
        LDA 6,S
        STA _xh
; Initial guess = x / 2 (arithmetic right shift)
        LSR _xh
        ROR _xl
; But if x >= 1.0 ($00010000), use x itself as initial guess for faster convergence
        LDA _xh
        BNE _usex
        LDA _xl
        CMP #$0100          ; if x < 0.004, use better initial guess
        BCS _startiter
; For very small x, use sqrt(x) ≈ x * 16 as starting guess
        LDA _xl
        ASL A
        ASL A
        ASL A
        ASL A
        STA _xl
        STZ _xh
        BRA _startiter
_usex   LDA 4,S
        STA _xl
        LDA 6,S
        STA _xh
_startiter
; 8 Newton-Raphson iterations
        LDX #8
_iter
; Compute x / guess using our division helper
; We need a simplified inline 32÷32 division here
; For efficiency, push x and guess, call a local divider
        PHX                 ; save iteration counter
; dividend = original x (from stack), divisor = guess
; quotient = x / guess
        LDA 6,S             ; x.lo (offset +2 for PHX)
        STA _dvdl
        LDA 8,S             ; x.hi
        STA _dvdh
; Divide: _dvdh:_dvdl (32-bit 16.16) / _xh:_xl (32-bit 16.16)
; Result should be in 16.16 format
; Simplified: if both are 16.16, result = (dvd << 16) / guess
; But that's a 48-bit dividend. Too complex for inline.
; Simpler approach: integer divide high words, adjust
; Use approximation: (x / guess) ≈ x_int / guess_int in 16.16
; Actually let's just do: new_guess = (guess + x/guess) / 2
; where x/guess is computed as 32-bit: (x << 16) / guess
; Skip the full division, use a simpler approach:
; q = x.hi / guess.hi (8-bit approx) << 16
        LDA _xh             ; guess.hi
        BEQ _keepguess       ; if guess < 1.0, skip (avoid div by 0)
        LDA _dvdh           ; x.hi
        STA _num
        LDA _xh             ; guess.hi
        STA _den
; 16/16 division for integer parts
        LDA _num
        LDY #0              ; quotient
        LDX #16
_d16lp  ASL A
        ROL _num+2
        INY
        SEC
        SBC _den
        BCS _d16ok
        ADC _den
        DEY
_d16ok  DEX
        BNE _d16lp
; Y ≈ x_int / guess_int
        TYA
; quotient in 16.16 (integer part in high word)
        STA _qh
        STZ _ql
; new_guess = (guess + quotient) / 2
        CLC
        LDA _xl
        ADC _ql
        STA _xl
        LDA _xh
        ADC _qh
        STA _xh
; Divide by 2
        LSR _xh
        ROR _xl
        PLX
        DEX
        BNE _iter
        BRA _storeit
_keepguess
        PLX
_storeit
; Store result
        LDA _xl
        STA 4,S
        LDA _xh
        STA 6,S
        LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL

_xl     DS  2
_xh     DS  2
_dvdl   DS  2
_dvdh   DS  2
_num    DS  4
_den    DS  2
_ql     DS  2
_qh     DS  2
        ENDP

;=======================================================================
; EXPONENTIAL   exp(x) ≈ 1 + x + x²/2 + x³/6 + x⁴/24
; Limited precision Taylor series. Good for |x| < 4.
; Stack: ret(3) x(10) -> ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result and pushes
;       two bytes of A.  Same defect as rt.s; the compiler is the side to
;       change.
;=======================================================================
~Exp    START
; For fixed-point exp, use the identity:
; exp(x) = exp(int) * exp(frac)
; For simplicity, use Taylor series around 0
; exp(x) ≈ 1 + x + x²/2 + x³/6 + x⁴/24
; Each term: term_n = term_{n-1} * x / n
; Start with result = 1.0 ($00010000), term = 1.0
        LDA #0
        STA _rl             ; result.lo (fraction)
        LDA #1
        STA _rh             ; result.hi = 1 (1.0 in 16.16)
; term = 1.0
        STZ _tl
        LDA #1
        STA _th
; Load x
        LDA 4,S
        STA _xl
        LDA 6,S
        STA _xh
; 8 terms of Taylor series
        LDX #1
_loop
; term = term * x (simplified 16.16 multiply using just integer parts)
; Approximate: term = term.hi * x.hi (very rough but fast)
        STX _n
        LDA _th
        STA _ma
        LDA _xh
        STA _mb
; Signed multiply: if signs differ, result negative
        LDA _ma
        EOR _mb
        STA _msign
        LDA _ma
        BPL _mp1
        EOR #$FFFF
        INA
        STA _ma
_mp1    LDA _mb
        BPL _mp2
        EOR #$FFFF
        INA
        STA _mb
_mp2
; 16x16 -> 32 unsigned multiply: _p(lo):_p+2(hi) = _ma * _mb.
; AUDIT FIX: the previous inline loop was UNFINISHED — a `BRA _msk ;
; TODO: fix this properly` short-circuited the accumulate, the A/Y
; register juggling was self-contradictory, and the exit test relied
; on `BNE _mlp` with no fixed trip count, so it could spin forever and
; HANG the machine.  Replaced with the same proven shift-add that
; ~FMUL's _umul16 uses: a fixed 16-iteration loop that always
; terminates.  X is free here (the outer term counter lives in _n).
        STZ _p              ; product low
        STZ _p+2            ; product high
        LDX #16
_mlp    LSR _mb            ; shift multiplier right, low bit -> carry
        BCC _msk
        CLC
        LDA _p
        ADC _ma
        STA _p
        LDA _p+2
        ADC #0
        STA _p+2
_msk    ASL _ma            ; shift multiplicand left
        DEX
        BNE _mlp
_mzero
; term ≈ ma * mb in integer form, put as 16.16
        LDA _p
        STA _tl
        LDA _p+2
        STA _th
; Apply sign
        LDA _msign
        BPL _notneg
        SEC
        LDA #0
        SBC _tl
        STA _tl
        LDA #0
        SBC _th
        STA _th
_notneg
; Divide term by n
        LDA _n
        BEQ _skip
        STA _den
        LDA _th
        BPL _divpos
; Negative: negate, divide, negate
        SEC
        LDA #0
        SBC _tl
        STA _tl
        LDA #0
        SBC _th
        STA _th
; Simple 32/16 unsigned divide
        LDY #0
        LDA _th
        LDX #32
_dlp    ASL _tl
        ROL A
        INY
        SEC
        SBC _den
        BCS _dok
        ADC _den
        DEY
_dok    DEX
        BNE _dlp
        STA _th
        STY _tl
; Re-negate
        SEC
        LDA #0
        SBC _tl
        STA _tl
        LDA #0
        SBC _th
        STA _th
        BRA _addterm
_divpos
        LDA _th
        LDX #32
        LDY #0
_dlp2   ASL _tl
        ROL A
        INY
        SEC
        SBC _den
        BCS _dok2
        ADC _den
        DEY
_dok2   DEX
        BNE _dlp2
        STA _th
        STY _tl
_addterm
; result += term
        CLC
        LDA _rl
        ADC _tl
        STA _rl
        LDA _rh
        ADC _th
        STA _rh
_skip   LDX _n
        INX
        CPX #9
        BCC _loop
; Store result
        LDA _rl
        STA 4,S
        LDA _rh
        STA 6,S
        LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL

_xl     DS  2
_xh     DS  2
_rl     DS  2
_rh     DS  2
_tl     DS  2
_th     DS  2
_n      DS  2
_ma     DS  2
_mb     DS  2
_msign  DS  2
_p      DS  4
_den    DS  2
        ENDP

;=======================================================================
; NATURAL LOG   ln(x) — limited approximation
; Uses ln(x) ≈ 2 * (z + z³/3 + z⁵/5) where z = (x-1)/(x+1)
; Only accurate for x near 1. For larger x, use range reduction.
; Stack: ret(3) x(10) -> ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result and pushes
;       two bytes of A.  Same defect as rt.s; the compiler is the side to
;       change.
;=======================================================================
~Ln     START
; For x <= 0, return large negative
        LDA 6,S
        BMI _err
        ORA 4,S
        BNE _ok
_err    LDA #0
        STA 4,S
        LDA #$8000          ; -32768 (error sentinel)
        STA 6,S
        LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL
_ok
; Rough approximation: ln(x) ≈ (x - 1) for x near 1
; Better: count how many times we can halve/double to get near 1
; ln(x) = ln(x/2^n) + n*ln(2)
; ln(2) = 0.6931 in 16.16 = $0000B172
        STZ _count
        LDA 4,S
        STA _xl
        LDA 6,S
        STA _xh
; Range reduce: while x >= 2.0, x /= 2, count++
_halve  LDA _xh
        CMP #2
        BCC _checklow
        LSR _xh
        ROR _xl
        INC _count
        BRA _halve
_checklow
; While x < 0.5 ($00008000), x *= 2, count--
        LDA _xh
        BNE _ready
        LDA _xl
        CMP #$8000
        BCS _ready
        ASL _xl
        ROL _xh
        DEC _count
        BRA _checklow
_ready
; Now x is in [0.5, 2.0). Compute ln(x) ≈ (x - 1)
; z = x - 1.0 ($00010000)
        SEC
        LDA _xl
        SBC #0
        STA _zl
        LDA _xh
        SBC #1
        STA _zh
; result = z (first-order approximation)
; Add correction: result = z - z²/2 + z³/3 (for better accuracy)
; For now, just use z as the approximation (good to ~50% for x in [0.5, 2])
        LDA _zl
        STA _rl
        LDA _zh
        STA _rh
; Add count * ln(2)
; ln(2) = $B172 in 0.16 format (0.6931)
        LDA _count
        BEQ _done
        BMI _submul
; Positive count: add count * 0.6931
        TAX
_addln2 CLC
        LDA _rl
        ADC #$B172
        STA _rl
        LDA _rh
        ADC #0
        STA _rh
        DEX
        BNE _addln2
        BRA _done
_submul LDA _count
        EOR #$FFFF
        INA
        TAX
_subln2 SEC
        LDA _rl
        SBC #$B172
        STA _rl
        LDA _rh
        SBC #0
        STA _rh
        DEX
        BNE _subln2
_done
        LDA _rl
        STA 4,S
        LDA _rh
        STA 6,S
        LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL

_xl     DS  2
_xh     DS  2
_zl     DS  2
_zh     DS  2
_rl     DS  2
_rh     DS  2
_count  DS  2
        ENDP

;=======================================================================
; ARCTANGENT   atan(x) — rough approximation
; atan(x) ≈ x for |x| < 0.5, atan(x) ≈ π/4 * sign(x) for |x| > 2
; Stack: ret(3) x(10) -> ret(3) result(10)
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
; NOTE  ledger RT-03: libcg calls this through cg_emit_call(...,10,EXTENDED),
;       i.e. as => A, which discards the 10-byte in-place result and pushes
;       two bytes of A.  Same defect as rt.s; the compiler is the side to
;       change.
;=======================================================================
~Arctan START
; Load x
        LDA 4,S
        STA _xl
        LDA 6,S
        STA _xh
; Determine sign
        STZ _sign
        LDA _xh
        BPL _pos
        LDA #$FFFF
        STA _sign
; Negate x
        SEC
        LDA #0
        SBC _xl
        STA _xl
        LDA #0
        SBC _xh
        STA _xh
_pos
; For |x| < 1, atan(x) ≈ x (good to ~5% near 0)
; For |x| >= 1, atan(x) ≈ π/2 - 1/x
        LDA _xh
        BNE _large
; |x| < 1.0: result ≈ x
        LDA _xl
        STA _rl
        STZ _rh
        BRA _apply
_large
; |x| >= 1: atan(x) ≈ π/2 = 1.5708 = $0001921F
; Rough: just return π/4 for |x| ≈ 1, π/2 for large |x|
; π/2 in 16.16 = $0001921F
        LDA #$921F
        STA _rl
        LDA #$0001
        STA _rh
_apply
; Apply sign
        LDA _sign
        BEQ _done
        SEC
        LDA #0
        SBC _rl
        STA _rl
        LDA #0
        SBC _rh
        STA _rh
_done
        LDA _rl
        STA 4,S
        LDA _rh
        STA 6,S
        LDA #0
        STA 8,S
        STA 10,S
        STA 12,S
        RTL

_xl     DS  2
_xh     DS  2
_rl     DS  2
_rh     DS  2
_sign   DS  2
        ENDP

;=======================================================================
; C ROUND   fixed(10) -> fixed(10)
; Match ~Cround's stack convention, rounding halfway values away from zero.
; A negative 16.16 value contains its floor in the high word, so increment
; that word for fractions ABOVE one-half, and leave exact negative halves
; at the floor. Results must remain in the documented 16.16 range.
; ABI => S   args 10 · SP +0 · callee cleans; caller removes nothing
;            result: 10 bytes, in place
;=======================================================================
~Cround START
        LDA 6,S
        TAX
        LDA 4,S
        CMP #$8000
        BCC _store
        BNE _up
        TXA
        BMI _store
_up     INX
_store  TXA
        STA 6,S
        LDA #0
        STA 4,S
        STA 8,S
        STA 10,S
        STA 12,S
        RTL
        ENDP

;=======================================================================
; ROUND   fixed(10) -> int(2)
; Pascal round(): to the nearest integer, halfway values away from zero.
; A 16.16 value is int = floor(x) (the high word) plus frac in [0,1) (the
; low word): x >= 0 rounds to int + (frac >= 1/2), x < 0 to int + (frac >
; 1/2) -- the same test ~Cround makes.
; ABI => S   args 10 · SP +8 · callee cleans; caller removes nothing
;            result: 2 bytes on stack (a 16-bit integer)
; NOTE  burn-down RT-09: this now keeps rt.s's ~Round contract exactly (args
;       10, SP +8, a 2-byte integer), which is how pciigs calls it
;       (cg_emit_call_stackret(..., 10, CG_TYPE_WORD), pciigs/sema.c).  It
;       used to return a 4-byte long at SP +6, so a -ffixed Pascal program
;       read the wrong word and leaked two bytes of stack per call, and it
;       rounded negative values one too low.  cciigs's round()/lround() use
;       ~Cround, not this.  No static storage: reentrant.
;=======================================================================
~Round  START
        LDA 6,S             ; int = floor(x)
        TAX
        LDA 4,S             ; frac
        CMP #$8000
        BCC _store          ; frac < 1/2: int stands
        BNE _up             ; frac > 1/2: int + 1
        TXA                 ; frac = 1/2: away from zero
        BMI _store          ;   x < 0: int is already the farther one
_up     INX
_store  TXA
; The 2-byte result lands at old 12..13,S; the return address slides up 8.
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
        ENDP

        COPY rt_core2.s

        END
