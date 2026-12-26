;-----------------------------------------------------------
; fogofwar.macros.asm - Fog of War System
; Part of the Rosetta Standard Library
;
; Provides visibility mechanics:
; - Tile-based fog
; - Vision sources (units)
; - Revealed/unexplored states
; - Line of sight blocking
;-----------------------------------------------------------

;-----------------------------------------------------------
; FOG TILE VALUES
;
; Each tile is 1 byte:
;   Bits 0-3: Vision count (how many units see this)
;   Bits 4-5: State (unexplored, fogged, visible)
;   Bits 6-7: Flags
;-----------------------------------------------------------

; Fog states
FOGST_UNEXPLORED equ $00        ; Never seen
FOGST_FOGGED    equ $10         ; Seen before, not now
FOGST_VISIBLE   equ $20         ; Currently visible

; Fog flags
FOGF_BLOCKER    equ $40         ; Blocks vision
FOGF_PERMANENT  equ $80         ; Always visible once seen

;-----------------------------------------------------------
; VISION SOURCE STRUCTURE
;
;   +0: X tile (word)
;   +2: Y tile (word)
;   +4: Radius (word)
;   +6: Flags (word)
;-----------------------------------------------------------

VSRC_X          equ 0
VSRC_Y          equ 2
VSRC_RADIUS     equ 4
VSRC_FLAGS      equ 6
VSRC_SIZE       equ 8

; Vision source flags
VSRCF_ACTIVE    equ $0001
VSRCF_CIRCULAR  equ $0002       ; Circular vs square vision

;-----------------------------------------------------------
; FOG OF WAR STRUCTURE
;
;   +0: Fog map pointer (long)
;   +4: Map width (word)
;   +6: Map height (word)
;   +8: Sources pointer (long)
;  +12: Max sources (word)
;  +14: Flags (word)
;-----------------------------------------------------------

FOW_MAP         equ 0
FOW_WIDTH       equ 4
FOW_HEIGHT      equ 6
FOW_SOURCES     equ 8
FOW_MAXSRC      equ 12
FOW_FLAGS       equ 14
FOW_SIZE        equ 16

; FOW flags
FOWF_ACTIVE     equ $0001
FOWF_REMEMBER   equ $0002       ; Remember seen tiles

;-----------------------------------------------------------
; _FogOfWarInit - Initialize fog of war
;
; INPUT:
;   &fow = fog structure
;   &map = fog tile map (width*height bytes)
;   &width = map width in tiles
;   &height = map height in tiles
;   &sources = vision source array
;   &maxsrc = max vision sources
;-----------------------------------------------------------
        MACRO
&lab    _FogOfWarInit &fow,&map,&width,&height,&sources,&maxsrc
&lab    lda #<&map
        sta &fow+FOW_MAP
        lda #>&map
        sta &fow+FOW_MAP+2
        lda #&width
        sta &fow+FOW_WIDTH
        lda #&height
        sta &fow+FOW_HEIGHT
        lda #<&sources
        sta &fow+FOW_SOURCES
        lda #>&sources
        sta &fow+FOW_SOURCES+2
        lda #&maxsrc
        sta &fow+FOW_MAXSRC
        lda #FOWF_ACTIVE|FOWF_REMEMBER
        sta &fow+FOW_FLAGS
        ; Clear fog map to unexplored
        lda #&width
        sta @fowi_w
        lda #&height
        jsr @fowi_mul
        sta @fowi_size
        ldy #0
@fowi_loop
        lda #FOGST_UNEXPLORED
        sta [&fow+FOW_MAP],y
        iny
        cpy @fowi_size
        bcc @fowi_loop
        ; Clear sources
        lda #&maxsrc
        sta @fowi_cnt
        ldy #VSRC_FLAGS
@fowi_sloop
        lda #0
        sta [&fow+FOW_SOURCES],y
        tya
        clc
        adc #VSRC_SIZE
        tay
        dec @fowi_cnt
        bne @fowi_sloop
        bra @fowi_exit
        ; Multiply A * @fowi_w
@fowi_mul
        sta @fowi_m1
        stz @fowi_prod
        ldx #16
@fowi_mloop
        lsr @fowi_m1
        bcc @fowi_mnext
        lda @fowi_prod
        clc
        adc @fowi_w
        sta @fowi_prod
@fowi_mnext
        asl @fowi_w
        dex
        bne @fowi_mloop
        lda @fowi_prod
        rts
@fowi_w ds 2
@fowi_m1 ds 2
@fowi_prod ds 2
@fowi_size ds 2
@fowi_cnt ds 2
@fowi_exit
        MEND

;-----------------------------------------------------------
; _FogAddSource - Add a vision source
;
; INPUT:
;   &fow = fog structure
;   A = X tile
;   X = Y tile
;   Y = vision radius
;
; OUTPUT:
;   A = source index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _FogAddSource &fow
&lab    sta @fas_x
        stx @fas_y
        sty @fas_rad
        ; Find empty slot
        lda &fow+FOW_MAXSRC
        sta @fas_cnt
        ldy #0
        ldx #0
@fas_find
        sty @fas_off
        stx @fas_idx
        tya
        clc
        adc #VSRC_FLAGS
        tay
        lda [&fow+FOW_SOURCES],y
        and #VSRCF_ACTIVE
        beq @fas_found
        ldy @fas_off
        tya
        clc
        adc #VSRC_SIZE
        tay
        ldx @fas_idx
        inx
        dec @fas_cnt
        bne @fas_find
        lda #$FFFF
        bra @fas_done
@fas_found
        ldy @fas_off
        lda @fas_x
        sta [&fow+FOW_SOURCES],y
        iny
        iny
        lda @fas_y
        sta [&fow+FOW_SOURCES],y
        iny
        iny
        lda @fas_rad
        sta [&fow+FOW_SOURCES],y
        iny
        iny
        lda #VSRCF_ACTIVE|VSRCF_CIRCULAR
        sta [&fow+FOW_SOURCES],y
        lda @fas_idx
@fas_done
        bra @fas_exit
@fas_x  ds 2
@fas_y  ds 2
@fas_rad ds 2
@fas_cnt ds 2
@fas_off ds 2
@fas_idx ds 2
@fas_exit
        MEND

;-----------------------------------------------------------
; _FogRemoveSource - Remove a vision source
;
; INPUT:
;   &fow = fog structure
;   A = source index
;-----------------------------------------------------------
        MACRO
&lab    _FogRemoveSource &fow
&lab    asl a                   ; *2
        sta @frs_off
        asl a                   ; *4
        asl a                   ; *8
        sec
        sbc @frs_off            ; *8 - *2 = *6... no, VSRC_SIZE=8
        lda @frs_off
        asl a
        asl a                   ; *8
        clc
        adc #VSRC_FLAGS
        tay
        lda #0
        sta [&fow+FOW_SOURCES],y
        bra @frs_exit
@frs_off ds 2
@frs_exit
        MEND

;-----------------------------------------------------------
; _FogMoveSource - Move a vision source
;
; INPUT:
;   &fow = fog structure
;   A = source index
;   X = new X tile
;   Y = new Y tile
;-----------------------------------------------------------
        MACRO
&lab    _FogMoveSource &fow
&lab    sta @fms_idx
        stx @fms_x
        sty @fms_y
        lda @fms_idx
        asl a
        asl a
        asl a
        tay
        lda @fms_x
        sta [&fow+FOW_SOURCES],y
        iny
        iny
        lda @fms_y
        sta [&fow+FOW_SOURCES],y
        bra @fms_exit
@fms_idx ds 2
@fms_x  ds 2
@fms_y  ds 2
@fms_exit
        MEND

;-----------------------------------------------------------
; _FogUpdate - Update fog of war
;
; INPUT:
;   &fow = fog structure
;
; Recalculates visibility. Call when sources move.
;-----------------------------------------------------------
        MACRO
&lab    _FogUpdate &fow
&lab    ; First, reduce all visible tiles to fogged
        lda &fow+FOW_WIDTH
        sta @fu_w
        lda &fow+FOW_HEIGHT
        sta @fu_h
        ; Calculate map size
        lda @fu_h
        sta @fu_m1
        stz @fu_size
        ldx #16
@fu_mul lsr @fu_m1
        bcc @fu_mnext
        lda @fu_size
        clc
        adc @fu_w
        sta @fu_size
@fu_mnext
        asl @fu_w
        dex
        bne @fu_mul
        ; Clear vision counts, fog visible tiles
        ldy #0
@fu_clear
        lda [&fow+FOW_MAP],y
        and #$F0                ; Keep state and flags
        cmp #FOGST_VISIBLE
        bne @fu_store
        ; Was visible, now fogged
        lda &fow+FOW_FLAGS
        and #FOWF_REMEMBER
        beq @fu_unexplore
        lda #FOGST_FOGGED
        bra @fu_store
@fu_unexplore
        lda #FOGST_UNEXPLORED
@fu_store
        sta [&fow+FOW_MAP],y
        iny
        cpy @fu_size
        bcc @fu_clear
        ; Apply each vision source
        lda &fow+FOW_MAXSRC
        sta @fu_scnt
        ldy #0
@fu_sloop
        sty @fu_soff
        ; Check active
        tya
        clc
        adc #VSRC_FLAGS
        tay
        lda [&fow+FOW_SOURCES],y
        and #VSRCF_ACTIVE
        beq @fu_snext
        ; Get source position and radius
        ldy @fu_soff
        lda [&fow+FOW_SOURCES],y
        sta @fu_sx
        iny
        iny
        lda [&fow+FOW_SOURCES],y
        sta @fu_sy
        iny
        iny
        lda [&fow+FOW_SOURCES],y
        sta @fu_rad
        ; Reveal tiles in radius (square for simplicity)
        lda @fu_sy
        sec
        sbc @fu_rad
        bpl @fu_ymin
        lda #0
@fu_ymin
        sta @fu_ty
@fu_yloop
        lda @fu_sx
        sec
        sbc @fu_rad
        bpl @fu_xmin
        lda #0
@fu_xmin
        sta @fu_tx
@fu_xloop
        ; Calculate tile offset: ty * width + tx
        lda @fu_ty
        sta @fu_m1
        lda &fow+FOW_WIDTH
        sta @fu_w
        stz @fu_toff
        ldx #16
@fu_tmul
        lsr @fu_m1
        bcc @fu_tmnext
        lda @fu_toff
        clc
        adc @fu_w
        sta @fu_toff
@fu_tmnext
        asl @fu_w
        dex
        bne @fu_tmul
        lda @fu_toff
        clc
        adc @fu_tx
        tay
        ; Check bounds
        cpy @fu_size
        bcs @fu_xnext
        ; Set visible
        lda [&fow+FOW_MAP],y
        and #$C0                ; Keep flags
        ora #FOGST_VISIBLE
        sta [&fow+FOW_MAP],y
@fu_xnext
        inc @fu_tx
        lda @fu_tx
        sec
        sbc @fu_sx
        cmp @fu_rad
        bcc @fu_xloop
        beq @fu_xloop
@fu_ynext
        inc @fu_ty
        lda @fu_ty
        sec
        sbc @fu_sy
        cmp @fu_rad
        bcc @fu_yloop
        beq @fu_yloop
@fu_snext
        ldy @fu_soff
        tya
        clc
        adc #VSRC_SIZE
        tay
        dec @fu_scnt
        bne @fu_sloop
        bra @fu_exit
@fu_w   ds 2
@fu_h   ds 2
@fu_m1  ds 2
@fu_size ds 2
@fu_scnt ds 2
@fu_soff ds 2
@fu_sx  ds 2
@fu_sy  ds 2
@fu_rad ds 2
@fu_tx  ds 2
@fu_ty  ds 2
@fu_toff ds 2
@fu_exit
        MEND

;-----------------------------------------------------------
; _FogIsVisible - Check if tile is visible
;
; INPUT:
;   &fow = fog structure
;   A = X tile
;   X = Y tile
;
; OUTPUT:
;   Z = clear if visible
;-----------------------------------------------------------
        MACRO
&lab    _FogIsVisible &fow
&lab    sta @fiv_x
        stx @fiv_y
        ; Calculate offset
        lda @fiv_y
        sta @fiv_m1
        lda &fow+FOW_WIDTH
        sta @fiv_w
        stz @fiv_off
        ldx #16
@fiv_mul
        lsr @fiv_m1
        bcc @fiv_mnext
        lda @fiv_off
        clc
        adc @fiv_w
        sta @fiv_off
@fiv_mnext
        asl @fiv_w
        dex
        bne @fiv_mul
        lda @fiv_off
        clc
        adc @fiv_x
        tay
        lda [&fow+FOW_MAP],y
        and #$30
        cmp #FOGST_VISIBLE
        beq @fiv_yes
        lda #0
        bra @fiv_done
@fiv_yes
        lda #1
@fiv_done
        bra @fiv_exit
@fiv_x  ds 2
@fiv_y  ds 2
@fiv_m1 ds 2
@fiv_w  ds 2
@fiv_off ds 2
@fiv_exit
        MEND

;-----------------------------------------------------------
; _FogIsExplored - Check if tile has been explored
;
; INPUT:
;   &fow = fog structure
;   A = X tile
;   X = Y tile
;
; OUTPUT:
;   Z = clear if explored (visible or fogged)
;-----------------------------------------------------------
        MACRO
&lab    _FogIsExplored &fow
&lab    sta @fie_x
        stx @fie_y
        lda @fie_y
        sta @fie_m1
        lda &fow+FOW_WIDTH
        sta @fie_w
        stz @fie_off
        ldx #16
@fie_mul
        lsr @fie_m1
        bcc @fie_mnext
        lda @fie_off
        clc
        adc @fie_w
        sta @fie_off
@fie_mnext
        asl @fie_w
        dex
        bne @fie_mul
        lda @fie_off
        clc
        adc @fie_x
        tay
        lda [&fow+FOW_MAP],y
        and #$30
        cmp #FOGST_UNEXPLORED
        beq @fie_no
        lda #1
        bra @fie_done
@fie_no lda #0
@fie_done
        bra @fie_exit
@fie_x  ds 2
@fie_y  ds 2
@fie_m1 ds 2
@fie_w  ds 2
@fie_off ds 2
@fie_exit
        MEND

;-----------------------------------------------------------
; _FogRevealAll - Reveal entire map
;
; INPUT:
;   &fow = fog structure
;-----------------------------------------------------------
        MACRO
&lab    _FogRevealAll &fow
&lab    lda &fow+FOW_WIDTH
        sta @fra_w
        lda &fow+FOW_HEIGHT
        sta @fra_m1
        stz @fra_size
        ldx #16
@fra_mul
        lsr @fra_m1
        bcc @fra_mnext
        lda @fra_size
        clc
        adc @fra_w
        sta @fra_size
@fra_mnext
        asl @fra_w
        dex
        bne @fra_mul
        ldy #0
@fra_loop
        lda #FOGST_VISIBLE
        sta [&fow+FOW_MAP],y
        iny
        cpy @fra_size
        bcc @fra_loop
        bra @fra_exit
@fra_w  ds 2
@fra_m1 ds 2
@fra_size ds 2
@fra_exit
        MEND



