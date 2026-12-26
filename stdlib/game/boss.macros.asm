;-----------------------------------------------------------
; boss.macros.asm - Boss Battle System
; Part of the Rosetta Standard Library
;
; Provides boss fight mechanics:
; - Multi-phase bosses
; - Health bars with segments
; - Attack patterns
; - Weak points
;-----------------------------------------------------------

;-----------------------------------------------------------
; BOSS PHASE STRUCTURE
;
;   +0: Health threshold (word, enter phase when HP <= this)
;   +2: Attack pattern (word, index)
;   +4: Speed multiplier (word, 8.8)
;   +6: Defense multiplier (word, 8.8)
;   +8: Flags (word)
;-----------------------------------------------------------

BPHASE_THRESH   equ 0
BPHASE_PATTERN  equ 2
BPHASE_SPEED    equ 4
BPHASE_DEFENSE  equ 6
BPHASE_FLAGS    equ 8
BPHASE_SIZE     equ 10

; Phase flags
BPHASEF_INVULN  equ $0001       ; Invulnerable during phase transition
BPHASEF_REGEN   equ $0002       ; Regenerates health
BPHASEF_ENRAGE  equ $0004       ; Enraged (faster attacks)

;-----------------------------------------------------------
; BOSS ATTACK STRUCTURE
;
;   +0: Type (word)
;   +2: Damage (word)
;   +4: Cooldown (word, frames)
;   +6: Duration (word, frames)
;   +8: Range (word)
;  +10: Flags (word)
;-----------------------------------------------------------

BATK_TYPE       equ 0
BATK_DAMAGE     equ 2
BATK_COOLDOWN   equ 4
BATK_DURATION   equ 6
BATK_RANGE      equ 8
BATK_FLAGS      equ 10
BATK_SIZE       equ 12

; Attack types
BATKTYPE_MELEE  equ 0
BATKTYPE_RANGED equ 1
BATKTYPE_AOE    equ 2
BATKTYPE_SUMMON equ 3
BATKTYPE_CHARGE equ 4
BATKTYPE_BEAM   equ 5

;-----------------------------------------------------------
; BOSS STRUCTURE
;
;   +0: Max HP (word)
;   +2: Current HP (word)
;   +4: Phases pointer (long)
;   +8: Phase count (word)
;  +10: Current phase (word)
;  +12: Attacks pointer (long)
;  +16: Attack count (word)
;  +18: Current attack (word)
;  +20: Attack timer (word)
;  +22: Attack cooldown (word)
;  +24: State (word)
;  +26: State timer (word)
;  +28: X position (word)
;  +30: Y position (word)
;  +32: Target X (word)
;  +34: Target Y (word)
;  +36: Flags (word)
;  +38: Phase change callback (long)
;  +42: Attack callback (long)
;  +46: Death callback (long)
;-----------------------------------------------------------

BOSS_MAXHP      equ 0
BOSS_HP         equ 2
BOSS_PHASES     equ 4
BOSS_PHASECNT   equ 8
BOSS_CURPHASE   equ 10
BOSS_ATTACKS    equ 12
BOSS_ATKCNT     equ 16
BOSS_CURATK     equ 18
BOSS_ATKTIMER   equ 20
BOSS_ATKCOOL    equ 22
BOSS_STATE      equ 24
BOSS_STATETMR   equ 26
BOSS_X          equ 28
BOSS_Y          equ 30
BOSS_TARGETX    equ 32
BOSS_TARGETY    equ 34
BOSS_FLAGS      equ 36
BOSS_PHASECB    equ 38
BOSS_ATKCB      equ 42
BOSS_DEATHCB    equ 46
BOSS_SIZE       equ 50

; Boss states
BSTATE_IDLE     equ 0
BSTATE_MOVING   equ 1
BSTATE_ATTACK   equ 2
BSTATE_COOLDOWN equ 3
BSTATE_TRANS    equ 4           ; Phase transition
BSTATE_STUNNED  equ 5
BSTATE_DEAD     equ 6

; Boss flags
BOSSF_ACTIVE    equ $0001
BOSSF_INVULN    equ $0002
BOSSF_ENRAGED   equ $0004

;-----------------------------------------------------------
; _BossInit - Initialize boss
;
; INPUT:
;   &boss = boss structure
;   &phases = phase array
;   &phasecnt = number of phases
;   &attacks = attack array
;   &atkcnt = number of attacks
;   &maxhp = maximum health
;-----------------------------------------------------------
        MACRO
&lab    _BossInit &boss,&phases,&phasecnt,&attacks,&atkcnt,&maxhp
&lab    lda #&maxhp
        sta &boss+BOSS_MAXHP
        sta &boss+BOSS_HP
        lda #<&phases
        sta &boss+BOSS_PHASES
        lda #>&phases
        sta &boss+BOSS_PHASES+2
        lda #&phasecnt
        sta &boss+BOSS_PHASECNT
        stz &boss+BOSS_CURPHASE
        lda #<&attacks
        sta &boss+BOSS_ATTACKS
        lda #>&attacks
        sta &boss+BOSS_ATTACKS+2
        lda #&atkcnt
        sta &boss+BOSS_ATKCNT
        stz &boss+BOSS_CURATK
        stz &boss+BOSS_ATKTIMER
        stz &boss+BOSS_ATKCOOL
        lda #BSTATE_IDLE
        sta &boss+BOSS_STATE
        stz &boss+BOSS_STATETMR
        stz &boss+BOSS_X
        stz &boss+BOSS_Y
        stz &boss+BOSS_TARGETX
        stz &boss+BOSS_TARGETY
        lda #BOSSF_ACTIVE
        sta &boss+BOSS_FLAGS
        stz &boss+BOSS_PHASECB
        stz &boss+BOSS_PHASECB+2
        stz &boss+BOSS_ATKCB
        stz &boss+BOSS_ATKCB+2
        stz &boss+BOSS_DEATHCB
        stz &boss+BOSS_DEATHCB+2
        MEND

;-----------------------------------------------------------
; _BossSetCallbacks - Set boss callbacks
;
; INPUT:
;   &boss = boss structure
;   &phasecb = phase change callback (A=new phase)
;   &atkcb = attack callback (A=attack index)
;   &deathcb = death callback
;-----------------------------------------------------------
        MACRO
&lab    _BossSetCallbacks &boss,&phasecb,&atkcb,&deathcb
&lab    lda #<&phasecb
        sta &boss+BOSS_PHASECB
        lda #>&phasecb
        sta &boss+BOSS_PHASECB+2
        lda #<&atkcb
        sta &boss+BOSS_ATKCB
        lda #>&atkcb
        sta &boss+BOSS_ATKCB+2
        lda #<&deathcb
        sta &boss+BOSS_DEATHCB
        lda #>&deathcb
        sta &boss+BOSS_DEATHCB+2
        MEND

;-----------------------------------------------------------
; _BossDamage - Deal damage to boss
;
; INPUT:
;   &boss = boss structure
;   A = damage amount
;
; OUTPUT:
;   A = actual damage dealt
;   C = set if boss died
;-----------------------------------------------------------
        MACRO
&lab    _BossDamage &boss
&lab    sta @bd_dmg
        ; Check invulnerable
        lda &boss+BOSS_FLAGS
        and #BOSSF_INVULN
        bne @bd_nodmg
        ; Apply damage
        lda &boss+BOSS_HP
        sec
        sbc @bd_dmg
        bcs @bd_alive
        ; Dead!
        stz &boss+BOSS_HP
        lda #BSTATE_DEAD
        sta &boss+BOSS_STATE
        lda &boss+BOSS_FLAGS
        and #$FFFF-BOSSF_ACTIVE
        sta &boss+BOSS_FLAGS
        ; Call death callback
        lda &boss+BOSS_DEATHCB+2
        ora &boss+BOSS_DEATHCB
        beq @bd_dead
        jsr @bd_dcb
@bd_dead
        lda @bd_dmg
        sec
        bra @bd_done
@bd_dcb jml [&boss+BOSS_DEATHCB]
@bd_alive
        sta &boss+BOSS_HP
        ; Check phase transition
        jsr @bd_chkphase
        lda @bd_dmg
        clc
        bra @bd_done
@bd_nodmg
        lda #0
        clc
@bd_done
        bra @bd_exit
@bd_chkphase
        ; Check if should change phase
        lda &boss+BOSS_CURPHASE
        inc a
        cmp &boss+BOSS_PHASECNT
        bcs @bd_pret            ; No more phases
        ; Get next phase threshold
        asl a                   ; *2
        sta @bd_poff
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @bd_poff            ; *10 = BPHASE_SIZE
        tay
        lda [&boss+BOSS_PHASES],y
        cmp &boss+BOSS_HP
        bcc @bd_pret            ; HP still above threshold
        ; Change phase!
        inc &boss+BOSS_CURPHASE
        lda #BSTATE_TRANS
        sta &boss+BOSS_STATE
        lda #60                 ; 1 second transition
        sta &boss+BOSS_STATETMR
        ; Set invulnerable during transition
        lda &boss+BOSS_FLAGS
        ora #BOSSF_INVULN
        sta &boss+BOSS_FLAGS
        ; Call phase callback
        lda &boss+BOSS_PHASECB+2
        ora &boss+BOSS_PHASECB
        beq @bd_pret
        lda &boss+BOSS_CURPHASE
        jsr @bd_pcb
@bd_pret
        rts
@bd_pcb jml [&boss+BOSS_PHASECB]
@bd_dmg ds 2
@bd_poff ds 2
@bd_exit
        MEND

;-----------------------------------------------------------
; _BossUpdate - Update boss AI
;
; INPUT:
;   &boss = boss structure
;   A = player X
;   X = player Y
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _BossUpdate &boss
&lab    sta &boss+BOSS_TARGETX
        stx &boss+BOSS_TARGETY
        ; Check if active
        lda &boss+BOSS_FLAGS
        and #BOSSF_ACTIVE
        beq @bu_done
        ; Handle state
        lda &boss+BOSS_STATE
        cmp #BSTATE_TRANS
        beq @bu_trans
        cmp #BSTATE_ATTACK
        beq @bu_attack
        cmp #BSTATE_COOLDOWN
        beq @bu_cool
        cmp #BSTATE_STUNNED
        beq @bu_stun
        ; Idle - pick attack
        lda &boss+BOSS_ATKCOOL
        bne @bu_decool
        ; Ready to attack
        jsr @bu_pickatk
        bra @bu_done
@bu_decool
        dec &boss+BOSS_ATKCOOL
        bra @bu_done
@bu_trans
        ; Phase transition
        dec &boss+BOSS_STATETMR
        bne @bu_done
        ; Transition complete
        lda &boss+BOSS_FLAGS
        and #$FFFF-BOSSF_INVULN
        sta &boss+BOSS_FLAGS
        lda #BSTATE_IDLE
        sta &boss+BOSS_STATE
        bra @bu_done
@bu_attack
        ; Executing attack
        dec &boss+BOSS_ATKTIMER
        bne @bu_done
        ; Attack finished - go to cooldown
        lda #BSTATE_COOLDOWN
        sta &boss+BOSS_STATE
        ; Get attack cooldown
        lda &boss+BOSS_CURATK
        asl a                   ; *2
        sta @bu_aoff
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @bu_aoff            ; *12 = BATK_SIZE
        adc #BATK_COOLDOWN
        tay
        lda [&boss+BOSS_ATTACKS],y
        sta &boss+BOSS_ATKCOOL
        bra @bu_done
@bu_cool
        dec &boss+BOSS_ATKCOOL
        bne @bu_done
        lda #BSTATE_IDLE
        sta &boss+BOSS_STATE
        bra @bu_done
@bu_stun
        dec &boss+BOSS_STATETMR
        bne @bu_done
        lda #BSTATE_IDLE
        sta &boss+BOSS_STATE
        bra @bu_done
@bu_pickatk
        ; Simple: cycle through attacks
        lda &boss+BOSS_CURATK
        inc a
        cmp &boss+BOSS_ATKCNT
        bcc @bu_setatk
        lda #0
@bu_setatk
        sta &boss+BOSS_CURATK
        ; Get attack duration
        asl a
        sta @bu_aoff
        asl a
        asl a
        clc
        adc @bu_aoff
        adc #BATK_DURATION
        tay
        lda [&boss+BOSS_ATTACKS],y
        sta &boss+BOSS_ATKTIMER
        ; Start attack
        lda #BSTATE_ATTACK
        sta &boss+BOSS_STATE
        ; Call attack callback
        lda &boss+BOSS_ATKCB+2
        ora &boss+BOSS_ATKCB
        beq @bu_aret
        lda &boss+BOSS_CURATK
        jsr @bu_acb
@bu_aret
        rts
@bu_acb jml [&boss+BOSS_ATKCB]
@bu_done
        bra @bu_exit
@bu_aoff ds 2
@bu_exit
        MEND

;-----------------------------------------------------------
; _BossGetHPPercent - Get HP as percentage
;
; INPUT:
;   &boss = boss structure
;
; OUTPUT:
;   A = HP percentage (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _BossGetHPPercent &boss
&lab    lda &boss+BOSS_HP
        sta @bghp_hp
        ; HP * 100 / MaxHP
        lda #0
        ldx #7
@bghp_mul
        asl @bghp_hp
        rol a
        dex
        bne @bghp_mul
        ; A now has HP * 128 (approx * 100)
        ; Divide by MaxHP
        ldx &boss+BOSS_MAXHP
        beq @bghp_zero
        sta @bghp_num
        lda #0
        ldx #8
@bghp_div
        asl @bghp_num
        rol a
        cmp &boss+BOSS_MAXHP
        bcc @bghp_dnext
        sbc &boss+BOSS_MAXHP
        inc @bghp_num
@bghp_dnext
        dex
        bne @bghp_div
        lda @bghp_num
        ; Clamp to 100
        cmp #100
        bcc @bghp_done
        lda #100
        bra @bghp_done
@bghp_zero
        lda #0
@bghp_done
        bra @bghp_exit
@bghp_hp ds 2
@bghp_num ds 2
@bghp_exit
        MEND

;-----------------------------------------------------------
; _BossStun - Stun the boss
;
; INPUT:
;   &boss = boss structure
;   A = stun duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _BossStun &boss
&lab    sta &boss+BOSS_STATETMR
        lda #BSTATE_STUNNED
        sta &boss+BOSS_STATE
        MEND

;-----------------------------------------------------------
; _BossIsAlive - Check if boss is alive
;
; INPUT:
;   &boss = boss structure
;
; OUTPUT:
;   Z = clear if alive
;-----------------------------------------------------------
        MACRO
&lab    _BossIsAlive &boss
&lab    lda &boss+BOSS_FLAGS
        and #BOSSF_ACTIVE
        MEND

;-----------------------------------------------------------
; _BossGetPhase - Get current phase
;
; INPUT:
;   &boss = boss structure
;
; OUTPUT:
;   A = current phase (0-based)
;-----------------------------------------------------------
        MACRO
&lab    _BossGetPhase &boss
&lab    lda &boss+BOSS_CURPHASE
        MEND


