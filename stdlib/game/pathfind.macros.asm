;-----------------------------------------------------------
; pathfind.macros.asm - Simple Pathfinding
; Part of the Rosetta Standard Library
;
; Provides basic pathfinding for games:
; - 4-directional grid movement
; - Simple A* for small grids
; - Line-of-sight checks
; - Waypoint following
;-----------------------------------------------------------

;-----------------------------------------------------------
; PATHFINDING CONSTANTS
;-----------------------------------------------------------

; Maximum path length
PATH_MAX_LEN    equ 32

; Directions
PDIR_UP         equ 0
PDIR_DOWN       equ 1
PDIR_LEFT       equ 2
PDIR_RIGHT      equ 3
PDIR_NONE       equ $FF

; Tile types for collision
TILE_OPEN       equ 0
TILE_BLOCKED    equ 1

;-----------------------------------------------------------
; PATH STRUCTURE
;
;   +0: Path length (number of steps)
;   +2: Current step index
;   +4: Steps (array of direction bytes)
;-----------------------------------------------------------

PATH_LEN        equ 0
PATH_INDEX      equ 2
PATH_STEPS      equ 4
PATH_SIZE       equ PATH_STEPS+PATH_MAX_LEN

;-----------------------------------------------------------
; GRID MAP STRUCTURE
;
;   +0: Width (tiles)
;   +2: Height (tiles)
;   +4: Data pointer (long)
;   +8: Tile size (pixels)
;-----------------------------------------------------------

GRID_WIDTH      equ 0
GRID_HEIGHT     equ 2
GRID_DATA       equ 4
GRID_TILESIZE   equ 8
GRID_SIZE       equ 10

;-----------------------------------------------------------
; _GridInit - Initialize pathfinding grid
;
; INPUT:
;   &grid = grid structure
;   &data = tile data pointer
;   &w = width in tiles
;   &h = height in tiles
;   &tilesize = pixels per tile
;-----------------------------------------------------------
        MACRO
&lab    _GridInit &grid,&data,&w,&h,&tilesize
&lab    lda #&w
        sta &grid+GRID_WIDTH
        lda #&h
        sta &grid+GRID_HEIGHT
        lda #<&data
        sta &grid+GRID_DATA
        lda #>&data
        sta &grid+GRID_DATA+2
        lda #&tilesize
        sta &grid+GRID_TILESIZE
        MEND

;-----------------------------------------------------------
; _GridIsBlocked - Check if tile is blocked
;
; INPUT:
;   &grid = grid structure
;   A = tile X
;   X = tile Y
;
; OUTPUT:
;   Z = clear if blocked
;-----------------------------------------------------------
        MACRO
&lab    _GridIsBlocked &grid
&lab    sta @gib_tx
        stx @gib_ty
        ; Check bounds
        cmp &grid+GRID_WIDTH
        bcs @gib_blocked        ; Out of bounds = blocked
        txa
        cmp &grid+GRID_HEIGHT
        bcs @gib_blocked
        ; Calculate offset: y * width + x
        lda @gib_ty
        ldx &grid+GRID_WIDTH
        beq @gib_open
        ; Multiply ty * width
        sta @gib_off
        lda #0
@gib_mul
        clc
        adc @gib_off
        dex
        bne @gib_mul
        ; Add x
        clc
        adc @gib_tx
        tay
        ; Get tile value
        lda [&grid+GRID_DATA],y
        and #$FF
        beq @gib_open
@gib_blocked
        lda #1
        bra @gib_done
@gib_open
        lda #0
@gib_done
        bra @gib_exit
@gib_tx ds 2
@gib_ty ds 2
@gib_off ds 2
@gib_exit
        MEND

;-----------------------------------------------------------
; _PathInit - Initialize path structure
;
; INPUT:
;   &path = path structure
;-----------------------------------------------------------
        MACRO
&lab    _PathInit &path
&lab    stz &path+PATH_LEN
        stz &path+PATH_INDEX
        MEND

;-----------------------------------------------------------
; _PathAddStep - Add step to path
;
; INPUT:
;   &path = path structure
;   A = direction
;
; OUTPUT:
;   C = set if path full
;-----------------------------------------------------------
        MACRO
&lab    _PathAddStep &path
&lab    sta @pas_dir
        lda &path+PATH_LEN
        cmp #PATH_MAX_LEN
        bcs @pas_full
        ; Add step
        tay
        lda @pas_dir
        sta &path+PATH_STEPS,y
        inc &path+PATH_LEN
        clc
        bra @pas_done
@pas_full
        sec
@pas_done
        bra @pas_exit
@pas_dir ds 2
@pas_exit
        MEND

;-----------------------------------------------------------
; _PathGetNext - Get next step in path
;
; INPUT:
;   &path = path structure
;
; OUTPUT:
;   A = direction (or PDIR_NONE if done)
;-----------------------------------------------------------
        MACRO
&lab    _PathGetNext &path
&lab    lda &path+PATH_INDEX
        cmp &path+PATH_LEN
        bcs @pgn_done
        ; Get step
        tay
        lda &path+PATH_STEPS,y
        and #$FF
        inc &path+PATH_INDEX
        bra @pgn_exit
@pgn_done
        lda #PDIR_NONE
@pgn_exit
        MEND

;-----------------------------------------------------------
; _PathIsDone - Check if path is complete
;
; INPUT:
;   &path = path structure
;
; OUTPUT:
;   Z = clear if done
;-----------------------------------------------------------
        MACRO
&lab    _PathIsDone &path
&lab    lda &path+PATH_INDEX
        cmp &path+PATH_LEN
        beq @pid_done
        lda #0
        bra @pid_exit
@pid_done
        lda #1
@pid_exit
        MEND

;-----------------------------------------------------------
; _PathFind - Find path between two points (simple)
;
; INPUT:
;   &grid = grid structure
;   &path = path structure to fill
;   &sx = start X (tile)
;   &sy = start Y (tile)
;   &dx = destination X (tile)
;   &dy = destination Y (tile)
;
; OUTPUT:
;   A = path length (0 if no path)
;
; Uses simple greedy approach - not optimal but fast.
;-----------------------------------------------------------
        MACRO
&lab    _PathFind &grid,&path,&sx,&sy,&dx,&dy
&lab    _PathInit &path
        ; Current position
        lda #&sx
        sta @pf_cx
        lda #&sy
        sta @pf_cy
        stz @pf_steps
@pf_loop
        ; Check if arrived
        lda @pf_cx
        cmp #&dx
        bne @pf_move
        lda @pf_cy
        cmp #&dy
        beq @pf_done
@pf_move
        ; Check step limit
        inc @pf_steps
        lda @pf_steps
        cmp #PATH_MAX_LEN
        bcs @pf_fail
        ; Decide direction (greedy)
        lda #&dx
        sec
        sbc @pf_cx
        beq @pf_vert            ; Same X, go vertical
        bmi @pf_left
        ; Try right
        lda @pf_cx
        inc a
        ldx @pf_cy
        _GridIsBlocked &grid
        bne @pf_vert            ; Blocked, try vertical
        inc @pf_cx
        lda #PDIR_RIGHT
        _PathAddStep &path
        bra @pf_loop
@pf_left
        ; Try left
        lda @pf_cx
        dec a
        ldx @pf_cy
        _GridIsBlocked &grid
        bne @pf_vert
        dec @pf_cx
        lda #PDIR_LEFT
        _PathAddStep &path
        bra @pf_loop
@pf_vert
        lda #&dy
        sec
        sbc @pf_cy
        beq @pf_horiz           ; Same Y, go horizontal
        bmi @pf_up
        ; Try down
        lda @pf_cx
        ldx @pf_cy
        inx
        _GridIsBlocked &grid
        bne @pf_horiz
        inc @pf_cy
        lda #PDIR_DOWN
        _PathAddStep &path
        bra @pf_loop
@pf_up
        ; Try up
        lda @pf_cx
        ldx @pf_cy
        dex
        _GridIsBlocked &grid
        bne @pf_horiz
        dec @pf_cy
        lda #PDIR_UP
        _PathAddStep &path
        bra @pf_loop
@pf_horiz
        ; Try horizontal again with alternates
        lda #&dx
        cmp @pf_cx
        beq @pf_fail            ; Stuck
        bcc @pf_tryleft2
        ; Try right
        lda @pf_cx
        inc a
        ldx @pf_cy
        _GridIsBlocked &grid
        bne @pf_fail
        inc @pf_cx
        lda #PDIR_RIGHT
        _PathAddStep &path
        bra @pf_loop
@pf_tryleft2
        lda @pf_cx
        dec a
        ldx @pf_cy
        _GridIsBlocked &grid
        bne @pf_fail
        dec @pf_cx
        lda #PDIR_LEFT
        _PathAddStep &path
        bra @pf_loop
@pf_fail
        stz &path+PATH_LEN
        lda #0
        bra @pf_exit
@pf_done
        lda &path+PATH_LEN
@pf_exit
        bra @pf_fin
@pf_cx  ds 2
@pf_cy  ds 2
@pf_steps ds 2
@pf_fin
        MEND

;-----------------------------------------------------------
; _PathStepToOffset - Convert direction to X/Y offset
;
; INPUT:
;   A = direction
;
; OUTPUT:
;   A = X offset (-1, 0, or 1)
;   X = Y offset (-1, 0, or 1)
;-----------------------------------------------------------
        MACRO
&lab    _PathStepToOffset
&lab    cmp #PDIR_UP
        beq @psto_up
        cmp #PDIR_DOWN
        beq @psto_down
        cmp #PDIR_LEFT
        beq @psto_left
        cmp #PDIR_RIGHT
        beq @psto_right
        ; None/invalid
        lda #0
        ldx #0
        bra @psto_done
@psto_up
        lda #0
        ldx #$FFFF              ; -1
        bra @psto_done
@psto_down
        lda #0
        ldx #1
        bra @psto_done
@psto_left
        lda #$FFFF              ; -1
        ldx #0
        bra @psto_done
@psto_right
        lda #1
        ldx #0
@psto_done
        MEND

;-----------------------------------------------------------
; _LineOfSight - Check line of sight between points
;
; INPUT:
;   &grid = grid structure
;   &x1 = start X (tile)
;   &y1 = start Y (tile)
;   &x2 = end X (tile)
;   &y2 = end Y (tile)
;
; OUTPUT:
;   Z = clear if clear line of sight
;
; Uses simple Bresenham-like stepping.
;-----------------------------------------------------------
        MACRO
&lab    _LineOfSight &grid,&x1,&y1,&x2,&y2
&lab    lda #&x1
        sta @los_cx
        lda #&y1
        sta @los_cy
        ; Calculate deltas
        lda #&x2
        sec
        sbc #&x1
        sta @los_dx
        bpl @los_dxpos
        eor #$FFFF
        inc a
        sta @los_adx
        bra @los_dy
@los_dxpos
        sta @los_adx
@los_dy lda #&y2
        sec
        sbc #&y1
        sta @los_dy
        bpl @los_dypos
        eor #$FFFF
        inc a
        sta @los_ady
        bra @los_loop
@los_dypos
        sta @los_ady
@los_loop
        ; Check if arrived
        lda @los_cx
        cmp #&x2
        bne @los_step
        lda @los_cy
        cmp #&y2
        beq @los_clear
@los_step
        ; Move toward target
        lda @los_adx
        cmp @los_ady
        bcc @los_ystep
        ; X step
        lda @los_dx
        bmi @los_xleft
        inc @los_cx
        bra @los_check
@los_xleft
        dec @los_cx
        bra @los_check
@los_ystep
        lda @los_dy
        bmi @los_yup
        inc @los_cy
        bra @los_check
@los_yup
        dec @los_cy
@los_check
        ; Check if blocked
        lda @los_cx
        ldx @los_cy
        _GridIsBlocked &grid
        beq @los_loop           ; Clear, continue
        ; Blocked
        lda #0
        bra @los_done
@los_clear
        lda #1
@los_done
        bra @los_exit
@los_cx ds 2
@los_cy ds 2
@los_dx ds 2
@los_dy ds 2
@los_adx ds 2
@los_ady ds 2
@los_exit
        MEND


