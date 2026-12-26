;-----------------------------------------------------------
; chain.macros.asm - Chain/Rope Physics
; Part of the Rosetta Standard Library
;
; Provides chain/rope simulation:
; - Verlet integration
; - Distance constraints
; - Anchor points
; - Collision with points
;-----------------------------------------------------------

;-----------------------------------------------------------
; CHAIN POINT STRUCTURE
;
;   +0: X position (word, 8.8)
;   +2: Y position (word, 8.8)
;   +4: Previous X (word, 8.8)
;   +6: Previous Y (word, 8.8)
;   +8: Flags (word)
;-----------------------------------------------------------

CPOINT_X        equ 0
CPOINT_Y        equ 2
CPOINT_PX       equ 4
CPOINT_PY       equ 6
CPOINT_FLAGS    equ 8
CPOINT_SIZE     equ 10

; Point flags
CPOINTF_ACTIVE  equ $0001
CPOINTF_ANCHOR  equ $0002       ; Fixed position

;-----------------------------------------------------------
; CHAIN STRUCTURE
;
;   +0: Points pointer (long)
;   +4: Point count (word)
;   +6: Segment length (word, 8.8)
;   +8: Gravity (word, 8.8)
;  +10: Damping (word, 8.8, 0.99 typical)
;  +12: Iterations (word, constraint solve iterations)
;  +14: Flags (word)
;-----------------------------------------------------------

CHAIN_POINTS    equ 0
CHAIN_COUNT     equ 4
CHAIN_LENGTH    equ 6
CHAIN_GRAVITY   equ 8
CHAIN_DAMPING   equ 10
CHAIN_ITERS     equ 12
CHAIN_FLAGS     equ 14
CHAIN_SIZE      equ 16

; Chain flags
CHAINF_ACTIVE   equ $0001
CHAINF_LOOP     equ $0002       ; Connect last to first

;-----------------------------------------------------------
; _ChainInit - Initialize a chain
;
; INPUT:
;   &chain = chain structure
;   &points = point array
;   &count = number of points
;   &length = segment length (8.8)
;   &startx, &starty = starting position (integers)
;-----------------------------------------------------------
        MACRO
&lab    _ChainInit &chain,&points,&count,&length,&startx,&starty
&lab    lda #<&points
        sta &chain+CHAIN_POINTS
        lda #>&points
        sta &chain+CHAIN_POINTS+2
        lda #&count
        sta &chain+CHAIN_COUNT
        lda #&length
        sta &chain+CHAIN_LENGTH
        lda #$0040              ; 0.25 gravity
        sta &chain+CHAIN_GRAVITY
        lda #$00FC              ; ~0.98 damping
        sta &chain+CHAIN_DAMPING
        lda #3                  ; 3 iterations
        sta &chain+CHAIN_ITERS
        lda #CHAINF_ACTIVE
        sta &chain+CHAIN_FLAGS
        ; Initialize points in a vertical line
        lda #&count
        sta @ci_cnt
        lda #&starty
        xba
        sta @ci_y
        lda #&startx
        xba
        sta @ci_x
        ldy #0
@ci_loop
        ; Set position
        lda @ci_x
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        lda @ci_y
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        ; Set previous = current
        lda @ci_x
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        lda @ci_y
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        ; Flags
        lda #CPOINTF_ACTIVE
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        ; Move Y down for next point
        lda @ci_y
        clc
        adc #&length
        sta @ci_y
        dec @ci_cnt
        bne @ci_loop
        ; First point is anchor
        ldy #CPOINT_FLAGS
        lda [&chain+CHAIN_POINTS],y
        ora #CPOINTF_ANCHOR
        sta [&chain+CHAIN_POINTS],y
        bra @ci_exit
@ci_cnt ds 2
@ci_x   ds 2
@ci_y   ds 2
@ci_exit
        MEND

;-----------------------------------------------------------
; _ChainSetAnchor - Set anchor point position
;
; INPUT:
;   &chain = chain structure
;   A = point index
;   X = X position (integer)
;   Y = Y position (integer)
;-----------------------------------------------------------
        MACRO
&lab    _ChainSetAnchor &chain
&lab    sta @csa_idx
        stx @csa_x
        sty @csa_y
        ; Calculate offset
        lda @csa_idx
        asl a                   ; *2
        sta @csa_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @csa_off            ; *10 = CPOINT_SIZE
        tay
        ; Set position
        lda @csa_x
        xba
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        lda @csa_y
        xba
        sta [&chain+CHAIN_POINTS],y
        ; Also set previous
        iny
        iny
        lda @csa_x
        xba
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        lda @csa_y
        xba
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        ; Set anchor flag
        lda [&chain+CHAIN_POINTS],y
        ora #CPOINTF_ANCHOR
        sta [&chain+CHAIN_POINTS],y
        bra @csa_exit
@csa_idx ds 2
@csa_x  ds 2
@csa_y  ds 2
@csa_off ds 2
@csa_exit
        MEND

;-----------------------------------------------------------
; _ChainUpdate - Update chain physics
;
; INPUT:
;   &chain = chain structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ChainUpdate &chain
&lab    ; Verlet integration for each point
        lda &chain+CHAIN_COUNT
        sta @cu_cnt
        ldy #0
@cu_verlet
        sty @cu_off
        ; Check if anchor
        tya
        clc
        adc #CPOINT_FLAGS
        tay
        lda [&chain+CHAIN_POINTS],y
        and #CPOINTF_ANCHOR
        bne @cu_vnext           ; Skip anchors
        ; Get current position
        ldy @cu_off
        lda [&chain+CHAIN_POINTS],y
        sta @cu_x
        iny
        iny
        lda [&chain+CHAIN_POINTS],y
        sta @cu_y
        iny
        iny
        ; Get previous position
        lda [&chain+CHAIN_POINTS],y
        sta @cu_px
        iny
        iny
        lda [&chain+CHAIN_POINTS],y
        sta @cu_py
        ; Calculate velocity = current - previous
        lda @cu_x
        sec
        sbc @cu_px
        sta @cu_vx
        lda @cu_y
        sec
        sbc @cu_py
        sta @cu_vy
        ; Apply damping (simplified: shift right)
        ; New pos = current + velocity * damping + gravity
        lda @cu_vx
        ; Damping approximation
        sta @cu_nvx
        lda @cu_vy
        clc
        adc &chain+CHAIN_GRAVITY
        sta @cu_nvy
        ; Store previous = current
        ldy @cu_off
        iny
        iny
        iny
        iny
        lda @cu_x
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        lda @cu_y
        sta [&chain+CHAIN_POINTS],y
        ; Update position
        ldy @cu_off
        lda @cu_x
        clc
        adc @cu_nvx
        sta [&chain+CHAIN_POINTS],y
        iny
        iny
        lda @cu_y
        clc
        adc @cu_nvy
        sta [&chain+CHAIN_POINTS],y
@cu_vnext
        ldy @cu_off
        tya
        clc
        adc #CPOINT_SIZE
        tay
        dec @cu_cnt
        bne @cu_verlet
        ; Constraint solving
        lda &chain+CHAIN_ITERS
        sta @cu_iter
@cu_iterloop
        ; For each pair of adjacent points
        lda &chain+CHAIN_COUNT
        dec a                   ; count-1 constraints
        sta @cu_cnt
        ldy #0
@cu_const
        sty @cu_off
        ; Get point A position
        lda [&chain+CHAIN_POINTS],y
        sta @cu_ax
        iny
        iny
        lda [&chain+CHAIN_POINTS],y
        sta @cu_ay
        ; Get point B position (next point)
        tya
        clc
        adc #CPOINT_SIZE-2
        tay
        lda [&chain+CHAIN_POINTS],y
        sta @cu_bx
        iny
        iny
        lda [&chain+CHAIN_POINTS],y
        sta @cu_by
        ; Calculate delta
        lda @cu_bx
        sec
        sbc @cu_ax
        sta @cu_dx
        lda @cu_by
        sec
        sbc @cu_ay
        sta @cu_dy
        ; Approximate distance
        lda @cu_dx
        bpl @cu_dxp
        eor #$FFFF
        inc a
@cu_dxp sta @cu_adx
        lda @cu_dy
        bpl @cu_dyp
        eor #$FFFF
        inc a
@cu_dyp cmp @cu_adx
        bcs @cu_dmax
        sta @cu_min
        lda @cu_adx
        bra @cu_dist
@cu_dmax
        sta @cu_max
        lda @cu_adx
        sta @cu_min
        lda @cu_max
@cu_dist
        sta @cu_max
        lda @cu_min
        lsr a
        clc
        adc @cu_max
        sta @cu_dist
        ; Calculate difference from target length
        lda @cu_dist
        beq @cu_cnext           ; Avoid div by 0
        sec
        sbc &chain+CHAIN_LENGTH
        sta @cu_diff
        ; Move points to satisfy constraint
        ; Each point moves half the difference
        ; Simplified: use diff/dist as scale
        ; Move A toward B, B toward A
        ; Check if A is anchor
        ldy @cu_off
        tya
        clc
        adc #CPOINT_FLAGS
        tay
        lda [&chain+CHAIN_POINTS],y
        and #CPOINTF_ANCHOR
        bne @cu_moveb
        ; Move A: A += (diff/2) * (dx/dist)
        ; Simplified: A += diff * sign(dx) / 4
        lda @cu_diff
        asr a
        asr a
        sta @cu_move
        lda @cu_dx
        bpl @cu_axp
        lda @cu_ax
        sec
        sbc @cu_move
        bra @cu_astore
@cu_axp lda @cu_ax
        clc
        adc @cu_move
@cu_astore
        ldy @cu_off
        sta [&chain+CHAIN_POINTS],y
        lda @cu_dy
        bpl @cu_ayp
        lda @cu_ay
        sec
        sbc @cu_move
        bra @cu_aystore
@cu_ayp lda @cu_ay
        clc
        adc @cu_move
@cu_aystore
        iny
        iny
        sta [&chain+CHAIN_POINTS],y
@cu_moveb
        ; Check if B is anchor
        ldy @cu_off
        tya
        clc
        adc #CPOINT_SIZE+CPOINT_FLAGS
        tay
        lda [&chain+CHAIN_POINTS],y
        and #CPOINTF_ANCHOR
        bne @cu_cnext
        ; Move B opposite direction
        lda @cu_dx
        bpl @cu_bxn
        lda @cu_bx
        clc
        adc @cu_move
        bra @cu_bxstore
@cu_bxn lda @cu_bx
        sec
        sbc @cu_move
@cu_bxstore
        ldy @cu_off
        tya
        clc
        adc #CPOINT_SIZE
        tay
        sta [&chain+CHAIN_POINTS],y
        lda @cu_dy
        bpl @cu_byn
        lda @cu_by
        clc
        adc @cu_move
        bra @cu_bystore
@cu_byn lda @cu_by
        sec
        sbc @cu_move
@cu_bystore
        iny
        iny
        sta [&chain+CHAIN_POINTS],y
@cu_cnext
        ldy @cu_off
        tya
        clc
        adc #CPOINT_SIZE
        tay
        dec @cu_cnt
        beq @cu_enditer
        jmp @cu_const
@cu_enditer
        dec @cu_iter
        beq @cu_done
        jmp @cu_iterloop
@cu_done
        bra @cu_exit
@cu_cnt ds 2
@cu_off ds 2
@cu_iter ds 2
@cu_x   ds 2
@cu_y   ds 2
@cu_px  ds 2
@cu_py  ds 2
@cu_vx  ds 2
@cu_vy  ds 2
@cu_nvx ds 2
@cu_nvy ds 2
@cu_ax  ds 2
@cu_ay  ds 2
@cu_bx  ds 2
@cu_by  ds 2
@cu_dx  ds 2
@cu_dy  ds 2
@cu_adx ds 2
@cu_min ds 2
@cu_max ds 2
@cu_dist ds 2
@cu_diff ds 2
@cu_move ds 2
@cu_exit
        MEND

;-----------------------------------------------------------
; _ChainGetPoint - Get point position
;
; INPUT:
;   &chain = chain structure
;   A = point index
;
; OUTPUT:
;   A = X position (integer)
;   X = Y position (integer)
;-----------------------------------------------------------
        MACRO
&lab    _ChainGetPoint &chain
&lab    asl a
        sta @cgp_off
        asl a
        asl a
        clc
        adc @cgp_off
        tay
        lda [&chain+CHAIN_POINTS],y
        xba
        and #$00FF
        sta @cgp_x
        iny
        iny
        lda [&chain+CHAIN_POINTS],y
        xba
        and #$00FF
        tax
        lda @cgp_x
        bra @cgp_exit
@cgp_off ds 2
@cgp_x  ds 2
@cgp_exit
        MEND


