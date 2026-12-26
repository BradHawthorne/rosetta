;-----------------------------------------------------------
; util.macros.asm - Utility Macros
; Part of the Rosetta Standard Library
;
; Common utility macros for 65816 assembly programming.
;-----------------------------------------------------------

;-----------------------------------------------------------
; REGISTER MANIPULATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _PushAll - Push all registers to stack
;
; Pushes A, X, Y in order (6 bytes on stack in 16-bit mode)
;-----------------------------------------------------------
        MACRO
&lab    _PushAll
&lab    pha
        phx
        phy
        MEND

;-----------------------------------------------------------
; _PullAll - Pull all registers from stack
;
; Pulls Y, X, A in reverse order
;-----------------------------------------------------------
        MACRO
&lab    _PullAll
&lab    ply
        plx
        pla
        MEND

;-----------------------------------------------------------
; _PushLong - Push 32-bit value to stack
;
; INPUT:
;   &val = 32-bit value or address
;
; OUTPUT:
;   Stack has high word then low word (4 bytes)
;-----------------------------------------------------------
        MACRO
&lab    _PushLong &val
&lab    pea ^&val
        pea &val
        MEND

;-----------------------------------------------------------
; _PullLong - Pull 32-bit value from stack
;
; OUTPUT:
;   A = low 16 bits
;   X = high 16 bits
;-----------------------------------------------------------
        MACRO
&lab    _PullLong
&lab    pla                     ; Low word
        plx                     ; High word
        MEND

;-----------------------------------------------------------
; _LoadLong - Load 32-bit value to A:X
;
; INPUT:
;   &addr = address of 32-bit value
;
; OUTPUT:
;   A = low 16 bits
;   X = high 16 bits
;-----------------------------------------------------------
        MACRO
&lab    _LoadLong &addr
&lab    lda &addr
        ldx &addr+2
        MEND

;-----------------------------------------------------------
; _StoreLong - Store 32-bit value from A:X
;
; INPUT:
;   A = low 16 bits
;   X = high 16 bits
;   &addr = destination address
;-----------------------------------------------------------
        MACRO
&lab    _StoreLong &addr
&lab    sta &addr
        stx &addr+2
        MEND

;-----------------------------------------------------------
; _MoveLong - Move 32-bit value
;
; INPUT:
;   &src = source address
;   &dst = destination address
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _MoveLong &src,&dst
&lab    lda &src
        sta &dst
        lda &src+2
        sta &dst+2
        MEND

;-----------------------------------------------------------
; _ClearLong - Clear 32-bit memory location
;
; INPUT:
;   &addr = address to clear
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _ClearLong &addr
&lab    stz &addr
        stz &addr+2
        MEND

;-----------------------------------------------------------
; STACK FRAME MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _EnterProc - Standard procedure entry
;
; Sets up stack frame with direct page save.
;
; INPUT:
;   &locals = bytes of local variable space (default 0)
;-----------------------------------------------------------
        MACRO
&lab    _EnterProc &locals
&lab    phd                     ; Save direct page
        tsc                     ; Get stack pointer
        IF &locals > 0
        sec
        sbc #&locals            ; Reserve local space
        tcs
        ENDIF
        tcd                     ; Set direct page to stack
        MEND

;-----------------------------------------------------------
; _LeaveProc - Standard procedure exit
;
; Restores stack frame and direct page.
;
; INPUT:
;   &locals = bytes of local variable space (must match _EnterProc)
;-----------------------------------------------------------
        MACRO
&lab    _LeaveProc &locals
&lab    tdc                     ; Get current DP (stack frame)
        tcs                     ; Restore stack to frame base
        IF &locals > 0
        tsc
        clc
        adc #&locals
        tcs
        ENDIF
        pld                     ; Restore direct page
        MEND

;-----------------------------------------------------------
; _EnterSub - Subroutine entry (no locals)
;
; Simple register preservation for leaf functions.
;-----------------------------------------------------------
        MACRO
&lab    _EnterSub
&lab    pha
        phx
        phy
        MEND

;-----------------------------------------------------------
; _LeaveSub - Subroutine exit (no locals)
;-----------------------------------------------------------
        MACRO
&lab    _LeaveSub
&lab    ply
        plx
        pla
        MEND

;-----------------------------------------------------------
; MODE SWITCHING
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Native16 - Switch to native mode, 16-bit A and X/Y
;-----------------------------------------------------------
        MACRO
&lab    _Native16
&lab    clc
        xce                     ; Enter native mode
        rep #$30                ; 16-bit A and X/Y
        LONGA ON
        LONGI ON
        MEND

;-----------------------------------------------------------
; _Native8 - Switch to native mode, 8-bit A and X/Y
;-----------------------------------------------------------
        MACRO
&lab    _Native8
&lab    clc
        xce                     ; Enter native mode
        sep #$30                ; 8-bit A and X/Y
        LONGA OFF
        LONGI OFF
        MEND

;-----------------------------------------------------------
; _Emulation - Switch to emulation mode
;-----------------------------------------------------------
        MACRO
&lab    _Emulation
&lab    sec
        xce                     ; Enter emulation mode
        LONGA OFF
        LONGI OFF
        MEND

;-----------------------------------------------------------
; _Acc16 - Set 16-bit accumulator
;-----------------------------------------------------------
        MACRO
&lab    _Acc16
&lab    rep #$20
        LONGA ON
        MEND

;-----------------------------------------------------------
; _Acc8 - Set 8-bit accumulator
;-----------------------------------------------------------
        MACRO
&lab    _Acc8
&lab    sep #$20
        LONGA OFF
        MEND

;-----------------------------------------------------------
; _Index16 - Set 16-bit index registers
;-----------------------------------------------------------
        MACRO
&lab    _Index16
&lab    rep #$10
        LONGI ON
        MEND

;-----------------------------------------------------------
; _Index8 - Set 8-bit index registers
;-----------------------------------------------------------
        MACRO
&lab    _Index8
&lab    sep #$10
        LONGI OFF
        MEND

;-----------------------------------------------------------
; BRANCHING HELPERS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BranchIf - Branch if condition
;
; INPUT:
;   &cond = condition (CS, CC, EQ, NE, MI, PL, VS, VC)
;   &target = branch target
;-----------------------------------------------------------
        MACRO
&lab    _BranchIf &cond,&target
&lab    b&cond &target
        MEND

;-----------------------------------------------------------
; _JumpIf - Jump if condition (long branch)
;
; INPUT:
;   &cond = condition
;   &target = jump target
;-----------------------------------------------------------
        MACRO
&lab    _JumpIf &cond,&target
        ; Invert condition for skip
&lab    AIF &cond='CS',.notcs
        AIF &cond='CC',.notcc
        AIF &cond='EQ',.noteq
        AIF &cond='NE',.notne
        AIF &cond='MI',.notmi
        AIF &cond='PL',.notpl
        AIF &cond='VS',.notvs
        AIF &cond='VC',.notvc
.notcs  bcc @skip
        AGO .dojmp
.notcc  bcs @skip
        AGO .dojmp
.noteq  bne @skip
        AGO .dojmp
.notne  beq @skip
        AGO .dojmp
.notmi  bpl @skip
        AGO .dojmp
.notpl  bmi @skip
        AGO .dojmp
.notvs  bvc @skip
        AGO .dojmp
.notvc  bvs @skip
.dojmp  jmp &target
@skip
        MEND

;-----------------------------------------------------------
; LOOP HELPERS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ForX - For loop using X register
;
; INPUT:
;   &start = starting value
;   &end = ending value (exclusive)
;   &step = step value (default 1)
;
; USAGE:
;   _ForX 0,10,1
;   ; loop body - X goes 0,1,2,...,9
;   _NextX
;-----------------------------------------------------------
        MACRO
&lab    _ForX &start,&end,&step
&lab    ldx #&start
@loop
        cpx #&end
        bcs @exit
        MEND

        MACRO
&lab    _NextX
        AIF &TYPE('&step')='UNDEFINED',.def
        inx
        AGO .done
.def
        AIF &step=1,.inc1
        txa
        clc
        adc #&step
        tax
        AGO .done
.inc1   inx
.done   bra @loop
@exit
        MEND

;-----------------------------------------------------------
; _ForY - For loop using Y register
;
; INPUT:
;   &start = starting value
;   &end = ending value (exclusive)
;-----------------------------------------------------------
        MACRO
&lab    _ForY &start,&end
&lab    ldy #&start
@loop
        cpy #&end
        bcs @exit
        MEND

        MACRO
&lab    _NextY
&lab    iny
        bra @loop
@exit
        MEND

;-----------------------------------------------------------
; _RepeatX - Repeat loop X times
;
; INPUT:
;   &count = number of iterations
;
; USAGE:
;   _RepeatX 10
;   ; loop body
;   _Until
;-----------------------------------------------------------
        MACRO
&lab    _RepeatX &count
&lab    ldx #&count
@loop
        MEND

        MACRO
&lab    _Until
&lab    dex
        bne @loop
        MEND

;-----------------------------------------------------------
; MEMORY OPERATIONS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ZeroMem - Zero memory block (small, < 256 bytes)
;
; INPUT:
;   &addr = start address
;   &count = byte count
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _ZeroMem &addr,&count
&lab    lda #0
        ldy #&count-1
@zmloop sta &addr,y
        dey
        bpl @zmloop
        MEND

;-----------------------------------------------------------
; _FillMem - Fill memory with value (small, < 256 bytes)
;
; INPUT:
;   &addr = start address
;   &val = fill value
;   &count = byte count
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _FillMem &addr,&val,&count
&lab    lda #&val
        ldy #&count-1
@loop
        sta &addr,y
        dey
        bpl @loop
        MEND

;-----------------------------------------------------------
; _CopyMem - Copy memory block (small, < 256 bytes)
;
; INPUT:
;   &src = source address
;   &dst = destination address
;   &count = byte count
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _CopyMem &src,&dst,&count
&lab    ldy #&count-1
@loop
        lda &src,y
        sta &dst,y
        dey
        bpl @loop
        MEND

;-----------------------------------------------------------
; BIT MANIPULATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SetBit - Set bit in memory
;
; INPUT:
;   &addr = memory address
;   &bit = bit number (0-15)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _SetBit &addr,&bit
&lab    lda &addr
        ora #1<<&bit
        sta &addr
        MEND

;-----------------------------------------------------------
; _ClearBit - Clear bit in memory
;
; INPUT:
;   &addr = memory address
;   &bit = bit number (0-15)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _ClearBit &addr,&bit
&lab    lda &addr
        and #$FFFF-(1<<&bit)
        sta &addr
        MEND

;-----------------------------------------------------------
; _ToggleBit - Toggle bit in memory
;
; INPUT:
;   &addr = memory address
;   &bit = bit number (0-15)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _ToggleBit &addr,&bit
&lab    lda &addr
        eor #1<<&bit
        sta &addr
        MEND

;-----------------------------------------------------------
; _TestBit - Test bit in memory
;
; INPUT:
;   &addr = memory address
;   &bit = bit number (0-15)
;
; OUTPUT:
;   Z flag = set if bit is clear
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _TestBit &addr,&bit
&lab    lda &addr
        and #1<<&bit
        MEND

;-----------------------------------------------------------
; COMPARISON HELPERS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _CmpLong - Compare 32-bit values
;
; INPUT:
;   &val1 = first value address
;   &val2 = second value address
;
; OUTPUT:
;   Flags set as if val1 - val2
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _CmpLong &val1,&val2
&lab    lda &val1+2
        cmp &val2+2
        bne @done
        lda &val1
        cmp &val2
@done
        MEND

;-----------------------------------------------------------
; _TestZeroLong - Test if 32-bit value is zero
;
; INPUT:
;   &addr = address of 32-bit value
;
; OUTPUT:
;   Z flag = set if zero
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _TestZeroLong &addr
&lab    lda &addr
        ora &addr+2
        MEND

