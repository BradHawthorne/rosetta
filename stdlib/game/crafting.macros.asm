;-----------------------------------------------------------
; crafting.macros.asm - Crafting/Recipe System
; Part of the Rosetta Standard Library
;
; Provides item crafting:
; - Recipe definitions
; - Ingredient checking
; - Crafting execution
; - Recipe discovery
;-----------------------------------------------------------

;-----------------------------------------------------------
; RECIPE INGREDIENT STRUCTURE
;
;   +0: Item ID (word)
;   +2: Quantity (word)
;-----------------------------------------------------------

RING_ITEM       equ 0
RING_QTY        equ 2
RING_SIZE       equ 4

;-----------------------------------------------------------
; RECIPE DEFINITION STRUCTURE
;
;   +0: Recipe ID (word)
;   +2: Result item ID (word)
;   +4: Result quantity (word)
;   +6: Ingredients pointer (long)
;  +10: Ingredient count (word)
;  +12: Skill required (word)
;  +14: Skill level (word)
;  +16: Flags (word)
;-----------------------------------------------------------

RECIPE_ID       equ 0
RECIPE_RESULT   equ 2
RECIPE_RESQTY   equ 4
RECIPE_INGS     equ 6
RECIPE_INGCNT   equ 10
RECIPE_SKILL    equ 12
RECIPE_SKLVL    equ 14
RECIPE_FLAGS    equ 16
RECIPE_SIZE     equ 18

; Recipe flags
RECIPEF_KNOWN   equ $0001       ; Recipe is known/discovered
RECIPEF_LOCKED  equ $0002       ; Locked until condition met
RECIPEF_UNIQUE  equ $0004       ; Can only craft once

;-----------------------------------------------------------
; CRAFTING MANAGER STRUCTURE
;
;   +0: Recipes pointer (long)
;   +4: Recipe count (word)
;   +6: Inventory check callback (long)
;  +10: Inventory remove callback (long)
;  +14: Inventory add callback (long)
;  +18: Skill check callback (long)
;  +22: Craft success callback (long)
;-----------------------------------------------------------

CRAFT_RECIPES   equ 0
CRAFT_COUNT     equ 4
CRAFT_INVCHECKCB equ 6
CRAFT_INVREMCB  equ 10
CRAFT_INVADDCB  equ 14
CRAFT_SKILLCB   equ 18
CRAFT_SUCCESSCB equ 22
CRAFT_SIZE      equ 26

;-----------------------------------------------------------
; _CraftingInit - Initialize crafting system
;
; INPUT:
;   &craft = crafting structure
;   &recipes = recipe array
;   &count = number of recipes
;-----------------------------------------------------------
        MACRO
&lab    _CraftingInit &craft,&recipes,&count
&lab    lda #<&recipes
        sta &craft+CRAFT_RECIPES
        lda #>&recipes
        sta &craft+CRAFT_RECIPES+2
        lda #&count
        sta &craft+CRAFT_COUNT
        stz &craft+CRAFT_INVCHECKCB
        stz &craft+CRAFT_INVCHECKCB+2
        stz &craft+CRAFT_INVREMCB
        stz &craft+CRAFT_INVREMCB+2
        stz &craft+CRAFT_INVADDCB
        stz &craft+CRAFT_INVADDCB+2
        stz &craft+CRAFT_SKILLCB
        stz &craft+CRAFT_SKILLCB+2
        stz &craft+CRAFT_SUCCESSCB
        stz &craft+CRAFT_SUCCESSCB+2
        MEND

;-----------------------------------------------------------
; _CraftingSetCallbacks - Set inventory callbacks
;
; INPUT:
;   &craft = crafting structure
;   &checkcb = check item count (A=item ID, ret A=count)
;   &removecb = remove items (A=item ID, X=count)
;   &addcb = add items (A=item ID, X=count)
;-----------------------------------------------------------
        MACRO
&lab    _CraftingSetCallbacks &craft,&checkcb,&removecb,&addcb
&lab    lda #<&checkcb
        sta &craft+CRAFT_INVCHECKCB
        lda #>&checkcb
        sta &craft+CRAFT_INVCHECKCB+2
        lda #<&removecb
        sta &craft+CRAFT_INVREMCB
        lda #>&removecb
        sta &craft+CRAFT_INVREMCB+2
        lda #<&addcb
        sta &craft+CRAFT_INVADDCB
        lda #>&addcb
        sta &craft+CRAFT_INVADDCB+2
        MEND

;-----------------------------------------------------------
; _CraftingCanCraft - Check if recipe can be crafted
;
; INPUT:
;   &craft = crafting structure
;   A = recipe index
;
; OUTPUT:
;   A = 0=ok, 1=unknown, 2=missing items, 3=no skill
;   Z = set if can craft
;-----------------------------------------------------------
        MACRO
&lab    _CraftingCanCraft &craft
&lab    sta @ccc_idx
        ; Calculate recipe offset
        asl a                   ; *2
        sta @ccc_off
        asl a                   ; *4
        sta @ccc_t
        asl a                   ; *8
        clc
        adc @ccc_t              ; *12
        adc @ccc_off            ; *14
        adc @ccc_off            ; *16
        adc @ccc_off            ; *18 = RECIPE_SIZE
        tay
        ; Check if known
        tya
        clc
        adc #RECIPE_FLAGS
        tay
        lda [&craft+CRAFT_RECIPES],y
        and #RECIPEF_KNOWN
        bne @ccc_chkings
        lda #1                  ; Unknown
        bra @ccc_done
@ccc_chkings
        ; Get ingredients pointer
        lda @ccc_idx
        asl a
        sta @ccc_off
        asl a
        sta @ccc_t
        asl a
        clc
        adc @ccc_t
        adc @ccc_off
        adc @ccc_off
        adc @ccc_off
        adc #RECIPE_INGS
        tay
        lda [&craft+CRAFT_RECIPES],y
        sta @ccc_iptr
        iny
        iny
        lda [&craft+CRAFT_RECIPES],y
        sta @ccc_iptr+2
        iny
        iny
        lda [&craft+CRAFT_RECIPES],y
        sta @ccc_icnt
        ; Check each ingredient
        ldy #0
@ccc_ingloop
        sty @ccc_ioff
        ; Get item ID
        lda [@ccc_iptr],y
        sta @ccc_item
        iny
        iny
        ; Get required quantity
        lda [@ccc_iptr],y
        sta @ccc_need
        ; Check inventory
        lda @ccc_item
        jsr @ccc_chkcb
        cmp @ccc_need
        bcc @ccc_missing
        ; Next ingredient
        ldy @ccc_ioff
        tya
        clc
        adc #RING_SIZE
        tay
        dec @ccc_icnt
        bne @ccc_ingloop
        ; All ingredients present
        lda #0
        bra @ccc_done
@ccc_chkcb
        jml [&craft+CRAFT_INVCHECKCB]
@ccc_missing
        lda #2                  ; Missing items
@ccc_done
        cmp #0
        bra @ccc_exit
@ccc_idx ds 2
@ccc_off ds 2
@ccc_t  ds 2
@ccc_iptr ds 4
@ccc_icnt ds 2
@ccc_ioff ds 2
@ccc_item ds 2
@ccc_need ds 2
@ccc_exit
        MEND

;-----------------------------------------------------------
; _CraftingCraft - Execute crafting
;
; INPUT:
;   &craft = crafting structure
;   A = recipe index
;
; OUTPUT:
;   A = result item ID ($FFFF if failed)
;   C = set if successful
;-----------------------------------------------------------
        MACRO
&lab    _CraftingCraft &craft
&lab    sta @cc_idx
        ; Check if can craft
        _CraftingCanCraft &craft
        bne @cc_fail
        ; Remove ingredients
        lda @cc_idx
        asl a
        sta @cc_off
        asl a
        sta @cc_t
        asl a
        clc
        adc @cc_t
        adc @cc_off
        adc @cc_off
        adc @cc_off
        adc #RECIPE_INGS
        tay
        lda [&craft+CRAFT_RECIPES],y
        sta @cc_iptr
        iny
        iny
        lda [&craft+CRAFT_RECIPES],y
        sta @cc_iptr+2
        iny
        iny
        lda [&craft+CRAFT_RECIPES],y
        sta @cc_icnt
        ; Remove each ingredient
        ldy #0
@cc_remloop
        sty @cc_ioff
        lda [@cc_iptr],y
        sta @cc_item
        iny
        iny
        lda [@cc_iptr],y
        tax                     ; Quantity
        lda @cc_item
        jsr @cc_remcb
        ldy @cc_ioff
        tya
        clc
        adc #RING_SIZE
        tay
        dec @cc_icnt
        bne @cc_remloop
        bra @cc_addres
@cc_remcb
        jml [&craft+CRAFT_INVREMCB]
@cc_addres
        ; Add result
        lda @cc_idx
        asl a
        sta @cc_off
        asl a
        sta @cc_t
        asl a
        clc
        adc @cc_t
        adc @cc_off
        adc @cc_off
        adc @cc_off
        adc #RECIPE_RESULT
        tay
        lda [&craft+CRAFT_RECIPES],y
        sta @cc_result
        iny
        iny
        lda [&craft+CRAFT_RECIPES],y
        tax                     ; Result quantity
        lda @cc_result
        jsr @cc_addcb
        ; Call success callback
        lda &craft+CRAFT_SUCCESSCB+2
        ora &craft+CRAFT_SUCCESSCB
        beq @cc_success
        lda @cc_result
        jsr @cc_succcb
        bra @cc_success
@cc_addcb
        jml [&craft+CRAFT_INVADDCB]
@cc_succcb
        jml [&craft+CRAFT_SUCCESSCB]
@cc_success
        lda @cc_result
        sec
        bra @cc_done
@cc_fail
        lda #$FFFF
        clc
@cc_done
        bra @cc_exit
@cc_idx ds 2
@cc_off ds 2
@cc_t   ds 2
@cc_iptr ds 4
@cc_icnt ds 2
@cc_ioff ds 2
@cc_item ds 2
@cc_result ds 2
@cc_exit
        MEND

;-----------------------------------------------------------
; _CraftingLearnRecipe - Learn/discover a recipe
;
; INPUT:
;   &craft = crafting structure
;   A = recipe index
;-----------------------------------------------------------
        MACRO
&lab    _CraftingLearnRecipe &craft
&lab    asl a
        sta @clr_off
        asl a
        sta @clr_t
        asl a
        clc
        adc @clr_t
        adc @clr_off
        adc @clr_off
        adc @clr_off
        adc #RECIPE_FLAGS
        tay
        lda [&craft+CRAFT_RECIPES],y
        ora #RECIPEF_KNOWN
        sta [&craft+CRAFT_RECIPES],y
        bra @clr_exit
@clr_off ds 2
@clr_t  ds 2
@clr_exit
        MEND

;-----------------------------------------------------------
; _CraftingIsKnown - Check if recipe is known
;
; INPUT:
;   &craft = crafting structure
;   A = recipe index
;
; OUTPUT:
;   Z = clear if known
;-----------------------------------------------------------
        MACRO
&lab    _CraftingIsKnown &craft
&lab    asl a
        sta @cik_off
        asl a
        sta @cik_t
        asl a
        clc
        adc @cik_t
        adc @cik_off
        adc @cik_off
        adc @cik_off
        adc #RECIPE_FLAGS
        tay
        lda [&craft+CRAFT_RECIPES],y
        and #RECIPEF_KNOWN
        bra @cik_exit
@cik_off ds 2
@cik_t  ds 2
@cik_exit
        MEND

;-----------------------------------------------------------
; _CraftingGetResult - Get result item for recipe
;
; INPUT:
;   &craft = crafting structure
;   A = recipe index
;
; OUTPUT:
;   A = result item ID
;   X = result quantity
;-----------------------------------------------------------
        MACRO
&lab    _CraftingGetResult &craft
&lab    asl a
        sta @cgr_off
        asl a
        sta @cgr_t
        asl a
        clc
        adc @cgr_t
        adc @cgr_off
        adc @cgr_off
        adc @cgr_off
        adc #RECIPE_RESULT
        tay
        lda [&craft+CRAFT_RECIPES],y
        sta @cgr_res
        iny
        iny
        lda [&craft+CRAFT_RECIPES],y
        tax
        lda @cgr_res
        bra @cgr_exit
@cgr_off ds 2
@cgr_t  ds 2
@cgr_res ds 2
@cgr_exit
        MEND


