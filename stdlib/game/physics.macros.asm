;-----------------------------------------------------------
; physics.macros.asm - Simple Physics System
; Part of the Rosetta Standard Library
;
; Provides basic physics for platformers and action games:
; - Gravity and velocity
; - Collision response (bounce, stop)
; - Friction and drag
; - Simple AABB collision detection
;-----------------------------------------------------------

;-----------------------------------------------------------
; PHYSICS BODY STRUCTURE
;
;   +0: X position (16.16 fixed point)
;   +4: Y position (16.16 fixed point)
;   +8: X velocity (16.16 fixed point)
;  +12: Y velocity (16.16 fixed point)
;  +16: Width (pixels)
;  +18: Height (pixels)
;  +20: Flags (word)
;  +22: Mass (word, 0=static)
;  +24: Bounce factor (0-256, 256=100%)
;  +26: Friction (0-256, 256=no friction)
;-----------------------------------------------------------

PHYS_X          equ 0
PHYS_Y          equ 4
PHYS_VX         equ 8
PHYS_VY         equ 12
PHYS_W          equ 16
PHYS_H          equ 18
PHYS_FLAGS      equ 20
PHYS_MASS       equ 22
PHYS_BOUNCE     equ 24
PHYS_FRICTION   equ 26
PHYS_SIZE       equ 28

; Physics flags
PHYSF_ACTIVE    equ $0001
PHYSF_GRAVITY   equ $0002       ; Affected by gravity
PHYSF_STATIC    equ $0004       ; Cannot move
PHYSF_GROUNDED  equ $0008       ; On ground (set by collision)
PHYSF_SENSOR    equ $0010       ; Detect but don't resolve

; Default physics constants
GRAVITY_DEFAULT equ $0080       ; 0.5 pixels/frame^2 (fixed point frac)
FRICTION_AIR    equ $FE00       ; ~99% velocity retained
FRICTION_GROUND equ $E000       ; ~87% velocity retained
TERMINAL_VEL    equ $0800       ; 8 pixels/frame max

;-----------------------------------------------------------
; _PhysInit - Initialize physics body
;
; INPUT:
;   &body = physics body structure
;   &w = width
;   &h = height
;-----------------------------------------------------------
        MACRO
&lab    _PhysInit &body,&w,&h
&lab    stz &body+PHYS_X
        stz &body+PHYS_X+2
        stz &body+PHYS_Y
        stz &body+PHYS_Y+2
        stz &body+PHYS_VX
        stz &body+PHYS_VX+2
        stz &body+PHYS_VY
        stz &body+PHYS_VY+2
        lda #&w
        sta &body+PHYS_W
        lda #&h
        sta &body+PHYS_H
        lda #PHYSF_ACTIVE+PHYSF_GRAVITY
        sta &body+PHYS_FLAGS
        lda #1
        sta &body+PHYS_MASS
        lda #192                ; 75% bounce
        sta &body+PHYS_BOUNCE
        lda #$F000              ; Moderate friction
        sta &body+PHYS_FRICTION
        MEND

;-----------------------------------------------------------
; _PhysSetPos - Set position (integer coordinates)
;
; INPUT:
;   &body = physics body
;   &x = X position
;   &y = Y position
;-----------------------------------------------------------
        MACRO
&lab    _PhysSetPos &body,&x,&y
&lab    stz &body+PHYS_X        ; Fractional part = 0
        lda #&x
        sta &body+PHYS_X+2      ; Integer part
        stz &body+PHYS_Y
        lda #&y
        sta &body+PHYS_Y+2
        MEND

;-----------------------------------------------------------
; _PhysSetVel - Set velocity
;
; INPUT:
;   &body = physics body
;   &vx = X velocity (fixed point)
;   &vy = Y velocity (fixed point)
;-----------------------------------------------------------
        MACRO
&lab    _PhysSetVel &body,&vx,&vy
&lab    lda #<&vx
        sta &body+PHYS_VX
        lda #>&vx
        sta &body+PHYS_VX+2
        lda #<&vy
        sta &body+PHYS_VY
        lda #>&vy
        sta &body+PHYS_VY+2
        MEND

;-----------------------------------------------------------
; _PhysApplyGravity - Apply gravity to body
;
; INPUT:
;   &body = physics body
;   &gravity = gravity amount (fixed point, default $0080)
;-----------------------------------------------------------
        MACRO
&lab    _PhysApplyGravity &body,&gravity
&lab    lda &body+PHYS_FLAGS
        and #PHYSF_GRAVITY
        beq @pag_done
        ; Add gravity to Y velocity
        lda &body+PHYS_VY
        clc
        adc #<&gravity
        sta &body+PHYS_VY
        lda &body+PHYS_VY+2
        adc #>&gravity
        ; Clamp to terminal velocity
        cmp #>TERMINAL_VEL
        bcc @pag_ok
        bne @pag_clamp
        lda &body+PHYS_VY
        cmp #<TERMINAL_VEL
        bcc @pag_ok
@pag_clamp
        lda #<TERMINAL_VEL
        sta &body+PHYS_VY
        lda #>TERMINAL_VEL
@pag_ok sta &body+PHYS_VY+2
@pag_done
        MEND

;-----------------------------------------------------------
; _PhysApplyFriction - Apply friction to X velocity
;
; INPUT:
;   &body = physics body
;-----------------------------------------------------------
        MACRO
&lab    _PhysApplyFriction &body
&lab    ; VX = VX * friction / 256
        ; Simplified: just shift right by 4 and subtract
        lda &body+PHYS_VX+2
        beq @paf_done           ; No X velocity
        bpl @paf_pos
        ; Negative velocity - move toward 0
        inc a
        sta &body+PHYS_VX+2
        bra @paf_done
@paf_pos
        dec a
        sta &body+PHYS_VX+2
@paf_done
        MEND

;-----------------------------------------------------------
; _PhysUpdatePos - Update position from velocity
;
; INPUT:
;   &body = physics body
;
; Adds velocity to position.
;-----------------------------------------------------------
        MACRO
&lab    _PhysUpdatePos &body
&lab    ; X += VX
        lda &body+PHYS_X
        clc
        adc &body+PHYS_VX
        sta &body+PHYS_X
        lda &body+PHYS_X+2
        adc &body+PHYS_VX+2
        sta &body+PHYS_X+2
        ; Y += VY
        lda &body+PHYS_Y
        clc
        adc &body+PHYS_VY
        sta &body+PHYS_Y
        lda &body+PHYS_Y+2
        adc &body+PHYS_VY+2
        sta &body+PHYS_Y+2
        MEND

;-----------------------------------------------------------
; _PhysUpdate - Full physics update (gravity + position)
;
; INPUT:
;   &body = physics body
;   &gravity = gravity value
;-----------------------------------------------------------
        MACRO
&lab    _PhysUpdate &body,&gravity
&lab    ; Check active
        lda &body+PHYS_FLAGS
        and #PHYSF_ACTIVE
        beq @pu_done
        lda &body+PHYS_FLAGS
        and #PHYSF_STATIC
        bne @pu_done
        ; Apply gravity
        _PhysApplyGravity &body,&gravity
        ; Apply friction if grounded
        lda &body+PHYS_FLAGS
        and #PHYSF_GROUNDED
        beq @pu_nofric
        _PhysApplyFriction &body
@pu_nofric
        ; Update position
        _PhysUpdatePos &body
        ; Clear grounded flag (will be set by collision)
        lda &body+PHYS_FLAGS
        and #$FFFF-PHYSF_GROUNDED
        sta &body+PHYS_FLAGS
@pu_done
        MEND

;-----------------------------------------------------------
; _PhysAABBCollide - Check AABB collision between two bodies
;
; INPUT:
;   &body1 = first body
;   &body2 = second body
;
; OUTPUT:
;   Z = clear if colliding
;-----------------------------------------------------------
        MACRO
&lab    _PhysAABBCollide &body1,&body2
&lab    ; Check X overlap
        ; body1.right > body2.left
        lda &body1+PHYS_X+2
        clc
        adc &body1+PHYS_W
        cmp &body2+PHYS_X+2
        bcc @pac_no
        beq @pac_no
        ; body2.right > body1.left
        lda &body2+PHYS_X+2
        clc
        adc &body2+PHYS_W
        cmp &body1+PHYS_X+2
        bcc @pac_no
        beq @pac_no
        ; Check Y overlap
        ; body1.bottom > body2.top
        lda &body1+PHYS_Y+2
        clc
        adc &body1+PHYS_H
        cmp &body2+PHYS_Y+2
        bcc @pac_no
        beq @pac_no
        ; body2.bottom > body1.top
        lda &body2+PHYS_Y+2
        clc
        adc &body2+PHYS_H
        cmp &body1+PHYS_Y+2
        bcc @pac_no
        beq @pac_no
        ; Collision!
        lda #1
        bra @pac_done
@pac_no lda #0
@pac_done
        MEND

;-----------------------------------------------------------
; _PhysCollidePlatform - Collide body with horizontal platform
;
; INPUT:
;   &body = physics body
;   &platx = platform left X
;   &platy = platform Y
;   &platw = platform width
;
; Resolves collision by placing body on top of platform.
;-----------------------------------------------------------
        MACRO
&lab    _PhysCollidePlatform &body,&platx,&platy,&platw
&lab    ; Check if within X range
        lda &body+PHYS_X+2
        clc
        adc &body+PHYS_W
        cmp #&platx
        bcc @pcp_no             ; Body right < platform left
        lda &body+PHYS_X+2
        cmp #&platx+&platw
        bcs @pcp_no             ; Body left >= platform right
        ; Check if body bottom is at/below platform
        lda &body+PHYS_Y+2
        clc
        adc &body+PHYS_H
        cmp #&platy
        bcc @pcp_no             ; Above platform
        ; Check if was above last frame (moving down)
        lda &body+PHYS_VY+2
        bmi @pcp_no             ; Moving up, ignore
        ; Resolve: place on top
        lda #&platy
        sec
        sbc &body+PHYS_H
        sta &body+PHYS_Y+2
        stz &body+PHYS_Y
        ; Zero Y velocity
        stz &body+PHYS_VY
        stz &body+PHYS_VY+2
        ; Set grounded
        lda &body+PHYS_FLAGS
        ora #PHYSF_GROUNDED
        sta &body+PHYS_FLAGS
@pcp_no
        MEND

;-----------------------------------------------------------
; _PhysCollideFloor - Collide body with floor at Y position
;
; INPUT:
;   &body = physics body
;   &floory = floor Y position
;-----------------------------------------------------------
        MACRO
&lab    _PhysCollideFloor &body,&floory
&lab    lda &body+PHYS_Y+2
        clc
        adc &body+PHYS_H
        cmp #&floory
        bcc @pcf_no             ; Above floor
        ; Resolve
        lda #&floory
        sec
        sbc &body+PHYS_H
        sta &body+PHYS_Y+2
        stz &body+PHYS_Y
        ; Bounce or stop
        lda &body+PHYS_BOUNCE
        beq @pcf_stop
        ; Bounce: VY = -VY * bounce / 256
        lda &body+PHYS_VY+2
        bmi @pcf_no             ; Already moving up
        eor #$FFFF
        inc a                   ; Negate
        ; Scale by bounce factor (simplified: just shift)
        lsr a
        lsr a
        sta &body+PHYS_VY+2
        stz &body+PHYS_VY
        ; If bounce too small, stop
        lda &body+PHYS_VY+2
        cmp #$FFFF              ; Close to 0
        beq @pcf_stop
        bra @pcf_grnd
@pcf_stop
        stz &body+PHYS_VY
        stz &body+PHYS_VY+2
@pcf_grnd
        lda &body+PHYS_FLAGS
        ora #PHYSF_GROUNDED
        sta &body+PHYS_FLAGS
@pcf_no
        MEND

;-----------------------------------------------------------
; _PhysCollideWalls - Collide body with left/right walls
;
; INPUT:
;   &body = physics body
;   &leftx = left wall X
;   &rightx = right wall X
;-----------------------------------------------------------
        MACRO
&lab    _PhysCollideWalls &body,&leftx,&rightx
&lab    ; Check left wall
        lda &body+PHYS_X+2
        cmp #&leftx
        bcs @pcw_right
        ; Hit left
        lda #&leftx
        sta &body+PHYS_X+2
        stz &body+PHYS_X
        ; Bounce X velocity
        lda &body+PHYS_VX+2
        bpl @pcw_right          ; Moving right, no bounce
        eor #$FFFF
        inc a
        lsr a
        sta &body+PHYS_VX+2
        stz &body+PHYS_VX
        bra @pcw_done
@pcw_right
        ; Check right wall
        lda &body+PHYS_X+2
        clc
        adc &body+PHYS_W
        cmp #&rightx
        bcc @pcw_done
        ; Hit right
        lda #&rightx
        sec
        sbc &body+PHYS_W
        sta &body+PHYS_X+2
        stz &body+PHYS_X
        ; Bounce
        lda &body+PHYS_VX+2
        bmi @pcw_done           ; Moving left, no bounce
        eor #$FFFF
        inc a
        lsr a
        sta &body+PHYS_VX+2
        stz &body+PHYS_VX
@pcw_done
        MEND

;-----------------------------------------------------------
; _PhysCollideCeiling - Collide body with ceiling
;
; INPUT:
;   &body = physics body
;   &ceily = ceiling Y position
;-----------------------------------------------------------
        MACRO
&lab    _PhysCollideCeiling &body,&ceily
&lab    lda &body+PHYS_Y+2
        cmp #&ceily
        bcs @pcc_no             ; Below ceiling
        ; Hit ceiling
        lda #&ceily
        sta &body+PHYS_Y+2
        stz &body+PHYS_Y
        ; Stop upward velocity
        lda &body+PHYS_VY+2
        bpl @pcc_no             ; Moving down
        stz &body+PHYS_VY
        stz &body+PHYS_VY+2
@pcc_no
        MEND

;-----------------------------------------------------------
; _PhysJump - Make body jump if grounded
;
; INPUT:
;   &body = physics body
;   &jumpvel = jump velocity (negative, fixed point)
;-----------------------------------------------------------
        MACRO
&lab    _PhysJump &body,&jumpvel
&lab    lda &body+PHYS_FLAGS
        and #PHYSF_GROUNDED
        beq @pj_no              ; Not grounded, can't jump
        ; Set upward velocity
        lda #<&jumpvel
        sta &body+PHYS_VY
        lda #>&jumpvel
        sta &body+PHYS_VY+2
        ; Clear grounded
        lda &body+PHYS_FLAGS
        and #$FFFF-PHYSF_GROUNDED
        sta &body+PHYS_FLAGS
@pj_no
        MEND

;-----------------------------------------------------------
; _PhysAccelX - Accelerate horizontally
;
; INPUT:
;   &body = physics body
;   &accel = acceleration (fixed point, signed)
;   &maxspeed = maximum speed (fixed point, positive)
;-----------------------------------------------------------
        MACRO
&lab    _PhysAccelX &body,&accel,&maxspeed
&lab    lda &body+PHYS_VX+2
        clc
        adc #>&accel
        ; Clamp to max speed
        bmi @pax_neg
        ; Positive velocity
        cmp #>&maxspeed
        bcc @pax_set
        lda #>&maxspeed
        bra @pax_set
@pax_neg
        ; Negative velocity
        cmp #->&maxspeed        ; Compare to negative max
        bcs @pax_set
        lda #->&maxspeed
@pax_set
        sta &body+PHYS_VX+2
        MEND

;-----------------------------------------------------------
; _PhysGetX - Get X position (integer part)
;
; INPUT:
;   &body = physics body
;
; OUTPUT:
;   A = X position
;-----------------------------------------------------------
        MACRO
&lab    _PhysGetX &body
&lab    lda &body+PHYS_X+2
        MEND

;-----------------------------------------------------------
; _PhysGetY - Get Y position (integer part)
;
; INPUT:
;   &body = physics body
;
; OUTPUT:
;   A = Y position
;-----------------------------------------------------------
        MACRO
&lab    _PhysGetY &body
&lab    lda &body+PHYS_Y+2
        MEND

;-----------------------------------------------------------
; _PhysIsGrounded - Check if body is on ground
;
; INPUT:
;   &body = physics body
;
; OUTPUT:
;   Z = clear if grounded
;-----------------------------------------------------------
        MACRO
&lab    _PhysIsGrounded &body
&lab    lda &body+PHYS_FLAGS
        and #PHYSF_GROUNDED
        MEND


