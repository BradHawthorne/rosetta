;-----------------------------------------------------------
; damage.macros.asm - Damage Numbers and Hit Display
; Part of the Rosetta Standard Library
;
; Provides visual damage feedback:
; - Floating damage numbers
; - Critical hit indicators
; - Heal/buff displays
; - Combo counters
;-----------------------------------------------------------

;-----------------------------------------------------------
; DAMAGE NUMBER STRUCTURE
;
;   +0: Value (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Y velocity (word, signed 8.8)
;   +8: Timer (word, frames)
;  +10: Type (word)
;  +12: Color (word)
;  +14: Flags (word)
;-----------------------------------------------------------

DNUM_VALUE      equ 0
DNUM_X          equ 2
DNUM_Y          equ 4
DNUM_VEL        equ 6
DNUM_TIMER      equ 8
DNUM_TYPE       equ 10
DNUM_COLOR      equ 12
DNUM_FLAGS      equ 14
DNUM_SIZE       equ 16

; Damage types
DTYPE_NORMAL    equ 0           ; Normal damage
DTYPE_CRITICAL  equ 1           ; Critical hit
DTYPE_HEAL      equ 2           ; Healing
DTYPE_POISON    equ 3           ; Poison/DoT
DTYPE_ABSORB    equ 4           ; Absorbed/blocked
DTYPE_MISS      equ 5           ; Miss

; Damage flags
DNUMF_ACTIVE    equ $0001
DNUMF_LARGE     equ $0002       ; Large font
DNUMF_SHAKE     equ $0004       ; Shake effect
DNUMF_GLOW      equ $0008       ; Glow effect

; Default colors per type
DCOL_NORMAL     equ $0F         ; White
DCOL_CRITICAL   equ $0E         ; Yellow
DCOL_HEAL       equ $0C         ; Green
DCOL_POISON     equ $05         ; Purple
DCOL_ABSORB     equ $07         ; Gray
DCOL_MISS       equ $08         ; Dark gray

;-----------------------------------------------------------
; DAMAGE DISPLAY MANAGER
;
;   +0: Number array pointer (long)
;   +4: Max numbers (word)
;   +6: Gravity (word, 8.8 fixed)
;   +8: Initial velocity (word, 8.8 signed)
;  +10: Lifetime (word, frames)
;  +12: Spread (word, random X spread)
;-----------------------------------------------------------

DDMGR_DATA      equ 0
DDMGR_MAX       equ 4
DDMGR_GRAVITY   equ 6
DDMGR_INITVEL   equ 8
DDMGR_LIFETIME  equ 10
DDMGR_SPREAD    equ 12
DDMGR_SIZE      equ 14

;-----------------------------------------------------------
; _DamageMgrInit - Initialize damage display manager
;
; INPUT:
;   &mgr = manager structure
;   &data = damage number array
;   &max = maximum concurrent numbers
;-----------------------------------------------------------
        MACRO
&lab    _DamageMgrInit &mgr,&data,&max
&lab    lda #<&data
        sta &mgr+DDMGR_DATA
        lda #>&data
        sta &mgr+DDMGR_DATA+2
        lda #&max
        sta &mgr+DDMGR_MAX
        ; Defaults
        lda #$0040              ; Gravity 0.25
        sta &mgr+DDMGR_GRAVITY
        lda #$FE00              ; Initial velocity -2.0 (upward)
        sta &mgr+DDMGR_INITVEL
        lda #45                 ; 0.75 second lifetime
        sta &mgr+DDMGR_LIFETIME
        lda #16                 ; Spread +/- 16 pixels
        sta &mgr+DDMGR_SPREAD
        ; Clear all slots
        lda #&max
        sta @dmi_cnt
        ldy #0
@dmi_lp lda #0
        sta [&mgr+DDMGR_DATA],y ; Clear flags
        tya
        clc
        adc #DNUM_SIZE
        tay
        dec @dmi_cnt
        bne @dmi_lp
        bra @dmi_exit
@dmi_cnt ds 2
@dmi_exit
        MEND

;-----------------------------------------------------------
; _DamageShow - Show a damage number
;
; INPUT:
;   &mgr = manager structure
;   A = damage value
;   X = X position (center)
;   Y = Y position (bottom)
;
; OUTPUT:
;   C = set if no free slot
;-----------------------------------------------------------
        MACRO
&lab    _DamageShow &mgr
&lab    sta @ds_val
        stx @ds_x
        sty @ds_y
        ; Find free slot
        lda &mgr+DDMGR_MAX
        sta @ds_cnt
        ldy #0
@ds_find
        lda [&mgr+DDMGR_DATA],y
        and #DNUMF_ACTIVE
        beq @ds_found
        tya
        clc
        adc #DNUM_SIZE
        tay
        dec @ds_cnt
        bne @ds_find
        sec
        bra @ds_done
@ds_found
        sty @ds_off
        ; Set value
        lda @ds_val
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Set position with random spread
        lda @ds_x
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        lda @ds_y
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Initial velocity
        lda &mgr+DDMGR_INITVEL
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Timer
        lda &mgr+DDMGR_LIFETIME
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Type (normal)
        lda #DTYPE_NORMAL
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Color
        lda #DCOL_NORMAL
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Flags
        lda #DNUMF_ACTIVE
        sta [&mgr+DDMGR_DATA],y
        clc
@ds_done
        bra @ds_exit
@ds_val ds 2
@ds_x   ds 2
@ds_y   ds 2
@ds_cnt ds 2
@ds_off ds 2
@ds_exit
        MEND

;-----------------------------------------------------------
; _DamageShowTyped - Show damage with specific type
;
; INPUT:
;   &mgr = manager structure
;   &type = damage type (DTYPE_*)
;   A = damage value
;   X = X position
;   Y = Y position
;-----------------------------------------------------------
        MACRO
&lab    _DamageShowTyped &mgr,&type
&lab    sta @dst_val
        stx @dst_x
        sty @dst_y
        ; Find free slot
        lda &mgr+DDMGR_MAX
        sta @dst_cnt
        ldy #0
@dst_find
        lda [&mgr+DDMGR_DATA],y
        and #DNUMF_ACTIVE
        beq @dst_found
        tya
        clc
        adc #DNUM_SIZE
        tay
        dec @dst_cnt
        bne @dst_find
        bra @dst_done
@dst_found
        ; Set value
        lda @dst_val
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Position
        lda @dst_x
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        lda @dst_y
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Velocity
        lda &mgr+DDMGR_INITVEL
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Timer
        lda &mgr+DDMGR_LIFETIME
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Type
        lda #&type
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Color based on type
        lda #&type
        cmp #DTYPE_CRITICAL
        beq @dst_crit
        cmp #DTYPE_HEAL
        beq @dst_heal
        cmp #DTYPE_POISON
        beq @dst_poison
        cmp #DTYPE_ABSORB
        beq @dst_absorb
        cmp #DTYPE_MISS
        beq @dst_miss
        lda #DCOL_NORMAL
        bra @dst_setcol
@dst_crit
        lda #DCOL_CRITICAL
        bra @dst_setcol
@dst_heal
        lda #DCOL_HEAL
        bra @dst_setcol
@dst_poison
        lda #DCOL_POISON
        bra @dst_setcol
@dst_absorb
        lda #DCOL_ABSORB
        bra @dst_setcol
@dst_miss
        lda #DCOL_MISS
@dst_setcol
        sta [&mgr+DDMGR_DATA],y
        iny
        iny
        ; Flags (large for crit)
        lda #DNUMF_ACTIVE
        ldx #&type
        cpx #DTYPE_CRITICAL
        bne @dst_setf
        ora #DNUMF_LARGE+DNUMF_SHAKE
@dst_setf
        sta [&mgr+DDMGR_DATA],y
@dst_done
        bra @dst_exit
@dst_val ds 2
@dst_x  ds 2
@dst_y  ds 2
@dst_cnt ds 2
@dst_exit
        MEND

;-----------------------------------------------------------
; _DamageUpdate - Update all damage numbers
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _DamageUpdate &mgr
&lab    lda &mgr+DDMGR_MAX
        sta @du_cnt
        ldy #0
@du_loop
        sty @du_off
        ; Check if active
        tya
        clc
        adc #DNUM_FLAGS
        tay
        lda [&mgr+DDMGR_DATA],y
        and #DNUMF_ACTIVE
        beq @du_next
        ; Decrement timer
        ldy @du_off
        tya
        clc
        adc #DNUM_TIMER
        tay
        lda [&mgr+DDMGR_DATA],y
        dec a
        sta [&mgr+DDMGR_DATA],y
        bne @du_move
        ; Timer expired - deactivate
        ldy @du_off
        tya
        clc
        adc #DNUM_FLAGS
        tay
        lda #0
        sta [&mgr+DDMGR_DATA],y
        bra @du_next
@du_move
        ; Apply gravity to velocity
        ldy @du_off
        tya
        clc
        adc #DNUM_VEL
        tay
        lda [&mgr+DDMGR_DATA],y
        clc
        adc &mgr+DDMGR_GRAVITY
        sta [&mgr+DDMGR_DATA],y
        sta @du_vel
        ; Apply velocity to Y position
        ldy @du_off
        tya
        clc
        adc #DNUM_Y
        tay
        lda [&mgr+DDMGR_DATA],y
        ; Add velocity (8.8 fixed to integer)
        clc
        adc @du_vel+1           ; Integer part of velocity
        sta [&mgr+DDMGR_DATA],y
@du_next
        ldy @du_off
        tya
        clc
        adc #DNUM_SIZE
        tay
        dec @du_cnt
        beq @du_done
        jmp @du_loop
@du_done
        bra @du_exit
@du_cnt ds 2
@du_off ds 2
@du_vel ds 2
@du_exit
        MEND

;-----------------------------------------------------------
; _DamageIterate - Iterate active damage numbers
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   For each active: callback with Y=offset
;   Use _DamageGetInfo to read current number
;-----------------------------------------------------------
        MACRO
&lab    _DamageIterate &mgr,&callback
&lab    lda &mgr+DDMGR_MAX
        sta @di_cnt
        ldy #0
@di_loop
        sty @di_off
        tya
        clc
        adc #DNUM_FLAGS
        tay
        lda [&mgr+DDMGR_DATA],y
        and #DNUMF_ACTIVE
        beq @di_next
        ldy @di_off
        jsr &callback
@di_next
        ldy @di_off
        tya
        clc
        adc #DNUM_SIZE
        tay
        dec @di_cnt
        bne @di_loop
        bra @di_exit
@di_cnt ds 2
@di_off ds 2
@di_exit
        MEND

;-----------------------------------------------------------
; _DamageGetInfo - Get damage number info
;
; INPUT:
;   &mgr = manager structure
;   Y = offset from _DamageIterate
;
; OUTPUT:
;   A = value
;   X = X position
;   Stack: Y position, type, color, flags, timer
;-----------------------------------------------------------
        MACRO
&lab    _DamageGetInfo &mgr
&lab    ; Get value
        lda [&mgr+DDMGR_DATA],y
        sta @dgi_val
        iny
        iny
        ; Get X
        lda [&mgr+DDMGR_DATA],y
        sta @dgi_x
        iny
        iny
        ; Get Y
        lda [&mgr+DDMGR_DATA],y
        sta @dgi_y
        ; Return value in A, X pos in X
        ldx @dgi_x
        lda @dgi_val
        bra @dgi_exit
@dgi_val ds 2
@dgi_x  ds 2
@dgi_y  ds 2
@dgi_exit
        MEND

;-----------------------------------------------------------
; _DamageClearAll - Clear all damage numbers
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _DamageClearAll &mgr
&lab    lda &mgr+DDMGR_MAX
        sta @dca_cnt
        ldy #DNUM_FLAGS
@dca_loop
        lda #0
        sta [&mgr+DDMGR_DATA],y
        tya
        clc
        adc #DNUM_SIZE
        tay
        dec @dca_cnt
        bne @dca_loop
        bra @dca_exit
@dca_cnt ds 2
@dca_exit
        MEND

;-----------------------------------------------------------
; COMBO COUNTER STRUCTURE
;
;   +0: Current hits (word)
;   +2: Max combo (word)
;   +4: Timer (word, frames until reset)
;   +6: Timeout (word, frames between hits)
;   +8: Total damage (word)
;  +10: Last X (word)
;  +12: Last Y (word)
;-----------------------------------------------------------

COMBO_HITS      equ 0
COMBO_MAX       equ 2
COMBO_TIMER     equ 4
COMBO_TIMEOUT   equ 6
COMBO_DAMAGE    equ 8
COMBO_X         equ 10
COMBO_Y         equ 12
COMBO_SIZE      equ 14

;-----------------------------------------------------------
; _ComboInit - Initialize combo counter
;
; INPUT:
;   &combo = combo structure
;   &timeout = frames between hits before reset
;-----------------------------------------------------------
        MACRO
&lab    _ComboInit &combo,&timeout
&lab    stz &combo+COMBO_HITS
        stz &combo+COMBO_MAX
        stz &combo+COMBO_TIMER
        lda #&timeout
        sta &combo+COMBO_TIMEOUT
        stz &combo+COMBO_DAMAGE
        stz &combo+COMBO_X
        stz &combo+COMBO_Y
        MEND

;-----------------------------------------------------------
; _ComboAddHit - Add hit to combo
;
; INPUT:
;   &combo = combo structure
;   A = damage
;   X = X position
;   Y = Y position
;
; OUTPUT:
;   A = current combo count
;-----------------------------------------------------------
        MACRO
&lab    _ComboAddHit &combo
&lab    sta @cah_dmg
        stx &combo+COMBO_X
        sty &combo+COMBO_Y
        ; Increment hits
        inc &combo+COMBO_HITS
        ; Add damage
        lda &combo+COMBO_DAMAGE
        clc
        adc @cah_dmg
        sta &combo+COMBO_DAMAGE
        ; Reset timer
        lda &combo+COMBO_TIMEOUT
        sta &combo+COMBO_TIMER
        ; Update max
        lda &combo+COMBO_HITS
        cmp &combo+COMBO_MAX
        bcc @cah_done
        sta &combo+COMBO_MAX
@cah_done
        lda &combo+COMBO_HITS
        bra @cah_exit
@cah_dmg ds 2
@cah_exit
        MEND

;-----------------------------------------------------------
; _ComboUpdate - Update combo (decrement timer)
;
; INPUT:
;   &combo = combo structure
;
; OUTPUT:
;   A = 1 if combo ended this frame, 0 otherwise
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ComboUpdate &combo
&lab    lda &combo+COMBO_HITS
        beq @cu_none            ; No active combo
        ; Decrement timer
        lda &combo+COMBO_TIMER
        beq @cu_end             ; Already at 0
        dec a
        sta &combo+COMBO_TIMER
        bne @cu_active
@cu_end
        ; Combo ended
        stz &combo+COMBO_HITS
        stz &combo+COMBO_DAMAGE
        lda #1
        bra @cu_done
@cu_active
        lda #0
        bra @cu_done
@cu_none
        lda #0
@cu_done
        MEND

;-----------------------------------------------------------
; _ComboGetCount - Get current combo count
;
; INPUT:
;   &combo = combo structure
;
; OUTPUT:
;   A = current hit count
;-----------------------------------------------------------
        MACRO
&lab    _ComboGetCount &combo
&lab    lda &combo+COMBO_HITS
        MEND

;-----------------------------------------------------------
; _ComboGetDamage - Get total combo damage
;
; INPUT:
;   &combo = combo structure
;
; OUTPUT:
;   A = total damage
;-----------------------------------------------------------
        MACRO
&lab    _ComboGetDamage &combo
&lab    lda &combo+COMBO_DAMAGE
        MEND

;-----------------------------------------------------------
; _ComboGetMax - Get max combo achieved
;
; INPUT:
;   &combo = combo structure
;
; OUTPUT:
;   A = max combo
;-----------------------------------------------------------
        MACRO
&lab    _ComboGetMax &combo
&lab    lda &combo+COMBO_MAX
        MEND


