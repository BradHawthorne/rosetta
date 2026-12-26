;-----------------------------------------------------------
; faction.macros.asm - Faction/Reputation System
; Part of the Rosetta Standard Library
;
; Provides faction management:
; - Reputation tracking
; - Faction relationships
; - Reputation thresholds
; - Faction standing effects
;-----------------------------------------------------------

;-----------------------------------------------------------
; FACTION DEFINITION STRUCTURE
;
;   +0: Faction ID (word)
;   +2: Name pointer (long)
;   +6: Current reputation (word, signed)
;   +8: Min reputation (word, signed)
;  +10: Max reputation (word, signed)
;  +12: Flags (word)
;-----------------------------------------------------------

FACTION_ID      equ 0
FACTION_NAME    equ 2
FACTION_REP     equ 6
FACTION_MIN     equ 8
FACTION_MAX     equ 10
FACTION_FLAGS   equ 12
FACTION_SIZE    equ 14

; Faction flags
FACTIONF_ACTIVE equ $0001       ; Faction is active
FACTIONF_HIDDEN equ $0002       ; Hidden from UI
FACTIONF_LOCKED equ $0004       ; Rep cannot change

; Reputation thresholds (standard scale -1000 to +1000)
REP_HATED       equ -1000
REP_HOSTILE     equ -500
REP_UNFRIENDLY  equ -100
REP_NEUTRAL     equ 0
REP_FRIENDLY    equ 100
REP_HONORED     equ 500
REP_EXALTED     equ 1000

;-----------------------------------------------------------
; FACTION RELATIONSHIP STRUCTURE
;
;   +0: Faction A index (word)
;   +2: Faction B index (word)
;   +4: Relationship (word, signed, -100 to +100)
;-----------------------------------------------------------

FREL_A          equ 0
FREL_B          equ 2
FREL_VALUE      equ 4
FREL_SIZE       equ 6

;-----------------------------------------------------------
; FACTION MANAGER STRUCTURE
;
;   +0: Factions pointer (long)
;   +4: Faction count (word)
;   +6: Relationships pointer (long)
;  +10: Relationship count (word)
;  +12: Rep change callback (long)
;  +16: Standing change callback (long)
;-----------------------------------------------------------

FMGR_FACTIONS   equ 0
FMGR_FCOUNT     equ 4
FMGR_RELS       equ 6
FMGR_RELCOUNT   equ 10
FMGR_REPCB      equ 12
FMGR_STANDCB    equ 16
FMGR_SIZE       equ 20

;-----------------------------------------------------------
; _FactionMgrInit - Initialize faction manager
;
; INPUT:
;   &mgr = manager structure
;   &factions = faction array
;   &fcount = faction count
;   &rels = relationships array
;   &relcount = relationship count
;-----------------------------------------------------------
        MACRO
&lab    _FactionMgrInit &mgr,&factions,&fcount,&rels,&relcount
&lab    lda #<&factions
        sta &mgr+FMGR_FACTIONS
        lda #>&factions
        sta &mgr+FMGR_FACTIONS+2
        lda #&fcount
        sta &mgr+FMGR_FCOUNT
        lda #<&rels
        sta &mgr+FMGR_RELS
        lda #>&rels
        sta &mgr+FMGR_RELS+2
        lda #&relcount
        sta &mgr+FMGR_RELCOUNT
        stz &mgr+FMGR_REPCB
        stz &mgr+FMGR_REPCB+2
        stz &mgr+FMGR_STANDCB
        stz &mgr+FMGR_STANDCB+2
        MEND

;-----------------------------------------------------------
; _FactionGetRep - Get reputation with faction
;
; INPUT:
;   &mgr = manager structure
;   A = faction index
;
; OUTPUT:
;   A = reputation (signed)
;-----------------------------------------------------------
        MACRO
&lab    _FactionGetRep &mgr
&lab    asl a                   ; *2
        sta @fgr_off
        asl a                   ; *4
        sta @fgr_t
        asl a                   ; *8
        clc
        adc @fgr_t              ; *12
        adc @fgr_off            ; *14 = FACTION_SIZE
        adc #FACTION_REP
        tay
        lda [&mgr+FMGR_FACTIONS],y
        bra @fgr_exit
@fgr_off ds 2
@fgr_t  ds 2
@fgr_exit
        MEND

;-----------------------------------------------------------
; _FactionSetRep - Set reputation with faction
;
; INPUT:
;   &mgr = manager structure
;   &faction = faction index
;   A = new reputation (signed)
;-----------------------------------------------------------
        MACRO
&lab    _FactionSetRep &mgr,&faction
&lab    sta @fsr_rep
        ; Calculate offset
        lda #&faction
        asl a
        sta @fsr_off
        asl a
        sta @fsr_t
        asl a
        clc
        adc @fsr_t
        adc @fsr_off
        tay
        ; Get min/max
        tya
        clc
        adc #FACTION_MIN
        tay
        lda [&mgr+FMGR_FACTIONS],y
        sta @fsr_min
        iny
        iny
        lda [&mgr+FMGR_FACTIONS],y
        sta @fsr_max
        ; Clamp reputation
        lda @fsr_rep
        cmp @fsr_min
        bpl @fsr_chkmax
        lda @fsr_min
        bra @fsr_store
@fsr_chkmax
        cmp @fsr_max
        bmi @fsr_store
        beq @fsr_store
        lda @fsr_max
@fsr_store
        sta @fsr_rep
        ; Store
        lda #&faction
        asl a
        sta @fsr_off
        asl a
        sta @fsr_t
        asl a
        clc
        adc @fsr_t
        adc @fsr_off
        adc #FACTION_REP
        tay
        lda @fsr_rep
        sta [&mgr+FMGR_FACTIONS],y
        bra @fsr_exit
@fsr_rep ds 2
@fsr_off ds 2
@fsr_t  ds 2
@fsr_min ds 2
@fsr_max ds 2
@fsr_exit
        MEND

;-----------------------------------------------------------
; _FactionModRep - Modify reputation
;
; INPUT:
;   &mgr = manager structure
;   A = faction index
;   X = delta (signed)
;
; OUTPUT:
;   A = new reputation
;-----------------------------------------------------------
        MACRO
&lab    _FactionModRep &mgr
&lab    sta @fmr_fac
        stx @fmr_delta
        ; Get current
        _FactionGetRep &mgr
        sta @fmr_old
        ; Add delta
        clc
        adc @fmr_delta
        sta @fmr_new
        ; Get old standing
        lda @fmr_old
        jsr @fmr_stand
        sta @fmr_ostand
        ; Set new rep
        lda @fmr_fac
        asl a
        sta @fmr_off
        asl a
        sta @fmr_t
        asl a
        clc
        adc @fmr_t
        adc @fmr_off
        tay
        ; Get min/max
        tya
        clc
        adc #FACTION_MIN
        tay
        lda [&mgr+FMGR_FACTIONS],y
        sta @fmr_min
        iny
        iny
        lda [&mgr+FMGR_FACTIONS],y
        sta @fmr_max
        ; Clamp
        lda @fmr_new
        cmp @fmr_min
        bpl @fmr_chkmax
        lda @fmr_min
        bra @fmr_store
@fmr_chkmax
        cmp @fmr_max
        bmi @fmr_store
        beq @fmr_store
        lda @fmr_max
@fmr_store
        sta @fmr_new
        ; Store
        lda @fmr_fac
        asl a
        sta @fmr_off
        asl a
        sta @fmr_t
        asl a
        clc
        adc @fmr_t
        adc @fmr_off
        adc #FACTION_REP
        tay
        lda @fmr_new
        sta [&mgr+FMGR_FACTIONS],y
        ; Check standing change
        jsr @fmr_stand
        cmp @fmr_ostand
        beq @fmr_nocb
        sta @fmr_nstand
        ; Call standing callback
        lda &mgr+FMGR_STANDCB+2
        ora &mgr+FMGR_STANDCB
        beq @fmr_nocb
        ldy @fmr_nstand
        ldx @fmr_ostand
        lda @fmr_fac
        jsr @fmr_scb
@fmr_nocb
        lda @fmr_new
        bra @fmr_done
@fmr_scb
        jml [&mgr+FMGR_STANDCB]
@fmr_stand
        ; Convert rep to standing (0-6)
        cmp #REP_EXALTED
        bpl @fmr_s6
        cmp #REP_HONORED
        bpl @fmr_s5
        cmp #REP_FRIENDLY
        bpl @fmr_s4
        cmp #REP_NEUTRAL
        bpl @fmr_s3
        cmp #REP_UNFRIENDLY
        bpl @fmr_s2
        cmp #REP_HOSTILE
        bpl @fmr_s1
        lda #0                  ; Hated
        rts
@fmr_s1 lda #1                  ; Hostile
        rts
@fmr_s2 lda #2                  ; Unfriendly
        rts
@fmr_s3 lda #3                  ; Neutral
        rts
@fmr_s4 lda #4                  ; Friendly
        rts
@fmr_s5 lda #5                  ; Honored
        rts
@fmr_s6 lda #6                  ; Exalted
        rts
@fmr_done
        bra @fmr_exit
@fmr_fac ds 2
@fmr_delta ds 2
@fmr_old ds 2
@fmr_new ds 2
@fmr_ostand ds 2
@fmr_nstand ds 2
@fmr_off ds 2
@fmr_t  ds 2
@fmr_min ds 2
@fmr_max ds 2
@fmr_exit
        MEND

;-----------------------------------------------------------
; _FactionGetStanding - Get standing level (0-6)
;
; INPUT:
;   &mgr = manager structure
;   A = faction index
;
; OUTPUT:
;   A = standing (0=hated to 6=exalted)
;-----------------------------------------------------------
        MACRO
&lab    _FactionGetStanding &mgr
&lab    _FactionGetRep &mgr
        ; Convert rep to standing
        cmp #REP_EXALTED
        bpl @fgs_ex
        cmp #REP_HONORED
        bpl @fgs_hon
        cmp #REP_FRIENDLY
        bpl @fgs_fr
        cmp #REP_NEUTRAL
        bpl @fgs_neu
        cmp #REP_UNFRIENDLY
        bpl @fgs_unf
        cmp #REP_HOSTILE
        bpl @fgs_hos
        lda #0                  ; Hated
        bra @fgs_done
@fgs_hos
        lda #1
        bra @fgs_done
@fgs_unf
        lda #2
        bra @fgs_done
@fgs_neu
        lda #3
        bra @fgs_done
@fgs_fr
        lda #4
        bra @fgs_done
@fgs_hon
        lda #5
        bra @fgs_done
@fgs_ex
        lda #6
@fgs_done
        MEND

;-----------------------------------------------------------
; _FactionGetRelationship - Get relationship between factions
;
; INPUT:
;   &mgr = manager structure
;   A = faction A index
;   X = faction B index
;
; OUTPUT:
;   A = relationship (-100 to +100)
;-----------------------------------------------------------
        MACRO
&lab    _FactionGetRelationship &mgr
&lab    sta @fgrel_a
        stx @fgrel_b
        ; Search relationships
        lda &mgr+FMGR_RELCOUNT
        sta @fgrel_cnt
        ldy #0
@fgrel_loop
        sty @fgrel_off
        ; Check A
        lda [&mgr+FMGR_RELS],y
        cmp @fgrel_a
        bne @fgrel_chkrev
        ; Check B
        iny
        iny
        lda [&mgr+FMGR_RELS],y
        cmp @fgrel_b
        beq @fgrel_found
        bra @fgrel_next
@fgrel_chkrev
        ; Check reverse (B, A)
        cmp @fgrel_b
        bne @fgrel_next
        iny
        iny
        lda [&mgr+FMGR_RELS],y
        cmp @fgrel_a
        beq @fgrel_found
@fgrel_next
        ldy @fgrel_off
        tya
        clc
        adc #FREL_SIZE
        tay
        dec @fgrel_cnt
        bne @fgrel_loop
        ; Not found - neutral
        lda #0
        bra @fgrel_done
@fgrel_found
        iny
        iny
        lda [&mgr+FMGR_RELS],y
@fgrel_done
        bra @fgrel_exit
@fgrel_a ds 2
@fgrel_b ds 2
@fgrel_cnt ds 2
@fgrel_off ds 2
@fgrel_exit
        MEND

;-----------------------------------------------------------
; _FactionIsHostile - Check if faction is hostile to player
;
; INPUT:
;   &mgr = manager structure
;   A = faction index
;
; OUTPUT:
;   Z = clear if hostile (standing < 2)
;-----------------------------------------------------------
        MACRO
&lab    _FactionIsHostile &mgr
&lab    _FactionGetStanding &mgr
        cmp #2                  ; < Unfriendly = hostile
        MEND

;-----------------------------------------------------------
; _FactionIsFriendly - Check if faction is friendly
;
; INPUT:
;   &mgr = manager structure
;   A = faction index
;
; OUTPUT:
;   Z = clear if friendly (standing >= 4)
;-----------------------------------------------------------
        MACRO
&lab    _FactionIsFriendly &mgr
&lab    _FactionGetStanding &mgr
        cmp #4
        bcc @fif_no
        lda #1
        bra @fif_done
@fif_no lda #0
@fif_done
        MEND


