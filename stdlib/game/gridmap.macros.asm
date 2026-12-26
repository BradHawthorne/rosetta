;-----------------------------------------------------------
; gridmap.macros.asm - Grid-Based Map System
; Part of the Rosetta Standard Library
;
; Provides grid map management:
; - Tile data access
; - Collision flags
; - Region queries
; - Flood fill
;-----------------------------------------------------------

;-----------------------------------------------------------
; GRID MAP STRUCTURE
;
;   +0: Data pointer (long)
;   +4: Width (word, in tiles)
;   +6: Height (word, in tiles)
;   +8: Tile size (word, in pixels)
;  +10: Bytes per tile (word, 1 or 2)
;  +12: Collision data (long, optional)
;  +16: Flags (word)
;-----------------------------------------------------------

GMAP_DATA       equ 0
GMAP_WIDTH      equ 4
GMAP_HEIGHT     equ 6
GMAP_TILESIZE   equ 8
GMAP_BYTESPT    equ 10
GMAP_COLLISION  equ 12
GMAP_FLAGS      equ 16
GMAP_SIZE       equ 18

; Grid map flags
GMAPF_ACTIVE    equ $0001
GMAPF_HASCOLL   equ $0002       ; Has collision data

; Collision flags (per tile)
COLLF_SOLID     equ $01
COLLF_PLATFORM  equ $02         ; One-way platform
COLLF_WATER     equ $04
COLLF_HAZARD    equ $08
COLLF_LADDER    equ $10
COLLF_TRIGGER   equ $20

;-----------------------------------------------------------
; _GridMapInit - Initialize grid map
;
; INPUT:
;   &map = map structure
;   &data = tile data
;   &width = width in tiles
;   &height = height in tiles
;   &tilesize = tile size in pixels
;   &bytespt = bytes per tile (1 or 2)
;-----------------------------------------------------------
        MACRO
&lab    _GridMapInit &map,&data,&width,&height,&tilesize,&bytespt
&lab    lda #<&data
        sta &map+GMAP_DATA
        lda #>&data
        sta &map+GMAP_DATA+2
        lda #&width
        sta &map+GMAP_WIDTH
        lda #&height
        sta &map+GMAP_HEIGHT
        lda #&tilesize
        sta &map+GMAP_TILESIZE
        lda #&bytespt
        sta &map+GMAP_BYTESPT
        stz &map+GMAP_COLLISION
        stz &map+GMAP_COLLISION+2
        lda #GMAPF_ACTIVE
        sta &map+GMAP_FLAGS
        MEND

;-----------------------------------------------------------
; _GridMapSetCollision - Set collision data
;
; INPUT:
;   &map = map structure
;   &collision = collision byte array
;-----------------------------------------------------------
        MACRO
&lab    _GridMapSetCollision &map,&collision
&lab    lda #<&collision
        sta &map+GMAP_COLLISION
        lda #>&collision
        sta &map+GMAP_COLLISION+2
        lda &map+GMAP_FLAGS
        ora #GMAPF_HASCOLL
        sta &map+GMAP_FLAGS
        MEND

;-----------------------------------------------------------
; _GridMapGetTile - Get tile at grid position
;
; INPUT:
;   &map = map structure
;   A = grid X
;   X = grid Y
;
; OUTPUT:
;   A = tile value
;-----------------------------------------------------------
        MACRO
&lab    _GridMapGetTile &map
&lab    sta @ggt_x
        stx @ggt_y
        ; Check bounds
        cmp &map+GMAP_WIDTH
        bcs @ggt_oob
        cpx &map+GMAP_HEIGHT
        bcs @ggt_oob
        ; Calculate offset: y * width + x
        lda @ggt_y
        sta @ggt_off
        ; Multiply by width
        ldx #16
        stz @ggt_prod
@ggt_mul
        lsr @ggt_off
        bcc @ggt_mnext
        lda @ggt_prod
        clc
        adc &map+GMAP_WIDTH
        sta @ggt_prod
@ggt_mnext
        asl &map+GMAP_WIDTH
        dex
        bne @ggt_mul
        ; Restore width (it was shifted)
        ; Add X
        lda @ggt_prod
        clc
        adc @ggt_x
        ; Multiply by bytes per tile
        ldx &map+GMAP_BYTESPT
        cpx #2
        bne @ggt_load
        asl a
@ggt_load
        tay
        lda &map+GMAP_BYTESPT
        cmp #2
        beq @ggt_word
        ; Byte access
        lda [&map+GMAP_DATA],y
        and #$00FF
        bra @ggt_done
@ggt_word
        lda [&map+GMAP_DATA],y
        bra @ggt_done
@ggt_oob
        lda #0
@ggt_done
        bra @ggt_exit
@ggt_x  ds 2
@ggt_y  ds 2
@ggt_off ds 2
@ggt_prod ds 2
@ggt_exit
        MEND

;-----------------------------------------------------------
; _GridMapSetTile - Set tile at grid position
;
; INPUT:
;   &map = map structure
;   A = grid X
;   X = grid Y
;   Y = tile value
;-----------------------------------------------------------
        MACRO
&lab    _GridMapSetTile &map
&lab    sta @gst_x
        stx @gst_y
        sty @gst_tile
        ; Check bounds
        cmp &map+GMAP_WIDTH
        bcs @gst_done
        cpx &map+GMAP_HEIGHT
        bcs @gst_done
        ; Calculate offset
        lda @gst_y
        ldx &map+GMAP_WIDTH
        jsr @gst_multiply
        clc
        adc @gst_x
        ldx &map+GMAP_BYTESPT
        cpx #2
        bne @gst_store
        asl a
@gst_store
        tay
        lda &map+GMAP_BYTESPT
        cmp #2
        beq @gst_word
        ; Byte store
        lda @gst_tile
        sep #$20
        sta [&map+GMAP_DATA],y
        rep #$20
        bra @gst_done
@gst_word
        lda @gst_tile
        sta [&map+GMAP_DATA],y
@gst_done
        bra @gst_exit
@gst_multiply
        ; A * X -> A
        sta @gst_m1
        stx @gst_m2
        stz @gst_mprod
        ldx #16
@gst_mloop
        lsr @gst_m1
        bcc @gst_mnext
        lda @gst_mprod
        clc
        adc @gst_m2
        sta @gst_mprod
@gst_mnext
        asl @gst_m2
        dex
        bne @gst_mloop
        lda @gst_mprod
        rts
@gst_exit
        bra @gst_end
@gst_x  ds 2
@gst_y  ds 2
@gst_tile ds 2
@gst_m1 ds 2
@gst_m2 ds 2
@gst_mprod ds 2
@gst_end
        MEND

;-----------------------------------------------------------
; _GridMapWorldToGrid - Convert world coords to grid
;
; INPUT:
;   &map = map structure
;   A = world X
;   X = world Y
;
; OUTPUT:
;   A = grid X
;   X = grid Y
;-----------------------------------------------------------
        MACRO
&lab    _GridMapWorldToGrid &map
&lab    sta @gwtg_wx
        stx @gwtg_wy
        ; Grid = world / tilesize
        lda @gwtg_wx
        ldx &map+GMAP_TILESIZE
        jsr @gwtg_div
        sta @gwtg_gx
        lda @gwtg_wy
        ldx &map+GMAP_TILESIZE
        jsr @gwtg_div
        tax
        lda @gwtg_gx
        bra @gwtg_done
@gwtg_div
        ; A / X -> A
        stx @gwtg_d
        stz @gwtg_q
        ldx #16
@gwtg_dloop
        asl a
        rol @gwtg_q
        pha
        lda @gwtg_q
        cmp @gwtg_d
        bcc @gwtg_dnext
        sec
        sbc @gwtg_d
        sta @gwtg_q
@gwtg_dnext
        pla
        rol a
        dex
        bne @gwtg_dloop
        ; Result in A (actually need quotient)
        lda @gwtg_q
        rts
@gwtg_done
        bra @gwtg_exit
@gwtg_wx ds 2
@gwtg_wy ds 2
@gwtg_gx ds 2
@gwtg_d ds 2
@gwtg_q ds 2
@gwtg_exit
        MEND

;-----------------------------------------------------------
; _GridMapGridToWorld - Convert grid coords to world
;
; INPUT:
;   &map = map structure
;   A = grid X
;   X = grid Y
;
; OUTPUT:
;   A = world X (top-left of tile)
;   X = world Y
;-----------------------------------------------------------
        MACRO
&lab    _GridMapGridToWorld &map
&lab    sta @ggtw_gx
        stx @ggtw_gy
        ; World = grid * tilesize
        lda @ggtw_gx
        ldx &map+GMAP_TILESIZE
        jsr @ggtw_mul
        sta @ggtw_wx
        lda @ggtw_gy
        ldx &map+GMAP_TILESIZE
        jsr @ggtw_mul
        tax
        lda @ggtw_wx
        bra @ggtw_done
@ggtw_mul
        ; A * X -> A
        sta @ggtw_m1
        stx @ggtw_m2
        stz @ggtw_mp
        ldx #16
@ggtw_mloop
        lsr @ggtw_m1
        bcc @ggtw_mnext
        lda @ggtw_mp
        clc
        adc @ggtw_m2
        sta @ggtw_mp
@ggtw_mnext
        asl @ggtw_m2
        dex
        bne @ggtw_mloop
        lda @ggtw_mp
        rts
@ggtw_done
        bra @ggtw_exit
@ggtw_gx ds 2
@ggtw_gy ds 2
@ggtw_wx ds 2
@ggtw_m1 ds 2
@ggtw_m2 ds 2
@ggtw_mp ds 2
@ggtw_exit
        MEND

;-----------------------------------------------------------
; _GridMapGetCollision - Get collision at grid position
;
; INPUT:
;   &map = map structure
;   A = grid X
;   X = grid Y
;
; OUTPUT:
;   A = collision flags
;-----------------------------------------------------------
        MACRO
&lab    _GridMapGetCollision &map
&lab    sta @ggc_x
        stx @ggc_y
        ; Check has collision data
        lda &map+GMAP_FLAGS
        and #GMAPF_HASCOLL
        beq @ggc_notile
        ; Check bounds
        lda @ggc_x
        cmp &map+GMAP_WIDTH
        bcs @ggc_solid
        lda @ggc_y
        cmp &map+GMAP_HEIGHT
        bcs @ggc_solid
        ; Calculate offset
        lda @ggc_y
        ldx &map+GMAP_WIDTH
        jsr @ggc_mul
        clc
        adc @ggc_x
        tay
        lda [&map+GMAP_COLLISION],y
        and #$00FF
        bra @ggc_done
@ggc_notile
        lda #0
        bra @ggc_done
@ggc_solid
        lda #COLLF_SOLID
@ggc_done
        bra @ggc_exit
@ggc_mul
        sta @ggc_m1
        stx @ggc_m2
        stz @ggc_mp
        ldx #16
@ggc_mloop
        lsr @ggc_m1
        bcc @ggc_mnext
        lda @ggc_mp
        clc
        adc @ggc_m2
        sta @ggc_mp
@ggc_mnext
        asl @ggc_m2
        dex
        bne @ggc_mloop
        lda @ggc_mp
        rts
@ggc_exit
        bra @ggc_end
@ggc_x  ds 2
@ggc_y  ds 2
@ggc_m1 ds 2
@ggc_m2 ds 2
@ggc_mp ds 2
@ggc_end
        MEND

;-----------------------------------------------------------
; _GridMapCheckSolid - Check if position is solid
;
; INPUT:
;   &map = map structure
;   A = world X
;   X = world Y
;
; OUTPUT:
;   C = set if solid
;-----------------------------------------------------------
        MACRO
&lab    _GridMapCheckSolid &map
&lab    _GridMapWorldToGrid &map
        _GridMapGetCollision &map
        and #COLLF_SOLID
        beq @gcs_nosolid
        sec
        bra @gcs_done
@gcs_nosolid
        clc
@gcs_done
        MEND

;-----------------------------------------------------------
; _GridMapGetSize - Get map dimensions
;
; INPUT:
;   &map = map structure
;
; OUTPUT:
;   A = width in tiles
;   X = height in tiles
;-----------------------------------------------------------
        MACRO
&lab    _GridMapGetSize &map
&lab    ldx &map+GMAP_HEIGHT
        lda &map+GMAP_WIDTH
        MEND




