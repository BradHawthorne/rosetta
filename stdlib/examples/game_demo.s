;-----------------------------------------------------------
; game_demo.s - Simple Game Framework Demonstration
;
; Shows how to combine Rosetta stdlib macros for a simple
; game: hardware access, random numbers, fixed-point math,
; and trig functions.
;
; To assemble:
;   asmiigs game_demo.s -o game_demo.omf -I ../
;
; This creates a simple bouncing ball demo using:
; - Direct hardware for SHR graphics
; - Fixed-point math for smooth movement
; - Trig for circular motion
; - Random numbers for initialization
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------
; Include game-related macros
;-----------------------------------------------------------
        INCLUDE 'util/util.macros.asm'
        INCLUDE 'math/fixed16.macros.asm'
        INCLUDE 'math/trig.macros.asm'
        INCLUDE 'math/random.macros.asm'
        INCLUDE 'hardware/iigs_hw.macros.asm'
        INCLUDE 'hardware/interrupt.macros.asm'

;-----------------------------------------------------------
; Constants
;-----------------------------------------------------------

SCREEN_WIDTH    equ 320
SCREEN_HEIGHT   equ 200
BALL_SIZE       equ 4
MAX_SPEED       equ $00020000   ; 2.0 in fixed point

;-----------------------------------------------------------
; Main Program
;-----------------------------------------------------------

        PROC    GameDemo

Start   ENTRY
        _Native16

        ; Initialize random seed from tick count
        _RandSeedFromTick

        ; Initialize ball position (center of screen)
        _MakeFixed SCREEN_WIDTH/2,0
        _StoreFixed BallX
        _MakeFixed SCREEN_HEIGHT/2,0
        _StoreFixed BallY

        ; Initialize velocity (random direction)
        jsr InitVelocity

        ; Switch to SHR mode
        _SHRMode

        ; Set up palette
        jsr InitPalette

        ; Set SCBs for all lines (palette 0, 320 mode)
        jsr InitSCBs

        ; Enable fast mode for better performance
        _FastMode

        ; Disable shadowing for fastest video
        _ShadowOff

;-----------------------------------------------------------
; Main Game Loop
;-----------------------------------------------------------

MainLoop
        ; Wait for VBL for smooth animation
        _VBLWait

        ; Clear old ball position
        jsr ClearBall

        ; Update ball position
        jsr UpdateBall

        ; Check for collisions with walls
        jsr CheckBounce

        ; Draw ball at new position
        jsr DrawBall

        ; Check for keypress to exit
        _ReadKey
        bpl MainLoop            ; Loop if no key

        ; Key pressed - exit
        _ClearKey

;-----------------------------------------------------------
; Cleanup and Exit
;-----------------------------------------------------------

        ; Re-enable shadowing
        _ShadowOn

        ; Slow mode
        _SlowMode

        ; Back to text mode
        _TextModeIIgs

        rtl

;-----------------------------------------------------------
; InitVelocity - Set random initial velocity
;-----------------------------------------------------------
InitVelocity
        ; Random X velocity (-2 to +2)
        _Rand16XOR
        and #$0001FFFF          ; Limit to ~1.99
        ora #$00008000          ; Ensure some minimum speed
        sta BallVX
        stz BallVX+2
        _RandBit
        beq @xpos
        ; Negate for negative direction
        _LoadFixed BallVX
        _FixedNeg
        _StoreFixed BallVX
@xpos
        ; Random Y velocity
        _Rand16XOR
        and #$0001FFFF
        ora #$00008000
        sta BallVY
        stz BallVY+2
        _RandBit
        beq @ypos
        _LoadFixed BallVY
        _FixedNeg
        _StoreFixed BallVY
@ypos
        rts

;-----------------------------------------------------------
; InitPalette - Set up color palette
;-----------------------------------------------------------
InitPalette
        ; Color 0: Black (background)
        _SetPalette 0,0,$0000

        ; Color 1: White (ball)
        _SetPalette 0,1,$0FFF

        ; Color 2: Red (alternate)
        _SetPalette 0,2,$0F00

        ; Color 3: Blue
        _SetPalette 0,3,$000F

        rts

;-----------------------------------------------------------
; InitSCBs - Set all scanline control bytes
;-----------------------------------------------------------
InitSCBs
        sep #$20                ; 8-bit accumulator
        longa off
        lda #$00                ; Palette 0, 320 mode
        ldx #0
@scblp  sta >SHRSCB,x
        inx
        cpx #200
        bne @scblp
        rep #$20
        longa on
        rts

;-----------------------------------------------------------
; UpdateBall - Move ball by velocity
;-----------------------------------------------------------
UpdateBall
        ; X = X + VX
        _LoadFixed BallX
        _FixedAdd BallVX,BallVX+2
        _StoreFixed BallX

        ; Y = Y + VY
        _LoadFixed BallY
        _FixedAdd BallVY,BallVY+2
        _StoreFixed BallY

        rts

;-----------------------------------------------------------
; CheckBounce - Bounce off screen edges
;-----------------------------------------------------------
CheckBounce
        ; Check X boundaries
        _LoadFixed BallX
        _FixedToInt
        cmp #BALL_SIZE
        bcs @xok_left
        ; Hit left wall - reverse X velocity
        _LoadFixed BallVX
        _FixedNeg
        _StoreFixed BallVX
        ; Push ball back in bounds
        _MakeFixed BALL_SIZE,0
        _StoreFixed BallX
@xok_left
        _LoadFixed BallX
        _FixedToInt
        cmp #SCREEN_WIDTH-BALL_SIZE
        bcc @xok_right
        ; Hit right wall
        _LoadFixed BallVX
        _FixedNeg
        _StoreFixed BallVX
        _MakeFixed SCREEN_WIDTH-BALL_SIZE-1,0
        _StoreFixed BallX
@xok_right

        ; Check Y boundaries
        _LoadFixed BallY
        _FixedToInt
        cmp #BALL_SIZE
        bcs @yok_top
        ; Hit top
        _LoadFixed BallVY
        _FixedNeg
        _StoreFixed BallVY
        _MakeFixed BALL_SIZE,0
        _StoreFixed BallY
@yok_top
        _LoadFixed BallY
        _FixedToInt
        cmp #SCREEN_HEIGHT-BALL_SIZE
        bcc @yok_bot
        ; Hit bottom
        _LoadFixed BallVY
        _FixedNeg
        _StoreFixed BallVY
        _MakeFixed SCREEN_HEIGHT-BALL_SIZE-1,0
        _StoreFixed BallY
@yok_bot
        rts

;-----------------------------------------------------------
; ClearBall - Clear ball at current position (draw black)
;-----------------------------------------------------------
ClearBall
        lda #0                  ; Color 0 = black
        bra DrawBallColor

;-----------------------------------------------------------
; DrawBall - Draw ball at current position
;-----------------------------------------------------------
DrawBall
        lda #$11                ; Color 1 in both nibbles (for 320 mode)
DrawBallColor
        sta DrawColor

        ; Get integer X,Y position
        _LoadFixed BallX
        _FixedToInt
        sta DrawX

        _LoadFixed BallY
        _FixedToInt
        sta DrawY

        ; Draw a simple 4x4 square
        sep #$20                ; 8-bit for pixel writes
        longa off
        ldy #0                  ; Line counter
@drawlp
        ; Calculate screen address: Y * 160 + X/2
        ; (320 mode = 2 pixels per byte)
        lda DrawY
        clc
        adc @yoff,y             ; Add line offset
        rep #$20
        longa on
        and #$FF
        ; Multiply by 160
        asl a                   ; *2
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        asl a                   ; *32
        sta @temp
        asl a                   ; *64
        asl a                   ; *128
        clc
        adc @temp               ; *160
        ; Add X/2
        clc
        adc DrawX-1             ; X is word, add low byte / 2
        tax

        ; Draw 2 bytes (4 pixels)
        sep #$20
        longa off
        lda DrawColor
        sta >SHRBASE,x
        sta >SHRBASE+1,x

        iny
        cpy #BALL_SIZE
        bne @drawlp

        rep #$20
        longa on
        rts

@yoff   dc i1'0,1,2,3'          ; Y offsets for each line
@temp   ds 2

;-----------------------------------------------------------
; Game Data
;-----------------------------------------------------------

; Ball position (16.16 fixed point)
BallX           ds 4
BallY           ds 4

; Ball velocity (16.16 fixed point)
BallVX          ds 4
BallVY          ds 4

; Drawing temporaries
DrawX           ds 2
DrawY           ds 2
DrawColor       ds 2

        ENDP

        END
