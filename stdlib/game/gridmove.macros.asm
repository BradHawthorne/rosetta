;-----------------------------------------------------------
; gridmove.macros.asm - Grid-Based Movement System
; Part of the Rosetta Standard Library
;
; Provides tile-by-tile movement:
; - Smooth pixel interpolation
; - Turn-based or real-time modes
; - Movement queuing
; - Collision with grid obstacles
;-----------------------------------------------------------

;-----------------------------------------------------------
; GRID MOVER STRUCTURE
;
;   +0: Grid X (word, tile units)
;   +2: Grid Y (word, tile units)
;   +4: Pixel X (word, screen position)
;   +6: Pixel Y (word, screen position)
;   +8: Target grid X (word)
;  +10: Target grid Y (word)
;  +12: Move progress (word, 0-255)
;  +14: Move speed (word, progress per frame)
;  +16: Tile size (word, pixels)
;  +18: Facing direction (word, 0-3)
;  +20: State (word)
;  +22: Queue (word * 4, queued directions)
;  +30: Queue count (word)
;-----------------------------------------------------------

GMOV_GRIDX      equ 0
GMOV_GRIDY      equ 2
GMOV_PIXELX     equ 4
GMOV_PIXELY     equ 6
GMOV_TARGETX    equ 8
GMOV_TARGETY    equ 10
GMOV_PROGRESS   equ 12
GMOV_SPEED      equ 14
GMOV_TILESIZE   equ 16
GMOV_FACING     equ 18
GMOV_STATE      equ 20
GMOV_QUEUE      equ 22
GMOV_QCOUNT     equ 30
GMOV_SIZE       equ 32

; Movement states
GMOVST_IDLE     equ 0           ; Standing still
GMOVST_MOVING   equ 1           ; Moving between tiles
GMOVST_BLOCKED  equ 2           ; Movement blocked

; Directions
GDIR_UP         equ 0
GDIR_RIGHT      equ 1
GDIR_DOWN       equ 2
GDIR_LEFT       equ 3

; Direction deltas (X, Y)
; UP    = ( 0, -1)
; RIGHT = (+1,  0)
; DOWN  = ( 0, +1)
; LEFT  = (-1,  0)

;-----------------------------------------------------------
; _GridMoverInit - Initialize grid mover
;
; INPUT:
;   &mov = mover structure
;   &gridx, &gridy = starting grid position
;   &tilesize = pixels per tile
;   &speed = movement speed (1-32 recommended)
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverInit &mov,&gridx,&gridy,&tilesize,&speed
&lab    lda #&gridx
        sta &mov+GMOV_GRIDX
        sta &mov+GMOV_TARGETX
        lda #&gridy
        sta &mov+GMOV_GRIDY
        sta &mov+GMOV_TARGETY
        ; Calculate pixel position
        lda #&gridx
        ldx #&tilesize
        stx @gmi_ts
        tay
        lda #0
@gmi_mx dey
        bmi @gmi_mxd
        clc
        adc @gmi_ts
        bra @gmi_mx
@gmi_mxd
        sta &mov+GMOV_PIXELX
        lda #&gridy
        tay
        lda #0
@gmi_my dey
        bmi @gmi_myd
        clc
        adc @gmi_ts
        bra @gmi_my
@gmi_myd
        sta &mov+GMOV_PIXELY
        stz &mov+GMOV_PROGRESS
        lda #&speed
        sta &mov+GMOV_SPEED
        lda #&tilesize
        sta &mov+GMOV_TILESIZE
        lda #GDIR_DOWN
        sta &mov+GMOV_FACING
        lda #GMOVST_IDLE
        sta &mov+GMOV_STATE
        stz &mov+GMOV_QCOUNT
        bra @gmi_exit
@gmi_ts ds 2
@gmi_exit
        MEND

;-----------------------------------------------------------
; _GridMoverMove - Request movement in direction
;
; INPUT:
;   &mov = mover structure
;   A = direction (GDIR_*)
;
; OUTPUT:
;   C = set if movement started, clear if blocked/busy
;
; Pass collision check callback or use _GridMoverMoveCheck.
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverMove &mov
&lab    sta @gmm_dir
        sta &mov+GMOV_FACING
        ; Check if already moving
        lda &mov+GMOV_STATE
        cmp #GMOVST_MOVING
        beq @gmm_queue
        ; Calculate target
        lda &mov+GMOV_GRIDX
        sta @gmm_tx
        lda &mov+GMOV_GRIDY
        sta @gmm_ty
        lda @gmm_dir
        cmp #GDIR_UP
        beq @gmm_up
        cmp #GDIR_RIGHT
        beq @gmm_right
        cmp #GDIR_DOWN
        beq @gmm_down
        ; LEFT
        dec @gmm_tx
        bra @gmm_start
@gmm_up
        dec @gmm_ty
        bra @gmm_start
@gmm_right
        inc @gmm_tx
        bra @gmm_start
@gmm_down
        inc @gmm_ty
@gmm_start
        ; Store target
        lda @gmm_tx
        sta &mov+GMOV_TARGETX
        lda @gmm_ty
        sta &mov+GMOV_TARGETY
        ; Start movement
        stz &mov+GMOV_PROGRESS
        lda #GMOVST_MOVING
        sta &mov+GMOV_STATE
        sec
        bra @gmm_done
@gmm_queue
        ; Queue the move if room
        lda &mov+GMOV_QCOUNT
        cmp #4
        bcs @gmm_fail
        asl a
        clc
        adc #GMOV_QUEUE
        tay
        lda @gmm_dir
        sta &mov,y
        inc &mov+GMOV_QCOUNT
        sec
        bra @gmm_done
@gmm_fail
        clc
@gmm_done
        bra @gmm_exit
@gmm_dir ds 2
@gmm_tx ds 2
@gmm_ty ds 2
@gmm_exit
        MEND

;-----------------------------------------------------------
; _GridMoverUpdate - Update movement interpolation
;
; INPUT:
;   &mov = mover structure
;
; OUTPUT:
;   A = 1 if just finished move, 0 otherwise
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverUpdate &mov
&lab    lda &mov+GMOV_STATE
        cmp #GMOVST_MOVING
        bne @gmu_idle
        ; Advance progress
        lda &mov+GMOV_PROGRESS
        clc
        adc &mov+GMOV_SPEED
        cmp #256
        bcc @gmu_interp
        ; Movement complete
        lda #256
        sta &mov+GMOV_PROGRESS
        ; Snap to target
        lda &mov+GMOV_TARGETX
        sta &mov+GMOV_GRIDX
        lda &mov+GMOV_TARGETY
        sta &mov+GMOV_GRIDY
        ; Calculate final pixel position
        lda &mov+GMOV_GRIDX
        ldx &mov+GMOV_TILESIZE
        stx @gmu_ts
        tay
        lda #0
@gmu_px dey
        bmi @gmu_pxd
        clc
        adc @gmu_ts
        bra @gmu_px
@gmu_pxd
        sta &mov+GMOV_PIXELX
        lda &mov+GMOV_GRIDY
        tay
        lda #0
@gmu_py dey
        bmi @gmu_pyd
        clc
        adc @gmu_ts
        bra @gmu_py
@gmu_pyd
        sta &mov+GMOV_PIXELY
        ; Check queue
        lda &mov+GMOV_QCOUNT
        beq @gmu_finish
        ; Process queued move
        lda &mov+GMOV_QUEUE
        sta @gmu_ndir
        ; Shift queue
        lda &mov+GMOV_QUEUE+2
        sta &mov+GMOV_QUEUE
        lda &mov+GMOV_QUEUE+4
        sta &mov+GMOV_QUEUE+2
        lda &mov+GMOV_QUEUE+6
        sta &mov+GMOV_QUEUE+4
        dec &mov+GMOV_QCOUNT
        ; Start next move
        lda @gmu_ndir
        _GridMoverMove &mov
        lda #1
        bra @gmu_done
@gmu_finish
        lda #GMOVST_IDLE
        sta &mov+GMOV_STATE
        stz &mov+GMOV_PROGRESS
        lda #1
        bra @gmu_done
@gmu_interp
        sta &mov+GMOV_PROGRESS
        ; Interpolate pixel position
        ; pixel = start + (target - start) * progress / 256
        ; Simplified: start + delta * progress / 256
        ; Start pixel X
        lda &mov+GMOV_GRIDX
        ldx &mov+GMOV_TILESIZE
        stx @gmu_ts
        tay
        lda #0
@gmu_sx dey
        bmi @gmu_sxd
        clc
        adc @gmu_ts
        bra @gmu_sx
@gmu_sxd
        sta @gmu_spx
        ; Target pixel X
        lda &mov+GMOV_TARGETX
        tay
        lda #0
@gmu_tx dey
        bmi @gmu_txd
        clc
        adc @gmu_ts
        bra @gmu_tx
@gmu_txd
        sta @gmu_tpx
        ; Delta X
        sec
        sbc @gmu_spx
        sta @gmu_dx
        ; Interpolate: start + delta * progress / 256
        lda @gmu_dx
        sta @gmu_m1
        lda &mov+GMOV_PROGRESS
        sta @gmu_m2
        ; Signed multiply (simplified)
        lda @gmu_m1
        bpl @gmu_xpos
        eor #$FFFF
        inc a
        sta @gmu_m1
        lda #1
        sta @gmu_neg
        bra @gmu_xmul
@gmu_xpos
        stz @gmu_neg
@gmu_xmul
        lda #0
        ldx #8
@gmu_xml
        lsr @gmu_m2
        bcc @gmu_xna
        clc
        adc @gmu_m1
@gmu_xna
        asl @gmu_m1
        dex
        bne @gmu_xml
        ; Divide by 256 (use high byte)
        xba
        and #$00FF
        ldx @gmu_neg
        beq @gmu_xadd
        eor #$FFFF
        inc a
@gmu_xadd
        clc
        adc @gmu_spx
        sta &mov+GMOV_PIXELX
        ; Same for Y
        lda &mov+GMOV_GRIDY
        tay
        lda #0
@gmu_sy dey
        bmi @gmu_syd
        clc
        adc @gmu_ts
        bra @gmu_sy
@gmu_syd
        sta @gmu_spy
        lda &mov+GMOV_TARGETY
        tay
        lda #0
@gmu_ty dey
        bmi @gmu_tyd
        clc
        adc @gmu_ts
        bra @gmu_ty
@gmu_tyd
        sec
        sbc @gmu_spy
        sta @gmu_dy
        lda @gmu_dy
        bpl @gmu_ypos
        eor #$FFFF
        inc a
        sta @gmu_m1
        lda #1
        sta @gmu_neg
        bra @gmu_ymul
@gmu_ypos
        sta @gmu_m1
        stz @gmu_neg
@gmu_ymul
        lda &mov+GMOV_PROGRESS
        sta @gmu_m2
        lda #0
        ldx #8
@gmu_yml
        lsr @gmu_m2
        bcc @gmu_yna
        clc
        adc @gmu_m1
@gmu_yna
        asl @gmu_m1
        dex
        bne @gmu_yml
        xba
        and #$00FF
        ldx @gmu_neg
        beq @gmu_yadd
        eor #$FFFF
        inc a
@gmu_yadd
        clc
        adc @gmu_spy
        sta &mov+GMOV_PIXELY
        lda #0
        bra @gmu_done
@gmu_idle
        lda #0
@gmu_done
        bra @gmu_exit
@gmu_ts ds 2
@gmu_spx ds 2
@gmu_tpx ds 2
@gmu_spy ds 2
@gmu_dx ds 2
@gmu_dy ds 2
@gmu_m1 ds 2
@gmu_m2 ds 2
@gmu_neg ds 2
@gmu_ndir ds 2
@gmu_exit
        MEND

;-----------------------------------------------------------
; _GridMoverIsMoving - Check if currently moving
;
; INPUT:
;   &mov = mover structure
;
; OUTPUT:
;   Z = clear if moving
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverIsMoving &mov
&lab    lda &mov+GMOV_STATE
        cmp #GMOVST_MOVING
        MEND

;-----------------------------------------------------------
; _GridMoverGetPixelPos - Get current pixel position
;
; INPUT:
;   &mov = mover structure
;
; OUTPUT:
;   A = pixel X
;   X = pixel Y
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverGetPixelPos &mov
&lab    ldx &mov+GMOV_PIXELY
        lda &mov+GMOV_PIXELX
        MEND

;-----------------------------------------------------------
; _GridMoverGetGridPos - Get current grid position
;
; INPUT:
;   &mov = mover structure
;
; OUTPUT:
;   A = grid X
;   X = grid Y
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverGetGridPos &mov
&lab    ldx &mov+GMOV_GRIDY
        lda &mov+GMOV_GRIDX
        MEND

;-----------------------------------------------------------
; _GridMoverGetFacing - Get current facing direction
;
; INPUT:
;   &mov = mover structure
;
; OUTPUT:
;   A = direction (GDIR_*)
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverGetFacing &mov
&lab    lda &mov+GMOV_FACING
        MEND

;-----------------------------------------------------------
; _GridMoverSetPos - Teleport to grid position
;
; INPUT:
;   &mov = mover structure
;   A = grid X
;   X = grid Y
;-----------------------------------------------------------
        MACRO
&lab    _GridMoverSetPos &mov
&lab    sta &mov+GMOV_GRIDX
        sta &mov+GMOV_TARGETX
        stx &mov+GMOV_GRIDY
        stx &mov+GMOV_TARGETY
        ; Calculate pixel
        tay
        lda #0
        ldx &mov+GMOV_TILESIZE
        stx @gmsp_ts
@gmsp_x dey
        bmi @gmsp_xd
        clc
        adc @gmsp_ts
        bra @gmsp_x
@gmsp_xd
        sta &mov+GMOV_PIXELX
        lda &mov+GMOV_GRIDY
        tay
        lda #0
@gmsp_y dey
        bmi @gmsp_yd
        clc
        adc @gmsp_ts
        bra @gmsp_y
@gmsp_yd
        sta &mov+GMOV_PIXELY
        lda #GMOVST_IDLE
        sta &mov+GMOV_STATE
        stz &mov+GMOV_PROGRESS
        stz &mov+GMOV_QCOUNT
        bra @gmsp_exit
@gmsp_ts ds 2
@gmsp_exit
        MEND


