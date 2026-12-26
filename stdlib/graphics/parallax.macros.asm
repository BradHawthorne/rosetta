;-----------------------------------------------------------
; parallax.macros.asm - Parallax Scrolling System
; Part of the Rosetta Standard Library
;
; Provides multi-layer parallax scrolling:
; - Multiple background layers
; - Variable scroll speeds
; - Auto-scroll support
; - Seamless wrapping
;-----------------------------------------------------------

;-----------------------------------------------------------
; PARALLAX LAYER STRUCTURE
;
;   +0: Data pointer (long, image data)
;   +4: Width (word, in pixels)
;   +6: Height (word, in pixels)
;   +8: Speed X (word, 8.8 fixed, relative to camera)
;  +10: Speed Y (word, 8.8 fixed)
;  +12: Offset X (word, 8.8 fixed, current position)
;  +14: Offset Y (word, 8.8 fixed)
;  +16: Auto X (word, 8.8 fixed, per-frame auto-scroll)
;  +18: Auto Y (word, 8.8 fixed)
;  +20: Screen Y (word, vertical position on screen)
;  +22: Flags (word)
;-----------------------------------------------------------

PLAX_DATA       equ 0
PLAX_WIDTH      equ 4
PLAX_HEIGHT     equ 6
PLAX_SPEEDX     equ 8
PLAX_SPEEDY     equ 10
PLAX_OFFX       equ 12
PLAX_OFFY       equ 14
PLAX_AUTOX      equ 16
PLAX_AUTOY      equ 18
PLAX_SCREENY    equ 20
PLAX_FLAGS      equ 22
PLAX_SIZE       equ 24

; Layer flags
PLAXF_ACTIVE    equ $0001
PLAXF_WRAPX     equ $0002       ; Wrap horizontally
PLAXF_WRAPY     equ $0004       ; Wrap vertically
PLAXF_AUTO      equ $0008       ; Auto-scroll enabled
PLAXF_VISIBLE   equ $0010

;-----------------------------------------------------------
; PARALLAX MANAGER STRUCTURE
;
;   +0: Layers pointer (long)
;   +4: Layer count (word)
;   +6: Camera X (word, 8.8 fixed)
;   +8: Camera Y (word, 8.8 fixed)
;  +10: Last camera X (word)
;  +12: Last camera Y (word)
;  +14: Draw callback (long)
;  +18: Screen width (word)
;  +20: Screen height (word)
;  +22: Flags (word)
;-----------------------------------------------------------

PLAXMGR_LAYERS  equ 0
PLAXMGR_COUNT   equ 4
PLAXMGR_CAMX    equ 6
PLAXMGR_CAMY    equ 8
PLAXMGR_LASTX   equ 10
PLAXMGR_LASTY   equ 12
PLAXMGR_DRAWCB  equ 14
PLAXMGR_SCRW    equ 18
PLAXMGR_SCRH    equ 20
PLAXMGR_FLAGS   equ 22
PLAXMGR_SIZE    equ 24

; Manager flags
PLAXMGRF_ACTIVE equ $0001

;-----------------------------------------------------------
; _ParallaxInit - Initialize parallax manager
;
; INPUT:
;   &mgr = manager structure
;   &layers = layer array
;   &count = number of layers
;   &scrw = screen width
;   &scrh = screen height
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxInit &mgr,&layers,&count,&scrw,&scrh
&lab    lda #<&layers
        sta &mgr+PLAXMGR_LAYERS
        lda #>&layers
        sta &mgr+PLAXMGR_LAYERS+2
        lda #&count
        sta &mgr+PLAXMGR_COUNT
        stz &mgr+PLAXMGR_CAMX
        stz &mgr+PLAXMGR_CAMY
        stz &mgr+PLAXMGR_LASTX
        stz &mgr+PLAXMGR_LASTY
        stz &mgr+PLAXMGR_DRAWCB
        stz &mgr+PLAXMGR_DRAWCB+2
        lda #&scrw
        sta &mgr+PLAXMGR_SCRW
        lda #&scrh
        sta &mgr+PLAXMGR_SCRH
        lda #PLAXMGRF_ACTIVE
        sta &mgr+PLAXMGR_FLAGS
        ; Initialize layers
        lda #&count
        sta @pi_cnt
        ldy #PLAX_FLAGS
@pi_loop
        lda #PLAXF_ACTIVE+PLAXF_WRAPX+PLAXF_VISIBLE
        sta [&mgr+PLAXMGR_LAYERS],y
        ; Clear offsets
        dey
        dey
        dey
        dey
        dey
        dey
        dey
        dey
        dey
        dey                     ; Y = PLAX_OFFX
        lda #0
        sta [&mgr+PLAXMGR_LAYERS],y
        iny
        iny
        sta [&mgr+PLAXMGR_LAYERS],y     ; OFFY
        iny
        iny
        sta [&mgr+PLAXMGR_LAYERS],y     ; AUTOX
        iny
        iny
        sta [&mgr+PLAXMGR_LAYERS],y     ; AUTOY
        ; Next layer
        tya
        clc
        adc #6                  ; To next PLAX_FLAGS
        tay
        dec @pi_cnt
        bne @pi_loop
        bra @pi_exit
@pi_cnt ds 2
@pi_exit
        MEND

;-----------------------------------------------------------
; _ParallaxSetCamera - Set camera position
;
; INPUT:
;   &mgr = manager structure
;   A = camera X (8.8 fixed)
;   X = camera Y (8.8 fixed)
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxSetCamera &mgr
&lab    pha
        lda &mgr+PLAXMGR_CAMX
        sta &mgr+PLAXMGR_LASTX
        lda &mgr+PLAXMGR_CAMY
        sta &mgr+PLAXMGR_LASTY
        pla
        sta &mgr+PLAXMGR_CAMX
        stx &mgr+PLAXMGR_CAMY
        MEND

;-----------------------------------------------------------
; _ParallaxSetDrawCallback - Set layer draw callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = draw callback (A=layer idx, X=x, Y=y)
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxSetDrawCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+PLAXMGR_DRAWCB
        lda #>&callback
        sta &mgr+PLAXMGR_DRAWCB+2
        MEND

;-----------------------------------------------------------
; _ParallaxUpdate - Update parallax positions
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxUpdate &mgr
&lab    ; Calculate camera delta
        lda &mgr+PLAXMGR_CAMX
        sec
        sbc &mgr+PLAXMGR_LASTX
        sta @pu_dx
        lda &mgr+PLAXMGR_CAMY
        sec
        sbc &mgr+PLAXMGR_LASTY
        sta @pu_dy
        ; Update each layer
        lda &mgr+PLAXMGR_COUNT
        sta @pu_cnt
        ldy #0
        ldx #0
@pu_loop
        sty @pu_off
        stx @pu_idx
        ; Check active
        tya
        clc
        adc #PLAX_FLAGS
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        and #PLAXF_ACTIVE
        beq @pu_next
        ; Apply camera movement scaled by speed
        ldy @pu_off
        tya
        clc
        adc #PLAX_SPEEDX
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        sta @pu_spdx
        iny
        iny
        lda [&mgr+PLAXMGR_LAYERS],y
        sta @pu_spdy
        ; Calculate: offset += delta * speed / 256
        lda @pu_dx
        sta @pu_prod
        lda @pu_spdx
        jsr @pu_mul
        sta @pu_addx
        lda @pu_dy
        sta @pu_prod
        lda @pu_spdy
        jsr @pu_mul
        sta @pu_addy
        ; Add auto-scroll
        ldy @pu_off
        tya
        clc
        adc #PLAX_FLAGS
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        and #PLAXF_AUTO
        beq @pu_nonauto
        ldy @pu_off
        tya
        clc
        adc #PLAX_AUTOX
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        clc
        adc @pu_addx
        sta @pu_addx
        iny
        iny
        lda [&mgr+PLAXMGR_LAYERS],y
        clc
        adc @pu_addy
        sta @pu_addy
@pu_nonauto
        ; Update offsets
        ldy @pu_off
        tya
        clc
        adc #PLAX_OFFX
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        clc
        adc @pu_addx
        sta @pu_newx
        sta [&mgr+PLAXMGR_LAYERS],y
        iny
        iny
        lda [&mgr+PLAXMGR_LAYERS],y
        clc
        adc @pu_addy
        sta @pu_newy
        sta [&mgr+PLAXMGR_LAYERS],y
        ; Handle wrapping
        ldy @pu_off
        tya
        clc
        adc #PLAX_FLAGS
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        and #PLAXF_WRAPX
        beq @pu_nowrapx
        ; Get width for wrapping
        ldy @pu_off
        tya
        clc
        adc #PLAX_WIDTH
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        xba                     ; *256 for fixed point
        sta @pu_wrapw
        ; Wrap X
        lda @pu_newx
        bpl @pu_chkhi
        ; Negative, add width
        clc
        adc @pu_wrapw
        bra @pu_storex
@pu_chkhi
        cmp @pu_wrapw
        bcc @pu_nowrapx
        sec
        sbc @pu_wrapw
@pu_storex
        ldy @pu_off
        tya
        clc
        adc #PLAX_OFFX
        tay
        sta [&mgr+PLAXMGR_LAYERS],y
@pu_nowrapx
@pu_next
        ldy @pu_off
        tya
        clc
        adc #PLAX_SIZE
        tay
        ldx @pu_idx
        inx
        dec @pu_cnt
        bne @pu_loop
        bra @pu_exit
        ; Multiply helper: A * @pu_prod / 256
@pu_mul sta @pu_m2
        stz @pu_mres
        ldx #8
@pu_mloop
        lsr @pu_m2
        bcc @pu_mnext
        lda @pu_mres
        clc
        adc @pu_prod
        sta @pu_mres
@pu_mnext
        asl @pu_prod
        dex
        bne @pu_mloop
        lda @pu_mres
        rts
@pu_exit
        bra @pu_end
@pu_cnt ds 2
@pu_off ds 2
@pu_idx ds 2
@pu_dx  ds 2
@pu_dy  ds 2
@pu_spdx ds 2
@pu_spdy ds 2
@pu_prod ds 2
@pu_m2  ds 2
@pu_mres ds 2
@pu_addx ds 2
@pu_addy ds 2
@pu_newx ds 2
@pu_newy ds 2
@pu_wrapw ds 2
@pu_end
        MEND

;-----------------------------------------------------------
; _ParallaxDraw - Draw all layers
;
; INPUT:
;   &mgr = manager structure
;
; Draws layers back to front (0 = furthest back).
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxDraw &mgr
&lab    ; Check callback
        lda &mgr+PLAXMGR_DRAWCB+2
        ora &mgr+PLAXMGR_DRAWCB
        beq @pd_done
        ; Draw each layer
        lda &mgr+PLAXMGR_COUNT
        sta @pd_cnt
        ldy #0
        ldx #0
@pd_loop
        sty @pd_off
        stx @pd_idx
        ; Check visible
        tya
        clc
        adc #PLAX_FLAGS
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        and #PLAXF_VISIBLE
        beq @pd_next
        ; Get draw position (integer part of offset)
        ldy @pd_off
        tya
        clc
        adc #PLAX_OFFX
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        xba                     ; Get integer part
        and #$00FF
        sta @pd_x
        iny
        iny
        lda [&mgr+PLAXMGR_LAYERS],y
        xba
        and #$00FF
        sta @pd_y
        ; Get screen Y offset
        ldy @pd_off
        tya
        clc
        adc #PLAX_SCREENY
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        clc
        adc @pd_y
        tay                     ; Y = screen Y
        ldx @pd_x
        lda @pd_idx
        jsr @pd_cb
@pd_next
        ldy @pd_off
        tya
        clc
        adc #PLAX_SIZE
        tay
        ldx @pd_idx
        inx
        dec @pd_cnt
        bne @pd_loop
@pd_done
        bra @pd_exit
@pd_cb  jml [&mgr+PLAXMGR_DRAWCB]
@pd_exit
        bra @pd_end
@pd_cnt ds 2
@pd_off ds 2
@pd_idx ds 2
@pd_x   ds 2
@pd_y   ds 2
@pd_end
        MEND

;-----------------------------------------------------------
; _ParallaxSetLayerSpeed - Set layer scroll speed
;
; INPUT:
;   &mgr = manager structure
;   A = layer index
;   X = speed X (8.8 fixed, $0100 = 1:1 with camera)
;   Y = speed Y (8.8 fixed)
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxSetLayerSpeed &mgr
&lab    stx @pss_sx
        sty @pss_sy
        ; Calculate offset
        asl a
        asl a
        asl a
        sta @pss_off
        asl a                   ; *16
        clc
        adc @pss_off            ; *16 + *8 = *24
        clc
        adc #PLAX_SPEEDX
        tay
        lda @pss_sx
        sta [&mgr+PLAXMGR_LAYERS],y
        iny
        iny
        lda @pss_sy
        sta [&mgr+PLAXMGR_LAYERS],y
        bra @pss_exit
@pss_sx ds 2
@pss_sy ds 2
@pss_off ds 2
@pss_exit
        MEND

;-----------------------------------------------------------
; _ParallaxSetAutoScroll - Set layer auto-scroll
;
; INPUT:
;   &mgr = manager structure
;   A = layer index
;   X = auto X (8.8 fixed, per frame)
;   Y = auto Y
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxSetAutoScroll &mgr
&lab    stx @pas_ax
        sty @pas_ay
        ; Calculate offset
        asl a
        asl a
        asl a
        sta @pas_off
        asl a
        clc
        adc @pas_off            ; *24
        sta @pas_off
        ; Set auto values
        clc
        adc #PLAX_AUTOX
        tay
        lda @pas_ax
        sta [&mgr+PLAXMGR_LAYERS],y
        iny
        iny
        lda @pas_ay
        sta [&mgr+PLAXMGR_LAYERS],y
        ; Enable auto flag
        ldy @pas_off
        tya
        clc
        adc #PLAX_FLAGS
        tay
        lda [&mgr+PLAXMGR_LAYERS],y
        ora #PLAXF_AUTO
        sta [&mgr+PLAXMGR_LAYERS],y
        bra @pas_exit
@pas_ax ds 2
@pas_ay ds 2
@pas_off ds 2
@pas_exit
        MEND

;-----------------------------------------------------------
; _ParallaxSetVisible - Show/hide layer
;
; INPUT:
;   &mgr = manager structure
;   A = layer index
;   X = 1=visible, 0=hidden
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxSetVisible &mgr
&lab    stx @psv_vis
        ; Calculate offset to flags
        asl a
        asl a
        asl a
        sta @psv_off
        asl a
        clc
        adc @psv_off
        clc
        adc #PLAX_FLAGS
        tay
        lda @psv_vis
        beq @psv_hide
        lda [&mgr+PLAXMGR_LAYERS],y
        ora #PLAXF_VISIBLE
        bra @psv_store
@psv_hide
        lda [&mgr+PLAXMGR_LAYERS],y
        and #$FFFF-PLAXF_VISIBLE
@psv_store
        sta [&mgr+PLAXMGR_LAYERS],y
        bra @psv_exit
@psv_vis ds 2
@psv_off ds 2
@psv_exit
        MEND

;-----------------------------------------------------------
; _ParallaxReset - Reset all layer offsets
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxReset &mgr
&lab    lda &mgr+PLAXMGR_COUNT
        sta @pr_cnt
        ldy #PLAX_OFFX
@pr_loop
        lda #0
        sta [&mgr+PLAXMGR_LAYERS],y
        iny
        iny
        sta [&mgr+PLAXMGR_LAYERS],y
        ; Next layer
        tya
        clc
        adc #PLAX_SIZE-2
        tay
        dec @pr_cnt
        bne @pr_loop
        stz &mgr+PLAXMGR_CAMX
        stz &mgr+PLAXMGR_CAMY
        stz &mgr+PLAXMGR_LASTX
        stz &mgr+PLAXMGR_LASTY
        bra @pr_exit
@pr_cnt ds 2
@pr_exit
        MEND




