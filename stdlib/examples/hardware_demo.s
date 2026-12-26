;-----------------------------------------------------------
; hardware_demo.s - IIgs Hardware Access Demonstration
;
; Shows how to use the Rosetta hardware macros for direct
; hardware access (games, demos, system programming).
;
; To assemble:
;   asmiigs hardware_demo.s -o hardware_demo.omf -I ../
;
; WARNING: This bypasses the toolbox. Don't mix with
; toolbox calls without proper setup.
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------
; Include hardware macros
;-----------------------------------------------------------
        INCLUDE 'hardware/iigs_hw.macros.asm'
        INCLUDE 'hardware/interrupt.macros.asm'
        INCLUDE 'util/util.macros.asm'

;-----------------------------------------------------------
; Demo Code
;-----------------------------------------------------------

        PROC    Demo

Start   ENTRY
        _Native16

;===========================================================
; KEYBOARD INPUT
;===========================================================

        ; Wait for a keypress
        _WaitKey                ; A = key code (0-127)
        sta LastKey

        ; Non-blocking key check
        _ReadKey
        bpl NoKey               ; Branch if no key
        _ClearKey               ; Clear the strobe
        and #$7F                ; Mask off high bit
        sta LastKey
NoKey

;===========================================================
; SPEAKER
;===========================================================

        ; Single click
        _Click

        ; Beep sound
        _Beep

;===========================================================
; VIDEO MODES
;===========================================================

        ; Switch to text mode
        _TextMode

        ; Switch to lo-res graphics
        _GrMode

        ; Switch to hi-res graphics
        _HGRMode

        ; Switch to super hi-res (IIgs)
        _SHRMode

        ; Set border color (IIgs only)
        _SetBorder 4            ; Dark blue border

        ; Wait for vertical blank (smooth animation)
        _VBLWait

        ; Back to text mode
        _TextModeIIgs

;===========================================================
; SPEED CONTROL
;===========================================================

        ; Switch to fast mode (2.8 MHz)
        _FastMode

        ; Do time-critical work here...
        nop
        nop

        ; Switch to slow mode (1 MHz) for compatibility
        _SlowMode

;===========================================================
; SHADOW CONTROL
;===========================================================

        ; Disable shadowing for faster video access
        _ShadowOff

        ; Write directly to video memory here...

        ; Re-enable shadowing
        _ShadowOn

;===========================================================
; SUPER HI-RES
;===========================================================

        ; Switch to SHR mode
        _SHRMode

        ; Set scan line control byte (line 0, palette 0, 320 mode)
        _SetSCB 0,$00

        ; Set palette color
        ; Palette 0, color 0 = black (0RGB)
        _SetPalette 0,0,$0000

        ; Palette 0, color 1 = white
        _SetPalette 0,1,$0FFF

        ; Palette 0, color 2 = red
        _SetPalette 0,2,$0F00

        ; Clear SHR screen to color 0
        _ClearSHR $00

        ; Back to text
        _TextModeIIgs

;===========================================================
; GAME CONTROLLERS
;===========================================================

        ; Check button 0 (open apple)
        _ReadButton0
        bpl Btn0NotPressed
        ; Button 0 is pressed
Btn0NotPressed

        ; Check button 1 (closed apple)
        _ReadButton1
        bpl Btn1NotPressed
        ; Button 1 is pressed
Btn1NotPressed

        ; Read paddle 0
        _ReadPaddle 0           ; X = paddle value (0-255)
        stx Paddle0

;===========================================================
; INTERRUPTS
;===========================================================

        ; Disable interrupts (save state)
        _SaveIRQ

        ; Do critical section work...
        nop

        ; Restore interrupts
        _PopIRQ

        ; Enable VBL interrupt
        _EnableVBL

        ; Check if VBL pending
        _CheckVBL
        beq NoVBLPending
        ; VBL interrupt occurred
        _ClearVBL               ; Acknowledge it
NoVBLPending

        ; Disable VBL interrupt
        _DisableVBL

        ; Enable scan line interrupt at line 100
        _EnableScanInt 100

        ; Clear and disable scan interrupt
        _ClearScanInt
        _DisableScanInt

;===========================================================
; VBL SYNC LOOP (common game pattern)
;===========================================================

        ldx #60                 ; Run for 60 frames
@gameLoop
        phx                     ; Save counter

        ; Wait for VBL
        _VBLWait

        ; Update game state here...
        nop

        ; Draw frame here...
        nop

        plx                     ; Restore counter
        dex
        bne @gameLoop

;===========================================================
; DONE
;===========================================================

        rtl

;-----------------------------------------------------------
; Data
;-----------------------------------------------------------

LastKey         ds 2
Paddle0         ds 2

        ENDP

;-----------------------------------------------------------
; Example VBL Interrupt Handler
;-----------------------------------------------------------

        PROC    VBLHandler

        ; Standard IRQ prolog
        _IRQProlog

        ; Check if this is our VBL
        _CheckVBL
        beq @notOurs

        ; Clear VBL flag
        _ClearVBL

        ; Do VBL processing here...
        inc FrameCount

@notOurs
        ; Standard IRQ epilog
        _IRQEpilog

FrameCount      dc i2'0'

        ENDP

        END
