;-----------------------------------------------------------
; equipment.macros.asm - Equipment/Loadout System
; Part of the Rosetta Standard Library
;
; Provides equipment management:
; - Equipment slots (weapon, armor, accessory)
; - Stat bonuses from equipment
; - Set bonuses
; - Equipment requirements
;-----------------------------------------------------------

;-----------------------------------------------------------
; EQUIPMENT ITEM STRUCTURE
;
;   +0: Item ID (word)
;   +2: Slot type (word)
;   +4: Stat bonuses pointer (long)
;   +6: Requirements (word, bitmask)
;   +8: Set ID (word, 0=no set)
;  +10: Flags (word)
;-----------------------------------------------------------

EQUIP_ID        equ 0
EQUIP_SLOT      equ 2
EQUIP_STATS     equ 4
EQUIP_REQS      equ 8
EQUIP_SET       equ 10
EQUIP_FLAGS     equ 12
EQUIP_SIZE      equ 14

; Equipment slots
ESLOT_WEAPON    equ 0
ESLOT_OFFHAND   equ 1
ESLOT_HEAD      equ 2
ESLOT_BODY      equ 3
ESLOT_HANDS     equ 4
ESLOT_FEET      equ 5
ESLOT_ACC1      equ 6
ESLOT_ACC2      equ 7
ESLOT_MAX       equ 8

; Equipment flags
EQUIPF_TWOHANDED equ $0001      ; Uses both weapon+offhand
EQUIPF_UNIQUE   equ $0002       ; Only one equipped
EQUIPF_CURSED   equ $0004       ; Cannot unequip

; Requirement bits
EREQ_STR        equ $0001       ; Strength requirement
EREQ_DEX        equ $0002       ; Dexterity requirement
EREQ_INT        equ $0004       ; Intelligence requirement
EREQ_LEVEL      equ $0008       ; Level requirement
EREQ_CLASS      equ $0010       ; Class requirement

;-----------------------------------------------------------
; STAT BONUS STRUCTURE (pointed to by equipment)
;
;   +0: Attack (word, signed)
;   +2: Defense (word, signed)
;   +4: Speed (word, signed)
;   +6: HP bonus (word, signed)
;   +8: MP bonus (word, signed)
;  +10: Special (word, effect ID)
;-----------------------------------------------------------

EQSTAT_ATK      equ 0
EQSTAT_DEF      equ 2
EQSTAT_SPD      equ 4
EQSTAT_HP       equ 6
EQSTAT_MP       equ 8
EQSTAT_SPECIAL  equ 10
EQSTAT_SIZE     equ 12

;-----------------------------------------------------------
; SET BONUS STRUCTURE
;
;   +0: Set ID (word)
;   +2: Pieces needed (word)
;   +4: Bonus stats pointer (long)
;-----------------------------------------------------------

EQSET_ID        equ 0
EQSET_PIECES    equ 2
EQSET_BONUS     equ 4
EQSET_SIZE      equ 8

;-----------------------------------------------------------
; EQUIPMENT MANAGER STRUCTURE
;
;   +0: Equipped items (16 bytes, 8 slots * word)
;  +16: Items database pointer (long)
;  +20: Item count (word)
;  +22: Sets database pointer (long)
;  +26: Set count (word)
;  +28: Total stats (12 bytes)
;  +40: Change callback (long)
;-----------------------------------------------------------

EQMGR_SLOTS     equ 0
EQMGR_ITEMS     equ 16
EQMGR_ITEMCNT   equ 20
EQMGR_SETS      equ 22
EQMGR_SETCNT    equ 26
EQMGR_STATS     equ 28
EQMGR_CALLBACK  equ 40
EQMGR_SIZE      equ 44

;-----------------------------------------------------------
; _EquipMgrInit - Initialize equipment manager
;
; INPUT:
;   &mgr = manager structure
;   &items = item database
;   &itemcnt = number of items
;   &sets = set database (0 if none)
;   &setcnt = number of sets
;-----------------------------------------------------------
        MACRO
&lab    _EquipMgrInit &mgr,&items,&itemcnt,&sets,&setcnt
&lab    ; Clear slots
        ldx #0
@emi_loop
        lda #$FFFF              ; Empty slot
        sta &mgr+EQMGR_SLOTS,x
        inx
        inx
        cpx #16
        bcc @emi_loop
        ; Set database pointers
        lda #<&items
        sta &mgr+EQMGR_ITEMS
        lda #>&items
        sta &mgr+EQMGR_ITEMS+2
        lda #&itemcnt
        sta &mgr+EQMGR_ITEMCNT
        lda #<&sets
        sta &mgr+EQMGR_SETS
        lda #>&sets
        sta &mgr+EQMGR_SETS+2
        lda #&setcnt
        sta &mgr+EQMGR_SETCNT
        ; Clear stats
        ldx #0
@emi_stat
        stz &mgr+EQMGR_STATS,x
        inx
        inx
        cpx #12
        bcc @emi_stat
        stz &mgr+EQMGR_CALLBACK
        stz &mgr+EQMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _EquipItem - Equip an item
;
; INPUT:
;   &mgr = manager structure
;   A = item ID from database
;
; OUTPUT:
;   C = set if equipped successfully
;   A = unequipped item ID ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _EquipItem &mgr
&lab    sta @ei_id
        ; Find item in database
        lda &mgr+EQMGR_ITEMCNT
        sta @ei_cnt
        ldy #0
@ei_find
        sty @ei_off
        lda [&mgr+EQMGR_ITEMS],y
        cmp @ei_id
        beq @ei_found
        tya
        clc
        adc #EQUIP_SIZE
        tay
        dec @ei_cnt
        bne @ei_find
        ; Not found
        lda #$FFFF
        clc
        bra @ei_done
@ei_found
        ; Get slot type
        ldy @ei_off
        iny
        iny
        lda [&mgr+EQMGR_ITEMS],y
        sta @ei_slot
        ; Get current in slot
        asl a
        tax
        lda &mgr+EQMGR_SLOTS,x
        sta @ei_old
        ; Equip new item
        lda @ei_id
        sta &mgr+EQMGR_SLOTS,x
        ; Check two-handed
        ldy @ei_off
        tya
        clc
        adc #EQUIP_FLAGS
        tay
        lda [&mgr+EQMGR_ITEMS],y
        and #EQUIPF_TWOHANDED
        beq @ei_recalc
        ; Clear offhand
        lda #$FFFF
        sta &mgr+EQMGR_SLOTS+ESLOT_OFFHAND*2
@ei_recalc
        ; Recalculate stats
        jsr @ei_calcstats
        ; Call callback
        lda &mgr+EQMGR_CALLBACK+2
        ora &mgr+EQMGR_CALLBACK
        beq @ei_ret
        lda @ei_slot
        ldx @ei_id
        jsr @ei_cb
@ei_ret
        lda @ei_old
        sec
@ei_done
        bra @ei_exit
@ei_cb  jml [&mgr+EQMGR_CALLBACK]
        ; Calculate total stats
@ei_calcstats
        ; Clear totals
        ldx #0
@ei_clr stz &mgr+EQMGR_STATS,x
        inx
        inx
        cpx #12
        bcc @ei_clr
        ; Sum all equipped items
        ldx #0
@ei_sloop
        stx @ei_sidx
        lda &mgr+EQMGR_SLOTS,x
        cmp #$FFFF
        beq @ei_snext
        ; Find item
        sta @ei_sid
        lda &mgr+EQMGR_ITEMCNT
        sta @ei_scnt
        ldy #0
@ei_sfind
        sty @ei_soff
        lda [&mgr+EQMGR_ITEMS],y
        cmp @ei_sid
        beq @ei_sfound
        tya
        clc
        adc #EQUIP_SIZE
        tay
        dec @ei_scnt
        bne @ei_sfind
        bra @ei_snext
@ei_sfound
        ; Get stats pointer
        ldy @ei_soff
        tya
        clc
        adc #EQUIP_STATS
        tay
        lda [&mgr+EQMGR_ITEMS],y
        sta @ei_sptr
        iny
        iny
        lda [&mgr+EQMGR_ITEMS],y
        sta @ei_sptr+2
        ; Add stats
        ldy #0
@ei_addstat
        lda [@ei_sptr],y
        clc
        adc &mgr+EQMGR_STATS,y
        sta &mgr+EQMGR_STATS,y
        iny
        iny
        cpy #12
        bcc @ei_addstat
@ei_snext
        ldx @ei_sidx
        inx
        inx
        cpx #16
        bcc @ei_sloop
        ; Add set bonuses
        lda &mgr+EQMGR_SETCNT
        beq @ei_setdone
        sta @ei_setcnt
        ldy #0
@ei_setloop
        sty @ei_setoff
        lda [&mgr+EQMGR_SETS],y
        sta @ei_setid
        iny
        iny
        lda [&mgr+EQMGR_SETS],y
        sta @ei_setpieces
        iny
        iny
        lda [&mgr+EQMGR_SETS],y
        sta @ei_setbonus
        iny
        iny
        lda [&mgr+EQMGR_SETS],y
        sta @ei_setbonus+2
        lda #0
        sta @ei_setmatch
        ldx #0
@ei_setcount
        lda &mgr+EQMGR_SLOTS,x
        cmp #$FFFF
        beq @ei_setnextslot
        sta @ei_sid
        lda &mgr+EQMGR_ITEMCNT
        sta @ei_scnt
        ldy #0
@ei_setfind
        sty @ei_soff
        lda [&mgr+EQMGR_ITEMS],y
        cmp @ei_sid
        beq @ei_setfound
        tya
        clc
        adc #EQUIP_SIZE
        tay
        dec @ei_scnt
        bne @ei_setfind
        bra @ei_setnextslot
@ei_setfound
        ldy @ei_soff
        tya
        clc
        adc #EQUIP_SET
        tay
        lda [&mgr+EQMGR_ITEMS],y
        cmp @ei_setid
        bne @ei_setnextslot
        inc @ei_setmatch
@ei_setnextslot
        inx
        inx
        cpx #16
        bcc @ei_setcount
        lda @ei_setmatch
        cmp @ei_setpieces
        bcc @ei_setadvance
        ldy #0
@ei_setadd
        lda [@ei_setbonus],y
        clc
        adc &mgr+EQMGR_STATS,y
        sta &mgr+EQMGR_STATS,y
        iny
        iny
        cpy #12
        bcc @ei_setadd
@ei_setadvance
        ldy @ei_setoff
        tya
        clc
        adc #EQSET_SIZE
        tay
        dec @ei_setcnt
        bne @ei_setloop
@ei_setdone
        rts
@ei_id  ds 2
@ei_cnt ds 2
@ei_off ds 2
@ei_slot ds 2
@ei_old ds 2
@ei_sidx ds 2
@ei_sid ds 2
@ei_scnt ds 2
@ei_soff ds 2
@ei_sptr ds 4
@ei_setcnt ds 2
@ei_setoff ds 2
@ei_setid ds 2
@ei_setpieces ds 2
@ei_setbonus ds 4
@ei_setmatch ds 2
@ei_exit
        MEND

;-----------------------------------------------------------
; _UnequipSlot - Unequip item from slot
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   A = unequipped item ID ($FFFF if empty)
;-----------------------------------------------------------
        MACRO
&lab    _UnequipSlot &mgr
&lab    sta @us_slot
        asl a
        tax
        lda &mgr+EQMGR_SLOTS,x
        sta @us_old
        cmp #$FFFF
        beq @us_done
        ; Check cursed
        ; (simplified: skip curse check)
        ; Clear slot
        lda #$FFFF
        sta &mgr+EQMGR_SLOTS,x
        ; Recalculate stats
        ; (call same routine as equip)
@us_done
        lda @us_old
        bra @us_exit
@us_slot ds 2
@us_old ds 2
@us_exit
        MEND

;-----------------------------------------------------------
; _EquipGetSlot - Get equipped item in slot
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   A = item ID ($FFFF if empty)
;-----------------------------------------------------------
        MACRO
&lab    _EquipGetSlot &mgr
&lab    asl a
        tax
        lda &mgr+EQMGR_SLOTS,x
        MEND

;-----------------------------------------------------------
; _EquipGetStats - Get total equipment stats
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Pointer to stats in &mgr+EQMGR_STATS
;   A = attack
;   X = defense
;-----------------------------------------------------------
        MACRO
&lab    _EquipGetStats &mgr
&lab    ldx &mgr+EQMGR_STATS+EQSTAT_DEF
        lda &mgr+EQMGR_STATS+EQSTAT_ATK
        MEND

;-----------------------------------------------------------
; _EquipGetStatValue - Get specific stat
;
; INPUT:
;   &mgr = manager structure
;   A = stat offset (EQSTAT_xxx)
;
; OUTPUT:
;   A = stat value
;-----------------------------------------------------------
        MACRO
&lab    _EquipGetStatValue &mgr
&lab    tax
        lda &mgr+EQMGR_STATS,x
        MEND

;-----------------------------------------------------------
; _EquipSetCallback - Set equipment change callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=slot, X=item ID)
;-----------------------------------------------------------
        MACRO
&lab    _EquipSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+EQMGR_CALLBACK
        lda #>&callback
        sta &mgr+EQMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _EquipIsSlotEmpty - Check if slot is empty
;
; INPUT:
;   &mgr = manager structure
;   A = slot index
;
; OUTPUT:
;   Z = set if empty
;-----------------------------------------------------------
        MACRO
&lab    _EquipIsSlotEmpty &mgr
&lab    asl a
        tax
        lda &mgr+EQMGR_SLOTS,x
        cmp #$FFFF
        MEND

;-----------------------------------------------------------
; _EquipClearAll - Unequip all items
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _EquipClearAll &mgr
&lab    ldx #0
@eca_loop
        lda #$FFFF
        sta &mgr+EQMGR_SLOTS,x
        inx
        inx
        cpx #16
        bcc @eca_loop
        ; Clear stats
        ldx #0
@eca_stat
        stz &mgr+EQMGR_STATS,x
        inx
        inx
        cpx #12
        bcc @eca_stat
        MEND



