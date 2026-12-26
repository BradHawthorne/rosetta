;-----------------------------------------------------------
; screenfx.macros.asm - Screen Effects System
; Part of the Rosetta Standard Library
;
; Provides visual feedback effects:
; - Screen shake (damage, explosions)
; - Screen flash (hit, pickup)
; - Freeze frame (impact)
; - Slow motion
;-----------------------------------------------------------

;-----------------------------------------------------------
; SCREEN FX STRUCTURE
;
;   +0: Shake X offset (word, signed)
;   +2: Shake Y offset (word, signed)
;   +4: Shake intensity (word)
;   +6: Shake duration (word, frames)
;   +8: Flash color (word)
;  +10: Flash alpha (word, 0-255)
;  +12: Flash duration (word, frames)
;  +14: Freeze frames (word)
;  +16: Time scale (8.8 fixed, $0100 = normal)
;  +18: Time scale duration (word)
;  +20: Flags (word)
;-----------------------------------------------------------

SFX_SHAKEX      equ 0
SFX_SHAKEY      equ 2
SFX_SHAKEINT    equ 4
SFX_SHAKEDUR    equ 6
SFX_FLASHCOL    equ 8
SFX_FLASHALPHA  equ 10
SFX_FLASHDUR    equ 12
SFX_FREEZE      equ 14
SFX_TIMESCALE   equ 16
SFX_TIMEDUR     equ 18
SFX_FLAGS       equ 20
SFX_SIZE        equ 22

; Screen FX flags
SFXF_SHAKING    equ $0001
SFXF_FLASHING   equ $0002
SFXF_FROZEN     equ $0004
SFXF_SLOWMO     equ $0008
SFXF_CHROMATIC  equ $0010       ; Chromatic aberration

; Common effect presets
SFX_SHAKE_LIGHT equ 2           ; Light shake intensity
SFX_SHAKE_MED   equ 4           ; Medium shake
SFX_SHAKE_HEAVY equ 8           ; Heavy shake
SFX_SHAKE_HUGE  equ 16          ; Huge shake (explosion)

;-----------------------------------------------------------
; _ScreenFXInit - Initialize screen effects
;
; INPUT:
;   &sfx = screen fx structure
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXInit &sfx
&lab    stz &sfx+SFX_SHAKEX
        stz &sfx+SFX_SHAKEY
        stz &sfx+SFX_SHAKEINT
        stz &sfx+SFX_SHAKEDUR
        stz &sfx+SFX_FLASHCOL
        stz &sfx+SFX_FLASHALPHA
        stz &sfx+SFX_FLASHDUR
        stz &sfx+SFX_FREEZE
        lda #$0100              ; Normal time
        sta &sfx+SFX_TIMESCALE
        stz &sfx+SFX_TIMEDUR
        stz &sfx+SFX_FLAGS
        MEND

;-----------------------------------------------------------
; _ScreenFXShake - Start screen shake
;
; INPUT:
;   &sfx = screen fx structure
;   A = intensity
;   X = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXShake &sfx
&lab    sta &sfx+SFX_SHAKEINT
        stx &sfx+SFX_SHAKEDUR
        lda &sfx+SFX_FLAGS
        ora #SFXF_SHAKING
        sta &sfx+SFX_FLAGS
        MEND

;-----------------------------------------------------------
; _ScreenFXFlash - Start screen flash
;
; INPUT:
;   &sfx = screen fx structure
;   A = color (palette index)
;   X = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXFlash &sfx
&lab    sta &sfx+SFX_FLASHCOL
        stx &sfx+SFX_FLASHDUR
        lda #$FF
        sta &sfx+SFX_FLASHALPHA
        lda &sfx+SFX_FLAGS
        ora #SFXF_FLASHING
        sta &sfx+SFX_FLAGS
        MEND

;-----------------------------------------------------------
; _ScreenFXFreeze - Freeze frame
;
; INPUT:
;   &sfx = screen fx structure
;   A = freeze duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXFreeze &sfx
&lab    sta &sfx+SFX_FREEZE
        lda &sfx+SFX_FLAGS
        ora #SFXF_FROZEN
        sta &sfx+SFX_FLAGS
        MEND

;-----------------------------------------------------------
; _ScreenFXSlowMo - Start slow motion
;
; INPUT:
;   &sfx = screen fx structure
;   A = time scale (8.8 fixed, $0080 = half speed)
;   X = duration (frames at normal speed)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXSlowMo &sfx
&lab    sta &sfx+SFX_TIMESCALE
        stx &sfx+SFX_TIMEDUR
        lda &sfx+SFX_FLAGS
        ora #SFXF_SLOWMO
        sta &sfx+SFX_FLAGS
        MEND

;-----------------------------------------------------------
; _ScreenFXUpdate - Update all screen effects
;
; INPUT:
;   &sfx = screen fx structure
;
; Call once per frame. Updates shake offsets, flash alpha,
; freeze timer, and time scale.
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXUpdate &sfx
&lab    ; Handle freeze
        lda &sfx+SFX_FLAGS
        and #SFXF_FROZEN
        beq @sfu_nofr
        lda &sfx+SFX_FREEZE
        beq @sfu_unfr
        dec a
        sta &sfx+SFX_FREEZE
        bra @sfu_done           ; Skip other updates when frozen
@sfu_unfr
        lda &sfx+SFX_FLAGS
        and #$FFFF-SFXF_FROZEN
        sta &sfx+SFX_FLAGS
@sfu_nofr
        ; Handle shake
        lda &sfx+SFX_FLAGS
        and #SFXF_SHAKING
        beq @sfu_noshk
        lda &sfx+SFX_SHAKEDUR
        beq @sfu_endshk
        dec a
        sta &sfx+SFX_SHAKEDUR
        ; Generate random shake offset
        ; (Simplified - would use PRNG)
        lda &sfx+SFX_SHAKEINT
        sta @sfu_t
        ; X = intensity * (random -1 to 1)
        ; Using frame counter as pseudo-random
        lda &sfx+SFX_SHAKEDUR
        and #$03
        beq @sfu_sx1
        cmp #1
        beq @sfu_sx2
        cmp #2
        beq @sfu_sx3
        lda @sfu_t
        eor #$FFFF
        inc a
        bra @sfu_sxd
@sfu_sx1 lda @sfu_t
        bra @sfu_sxd
@sfu_sx2 lda @sfu_t
        lsr a
        bra @sfu_sxd
@sfu_sx3 lda @sfu_t
        lsr a
        eor #$FFFF
        inc a
@sfu_sxd sta &sfx+SFX_SHAKEX
        ; Similar for Y
        lda &sfx+SFX_SHAKEDUR
        and #$06
        lsr a
        beq @sfu_sy1
        cmp #1
        beq @sfu_sy2
        cmp #2
        beq @sfu_sy3
        lda @sfu_t
        eor #$FFFF
        inc a
        bra @sfu_syd
@sfu_sy1 lda @sfu_t
        bra @sfu_syd
@sfu_sy2 lda @sfu_t
        lsr a
        eor #$FFFF
        inc a
        bra @sfu_syd
@sfu_sy3 lda @sfu_t
        lsr a
@sfu_syd sta &sfx+SFX_SHAKEY
        bra @sfu_flash
@sfu_endshk
        lda &sfx+SFX_FLAGS
        and #$FFFF-SFXF_SHAKING
        sta &sfx+SFX_FLAGS
        stz &sfx+SFX_SHAKEX
        stz &sfx+SFX_SHAKEY
@sfu_noshk
@sfu_flash
        ; Handle flash
        lda &sfx+SFX_FLAGS
        and #SFXF_FLASHING
        beq @sfu_noflsh
        lda &sfx+SFX_FLASHDUR
        beq @sfu_endflsh
        dec a
        sta &sfx+SFX_FLASHDUR
        ; Fade alpha
        lda &sfx+SFX_FLASHALPHA
        sec
        sbc #16                 ; Fade rate
        bcs @sfu_flok
        lda #0
@sfu_flok
        sta &sfx+SFX_FLASHALPHA
        bra @sfu_time
@sfu_endflsh
        lda &sfx+SFX_FLAGS
        and #$FFFF-SFXF_FLASHING
        sta &sfx+SFX_FLAGS
        stz &sfx+SFX_FLASHALPHA
@sfu_noflsh
@sfu_time
        ; Handle slow motion
        lda &sfx+SFX_FLAGS
        and #SFXF_SLOWMO
        beq @sfu_done
        lda &sfx+SFX_TIMEDUR
        beq @sfu_endtime
        dec a
        sta &sfx+SFX_TIMEDUR
        bra @sfu_done
@sfu_endtime
        lda &sfx+SFX_FLAGS
        and #$FFFF-SFXF_SLOWMO
        sta &sfx+SFX_FLAGS
        lda #$0100              ; Reset to normal time
        sta &sfx+SFX_TIMESCALE
@sfu_done
        bra @sfu_exit
@sfu_t  ds 2
@sfu_exit
        MEND

;-----------------------------------------------------------
; _ScreenFXGetShake - Get current shake offset
;
; INPUT:
;   &sfx = screen fx structure
;
; OUTPUT:
;   A = X offset (signed)
;   X = Y offset (signed)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXGetShake &sfx
&lab    lda &sfx+SFX_SHAKEX
        ldx &sfx+SFX_SHAKEY
        MEND

;-----------------------------------------------------------
; _ScreenFXGetFlash - Get current flash parameters
;
; INPUT:
;   &sfx = screen fx structure
;
; OUTPUT:
;   A = color
;   X = alpha (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXGetFlash &sfx
&lab    lda &sfx+SFX_FLASHCOL
        ldx &sfx+SFX_FLASHALPHA
        MEND

;-----------------------------------------------------------
; _ScreenFXIsFrozen - Check if frozen
;
; INPUT:
;   &sfx = screen fx structure
;
; OUTPUT:
;   Z = clear if frozen
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXIsFrozen &sfx
&lab    lda &sfx+SFX_FLAGS
        and #SFXF_FROZEN
        MEND

;-----------------------------------------------------------
; _ScreenFXGetTimeScale - Get current time scale
;
; INPUT:
;   &sfx = screen fx structure
;
; OUTPUT:
;   A = time scale (8.8 fixed)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXGetTimeScale &sfx
&lab    lda &sfx+SFX_TIMESCALE
        MEND

;-----------------------------------------------------------
; _ScreenFXClear - Clear all effects
;
; INPUT:
;   &sfx = screen fx structure
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXClear &sfx
&lab    _ScreenFXInit &sfx
        MEND

;-----------------------------------------------------------
; _ScreenFXHitPause - Common hit pause effect
;
; INPUT:
;   &sfx = screen fx structure
;
; Applies a short freeze + light shake for hit feedback.
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXHitPause &sfx
&lab    lda #3
        _ScreenFXFreeze &sfx
        lda #SFX_SHAKE_LIGHT
        ldx #8
        _ScreenFXShake &sfx
        MEND

;-----------------------------------------------------------
; _ScreenFXExplosion - Common explosion effect
;
; INPUT:
;   &sfx = screen fx structure
;
; Applies heavy shake + white flash.
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXExplosion &sfx
&lab    lda #SFX_SHAKE_HEAVY
        ldx #20
        _ScreenFXShake &sfx
        lda #$0F                ; White
        ldx #10
        _ScreenFXFlash &sfx
        MEND


