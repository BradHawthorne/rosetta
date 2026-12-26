;-----------------------------------------------------------
; entity.macros.asm - Entity Management System
; Part of the Rosetta Standard Library
;
; Provides entity management for game objects:
; - Entity pools with fixed-size slots
; - Spawn/despawn with recycling
; - Entity iteration
; - Component-like data access
;-----------------------------------------------------------

;-----------------------------------------------------------
; ENTITY HEADER (at start of each entity)
;
;   +0: Flags (word)
;   +2: Type (word)
;   +4: Next free index (word, for pool management)
;
; User data follows at offset 6.
;-----------------------------------------------------------

ENT_FLAGS       equ 0
ENT_TYPE        equ 2
ENT_NEXT        equ 4
ENT_HEADER_SIZE equ 6

; Entity flags
ENTF_ACTIVE     equ $0001
ENTF_VISIBLE    equ $0002
ENTF_COLLIDABLE equ $0004
ENTF_PERSISTENT equ $0008       ; Don't despawn on room change

; Common entity types
ENTTYPE_NONE    equ 0
ENTTYPE_PLAYER  equ 1
ENTTYPE_ENEMY   equ 2
ENTTYPE_BULLET  equ 3
ENTTYPE_ITEM    equ 4
ENTTYPE_EFFECT  equ 5
ENTTYPE_TRIGGER equ 6

;-----------------------------------------------------------
; ENTITY POOL STRUCTURE
;
;   +0: Entity size (bytes per entity)
;   +2: Max entities
;   +4: Active count
;   +6: First free index (head of free list)
;   +8: Pointer to entity data (long)
;-----------------------------------------------------------

POOL_ENTSIZE    equ 0
POOL_MAXENT     equ 2
POOL_ACTIVE     equ 4
POOL_FREEHEAD   equ 6
POOL_DATA       equ 8
POOL_SIZE       equ 12

;-----------------------------------------------------------
; _EntityPoolInit - Initialize entity pool
;
; INPUT:
;   &pool = pool structure
;   &data = entity data array
;   &entsize = bytes per entity (including header)
;   &maxent = maximum entities
;-----------------------------------------------------------
        MACRO
&lab    _EntityPoolInit &pool,&data,&entsize,&maxent
&lab    lda #&entsize
        sta &pool+POOL_ENTSIZE
        lda #&maxent
        sta &pool+POOL_MAXENT
        stz &pool+POOL_ACTIVE
        stz &pool+POOL_FREEHEAD         ; First free = 0
        lda #<&data
        sta &pool+POOL_DATA
        lda #>&data
        sta &pool+POOL_DATA+2
        ; Initialize free list
        ldx #0
@epi_lp ; Calculate entity address
        txa
        asl a                           ; *2
        sta @epi_t
        asl a                           ; *4
        clc
        adc @epi_t                      ; *6 if entsize=6, but we need entsize
        ; Actually: index * entsize
        ; Simplified: just link sequentially
        stx @epi_idx
        inx                             ; Next index
        cpx #&maxent
        bcs @epi_last
        ; Store next pointer
        txa
        ; Get entity address
        lda @epi_idx
        jsr @epi_getaddr
        txa
        sta [&pool+POOL_DATA],y
        lda @epi_idx
        inc a
        ldx @epi_idx
        inx
        bra @epi_lp
@epi_last
        ; Last entity points to $FFFF (end of list)
        ldx @epi_idx
        jsr @epi_getaddr
        lda #$FFFF
        sta [&pool+POOL_DATA],y
        ; Clear all entity flags
        ldx #0
@epi_clr cpx #&maxent
        bcs @epi_done
        txa
        jsr @epi_getaddr
        lda #0
        sta [&pool+POOL_DATA],y
        inx
        bra @epi_clr
@epi_done
        bra @epi_exit
        ; Helper: get entity address offset for index in A
        ; Returns offset in Y
@epi_getaddr
        pha
        lda &pool+POOL_ENTSIZE
        sta @epi_sz
        pla
        ; A * entsize
        ldx @epi_sz
        ldy #0
@epi_mul dex
        bmi @epi_muld
        tya
        clc
        adc @epi_sz
        tay
        bra @epi_mul
@epi_muld
        rts
@epi_t  ds 2
@epi_idx ds 2
@epi_sz ds 2
@epi_exit
        MEND

;-----------------------------------------------------------
; _EntitySpawn - Spawn a new entity from pool
;
; INPUT:
;   &pool = pool structure
;   &type = entity type
;
; OUTPUT:
;   A = entity index (or $FFFF if pool full)
;   Y = offset to entity data
;-----------------------------------------------------------
        MACRO
&lab    _EntitySpawn &pool,&type
&lab    lda &pool+POOL_FREEHEAD
        cmp #$FFFF
        beq @es_full
        ; Got a free slot
        sta @es_idx
        ; Calculate entity offset
        ldx &pool+POOL_ENTSIZE
        ldy #0
@es_mul dex
        bmi @es_muld
        tya
        clc
        adc &pool+POOL_ENTSIZE
        tay
        bra @es_mul
@es_muld
        sty @es_off
        ; Get next free from entity
        lda [&pool+POOL_DATA],y
        pha                             ; Save next free
        ; Initialize entity
        lda #ENTF_ACTIVE+ENTF_VISIBLE+ENTF_COLLIDABLE
        sta [&pool+POOL_DATA],y
        iny
        iny
        lda #&type
        sta [&pool+POOL_DATA],y
        ; Update free head
        pla
        sta &pool+POOL_FREEHEAD
        ; Increment active count
        inc &pool+POOL_ACTIVE
        ; Return index and offset
        lda @es_idx
        ldy @es_off
        bra @es_done
@es_full
        lda #$FFFF
        ldy #0
@es_done
        bra @es_exit
@es_idx ds 2
@es_off ds 2
@es_exit
        MEND

;-----------------------------------------------------------
; _EntityDespawn - Remove entity and return to pool
;
; INPUT:
;   &pool = pool structure
;   A = entity index
;-----------------------------------------------------------
        MACRO
&lab    _EntityDespawn &pool
&lab    sta @ed_idx
        ; Calculate offset
        ldx &pool+POOL_ENTSIZE
        ldy #0
@ed_mul dex
        bmi @ed_muld
        tya
        clc
        adc &pool+POOL_ENTSIZE
        tay
        bra @ed_mul
@ed_muld
        ; Clear active flag
        lda #0
        sta [&pool+POOL_DATA],y
        ; Link to free list
        iny
        iny
        iny
        iny                             ; Skip to ENT_NEXT
        lda &pool+POOL_FREEHEAD
        sta [&pool+POOL_DATA],y
        lda @ed_idx
        sta &pool+POOL_FREEHEAD
        ; Decrement active count
        dec &pool+POOL_ACTIVE
        bra @ed_exit
@ed_idx ds 2
@ed_exit
        MEND

;-----------------------------------------------------------
; _EntityGetPtr - Get pointer to entity data
;
; INPUT:
;   &pool = pool structure
;   A = entity index
;
; OUTPUT:
;   Y = offset from pool data pointer
;-----------------------------------------------------------
        MACRO
&lab    _EntityGetPtr &pool
&lab    ldx &pool+POOL_ENTSIZE
        ldy #0
@egp_m  dex
        bmi @egp_d
        tya
        clc
        adc &pool+POOL_ENTSIZE
        tay
        bra @egp_m
@egp_d
        MEND

;-----------------------------------------------------------
; _EntityForEachActive - Iterate active entities
;
; INPUT:
;   &pool = pool structure
;   &callback = routine to call for each (A=index, Y=offset)
;
; The callback receives:
;   A = entity index
;   Y = data offset
;   Pool data pointer accessible via pool+POOL_DATA
;-----------------------------------------------------------
        MACRO
&lab    _EntityForEachActive &pool,&callback
&lab    stz @efa_i
@efa_lp lda @efa_i
        cmp &pool+POOL_MAXENT
        bcs @efa_done
        ; Get entity offset
        ldx &pool+POOL_ENTSIZE
        ldy #0
@efa_mul
        dex
        bmi @efa_muld
        tya
        clc
        adc &pool+POOL_ENTSIZE
        tay
        bra @efa_mul
@efa_muld
        ; Check if active
        lda [&pool+POOL_DATA],y
        and #ENTF_ACTIVE
        beq @efa_next
        ; Call callback
        lda @efa_i
        sty @efa_off
        jsr &callback
        ldy @efa_off
@efa_next
        inc @efa_i
        bra @efa_lp
@efa_done
        bra @efa_exit
@efa_i  ds 2
@efa_off ds 2
@efa_exit
        MEND

;-----------------------------------------------------------
; _EntityIsActive - Check if entity is active
;
; INPUT:
;   &pool = pool structure
;   A = entity index
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _EntityIsActive &pool
&lab    _EntityGetPtr &pool
        lda [&pool+POOL_DATA],y
        and #ENTF_ACTIVE
        MEND

;-----------------------------------------------------------
; _EntityGetType - Get entity type
;
; INPUT:
;   &pool = pool structure
;   A = entity index
;
; OUTPUT:
;   A = entity type
;-----------------------------------------------------------
        MACRO
&lab    _EntityGetType &pool
&lab    _EntityGetPtr &pool
        iny
        iny
        lda [&pool+POOL_DATA],y
        MEND

;-----------------------------------------------------------
; _EntitySetFlag - Set entity flag
;
; INPUT:
;   &pool = pool structure
;   A = entity index
;   X = flag to set
;-----------------------------------------------------------
        MACRO
&lab    _EntitySetFlag &pool
&lab    stx @esf_flag
        _EntityGetPtr &pool
        lda [&pool+POOL_DATA],y
        ora @esf_flag
        sta [&pool+POOL_DATA],y
        bra @esf_exit
@esf_flag ds 2
@esf_exit
        MEND

;-----------------------------------------------------------
; _EntityClearFlag - Clear entity flag
;
; INPUT:
;   &pool = pool structure
;   A = entity index
;   X = flag to clear
;-----------------------------------------------------------
        MACRO
&lab    _EntityClearFlag &pool
&lab    stx @ecf_flag
        _EntityGetPtr &pool
        lda @ecf_flag
        eor #$FFFF
        sta @ecf_t
        lda [&pool+POOL_DATA],y
        and @ecf_t
        sta [&pool+POOL_DATA],y
        bra @ecf_exit
@ecf_flag ds 2
@ecf_t  ds 2
@ecf_exit
        MEND

;-----------------------------------------------------------
; _EntityClearAll - Despawn all entities in pool
;
; INPUT:
;   &pool = pool structure
;-----------------------------------------------------------
        MACRO
&lab    _EntityClearAll &pool
&lab    stz &pool+POOL_ACTIVE
        stz &pool+POOL_FREEHEAD
        ; Re-init free list
        ldx #0
@eca_lp cpx &pool+POOL_MAXENT
        bcs @eca_done
        ; Get offset
        stx @eca_i
        lda @eca_i
        _EntityGetPtr &pool
        ; Clear flags
        lda #0
        sta [&pool+POOL_DATA],y
        ; Set next free
        iny
        iny
        iny
        iny
        lda @eca_i
        inc a
        cmp &pool+POOL_MAXENT
        bcc @eca_link
        lda #$FFFF
@eca_link
        sta [&pool+POOL_DATA],y
        ldx @eca_i
        inx
        bra @eca_lp
@eca_done
        bra @eca_exit
@eca_i  ds 2
@eca_exit
        MEND

;-----------------------------------------------------------
; _EntityGetCount - Get active entity count
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   A = active count
;-----------------------------------------------------------
        MACRO
&lab    _EntityGetCount &pool
&lab    lda &pool+POOL_ACTIVE
        MEND


