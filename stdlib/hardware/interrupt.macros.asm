;-----------------------------------------------------------
; interrupt.macros.asm - Interrupt Handling Macros
; Part of the Rosetta Standard Library
;
; Macros for interrupt handling on the Apple IIgs.
; Includes VBL, 1-second, and custom interrupt support.
;-----------------------------------------------------------

;-----------------------------------------------------------
; INTERRUPT REGISTERS
;-----------------------------------------------------------

; INTFLAG ($C046) and INTENAB ($C041) come from hardware/iigs_hw.macros.asm,
; which this file needs: redefining them here was an ORCA duplicate-label error
; whenever both were included (as rosetta.macros.asm does).

; Interrupt flag bits
intVBL          equ $08         ; Bit 3: VBL interrupt
int1SEC         equ $10         ; Bit 4: 1-second interrupt
intQSEC         equ $20         ; Bit 5: Quarter-second interrupt
intEXT          equ $40         ; Bit 6: External VGC interrupt
intSCAN         equ $02         ; Bit 1: Scan line interrupt

; VGC interrupt register
VGCINT          equ $C047       ; VGC interrupt register

;-----------------------------------------------------------
; INTERRUPT VECTORS
;-----------------------------------------------------------

IRQ_VECTOR      equ $E10010     ; IRQ dispatch entry
COP_VECTOR      equ $E10004     ; COP instruction vector
BRK_VECTOR      equ $E10000     ; BRK instruction vector

;-----------------------------------------------------------
; _DisableIRQ - Disable interrupts
;
; OUTPUT:
;   A = previous processor status (for restore)
;-----------------------------------------------------------
        MACRO
&lab    _DisableIRQ
&lab    php
        sei
        pla
        MEND

;-----------------------------------------------------------
; _EnableIRQ - Enable interrupts
;-----------------------------------------------------------
        MACRO
&lab    _EnableIRQ
&lab    cli
        MEND

;-----------------------------------------------------------
; _RestoreIRQ - Restore interrupt state
;
; INPUT:
;   A = saved processor status from _DisableIRQ
;-----------------------------------------------------------
        MACRO
&lab    _RestoreIRQ
&lab    pha
        plp
        MEND

;-----------------------------------------------------------
; _SaveIRQ - Save and disable interrupts
;
; Pushes processor status and disables interrupts.
; Use _PopIRQ to restore.
;-----------------------------------------------------------
        MACRO
&lab    _SaveIRQ
&lab    php
        sei
        MEND

;-----------------------------------------------------------
; _PopIRQ - Restore interrupt state from stack
;-----------------------------------------------------------
        MACRO
&lab    _PopIRQ
&lab    plp
        MEND

;-----------------------------------------------------------
; VBL INTERRUPT MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _EnableVBL - Enable VBL interrupts
;-----------------------------------------------------------
        MACRO
&lab    _EnableVBL
&lab    php
        sep #$20
        longa off
        lda INTENAB
        ora #intVBL
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _DisableVBL - Disable VBL interrupts
;-----------------------------------------------------------
        MACRO
&lab    _DisableVBL
&lab    php
        sep #$20
        longa off
        lda INTENAB
        and #$FF-intVBL
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _ClearVBL - Clear VBL interrupt flag
;-----------------------------------------------------------
        MACRO
&lab    _ClearVBL
&lab    php
        sep #$20
        longa off
        lda #intVBL
        sta INTFLAG
        plp
        MEND

;-----------------------------------------------------------
; _CheckVBL - Check if VBL interrupt pending
;
; OUTPUT:
;   Z flag clear if VBL pending
;-----------------------------------------------------------
        MACRO
&lab    _CheckVBL
&lab    php
        sep #$20
        longa off
        lda INTFLAG
        and #intVBL
        plp
        MEND

;-----------------------------------------------------------
; 1-SECOND INTERRUPT MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Enable1Sec - Enable 1-second interrupt
;-----------------------------------------------------------
        MACRO
&lab    _Enable1Sec
&lab    php
        sep #$20
        longa off
        lda INTENAB
        ora #int1SEC
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _Disable1Sec - Disable 1-second interrupt
;-----------------------------------------------------------
        MACRO
&lab    _Disable1Sec
&lab    php
        sep #$20
        longa off
        lda INTENAB
        and #$FF-int1SEC
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _Clear1Sec - Clear 1-second interrupt flag
;-----------------------------------------------------------
        MACRO
&lab    _Clear1Sec
&lab    php
        sep #$20
        longa off
        lda #int1SEC
        sta INTFLAG
        plp
        MEND

;-----------------------------------------------------------
; QUARTER-SECOND INTERRUPT MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _EnableQSec - Enable quarter-second interrupt
;-----------------------------------------------------------
        MACRO
&lab    _EnableQSec
&lab    php
        sep #$20
        longa off
        lda INTENAB
        ora #intQSEC
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _DisableQSec - Disable quarter-second interrupt
;-----------------------------------------------------------
        MACRO
&lab    _DisableQSec
&lab    php
        sep #$20
        longa off
        lda INTENAB
        and #$FF-intQSEC
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; SCAN LINE INTERRUPT MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _EnableScanInt - Enable scan line interrupt
;
; INPUT:
;   &line = scan line to interrupt on (0-199)
;-----------------------------------------------------------
        MACRO
&lab    _EnableScanInt &line
&lab    php
        sep #$20
        longa off
        lda #&line
        sta $C02E               ; Set scan line
        lda INTENAB
        ora #intSCAN
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _DisableScanInt - Disable scan line interrupt
;-----------------------------------------------------------
        MACRO
&lab    _DisableScanInt
&lab    php
        sep #$20
        longa off
        lda INTENAB
        and #$FF-intSCAN
        sta INTENAB
        plp
        MEND

;-----------------------------------------------------------
; _ClearScanInt - Clear scan line interrupt flag
;-----------------------------------------------------------
        MACRO
&lab    _ClearScanInt
&lab    php
        sep #$20
        longa off
        lda #intSCAN
        sta INTFLAG
        plp
        MEND

;-----------------------------------------------------------
; INTERRUPT HANDLER TEMPLATES
;-----------------------------------------------------------

;-----------------------------------------------------------
; _IRQProlog - Standard IRQ handler prolog
;
; Saves registers for interrupt handler.
; Assumes long registers.
;-----------------------------------------------------------
        MACRO
&lab    _IRQProlog
&lab    phb                     ; Save data bank
        phd                     ; Save direct page
        pha                     ; Save A
        phx                     ; Save X
        phy                     ; Save Y
        phk                     ; Push program bank
        plb                     ; Set data bank = program bank
        MEND

;-----------------------------------------------------------
; _IRQEpilog - Standard IRQ handler epilog
;
; Restores registers and returns from interrupt.
;-----------------------------------------------------------
        MACRO
&lab    _IRQEpilog
&lab    ply                     ; Restore Y
        plx                     ; Restore X
        pla                     ; Restore A
        pld                     ; Restore direct page
        plb                     ; Restore data bank
        rti                     ; Return from interrupt
        MEND

;-----------------------------------------------------------
; _IRQProlog8 - IRQ prolog for 8-bit mode
;-----------------------------------------------------------
        MACRO
&lab    _IRQProlog8
&lab    pha
        phx
        phy
        phb
        phk
        plb
        MEND

;-----------------------------------------------------------
; _IRQEpilog8 - IRQ epilog for 8-bit mode
;-----------------------------------------------------------
        MACRO
&lab    _IRQEpilog8
&lab    plb
        ply
        plx
        pla
        rti
        MEND

;-----------------------------------------------------------
; _InstallIRQ - Install custom IRQ handler (via Misc Tools)
;
; INPUT:
;   &vec = vector number (0-15)
;   &handler = handler address
;
; Note: Uses SetVector tool call
;-----------------------------------------------------------
        MACRO
&lab    _InstallIRQ &vec,&handler
&lab    pea ^&handler
        pea &handler
        pea &vec
        ldx #$1003              ; SetVector
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _RemoveIRQ - Remove custom IRQ handler
;
; INPUT:
;   &vec = vector number
;   &oldhandler = address to store old handler
;-----------------------------------------------------------
        MACRO
&lab    _RemoveIRQ &vec,&oldhandler
&lab    ; Get current vector first
        pha
        pha
        pea &vec
        ldx #$1103              ; GetVector
        jsl $E10000
        pla
        sta &oldhandler
        pla
        sta &oldhandler+2
        ; Set vector to 0 (removes handler)
        pea 0
        pea 0
        pea &vec
        ldx #$1003              ; SetVector
        jsl $E10000
        MEND

;-----------------------------------------------------------
; COP AND BRK MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _COP - Execute COP instruction with signature
;
; INPUT:
;   &sig = signature byte
;-----------------------------------------------------------
        MACRO
&lab    _COP &sig
&lab    cop &sig
        MEND

;-----------------------------------------------------------
; _BRK - Execute BRK instruction with signature
;
; INPUT:
;   &sig = signature byte (optional, default 0)
;-----------------------------------------------------------
        MACRO
&lab    _BRK &sig
&lab    AIF &TYPE('&sig')='UNDEFINED',.nosig
        brk &sig
        AGO .done
.nosig  brk $00
.done
        MEND


