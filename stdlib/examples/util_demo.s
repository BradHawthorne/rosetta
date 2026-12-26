;-----------------------------------------------------------
; util_demo.s - Utility Macros Demonstration
;
; Shows how to use the Rosetta util.macros.asm library.
;
; To assemble:
;   asmiigs util_demo.s -o util_demo.omf -I ../
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------
; Include just the utility macros
;-----------------------------------------------------------
        INCLUDE 'util/util.macros.asm'

;-----------------------------------------------------------
; Demonstration Code
;-----------------------------------------------------------

        PROC    Demo

Start   ENTRY
        ; Switch to native 16-bit mode
        _Native16

;-----------------------------------------------------------
; Register Manipulation
;-----------------------------------------------------------
        ; Save all registers
        lda #$1234
        ldx #$5678
        ldy #$9ABC
        _PushAll                ; Push A, X, Y

        ; Modify registers
        lda #$0000
        ldx #$0000
        ldy #$0000

        ; Restore all registers
        _PullAll                ; Pull Y, X, A (restores originals)

;-----------------------------------------------------------
; 32-bit Long Operations
;-----------------------------------------------------------
        ; Push a 32-bit value
        _PushLong $12345678

        ; Pull it back (A=low, X=high)
        _PullLong               ; A=$5678, X=$1234

        ; Load 32-bit value from memory
        _LoadLong SrcLong       ; A=low word, X=high word

        ; Store 32-bit value to memory
        _StoreLong DstLong

        ; Move 32-bit value directly
        _MoveLong SrcLong,DstLong

        ; Clear 32-bit value
        _ClearLong DstLong

;-----------------------------------------------------------
; Stack Frame Example (subroutine with locals)
;-----------------------------------------------------------
        jsr SubroutineExample
        bra SkipSub

SubroutineExample
        ; Enter procedure with 8 bytes of local space
        _EnterProc 8

        ; Local variables accessed via direct page:
        ; $01,$02 = local var 1 (2 bytes)
        ; $03,$04 = local var 2 (2 bytes)
        ; $05,$06 = local var 3 (2 bytes)
        ; $07,$08 = local var 4 (2 bytes)

        lda #$CAFE
        sta $01                 ; Store in local var 1
        lda #$BEEF
        sta $03                 ; Store in local var 2

        ; Do some work...
        lda $01
        clc
        adc $03
        sta $05                 ; Result in local var 3

        ; Exit procedure
        _LeaveProc 8
        rts

SkipSub

;-----------------------------------------------------------
; Mode Switching
;-----------------------------------------------------------
        ; Switch to 8-bit accumulator
        _Acc8
        lda #$42                ; 8-bit load

        ; Switch back to 16-bit
        _Acc16
        lda #$4242              ; 16-bit load

        ; Index registers separately
        _Index8
        ldx #$FF                ; 8-bit index

        _Index16
        ldx #$FFFF              ; 16-bit index

        ; Full native 16-bit mode
        _Native16

;-----------------------------------------------------------
; Loop Examples
;-----------------------------------------------------------
        ; For loop using X: 0 to 9
        _ForX 0,10,1
        ; Loop body - X goes 0,1,2,...,9
        stx Counter
        _NextX

        ; Repeat loop - execute 5 times
        _RepeatX 5
        ; Loop body
        nop
        _Until

;-----------------------------------------------------------
; Memory Operations
;-----------------------------------------------------------
        ; Zero 16 bytes
        _ZeroMem Buffer,16

        ; Fill with pattern
        _FillMem Buffer,$AA,16

        ; Copy memory
        _CopyMem SrcBuf,DstBuf,16

;-----------------------------------------------------------
; Bit Manipulation
;-----------------------------------------------------------
        ; Set bit 3 of Flags
        _SetBit Flags,3

        ; Clear bit 7
        _ClearBit Flags,7

        ; Toggle bit 0
        _ToggleBit Flags,0

        ; Test bit 4
        _TestBit Flags,4
        beq BitWasClear
        ; Bit was set
        bra BitDone
BitWasClear
        ; Bit was clear
BitDone

;-----------------------------------------------------------
; 32-bit Comparison
;-----------------------------------------------------------
        ; Compare two 32-bit values
        _CmpLong Val1,Val2
        beq ValuesEqual
        bcc Val1Less
        ; Val1 > Val2
        bra CompDone
Val1Less
        ; Val1 < Val2
        bra CompDone
ValuesEqual
        ; Val1 == Val2
CompDone

        ; Test if 32-bit value is zero
        _TestZeroLong Val1
        beq IsZero
        ; Not zero
IsZero

;-----------------------------------------------------------
; Done
;-----------------------------------------------------------
        rtl

;-----------------------------------------------------------
; Data
;-----------------------------------------------------------

SrcLong         dc i4'$12345678'
DstLong         ds 4
Val1            dc i4'$00001000'
Val2            dc i4'$00002000'
Counter         ds 2
Flags           ds 2
Buffer          ds 16
SrcBuf          ds 16
DstBuf          ds 16

        ENDP

        END
