;-----------------------------------------------------------
; procgen.macros.asm - Procedural Generation System
; Part of the Rosetta Standard Library
;
; Provides random content generation:
; - Dungeon/maze generation
; - Room placement
; - Corridor connection
; - Item/enemy placement
;-----------------------------------------------------------

;-----------------------------------------------------------
; PROCGEN ROOM STRUCTURE
;
;   +0: X position (word, tiles)
;   +2: Y position (word, tiles)
;   +4: Width (word, tiles)
;   +6: Height (word, tiles)
;   +8: Type (word)
;  +10: Connected flags (word, bitmask of connected rooms)
;-----------------------------------------------------------

PGROOM_X        equ 0
PGROOM_Y        equ 2
PGROOM_W        equ 4
PGROOM_H        equ 6
PGROOM_TYPE     equ 8
PGROOM_CONN     equ 10
PGROOM_SIZE     equ 12

; Room types
ROOMTYPE_NORMAL equ 0
ROOMTYPE_START  equ 1
ROOMTYPE_EXIT   equ 2
ROOMTYPE_BOSS   equ 3
ROOMTYPE_TREASURE equ 4
ROOMTYPE_SECRET equ 5

;-----------------------------------------------------------
; PROCGEN MAP STRUCTURE
;
;   +0: Tile data pointer (long)
;   +4: Width (word, tiles)
;   +6: Height (word, tiles)
;   +8: Room array pointer (long)
;  +12: Room count (word)
;  +14: Max rooms (word)
;  +16: Random seed (long)
;  +20: Start room index (word)
;  +22: Exit room index (word)
;-----------------------------------------------------------

PGMAP_DATA      equ 0
PGMAP_WIDTH     equ 4
PGMAP_HEIGHT    equ 6
PGMAP_ROOMS     equ 8
PGMAP_ROOMCNT   equ 12
PGMAP_ROOMMAX   equ 14
PGMAP_SEED      equ 16
PGMAP_START     equ 20
PGMAP_EXIT      equ 22
PGMAP_SIZE      equ 24

; Tile types
TILE_WALL       equ 0
TILE_FLOOR      equ 1
TILE_DOOR       equ 2
TILE_CORRIDOR   equ 3
TILE_STAIRS_UP  equ 4
TILE_STAIRS_DN  equ 5

;-----------------------------------------------------------
; _ProcGenMapInit - Initialize procedural map
;
; INPUT:
;   &map = map structure
;   &tiles = tile data buffer
;   &width, &height = map size
;   &rooms = room array
;   &maxrooms = max room count
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenMapInit &map,&tiles,&width,&height,&rooms,&maxrooms
&lab    lda #<&tiles
        sta &map+PGMAP_DATA
        lda #>&tiles
        sta &map+PGMAP_DATA+2
        lda #&width
        sta &map+PGMAP_WIDTH
        lda #&height
        sta &map+PGMAP_HEIGHT
        lda #<&rooms
        sta &map+PGMAP_ROOMS
        lda #>&rooms
        sta &map+PGMAP_ROOMS+2
        stz &map+PGMAP_ROOMCNT
        lda #&maxrooms
        sta &map+PGMAP_ROOMMAX
        stz &map+PGMAP_SEED
        stz &map+PGMAP_SEED+2
        stz &map+PGMAP_START
        stz &map+PGMAP_EXIT
        MEND

;-----------------------------------------------------------
; _ProcGenSetSeed - Set random seed
;
; INPUT:
;   &map = map structure
;   A = seed low word
;   X = seed high word
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenSetSeed &map
&lab    sta &map+PGMAP_SEED
        stx &map+PGMAP_SEED+2
        MEND

;-----------------------------------------------------------
; _ProcGenRand - Get random number (internal)
;
; Simple XORshift for deterministic generation.
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenRand &map
&lab    ; XORshift: seed ^= seed << 7; seed ^= seed >> 9; seed ^= seed << 8
        lda &map+PGMAP_SEED
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        eor &map+PGMAP_SEED
        sta &map+PGMAP_SEED
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        eor &map+PGMAP_SEED
        sta &map+PGMAP_SEED
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        eor &map+PGMAP_SEED
        sta &map+PGMAP_SEED
        MEND

;-----------------------------------------------------------
; _ProcGenFillWalls - Fill map with walls
;
; INPUT:
;   &map = map structure
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenFillWalls &map
&lab    ; Calculate total tiles
        lda &map+PGMAP_WIDTH
        sta @pgfw_w
        lda &map+PGMAP_HEIGHT
        sta @pgfw_h
        ; Multiply for total
        lda #0
        ldx @pgfw_h
@pgfw_mul
        dex
        bmi @pgfw_md
        clc
        adc @pgfw_w
        bra @pgfw_mul
@pgfw_md
        sta @pgfw_total
        ; Fill with walls
        ldy #0
@pgfw_lp
        cpy @pgfw_total
        bcs @pgfw_done
        lda #TILE_WALL
        sta [&map+PGMAP_DATA],y
        iny
        bra @pgfw_lp
@pgfw_done
        bra @pgfw_exit
@pgfw_w ds 2
@pgfw_h ds 2
@pgfw_total ds 2
@pgfw_exit
        MEND

;-----------------------------------------------------------
; _ProcGenPlaceRoom - Attempt to place a room
;
; INPUT:
;   &map = map structure
;
; OUTPUT:
;   A = room index if placed, $FFFF if failed
;
; Tries random positions until success or max attempts.
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenPlaceRoom &map
&lab    ; Check room limit
        lda &map+PGMAP_ROOMCNT
        cmp &map+PGMAP_ROOMMAX
        bcs @pgpr_fail
        ; Try multiple placements
        lda #20
        sta @pgpr_tries
@pgpr_try
        lda @pgpr_tries
        beq @pgpr_fail
        dec @pgpr_tries
        ; Random room size (4-10)
        _ProcGenRand &map
        and #$0007
        clc
        adc #4
        sta @pgpr_w
        _ProcGenRand &map
        and #$0007
        clc
        adc #4
        sta @pgpr_h
        ; Random position
        _ProcGenRand &map
        and #$003F              ; 0-63
        sta @pgpr_x
        ; Ensure fits
        lda &map+PGMAP_WIDTH
        sec
        sbc @pgpr_w
        sec
        sbc #2                  ; Border
        cmp @pgpr_x
        bcc @pgpr_try
        _ProcGenRand &map
        and #$003F
        sta @pgpr_y
        lda &map+PGMAP_HEIGHT
        sec
        sbc @pgpr_h
        sec
        sbc #2
        cmp @pgpr_y
        bcc @pgpr_try
        ; Ensure minimum distance from edges
        lda @pgpr_x
        cmp #2
        bcc @pgpr_try
        lda @pgpr_y
        cmp #2
        bcc @pgpr_try
        ; Check overlap with existing rooms
        stz @pgpr_idx
@pgpr_chk
        lda @pgpr_idx
        cmp &map+PGMAP_ROOMCNT
        bcs @pgpr_ok
        ; Calculate room offset
        asl a
        sta @pgpr_t
        asl a
        asl a
        clc
        adc @pgpr_t
        adc @pgpr_t             ; *12 = PGROOM_SIZE
        tay
        ; Get existing room bounds
        lda [&map+PGMAP_ROOMS],y
        sta @pgpr_ox            ; Other X
        iny
        iny
        lda [&map+PGMAP_ROOMS],y
        sta @pgpr_oy
        iny
        iny
        lda [&map+PGMAP_ROOMS],y
        sta @pgpr_ow
        iny
        iny
        lda [&map+PGMAP_ROOMS],y
        sta @pgpr_oh
        ; Check overlap with padding
        ; new_x + new_w + 2 < other_x OR other_x + other_w + 2 < new_x
        lda @pgpr_x
        clc
        adc @pgpr_w
        adc #2
        cmp @pgpr_ox
        bcc @pgpr_nxt           ; No overlap
        lda @pgpr_ox
        clc
        adc @pgpr_ow
        adc #2
        cmp @pgpr_x
        bcc @pgpr_nxt           ; No overlap
        ; Same for Y
        lda @pgpr_y
        clc
        adc @pgpr_h
        adc #2
        cmp @pgpr_oy
        bcc @pgpr_nxt
        lda @pgpr_oy
        clc
        adc @pgpr_oh
        adc #2
        cmp @pgpr_y
        bcc @pgpr_nxt
        ; Overlap - try again
        bra @pgpr_try
@pgpr_nxt
        inc @pgpr_idx
        bra @pgpr_chk
@pgpr_ok
        ; Place room
        lda &map+PGMAP_ROOMCNT
        sta @pgpr_ridx
        asl a
        sta @pgpr_t
        asl a
        asl a
        clc
        adc @pgpr_t
        adc @pgpr_t
        tay
        lda @pgpr_x
        sta [&map+PGMAP_ROOMS],y
        iny
        iny
        lda @pgpr_y
        sta [&map+PGMAP_ROOMS],y
        iny
        iny
        lda @pgpr_w
        sta [&map+PGMAP_ROOMS],y
        iny
        iny
        lda @pgpr_h
        sta [&map+PGMAP_ROOMS],y
        iny
        iny
        lda #ROOMTYPE_NORMAL
        sta [&map+PGMAP_ROOMS],y
        iny
        iny
        lda #0
        sta [&map+PGMAP_ROOMS],y        ; No connections yet
        inc &map+PGMAP_ROOMCNT
        ; Carve room into tile map
        lda @pgpr_y
        sta @pgpr_cy
@pgpr_row
        lda @pgpr_cy
        sec
        sbc @pgpr_y
        cmp @pgpr_h
        bcs @pgpr_carved
        ; Calculate row offset
        lda @pgpr_cy
        ldx &map+PGMAP_WIDTH
        stx @pgpr_mul
        tay
        lda #0
@pgpr_rm
        dey
        bmi @pgpr_rmd
        clc
        adc @pgpr_mul
        bra @pgpr_rm
@pgpr_rmd
        clc
        adc @pgpr_x
        sta @pgpr_off
        ; Carve row
        lda @pgpr_x
        sta @pgpr_cx
@pgpr_col
        lda @pgpr_cx
        sec
        sbc @pgpr_x
        cmp @pgpr_w
        bcs @pgpr_nxtr
        ldy @pgpr_off
        lda #TILE_FLOOR
        sta [&map+PGMAP_DATA],y
        inc @pgpr_off
        inc @pgpr_cx
        bra @pgpr_col
@pgpr_nxtr
        inc @pgpr_cy
        bra @pgpr_row
@pgpr_carved
        lda @pgpr_ridx
        bra @pgpr_done
@pgpr_fail
        lda #$FFFF
@pgpr_done
        bra @pgpr_exit
@pgpr_tries ds 2
@pgpr_x ds 2
@pgpr_y ds 2
@pgpr_w ds 2
@pgpr_h ds 2
@pgpr_idx ds 2
@pgpr_t ds 2
@pgpr_ox ds 2
@pgpr_oy ds 2
@pgpr_ow ds 2
@pgpr_oh ds 2
@pgpr_ridx ds 2
@pgpr_cx ds 2
@pgpr_cy ds 2
@pgpr_off ds 2
@pgpr_mul ds 2
@pgpr_exit
        MEND

;-----------------------------------------------------------
; _ProcGenConnectRooms - Connect rooms with corridors
;
; INPUT:
;   &map = map structure
;
; Connects each room to nearest unconnected room.
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenConnectRooms &map
&lab    ; For each room, connect to next (simple chain)
        stz @pgcr_i
@pgcr_lp
        lda @pgcr_i
        inc a
        cmp &map+PGMAP_ROOMCNT
        bcs @pgcr_done
        ; Connect room i to room i+1
        ; Get center of room i
        lda @pgcr_i
        asl a
        sta @pgcr_t
        asl a
        asl a
        clc
        adc @pgcr_t
        adc @pgcr_t
        tay
        lda [&map+PGMAP_ROOMS],y        ; X
        sta @pgcr_x1
        iny
        iny
        lda [&map+PGMAP_ROOMS],y        ; Y
        sta @pgcr_y1
        iny
        iny
        lda [&map+PGMAP_ROOMS],y        ; W
        lsr a
        clc
        adc @pgcr_x1
        sta @pgcr_x1                    ; Center X
        iny
        iny
        lda [&map+PGMAP_ROOMS],y        ; H
        lsr a
        clc
        adc @pgcr_y1
        sta @pgcr_y1                    ; Center Y
        ; Get center of room i+1
        lda @pgcr_i
        inc a
        asl a
        sta @pgcr_t
        asl a
        asl a
        clc
        adc @pgcr_t
        adc @pgcr_t
        tay
        lda [&map+PGMAP_ROOMS],y
        sta @pgcr_x2
        iny
        iny
        lda [&map+PGMAP_ROOMS],y
        sta @pgcr_y2
        iny
        iny
        lda [&map+PGMAP_ROOMS],y
        lsr a
        clc
        adc @pgcr_x2
        sta @pgcr_x2
        iny
        iny
        lda [&map+PGMAP_ROOMS],y
        lsr a
        clc
        adc @pgcr_y2
        sta @pgcr_y2
        ; Draw L-shaped corridor
        ; First horizontal
        lda @pgcr_x1
@pgcr_h lda @pgcr_x1
        cmp @pgcr_x2
        beq @pgcr_v
        bcc @pgcr_hr
        ; Go left
        dec @pgcr_x1
        bra @pgcr_hd
@pgcr_hr
        inc @pgcr_x1
@pgcr_hd
        ; Calculate tile offset
        lda @pgcr_y1
        ldx &map+PGMAP_WIDTH
        stx @pgcr_mul
        tay
        lda #0
@pgcr_hm
        dey
        bmi @pgcr_hmd
        clc
        adc @pgcr_mul
        bra @pgcr_hm
@pgcr_hmd
        clc
        adc @pgcr_x1
        tay
        lda #TILE_CORRIDOR
        sta [&map+PGMAP_DATA],y
        bra @pgcr_h
@pgcr_v
        ; Then vertical
        lda @pgcr_y1
        cmp @pgcr_y2
        beq @pgcr_nxt
        bcc @pgcr_vd
        dec @pgcr_y1
        bra @pgcr_vdraw
@pgcr_vd
        inc @pgcr_y1
@pgcr_vdraw
        lda @pgcr_y1
        ldx &map+PGMAP_WIDTH
        stx @pgcr_mul
        tay
        lda #0
@pgcr_vm
        dey
        bmi @pgcr_vmd
        clc
        adc @pgcr_mul
        bra @pgcr_vm
@pgcr_vmd
        clc
        adc @pgcr_x2
        tay
        lda #TILE_CORRIDOR
        sta [&map+PGMAP_DATA],y
        bra @pgcr_v
@pgcr_nxt
        inc @pgcr_i
        bra @pgcr_lp
@pgcr_done
        bra @pgcr_exit
@pgcr_i ds 2
@pgcr_t ds 2
@pgcr_x1 ds 2
@pgcr_y1 ds 2
@pgcr_x2 ds 2
@pgcr_y2 ds 2
@pgcr_mul ds 2
@pgcr_exit
        MEND

;-----------------------------------------------------------
; _ProcGenGenerate - Generate complete dungeon
;
; INPUT:
;   &map = map structure
;   A = number of rooms to try placing
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenGenerate &map
&lab    sta @pgg_rooms
        ; Fill with walls
        _ProcGenFillWalls &map
        ; Place rooms
@pgg_lp lda @pgg_rooms
        beq @pgg_conn
        dec @pgg_rooms
        _ProcGenPlaceRoom &map
        bra @pgg_lp
@pgg_conn
        ; Connect rooms
        _ProcGenConnectRooms &map
        ; Mark start and exit
        lda &map+PGMAP_ROOMCNT
        beq @pgg_done
        ; First room is start
        stz &map+PGMAP_START
        ldy #PGROOM_TYPE
        lda #ROOMTYPE_START
        sta [&map+PGMAP_ROOMS],y
        ; Last room is exit
        lda &map+PGMAP_ROOMCNT
        dec a
        sta &map+PGMAP_EXIT
        asl a
        sta @pgg_t
        asl a
        asl a
        clc
        adc @pgg_t
        adc @pgg_t
        clc
        adc #PGROOM_TYPE
        tay
        lda #ROOMTYPE_EXIT
        sta [&map+PGMAP_ROOMS],y
@pgg_done
        bra @pgg_exit
@pgg_rooms ds 2
@pgg_t  ds 2
@pgg_exit
        MEND

;-----------------------------------------------------------
; _ProcGenGetTile - Get tile at position
;
; INPUT:
;   &map = map structure
;   A = X
;   X = Y
;
; OUTPUT:
;   A = tile type
;-----------------------------------------------------------
        MACRO
&lab    _ProcGenGetTile &map
&lab    sta @pggt_x
        stx @pggt_y
        ; Calculate offset = y * width + x
        lda @pggt_y
        ldx &map+PGMAP_WIDTH
        stx @pggt_w
        tay
        lda #0
@pggt_m dey
        bmi @pggt_md
        clc
        adc @pggt_w
        bra @pggt_m
@pggt_md
        clc
        adc @pggt_x
        tay
        lda [&map+PGMAP_DATA],y
        bra @pggt_exit
@pggt_x ds 2
@pggt_y ds 2
@pggt_w ds 2
@pggt_exit
        MEND


