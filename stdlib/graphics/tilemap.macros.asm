;-----------------------------------------------------------
; tilemap.macros.asm - Tile Map and Scrolling Macros
; Part of the Rosetta Standard Library
;
; Provides macros for tile-based graphics, scrolling,
; and parallax effects on the Apple IIgs.
;-----------------------------------------------------------

;-----------------------------------------------------------
; TILE CONSTANTS
;-----------------------------------------------------------

; Default tile size (can be overridden before including)
TILE_WIDTH      equ 8           ; Pixels (4 bytes in 320 mode)
TILE_HEIGHT     equ 8           ; Pixels/lines
TILE_BYTES      equ 4           ; Bytes per tile row (320 mode)

; Map dimensions (override as needed)
MAP_WIDTH       equ 64          ; Tiles wide
MAP_HEIGHT      equ 25          ; Tiles tall (200/8)

;-----------------------------------------------------------
; TILE MAP STRUCTURE
;
;   +0: Map width (in tiles)
;   +2: Map height (in tiles)
;   +4: Tile width (pixels)
;   +6: Tile height (pixels)
;   +8: Scroll X (fine, 0 to tile_width-1)
;  +10: Scroll Y (fine, 0 to tile_height-1)
;  +12: Map X offset (coarse, in tiles)
;  +14: Map Y offset (coarse, in tiles)
;  +16: Pointer to tileset (24-bit)
;  +20: Pointer to map data (24-bit)
;  +24: Tiles per row in tileset
;-----------------------------------------------------------

TM_WIDTH        equ 0
TM_HEIGHT       equ 2
TM_TILEWIDTH    equ 4
TM_TILEHEIGHT   equ 6
TM_SCROLLX      equ 8
TM_SCROLLY      equ 10
TM_MAPX         equ 12
TM_MAPY         equ 14
TM_TILESET      equ 16
TM_MAPDATA      equ 20
TM_TILESETW     equ 24
TM_SIZE         equ 26

;-----------------------------------------------------------
; _TileMapInit - Initialize a tile map structure
;
; INPUT:
;   &tm = tilemap structure address
;   &mapw = map width in tiles
;   &maph = map height in tiles
;   &tileset = pointer to tileset graphics
;   &mapdata = pointer to map tile indices
;   &tsw = tileset width (tiles per row in tileset)
;-----------------------------------------------------------
        MACRO
&lab    _TileMapInit &tm,&mapw,&maph,&tileset,&mapdata,&tsw
&lab    lda #&mapw
        sta &tm+TM_WIDTH
        lda #&maph
        sta &tm+TM_HEIGHT
        lda #TILE_WIDTH
        sta &tm+TM_TILEWIDTH
        lda #TILE_HEIGHT
        sta &tm+TM_TILEHEIGHT
        stz &tm+TM_SCROLLX
        stz &tm+TM_SCROLLY
        stz &tm+TM_MAPX
        stz &tm+TM_MAPY
        lda #<&tileset
        sta &tm+TM_TILESET
        lda #>&tileset
        sta &tm+TM_TILESET+2
        lda #<&mapdata
        sta &tm+TM_MAPDATA
        lda #>&mapdata
        sta &tm+TM_MAPDATA+2
        lda #&tsw
        sta &tm+TM_TILESETW
        MEND

;-----------------------------------------------------------
; _TileMapScroll - Scroll tilemap by pixel offset
;
; INPUT:
;   &tm = tilemap structure
;   &dx = X scroll delta (pixels, signed)
;   &dy = Y scroll delta (pixels, signed)
;-----------------------------------------------------------
        MACRO
&lab    _TileMapScroll &tm,&dx,&dy
&lab    ; Add X delta
        lda &tm+TM_SCROLLX
        clc
        adc #&dx
@tms_xchk
        bmi @tms_xneg
        cmp &tm+TM_TILEWIDTH
        bcc @tms_xok
        ; Scrolled past tile boundary - advance coarse
        sec
        sbc &tm+TM_TILEWIDTH
        inc &tm+TM_MAPX
        bra @tms_xchk
@tms_xneg
        ; Negative - go back a tile
        clc
        adc &tm+TM_TILEWIDTH
        dec &tm+TM_MAPX
        bra @tms_xchk
@tms_xok
        sta &tm+TM_SCROLLX
        ; Add Y delta
        lda &tm+TM_SCROLLY
        clc
        adc #&dy
@tms_ychk
        bmi @tms_yneg
        cmp &tm+TM_TILEHEIGHT
        bcc @tms_yok
        sec
        sbc &tm+TM_TILEHEIGHT
        inc &tm+TM_MAPY
        bra @tms_ychk
@tms_yneg
        clc
        adc &tm+TM_TILEHEIGHT
        dec &tm+TM_MAPY
        bra @tms_ychk
@tms_yok
        sta &tm+TM_SCROLLY
        MEND

;-----------------------------------------------------------
; _TileMapSetPos - Set absolute scroll position
;
; INPUT:
;   &tm = tilemap structure
;   &x = X position in pixels
;   &y = Y position in pixels
;-----------------------------------------------------------
        MACRO
&lab    _TileMapSetPos &tm,&x,&y
&lab    ; Calculate coarse and fine X
        lda #&x
        ldx #0
@tmsp_xdiv
        cmp &tm+TM_TILEWIDTH
        bcc @tmsp_xdone
        sec
        sbc &tm+TM_TILEWIDTH
        inx
        bra @tmsp_xdiv
@tmsp_xdone
        sta &tm+TM_SCROLLX
        stx &tm+TM_MAPX
        ; Calculate coarse and fine Y
        lda #&y
        ldx #0
@tmsp_ydiv
        cmp &tm+TM_TILEHEIGHT
        bcc @tmsp_ydone
        sec
        sbc &tm+TM_TILEHEIGHT
        inx
        bra @tmsp_ydiv
@tmsp_ydone
        sta &tm+TM_SCROLLY
        stx &tm+TM_MAPY
        MEND

;-----------------------------------------------------------
; _GetTileAt - Get tile index at map position
;
; INPUT:
;   &tm = tilemap structure
;   &tx = tile X coordinate
;   &ty = tile Y coordinate
;
; OUTPUT:
;   A = tile index (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _GetTileAt &tm,&tx,&ty
&lab    ; Calculate offset = ty * map_width + tx
        lda #&ty
        ldx &tm+TM_WIDTH
        stx @gta_w
        ldx #0
        stx @gta_off
@gta_mul
        beq @gta_add
        lda @gta_off
        clc
        adc @gta_w
        sta @gta_off
        dec a
        bra @gta_mul
@gta_add
        lda @gta_off
        clc
        adc #&tx
        tay
        lda (&tm+TM_MAPDATA),y
        and #$FF                ; Mask to byte
        bra @gta_done
@gta_w ds 2
@gta_off ds 2
@gta_done
        MEND

;-----------------------------------------------------------
; _SetTileAt - Set tile index at map position
;
; INPUT:
;   &tm = tilemap structure
;   &tx = tile X coordinate
;   &ty = tile Y coordinate
;   &tile = tile index
;-----------------------------------------------------------
        MACRO
&lab    _SetTileAt &tm,&tx,&ty,&tile
&lab    ; Calculate offset
        lda #&ty
        ldx &tm+TM_WIDTH
        stx @sta_w
        ldx #0
        stx @sta_off
@sta_mul
        beq @sta_add
        lda @sta_off
        clc
        adc @sta_w
        sta @sta_off
        dec a
        bra @sta_mul
@sta_add
        lda @sta_off
        clc
        adc #&tx
        tay
        sep #$20
        longa off
        lda #&tile
        sta (&tm+TM_MAPDATA),y
        rep #$20
        longa on
        bra @sta_done
@sta_w ds 2
@sta_off ds 2
@sta_done
        MEND

;-----------------------------------------------------------
; _GetTileGfx - Get pointer to tile graphics
;
; INPUT:
;   A = tile index
;   &tm = tilemap structure
;
; OUTPUT:
;   X:A = 24-bit pointer to tile graphics
;-----------------------------------------------------------
        MACRO
&lab    _GetTileGfx &tm
&lab    ; Calculate: base + tile * (TILE_BYTES * TILE_HEIGHT)
        ; First, get tile row in tileset (tile / tileset_width)
        ; Then column (tile mod tileset_width)
        ; For simple linear tileset, offset = tile * tile_size
        pha
        ; tile_size = TILE_BYTES * TILE_HEIGHT
        lda #TILE_BYTES*TILE_HEIGHT
        sta @gtg_ts
        pla
        ; Multiply tile index by tile size
        tax
        lda #0
@gtg_mul
        cpx #0
        beq @gtg_add
        clc
        adc @gtg_ts
        dex
        bra @gtg_mul
@gtg_add
        ; Add to tileset base
        clc
        adc &tm+TM_TILESET
        pha
        lda &tm+TM_TILESET+2
        adc #0
        tax
        pla
        bra @gtg_done
@gtg_ts ds 2
@gtg_done
        MEND

;-----------------------------------------------------------
; _DrawTile - Draw single tile at screen position
;
; INPUT:
;   &tm = tilemap structure
;   &tile = tile index
;   &sx = screen X (in bytes)
;   &sy = screen Y (in lines)
;-----------------------------------------------------------
        MACRO
&lab    _DrawTile &tm,&tile,&sx,&sy
&lab    ; Get tile graphics pointer
        lda #&tile
        _GetTileGfx &tm
        sta @dt_src
        stx @dt_src+2
        ; Calculate screen destination
        lda #&sy
        ldx #&sx
        ; Y * 160 + X
        pha
        asl a
        asl a
        asl a
        asl a
        asl a                   ; *32
        sta @dt_temp
        asl a
        asl a                   ; *128
        clc
        adc @dt_temp            ; *160
        sta @dt_temp
        txa
        clc
        adc @dt_temp
        clc
        adc #<SHRMEM
        sta @dt_dst
        pla
        lda #>SHRMEM
        sta @dt_dst+2
        ; Copy tile lines
        lda #TILE_HEIGHT
        sta @dt_lines
@dt_lp  ldy #TILE_BYTES-2
@dt_copy lda (@dt_src),y
        sta [@dt_dst],y
        dey
        dey
        bpl @dt_copy
        ; Next line
        lda @dt_src
        clc
        adc #TILE_BYTES
        sta @dt_src
        lda @dt_dst
        clc
        adc #SHR_WIDTH
        sta @dt_dst
        dec @dt_lines
        bne @dt_lp
        bra @dt_done
@dt_src ds 4
@dt_dst ds 4
@dt_temp ds 2
@dt_lines ds 2
@dt_done
        MEND

;-----------------------------------------------------------
; PARALLAX SCROLLING
;-----------------------------------------------------------

;-----------------------------------------------------------
; PARALLAX LAYER STRUCTURE
;
;   +0: Tilemap pointer
;   +4: Scroll divisor (1=full speed, 2=half, etc.)
;   +6: Current pixel offset X
;   +8: Current pixel offset Y
;-----------------------------------------------------------

PX_TILEMAP      equ 0
PX_DIVISOR      equ 4
PX_OFFSETX      equ 6
PX_OFFSETY      equ 8
PX_SIZE         equ 10

;-----------------------------------------------------------
; _ParallaxInit - Initialize parallax layer
;
; INPUT:
;   &px = parallax structure
;   &tm = tilemap structure pointer
;   &div = scroll divisor (1, 2, 4, etc.)
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxInit &px,&tm,&div
&lab    lda #<&tm
        sta &px+PX_TILEMAP
        lda #>&tm
        sta &px+PX_TILEMAP+2
        lda #&div
        sta &px+PX_DIVISOR
        stz &px+PX_OFFSETX
        stz &px+PX_OFFSETY
        MEND

;-----------------------------------------------------------
; _ParallaxScroll - Update parallax layer scroll
;
; INPUT:
;   &px = parallax structure
;   &dx = main layer X scroll delta
;   &dy = main layer Y scroll delta
;
; The layer scrolls at dx/divisor, dy/divisor speed.
;-----------------------------------------------------------
        MACRO
&lab    _ParallaxScroll &px,&dx,&dy
&lab    ; Divide dx by divisor
        lda #&dx
        ldx &px+PX_DIVISOR
@pxs_xdiv
        cpx #1
        beq @pxs_xdone
        cmp #$8000              ; Check sign
        ror a                   ; Arithmetic shift right
        dex
        bra @pxs_xdiv
@pxs_xdone
        clc
        adc &px+PX_OFFSETX
        sta &px+PX_OFFSETX
        ; Divide dy by divisor
        lda #&dy
        ldx &px+PX_DIVISOR
@pxs_ydiv
        cpx #1
        beq @pxs_ydone
        cmp #$8000
        ror a
        dex
        bra @pxs_ydiv
@pxs_ydone
        clc
        adc &px+PX_OFFSETY
        sta &px+PX_OFFSETY
        MEND


