;-----------------------------------------------------------
; screenfx.macros.asm - Screen Effects System
; Part of the Rosetta Standard Library
;
; Provides screen-wide visual effects:
; - Screen shake
; - Flash/white out
; - Freeze frame
; - Fade to black/white
; - Letterboxing
;-----------------------------------------------------------

;-----------------------------------------------------------
; SCREEN EFFECT STRUCTURE
;
;   +0: Type (word)
;   +2: Duration (word, frames)
;   +4: Elapsed (word)
;   +6: Intensity (word)
;   +8: Param1 (word)
;  +10: Param2 (word)
;  +12: Flags (word)
;-----------------------------------------------------------

SCRFX_TYPE      equ 0
SCRFX_DURATION  equ 2
SCRFX_ELAPSED   equ 4
SCRFX_INTENSITY equ 6
SCRFX_PARAM1    equ 8
SCRFX_PARAM2    equ 10
SCRFX_FLAGS     equ 12
SCRFX_SIZE      equ 14

; Effect types
SCRFXT_NONE     equ 0
SCRFXT_SHAKE    equ 1
SCRFXT_FLASH    equ 2
SCRFXT_FREEZE   equ 3
SCRFXT_FADEIN   equ 4
SCRFXT_FADEOUT  equ 5
SCRFXT_LETTERBOX equ 6
SCRFXT_CHROMATIC equ 7          ; Chromatic aberration
SCRFXT_SLOWMO   equ 8

; Effect flags
SCRFXF_ACTIVE   equ $0001
SCRFXF_DONE     equ $0002
SCRFXF_LOOP     equ $0004

;-----------------------------------------------------------
; SCREEN FX MANAGER STRUCTURE
;
;   +0: Effects pointer (long)
;   +4: Max effects (word)
;   +6: Offset X (word, from shake)
;   +8: Offset Y (word, from shake)
;  +10: Flash alpha (word, 0-255)
;  +12: Flash color (word)
;  +14: Fade level (word, 0-255)
;  +16: Letterbox size (word, pixels)
;  +18: Time scale (word, 8.8 fixed)
;  +20: RNG state (word)
;  +22: Flags (word)
;-----------------------------------------------------------

SCRFXMGR_FX     equ 0
SCRFXMGR_MAX    equ 4
SCRFXMGR_OFFX   equ 6
SCRFXMGR_OFFY   equ 8
SCRFXMGR_FALPHA equ 10
SCRFXMGR_FCOLOR equ 12
SCRFXMGR_FADE   equ 14
SCRFXMGR_LBOX   equ 16
SCRFXMGR_TSCALE equ 18
SCRFXMGR_RNG    equ 20
SCRFXMGR_FLAGS  equ 22
SCRFXMGR_SIZE   equ 24

; Manager flags
SCRFXMGRF_ACTIVE equ $0001
SCRFXMGRF_FROZEN equ $0002
SCRFXMGRF_FADING equ $0004

;-----------------------------------------------------------
; _ScreenFXInit - Initialize screen effects manager
;
; INPUT:
;   &mgr = manager structure
;   &effects = effect array
;   &max = max concurrent effects
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXInit &mgr,&effects,&max
&lab    lda #<&effects
        sta &mgr+SCRFXMGR_FX
        lda #>&effects
        sta &mgr+SCRFXMGR_FX+2
        lda #&max
        sta &mgr+SCRFXMGR_MAX
        stz &mgr+SCRFXMGR_OFFX
        stz &mgr+SCRFXMGR_OFFY
        stz &mgr+SCRFXMGR_FALPHA
        lda #$0FFF              ; White
        sta &mgr+SCRFXMGR_FCOLOR
        stz &mgr+SCRFXMGR_FADE
        stz &mgr+SCRFXMGR_LBOX
        lda #$0100              ; 1.0x time
        sta &mgr+SCRFXMGR_TSCALE
        lda #$ACE1
        sta &mgr+SCRFXMGR_RNG
        lda #SCRFXMGRF_ACTIVE
        sta &mgr+SCRFXMGR_FLAGS
        ; Clear effects
        lda #&max
        sta @sfi_cnt
        ldy #0
@sfi_loop
        lda #SCRFXT_NONE
        sta [&mgr+SCRFXMGR_FX],y
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @sfi_cnt
        bne @sfi_loop
        bra @sfi_exit
@sfi_cnt ds 2
@sfi_exit
        MEND

;-----------------------------------------------------------
; _ScreenShake - Start screen shake
;
; INPUT:
;   &mgr = manager structure
;   A = intensity (pixels)
;   X = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenShake &mgr
&lab    sta @ss_int
        stx @ss_dur
        ; Find slot
        lda &mgr+SCRFXMGR_MAX
        sta @ss_cnt
        ldy #0
@ss_find
        sty @ss_off
        lda [&mgr+SCRFXMGR_FX],y
        beq @ss_found
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @ss_cnt
        bne @ss_find
        bra @ss_done
@ss_found
        lda #SCRFXT_SHAKE
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda @ss_dur
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #0
        sta [&mgr+SCRFXMGR_FX],y        ; Elapsed
        iny
        iny
        lda @ss_int
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #0
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #SCRFXF_ACTIVE
        sta [&mgr+SCRFXMGR_FX],y
@ss_done
        bra @ss_exit
@ss_int ds 2
@ss_dur ds 2
@ss_cnt ds 2
@ss_off ds 2
@ss_exit
        MEND

;-----------------------------------------------------------
; _ScreenFlash - Flash screen
;
; INPUT:
;   &mgr = manager structure
;   A = color (RGB)
;   X = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFlash &mgr
&lab    sta @sf_color
        stx @sf_dur
        sta &mgr+SCRFXMGR_FCOLOR
        ; Find slot
        lda &mgr+SCRFXMGR_MAX
        sta @sf_cnt
        ldy #0
@sf_find
        sty @sf_off
        lda [&mgr+SCRFXMGR_FX],y
        beq @sf_found
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @sf_cnt
        bne @sf_find
        bra @sf_done
@sf_found
        lda #SCRFXT_FLASH
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda @sf_dur
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #0
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #255                        ; Start at full
        sta [&mgr+SCRFXMGR_FX],y
        sta &mgr+SCRFXMGR_FALPHA
        iny
        iny
        lda @sf_color
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #0
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #SCRFXF_ACTIVE
        sta [&mgr+SCRFXMGR_FX],y
@sf_done
        bra @sf_exit
@sf_color ds 2
@sf_dur ds 2
@sf_cnt ds 2
@sf_off ds 2
@sf_exit
        MEND

;-----------------------------------------------------------
; _ScreenFreeze - Freeze frame effect
;
; INPUT:
;   &mgr = manager structure
;   A = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFreeze &mgr
&lab    sta @sfr_dur
        ; Find slot
        lda &mgr+SCRFXMGR_MAX
        sta @sfr_cnt
        ldy #0
@sfr_find
        sty @sfr_off
        lda [&mgr+SCRFXMGR_FX],y
        beq @sfr_found
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @sfr_cnt
        bne @sfr_find
        bra @sfr_done
@sfr_found
        lda #SCRFXT_FREEZE
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda @sfr_dur
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #0
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #SCRFXF_ACTIVE
        sta [&mgr+SCRFXMGR_FX],y
        lda &mgr+SCRFXMGR_FLAGS
        ora #SCRFXMGRF_FROZEN
        sta &mgr+SCRFXMGR_FLAGS
@sfr_done
        bra @sfr_exit
@sfr_dur ds 2
@sfr_cnt ds 2
@sfr_off ds 2
@sfr_exit
        MEND

;-----------------------------------------------------------
; _ScreenFadeOut - Fade to black
;
; INPUT:
;   &mgr = manager structure
;   A = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFadeOut &mgr
&lab    sta @sfo_dur
        ; Find slot
        lda &mgr+SCRFXMGR_MAX
        sta @sfo_cnt
        ldy #0
@sfo_find
        sty @sfo_off
        lda [&mgr+SCRFXMGR_FX],y
        beq @sfo_found
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @sfo_cnt
        bne @sfo_find
        bra @sfo_done
@sfo_found
        lda #SCRFXT_FADEOUT
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda @sfo_dur
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #0
        sta [&mgr+SCRFXMGR_FX],y
        sta &mgr+SCRFXMGR_FADE
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        sta [&mgr+SCRFXMGR_FX],y
        iny
        iny
        lda #SCRFXF_ACTIVE
        sta [&mgr+SCRFXMGR_FX],y
        lda &mgr+SCRFXMGR_FLAGS
        ora #SCRFXMGRF_FADING
        sta &mgr+SCRFXMGR_FLAGS
@sfo_done
        bra @sfo_exit
@sfo_dur ds 2
@sfo_cnt ds 2
@sfo_off ds 2
@sfo_exit
        MEND

;-----------------------------------------------------------
; _ScreenFXUpdate - Update all effects
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXUpdate &mgr
&lab    ; Reset shake offset
        stz &mgr+SCRFXMGR_OFFX
        stz &mgr+SCRFXMGR_OFFY
        ; Process effects
        lda &mgr+SCRFXMGR_MAX
        sta @sfu_cnt
        ldy #0
@sfu_loop
        sty @sfu_off
        lda [&mgr+SCRFXMGR_FX],y
        beq @sfu_next
        ; Check flags
        tya
        clc
        adc #SCRFX_FLAGS
        tay
        lda [&mgr+SCRFXMGR_FX],y
        and #SCRFXF_ACTIVE
        beq @sfu_next
        ; Get type
        ldy @sfu_off
        lda [&mgr+SCRFXMGR_FX],y
        cmp #SCRFXT_SHAKE
        beq @sfu_shake
        cmp #SCRFXT_FLASH
        beq @sfu_flash
        cmp #SCRFXT_FREEZE
        beq @sfu_freeze
        cmp #SCRFXT_FADEOUT
        beq @sfu_fadeout
        bra @sfu_advance
@sfu_shake
        ; Random offset based on intensity
        ldy @sfu_off
        tya
        clc
        adc #SCRFX_INTENSITY
        tay
        lda [&mgr+SCRFXMGR_FX],y
        sta @sfu_int
        ; Simple RNG
        lda &mgr+SCRFXMGR_RNG
        asl a
        eor &mgr+SCRFXMGR_RNG
        asl a
        asl a
        eor &mgr+SCRFXMGR_RNG
        asl a
        rol a
        eor &mgr+SCRFXMGR_RNG
        sta &mgr+SCRFXMGR_RNG
        ; Scale to intensity
        and @sfu_int
        sta @sfu_r
        lda &mgr+SCRFXMGR_RNG
        and #$8000
        beq @sfu_posx
        lda @sfu_r
        eor #$FFFF
        inc a
        sta @sfu_r
@sfu_posx
        lda @sfu_r
        sta &mgr+SCRFXMGR_OFFX
        ; Y offset
        lda &mgr+SCRFXMGR_RNG
        lsr a
        sta &mgr+SCRFXMGR_RNG
        and @sfu_int
        sta @sfu_r
        lda &mgr+SCRFXMGR_RNG
        and #$4000
        beq @sfu_posy
        lda @sfu_r
        eor #$FFFF
        inc a
        sta @sfu_r
@sfu_posy
        lda @sfu_r
        sta &mgr+SCRFXMGR_OFFY
        bra @sfu_advance
@sfu_flash
        ; Decrease alpha over time
        ldy @sfu_off
        iny
        iny
        lda [&mgr+SCRFXMGR_FX],y        ; Duration
        sta @sfu_dur
        iny
        iny
        lda [&mgr+SCRFXMGR_FX],y        ; Elapsed
        sta @sfu_elap
        ; Alpha = 255 * (1 - elapsed/duration)
        lda @sfu_dur
        sec
        sbc @sfu_elap
        ; Multiply by 255, divide by duration (simplified)
        xba                             ; *256 approx
        ldx @sfu_dur
        beq @sfu_fzero
        ; Simple divide
        stx @sfu_div
        stz @sfu_quot
@sfu_fdiv
        cmp @sfu_div
        bcc @sfu_fstore
        sec
        sbc @sfu_div
        inc @sfu_quot
        bra @sfu_fdiv
@sfu_fstore
        lda @sfu_quot
        sta &mgr+SCRFXMGR_FALPHA
        bra @sfu_advance
@sfu_fzero
        stz &mgr+SCRFXMGR_FALPHA
        bra @sfu_advance
@sfu_freeze
        ; Just count down, game should check IsFrozen
        bra @sfu_advance
@sfu_fadeout
        ; Increase fade level
        ldy @sfu_off
        iny
        iny
        lda [&mgr+SCRFXMGR_FX],y        ; Duration
        sta @sfu_dur
        iny
        iny
        lda [&mgr+SCRFXMGR_FX],y        ; Elapsed
        inc a
        sta @sfu_elap
        ; Fade = 255 * elapsed / duration
        xba
        ldx @sfu_dur
        beq @sfu_fomax
        stx @sfu_div
        stz @sfu_quot
@sfu_fodiv
        cmp @sfu_div
        bcc @sfu_fostore
        sec
        sbc @sfu_div
        inc @sfu_quot
        bra @sfu_fodiv
@sfu_fostore
        lda @sfu_quot
        cmp #255
        bcc @sfu_foset
@sfu_fomax
        lda #255
@sfu_foset
        sta &mgr+SCRFXMGR_FADE
@sfu_advance
        ; Increment elapsed
        ldy @sfu_off
        tya
        clc
        adc #SCRFX_ELAPSED
        tay
        lda [&mgr+SCRFXMGR_FX],y
        inc a
        sta [&mgr+SCRFXMGR_FX],y
        ; Check duration
        dey
        dey
        pha
        lda [&mgr+SCRFXMGR_FX],y
        sta @sfu_dur
        pla
        cmp @sfu_dur
        bcc @sfu_next
        ; Effect done
        ldy @sfu_off
        lda [&mgr+SCRFXMGR_FX],y
        sta @sfu_type
        lda #SCRFXT_NONE
        sta [&mgr+SCRFXMGR_FX],y
        ; Clear manager flags
        lda @sfu_type
        cmp #SCRFXT_FREEZE
        bne @sfu_chkfade
        lda &mgr+SCRFXMGR_FLAGS
        and #$FFFF-SCRFXMGRF_FROZEN
        sta &mgr+SCRFXMGR_FLAGS
@sfu_chkfade
        lda @sfu_type
        cmp #SCRFXT_FADEOUT
        bne @sfu_next
        lda &mgr+SCRFXMGR_FLAGS
        and #$FFFF-SCRFXMGRF_FADING
        sta &mgr+SCRFXMGR_FLAGS
@sfu_next
        ldy @sfu_off
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @sfu_cnt
        bne @sfu_loop
        bra @sfu_exit
@sfu_cnt ds 2
@sfu_off ds 2
@sfu_int ds 2
@sfu_r  ds 2
@sfu_dur ds 2
@sfu_elap ds 2
@sfu_div ds 2
@sfu_quot ds 2
@sfu_type ds 2
@sfu_exit
        MEND

;-----------------------------------------------------------
; _ScreenFXGetOffset - Get shake offset
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = X offset
;   X = Y offset
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXGetOffset &mgr
&lab    ldx &mgr+SCRFXMGR_OFFY
        lda &mgr+SCRFXMGR_OFFX
        MEND

;-----------------------------------------------------------
; _ScreenFXGetFade - Get fade level
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = fade level (0-255, 255=black)
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXGetFade &mgr
&lab    lda &mgr+SCRFXMGR_FADE
        MEND

;-----------------------------------------------------------
; _ScreenFXGetFlash - Get flash info
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = flash alpha (0-255)
;   X = flash color
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXGetFlash &mgr
&lab    ldx &mgr+SCRFXMGR_FCOLOR
        lda &mgr+SCRFXMGR_FALPHA
        MEND

;-----------------------------------------------------------
; _ScreenFXIsFrozen - Check if frozen
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if frozen
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXIsFrozen &mgr
&lab    lda &mgr+SCRFXMGR_FLAGS
        and #SCRFXMGRF_FROZEN
        MEND

;-----------------------------------------------------------
; _ScreenFXClear - Clear all effects
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ScreenFXClear &mgr
&lab    lda &mgr+SCRFXMGR_MAX
        sta @sfc_cnt
        ldy #0
@sfc_loop
        lda #SCRFXT_NONE
        sta [&mgr+SCRFXMGR_FX],y
        tya
        clc
        adc #SCRFX_SIZE
        tay
        dec @sfc_cnt
        bne @sfc_loop
        stz &mgr+SCRFXMGR_OFFX
        stz &mgr+SCRFXMGR_OFFY
        stz &mgr+SCRFXMGR_FALPHA
        stz &mgr+SCRFXMGR_FADE
        lda &mgr+SCRFXMGR_FLAGS
        and #$FFFF-SCRFXMGRF_FROZEN-SCRFXMGRF_FADING
        sta &mgr+SCRFXMGR_FLAGS
        bra @sfc_exit
@sfc_cnt ds 2
@sfc_exit
        MEND




