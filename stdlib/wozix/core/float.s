; ============================================================================
; float.s — Single-precision float via A2GSPU FPU offload
; ============================================================================
; IEEE 754 single-precision (32-bit) float operations. When the A2GSPU card
; is present, operations are offloaded to the RP2350's hardware FPU
; (~10μs per op). Without the card, returns error (no software fallback —
; SANE is too slow for practical use and too large for the runtime).
;
; All operands and results use the parameter block at $C800.
; Operand A: bytes 0-3, Operand B: bytes 4-7, Result: bytes 0-3.
;
; Entry points are ~GF* (~GFADD, ~GFSQRT, ~GFI2F, ...), with their own ABI:
; 32-bit IEEE single operands on the stack (see FPBINOP/FPUNOP below).
; They are NOT the cciigs float runtime.  cciigs calls ~FADD and friends with
; 10-byte SANE extended slots (stdlib/runtime/rt_sane.s, ABI S args 20);
; v1/v2 named these routines ~F* as well, so linking this file with the v3
; runtime failed on duplicate symbols and linking it instead of the runtime
; would have unbalanced the stack.  Renamed 2026-12-16 (ledger ROS-2).
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under GPL-3.0
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

        IMPORT _gpu_present
        IMPORT _gpu_fp_op

GPU_PARAM   GEQU $C800
GPU_RESP    GEQU $C900

; FP subcommands
FP_ADD      GEQU $00
FP_SUB      GEQU $01
FP_MUL      GEQU $02
FP_DIV      GEQU $03
FP_SQRT     GEQU $04
FP_SIN      GEQU $05
FP_COS      GEQU $06
FP_TAN      GEQU $07
FP_ATAN2    GEQU $08
FP_EXP      GEQU $09
FP_LOG      GEQU $0A
FP_ABS      GEQU $0B
FP_CEIL     GEQU $0C
FP_FLOOR    GEQU $0D
FP_FMOD     GEQU $0E
FP_POW      GEQU $0F
FP_I2F      GEQU $10
FP_F2I      GEQU $11

; ============================================================================
; Macro: binary float op — pops two 32-bit floats from stack, pushes result
; Stack: ret(3) b_hi(2) b_lo(2) a_hi(2) a_lo(2) → result_hi(2) result_lo(2)
; ============================================================================
        MACRO
&lab    FPBINOP &sub
&lab    START
; Load operand A from stack → param block bytes 0-3
        LDA 8,S                 ; a_lo
        STA >GPU_PARAM
        LDA 10,S                ; a_hi
        STA >GPU_PARAM+2
; Load operand B from stack → param block bytes 4-7
        LDA 4,S                 ; b_lo
        STA >GPU_PARAM+4
        LDA 6,S                 ; b_hi
        STA >GPU_PARAM+6
; Execute on card
        LDA #&sub
        JSL _gpu_fp_op
        BCS _nosup
; Read result from param block
        LDA >GPU_PARAM          ; result_lo
        STA 8,S                 ; overwrite a_lo slot
        LDA >GPU_PARAM+2        ; result_hi
        STA 10,S                ; overwrite a_hi slot
; Remove b from stack (shift return address up)
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA                     ; pop 4 bytes (b)
        RTL
_nosup  LDA #0                  ; return 0.0 on no-card (not ideal, but safe)
        STA 8,S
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
        MEND

; ============================================================================
; Macro: unary float op — pops one 32-bit float, pushes result
; Stack: ret(3) a_hi(2) a_lo(2) → result_hi(2) result_lo(2)
; ============================================================================
        MACRO
&lab    FPUNOP &sub
&lab    START
        LDA 4,S                 ; a_lo
        STA >GPU_PARAM
        LDA 6,S                 ; a_hi
        STA >GPU_PARAM+2
        LDA #&sub
        JSL _gpu_fp_op
        BCS _nosup
        LDA >GPU_PARAM
        STA 4,S
        LDA >GPU_PARAM+2
        STA 6,S
        RTL
_nosup  RTL                     ; leave operand unchanged
        ENDP
        MEND

; ============================================================================
; Float arithmetic (binary)
; ============================================================================
~GFADD   FPBINOP FP_ADD
~GFSUB   FPBINOP FP_SUB
~GFMUL   FPBINOP FP_MUL
~GFDIV   FPBINOP FP_DIV
~GFMOD   FPBINOP FP_FMOD
~GFPOW   FPBINOP FP_POW
~GFATAN2 FPBINOP FP_ATAN2

; ============================================================================
; Float math (unary)
; ============================================================================
~GFSQRT  FPUNOP FP_SQRT
~GFSIN   FPUNOP FP_SIN
~GFCOS   FPUNOP FP_COS
~GFTAN   FPUNOP FP_TAN
~GFEXP   FPUNOP FP_EXP
~GFLOG   FPUNOP FP_LOG
~GFABS   FPUNOP FP_ABS
~GFCEIL  FPUNOP FP_CEIL
~GFFLOOR FPUNOP FP_FLOOR

; ============================================================================
; Conversions
; ============================================================================
; int → float: stack has int16(2), result is float32(4)
~GFI2F   START
        LDA 4,S                 ; int value
        STA >GPU_PARAM
        LDX #0                  ; sign-extend to 32-bit (STZ has no long
        CMP #$8000              ; form; v1/v2 wrote STZ >GPU_PARAM+2)
        BCC _pos
        LDX #$FFFF
_pos    TXA
        STA >GPU_PARAM+2
        LDA #FP_I2F
        JSL _gpu_fp_op
        BCS _nosup
; Widen stack slot from 2 to 4 bytes
; TODO: proper stack adjustment for widening conversion
        LDA >GPU_PARAM
        STA 4,S
        LDA >GPU_PARAM+2
        STA 6,S
        RTL
_nosup  STZ 4,S
        STZ 6,S
        RTL
        ENDP

; float → int: stack has float32(4), result is int16(2)
~GFF2I   START
        LDA 4,S
        STA >GPU_PARAM
        LDA 6,S
        STA >GPU_PARAM+2
        LDA #FP_F2I
        JSL _gpu_fp_op
        BCS _nosup
; Narrow stack slot from 4 to 2 bytes
        LDA >GPU_PARAM          ; truncated int result
        STA 6,S
; Remove 2 bytes from stack
        SEP #$20
        LDA 3,S
        STA 5,S
        REP #$20
        LDA 1,S
        STA 3,S
        PLA
        RTL
_nosup  LDA #0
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

        END
