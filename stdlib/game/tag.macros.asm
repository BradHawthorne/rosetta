;-----------------------------------------------------------
; tag.macros.asm - Object Tag System
; Part of the Rosetta Standard Library
;
; Provides entity tagging for filtering:
; - Bitmask-based tags
; - Tag queries (any, all, none)
; - Entity iteration by tag
; - Component-like grouping
;-----------------------------------------------------------

;-----------------------------------------------------------
; TAGGED OBJECT STRUCTURE
;
;   +0: Tags (word, bitmask)
;   +2: Entity ID (word)
;   +4: Data pointer (long)
;-----------------------------------------------------------

TAGOBJ_TAGS     equ 0
TAGOBJ_ENTITY   equ 2
TAGOBJ_DATA     equ 4
TAGOBJ_SIZE     equ 8

;-----------------------------------------------------------
; Common tag bits
;-----------------------------------------------------------

TAG_PLAYER      equ $0001
TAG_ENEMY       equ $0002
TAG_PROJECTILE  equ $0004
TAG_PICKUP      equ $0008
TAG_SOLID       equ $0010
TAG_TRIGGER     equ $0020
TAG_NPC         equ $0040
TAG_HAZARD      equ $0080
TAG_FRIENDLY    equ $0100
TAG_HOSTILE     equ $0200
TAG_INTERACTABLE equ $0400
TAG_DAMAGEABLE  equ $0800
TAG_USER1       equ $1000
TAG_USER2       equ $2000
TAG_USER3       equ $4000
TAG_USER4       equ $8000

;-----------------------------------------------------------
; TAG REGISTRY STRUCTURE
;
;   +0: Objects array (long)
;   +4: Max objects (word)
;   +6: Object count (word)
;   +8: Flags (word)
;-----------------------------------------------------------

TAGREG_OBJECTS  equ 0
TAGREG_MAX      equ 4
TAGREG_COUNT    equ 6
TAGREG_FLAGS    equ 8
TAGREG_SIZE     equ 10

TAGREGF_ACTIVE  equ $0001

;-----------------------------------------------------------
; _TagRegInit - Initialize tag registry
;
; INPUT:
;   &reg = registry structure
;   &objects = object array
;   &max = max objects
;-----------------------------------------------------------
        MACRO
&lab    _TagRegInit &reg,&objects,&max
&lab    lda #<&objects
        sta &reg+TAGREG_OBJECTS
        lda #>&objects
        sta &reg+TAGREG_OBJECTS+2
        lda #&max
        sta &reg+TAGREG_MAX
        stz &reg+TAGREG_COUNT
        lda #TAGREGF_ACTIVE
        sta &reg+TAGREG_FLAGS
        ; Clear all
        lda #&max
        sta @tri_cnt
        ldy #0
@tri_loop
        lda #0
        sta [&reg+TAGREG_OBJECTS],y
        tya
        clc
        adc #TAGOBJ_SIZE
        tay
        dec @tri_cnt
        bne @tri_loop
        bra @tri_exit
@tri_cnt ds 2
@tri_exit
        MEND

;-----------------------------------------------------------
; _TagRegister - Register object with tags
;
; INPUT:
;   &reg = registry structure
;   A = entity ID
;   X = tags bitmask
;   Y = data pointer low
;
; OUTPUT:
;   A = object index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _TagRegister &reg
&lab    sta @tr_ent
        stx @tr_tags
        sty @tr_dlo
        ; Find free slot
        lda &reg+TAGREG_MAX
        sta @tr_cnt
        ldy #TAGOBJ_TAGS
        stz @tr_idx
@tr_find
        lda [&reg+TAGREG_OBJECTS],y
        beq @tr_found
        tya
        clc
        adc #TAGOBJ_SIZE
        tay
        inc @tr_idx
        dec @tr_cnt
        bne @tr_find
        lda #$FFFF
        bra @tr_done
@tr_found
        ; Calculate offset
        lda @tr_idx
        asl a
        asl a
        asl a
        tay
        ; Set object
        lda @tr_tags
        sta [&reg+TAGREG_OBJECTS],y
        iny
        iny
        lda @tr_ent
        sta [&reg+TAGREG_OBJECTS],y
        iny
        iny
        lda @tr_dlo
        sta [&reg+TAGREG_OBJECTS],y
        iny
        iny
        lda #0                  ; Data high
        sta [&reg+TAGREG_OBJECTS],y
        inc &reg+TAGREG_COUNT
        lda @tr_idx
@tr_done
        bra @tr_exit
@tr_ent ds 2
@tr_tags ds 2
@tr_dlo ds 2
@tr_cnt ds 2
@tr_idx ds 2
@tr_exit
        MEND

;-----------------------------------------------------------
; _TagUnregister - Unregister object
;
; INPUT:
;   &reg = registry structure
;   A = object index
;-----------------------------------------------------------
        MACRO
&lab    _TagUnregister &reg
&lab    asl a
        asl a
        asl a
        tay
        lda #0
        sta [&reg+TAGREG_OBJECTS],y
        dec &reg+TAGREG_COUNT
        MEND

;-----------------------------------------------------------
; _TagSetTags - Set object tags
;
; INPUT:
;   &reg = registry structure
;   A = object index
;   X = new tags
;-----------------------------------------------------------
        MACRO
&lab    _TagSetTags &reg
&lab    stx @tst_tags
        asl a
        asl a
        asl a
        tay
        lda @tst_tags
        sta [&reg+TAGREG_OBJECTS],y
        bra @tst_exit
@tst_tags ds 2
@tst_exit
        MEND

;-----------------------------------------------------------
; _TagAddTags - Add tags to object
;
; INPUT:
;   &reg = registry structure
;   A = object index
;   X = tags to add
;-----------------------------------------------------------
        MACRO
&lab    _TagAddTags &reg
&lab    stx @tat_tags
        asl a
        asl a
        asl a
        tay
        lda [&reg+TAGREG_OBJECTS],y
        ora @tat_tags
        sta [&reg+TAGREG_OBJECTS],y
        bra @tat_exit
@tat_tags ds 2
@tat_exit
        MEND

;-----------------------------------------------------------
; _TagRemoveTags - Remove tags from object
;
; INPUT:
;   &reg = registry structure
;   A = object index
;   X = tags to remove
;-----------------------------------------------------------
        MACRO
&lab    _TagRemoveTags &reg
&lab    stx @trt_tags
        asl a
        asl a
        asl a
        tay
        lda @trt_tags
        eor #$FFFF
        and [&reg+TAGREG_OBJECTS],y
        sta [&reg+TAGREG_OBJECTS],y
        bra @trt_exit
@trt_tags ds 2
@trt_exit
        MEND

;-----------------------------------------------------------
; _TagHasAny - Check if object has any of tags
;
; INPUT:
;   &reg = registry structure
;   A = object index
;   X = tags to check
;
; OUTPUT:
;   C = set if any match
;-----------------------------------------------------------
        MACRO
&lab    _TagHasAny &reg
&lab    stx @tha_tags
        asl a
        asl a
        asl a
        tay
        lda [&reg+TAGREG_OBJECTS],y
        and @tha_tags
        beq @tha_no
        sec
        bra @tha_done
@tha_no clc
@tha_done
        bra @tha_exit
@tha_tags ds 2
@tha_exit
        MEND

;-----------------------------------------------------------
; _TagHasAll - Check if object has all tags
;
; INPUT:
;   &reg = registry structure
;   A = object index
;   X = required tags
;
; OUTPUT:
;   C = set if all match
;-----------------------------------------------------------
        MACRO
&lab    _TagHasAll &reg
&lab    stx @thal_tags
        asl a
        asl a
        asl a
        tay
        lda [&reg+TAGREG_OBJECTS],y
        and @thal_tags
        cmp @thal_tags
        bne @thal_no
        sec
        bra @thal_done
@thal_no clc
@thal_done
        bra @thal_exit
@thal_tags ds 2
@thal_exit
        MEND

;-----------------------------------------------------------
; _TagFindAny - Find first object with any of tags
;
; INPUT:
;   &reg = registry structure
;   A = tags to match
;
; OUTPUT:
;   A = object index ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _TagFindAny &reg
&lab    sta @tfa_tags
        lda &reg+TAGREG_COUNT
        beq @tfa_none
        lda &reg+TAGREG_MAX
        sta @tfa_cnt
        ldy #0
        stz @tfa_idx
@tfa_loop
        lda [&reg+TAGREG_OBJECTS],y
        beq @tfa_next           ; Empty slot
        and @tfa_tags
        beq @tfa_next
        ; Found
        lda @tfa_idx
        bra @tfa_done
@tfa_next
        tya
        clc
        adc #TAGOBJ_SIZE
        tay
        inc @tfa_idx
        dec @tfa_cnt
        bne @tfa_loop
@tfa_none
        lda #$FFFF
@tfa_done
        bra @tfa_exit
@tfa_tags ds 2
@tfa_cnt ds 2
@tfa_idx ds 2
@tfa_exit
        MEND

;-----------------------------------------------------------
; _TagForEachAny - Iterate objects with any of tags
;
; INPUT:
;   &reg = registry structure
;   A = tags to match
;   &callback = callback (A=index, X=entity, returns C=clear to stop)
;-----------------------------------------------------------
        MACRO
&lab    _TagForEachAny &reg,&callback
&lab    sta @tfea_tags
        lda &reg+TAGREG_COUNT
        beq @tfea_done
        lda &reg+TAGREG_MAX
        sta @tfea_cnt
        ldy #0
        stz @tfea_idx
@tfea_loop
        sty @tfea_off
        lda [&reg+TAGREG_OBJECTS],y
        beq @tfea_next
        and @tfea_tags
        beq @tfea_next
        ; Get entity ID
        ldy @tfea_off
        iny
        iny
        lda [&reg+TAGREG_OBJECTS],y
        tax
        lda @tfea_idx
        jsr &callback
        bcc @tfea_done
@tfea_next
        ldy @tfea_off
        tya
        clc
        adc #TAGOBJ_SIZE
        tay
        inc @tfea_idx
        dec @tfea_cnt
        bne @tfea_loop
@tfea_done
        bra @tfea_exit
@tfea_tags ds 2
@tfea_cnt ds 2
@tfea_idx ds 2
@tfea_off ds 2
@tfea_exit
        MEND

;-----------------------------------------------------------
; _TagGetEntity - Get entity ID for object
;
; INPUT:
;   &reg = registry structure
;   A = object index
;
; OUTPUT:
;   A = entity ID
;-----------------------------------------------------------
        MACRO
&lab    _TagGetEntity &reg
&lab    asl a
        asl a
        asl a
        clc
        adc #TAGOBJ_ENTITY
        tay
        lda [&reg+TAGREG_OBJECTS],y
        MEND

;-----------------------------------------------------------
; _TagFindByEntity - Find object by entity ID
;
; INPUT:
;   &reg = registry structure
;   A = entity ID
;
; OUTPUT:
;   A = object index ($FFFF if not found)
;-----------------------------------------------------------
        MACRO
&lab    _TagFindByEntity &reg
&lab    sta @tfbe_ent
        lda &reg+TAGREG_COUNT
        beq @tfbe_none
        lda &reg+TAGREG_MAX
        sta @tfbe_cnt
        ldy #TAGOBJ_ENTITY
        stz @tfbe_idx
@tfbe_loop
        sty @tfbe_off
        ; Check slot active
        dey
        dey
        lda [&reg+TAGREG_OBJECTS],y
        beq @tfbe_next
        ; Check entity
        ldy @tfbe_off
        lda [&reg+TAGREG_OBJECTS],y
        cmp @tfbe_ent
        beq @tfbe_found
@tfbe_next
        ldy @tfbe_off
        tya
        clc
        adc #TAGOBJ_SIZE
        tay
        inc @tfbe_idx
        dec @tfbe_cnt
        bne @tfbe_loop
@tfbe_none
        lda #$FFFF
        bra @tfbe_done
@tfbe_found
        lda @tfbe_idx
@tfbe_done
        bra @tfbe_exit
@tfbe_ent ds 2
@tfbe_cnt ds 2
@tfbe_idx ds 2
@tfbe_off ds 2
@tfbe_exit
        MEND

;-----------------------------------------------------------
; _TagClear - Clear all objects
;
; INPUT:
;   &reg = registry structure
;-----------------------------------------------------------
        MACRO
&lab    _TagClear &reg
&lab    stz &reg+TAGREG_COUNT
        lda &reg+TAGREG_MAX
        sta @tc_cnt
        ldy #0
@tc_loop
        lda #0
        sta [&reg+TAGREG_OBJECTS],y
        tya
        clc
        adc #TAGOBJ_SIZE
        tay
        dec @tc_cnt
        bne @tc_loop
        bra @tc_exit
@tc_cnt ds 2
@tc_exit
        MEND




