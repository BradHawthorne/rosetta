;-----------------------------------------------------------
; hitbox.macros.asm - Hitbox/Hurtbox System
; Part of the Rosetta Standard Library
;
; Provides fighting game style collision:
; - Hitbox/hurtbox separation
; - Frame-based activation
; - Hit properties (knockback, hitstun)
; - Multi-hit prevention
;-----------------------------------------------------------

;-----------------------------------------------------------
; HITBOX DEFINITION STRUCTURE
;
;   +0: X offset (word, signed from entity center)
;   +2: Y offset (word, signed)
;   +4: Width (word)
;   +6: Height (word)
;   +8: Damage (word)
;  +10: Hitstun (word, frames)
;  +12: Knockback X (word, 8.8 signed)
;  +14: Knockback Y (word, 8.8 signed)
;  +16: Flags (word)
;-----------------------------------------------------------

HBOX_OFFX       equ 0
HBOX_OFFY       equ 2
HBOX_W          equ 4
HBOX_H          equ 6
HBOX_DAMAGE     equ 8
HBOX_HITSTUN    equ 10
HBOX_KBX        equ 12
HBOX_KBY        equ 14
HBOX_FLAGS      equ 16
HBOX_SIZE       equ 18

; Hitbox flags
HBOXF_ACTIVE    equ $0001
HBOXF_MULTIHIT  equ $0002       ; Can hit multiple times
HBOXF_LAUNCHER  equ $0004       ; Launches target
HBOXF_GROUND    equ $0008       ; Ground bounce
HBOXF_WALL      equ $0010       ; Wall bounce
HBOXF_GRAB      equ $0020       ; Grab attack

;-----------------------------------------------------------
; HURTBOX STRUCTURE
;
;   +0: X offset (word, signed)
;   +2: Y offset (word, signed)
;   +4: Width (word)
;   +6: Height (word)
;   +8: Flags (word)
;-----------------------------------------------------------

HURT_OFFX       equ 0
HURT_OFFY       equ 2
HURT_W          equ 4
HURT_H          equ 6
HURT_FLAGS      equ 8
HURT_SIZE       equ 10

; Hurtbox flags
HURTF_ACTIVE    equ $0001
HURTF_INVULN    equ $0002       ; Invulnerable
HURTF_ARMOR     equ $0004       ; Super armor (no hitstun)

;-----------------------------------------------------------
; HIT RECORD STRUCTURE (for multi-hit prevention)
;
;   +0: Attacker ID (word)
;   +2: Attack ID (word)
;   +4: Timer (word, frames until can hit again)
;-----------------------------------------------------------

HITREC_ATK      equ 0
HITREC_ATKID    equ 2
HITREC_TIMER    equ 4
HITREC_SIZE     equ 6

;-----------------------------------------------------------
; HITBOX MANAGER STRUCTURE
;
;   +0: Hitbox array pointer (long)
;   +4: Max hitboxes (word)
;   +6: Hurtbox array pointer (long)
;  +10: Max hurtboxes (word)
;  +12: Hit records pointer (long)
;  +16: Max records (word)
;  +18: Hit callback (long)
;-----------------------------------------------------------

HBMGR_HBOXES    equ 0
HBMGR_MAXHBOX   equ 4
HBMGR_HURTBOXES equ 6
HBMGR_MAXHURT   equ 10
HBMGR_RECORDS   equ 12
HBMGR_MAXREC    equ 16
HBMGR_HITCB     equ 18
HBMGR_SIZE      equ 22

;-----------------------------------------------------------
; _HitboxMgrInit - Initialize hitbox manager
;
; INPUT:
;   &mgr = manager structure
;   &hitboxes = hitbox array
;   &maxhbox = max hitboxes
;   &hurtboxes = hurtbox array
;   &maxhurt = max hurtboxes
;   &records = hit record array
;   &maxrec = max records
;-----------------------------------------------------------
        MACRO
&lab    _HitboxMgrInit &mgr,&hitboxes,&maxhbox,&hurtboxes,&maxhurt,&records,&maxrec
&lab    lda #<&hitboxes
        sta &mgr+HBMGR_HBOXES
        lda #>&hitboxes
        sta &mgr+HBMGR_HBOXES+2
        lda #&maxhbox
        sta &mgr+HBMGR_MAXHBOX
        lda #<&hurtboxes
        sta &mgr+HBMGR_HURTBOXES
        lda #>&hurtboxes
        sta &mgr+HBMGR_HURTBOXES+2
        lda #&maxhurt
        sta &mgr+HBMGR_MAXHURT
        lda #<&records
        sta &mgr+HBMGR_RECORDS
        lda #>&records
        sta &mgr+HBMGR_RECORDS+2
        lda #&maxrec
        sta &mgr+HBMGR_MAXREC
        stz &mgr+HBMGR_HITCB
        stz &mgr+HBMGR_HITCB+2
        ; Clear hitboxes
        lda #&maxhbox
        sta @hmi_cnt
        ldy #HBOX_FLAGS
@hmi_hloop
        lda #0
        sta [&mgr+HBMGR_HBOXES],y
        tya
        clc
        adc #HBOX_SIZE
        tay
        dec @hmi_cnt
        bne @hmi_hloop
        ; Clear hurtboxes
        lda #&maxhurt
        sta @hmi_cnt
        ldy #HURT_FLAGS
@hmi_uloop
        lda #0
        sta [&mgr+HBMGR_HURTBOXES],y
        tya
        clc
        adc #HURT_SIZE
        tay
        dec @hmi_cnt
        bne @hmi_uloop
        ; Clear records
        lda #&maxrec
        sta @hmi_cnt
        ldy #HITREC_TIMER
@hmi_rloop
        lda #0
        sta [&mgr+HBMGR_RECORDS],y
        tya
        clc
        adc #HITREC_SIZE
        tay
        dec @hmi_cnt
        bne @hmi_rloop
        bra @hmi_exit
@hmi_cnt ds 2
@hmi_exit
        MEND

;-----------------------------------------------------------
; _HitboxActivate - Activate a hitbox
;
; INPUT:
;   &mgr = manager structure
;   A = hitbox index
;   X = owner entity ID
;-----------------------------------------------------------
        MACRO
&lab    _HitboxActivate &mgr
&lab    sta @ha_idx
        stx @ha_owner
        ; Calculate offset
        asl a                   ; *2
        sta @ha_off
        asl a                   ; *4
        sta @ha_t
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @ha_t               ; +4 = *18 (approx)
        adc @ha_off             ; HBOX_SIZE = 18
        adc #HBOX_FLAGS
        tay
        lda [&mgr+HBMGR_HBOXES],y
        ora #HBOXF_ACTIVE
        sta [&mgr+HBMGR_HBOXES],y
        bra @ha_exit
@ha_idx ds 2
@ha_owner ds 2
@ha_off ds 2
@ha_t   ds 2
@ha_exit
        MEND

;-----------------------------------------------------------
; _HitboxDeactivate - Deactivate a hitbox
;
; INPUT:
;   &mgr = manager structure
;   A = hitbox index
;-----------------------------------------------------------
        MACRO
&lab    _HitboxDeactivate &mgr
&lab    asl a
        sta @hd_off
        asl a
        sta @hd_t
        asl a
        asl a
        clc
        adc @hd_t
        adc @hd_off
        adc #HBOX_FLAGS
        tay
        lda [&mgr+HBMGR_HBOXES],y
        and #$FFFF-HBOXF_ACTIVE
        sta [&mgr+HBMGR_HBOXES],y
        bra @hd_exit
@hd_off ds 2
@hd_t   ds 2
@hd_exit
        MEND

;-----------------------------------------------------------
; _HurtboxActivate - Activate a hurtbox
;
; INPUT:
;   &mgr = manager structure
;   A = hurtbox index
;-----------------------------------------------------------
        MACRO
&lab    _HurtboxActivate &mgr
&lab    asl a                   ; *2
        sta @hua_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @hua_off            ; *10 = HURT_SIZE
        adc #HURT_FLAGS
        tay
        lda [&mgr+HBMGR_HURTBOXES],y
        ora #HURTF_ACTIVE
        sta [&mgr+HBMGR_HURTBOXES],y
        bra @hua_exit
@hua_off ds 2
@hua_exit
        MEND

;-----------------------------------------------------------
; _HurtboxSetInvuln - Set hurtbox invulnerability
;
; INPUT:
;   &mgr = manager structure
;   A = hurtbox index
;   X = 1=invulnerable, 0=vulnerable
;-----------------------------------------------------------
        MACRO
&lab    _HurtboxSetInvuln &mgr
&lab    sta @hsi_idx
        stx @hsi_inv
        lda @hsi_idx
        asl a
        sta @hsi_off
        asl a
        asl a
        clc
        adc @hsi_off
        adc #HURT_FLAGS
        tay
        lda @hsi_inv
        beq @hsi_clear
        lda [&mgr+HBMGR_HURTBOXES],y
        ora #HURTF_INVULN
        bra @hsi_store
@hsi_clear
        lda [&mgr+HBMGR_HURTBOXES],y
        and #$FFFF-HURTF_INVULN
@hsi_store
        sta [&mgr+HBMGR_HURTBOXES],y
        bra @hsi_exit
@hsi_idx ds 2
@hsi_inv ds 2
@hsi_off ds 2
@hsi_exit
        MEND

;-----------------------------------------------------------
; _HitboxCheckCollision - Check single hitbox vs hurtbox
;
; INPUT:
;   &mgr = manager structure
;   A = hitbox index
;   X = hurtbox index
;   Stack: hitbox entity X, Y, hurtbox entity X, Y
;
; OUTPUT:
;   C = set if collision
;-----------------------------------------------------------
        MACRO
&lab    _HitboxCheckCollision &mgr
&lab    sta @hcc_hbox
        stx @hcc_hurt
        ; Get positions from stack
        pla
        sta @hcc_ret
        pla
        sta @hcc_hy
        pla
        sta @hcc_hx
        pla
        sta @hcc_ay
        pla
        sta @hcc_ax
        lda @hcc_ret
        pha
        ; Check hitbox active
        lda @hcc_hbox
        asl a
        sta @hcc_off
        asl a
        sta @hcc_t
        asl a
        asl a
        clc
        adc @hcc_t
        adc @hcc_off
        sta @hcc_hboff
        adc #HBOX_FLAGS
        tay
        lda [&mgr+HBMGR_HBOXES],y
        and #HBOXF_ACTIVE
        beq @hcc_nocol
        ; Check hurtbox active and not invuln
        lda @hcc_hurt
        asl a
        sta @hcc_off
        asl a
        asl a
        clc
        adc @hcc_off
        sta @hcc_htoff
        adc #HURT_FLAGS
        tay
        lda [&mgr+HBMGR_HURTBOXES],y
        and #HURTF_ACTIVE
        beq @hcc_nocol
        lda [&mgr+HBMGR_HURTBOXES],y
        and #HURTF_INVULN
        bne @hcc_nocol
        ; Get hitbox bounds
        ldy @hcc_hboff
        lda [&mgr+HBMGR_HBOXES],y        ; Offset X
        clc
        adc @hcc_ax
        sta @hcc_ax1
        iny
        iny
        lda [&mgr+HBMGR_HBOXES],y        ; Offset Y
        clc
        adc @hcc_ay
        sta @hcc_ay1
        iny
        iny
        lda [&mgr+HBMGR_HBOXES],y        ; Width
        clc
        adc @hcc_ax1
        sta @hcc_ax2
        iny
        iny
        lda [&mgr+HBMGR_HBOXES],y        ; Height
        clc
        adc @hcc_ay1
        sta @hcc_ay2
        ; Get hurtbox bounds
        ldy @hcc_htoff
        lda [&mgr+HBMGR_HURTBOXES],y     ; Offset X
        clc
        adc @hcc_hx
        sta @hcc_hx1
        iny
        iny
        lda [&mgr+HBMGR_HURTBOXES],y     ; Offset Y
        clc
        adc @hcc_hy
        sta @hcc_hy1
        iny
        iny
        lda [&mgr+HBMGR_HURTBOXES],y     ; Width
        clc
        adc @hcc_hx1
        sta @hcc_hx2
        iny
        iny
        lda [&mgr+HBMGR_HURTBOXES],y     ; Height
        clc
        adc @hcc_hy1
        sta @hcc_hy2
        ; AABB test
        lda @hcc_ax2
        cmp @hcc_hx1
        bcc @hcc_nocol
        lda @hcc_hx2
        cmp @hcc_ax1
        bcc @hcc_nocol
        lda @hcc_ay2
        cmp @hcc_hy1
        bcc @hcc_nocol
        lda @hcc_hy2
        cmp @hcc_ay1
        bcc @hcc_nocol
        ; Collision!
        sec
        bra @hcc_done
@hcc_nocol
        clc
@hcc_done
        bra @hcc_exit
@hcc_hbox ds 2
@hcc_hurt ds 2
@hcc_ret ds 2
@hcc_ax ds 2
@hcc_ay ds 2
@hcc_hx ds 2
@hcc_hy ds 2
@hcc_off ds 2
@hcc_t  ds 2
@hcc_hboff ds 2
@hcc_htoff ds 2
@hcc_ax1 ds 2
@hcc_ay1 ds 2
@hcc_ax2 ds 2
@hcc_ay2 ds 2
@hcc_hx1 ds 2
@hcc_hy1 ds 2
@hcc_hx2 ds 2
@hcc_hy2 ds 2
@hcc_exit
        MEND

;-----------------------------------------------------------
; _HitboxSetCallback - Set hit callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=hitbox, X=hurtbox, Y=damage)
;-----------------------------------------------------------
        MACRO
&lab    _HitboxSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+HBMGR_HITCB
        lda #>&callback
        sta &mgr+HBMGR_HITCB+2
        MEND

;-----------------------------------------------------------
; _HitboxUpdateRecords - Decrement hit record timers
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _HitboxUpdateRecords &mgr
&lab    lda &mgr+HBMGR_MAXREC
        sta @hur_cnt
        ldy #HITREC_TIMER
@hur_loop
        lda [&mgr+HBMGR_RECORDS],y
        beq @hur_next
        dec a
        sta [&mgr+HBMGR_RECORDS],y
@hur_next
        tya
        clc
        adc #HITREC_SIZE
        tay
        dec @hur_cnt
        bne @hur_loop
        bra @hur_exit
@hur_cnt ds 2
@hur_exit
        MEND


