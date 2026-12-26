; ============================================================================
; setjmp.s — setjmp/longjmp for non-local goto
; ============================================================================
; Required for signal handling (longjmp out of signal handler) and
; error recovery (C setjmp/longjmp pattern).
;
; jmp_buf layout (16 bytes):
;   +0: A register (2)
;   +2: X register (2)
;   +4: Y register (2)
;   +6: S (stack pointer) (2)
;   +8: D (direct page) (2)
;  +10: B (data bank) (1)
;  +11: K (program bank) (1)
;  +12: PC (return address) (2)
;  +14: P (processor status) (1)
;  +15: reserved (1)
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

; ============================================================================
; _setjmp — Save execution context
; Input: A = pointer to jmp_buf (16 bytes)
; Output: A = 0 (direct return) or nonzero (longjmp return)
; ============================================================================
_setjmp START
        ENTRY

        STA _jb                 ; save jmp_buf pointer
        TAX

; Save registers
        LDA #0
        STA 0,X                 ; A = 0 (setjmp return value)
        TXA
        STA 2,X                 ; save X (it's our jmp_buf ptr, but save for symmetry)
        TYA
        STA 4,X                 ; Y
        TSC
        STA 6,X                 ; S (stack pointer)
        TDC
        STA 8,X                 ; D (direct page)

        SEP #$20
        PHB
        PLA
        STA 10,X                ; B (data bank)
        PHK
        PLA
        STA 11,X                ; K (program bank)
        REP #$20

; Save return address (on stack: our caller's address)
; RTL return address is at [S+1..S+3] (3 bytes: lo, hi, bank)
; We need the 16-bit PC portion
        LDA 1,S                 ; return address low word
        STA 12,X

        SEP #$20
        PHP
        PLA
        STA 14,X                ; P (processor status)
        REP #$20

; Return 0 (normal setjmp return)
        LDA #0
        RTL

_jb     DS 2
        ENDP

; ============================================================================
; _longjmp — Restore execution context
; Input: A = pointer to jmp_buf, X = return value (passed to setjmp caller)
; ============================================================================
_longjmp START
        ENTRY

        STA _jb
        STX _retval
        TAY                     ; Y = jmp_buf pointer

; Ensure return value is nonzero (longjmp(buf, 0) returns 1)
        LDA _retval
        BNE _ok
        LDA #1
        STA _retval
_ok

; Restore stack pointer first
        LDA 6,Y                ; S
        TCS

; Restore direct page
        LDA 8,Y                ; D
        TCD

; Restore data bank
        SEP #$20
        LDA 10,Y               ; B
        PHA
        PLB
        REP #$20

; Patch return address on stack so RTL returns to setjmp's caller
        LDA 12,Y               ; PC
        STA 1,S                 ; overwrite return address

; Restore processor status
        SEP #$20
        LDA 14,Y               ; P
        PHA
        PLP
        REP #$20

; Return the longjmp value (setjmp caller sees this)
        LDA _retval
        RTL

_jb     DS 2
_retval DS 2
        ENDP

        END
