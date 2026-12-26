;-----------------------------------------------------------
; ai.macros.asm - Simple AI Behavior Macros
; Part of the Rosetta Standard Library
;
; Provides basic AI behaviors for game enemies and NPCs:
; - Chase/flee from target
; - Wander randomly
; - Patrol waypoints
; - Line of sight checks
;-----------------------------------------------------------

;-----------------------------------------------------------
; AI ENTITY STRUCTURE
;
;   +0: X position (16-bit)
;   +2: Y position (16-bit)
;   +4: X velocity (16-bit signed)
;   +6: Y velocity (16-bit signed)
;   +8: Target X (16-bit)
;  +10: Target Y (16-bit)
;  +12: Speed (16-bit)
;  +14: Behavior type (word)
;  +16: Behavior state (word)
;  +18: Behavior timer (word)
;  +20: Waypoint index (word)
;  +22: Waypoint count (word)
;  +24: Waypoint list pointer (long)
;  +28: Flags (word)
;-----------------------------------------------------------

AI_X            equ 0
AI_Y            equ 2
AI_VX           equ 4
AI_VY           equ 6
AI_TARGETX      equ 8
AI_TARGETY      equ 10
AI_SPEED        equ 12
AI_BEHAVIOR     equ 14
AI_STATE        equ 16
AI_TIMER        equ 18
AI_WPINDEX      equ 20
AI_WPCOUNT      equ 22
AI_WPLIST       equ 24
AI_FLAGS        equ 28
AI_SIZE         equ 30

; Behavior types
AI_IDLE         equ 0           ; Do nothing
AI_CHASE        equ 1           ; Move toward target
AI_FLEE         equ 2           ; Move away from target
AI_WANDER       equ 3           ; Random movement
AI_PATROL       equ 4           ; Follow waypoints
AI_GUARD        equ 5           ; Stay near home, chase if close

; Flags
AIF_ACTIVE      equ $0001
AIF_CANSEE      equ $0002       ; Has line of sight to target
AIF_ATGOAL      equ $0004       ; Reached destination
AIF_BLOCKED     equ $0008       ; Movement blocked

;-----------------------------------------------------------
; _AIInit - Initialize AI entity
;
; INPUT:
;   &ai = AI structure
;   &x = initial X position
;   &y = initial Y position
;   &speed = movement speed
;-----------------------------------------------------------
        MACRO
&lab    _AIInit &ai,&x,&y,&speed
&lab    lda #&x
        sta &ai+AI_X
        lda #&y
        sta &ai+AI_Y
        stz &ai+AI_VX
        stz &ai+AI_VY
        stz &ai+AI_TARGETX
        stz &ai+AI_TARGETY
        lda #&speed
        sta &ai+AI_SPEED
        stz &ai+AI_BEHAVIOR
        stz &ai+AI_STATE
        stz &ai+AI_TIMER
        stz &ai+AI_WPINDEX
        stz &ai+AI_WPCOUNT
        stz &ai+AI_WPLIST
        stz &ai+AI_WPLIST+2
        lda #AIF_ACTIVE
        sta &ai+AI_FLAGS
        MEND

;-----------------------------------------------------------
; _AISetBehavior - Set AI behavior
;
; INPUT:
;   &ai = AI structure
;   A = behavior type (AI_*)
;-----------------------------------------------------------
        MACRO
&lab    _AISetBehavior &ai
&lab    sta &ai+AI_BEHAVIOR
        stz &ai+AI_STATE
        stz &ai+AI_TIMER
        MEND

;-----------------------------------------------------------
; _AISetTarget - Set AI target position
;
; INPUT:
;   &ai = AI structure
;   &x = target X
;   &y = target Y
;-----------------------------------------------------------
        MACRO
&lab    _AISetTarget &ai,&x,&y
&lab    lda #&x
        sta &ai+AI_TARGETX
        lda #&y
        sta &ai+AI_TARGETY
        MEND

;-----------------------------------------------------------
; _AISetTargetMem - Set target from memory
;
; INPUT:
;   &ai = AI structure
;   X = target X
;   Y = target Y
;-----------------------------------------------------------
        MACRO
&lab    _AISetTargetMem &ai
&lab    stx &ai+AI_TARGETX
        sty &ai+AI_TARGETY
        MEND

;-----------------------------------------------------------
; _AIUpdate - Update AI behavior (call once per frame)
;
; INPUT:
;   &ai = AI structure
;
; Updates velocity based on behavior, then applies to position.
;-----------------------------------------------------------
        MACRO
&lab    _AIUpdate &ai
&lab    ; Check if active
        lda &ai+AI_FLAGS
        and #AIF_ACTIVE
        beq @aiu_done
        ; Clear goal flag
        lda &ai+AI_FLAGS
        and #$FFFF-AIF_ATGOAL
        sta &ai+AI_FLAGS
        ; Dispatch based on behavior
        lda &ai+AI_BEHAVIOR
        cmp #AI_CHASE
        beq @aiu_chase
        cmp #AI_FLEE
        beq @aiu_flee
        cmp #AI_WANDER
        beq @aiu_wander
        cmp #AI_PATROL
        beq @aiu_patrol
        cmp #AI_GUARD
        beq @aiu_guard
        ; AI_IDLE: do nothing
        stz &ai+AI_VX
        stz &ai+AI_VY
        bra @aiu_apply
@aiu_chase
        jsr @aiu_dochase
        bra @aiu_apply
@aiu_flee
        jsr @aiu_doflee
        bra @aiu_apply
@aiu_wander
        jsr @aiu_dowander
        bra @aiu_apply
@aiu_patrol
        jsr @aiu_dopatrol
        bra @aiu_apply
@aiu_guard
        jsr @aiu_doguard
@aiu_apply
        ; Apply velocity to position
        lda &ai+AI_X
        clc
        adc &ai+AI_VX
        sta &ai+AI_X
        lda &ai+AI_Y
        clc
        adc &ai+AI_VY
        sta &ai+AI_Y
        bra @aiu_done
        ; Chase behavior
@aiu_dochase
        ; Calculate direction to target
        lda &ai+AI_TARGETX
        sec
        sbc &ai+AI_X
        sta @aiu_dx
        lda &ai+AI_TARGETY
        sec
        sbc &ai+AI_Y
        sta @aiu_dy
        ; Check if at target (within speed distance)
        lda @aiu_dx
        bpl @aiu_cdxp
        eor #$FFFF
        inc a
@aiu_cdxp
        sta @aiu_adx
        lda @aiu_dy
        bpl @aiu_cdyp
        eor #$FFFF
        inc a
@aiu_cdyp
        sta @aiu_ady
        ; If close enough, stop
        lda @aiu_adx
        clc
        adc @aiu_ady
        cmp &ai+AI_SPEED
        bcs @aiu_cmove
        ; At goal
        lda &ai+AI_FLAGS
        ora #AIF_ATGOAL
        sta &ai+AI_FLAGS
        stz &ai+AI_VX
        stz &ai+AI_VY
        rts
@aiu_cmove
        ; Move toward target (simplified: axis-aligned)
        stz &ai+AI_VX
        stz &ai+AI_VY
        lda @aiu_adx
        cmp @aiu_ady
        bcc @aiu_ymove
        ; Move in X
        lda @aiu_dx
        bmi @aiu_xleft
        lda &ai+AI_SPEED
        sta &ai+AI_VX
        rts
@aiu_xleft
        lda &ai+AI_SPEED
        eor #$FFFF
        inc a
        sta &ai+AI_VX
        rts
@aiu_ymove
        lda @aiu_dy
        bmi @aiu_yup
        lda &ai+AI_SPEED
        sta &ai+AI_VY
        rts
@aiu_yup
        lda &ai+AI_SPEED
        eor #$FFFF
        inc a
        sta &ai+AI_VY
        rts
        ; Flee behavior (opposite of chase)
@aiu_doflee
        lda &ai+AI_TARGETX
        sec
        sbc &ai+AI_X
        sta @aiu_dx
        lda &ai+AI_TARGETY
        sec
        sbc &ai+AI_Y
        sta @aiu_dy
        ; Get absolute values
        lda @aiu_dx
        bpl @aiu_fdxp
        eor #$FFFF
        inc a
@aiu_fdxp
        sta @aiu_adx
        lda @aiu_dy
        bpl @aiu_fdyp
        eor #$FFFF
        inc a
@aiu_fdyp
        sta @aiu_ady
        ; Move away
        stz &ai+AI_VX
        stz &ai+AI_VY
        lda @aiu_adx
        cmp @aiu_ady
        bcc @aiu_fymove
        ; Move in X (opposite direction)
        lda @aiu_dx
        bpl @aiu_fxleft         ; Target right, go left
        lda &ai+AI_SPEED
        sta &ai+AI_VX
        rts
@aiu_fxleft
        lda &ai+AI_SPEED
        eor #$FFFF
        inc a
        sta &ai+AI_VX
        rts
@aiu_fymove
        lda @aiu_dy
        bpl @aiu_fyup           ; Target below, go up
        lda &ai+AI_SPEED
        sta &ai+AI_VY
        rts
@aiu_fyup
        lda &ai+AI_SPEED
        eor #$FFFF
        inc a
        sta &ai+AI_VY
        rts
        ; Wander behavior
@aiu_dowander
        ; Decrement timer
        lda &ai+AI_TIMER
        beq @aiu_wnew
        dec a
        sta &ai+AI_TIMER
        rts
@aiu_wnew
        ; Pick new random direction
        _Rand16XOR
        and #$7F                ; 0-127
        clc
        adc #30                 ; 30-157 frames
        sta &ai+AI_TIMER
        ; Random direction
        _Rand16XOR
        and #$03                ; 0-3
        beq @aiu_wup
        cmp #1
        beq @aiu_wdown
        cmp #2
        beq @aiu_wleft
        ; Right
        lda &ai+AI_SPEED
        sta &ai+AI_VX
        stz &ai+AI_VY
        rts
@aiu_wleft
        lda &ai+AI_SPEED
        eor #$FFFF
        inc a
        sta &ai+AI_VX
        stz &ai+AI_VY
        rts
@aiu_wup
        stz &ai+AI_VX
        lda &ai+AI_SPEED
        eor #$FFFF
        inc a
        sta &ai+AI_VY
        rts
@aiu_wdown
        stz &ai+AI_VX
        lda &ai+AI_SPEED
        sta &ai+AI_VY
        rts
        ; Patrol behavior
@aiu_dopatrol
        ; Check if waypoint list set
        lda &ai+AI_WPLIST
        ora &ai+AI_WPLIST+2
        beq @aiu_pidle
        ; Get current waypoint
        lda &ai+AI_WPINDEX
        asl a
        asl a                   ; *4 (2 words per waypoint)
        tay
        lda (&ai+AI_WPLIST),y
        sta &ai+AI_TARGETX
        iny
        iny
        lda (&ai+AI_WPLIST),y
        sta &ai+AI_TARGETY
        ; Chase waypoint
        jsr @aiu_dochase
        ; Check if reached
        lda &ai+AI_FLAGS
        and #AIF_ATGOAL
        beq @aiu_pret
        ; Advance to next waypoint
        inc &ai+AI_WPINDEX
        lda &ai+AI_WPINDEX
        cmp &ai+AI_WPCOUNT
        bcc @aiu_pret
        stz &ai+AI_WPINDEX      ; Wrap around
@aiu_pret
        rts
@aiu_pidle
        stz &ai+AI_VX
        stz &ai+AI_VY
        rts
        ; Guard behavior
@aiu_doguard
        ; Check distance to target
        lda &ai+AI_TARGETX
        sec
        sbc &ai+AI_X
        bpl @aiu_gdxp
        eor #$FFFF
        inc a
@aiu_gdxp
        sta @aiu_adx
        lda &ai+AI_TARGETY
        sec
        sbc &ai+AI_Y
        bpl @aiu_gdyp
        eor #$FFFF
        inc a
@aiu_gdyp
        sta @aiu_ady
        ; Total distance
        lda @aiu_adx
        clc
        adc @aiu_ady
        cmp #64                 ; Chase range
        bcs @aiu_gfar
        ; Close - chase
        jsr @aiu_dochase
        rts
@aiu_gfar
        ; Far - return to home (state 0,1 = home position)
        ; For simplicity, wander instead
        jsr @aiu_dowander
        rts
@aiu_done
        bra @aiu_exit
@aiu_dx ds 2
@aiu_dy ds 2
@aiu_adx ds 2
@aiu_ady ds 2
@aiu_exit
        MEND

;-----------------------------------------------------------
; _AISetWaypoints - Set patrol waypoints
;
; INPUT:
;   &ai = AI structure
;   &wplist = pointer to waypoint array (X,Y pairs)
;   &count = number of waypoints
;-----------------------------------------------------------
        MACRO
&lab    _AISetWaypoints &ai,&wplist,&count
&lab    lda #<&wplist
        sta &ai+AI_WPLIST
        lda #>&wplist
        sta &ai+AI_WPLIST+2
        lda #&count
        sta &ai+AI_WPCOUNT
        stz &ai+AI_WPINDEX
        MEND

;-----------------------------------------------------------
; _AIGetDistance - Get distance to target
;
; INPUT:
;   &ai = AI structure
;
; OUTPUT:
;   A = approximate Manhattan distance
;-----------------------------------------------------------
        MACRO
&lab    _AIGetDistance &ai
&lab    lda &ai+AI_TARGETX
        sec
        sbc &ai+AI_X
        bpl @aigd_dxp
        eor #$FFFF
        inc a
@aigd_dxp
        sta @aigd_t
        lda &ai+AI_TARGETY
        sec
        sbc &ai+AI_Y
        bpl @aigd_dyp
        eor #$FFFF
        inc a
@aigd_dyp
        clc
        adc @aigd_t
        bra @aigd_done
@aigd_t ds 2
@aigd_done
        MEND

;-----------------------------------------------------------
; _AIIsAtGoal - Check if AI reached its goal
;
; INPUT:
;   &ai = AI structure
;
; OUTPUT:
;   Z = clear if at goal
;-----------------------------------------------------------
        MACRO
&lab    _AIIsAtGoal &ai
&lab    lda &ai+AI_FLAGS
        and #AIF_ATGOAL
        MEND

;-----------------------------------------------------------
; _AIStop - Stop AI movement
;
; INPUT:
;   &ai = AI structure
;-----------------------------------------------------------
        MACRO
&lab    _AIStop &ai
&lab    stz &ai+AI_VX
        stz &ai+AI_VY
        lda #AI_IDLE
        sta &ai+AI_BEHAVIOR
        MEND


