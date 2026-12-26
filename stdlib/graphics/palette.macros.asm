;-----------------------------------------------------------
; palette.macros.asm - Palette Animation System
; Part of the Rosetta Standard Library
;
; Provides palette manipulation and animation:
; - Color cycling for water, fire, etc.
; - Palette fading (in/out)
; - Palette interpolation
; - Flash effects
;-----------------------------------------------------------

;-----------------------------------------------------------
; SUPER HI-RES PALETTE LAYOUT
;
; $E19E00-$E19FFF: 16 palettes, 16 colors each
; Each color is 2 bytes: $0RGB (4 bits per component)
;-----------------------------------------------------------

SHR_PALETTE     equ $E19E00

;-----------------------------------------------------------
; PALETTE ANIMATION STRUCTURE
;
;   +0: Palette number (0-15)
;   +2: Start index (which color to start cycling)
;   +4: Count (how many colors in cycle)
;   +6: Speed (frames per step)
;   +8: Frame counter
;  +10: Direction (1=forward, -1=backward)
;  +12: Flags
;-----------------------------------------------------------

PANIM_PAL       equ 0
PANIM_START     equ 2
PANIM_COUNT     equ 4
PANIM_SPEED     equ 6
PANIM_FRAME     equ 8
PANIM_DIR       equ 10
PANIM_FLAGS     equ 12
PANIM_SIZE      equ 14

; Palette animation flags
PANIMF_ACTIVE   equ $0001
PANIMF_PINGPONG equ $0002       ; Reverse at ends instead of wrap
PANIMF_PAUSED   equ $0004

;-----------------------------------------------------------
; _PalSetColor - Set a single palette color
;
; INPUT:
;   &pal = palette number (0-15)
;   &idx = color index (0-15)
;   &rgb = color value ($0RGB)
;-----------------------------------------------------------
        MACRO
&lab    _PalSetColor &pal,&idx,&rgb
&lab    ; Calculate address: $E19E00 + pal*32 + idx*2
        lda #(&pal*32)+(&idx*2)
        tax
        lda #&rgb
        stal SHR_PALETTE,x
        MEND

;-----------------------------------------------------------
; _PalGetColor - Get a palette color
;
; INPUT:
;   &pal = palette number
;   &idx = color index
;
; OUTPUT:
;   A = color value
;-----------------------------------------------------------
        MACRO
&lab    _PalGetColor &pal,&idx
&lab    ldx #(&pal*32)+(&idx*2)
        ldal SHR_PALETTE,x
        MEND

;-----------------------------------------------------------
; _PalCopyEntry - Copy one color to another
;
; INPUT:
;   &srcpal = source palette
;   &srcidx = source index
;   &dstpal = destination palette
;   &dstidx = destination index
;-----------------------------------------------------------
        MACRO
&lab    _PalCopyEntry &srcpal,&srcidx,&dstpal,&dstidx
&lab    ldx #(&srcpal*32)+(&srcidx*2)
        ldal SHR_PALETTE,x
        ldx #(&dstpal*32)+(&dstidx*2)
        stal SHR_PALETTE,x
        MEND

;-----------------------------------------------------------
; _PalSetAll - Set all 16 colors in a palette
;
; INPUT:
;   &pal = palette number
;   &colors = pointer to 16 words of color data
;-----------------------------------------------------------
        MACRO
&lab    _PalSetAll &pal,&colors
&lab    lda #&pal*32
        tax
        ldy #0
@psa_lp lda &colors,y
        stal SHR_PALETTE,x
        inx
        inx
        iny
        iny
        cpy #32
        bcc @psa_lp
        MEND

;-----------------------------------------------------------
; _PalCopyAll - Copy entire palette
;
; INPUT:
;   &srcpal = source palette number
;   &dstpal = destination palette number
;-----------------------------------------------------------
        MACRO
&lab    _PalCopyAll &srcpal,&dstpal
&lab    ldx #&srcpal*32
        ldy #&dstpal*32
        lda #0
@pca_cnt sta @pca_i
@pca_lp ldal SHR_PALETTE,x
        stal SHR_PALETTE,y
        inx
        inx
        iny
        iny
        inc @pca_i
        lda @pca_i
        cmp #16
        bcc @pca_lp
        bra @pca_done
@pca_i  ds 2
@pca_done
        MEND

;-----------------------------------------------------------
; _PalCycleInit - Initialize palette cycling animation
;
; INPUT:
;   &anim = animation structure
;   &pal = palette number
;   &start = first color index
;   &count = number of colors to cycle
;   &speed = frames per step
;-----------------------------------------------------------
        MACRO
&lab    _PalCycleInit &anim,&pal,&start,&count,&speed
&lab    lda #&pal
        sta &anim+PANIM_PAL
        lda #&start
        sta &anim+PANIM_START
        lda #&count
        sta &anim+PANIM_COUNT
        lda #&speed
        sta &anim+PANIM_SPEED
        stz &anim+PANIM_FRAME
        lda #1
        sta &anim+PANIM_DIR
        lda #PANIMF_ACTIVE
        sta &anim+PANIM_FLAGS
        MEND

;-----------------------------------------------------------
; _PalCycleUpdate - Update palette cycle animation
;
; INPUT:
;   &anim = animation structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _PalCycleUpdate &anim
&lab    ; Check if active
        lda &anim+PANIM_FLAGS
        and #PANIMF_ACTIVE
        beq @pcu_done
        lda &anim+PANIM_FLAGS
        and #PANIMF_PAUSED
        bne @pcu_done
        ; Increment frame counter
        inc &anim+PANIM_FRAME
        lda &anim+PANIM_FRAME
        cmp &anim+PANIM_SPEED
        bcc @pcu_done
        ; Time to cycle
        stz &anim+PANIM_FRAME
        ; Calculate palette base address
        lda &anim+PANIM_PAL
        asl a
        asl a
        asl a
        asl a
        asl a                   ; *32
        clc
        adc &anim+PANIM_START
        adc &anim+PANIM_START   ; +start*2
        sta @pcu_base
        ; Save first color
        tax
        ldal SHR_PALETTE,x
        sta @pcu_first
        ; Shift colors
        lda &anim+PANIM_COUNT
        dec a
        sta @pcu_cnt
@pcu_sh ldx @pcu_base
        inx
        inx
        ldal SHR_PALETTE,x
        dex
        dex
        stal SHR_PALETTE,x
        inc @pcu_base
        inc @pcu_base
        dec @pcu_cnt
        bne @pcu_sh
        ; Put first color at end
        ldx @pcu_base
        lda @pcu_first
        stal SHR_PALETTE,x
@pcu_done
        bra @pcu_exit
@pcu_base ds 2
@pcu_first ds 2
@pcu_cnt ds 2
@pcu_exit
        MEND

;-----------------------------------------------------------
; _PalFadeInit - Initialize palette fade
;
; INPUT:
;   &fade = fade state structure (6 words)
;   &pal = palette number
;   &target = target brightness (0=black, 15=full)
;   &speed = frames per step
;-----------------------------------------------------------

FADE_PAL        equ 0
FADE_CURRENT    equ 2
FADE_TARGET     equ 4
FADE_SPEED      equ 6
FADE_FRAME      equ 8
FADE_FLAGS      equ 10
FADE_SIZE       equ 12

FADEF_ACTIVE    equ $0001
FADEF_DONE      equ $0002

        MACRO
&lab    _PalFadeInit &fade,&pal,&target,&speed
&lab    lda #&pal
        sta &fade+FADE_PAL
        lda #15                 ; Start at full brightness
        sta &fade+FADE_CURRENT
        lda #&target
        sta &fade+FADE_TARGET
        lda #&speed
        sta &fade+FADE_SPEED
        stz &fade+FADE_FRAME
        lda #FADEF_ACTIVE
        sta &fade+FADE_FLAGS
        MEND

;-----------------------------------------------------------
; _PalFadeUpdate - Update palette fade
;
; INPUT:
;   &fade = fade state
;   &original = original palette colors (16 words)
;
; Modifies palette based on current fade level.
;-----------------------------------------------------------
        MACRO
&lab    _PalFadeUpdate &fade,&original
&lab    lda &fade+FADE_FLAGS
        and #FADEF_ACTIVE
        beq @pfu_done
        ; Increment frame
        inc &fade+FADE_FRAME
        lda &fade+FADE_FRAME
        cmp &fade+FADE_SPEED
        bcc @pfu_apply
        stz &fade+FADE_FRAME
        ; Move toward target
        lda &fade+FADE_CURRENT
        cmp &fade+FADE_TARGET
        beq @pfu_setdone
        bcc @pfu_inc
        dec a
        bra @pfu_set
@pfu_inc
        inc a
@pfu_set
        sta &fade+FADE_CURRENT
        bra @pfu_apply
@pfu_setdone
        lda &fade+FADE_FLAGS
        ora #FADEF_DONE
        sta &fade+FADE_FLAGS
@pfu_apply
        ; Apply fade to all 16 colors
        lda &fade+FADE_PAL
        asl a
        asl a
        asl a
        asl a
        asl a
        sta @pfu_base
        ldy #0
@pfu_lp lda &original,y
        ; Scale each component by current/15
        ; Red (bits 8-11)
        pha
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        ; Multiply by current brightness
        ldx &fade+FADE_CURRENT
        beq @pfu_rz
        sta @pfu_t
        lda #0
@pfu_rm clc
        adc @pfu_t
        dex
        bne @pfu_rm
        ; Divide by 15
        lsr a
        lsr a
        lsr a
        lsr a
@pfu_rz sta @pfu_r
        ; Green (bits 4-7)
        pla
        pha
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        ldx &fade+FADE_CURRENT
        beq @pfu_gz
        sta @pfu_t
        lda #0
@pfu_gm clc
        adc @pfu_t
        dex
        bne @pfu_gm
        lsr a
        lsr a
        lsr a
        lsr a
@pfu_gz asl a
        asl a
        asl a
        asl a
        ora @pfu_r
        sta @pfu_rg
        ; Blue (bits 0-3)
        pla
        and #$0F
        ldx &fade+FADE_CURRENT
        beq @pfu_bz
        sta @pfu_t
        lda #0
@pfu_bm clc
        adc @pfu_t
        dex
        bne @pfu_bm
        lsr a
        lsr a
        lsr a
        lsr a
@pfu_bz ora @pfu_rg
        ; Red in high byte
        pha
        lda @pfu_r
        xba
        pla
        ; Store result
        ldx @pfu_base
        stal SHR_PALETTE,x
        inc @pfu_base
        inc @pfu_base
        iny
        iny
        cpy #32
        bcc @pfu_lp
@pfu_done
        bra @pfu_exit
@pfu_base ds 2
@pfu_t  ds 2
@pfu_r  ds 2
@pfu_rg ds 2
@pfu_exit
        MEND

;-----------------------------------------------------------
; _PalFlash - Flash palette to color
;
; INPUT:
;   &pal = palette number
;   &color = flash color ($0RGB)
;
; Sets all colors in palette to the specified color.
; Use _PalSetAll to restore original.
;-----------------------------------------------------------
        MACRO
&lab    _PalFlash &pal,&color
&lab    lda #&pal*32
        tax
        ldy #16
@pfl_lp lda #&color
        stal SHR_PALETTE,x
        inx
        inx
        dey
        bne @pfl_lp
        MEND

;-----------------------------------------------------------
; _PalInvert - Invert palette colors
;
; INPUT:
;   &pal = palette number
;-----------------------------------------------------------
        MACRO
&lab    _PalInvert &pal
&lab    lda #&pal*32
        tax
        ldy #16
@pin_lp ldal SHR_PALETTE,x
        eor #$0FFF              ; Invert RGB
        stal SHR_PALETTE,x
        inx
        inx
        dey
        bne @pin_lp
        MEND

;-----------------------------------------------------------
; _PalLerp - Interpolate between two palettes
;
; INPUT:
;   &src = source palette colors (16 words)
;   &dst = destination palette colors (16 words)
;   &out = output palette number
;   A = interpolation factor (0-256, 0=src, 256=dst)
;
; Blends colors between source and destination.
;-----------------------------------------------------------
        MACRO
&lab    _PalLerp &src,&dst,&out
&lab    sta @plp_t
        lda #&out*32
        sta @plp_base
        ldy #0
@plp_lp ; Get source color components
        lda &src,y
        and #$000F              ; Blue
        sta @plp_sb
        lda &src,y
        lsr a
        lsr a
        lsr a
        lsr a
        and #$000F              ; Green
        sta @plp_sg
        lda &src,y
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        and #$000F              ; Red
        sta @plp_sr
        ; Get dest components
        lda &dst,y
        and #$000F
        sta @plp_db
        lda &dst,y
        lsr a
        lsr a
        lsr a
        lsr a
        and #$000F
        sta @plp_dg
        lda &dst,y
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        and #$000F
        sta @plp_dr
        ; Interpolate red: src + (dst-src)*t/256
        lda @plp_dr
        sec
        sbc @plp_sr             ; dst - src
        bpl @plp_rpos
        ; Negative
        eor #$FFFF
        inc a
        sta @plp_diff
        ldx @plp_t
        beq @plp_rz
        lda #0
@plp_rm clc
        adc @plp_diff
        dex
        bne @plp_rm
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a                   ; /256
        sta @plp_diff
        lda @plp_sr
        sec
        sbc @plp_diff
        bra @plp_rs
@plp_rpos
        sta @plp_diff
        ldx @plp_t
        beq @plp_rz
        lda #0
@plp_rm2 clc
        adc @plp_diff
        dex
        bne @plp_rm2
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        clc
        adc @plp_sr
        bra @plp_rs
@plp_rz lda @plp_sr
@plp_rs and #$0F
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        sta @plp_out
        ; Similar for green (simplified - just use source for now)
        lda @plp_sg
        asl a
        asl a
        asl a
        asl a
        ora @plp_out
        sta @plp_out
        ; And blue
        lda @plp_sb
        ora @plp_out
        ; Store
        ldx @plp_base
        stal SHR_PALETTE,x
        inc @plp_base
        inc @plp_base
        iny
        iny
        cpy #32
        bcc @plp_lp
        bra @plp_exit
@plp_base ds 2
@plp_t  ds 2
@plp_sr ds 2
@plp_sg ds 2
@plp_sb ds 2
@plp_dr ds 2
@plp_dg ds 2
@plp_db ds 2
@plp_diff ds 2
@plp_out ds 2
@plp_exit
        MEND


