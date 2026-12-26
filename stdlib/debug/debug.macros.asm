;-----------------------------------------------------------
; debug.macros.asm - Debugging Macros
; Part of the Rosetta Standard Library
;
; These macros provide debugging aids that can be
; conditionally compiled out for release builds.
;
; Set DEBUG equ 1 before including to enable debug code.
; Set DEBUG equ 0 (or leave undefined) for release.
;-----------------------------------------------------------

;-----------------------------------------------------------
; Configuration
;-----------------------------------------------------------

        IF &TYPE('DEBUG') = 'UNDEFINED'
DEBUG   equ 0                   ; Default: debug off
        ENDIF

;-----------------------------------------------------------
; _Break - Insert BRK instruction (software breakpoint)
;
; In debug mode, inserts BRK $00 for debugger.
; In release mode, generates no code.
;
; USAGE:
;   _Break
;-----------------------------------------------------------
        MACRO
&lab    _Break
        IF DEBUG
&lab    brk $00
        ENDIF
        MEND

;-----------------------------------------------------------
; _BreakIf - Conditional breakpoint
;
; Breaks if condition flag is set.
;
; INPUT:
;   &cond = condition (CS, CC, EQ, NE, MI, PL, VS, VC)
;
; USAGE:
;   cmp #$00
;   _BreakIf EQ          ; Break if A was zero
;-----------------------------------------------------------
        MACRO
&lab    _BreakIf &cond
        IF DEBUG
&lab    b&cond @break
        bra @skip
@break
        brk $00
@skip
        ENDIF
        MEND

;-----------------------------------------------------------
; _Assert - Assert condition is true
;
; In debug mode, breaks if condition is false.
; In release mode, generates no code.
;
; INPUT:
;   &cond = condition that should be true (CS, CC, EQ, NE, MI, PL, VS, VC)
;
; USAGE:
;   lda Counter
;   cmp #$10
;   _Assert CC           ; Assert Counter < $10
;-----------------------------------------------------------
        MACRO
&lab    _Assert &cond
        IF DEBUG
&lab    b&cond @ok
        brk $01                 ; Assert failed signature
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertA - Assert A register equals value
;
; INPUT:
;   &val = expected value
;
; USAGE:
;   _AssertA $1234       ; Assert A == $1234
;-----------------------------------------------------------
        MACRO
&lab    _AssertA &val
        IF DEBUG
&lab    cmp #&val
        beq @ok
        brk $02                 ; Assert A failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertX - Assert X register equals value
;
; INPUT:
;   &val = expected value
;-----------------------------------------------------------
        MACRO
&lab    _AssertX &val
        IF DEBUG
&lab    cpx #&val
        beq @ok
        brk $03                 ; Assert X failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertY - Assert Y register equals value
;
; INPUT:
;   &val = expected value
;-----------------------------------------------------------
        MACRO
&lab    _AssertY &val
        IF DEBUG
&lab    cpy #&val
        beq @ok
        brk $04                 ; Assert Y failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertMem - Assert memory location equals value
;
; INPUT:
;   &addr = memory address
;   &val = expected value
;
; CLOBBERS: A (in debug mode)
;-----------------------------------------------------------
        MACRO
&lab    _AssertMem &addr,&val
        IF DEBUG
&lab    pha
        lda &addr
        cmp #&val
        beq @ok
        brk $05                 ; Assert Mem failed
@ok
        pla
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertNotZero - Assert A is not zero
;
; USAGE:
;   lda Handle
;   _AssertNotZero       ; Assert handle is valid
;-----------------------------------------------------------
        MACRO
&lab    _AssertNotZero
        IF DEBUG
&lab    cmp #0
        bne @ok
        brk $06                 ; Assert NotZero failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertZero - Assert A is zero
;-----------------------------------------------------------
        MACRO
&lab    _AssertZero
        IF DEBUG
&lab    cmp #0
        beq @ok
        brk $07                 ; Assert Zero failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertCarrySet - Assert carry flag is set
;-----------------------------------------------------------
        MACRO
&lab    _AssertCarrySet
        IF DEBUG
&lab    bcs @ok
        brk $08                 ; Assert CarrySet failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertCarryClear - Assert carry flag is clear
;-----------------------------------------------------------
        MACRO
&lab    _AssertCarryClear
        IF DEBUG
&lab    bcc @ok
        brk $09                 ; Assert CarryClear failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _AssertRange - Assert A is within range
;
; INPUT:
;   &min = minimum value (inclusive)
;   &max = maximum value (inclusive)
;-----------------------------------------------------------
        MACRO
&lab    _AssertRange &min,&max
        IF DEBUG
&lab    cmp #&min
        bcc @fail
        cmp #&max+1
        bcc @ok
@fail
        brk $0A                 ; Assert Range failed
@ok
        ENDIF
        MEND

;-----------------------------------------------------------
; _Trace - Output trace marker
;
; Writes a signature byte to a trace buffer or I/O port.
; Configure TRACE_PORT before use.
;
; INPUT:
;   &id = trace point ID (0-255)
;
; USAGE:
;   _Trace $01           ; Trace point: function entry
;   _Trace $02           ; Trace point: loop iteration
;-----------------------------------------------------------

        IF &TYPE('TRACE_PORT') = 'UNDEFINED'
TRACE_PORT equ $C000            ; Default: keyboard strobe (read-only, safe)
        ENDIF

        MACRO
&lab    _Trace &id
        IF DEBUG
&lab    pha
        lda #&id
        sta >TRACE_PORT
        pla
        ENDIF
        MEND

;-----------------------------------------------------------
; _TraceA - Output A register to trace port
;
; USAGE:
;   lda Counter
;   _TraceA              ; Trace current counter value
;-----------------------------------------------------------
        MACRO
&lab    _TraceA
        IF DEBUG
&lab    sta >TRACE_PORT
        ENDIF
        MEND

;-----------------------------------------------------------
; _TraceX - Output X register to trace port
;-----------------------------------------------------------
        MACRO
&lab    _TraceX
        IF DEBUG
&lab    pha
        txa
        sta >TRACE_PORT
        pla
        ENDIF
        MEND

;-----------------------------------------------------------
; _TraceY - Output Y register to trace port
;-----------------------------------------------------------
        MACRO
&lab    _TraceY
        IF DEBUG
&lab    pha
        tya
        sta >TRACE_PORT
        pla
        ENDIF
        MEND

;-----------------------------------------------------------
; _DebugPrint - Print debug string (via toolbox)
;
; Requires: TextTools to be started
;
; INPUT:
;   &str = address of null-terminated string
;
; CLOBBERS: A, X (in debug mode)
;-----------------------------------------------------------
        MACRO
&lab    _DebugPrint &str
        IF DEBUG
&lab    pea ^&str
        pea &str
        ldx #$180C              ; WriteCString
        jsl $E10000
        ENDIF
        MEND

;-----------------------------------------------------------
; _DebugHex8 - Print 8-bit hex value
;
; INPUT:
;   A = value to print (low byte)
;
; CLOBBERS: A, X (in debug mode)
;-----------------------------------------------------------
        MACRO
&lab    _DebugHex8
        IF DEBUG
&lab    pha
        lsr a
        lsr a
        lsr a
        lsr a
        jsr @hex
        pla
        jsr @hex
        bra @done
@hex
        and #$0F
        cmp #10
        bcc @digit
        adc #'A'-11
        bra @out
@digit
        adc #'0'
@out
        pha
        ldx #$180C
        jsl $E10000
        rts
@done
        ENDIF
        MEND

;-----------------------------------------------------------
; _SaveRegs - Save all registers to stack
;
; Saves A, X, Y, and P to stack for later restoration.
; Useful at function entry for debugging.
;
; OUTPUT:
;   Stack contains saved registers
;-----------------------------------------------------------
        MACRO
&lab    _SaveRegs
&lab    pha
        phx
        phy
        php
        MEND

;-----------------------------------------------------------
; _RestoreRegs - Restore all registers from stack
;
; Restores P, Y, X, A from stack.
; Must be paired with _SaveRegs.
;-----------------------------------------------------------
        MACRO
&lab    _RestoreRegs
&lab    plp
        ply
        plx
        pla
        MEND

;-----------------------------------------------------------
; _FuncEntry - Mark function entry (for profiling/tracing)
;
; INPUT:
;   &name = function name string (optional)
;-----------------------------------------------------------
        MACRO
&lab    _FuncEntry &name
        IF DEBUG
&lab    _Trace $FE              ; Function entry marker
        ENDIF
        MEND

;-----------------------------------------------------------
; _FuncExit - Mark function exit (for profiling/tracing)
;-----------------------------------------------------------
        MACRO
&lab    _FuncExit
        IF DEBUG
&lab    _Trace $FF              ; Function exit marker
        ENDIF
        MEND

;-----------------------------------------------------------
; _Todo - Mark TODO location (breaks in debug)
;
; Use to mark unimplemented code sections.
;-----------------------------------------------------------
        MACRO
&lab    _Todo
        IF DEBUG
&lab    brk $FD                 ; TODO marker
        ENDIF
        MEND

;-----------------------------------------------------------
; _Unreachable - Mark unreachable code
;
; Breaks if code that should be unreachable is executed.
;-----------------------------------------------------------
        MACRO
&lab    _Unreachable
        IF DEBUG
&lab    brk $FC                 ; Unreachable code reached
        ENDIF
        MEND

;-----------------------------------------------------------
; _DebugOnly - Execute code only in debug mode
;
; INPUT:
;   Code block between _DebugOnly and _EndDebug
;
; USAGE:
;   _DebugOnly
;   jsr ValidateState
;   _EndDebug
;-----------------------------------------------------------
        MACRO
&lab    _DebugOnly
        IF DEBUG
        ENDIF
        MEND

        MACRO
&lab    _EndDebug
        MEND

