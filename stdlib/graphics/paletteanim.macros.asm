;-----------------------------------------------------------
; paletteanim.macros.asm - Palette Animation System
; Part of the Rosetta Standard Library
;
; Provides palette animation effects:
; - Color cycling
; - Gradient lerping
; - Flash effects
; - Day/night tinting
;-----------------------------------------------------------

;-----------------------------------------------------------
; PALETTE ANIM STRUCTURE
;
;   +0: Start index (word)
;   +2: End index (word)
;   +4: Speed (word, frames per step)
;   +6: Timer (word)
;   +8: Direction (word, 1=forward, -1=reverse)
;  +10: Mode (word)
;  +12: Param1 (word, mode-specific)
;  +14: Param2 (word)
;  +16: Flags (word)
;-----------------------------------------------------------

PALANIM_START   equ 0
PALANIM_END     equ 2
PALANIM_SPEED   equ 4
PALANIM_TIMER   equ 6
PALANIM_DIR     equ 8
PALANIM_MODE    equ 10
PALANIM_PARAM1  equ 12
PALANIM_PARAM2  equ 14
PALANIM_FLAGS   equ 16
PALANIM_SIZE    equ 18

; Animation modes
PALMODE_CYCLE   equ 0           ; Rotate colors
PALMODE_PINGPONG equ 1          ; Bounce back and forth
PALMODE_FADE    equ 2           ; Fade to target color
PALMODE_FLASH   equ 3           ; Flash then restore
PALMODE_GRADIENT equ 4          ; Interpolate between colors

; Animation flags
PALANIMF_ACTIVE equ $0001
PALANIMF_LOOP   equ $0002
PALANIMF_DONE   equ $0004

;-----------------------------------------------------------
; PALETTE MANAGER STRUCTURE
;
;   +0: Anims pointer (long)
;   +4: Anim count (word)
;   +6: Palette pointer (long, current palette)
;  +10: Base palette (long, original)
;  +14: Palette size (word, entries)
;  +16: Write callback (long)
;  +20: Flags (word)
;-----------------------------------------------------------

PALMGR_ANIMS    equ 0
PALMGR_COUNT    equ 4
PALMGR_PALETTE  equ 6
PALMGR_BASE     equ 10
PALMGR_PALSIZE  equ 14
PALMGR_WRITECB  equ 16
PALMGR_FLAGS    equ 20
PALMGR_SIZE     equ 22

;-----------------------------------------------------------
; _PaletteMgrInit - Initialize palette manager
;
; INPUT:
;   &mgr = manager structure
;   &anims = animation array
;   &count = max animations
;   &palette = working palette buffer
;   &base = base palette data
;   &palsize = palette entries (typically 16 or 256)
;-----------------------------------------------------------
        MACRO
&lab    _PaletteMgrInit &mgr,&anims,&count,&palette,&base,&palsize
&lab    lda #<&anims
        sta &mgr+PALMGR_ANIMS
        lda #>&anims
        sta &mgr+PALMGR_ANIMS+2
        lda #&count
        sta &mgr+PALMGR_COUNT
        lda #<&palette
        sta &mgr+PALMGR_PALETTE
        lda #>&palette
        sta &mgr+PALMGR_PALETTE+2
        lda #<&base
        sta &mgr+PALMGR_BASE
        lda #>&base
        sta &mgr+PALMGR_BASE+2
        lda #&palsize
        sta &mgr+PALMGR_PALSIZE
        stz &mgr+PALMGR_WRITECB
        stz &mgr+PALMGR_WRITECB+2
        lda #1
        sta &mgr+PALMGR_FLAGS
        ; Copy base to working
        lda #&palsize
        sta @pmi_cnt
        ldy #0
@pmi_copy
        lda [&mgr+PALMGR_BASE],y
        sta [&mgr+PALMGR_PALETTE],y
        iny
        iny
        dec @pmi_cnt
        bne @pmi_copy
        ; Clear animations
        lda #&count
        sta @pmi_cnt
        ldy #PALANIM_FLAGS
@pmi_aloop
        lda #0
        sta [&mgr+PALMGR_ANIMS],y
        tya
        clc
        adc #PALANIM_SIZE
        tay
        dec @pmi_cnt
        bne @pmi_aloop
        bra @pmi_exit
@pmi_cnt ds 2
@pmi_exit
        MEND

;-----------------------------------------------------------
; _PaletteStartCycle - Start color cycling
;
; INPUT:
;   &mgr = manager structure
;   A = start palette index
;   X = end palette index
;   Y = speed (frames per step)
;
; OUTPUT:
;   A = animation slot ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _PaletteStartCycle &mgr
&lab    sta @psc_start
        stx @psc_end
        sty @psc_speed
        ; Find free slot
        lda &mgr+PALMGR_COUNT
        sta @psc_cnt
        ldy #0
        ldx #0
@psc_find
        sty @psc_off
        stx @psc_idx
        tya
        clc
        adc #PALANIM_FLAGS
        tay
        lda [&mgr+PALMGR_ANIMS],y
        and #PALANIMF_ACTIVE
        beq @psc_found
        ldy @psc_off
        tya
        clc
        adc #PALANIM_SIZE
        tay
        ldx @psc_idx
        inx
        dec @psc_cnt
        bne @psc_find
        lda #$FFFF
        bra @psc_done
@psc_found
        ; Initialize animation
        ldy @psc_off
        lda @psc_start
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda @psc_end
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda @psc_speed
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        sta [&mgr+PALMGR_ANIMS],y       ; Timer = speed
        iny
        iny
        lda #1
        sta [&mgr+PALMGR_ANIMS],y       ; Direction
        iny
        iny
        lda #PALMODE_CYCLE
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda #0
        sta [&mgr+PALMGR_ANIMS],y       ; Param1
        iny
        iny
        sta [&mgr+PALMGR_ANIMS],y       ; Param2
        iny
        iny
        lda #PALANIMF_ACTIVE+PALANIMF_LOOP
        sta [&mgr+PALMGR_ANIMS],y
        lda @psc_idx
@psc_done
        bra @psc_exit
@psc_start ds 2
@psc_end ds 2
@psc_speed ds 2
@psc_cnt ds 2
@psc_off ds 2
@psc_idx ds 2
@psc_exit
        MEND

;-----------------------------------------------------------
; _PaletteStartFlash - Flash palette range
;
; INPUT:
;   &mgr = manager structure
;   A = start palette index
;   X = end palette index
;   Y = flash color (RGB)
;
; OUTPUT:
;   A = animation slot
;-----------------------------------------------------------
        MACRO
&lab    _PaletteStartFlash &mgr
&lab    sta @psf_start
        stx @psf_end
        sty @psf_color
        ; Find free slot
        lda &mgr+PALMGR_COUNT
        sta @psf_cnt
        ldy #0
        ldx #0
@psf_find
        sty @psf_off
        stx @psf_idx
        tya
        clc
        adc #PALANIM_FLAGS
        tay
        lda [&mgr+PALMGR_ANIMS],y
        and #PALANIMF_ACTIVE
        beq @psf_found
        ldy @psf_off
        tya
        clc
        adc #PALANIM_SIZE
        tay
        ldx @psf_idx
        inx
        dec @psf_cnt
        bne @psf_find
        lda #$FFFF
        bra @psf_done
@psf_found
        ; Set to flash color immediately
        lda @psf_start
        sta @psf_i
@psf_setloop
        lda @psf_i
        cmp @psf_end
        bcs @psf_setup
        asl a
        tay
        lda @psf_color
        sta [&mgr+PALMGR_PALETTE],y
        inc @psf_i
        bra @psf_setloop
@psf_setup
        ; Initialize animation
        ldy @psf_off
        lda @psf_start
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda @psf_end
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda #8                  ; Flash duration
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda #1
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda #PALMODE_FLASH
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda @psf_color
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda #0
        sta [&mgr+PALMGR_ANIMS],y
        iny
        iny
        lda #PALANIMF_ACTIVE
        sta [&mgr+PALMGR_ANIMS],y
        lda @psf_idx
@psf_done
        bra @psf_exit
@psf_start ds 2
@psf_end ds 2
@psf_color ds 2
@psf_cnt ds 2
@psf_off ds 2
@psf_idx ds 2
@psf_i  ds 2
@psf_exit
        MEND

;-----------------------------------------------------------
; _PaletteUpdate - Update all palette animations
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _PaletteUpdate &mgr
&lab    lda &mgr+PALMGR_COUNT
        sta @pu_cnt
        ldy #0
@pu_loop
        sty @pu_off
        ; Check active
        tya
        clc
        adc #PALANIM_FLAGS
        tay
        lda [&mgr+PALMGR_ANIMS],y
        and #PALANIMF_ACTIVE
        beq @pu_next
        ; Check done
        lda [&mgr+PALMGR_ANIMS],y
        and #PALANIMF_DONE
        bne @pu_next
        ; Decrement timer
        ldy @pu_off
        tya
        clc
        adc #PALANIM_TIMER
        tay
        lda [&mgr+PALMGR_ANIMS],y
        dec a
        sta [&mgr+PALMGR_ANIMS],y
        bne @pu_next
        ; Timer expired, do animation step
        ; Reset timer
        dey
        dey
        lda [&mgr+PALMGR_ANIMS],y       ; Speed
        iny
        iny
        sta [&mgr+PALMGR_ANIMS],y
        ; Get mode
        ldy @pu_off
        tya
        clc
        adc #PALANIM_MODE
        tay
        lda [&mgr+PALMGR_ANIMS],y
        cmp #PALMODE_CYCLE
        beq @pu_cycle
        cmp #PALMODE_FLASH
        beq @pu_flash
        bra @pu_next
@pu_cycle
        ; Rotate colors
        ldy @pu_off
        lda [&mgr+PALMGR_ANIMS],y       ; Start
        sta @pu_start
        iny
        iny
        lda [&mgr+PALMGR_ANIMS],y       ; End
        sta @pu_end
        ; Save first color
        lda @pu_start
        asl a
        tay
        lda [&mgr+PALMGR_PALETTE],y
        sta @pu_temp
        ; Shift colors
        lda @pu_start
@pu_cshift
        cmp @pu_end
        bcs @pu_cwrap
        asl a
        tay
        iny
        iny
        lda [&mgr+PALMGR_PALETTE],y
        dey
        dey
        sta [&mgr+PALMGR_PALETTE],y
        tya
        lsr a
        inc a
        bra @pu_cshift
@pu_cwrap
        ; Put saved at end
        lda @pu_end
        dec a
        asl a
        tay
        lda @pu_temp
        sta [&mgr+PALMGR_PALETTE],y
        bra @pu_next
@pu_flash
        ; Restore original colors
        ldy @pu_off
        lda [&mgr+PALMGR_ANIMS],y
        sta @pu_start
        iny
        iny
        lda [&mgr+PALMGR_ANIMS],y
        sta @pu_end
        lda @pu_start
@pu_frestore
        cmp @pu_end
        bcs @pu_fdone
        sta @pu_i
        asl a
        tay
        lda [&mgr+PALMGR_BASE],y
        sta [&mgr+PALMGR_PALETTE],y
        lda @pu_i
        inc a
        bra @pu_frestore
@pu_fdone
        ; Mark done
        ldy @pu_off
        tya
        clc
        adc #PALANIM_FLAGS
        tay
        lda [&mgr+PALMGR_ANIMS],y
        ora #PALANIMF_DONE
        and #$FFFF-PALANIMF_ACTIVE
        sta [&mgr+PALMGR_ANIMS],y
@pu_next
        ldy @pu_off
        tya
        clc
        adc #PALANIM_SIZE
        tay
        dec @pu_cnt
        bne @pu_loop
        ; Call write callback if set
        lda &mgr+PALMGR_WRITECB+2
        ora &mgr+PALMGR_WRITECB
        beq @pu_done
        jsr @pu_cb
@pu_done
        bra @pu_exit
@pu_cb  jml [&mgr+PALMGR_WRITECB]
@pu_exit
        bra @pu_end
@pu_cnt ds 2
@pu_off ds 2
@pu_start ds 2
@pu_end ds 2
@pu_temp ds 2
@pu_i   ds 2
@pu_end
        MEND

;-----------------------------------------------------------
; _PaletteStop - Stop an animation
;
; INPUT:
;   &mgr = manager structure
;   A = animation slot
;-----------------------------------------------------------
        MACRO
&lab    _PaletteStop &mgr
&lab    asl a
        sta @ps_off
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @ps_off             ; *18
        clc
        adc #PALANIM_FLAGS
        tay
        lda #0
        sta [&mgr+PALMGR_ANIMS],y
        bra @ps_exit
@ps_off ds 2
@ps_exit
        MEND

;-----------------------------------------------------------
; _PaletteSetCallback - Set write callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback to write palette to hardware
;-----------------------------------------------------------
        MACRO
&lab    _PaletteSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+PALMGR_WRITECB
        lda #>&callback
        sta &mgr+PALMGR_WRITECB+2
        MEND

;-----------------------------------------------------------
; _PaletteReset - Reset to base palette
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _PaletteReset &mgr
&lab    lda &mgr+PALMGR_PALSIZE
        sta @pr_cnt
        ldy #0
@pr_loop
        lda [&mgr+PALMGR_BASE],y
        sta [&mgr+PALMGR_PALETTE],y
        iny
        iny
        dec @pr_cnt
        bne @pr_loop
        bra @pr_exit
@pr_cnt ds 2
@pr_exit
        MEND




