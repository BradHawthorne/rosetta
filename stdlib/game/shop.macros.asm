;-----------------------------------------------------------
; shop.macros.asm - Shop/Store System
; Part of the Rosetta Standard Library
;
; Provides buy/sell functionality:
; - Item pricing
; - Currency management
; - Stock tracking
; - Transaction history
;-----------------------------------------------------------

;-----------------------------------------------------------
; SHOP ITEM STRUCTURE
;
;   +0: Item ID (word)
;   +2: Base price (word)
;   +4: Stock count (word, $FFFF=unlimited)
;   +6: Max stock (word)
;   +8: Flags (word)
;-----------------------------------------------------------

SHOPI_ID        equ 0
SHOPI_PRICE     equ 2
SHOPI_STOCK     equ 4
SHOPI_MAXSTOCK  equ 6
SHOPI_FLAGS     equ 8
SHOPI_SIZE      equ 10

; Shop item flags
SHOPIF_AVAILABLE equ $0001      ; Available for purchase
SHOPIF_SELLBACK  equ $0002      ; Shop will buy this
SHOPIF_SPECIAL   equ $0004      ; Special/limited
SHOPIF_NEW       equ $0008      ; New item indicator

;-----------------------------------------------------------
; SHOP STRUCTURE
;
;   +0: Item array pointer (long)
;   +4: Item count (word)
;   +6: Buy multiplier (word, 8.8 fixed, 1.0 = $100)
;   +8: Sell multiplier (word, 8.8 fixed, 0.5 = $80)
;  +10: Player gold pointer (long)
;  +14: Restock timer (word)
;  +16: Restock interval (word, frames)
;  +18: Transaction callback (long)
;-----------------------------------------------------------

SHOP_ITEMS      equ 0
SHOP_COUNT      equ 4
SHOP_BUYMULT    equ 6
SHOP_SELLMULT   equ 8
SHOP_GOLDPTR    equ 10
SHOP_RESTOCKT   equ 14
SHOP_RESTOCKI   equ 16
SHOP_TXCB       equ 18
SHOP_SIZE       equ 22

; Transaction types for callback
TX_BUY          equ 0
TX_SELL         equ 1

;-----------------------------------------------------------
; _ShopInit - Initialize shop
;
; INPUT:
;   &shop = shop structure
;   &items = item array
;   &count = number of items
;   &goldptr = pointer to player gold
;-----------------------------------------------------------
        MACRO
&lab    _ShopInit &shop,&items,&count,&goldptr
&lab    lda #<&items
        sta &shop+SHOP_ITEMS
        lda #>&items
        sta &shop+SHOP_ITEMS+2
        lda #&count
        sta &shop+SHOP_COUNT
        lda #$0100              ; Buy at 100%
        sta &shop+SHOP_BUYMULT
        lda #$0080              ; Sell at 50%
        sta &shop+SHOP_SELLMULT
        lda #<&goldptr
        sta &shop+SHOP_GOLDPTR
        lda #>&goldptr
        sta &shop+SHOP_GOLDPTR+2
        stz &shop+SHOP_RESTOCKT
        stz &shop+SHOP_RESTOCKI
        stz &shop+SHOP_TXCB
        stz &shop+SHOP_TXCB+2
        MEND

;-----------------------------------------------------------
; _ShopSetMultipliers - Set buy/sell price multipliers
;
; INPUT:
;   &shop = shop structure
;   A = buy multiplier (8.8, $100 = 100%)
;   X = sell multiplier (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _ShopSetMultipliers &shop
&lab    sta &shop+SHOP_BUYMULT
        stx &shop+SHOP_SELLMULT
        MEND

;-----------------------------------------------------------
; _ShopGetBuyPrice - Get adjusted buy price
;
; INPUT:
;   &shop = shop structure
;   A = item index
;
; OUTPUT:
;   A = price
;-----------------------------------------------------------
        MACRO
&lab    _ShopGetBuyPrice &shop
&lab    ; Calculate offset
        sta @sgbp_idx
        asl a                   ; *2
        sta @sgbp_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @sgbp_off           ; *10 = SHOPI_SIZE
        adc #SHOPI_PRICE
        tay
        ; Get base price
        lda [&shop+SHOP_ITEMS],y
        sta @sgbp_base
        ; Multiply by buy multiplier
        ; price * mult / 256
        lda &shop+SHOP_BUYMULT
        sta @sgbp_m
        lda #0
        ldx #8
@sgbp_mul
        lsr @sgbp_m
        bcc @sgbp_noadd
        clc
        adc @sgbp_base
@sgbp_noadd
        asl @sgbp_base
        dex
        bne @sgbp_mul
        ; A now has price * mult, high byte is result
        xba
        and #$00FF
        bra @sgbp_exit
@sgbp_idx ds 2
@sgbp_off ds 2
@sgbp_base ds 2
@sgbp_m ds 2
@sgbp_exit
        MEND

;-----------------------------------------------------------
; _ShopGetSellPrice - Get adjusted sell price
;
; INPUT:
;   &shop = shop structure
;   A = item index
;
; OUTPUT:
;   A = price
;-----------------------------------------------------------
        MACRO
&lab    _ShopGetSellPrice &shop
&lab    ; Calculate offset
        sta @sgsp_idx
        asl a
        sta @sgsp_off
        asl a
        asl a
        clc
        adc @sgsp_off
        adc #SHOPI_PRICE
        tay
        ; Get base price
        lda [&shop+SHOP_ITEMS],y
        sta @sgsp_base
        ; Multiply by sell multiplier
        lda &shop+SHOP_SELLMULT
        sta @sgsp_m
        lda #0
        ldx #8
@sgsp_mul
        lsr @sgsp_m
        bcc @sgsp_noadd
        clc
        adc @sgsp_base
@sgsp_noadd
        asl @sgsp_base
        dex
        bne @sgsp_mul
        xba
        and #$00FF
        bra @sgsp_exit
@sgsp_idx ds 2
@sgsp_off ds 2
@sgsp_base ds 2
@sgsp_m ds 2
@sgsp_exit
        MEND

;-----------------------------------------------------------
; _ShopCanBuy - Check if player can buy item
;
; INPUT:
;   &shop = shop structure
;   A = item index
;
; OUTPUT:
;   Z = set if can buy
;   A = reason (0=ok, 1=not enough gold, 2=out of stock, 3=unavailable)
;-----------------------------------------------------------
        MACRO
&lab    _ShopCanBuy &shop
&lab    sta @scb_idx
        ; Check if available
        asl a
        sta @scb_off
        asl a
        asl a
        clc
        adc @scb_off
        adc #SHOPI_FLAGS
        tay
        lda [&shop+SHOP_ITEMS],y
        and #SHOPIF_AVAILABLE
        bne @scb_avail
        lda #3                  ; Unavailable
        bra @scb_done
@scb_avail
        ; Check stock
        ldy @scb_off
        tya
        asl a
        asl a
        clc
        adc @scb_off
        adc #SHOPI_STOCK
        tay
        lda [&shop+SHOP_ITEMS],y
        cmp #$FFFF              ; Unlimited?
        beq @scb_instock
        beq @scb_nostock
        bne @scb_instock
@scb_nostock
        lda #2                  ; Out of stock
        bra @scb_done
@scb_instock
        ; Check gold
        lda @scb_idx
        _ShopGetBuyPrice &shop
        sta @scb_price
        lda [&shop+SHOP_GOLDPTR]
        cmp @scb_price
        bcc @scb_nogold
        lda #0                  ; Can buy
        bra @scb_done
@scb_nogold
        lda #1                  ; Not enough gold
@scb_done
        cmp #0                  ; Set Z if 0
        bra @scb_exit
@scb_idx ds 2
@scb_off ds 2
@scb_price ds 2
@scb_exit
        MEND

;-----------------------------------------------------------
; _ShopBuy - Purchase an item
;
; INPUT:
;   &shop = shop structure
;   A = item index
;
; OUTPUT:
;   A = item ID purchased ($FFFF if failed)
;   C = set if successful
;-----------------------------------------------------------
        MACRO
&lab    _ShopBuy &shop
&lab    sta @sb_idx
        ; Check if can buy
        _ShopCanBuy &shop
        bne @sb_fail
        ; Deduct gold
        lda @sb_idx
        _ShopGetBuyPrice &shop
        sta @sb_price
        lda [&shop+SHOP_GOLDPTR]
        sec
        sbc @sb_price
        sta [&shop+SHOP_GOLDPTR]
        ; Decrement stock (if not unlimited)
        lda @sb_idx
        asl a
        sta @sb_off
        asl a
        asl a
        clc
        adc @sb_off
        adc #SHOPI_STOCK
        tay
        lda [&shop+SHOP_ITEMS],y
        cmp #$FFFF
        beq @sb_getid
        dec a
        sta [&shop+SHOP_ITEMS],y
        ; Mark unavailable if out of stock
        bne @sb_getid
        ldy @sb_off
        tya
        asl a
        asl a
        clc
        adc @sb_off
        adc #SHOPI_FLAGS
        tay
        lda [&shop+SHOP_ITEMS],y
        and #$FFFF-SHOPIF_AVAILABLE
        sta [&shop+SHOP_ITEMS],y
@sb_getid
        ; Get item ID
        ldy @sb_off
        tya
        asl a
        asl a
        clc
        adc @sb_off
        tay
        lda [&shop+SHOP_ITEMS],y
        sta @sb_id
        ; Call transaction callback
        lda &shop+SHOP_TXCB+2
        ora &shop+SHOP_TXCB
        beq @sb_success
        ldx @sb_id
        lda #TX_BUY
        jsr @sb_cb
        bra @sb_success
@sb_cb  jml [&shop+SHOP_TXCB]
@sb_success
        lda @sb_id
        sec
        bra @sb_done
@sb_fail
        lda #$FFFF
        clc
@sb_done
        bra @sb_exit
@sb_idx ds 2
@sb_off ds 2
@sb_price ds 2
@sb_id  ds 2
@sb_exit
        MEND

;-----------------------------------------------------------
; _ShopSell - Sell an item
;
; INPUT:
;   &shop = shop structure
;   A = item index (must have SELLBACK flag)
;
; OUTPUT:
;   A = gold received
;   C = set if successful
;-----------------------------------------------------------
        MACRO
&lab    _ShopSell &shop
&lab    sta @ss_idx
        ; Check if shop buys this
        asl a
        sta @ss_off
        asl a
        asl a
        clc
        adc @ss_off
        adc #SHOPI_FLAGS
        tay
        lda [&shop+SHOP_ITEMS],y
        and #SHOPIF_SELLBACK
        beq @ss_fail
        ; Get sell price
        lda @ss_idx
        _ShopGetSellPrice &shop
        sta @ss_price
        ; Add to player gold
        lda [&shop+SHOP_GOLDPTR]
        clc
        adc @ss_price
        sta [&shop+SHOP_GOLDPTR]
        ; Increment shop stock (if not at max)
        lda @ss_idx
        asl a
        sta @ss_off
        asl a
        asl a
        clc
        adc @ss_off
        adc #SHOPI_STOCK
        tay
        lda [&shop+SHOP_ITEMS],y
        cmp #$FFFF
        beq @ss_restock         ; Was unlimited
        iny
        iny
        lda [&shop+SHOP_ITEMS],y ; Max stock
        sta @ss_max
        dey
        dey
        lda [&shop+SHOP_ITEMS],y
        cmp @ss_max
        bcs @ss_cbcall
        inc a
        sta [&shop+SHOP_ITEMS],y
@ss_restock
        ; Make available
        lda @ss_idx
        asl a
        sta @ss_off
        asl a
        asl a
        clc
        adc @ss_off
        adc #SHOPI_FLAGS
        tay
        lda [&shop+SHOP_ITEMS],y
        ora #SHOPIF_AVAILABLE
        sta [&shop+SHOP_ITEMS],y
@ss_cbcall
        ; Call callback
        lda &shop+SHOP_TXCB+2
        ora &shop+SHOP_TXCB
        beq @ss_success
        lda @ss_idx
        asl a
        sta @ss_off
        asl a
        asl a
        clc
        adc @ss_off
        tay
        lda [&shop+SHOP_ITEMS],y ; Item ID
        tax
        lda #TX_SELL
        jsr @ss_cb
        bra @ss_success
@ss_cb  jml [&shop+SHOP_TXCB]
@ss_success
        lda @ss_price
        sec
        bra @ss_done
@ss_fail
        lda #0
        clc
@ss_done
        bra @ss_exit
@ss_idx ds 2
@ss_off ds 2
@ss_price ds 2
@ss_max ds 2
@ss_exit
        MEND

;-----------------------------------------------------------
; _ShopRestock - Restock all items to max
;
; INPUT:
;   &shop = shop structure
;-----------------------------------------------------------
        MACRO
&lab    _ShopRestock &shop
&lab    lda &shop+SHOP_COUNT
        sta @sr_cnt
        ldy #0
@sr_loop
        sty @sr_off
        ; Get max stock
        tya
        clc
        adc #SHOPI_MAXSTOCK
        tay
        lda [&shop+SHOP_ITEMS],y
        sta @sr_max
        ; Set current stock
        ldy @sr_off
        tya
        clc
        adc #SHOPI_STOCK
        tay
        lda @sr_max
        sta [&shop+SHOP_ITEMS],y
        ; Make available if stock > 0
        lda @sr_max
        beq @sr_next
        ldy @sr_off
        tya
        clc
        adc #SHOPI_FLAGS
        tay
        lda [&shop+SHOP_ITEMS],y
        ora #SHOPIF_AVAILABLE
        sta [&shop+SHOP_ITEMS],y
@sr_next
        ldy @sr_off
        tya
        clc
        adc #SHOPI_SIZE
        tay
        dec @sr_cnt
        bne @sr_loop
        bra @sr_exit
@sr_cnt ds 2
@sr_off ds 2
@sr_max ds 2
@sr_exit
        MEND

;-----------------------------------------------------------
; _ShopGetGold - Get player gold
;
; INPUT:
;   &shop = shop structure
;
; OUTPUT:
;   A = gold amount
;-----------------------------------------------------------
        MACRO
&lab    _ShopGetGold &shop
&lab    lda [&shop+SHOP_GOLDPTR]
        MEND

;-----------------------------------------------------------
; _ShopSetCallback - Set transaction callback
;
; INPUT:
;   &shop = shop structure
;   &callback = callback (A=type, X=item ID)
;-----------------------------------------------------------
        MACRO
&lab    _ShopSetCallback &shop,&callback
&lab    lda #<&callback
        sta &shop+SHOP_TXCB
        lda #>&callback
        sta &shop+SHOP_TXCB+2
        MEND


