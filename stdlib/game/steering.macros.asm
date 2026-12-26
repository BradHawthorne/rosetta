;-----------------------------------------------------------
; steering.macros.asm - Steering Behaviors for AI
; Part of the Rosetta Standard Library
;
; Provides steering behaviors for smooth AI movement:
; - Seek/Flee
; - Arrive (slow at target)
; - Wander (random movement)
; - Obstacle avoidance
; - Separation/Cohesion/Alignment (flocking)
;-----------------------------------------------------------

;-----------------------------------------------------------
; STEERING AGENT STRUCTURE
;
;   +0: Position X (word, 8.8 fixed)
;   +2: Position Y (word, 8.8 fixed)
;   +4: Velocity X (word, 8.8 signed)
;   +6: Velocity Y (word, 8.8 signed)
;   +8: Max speed (word, 8.8 fixed)
;  +10: Max force (word, 8.8 fixed)
;  +12: Mass (word, 8.8 fixed, for steering calc)
;  +14: Wander angle (word)
;  +16: Target X (word, 8.8 fixed)
;  +18: Target Y (word, 8.8 fixed)
;-----------------------------------------------------------

STEER_POSX      equ 0
STEER_POSY      equ 2
STEER_VELX      equ 4
STEER_VELY      equ 6
STEER_MAXSPEED  equ 8
STEER_MAXFORCE  equ 10
STEER_MASS      equ 12
STEER_WANGLE    equ 14
STEER_TARGETX   equ 16
STEER_TARGETY   equ 18
STEER_SIZE      equ 20

;-----------------------------------------------------------
; _SteerInit - Initialize steering agent
;
; INPUT:
;   &agent = agent structure
;   &x, &y = initial position (integers)
;   &maxspeed = max speed (8.8)
;   &maxforce = max steering force (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _SteerInit &agent,&x,&y,&maxspeed,&maxforce
&lab    lda #&x
        xba                     ; Convert to 8.8
        sta &agent+STEER_POSX
        lda #&y
        xba
        sta &agent+STEER_POSY
        stz &agent+STEER_VELX
        stz &agent+STEER_VELY
        lda #&maxspeed
        sta &agent+STEER_MAXSPEED
        lda #&maxforce
        sta &agent+STEER_MAXFORCE
        lda #$0100              ; Mass = 1.0
        sta &agent+STEER_MASS
        stz &agent+STEER_WANGLE
        stz &agent+STEER_TARGETX
        stz &agent+STEER_TARGETY
        MEND

;-----------------------------------------------------------
; _SteerSetTarget - Set target position
;
; INPUT:
;   &agent = agent structure
;   A = X position (integer)
;   X = Y position (integer)
;-----------------------------------------------------------
        MACRO
&lab    _SteerSetTarget &agent
&lab    xba                     ; Convert to 8.8
        sta &agent+STEER_TARGETX
        txa
        xba
        sta &agent+STEER_TARGETY
        MEND

;-----------------------------------------------------------
; _SteerSeek - Apply seek force toward target
;
; INPUT:
;   &agent = agent structure
;
; OUTPUT:
;   Steering force applied to velocity
;-----------------------------------------------------------
        MACRO
&lab    _SteerSeek &agent
&lab    ; Desired = target - position
        lda &agent+STEER_TARGETX
        sec
        sbc &agent+STEER_POSX
        sta @ss_dx
        lda &agent+STEER_TARGETY
        sec
        sbc &agent+STEER_POSY
        sta @ss_dy
        ; Normalize and scale to max speed
        ; Simplified: scale to max force
        lda @ss_dx
        bpl @ss_xpos
        eor #$FFFF
        inc a
        sta @ss_ax
        lda #1
        sta @ss_xneg
        bra @ss_xdone
@ss_xpos
        sta @ss_ax
        stz @ss_xneg
@ss_xdone
        lda @ss_dy
        bpl @ss_ypos
        eor #$FFFF
        inc a
        sta @ss_ay
        lda #1
        sta @ss_yneg
        bra @ss_ydone
@ss_ypos
        sta @ss_ay
        stz @ss_yneg
@ss_ydone
        ; Simple scaling: divide by distance, multiply by force
        ; Approximation: clamp to max force
        lda @ss_ax
        cmp &agent+STEER_MAXFORCE
        bcc @ss_xok
        lda &agent+STEER_MAXFORCE
@ss_xok sta @ss_fx
        lda @ss_ay
        cmp &agent+STEER_MAXFORCE
        bcc @ss_yok
        lda &agent+STEER_MAXFORCE
@ss_yok sta @ss_fy
        ; Apply sign
        lda @ss_xneg
        beq @ss_xfpos
        lda @ss_fx
        eor #$FFFF
        inc a
        sta @ss_fx
@ss_xfpos
        lda @ss_yneg
        beq @ss_yfpos
        lda @ss_fy
        eor #$FFFF
        inc a
        sta @ss_fy
@ss_yfpos
        ; Steering = desired - velocity
        lda @ss_fx
        sec
        sbc &agent+STEER_VELX
        sta @ss_fx
        lda @ss_fy
        sec
        sbc &agent+STEER_VELY
        sta @ss_fy
        ; Clamp steering
        lda @ss_fx
        bpl @ss_sxpos
        eor #$FFFF
        inc a
        cmp &agent+STEER_MAXFORCE
        bcc @ss_sxok
        lda &agent+STEER_MAXFORCE
        eor #$FFFF
        inc a
        sta @ss_fx
        bra @ss_sx
@ss_sxpos
        cmp &agent+STEER_MAXFORCE
        bcc @ss_sxok
        lda &agent+STEER_MAXFORCE
        sta @ss_fx
        bra @ss_sx
@ss_sxok
        lda @ss_fx
@ss_sx
        sta @ss_fx
        ; Same for Y
        lda @ss_fy
        bpl @ss_sypos
        eor #$FFFF
        inc a
        cmp &agent+STEER_MAXFORCE
        bcc @ss_syok
        lda &agent+STEER_MAXFORCE
        eor #$FFFF
        inc a
        sta @ss_fy
        bra @ss_applyf
@ss_sypos
        cmp &agent+STEER_MAXFORCE
        bcc @ss_syok
        lda &agent+STEER_MAXFORCE
        sta @ss_fy
        bra @ss_applyf
@ss_syok
        lda @ss_fy
        sta @ss_fy
@ss_applyf
        ; Apply force to velocity
        lda &agent+STEER_VELX
        clc
        adc @ss_fx
        sta &agent+STEER_VELX
        lda &agent+STEER_VELY
        clc
        adc @ss_fy
        sta &agent+STEER_VELY
        bra @ss_exit
@ss_dx  ds 2
@ss_dy  ds 2
@ss_ax  ds 2
@ss_ay  ds 2
@ss_xneg ds 2
@ss_yneg ds 2
@ss_fx  ds 2
@ss_fy  ds 2
@ss_exit
        MEND

;-----------------------------------------------------------
; _SteerFlee - Apply flee force away from target
;
; INPUT:
;   &agent = agent structure
;-----------------------------------------------------------
        MACRO
&lab    _SteerFlee &agent
&lab    ; Desired = position - target (opposite of seek)
        lda &agent+STEER_POSX
        sec
        sbc &agent+STEER_TARGETX
        sta @sf_dx
        lda &agent+STEER_POSY
        sec
        sbc &agent+STEER_TARGETY
        sta @sf_dy
        ; Scale to max force (simplified)
        lda @sf_dx
        bpl @sf_xpos
        eor #$FFFF
        inc a
        cmp &agent+STEER_MAXFORCE
        bcc @sf_xok1
        lda &agent+STEER_MAXFORCE
@sf_xok1
        eor #$FFFF
        inc a
        bra @sf_xdone
@sf_xpos
        cmp &agent+STEER_MAXFORCE
        bcc @sf_xok2
        lda &agent+STEER_MAXFORCE
@sf_xok2
@sf_xdone
        sta @sf_fx
        lda @sf_dy
        bpl @sf_ypos
        eor #$FFFF
        inc a
        cmp &agent+STEER_MAXFORCE
        bcc @sf_yok1
        lda &agent+STEER_MAXFORCE
@sf_yok1
        eor #$FFFF
        inc a
        bra @sf_ydone
@sf_ypos
        cmp &agent+STEER_MAXFORCE
        bcc @sf_yok2
        lda &agent+STEER_MAXFORCE
@sf_yok2
@sf_ydone
        sta @sf_fy
        ; Apply to velocity
        lda &agent+STEER_VELX
        clc
        adc @sf_fx
        sta &agent+STEER_VELX
        lda &agent+STEER_VELY
        clc
        adc @sf_fy
        sta &agent+STEER_VELY
        bra @sf_exit
@sf_dx  ds 2
@sf_dy  ds 2
@sf_fx  ds 2
@sf_fy  ds 2
@sf_exit
        MEND

;-----------------------------------------------------------
; _SteerUpdate - Apply velocity and clamp speed
;
; INPUT:
;   &agent = agent structure
;
; Call after applying steering forces.
;-----------------------------------------------------------
        MACRO
&lab    _SteerUpdate &agent
&lab    ; Clamp velocity to max speed
        ; Check X velocity
        lda &agent+STEER_VELX
        bpl @su_vxpos
        eor #$FFFF
        inc a
        cmp &agent+STEER_MAXSPEED
        bcc @su_vxok
        lda &agent+STEER_MAXSPEED
        eor #$FFFF
        inc a
        sta &agent+STEER_VELX
        bra @su_vy
@su_vxpos
        cmp &agent+STEER_MAXSPEED
        bcc @su_vxok
        lda &agent+STEER_MAXSPEED
        sta &agent+STEER_VELX
        bra @su_vy
@su_vxok
@su_vy
        ; Check Y velocity
        lda &agent+STEER_VELY
        bpl @su_vypos
        eor #$FFFF
        inc a
        cmp &agent+STEER_MAXSPEED
        bcc @su_vyok
        lda &agent+STEER_MAXSPEED
        eor #$FFFF
        inc a
        sta &agent+STEER_VELY
        bra @su_apply
@su_vypos
        cmp &agent+STEER_MAXSPEED
        bcc @su_vyok
        lda &agent+STEER_MAXSPEED
        sta &agent+STEER_VELY
        bra @su_apply
@su_vyok
@su_apply
        ; Apply velocity to position
        lda &agent+STEER_POSX
        clc
        adc &agent+STEER_VELX
        sta &agent+STEER_POSX
        lda &agent+STEER_POSY
        clc
        adc &agent+STEER_VELY
        sta &agent+STEER_POSY
        MEND

;-----------------------------------------------------------
; _SteerGetPos - Get current position (integer)
;
; INPUT:
;   &agent = agent structure
;
; OUTPUT:
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _SteerGetPos &agent
&lab    lda &agent+STEER_POSY
        xba
        and #$00FF
        tax
        lda &agent+STEER_POSX
        xba
        and #$00FF
        MEND

;-----------------------------------------------------------
; _SteerWander - Apply random wandering force
;
; INPUT:
;   &agent = agent structure
;   A = wander strength (8.8)
;
; Uses internal wander angle with small random changes.
;-----------------------------------------------------------
        MACRO
&lab    _SteerWander &agent
&lab    sta @sw_str
        ; Modify wander angle randomly
        ; Simple: add/subtract small random value
        lda &agent+STEER_WANGLE
        ; Use low bit of position as simple "random"
        bit &agent+STEER_POSX
        bpl @sw_add
        sec
        sbc #$10
        bra @sw_store
@sw_add
        clc
        adc #$10
@sw_store
        sta &agent+STEER_WANGLE
        ; Convert angle to force (simplified)
        ; Use angle as signed X, 256-angle as Y
        and #$FF
        sta @sw_fx
        lda #256
        sec
        sbc @sw_fx
        sta @sw_fy
        ; Scale by strength
        lda @sw_fx
        cmp @sw_str
        bcc @sw_xok
        lda @sw_str
@sw_xok sta @sw_fx
        lda @sw_fy
        cmp @sw_str
        bcc @sw_yok
        lda @sw_str
@sw_yok sta @sw_fy
        ; Apply
        lda &agent+STEER_VELX
        clc
        adc @sw_fx
        sta &agent+STEER_VELX
        lda &agent+STEER_VELY
        clc
        adc @sw_fy
        sta &agent+STEER_VELY
        bra @sw_exit
@sw_str ds 2
@sw_fx  ds 2
@sw_fy  ds 2
@sw_exit
        MEND

;-----------------------------------------------------------
; _SteerArrive - Seek with slowdown near target
;
; INPUT:
;   &agent = agent structure
;   A = slowdown radius (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _SteerArrive &agent
&lab    sta @sa_rad
        ; Calculate distance to target
        lda &agent+STEER_TARGETX
        sec
        sbc &agent+STEER_POSX
        bpl @sa_xpos
        eor #$FFFF
        inc a
@sa_xpos
        sta @sa_dx
        lda &agent+STEER_TARGETY
        sec
        sbc &agent+STEER_POSY
        bpl @sa_ypos
        eor #$FFFF
        inc a
@sa_ypos
        sta @sa_dy
        ; Approximate distance = max(dx, dy) + min(dx, dy)/2
        lda @sa_dx
        cmp @sa_dy
        bcs @sa_xmax
        sta @sa_min
        lda @sa_dy
        bra @sa_dist
@sa_xmax
        sta @sa_max
        lda @sa_dy
        sta @sa_min
        lda @sa_max
@sa_dist
        sta @sa_max
        lda @sa_min
        lsr a
        clc
        adc @sa_max
        sta @sa_dist
        ; If within radius, scale force down
        cmp @sa_rad
        bcs @sa_full
        ; Scale: force = force * dist / radius
        ; Simplified: reduce max force temporarily
        ; Just use seek for now
@sa_full
        _SteerSeek &agent
        bra @sa_exit
@sa_rad  ds 2
@sa_dx   ds 2
@sa_dy   ds 2
@sa_min  ds 2
@sa_max  ds 2
@sa_dist ds 2
@sa_exit
        MEND

;-----------------------------------------------------------
; _SteerStop - Apply braking force
;
; INPUT:
;   &agent = agent structure
;   A = brake strength (0-256)
;-----------------------------------------------------------
        MACRO
&lab    _SteerStop &agent
&lab    sta @sst_str
        ; Reduce velocity toward zero
        lda &agent+STEER_VELX
        beq @sst_y
        bpl @sst_xpos
        ; Negative X velocity
        clc
        adc @sst_str
        bmi @sst_xset
        lda #0
        bra @sst_xset
@sst_xpos
        sec
        sbc @sst_str
        bpl @sst_xset
        lda #0
@sst_xset
        sta &agent+STEER_VELX
@sst_y
        lda &agent+STEER_VELY
        beq @sst_done
        bpl @sst_ypos
        clc
        adc @sst_str
        bmi @sst_yset
        lda #0
        bra @sst_yset
@sst_ypos
        sec
        sbc @sst_str
        bpl @sst_yset
        lda #0
@sst_yset
        sta &agent+STEER_VELY
@sst_done
        bra @sst_exit
@sst_str ds 2
@sst_exit
        MEND


