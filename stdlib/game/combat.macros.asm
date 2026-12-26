;-----------------------------------------------------------
; combat.macros.asm - Combat and Damage System
; Part of the Rosetta Standard Library
;
; Provides health and damage management for action/RPG games:
; - Health tracking with max HP
; - Damage application with defense
; - Invincibility frames
; - Status effects
; - Knockback
;-----------------------------------------------------------

;-----------------------------------------------------------
; COMBAT STATS STRUCTURE
;
;   +0: Current HP
;   +2: Max HP
;   +4: Attack power
;   +6: Defense
;   +8: Status flags
;  +10: Invincibility frames remaining
;  +12: Knockback X
;  +14: Knockback Y
;  +16: Team/faction ID
;-----------------------------------------------------------

CSTAT_HP        equ 0
CSTAT_MAXHP     equ 2
CSTAT_ATK       equ 4
CSTAT_DEF       equ 6
CSTAT_STATUS    equ 8
CSTAT_INVULN    equ 10
CSTAT_KBX       equ 12
CSTAT_KBY       equ 14
CSTAT_TEAM      equ 16
CSTAT_SIZE      equ 18

; Status effect flags
STATUS_NONE     equ $0000
STATUS_POISON   equ $0001       ; Take damage over time
STATUS_STUN     equ $0002       ; Cannot move
STATUS_SLOW     equ $0004       ; Reduced speed
STATUS_HASTE    equ $0008       ; Increased speed
STATUS_REGEN    equ $0010       ; Heal over time
STATUS_SHIELD   equ $0020       ; Reduced damage
STATUS_BERSERK  equ $0040       ; Increased attack
STATUS_DEAD     equ $8000       ; Dead

; Team IDs
TEAM_PLAYER     equ 0
TEAM_ENEMY      equ 1
TEAM_NEUTRAL    equ 2
TEAM_ALLY       equ 3

;-----------------------------------------------------------
; _CombatInit - Initialize combat stats
;
; INPUT:
;   &stats = stats structure
;   &maxhp = maximum HP
;   &atk = attack power
;   &def = defense
;-----------------------------------------------------------
        MACRO
&lab    _CombatInit &stats,&maxhp,&atk,&def
&lab    lda #&maxhp
        sta &stats+CSTAT_HP
        sta &stats+CSTAT_MAXHP
        lda #&atk
        sta &stats+CSTAT_ATK
        lda #&def
        sta &stats+CSTAT_DEF
        stz &stats+CSTAT_STATUS
        stz &stats+CSTAT_INVULN
        stz &stats+CSTAT_KBX
        stz &stats+CSTAT_KBY
        lda #TEAM_PLAYER
        sta &stats+CSTAT_TEAM
        MEND

;-----------------------------------------------------------
; _CombatSetTeam - Set team/faction
;
; INPUT:
;   &stats = stats structure
;   &team = team ID
;-----------------------------------------------------------
        MACRO
&lab    _CombatSetTeam &stats,&team
&lab    lda #&team
        sta &stats+CSTAT_TEAM
        MEND

;-----------------------------------------------------------
; _CombatTakeDamage - Apply damage to entity
;
; INPUT:
;   &stats = stats structure
;   A = raw damage amount
;
; OUTPUT:
;   A = actual damage dealt (after defense)
;   Z = set if entity died
;
; Applies defense reduction and invincibility.
;-----------------------------------------------------------
        MACRO
&lab    _CombatTakeDamage &stats
&lab    sta @ctd_raw
        ; Check if invulnerable
        lda &stats+CSTAT_INVULN
        bne @ctd_nodmg
        ; Check if already dead
        lda &stats+CSTAT_STATUS
        and #STATUS_DEAD
        bne @ctd_nodmg
        ; Calculate damage: raw - defense (min 1)
        lda @ctd_raw
        sec
        sbc &stats+CSTAT_DEF
        bpl @ctd_pos
        lda #1                  ; Minimum 1 damage
@ctd_pos
        sta @ctd_dmg
        ; Check shield status (halve damage)
        lda &stats+CSTAT_STATUS
        and #STATUS_SHIELD
        beq @ctd_apply
        lda @ctd_dmg
        lsr a
        bne @ctd_set
        lda #1
@ctd_set sta @ctd_dmg
@ctd_apply
        ; Apply damage
        lda &stats+CSTAT_HP
        sec
        sbc @ctd_dmg
        bmi @ctd_dead
        beq @ctd_dead
        sta &stats+CSTAT_HP
        ; Set invincibility frames
        lda #30                 ; ~0.5 seconds at 60fps
        sta &stats+CSTAT_INVULN
        lda @ctd_dmg
        bra @ctd_done
@ctd_dead
        stz &stats+CSTAT_HP
        lda &stats+CSTAT_STATUS
        ora #STATUS_DEAD
        sta &stats+CSTAT_STATUS
        lda @ctd_dmg
        bra @ctd_done
@ctd_nodmg
        lda #0                  ; No damage dealt
@ctd_done
        ; Set Z flag based on dead status
        pha
        lda &stats+CSTAT_STATUS
        and #STATUS_DEAD
        bne @ctd_isdead
        pla
        bra @ctd_exit
@ctd_isdead
        pla
        lda #0                  ; Set Z flag
@ctd_exit
        bra @ctd_fin
@ctd_raw ds 2
@ctd_dmg ds 2
@ctd_fin
        MEND

;-----------------------------------------------------------
; _CombatHeal - Heal entity
;
; INPUT:
;   &stats = stats structure
;   A = heal amount
;
; OUTPUT:
;   A = actual amount healed
;-----------------------------------------------------------
        MACRO
&lab    _CombatHeal &stats
&lab    sta @ch_amt
        ; Check if dead
        lda &stats+CSTAT_STATUS
        and #STATUS_DEAD
        bne @ch_zero
        ; Add HP
        lda &stats+CSTAT_HP
        clc
        adc @ch_amt
        ; Clamp to max
        cmp &stats+CSTAT_MAXHP
        bcc @ch_ok
        lda &stats+CSTAT_MAXHP
@ch_ok  sta &stats+CSTAT_HP
        ; Calculate actual healed
        sec
        sbc &stats+CSTAT_HP
        clc
        adc @ch_amt
        bra @ch_done
@ch_zero
        lda #0
@ch_done
        bra @ch_exit
@ch_amt ds 2
@ch_exit
        MEND

;-----------------------------------------------------------
; _CombatSetKnockback - Set knockback velocity
;
; INPUT:
;   &stats = stats structure
;   A = knockback X (signed)
;   X = knockback Y (signed)
;-----------------------------------------------------------
        MACRO
&lab    _CombatSetKnockback &stats
&lab    sta &stats+CSTAT_KBX
        stx &stats+CSTAT_KBY
        MEND

;-----------------------------------------------------------
; _CombatApplyKnockback - Apply knockback to position
;
; INPUT:
;   &stats = stats structure
;   &x = X position (will be modified)
;   &y = Y position (will be modified)
;
; Also reduces knockback over time.
;-----------------------------------------------------------
        MACRO
&lab    _CombatApplyKnockback &stats,&x,&y
&lab    ; Apply knockback
        lda &x
        clc
        adc &stats+CSTAT_KBX
        sta &x
        lda &y
        clc
        adc &stats+CSTAT_KBY
        sta &y
        ; Reduce knockback (friction)
        lda &stats+CSTAT_KBX
        beq @cak_y
        bmi @cak_xneg
        dec a
        bra @cak_xset
@cak_xneg
        inc a
@cak_xset
        sta &stats+CSTAT_KBX
@cak_y  lda &stats+CSTAT_KBY
        beq @cak_done
        bmi @cak_yneg
        dec a
        bra @cak_yset
@cak_yneg
        inc a
@cak_yset
        sta &stats+CSTAT_KBY
@cak_done
        MEND

;-----------------------------------------------------------
; _CombatUpdate - Update combat state (call per frame)
;
; INPUT:
;   &stats = stats structure
;
; Handles invincibility countdown and status effects.
;-----------------------------------------------------------
        MACRO
&lab    _CombatUpdate &stats
&lab    ; Update invincibility
        lda &stats+CSTAT_INVULN
        beq @cu_status
        dec a
        sta &stats+CSTAT_INVULN
@cu_status
        ; Check poison
        lda &stats+CSTAT_STATUS
        and #STATUS_POISON
        beq @cu_regen
        ; Poison damage (1 HP per 30 frames)
        ; Simplified: just do 1 damage
        lda &stats+CSTAT_HP
        cmp #2
        bcc @cu_regen           ; Don't kill with poison
        dec a
        sta &stats+CSTAT_HP
@cu_regen
        ; Check regen
        lda &stats+CSTAT_STATUS
        and #STATUS_REGEN
        beq @cu_done
        ; Regen (1 HP per 30 frames)
        lda &stats+CSTAT_HP
        cmp &stats+CSTAT_MAXHP
        bcs @cu_done            ; Already full
        inc a
        sta &stats+CSTAT_HP
@cu_done
        MEND

;-----------------------------------------------------------
; _CombatSetStatus - Set a status effect
;
; INPUT:
;   &stats = stats structure
;   A = status flag to set
;-----------------------------------------------------------
        MACRO
&lab    _CombatSetStatus &stats
&lab    ora &stats+CSTAT_STATUS
        sta &stats+CSTAT_STATUS
        MEND

;-----------------------------------------------------------
; _CombatClearStatus - Clear a status effect
;
; INPUT:
;   &stats = stats structure
;   A = status flag to clear
;-----------------------------------------------------------
        MACRO
&lab    _CombatClearStatus &stats
&lab    eor #$FFFF
        and &stats+CSTAT_STATUS
        sta &stats+CSTAT_STATUS
        MEND

;-----------------------------------------------------------
; _CombatHasStatus - Check if entity has status
;
; INPUT:
;   &stats = stats structure
;   A = status flag to check
;
; OUTPUT:
;   Z = clear if has status
;-----------------------------------------------------------
        MACRO
&lab    _CombatHasStatus &stats
&lab    and &stats+CSTAT_STATUS
        MEND

;-----------------------------------------------------------
; _CombatIsDead - Check if entity is dead
;
; INPUT:
;   &stats = stats structure
;
; OUTPUT:
;   Z = clear if dead
;-----------------------------------------------------------
        MACRO
&lab    _CombatIsDead &stats
&lab    lda &stats+CSTAT_STATUS
        and #STATUS_DEAD
        MEND

;-----------------------------------------------------------
; _CombatIsInvuln - Check if entity is invulnerable
;
; INPUT:
;   &stats = stats structure
;
; OUTPUT:
;   Z = clear if invulnerable
;-----------------------------------------------------------
        MACRO
&lab    _CombatIsInvuln &stats
&lab    lda &stats+CSTAT_INVULN
        MEND

;-----------------------------------------------------------
; _CombatRevive - Revive dead entity
;
; INPUT:
;   &stats = stats structure
;   A = HP to revive with (0 = full HP)
;-----------------------------------------------------------
        MACRO
&lab    _CombatRevive &stats
&lab    sta @cr_hp
        beq @cr_full
        sta &stats+CSTAT_HP
        bra @cr_clear
@cr_full
        lda &stats+CSTAT_MAXHP
        sta &stats+CSTAT_HP
@cr_clear
        lda &stats+CSTAT_STATUS
        and #$FFFF-STATUS_DEAD
        sta &stats+CSTAT_STATUS
        bra @cr_exit
@cr_hp  ds 2
@cr_exit
        MEND

;-----------------------------------------------------------
; _CombatGetHP - Get current HP
;
; INPUT:
;   &stats = stats structure
;
; OUTPUT:
;   A = current HP
;-----------------------------------------------------------
        MACRO
&lab    _CombatGetHP &stats
&lab    lda &stats+CSTAT_HP
        MEND

;-----------------------------------------------------------
; _CombatGetMaxHP - Get max HP
;
; INPUT:
;   &stats = stats structure
;
; OUTPUT:
;   A = max HP
;-----------------------------------------------------------
        MACRO
&lab    _CombatGetMaxHP &stats
&lab    lda &stats+CSTAT_MAXHP
        MEND

;-----------------------------------------------------------
; _CombatCanAttack - Check if teams can attack each other
;
; INPUT:
;   &stats1 = attacker stats
;   &stats2 = target stats
;
; OUTPUT:
;   Z = clear if can attack
;-----------------------------------------------------------
        MACRO
&lab    _CombatCanAttack &stats1,&stats2
&lab    ; Can attack if different teams
        lda &stats1+CSTAT_TEAM
        cmp &stats2+CSTAT_TEAM
        beq @cca_no             ; Same team
        ; Check if target is dead
        lda &stats2+CSTAT_STATUS
        and #STATUS_DEAD
        bne @cca_no
        lda #1
        bra @cca_done
@cca_no lda #0
@cca_done
        MEND


