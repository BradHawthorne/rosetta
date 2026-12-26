;-----------------------------------------------------------
; inventory.macros.asm - Inventory System
; Part of the Rosetta Standard Library
;
; Provides inventory management for RPGs/adventure games:
; - Fixed-size inventory slots
; - Item stacking
; - Item types and quantities
; - Equipment slots
;-----------------------------------------------------------

;-----------------------------------------------------------
; ITEM DEFINITION STRUCTURE
;
;   +0: Item ID (word)
;   +2: Item type (word)
;   +4: Max stack (word)
;   +6: Flags (word)
;   +8: Value (word)
;  +10: Name pointer (long)
;-----------------------------------------------------------

ITEM_ID         equ 0
ITEM_TYPE       equ 2
ITEM_MAXSTACK   equ 4
ITEM_FLAGS      equ 6
ITEM_VALUE      equ 8
ITEM_NAME       equ 10
ITEM_DEF_SIZE   equ 14

; Item types
ITEMTYPE_NONE   equ 0
ITEMTYPE_WEAPON equ 1
ITEMTYPE_ARMOR  equ 2
ITEMTYPE_CONSUME equ 3          ; Consumable (potion, food)
ITEMTYPE_KEY    equ 4           ; Key item
ITEMTYPE_MISC   equ 5

; Item flags
ITEMF_STACKABLE equ $0001
ITEMF_USEABLE   equ $0002
ITEMF_EQUIP     equ $0004
ITEMF_QUEST     equ $0008       ; Can't drop/sell
ITEMF_UNIQUE    equ $0010       ; Only one allowed

;-----------------------------------------------------------
; INVENTORY SLOT STRUCTURE
;
;   +0: Item ID (0 = empty)
;   +2: Quantity
;-----------------------------------------------------------

SLOT_ITEMID     equ 0
SLOT_QTY        equ 2
SLOT_SIZE       equ 4

;-----------------------------------------------------------
; INVENTORY STRUCTURE
;
;   +0: Number of slots
;   +2: Item definition table pointer (long)
;   +6: Slot data pointer (long)
;  +10: Gold/currency
;  +12: Flags
;-----------------------------------------------------------

INV_SLOTS       equ 0
INV_ITEMTABLE   equ 2
INV_SLOTDATA    equ 6
INV_GOLD        equ 10
INV_FLAGS       equ 12
INV_SIZE        equ 14

;-----------------------------------------------------------
; EQUIPMENT SLOTS
;-----------------------------------------------------------

EQUIP_WEAPON    equ 0
EQUIP_ARMOR     equ 1
EQUIP_HELMET    equ 2
EQUIP_ACCESSORY equ 3
EQUIP_COUNT     equ 4

;-----------------------------------------------------------
; _InventoryInit - Initialize inventory
;
; INPUT:
;   &inv = inventory structure
;   &itemtable = item definition table
;   &slots = slot data array
;   &numslots = number of inventory slots
;-----------------------------------------------------------
        MACRO
&lab    _InventoryInit &inv,&itemtable,&slots,&numslots
&lab    lda #&numslots
        sta &inv+INV_SLOTS
        lda #<&itemtable
        sta &inv+INV_ITEMTABLE
        lda #>&itemtable
        sta &inv+INV_ITEMTABLE+2
        lda #<&slots
        sta &inv+INV_SLOTDATA
        lda #>&slots
        sta &inv+INV_SLOTDATA+2
        stz &inv+INV_GOLD
        stz &inv+INV_FLAGS
        ; Clear all slots
        ldx #0
@ii_lp  cpx &inv+INV_SLOTS
        bcs @ii_done
        txa
        asl a
        asl a                   ; *4 = SLOT_SIZE
        tay
        lda #0
        sta [&inv+INV_SLOTDATA],y
        iny
        iny
        sta [&inv+INV_SLOTDATA],y
        inx
        bra @ii_lp
@ii_done
        MEND

;-----------------------------------------------------------
; _InventoryAdd - Add item to inventory
;
; INPUT:
;   &inv = inventory structure
;   A = item ID
;   X = quantity
;
; OUTPUT:
;   A = quantity actually added (may be less if full)
;   Z = clear if any added
;-----------------------------------------------------------
        MACRO
&lab    _InventoryAdd &inv
&lab    sta @ia_id
        stx @ia_qty
        stx @ia_added
        ; First try to stack with existing
        stz @ia_slot
@ia_stack
        ldx @ia_slot
        cpx &inv+INV_SLOTS
        bcs @ia_newslot
        ; Get slot
        txa
        asl a
        asl a
        tay
        lda [&inv+INV_SLOTDATA],y
        cmp @ia_id
        bne @ia_nexts
        ; Found matching item - check if can stack
        iny
        iny
        lda [&inv+INV_SLOTDATA],y
        sta @ia_curqty
        ; Look up max stack
        ; (simplified - assume 99 max for now)
        lda @ia_curqty
        clc
        adc @ia_qty
        cmp #99
        bcc @ia_dostack
        ; Would overflow - add what we can
        lda #99
        sec
        sbc @ia_curqty
        sta @ia_qty
        lda #99
@ia_dostack
        sta [&inv+INV_SLOTDATA],y
        lda @ia_added
        bra @ia_done
@ia_nexts
        inc @ia_slot
        bra @ia_stack
@ia_newslot
        ; Find empty slot
        stz @ia_slot
@ia_empty
        ldx @ia_slot
        cpx &inv+INV_SLOTS
        bcs @ia_full
        txa
        asl a
        asl a
        tay
        lda [&inv+INV_SLOTDATA],y
        beq @ia_found           ; Empty slot
        inc @ia_slot
        bra @ia_empty
@ia_found
        ; Put item in slot
        lda @ia_id
        sta [&inv+INV_SLOTDATA],y
        iny
        iny
        lda @ia_qty
        sta [&inv+INV_SLOTDATA],y
        lda @ia_added
        bra @ia_done
@ia_full
        lda #0                  ; Nothing added
@ia_done
        bra @ia_exit
@ia_id  ds 2
@ia_qty ds 2
@ia_added ds 2
@ia_slot ds 2
@ia_curqty ds 2
@ia_exit
        MEND

;-----------------------------------------------------------
; _InventoryRemove - Remove item from inventory
;
; INPUT:
;   &inv = inventory structure
;   A = item ID
;   X = quantity to remove
;
; OUTPUT:
;   A = quantity actually removed
;-----------------------------------------------------------
        MACRO
&lab    _InventoryRemove &inv
&lab    sta @ir_id
        stx @ir_qty
        stz @ir_removed
        ; Find item
        stz @ir_slot
@ir_find
        ldx @ir_slot
        cpx &inv+INV_SLOTS
        bcs @ir_done
        txa
        asl a
        asl a
        tay
        lda [&inv+INV_SLOTDATA],y
        cmp @ir_id
        bne @ir_next
        ; Found - remove quantity
        iny
        iny
        lda [&inv+INV_SLOTDATA],y
        cmp @ir_qty
        bcc @ir_removeall
        ; Have enough
        sec
        sbc @ir_qty
        sta [&inv+INV_SLOTDATA],y
        beq @ir_clear           ; Slot now empty
        lda @ir_qty
        sta @ir_removed
        bra @ir_done
@ir_removeall
        ; Remove all in this slot
        sta @ir_removed
        stz @ir_qty             ; No more to remove
@ir_clear
        ; Clear slot
        dey
        dey
        lda #0
        sta [&inv+INV_SLOTDATA],y
        iny
        iny
        sta [&inv+INV_SLOTDATA],y
        ; Continue if more to remove
        lda @ir_qty
        beq @ir_done
@ir_next
        inc @ir_slot
        bra @ir_find
@ir_done
        lda @ir_removed
        bra @ir_exit
@ir_id  ds 2
@ir_qty ds 2
@ir_removed ds 2
@ir_slot ds 2
@ir_exit
        MEND

;-----------------------------------------------------------
; _InventoryHas - Check if inventory has item
;
; INPUT:
;   &inv = inventory structure
;   A = item ID
;
; OUTPUT:
;   A = quantity owned (0 if none)
;-----------------------------------------------------------
        MACRO
&lab    _InventoryHas &inv
&lab    sta @ih_id
        stz @ih_total
        stz @ih_slot
@ih_lp  ldx @ih_slot
        cpx &inv+INV_SLOTS
        bcs @ih_done
        txa
        asl a
        asl a
        tay
        lda [&inv+INV_SLOTDATA],y
        cmp @ih_id
        bne @ih_next
        ; Found - add quantity
        iny
        iny
        lda [&inv+INV_SLOTDATA],y
        clc
        adc @ih_total
        sta @ih_total
@ih_next
        inc @ih_slot
        bra @ih_lp
@ih_done
        lda @ih_total
        bra @ih_exit
@ih_id  ds 2
@ih_total ds 2
@ih_slot ds 2
@ih_exit
        MEND

;-----------------------------------------------------------
; _InventoryGetSlot - Get item in specific slot
;
; INPUT:
;   &inv = inventory structure
;   A = slot number
;
; OUTPUT:
;   A = item ID (0 if empty)
;   X = quantity
;-----------------------------------------------------------
        MACRO
&lab    _InventoryGetSlot &inv
&lab    asl a
        asl a
        tay
        lda [&inv+INV_SLOTDATA],y
        sta @igs_id
        iny
        iny
        lda [&inv+INV_SLOTDATA],y
        tax
        lda @igs_id
        bra @igs_exit
@igs_id ds 2
@igs_exit
        MEND

;-----------------------------------------------------------
; _InventorySwapSlots - Swap two inventory slots
;
; INPUT:
;   &inv = inventory structure
;   A = slot 1
;   X = slot 2
;-----------------------------------------------------------
        MACRO
&lab    _InventorySwapSlots &inv
&lab    ; Get slot 1 offset
        asl a
        asl a
        sta @iss_off1
        ; Get slot 2 offset
        txa
        asl a
        asl a
        sta @iss_off2
        ; Read slot 1
        ldy @iss_off1
        lda [&inv+INV_SLOTDATA],y
        sta @iss_id1
        iny
        iny
        lda [&inv+INV_SLOTDATA],y
        sta @iss_qty1
        ; Read slot 2
        ldy @iss_off2
        lda [&inv+INV_SLOTDATA],y
        sta @iss_id2
        iny
        iny
        lda [&inv+INV_SLOTDATA],y
        sta @iss_qty2
        ; Write slot 1 <- slot 2
        ldy @iss_off1
        lda @iss_id2
        sta [&inv+INV_SLOTDATA],y
        iny
        iny
        lda @iss_qty2
        sta [&inv+INV_SLOTDATA],y
        ; Write slot 2 <- slot 1
        ldy @iss_off2
        lda @iss_id1
        sta [&inv+INV_SLOTDATA],y
        iny
        iny
        lda @iss_qty1
        sta [&inv+INV_SLOTDATA],y
        bra @iss_exit
@iss_off1 ds 2
@iss_off2 ds 2
@iss_id1 ds 2
@iss_qty1 ds 2
@iss_id2 ds 2
@iss_qty2 ds 2
@iss_exit
        MEND

;-----------------------------------------------------------
; _InventoryAddGold - Add gold/currency
;
; INPUT:
;   &inv = inventory structure
;   A = amount to add
;-----------------------------------------------------------
        MACRO
&lab    _InventoryAddGold &inv
&lab    clc
        adc &inv+INV_GOLD
        sta &inv+INV_GOLD
        MEND

;-----------------------------------------------------------
; _InventoryRemoveGold - Remove gold/currency
;
; INPUT:
;   &inv = inventory structure
;   A = amount to remove
;
; OUTPUT:
;   C = clear if successful, set if not enough
;-----------------------------------------------------------
        MACRO
&lab    _InventoryRemoveGold &inv
&lab    sta @irg_amt
        lda &inv+INV_GOLD
        cmp @irg_amt
        bcc @irg_fail
        sec
        sbc @irg_amt
        sta &inv+INV_GOLD
        clc
        bra @irg_done
@irg_fail
        sec
@irg_done
        bra @irg_exit
@irg_amt ds 2
@irg_exit
        MEND

;-----------------------------------------------------------
; _InventoryGetGold - Get gold amount
;
; INPUT:
;   &inv = inventory structure
;
; OUTPUT:
;   A = gold amount
;-----------------------------------------------------------
        MACRO
&lab    _InventoryGetGold &inv
&lab    lda &inv+INV_GOLD
        MEND

;-----------------------------------------------------------
; _InventoryIsFull - Check if inventory is full
;
; INPUT:
;   &inv = inventory structure
;
; OUTPUT:
;   Z = clear if full
;-----------------------------------------------------------
        MACRO
&lab    _InventoryIsFull &inv
&lab    stz @iif_slot
@iif_lp ldx @iif_slot
        cpx &inv+INV_SLOTS
        bcs @iif_full
        txa
        asl a
        asl a
        tay
        lda [&inv+INV_SLOTDATA],y
        beq @iif_notfull        ; Found empty slot
        inc @iif_slot
        bra @iif_lp
@iif_full
        lda #1                  ; Full
        bra @iif_done
@iif_notfull
        lda #0                  ; Not full
@iif_done
        bra @iif_exit
@iif_slot ds 2
@iif_exit
        MEND


