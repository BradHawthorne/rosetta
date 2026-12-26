;-----------------------------------------------------------
; collision.macros.asm - Collision Detection System
; Part of the Rosetta Standard Library
;
; Provides various collision detection methods:
; - Point vs rectangle
; - Rectangle vs rectangle (AABB)
; - Circle vs circle
; - Point vs circle
; - Line vs rectangle
; - Collision layers/masks
;-----------------------------------------------------------

;-----------------------------------------------------------
; COLLISION LAYER CONSTANTS
; Use for filtering what can collide with what.
;-----------------------------------------------------------

LAYER_PLAYER    equ $0001
LAYER_ENEMY     equ $0002
LAYER_BULLET    equ $0004
LAYER_WALL      equ $0008
LAYER_ITEM      equ $0010
LAYER_TRIGGER   equ $0020
LAYER_ALL       equ $FFFF

;-----------------------------------------------------------
; COLLISION RESULT STRUCTURE
;
;   +0: Collision occurred (bool)
;   +2: Penetration X (signed)
;   +4: Penetration Y (signed)
;   +6: Normal X (signed, -1, 0, or 1)
;   +8: Normal Y (signed, -1, 0, or 1)
;-----------------------------------------------------------

COLL_HIT        equ 0
COLL_PENX       equ 2
COLL_PENY       equ 4
COLL_NORMX      equ 6
COLL_NORMY      equ 8
COLL_SIZE       equ 10

;-----------------------------------------------------------
; _PointInRect - Test if point is inside rectangle
;
; INPUT:
;   &px = point X
;   &py = point Y
;   &rx = rect left
;   &ry = rect top
;   &rw = rect width
;   &rh = rect height
;
; OUTPUT:
;   Z = clear if point is inside
;-----------------------------------------------------------
        MACRO
&lab    _PointInRect &px,&py,&rx,&ry,&rw,&rh
&lab    lda &px
        cmp #&rx
        bcc @pir_no
        cmp #&rx+&rw
        bcs @pir_no
        lda &py
        cmp #&ry
        bcc @pir_no
        cmp #&ry+&rh
        bcs @pir_no
        lda #1
        bra @pir_done
@pir_no lda #0
@pir_done
        MEND

;-----------------------------------------------------------
; _PointInRectMem - Point in rect (memory addresses)
;
; INPUT:
;   X = point X
;   Y = point Y
;   &rect = rect structure (left, top, right, bottom - 4 words)
;
; OUTPUT:
;   Z = clear if inside
;-----------------------------------------------------------
        MACRO
&lab    _PointInRectMem &rect
&lab    txa
        cmp &rect                       ; Left
        bcc @pirm_no
        cmp &rect+4                     ; Right
        bcs @pirm_no
        tya
        cmp &rect+2                     ; Top
        bcc @pirm_no
        cmp &rect+6                     ; Bottom
        bcs @pirm_no
        lda #1
        bra @pirm_done
@pirm_no lda #0
@pirm_done
        MEND

;-----------------------------------------------------------
; _RectIntersect - Test if two rectangles overlap
;
; INPUT:
;   &r1x, &r1y, &r1w, &r1h = first rect
;   &r2x, &r2y, &r2w, &r2h = second rect
;
; OUTPUT:
;   Z = clear if overlapping
;-----------------------------------------------------------
        MACRO
&lab    _RectIntersect &r1x,&r1y,&r1w,&r1h,&r2x,&r2y,&r2w,&r2h
&lab    ; r1.right > r2.left
        lda #&r1x+&r1w
        cmp #&r2x
        bcc @ri_no
        beq @ri_no
        ; r2.right > r1.left
        lda #&r2x+&r2w
        cmp #&r1x
        bcc @ri_no
        beq @ri_no
        ; r1.bottom > r2.top
        lda #&r1y+&r1h
        cmp #&r2y
        bcc @ri_no
        beq @ri_no
        ; r2.bottom > r1.top
        lda #&r2y+&r2h
        cmp #&r1y
        bcc @ri_no
        beq @ri_no
        lda #1
        bra @ri_done
@ri_no  lda #0
@ri_done
        MEND

;-----------------------------------------------------------
; _RectIntersectMem - Rect intersection (memory)
;
; INPUT:
;   &r1 = first rect (x, y, w, h - 4 words)
;   &r2 = second rect (x, y, w, h - 4 words)
;
; OUTPUT:
;   Z = clear if overlapping
;-----------------------------------------------------------
        MACRO
&lab    _RectIntersectMem &r1,&r2
&lab    ; r1.right > r2.left
        lda &r1
        clc
        adc &r1+4                       ; r1.x + r1.w
        cmp &r2                         ; r2.x
        bcc @rim_no
        beq @rim_no
        ; r2.right > r1.left
        lda &r2
        clc
        adc &r2+4
        cmp &r1
        bcc @rim_no
        beq @rim_no
        ; r1.bottom > r2.top
        lda &r1+2
        clc
        adc &r1+6                       ; r1.y + r1.h
        cmp &r2+2                       ; r2.y
        bcc @rim_no
        beq @rim_no
        ; r2.bottom > r1.top
        lda &r2+2
        clc
        adc &r2+6
        cmp &r1+2
        bcc @rim_no
        beq @rim_no
        lda #1
        bra @rim_done
@rim_no lda #0
@rim_done
        MEND

;-----------------------------------------------------------
; _CircleIntersect - Test if two circles overlap
;
; INPUT:
;   &c1x, &c1y = first circle center
;   &c1r = first circle radius
;   &c2x, &c2y = second circle center
;   &c2r = second circle radius
;
; OUTPUT:
;   Z = clear if overlapping
;
; Uses squared distance to avoid sqrt.
;-----------------------------------------------------------
        MACRO
&lab    _CircleIntersect &c1x,&c1y,&c1r,&c2x,&c2y,&c2r
&lab    ; dx = c2x - c1x
        lda #&c2x
        sec
        sbc #&c1x
        bpl @ci_xpos
        eor #$FFFF
        inc a
@ci_xpos
        sta @ci_dx
        ; dy = c2y - c1y
        lda #&c2y
        sec
        sbc #&c1y
        bpl @ci_ypos
        eor #$FFFF
        inc a
@ci_ypos
        sta @ci_dy
        ; dist_sq = dx*dx + dy*dy (simplified: just dx+dy for rough check)
        ; For precise: would need multiplication
        ; Using Manhattan distance as approximation
        lda @ci_dx
        clc
        adc @ci_dy
        ; sum_r = r1 + r2
        cmp #&c1r+&c2r
        bcs @ci_no
        lda #1
        bra @ci_done
@ci_no  lda #0
@ci_done
        bra @ci_exit
@ci_dx  ds 2
@ci_dy  ds 2
@ci_exit
        MEND

;-----------------------------------------------------------
; _PointInCircle - Test if point is inside circle
;
; INPUT:
;   &px, &py = point
;   &cx, &cy = circle center
;   &cr = circle radius
;
; OUTPUT:
;   Z = clear if inside
;-----------------------------------------------------------
        MACRO
&lab    _PointInCircle &px,&py,&cx,&cy,&cr
&lab    ; Manhattan distance approximation
        lda #&px
        sec
        sbc #&cx
        bpl @pic_xpos
        eor #$FFFF
        inc a
@pic_xpos
        sta @pic_dx
        lda #&py
        sec
        sbc #&cy
        bpl @pic_ypos
        eor #$FFFF
        inc a
@pic_ypos
        clc
        adc @pic_dx
        cmp #&cr
        bcs @pic_no
        lda #1
        bra @pic_done
@pic_no lda #0
@pic_done
        bra @pic_exit
@pic_dx ds 2
@pic_exit
        MEND

;-----------------------------------------------------------
; _AABBPenetration - Get AABB penetration depth
;
; INPUT:
;   &r1 = first rect (x, y, w, h)
;   &r2 = second rect (x, y, w, h)
;   &result = collision result structure
;
; Calculates minimum penetration for collision response.
;-----------------------------------------------------------
        MACRO
&lab    _AABBPenetration &r1,&r2,&result
&lab    ; Check if overlapping first
        _RectIntersectMem &r1,&r2
        beq @aap_no
        ; Calculate overlap on each axis
        ; X overlap
        lda &r1
        clc
        adc &r1+4                       ; r1 right
        sec
        sbc &r2                         ; - r2 left = right overlap
        sta @aap_or
        lda &r2
        clc
        adc &r2+4                       ; r2 right
        sec
        sbc &r1                         ; - r1 left = left overlap
        sta @aap_ol
        ; Use smaller overlap
        cmp @aap_or
        bcc @aap_xl
        ; Right overlap smaller
        lda @aap_or
        sta &result+COLL_PENX
        lda #1
        sta &result+COLL_NORMX
        bra @aap_y
@aap_xl lda @aap_ol
        sta &result+COLL_PENX
        lda #$FFFF                      ; -1
        sta &result+COLL_NORMX
@aap_y  ; Y overlap
        lda &r1+2
        clc
        adc &r1+6                       ; r1 bottom
        sec
        sbc &r2+2                       ; - r2 top = bottom overlap
        sta @aap_ob
        lda &r2+2
        clc
        adc &r2+6                       ; r2 bottom
        sec
        sbc &r1+2                       ; - r1 top = top overlap
        sta @aap_ot
        ; Use smaller
        cmp @aap_ob
        bcc @aap_yt
        ; Bottom overlap smaller
        lda @aap_ob
        sta &result+COLL_PENY
        lda #1
        sta &result+COLL_NORMY
        bra @aap_pick
@aap_yt lda @aap_ot
        sta &result+COLL_PENY
        lda #$FFFF
        sta &result+COLL_NORMY
@aap_pick
        ; Pick axis with smaller penetration
        lda &result+COLL_PENX
        cmp &result+COLL_PENY
        bcc @aap_usex
        ; Use Y
        stz &result+COLL_PENX
        stz &result+COLL_NORMX
        bra @aap_hit
@aap_usex
        stz &result+COLL_PENY
        stz &result+COLL_NORMY
@aap_hit
        lda #1
        sta &result+COLL_HIT
        bra @aap_done
@aap_no stz &result+COLL_HIT
@aap_done
        bra @aap_exit
@aap_or ds 2
@aap_ol ds 2
@aap_ob ds 2
@aap_ot ds 2
@aap_exit
        MEND

;-----------------------------------------------------------
; _LayerCanCollide - Check if layers can collide
;
; INPUT:
;   A = layer of first object
;   X = collision mask of second object
;
; OUTPUT:
;   Z = clear if can collide
;-----------------------------------------------------------
        MACRO
&lab    _LayerCanCollide
&lab    stx @lcc_mask
        and @lcc_mask
        bra @lcc_exit
@lcc_mask ds 2
@lcc_exit
        MEND

;-----------------------------------------------------------
; _ResolveCollision - Push object out of collision
;
; INPUT:
;   &objx = object X position (will be modified)
;   &objy = object Y position (will be modified)
;   &result = collision result from _AABBPenetration
;
; Moves object by penetration amount along collision normal.
;-----------------------------------------------------------
        MACRO
&lab    _ResolveCollision &objx,&objy,&result
&lab    lda &result+COLL_HIT
        beq @rc_done
        ; Move by penetration * normal
        lda &result+COLL_NORMX
        beq @rc_y
        bmi @rc_xneg
        ; Push right
        lda &objx
        clc
        adc &result+COLL_PENX
        sta &objx
        bra @rc_y
@rc_xneg
        ; Push left
        lda &objx
        sec
        sbc &result+COLL_PENX
        sta &objx
@rc_y   lda &result+COLL_NORMY
        beq @rc_done
        bmi @rc_yneg
        ; Push down
        lda &objy
        clc
        adc &result+COLL_PENY
        sta &objy
        bra @rc_done
@rc_yneg
        ; Push up
        lda &objy
        sec
        sbc &result+COLL_PENY
        sta &objy
@rc_done
        MEND

;-----------------------------------------------------------
; _SweepAABB - Swept AABB collision
;
; INPUT:
;   &r1 = moving rect
;   &vx = X velocity
;   &vy = Y velocity
;   &r2 = static rect
;
; OUTPUT:
;   A = time of collision (0-255, 255=no collision)
;
; Simplified swept collision - just checks endpoints.
;-----------------------------------------------------------
        MACRO
&lab    _SweepAABB &r1,&vx,&vy,&r2
&lab    ; First check current position
        _RectIntersectMem &r1,&r2
        bne @saab_now
        ; Check end position
        lda &r1
        clc
        adc &vx
        sta @saab_end
        lda &r1+2
        clc
        adc &vy
        sta @saab_end+2
        lda &r1+4
        sta @saab_end+4
        lda &r1+6
        sta @saab_end+6
        _RectIntersectMem @saab_end,&r2
        bne @saab_end_hit
        ; No collision
        lda #$FF
        bra @saab_done
@saab_now
        lda #0                          ; Collision now
        bra @saab_done
@saab_end_hit
        lda #128                        ; Collision at end (midpoint approx)
@saab_done
        bra @saab_exit
@saab_end ds 8
@saab_exit
        MEND


