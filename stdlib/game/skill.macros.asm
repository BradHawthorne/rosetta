;-----------------------------------------------------------
; skill.macros.asm - Skill/Ability System
; Part of the Rosetta Standard Library
;
; Provides skill/ability management:
; - Cooldown tracking
; - Mana/resource costs
; - Skill levels
; - Combo chains
;-----------------------------------------------------------

;-----------------------------------------------------------
; SKILL DEFINITION STRUCTURE
;
;   +0: ID (word)
;   +2: Cost (word, mana/energy)
;   +4: Cooldown (word, frames)
;   +6: Damage/Effect (word)
;   +8: Range (word)
;  +10: Level required (word)
;  +12: Flags (word)
;-----------------------------------------------------------

SKILL_ID        equ 0
SKILL_COST      equ 2
SKILL_COOLDOWN  equ 4
SKILL_DAMAGE    equ 6
SKILL_RANGE     equ 8
SKILL_LEVEL     equ 10
SKILL_FLAGS     equ 12
SKILL_SIZE      equ 14

; Skill flags
SKILLF_ENABLED  equ $0001       ; Skill is usable
SKILLF_PASSIVE  equ $0002       ; Always active
SKILLF_TARGET   equ $0004       ; Needs target
SKILLF_AOE      equ $0008       ; Area of effect
SKILLF_BUFF     equ $0010       ; Buff type
SKILLF_DEBUFF   equ $0020       ; Debuff type
SKILLF_HEAL     equ $0040       ; Healing

;-----------------------------------------------------------
; SKILL SLOT STRUCTURE (runtime state)
;
;   +0: Skill def index (word)
;   +2: Current cooldown (word, 0=ready)
;   +4: Current level (word)
;   +6: Use count (word)
;-----------------------------------------------------------

SSLOT_SKILL     equ 0
SSLOT_COOL      equ 2
SSLOT_LEVEL     equ 4
SSLOT_USES      equ 6
SSLOT_SIZE      equ 8

;-----------------------------------------------------------
; SKILL MANAGER STRUCTURE
;
;   +0: Skill defs pointer (long)
;   +4: Skill count (word)
;   +6: Slot array pointer (long)
;  +10: Slot count (word)
;  +12: Current mana pointer (long)
;  +16: Use callback (long)
;-----------------------------------------------------------

SMGR_DEFS       equ 0
SMGR_DEFCNT     equ 4
SMGR_SLOTS      equ 6
SMGR_SLOTCNT    equ 10
SMGR_MANAPTR    equ 12
SMGR_USECB      equ 16
SMGR_SIZE       equ 20

;-----------------------------------------------------------
; _SkillMgrInit - Initialize skill manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = skill definitions array
;   &defcount = number of definitions
;   &slots = slot array
;   &slotcount = number of slots
;   &manaptr = pointer to mana variable
;-----------------------------------------------------------
        MACRO
&lab    _SkillMgrInit &mgr,&defs,&defcount,&slots,&slotcount,&manaptr
&lab    lda #<&defs
        sta &mgr+SMGR_DEFS
        lda #>&defs
        sta &mgr+SMGR_DEFS+2
        lda #&defcount
        sta &mgr+SMGR_DEFCNT
        lda #<&slots
        sta &mgr+SMGR_SLOTS
        lda #>&slots
        sta &mgr+SMGR_SLOTS+2
        lda #&slotcount
        sta &mgr+SMGR_SLOTCNT
        lda #<&manaptr
        sta &mgr+SMGR_MANAPTR
        lda #>&manaptr
        sta &mgr+SMGR_MANAPTR+2
        stz &mgr+SMGR_USECB
        stz &mgr+SMGR_USECB+2
        ; Clear slots
        lda #&slotcount
        sta @smi_cnt
        ldy #0
@smi_loop
        lda #$FFFF              ; No skill
        sta [&mgr+SMGR_SLOTS],y
        tya
        clc
        adc #SSLOT_SIZE
        tay
        dec @smi_cnt
        bne @smi_loop
        bra @smi_exit
@smi_cnt ds 2
@smi_exit
        MEND

;-----------------------------------------------------------
; _SkillEquip - Equip a skill to a slot
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;   X = skill def index
;-----------------------------------------------------------
        MACRO
&lab    _SkillEquip &mgr
&lab    sta @se_slot
        stx @se_skill
        ; Calculate slot offset
        asl a
        asl a
        asl a                   ; *8 = SSLOT_SIZE
        tay
        ; Store skill index
        lda @se_skill
        sta [&mgr+SMGR_SLOTS],y
        iny
        iny
        ; Clear cooldown
        lda #0
        sta [&mgr+SMGR_SLOTS],y
        iny
        iny
        ; Set level to 1
        lda #1
        sta [&mgr+SMGR_SLOTS],y
        iny
        iny
        ; Clear uses
        lda #0
        sta [&mgr+SMGR_SLOTS],y
        bra @se_exit
@se_slot ds 2
@se_skill ds 2
@se_exit
        MEND

;-----------------------------------------------------------
; _SkillUnequip - Remove skill from slot
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;-----------------------------------------------------------
        MACRO
&lab    _SkillUnequip &mgr
&lab    asl a
        asl a
        asl a
        tay
        lda #$FFFF
        sta [&mgr+SMGR_SLOTS],y
        MEND

;-----------------------------------------------------------
; _SkillCanUse - Check if skill can be used
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   A = 0=ok, 1=no skill, 2=on cooldown, 3=no mana, 4=disabled
;   Z = set if can use
;-----------------------------------------------------------
        MACRO
&lab    _SkillCanUse &mgr
&lab    sta @scu_slot
        ; Get slot
        asl a
        asl a
        asl a
        tay
        lda [&mgr+SMGR_SLOTS],y
        cmp #$FFFF
        bne @scu_hassk
        lda #1                  ; No skill
        bra @scu_done
@scu_hassk
        sta @scu_skill
        ; Check cooldown
        iny
        iny
        lda [&mgr+SMGR_SLOTS],y
        beq @scu_chkdef
        lda #2                  ; On cooldown
        bra @scu_done
@scu_chkdef
        ; Get skill definition
        lda @scu_skill
        asl a                   ; *2
        sta @scu_off
        asl a                   ; *4
        sta @scu_t
        asl a                   ; *8
        clc
        adc @scu_t              ; *12
        adc @scu_off            ; *14 = SKILL_SIZE
        tay
        ; Check if enabled
        tya
        clc
        adc #SKILL_FLAGS
        tay
        lda [&mgr+SMGR_DEFS],y
        and #SKILLF_ENABLED
        bne @scu_chkmana
        lda #4                  ; Disabled
        bra @scu_done
@scu_chkmana
        ; Check mana cost
        lda @scu_skill
        asl a
        sta @scu_off
        asl a
        sta @scu_t
        asl a
        clc
        adc @scu_t
        adc @scu_off
        adc #SKILL_COST
        tay
        lda [&mgr+SMGR_DEFS],y
        sta @scu_cost
        lda [&mgr+SMGR_MANAPTR]
        cmp @scu_cost
        bcc @scu_nomana
        lda #0                  ; Can use
        bra @scu_done
@scu_nomana
        lda #3                  ; No mana
@scu_done
        cmp #0                  ; Set Z
        bra @scu_exit
@scu_slot ds 2
@scu_skill ds 2
@scu_off ds 2
@scu_t  ds 2
@scu_cost ds 2
@scu_exit
        MEND

;-----------------------------------------------------------
; _SkillUse - Use a skill
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   A = skill damage/effect value ($FFFF if failed)
;   C = set if successful
;-----------------------------------------------------------
        MACRO
&lab    _SkillUse &mgr
&lab    sta @su_slot
        ; Check if can use
        _SkillCanUse &mgr
        bne @su_fail
        ; Deduct mana
        lda @su_slot
        asl a
        asl a
        asl a
        tay
        lda [&mgr+SMGR_SLOTS],y
        sta @su_skill
        ; Get cost
        asl a
        sta @su_off
        asl a
        sta @su_t
        asl a
        clc
        adc @su_t
        adc @su_off
        adc #SKILL_COST
        tay
        lda [&mgr+SMGR_DEFS],y
        sta @su_cost
        lda [&mgr+SMGR_MANAPTR]
        sec
        sbc @su_cost
        sta [&mgr+SMGR_MANAPTR]
        ; Set cooldown
        lda @su_skill
        asl a
        sta @su_off
        asl a
        sta @su_t
        asl a
        clc
        adc @su_t
        adc @su_off
        adc #SKILL_COOLDOWN
        tay
        lda [&mgr+SMGR_DEFS],y
        sta @su_cool
        lda @su_slot
        asl a
        asl a
        asl a
        adc #SSLOT_COOL
        tay
        lda @su_cool
        sta [&mgr+SMGR_SLOTS],y
        ; Increment uses
        iny
        iny
        iny
        iny
        lda [&mgr+SMGR_SLOTS],y
        inc a
        sta [&mgr+SMGR_SLOTS],y
        ; Get damage value
        lda @su_skill
        asl a
        sta @su_off
        asl a
        sta @su_t
        asl a
        clc
        adc @su_t
        adc @su_off
        adc #SKILL_DAMAGE
        tay
        lda [&mgr+SMGR_DEFS],y
        sta @su_dmg
        ; Call use callback
        lda &mgr+SMGR_USECB+2
        ora &mgr+SMGR_USECB
        beq @su_success
        ldx @su_skill
        lda @su_slot
        jsr @su_cb
        bra @su_success
@su_cb  jml [&mgr+SMGR_USECB]
@su_success
        lda @su_dmg
        sec
        bra @su_done
@su_fail
        lda #$FFFF
        clc
@su_done
        bra @su_exit
@su_slot ds 2
@su_skill ds 2
@su_off ds 2
@su_t   ds 2
@su_cost ds 2
@su_cool ds 2
@su_dmg ds 2
@su_exit
        MEND

;-----------------------------------------------------------
; _SkillUpdate - Update all cooldowns
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _SkillUpdate &mgr
&lab    lda &mgr+SMGR_SLOTCNT
        sta @supd_cnt
        ldy #SSLOT_COOL
@supd_loop
        ; Check if skill equipped
        sty @supd_off
        dey
        dey
        lda [&mgr+SMGR_SLOTS],y
        cmp #$FFFF
        beq @supd_next
        ; Decrement cooldown if > 0
        ldy @supd_off
        lda [&mgr+SMGR_SLOTS],y
        beq @supd_next
        dec a
        sta [&mgr+SMGR_SLOTS],y
@supd_next
        ldy @supd_off
        tya
        clc
        adc #SSLOT_SIZE
        tay
        dec @supd_cnt
        bne @supd_loop
        bra @supd_exit
@supd_cnt ds 2
@supd_off ds 2
@supd_exit
        MEND

;-----------------------------------------------------------
; _SkillGetCooldown - Get remaining cooldown
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   A = frames remaining (0 = ready)
;-----------------------------------------------------------
        MACRO
&lab    _SkillGetCooldown &mgr
&lab    asl a
        asl a
        asl a
        adc #SSLOT_COOL
        tay
        lda [&mgr+SMGR_SLOTS],y
        MEND

;-----------------------------------------------------------
; _SkillLevelUp - Increase skill level
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   A = new level
;-----------------------------------------------------------
        MACRO
&lab    _SkillLevelUp &mgr
&lab    asl a
        asl a
        asl a
        adc #SSLOT_LEVEL
        tay
        lda [&mgr+SMGR_SLOTS],y
        inc a
        sta [&mgr+SMGR_SLOTS],y
        MEND

;-----------------------------------------------------------
; _SkillSetCallback - Set use callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=slot, X=skill def index)
;-----------------------------------------------------------
        MACRO
&lab    _SkillSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+SMGR_USECB
        lda #>&callback
        sta &mgr+SMGR_USECB+2
        MEND


