;-----------------------------------------------------------
; loot.macros.asm - Loot Table System
; Part of the Rosetta Standard Library
;
; Provides random loot generation:
; - Weighted item tables
; - Rarity tiers
; - Drop rate modifiers
; - Guaranteed drops
;-----------------------------------------------------------

;-----------------------------------------------------------
; LOOT ENTRY STRUCTURE
;
;   +0: Item ID (word)
;   +2: Weight (word, relative probability)
;   +4: Min quantity (word)
;   +6: Max quantity (word)
;   +8: Rarity (word, tier)
;  +10: Flags (word)
;-----------------------------------------------------------

LOOT_ITEM       equ 0
LOOT_WEIGHT     equ 2
LOOT_MINQTY     equ 4
LOOT_MAXQTY     equ 6
LOOT_RARITY     equ 8
LOOT_FLAGS      equ 10
LOOT_SIZE       equ 12

; Rarity tiers
RARE_COMMON     equ 0
RARE_UNCOMMON   equ 1
RARE_RARE       equ 2
RARE_EPIC       equ 3
RARE_LEGENDARY  equ 4

; Loot flags
LOOTF_ACTIVE    equ $0001
LOOTF_GUARANT   equ $0002       ; Always drops
LOOTF_UNIQUE    equ $0004       ; Only drops once
LOOTF_DROPPED   equ $0008       ; Has been dropped (for unique)

;-----------------------------------------------------------
; LOOT TABLE STRUCTURE
;
;   +0: Entries pointer (long)
;   +4: Entry count (word)
;   +6: Total weight (word)
;   +8: Drop chance (word, 0-100)
;  +10: Min drops (word)
;  +12: Max drops (word)
;  +14: Luck modifier (word, 8.8 fixed, 1.0=$0100)
;  +16: RNG state (long)
;  +20: Flags (word)
;-----------------------------------------------------------

LTABLE_ENTRIES  equ 0
LTABLE_COUNT    equ 4
LTABLE_WEIGHT   equ 6
LTABLE_CHANCE   equ 8
LTABLE_MINDROPS equ 10
LTABLE_MAXDROPS equ 12
LTABLE_LUCK     equ 14
LTABLE_RNG      equ 16
LTABLE_FLAGS    equ 20
LTABLE_SIZE     equ 22

; Table flags
LTABLEF_ACTIVE  equ $0001

;-----------------------------------------------------------
; _LootTableInit - Initialize loot table
;
; INPUT:
;   &tbl = table structure
;   &entries = loot entry array
;   &count = number of entries
;-----------------------------------------------------------
        MACRO
&lab    _LootTableInit &tbl,&entries,&count
&lab    lda #<&entries
        sta &tbl+LTABLE_ENTRIES
        lda #>&entries
        sta &tbl+LTABLE_ENTRIES+2
        lda #&count
        sta &tbl+LTABLE_COUNT
        ; Calculate total weight
        stz @lti_total
        lda #&count
        sta @lti_cnt
        ldy #LOOT_FLAGS
@lti_wloop
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_ACTIVE
        beq @lti_wnext
        and #LOOTF_GUARANT
        bne @lti_wnext          ; Don't count guaranteed
        dey
        dey
        dey
        dey
        dey
        dey
        dey
        dey                     ; LOOT_WEIGHT
        lda [&tbl+LTABLE_ENTRIES],y
        clc
        adc @lti_total
        sta @lti_total
        tya
        clc
        adc #LOOT_FLAGS+2
        tay
        bra @lti_wdec
@lti_wnext
        tya
        clc
        adc #LOOT_SIZE-LOOT_FLAGS
        tay
@lti_wdec
        dec @lti_cnt
        bne @lti_wloop
        lda @lti_total
        sta &tbl+LTABLE_WEIGHT
        lda #100                ; 100% drop chance default
        sta &tbl+LTABLE_CHANCE
        lda #1
        sta &tbl+LTABLE_MINDROPS
        sta &tbl+LTABLE_MAXDROPS
        lda #$0100              ; 1.0x luck
        sta &tbl+LTABLE_LUCK
        ; Initialize RNG
        lda #$1234
        sta &tbl+LTABLE_RNG
        lda #$5678
        sta &tbl+LTABLE_RNG+2
        lda #LTABLEF_ACTIVE
        sta &tbl+LTABLE_FLAGS
        bra @lti_exit
@lti_total ds 2
@lti_cnt ds 2
@lti_exit
        MEND

;-----------------------------------------------------------
; _LootTableRoll - Roll for loot
;
; INPUT:
;   &tbl = table structure
;   &result = result array (item,qty pairs)
;   &maxresult = max result entries
;
; OUTPUT:
;   A = number of items dropped
;-----------------------------------------------------------
        MACRO
&lab    _LootTableRoll &tbl,&result,&maxresult
&lab    stz @ltr_count
        ; First, add guaranteed drops
        lda &tbl+LTABLE_COUNT
        sta @ltr_ecnt
        ldy #0
        ldx #0
@ltr_gloop
        sty @ltr_eoff
        stx @ltr_eidx
        ; Check guaranteed
        tya
        clc
        adc #LOOT_FLAGS
        tay
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_ACTIVE+LOOTF_GUARANT
        cmp #LOOTF_ACTIVE+LOOTF_GUARANT
        bne @ltr_gnext
        ; Check unique already dropped
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_UNIQUE+LOOTF_DROPPED
        cmp #LOOTF_UNIQUE+LOOTF_DROPPED
        beq @ltr_gnext
        ; Add to result
        lda @ltr_count
        cmp #&maxresult
        bcs @ltr_gnext
        ; Get item ID
        ldy @ltr_eoff
        lda [&tbl+LTABLE_ENTRIES],y
        sta @ltr_item
        ; Roll quantity
        tya
        clc
        adc #LOOT_MINQTY
        tay
        lda [&tbl+LTABLE_ENTRIES],y
        sta @ltr_min
        iny
        iny
        lda [&tbl+LTABLE_ENTRIES],y
        sta @ltr_max
        jsr @ltr_rollqty
        ; Store result
        lda @ltr_count
        asl a
        asl a
        tay
        lda @ltr_item
        sta &result,y
        iny
        iny
        lda @ltr_qty
        sta &result,y
        inc @ltr_count
        ; Mark dropped if unique
        ldy @ltr_eoff
        tya
        clc
        adc #LOOT_FLAGS
        tay
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_UNIQUE
        beq @ltr_gnext
        lda [&tbl+LTABLE_ENTRIES],y
        ora #LOOTF_DROPPED
        sta [&tbl+LTABLE_ENTRIES],y
@ltr_gnext
        ldy @ltr_eoff
        tya
        clc
        adc #LOOT_SIZE
        tay
        ldx @ltr_eidx
        inx
        dec @ltr_ecnt
        bne @ltr_gloop
        ; Roll for drop chance
        jsr @ltr_rand
        and #$007F              ; 0-127
        lsr a                   ; 0-63, scale to 0-100
        clc
        adc @ltr_rand16
        and #$007F
        ; Simplified: just use lower bits for 0-100
        lda @ltr_rand16
        and #$007F
        cmp &tbl+LTABLE_CHANCE
        bcs @ltr_done           ; Failed drop check
        ; Roll number of drops
        lda &tbl+LTABLE_MINDROPS
        sta @ltr_min
        lda &tbl+LTABLE_MAXDROPS
        sta @ltr_max
        jsr @ltr_rollqty
        lda @ltr_qty
        sta @ltr_drops
@ltr_droploop
        lda @ltr_drops
        beq @ltr_done
        lda @ltr_count
        cmp #&maxresult
        bcs @ltr_done
        ; Roll weighted item
        jsr @ltr_rand
        ; Scale to total weight
        lda @ltr_rand16
        sta @ltr_roll
        lda &tbl+LTABLE_WEIGHT
        beq @ltr_done
        ; Find item at this weight
        stz @ltr_accum
        lda &tbl+LTABLE_COUNT
        sta @ltr_ecnt
        ldy #0
@ltr_wfind
        sty @ltr_eoff
        ; Check active and not guaranteed
        tya
        clc
        adc #LOOT_FLAGS
        tay
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_ACTIVE
        beq @ltr_wnext
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_GUARANT
        bne @ltr_wnext
        ; Check unique
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_UNIQUE+LOOTF_DROPPED
        cmp #LOOTF_UNIQUE+LOOTF_DROPPED
        beq @ltr_wnext
        ; Add weight
        ldy @ltr_eoff
        iny
        iny
        lda [&tbl+LTABLE_ENTRIES],y
        clc
        adc @ltr_accum
        sta @ltr_accum
        ; Check if roll < accum (mod total)
        lda @ltr_roll
@ltr_modloop
        cmp &tbl+LTABLE_WEIGHT
        bcc @ltr_modok
        sec
        sbc &tbl+LTABLE_WEIGHT
        bra @ltr_modloop
@ltr_modok
        cmp @ltr_accum
        bcs @ltr_wnext
        ; Found item
        ldy @ltr_eoff
        lda [&tbl+LTABLE_ENTRIES],y
        sta @ltr_item
        ; Roll quantity
        tya
        clc
        adc #LOOT_MINQTY
        tay
        lda [&tbl+LTABLE_ENTRIES],y
        sta @ltr_min
        iny
        iny
        lda [&tbl+LTABLE_ENTRIES],y
        sta @ltr_max
        jsr @ltr_rollqty
        ; Store result
        lda @ltr_count
        asl a
        asl a
        tay
        lda @ltr_item
        sta &result,y
        iny
        iny
        lda @ltr_qty
        sta &result,y
        inc @ltr_count
        ; Mark if unique
        ldy @ltr_eoff
        tya
        clc
        adc #LOOT_FLAGS
        tay
        lda [&tbl+LTABLE_ENTRIES],y
        and #LOOTF_UNIQUE
        beq @ltr_nextdrop
        lda [&tbl+LTABLE_ENTRIES],y
        ora #LOOTF_DROPPED
        sta [&tbl+LTABLE_ENTRIES],y
        bra @ltr_nextdrop
@ltr_wnext
        ldy @ltr_eoff
        tya
        clc
        adc #LOOT_SIZE
        tay
        dec @ltr_ecnt
        bne @ltr_wfind
@ltr_nextdrop
        dec @ltr_drops
        bra @ltr_droploop
@ltr_done
        lda @ltr_count
        bra @ltr_exit
        ; Roll quantity between min and max
@ltr_rollqty
        lda @ltr_max
        sec
        sbc @ltr_min
        beq @ltr_qmin
        inc a
        sta @ltr_range
        jsr @ltr_rand
        ; Mod range (simplified)
@ltr_qmod
        cmp @ltr_range
        bcc @ltr_qadd
        sec
        sbc @ltr_range
        bra @ltr_qmod
@ltr_qadd
        clc
        adc @ltr_min
        sta @ltr_qty
        rts
@ltr_qmin
        lda @ltr_min
        sta @ltr_qty
        rts
        ; XORshift RNG
@ltr_rand
        lda &tbl+LTABLE_RNG
        asl a
        eor &tbl+LTABLE_RNG
        sta @ltr_t
        lda &tbl+LTABLE_RNG+2
        sta &tbl+LTABLE_RNG
        lda @ltr_t
        lsr a
        eor @ltr_t
        eor &tbl+LTABLE_RNG+2
        sta &tbl+LTABLE_RNG+2
        sta @ltr_rand16
        lda @ltr_rand16
        rts
@ltr_exit
        bra @ltr_end
@ltr_count ds 2
@ltr_ecnt ds 2
@ltr_eoff ds 2
@ltr_eidx ds 2
@ltr_item ds 2
@ltr_min ds 2
@ltr_max ds 2
@ltr_qty ds 2
@ltr_drops ds 2
@ltr_roll ds 2
@ltr_accum ds 2
@ltr_range ds 2
@ltr_t  ds 2
@ltr_rand16 ds 2
@ltr_end
        MEND

;-----------------------------------------------------------
; _LootTableSetChance - Set drop chance
;
; INPUT:
;   &tbl = table structure
;   A = drop chance (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _LootTableSetChance &tbl
&lab    sta &tbl+LTABLE_CHANCE
        MEND

;-----------------------------------------------------------
; _LootTableSetDrops - Set drop count range
;
; INPUT:
;   &tbl = table structure
;   A = min drops
;   X = max drops
;-----------------------------------------------------------
        MACRO
&lab    _LootTableSetDrops &tbl
&lab    sta &tbl+LTABLE_MINDROPS
        stx &tbl+LTABLE_MAXDROPS
        MEND

;-----------------------------------------------------------
; _LootTableSetLuck - Set luck modifier
;
; INPUT:
;   &tbl = table structure
;   A = luck (8.8 fixed, $0100 = 1.0x)
;-----------------------------------------------------------
        MACRO
&lab    _LootTableSetLuck &tbl
&lab    sta &tbl+LTABLE_LUCK
        MEND

;-----------------------------------------------------------
; _LootTableSeed - Set RNG seed
;
; INPUT:
;   &tbl = table structure
;   A = seed low
;   X = seed high
;-----------------------------------------------------------
        MACRO
&lab    _LootTableSeed &tbl
&lab    sta &tbl+LTABLE_RNG
        stx &tbl+LTABLE_RNG+2
        MEND

;-----------------------------------------------------------
; _LootTableReset - Reset unique drops
;
; INPUT:
;   &tbl = table structure
;-----------------------------------------------------------
        MACRO
&lab    _LootTableReset &tbl
&lab    lda &tbl+LTABLE_COUNT
        sta @ltrst_cnt
        ldy #LOOT_FLAGS
@ltrst_loop
        lda [&tbl+LTABLE_ENTRIES],y
        and #$FFFF-LOOTF_DROPPED
        sta [&tbl+LTABLE_ENTRIES],y
        tya
        clc
        adc #LOOT_SIZE
        tay
        dec @ltrst_cnt
        bne @ltrst_loop
        bra @ltrst_exit
@ltrst_cnt ds 2
@ltrst_exit
        MEND




