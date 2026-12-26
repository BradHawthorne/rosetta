;-----------------------------------------------------------
; pool.macros.asm - Object Pool System
; Part of the Rosetta Standard Library
;
; Provides efficient object allocation:
; - Pre-allocated object pools
; - Fast allocation/deallocation
; - No fragmentation
; - Multiple typed pools
;-----------------------------------------------------------

;-----------------------------------------------------------
; POOL STRUCTURE
;
;   +0: Object size (bytes per object)
;   +2: Pool capacity (max objects)
;   +4: Active count (current allocated)
;   +6: Free head index (first free slot)
;   +8: Data pointer (long)
;  +12: Flags
;-----------------------------------------------------------

POOL_OBJSIZE    equ 0
POOL_CAPACITY   equ 2
POOL_ACTIVE     equ 4
POOL_FREEHEAD   equ 6
POOL_DATA       equ 8
POOL_FLAGS      equ 12
POOL_SIZE       equ 14

; Each object slot starts with:
;   +0: Next free index (when free) or $FFFF (when active)
;   +2: User data...

SLOT_NEXT       equ 0
SLOT_HEADER     equ 2

;-----------------------------------------------------------
; _PoolInit - Initialize object pool
;
; INPUT:
;   &pool = pool structure
;   &data = data array pointer
;   &objsize = bytes per object (including 2-byte header)
;   &capacity = maximum objects
;-----------------------------------------------------------
        MACRO
&lab    _PoolInit &pool,&data,&objsize,&capacity
&lab    lda #&objsize
        sta &pool+POOL_OBJSIZE
        lda #&capacity
        sta &pool+POOL_CAPACITY
        stz &pool+POOL_ACTIVE
        stz &pool+POOL_FREEHEAD         ; First free = 0
        lda #<&data
        sta &pool+POOL_DATA
        lda #>&data
        sta &pool+POOL_DATA+2
        stz &pool+POOL_FLAGS
        ; Initialize free list
        ldx #0
@pi_lp  txa
        ; Calculate offset: index * objsize
        ldy &pool+POOL_OBJSIZE
        stz @pi_off
@pi_mul dey
        bmi @pi_md
        clc
        adc @pi_off
        sta @pi_off
        txa
        bra @pi_mul
@pi_md  ; Store next index
        ldy @pi_off
        inx                             ; Next index
        cpx #&capacity
        bcs @pi_last
        txa
        sta [&pool+POOL_DATA],y
        bra @pi_lp
@pi_last
        ; Last slot: next = $FFFF
        lda #$FFFF
        sta [&pool+POOL_DATA],y
        bra @pi_exit
@pi_off ds 2
@pi_exit
        MEND

;-----------------------------------------------------------
; _PoolAlloc - Allocate object from pool
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   A = object index ($FFFF if pool full)
;   Y = offset to object data (after header)
;-----------------------------------------------------------
        MACRO
&lab    _PoolAlloc &pool
&lab    ; Check if pool is full
        lda &pool+POOL_FREEHEAD
        cmp #$FFFF
        beq @pa_full
        ; Save allocated index
        sta @pa_idx
        ; Calculate offset
        ldx &pool+POOL_OBJSIZE
        ldy #0
@pa_mul dex
        bmi @pa_md
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        bra @pa_mul
@pa_md  ; Read next free from slot
        lda [&pool+POOL_DATA],y
        pha
        ; Mark slot as active
        lda #$FFFF
        sta [&pool+POOL_DATA],y
        ; Update free head
        pla
        sta &pool+POOL_FREEHEAD
        ; Increment active count
        inc &pool+POOL_ACTIVE
        ; Return index and data offset
        tya
        clc
        adc #SLOT_HEADER
        tay
        lda @pa_idx
        bra @pa_done
@pa_full
        lda #$FFFF
        ldy #0
@pa_done
        bra @pa_exit
@pa_idx ds 2
@pa_exit
        MEND

;-----------------------------------------------------------
; _PoolFree - Return object to pool
;
; INPUT:
;   &pool = pool structure
;   A = object index to free
;-----------------------------------------------------------
        MACRO
&lab    _PoolFree &pool
&lab    sta @pf_idx
        ; Calculate offset
        ldx &pool+POOL_OBJSIZE
        ldy #0
@pf_mul dex
        bmi @pf_md
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        bra @pf_mul
@pf_md  ; Store current free head in slot
        lda &pool+POOL_FREEHEAD
        sta [&pool+POOL_DATA],y
        ; Update free head to this index
        lda @pf_idx
        sta &pool+POOL_FREEHEAD
        ; Decrement active count
        dec &pool+POOL_ACTIVE
        bra @pf_exit
@pf_idx ds 2
@pf_exit
        MEND

;-----------------------------------------------------------
; _PoolGet - Get pointer to object by index
;
; INPUT:
;   &pool = pool structure
;   A = object index
;
; OUTPUT:
;   Y = offset to object data
;-----------------------------------------------------------
        MACRO
&lab    _PoolGet &pool
&lab    ; Calculate offset: index * objsize + header
        ldx &pool+POOL_OBJSIZE
        ldy #0
@pg_mul dex
        bmi @pg_md
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        bra @pg_mul
@pg_md  tya
        clc
        adc #SLOT_HEADER
        tay
        MEND

;-----------------------------------------------------------
; _PoolIsActive - Check if slot is active
;
; INPUT:
;   &pool = pool structure
;   A = object index
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _PoolIsActive &pool
&lab    ldx &pool+POOL_OBJSIZE
        ldy #0
@pia_m  dex
        bmi @pia_d
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        bra @pia_m
@pia_d  lda [&pool+POOL_DATA],y
        cmp #$FFFF
        bne @pia_no
        lda #1                  ; Active
        bra @pia_done
@pia_no lda #0                  ; Free
@pia_done
        MEND

;-----------------------------------------------------------
; _PoolForEach - Iterate over active objects
;
; INPUT:
;   &pool = pool structure
;   &callback = routine to call (A=index, Y=data offset)
;-----------------------------------------------------------
        MACRO
&lab    _PoolForEach &pool,&callback
&lab    stz @pfe_idx
@pfe_lp lda @pfe_idx
        cmp &pool+POOL_CAPACITY
        bcs @pfe_done
        ; Check if active
        _PoolIsActive &pool
        beq @pfe_next
        ; Get data offset
        lda @pfe_idx
        _PoolGet &pool
        sty @pfe_off
        lda @pfe_idx
        jsr &callback
@pfe_next
        inc @pfe_idx
        bra @pfe_lp
@pfe_done
        bra @pfe_exit
@pfe_idx ds 2
@pfe_off ds 2
@pfe_exit
        MEND

;-----------------------------------------------------------
; _PoolClear - Free all objects in pool
;
; INPUT:
;   &pool = pool structure
;-----------------------------------------------------------
        MACRO
&lab    _PoolClear &pool
&lab    stz &pool+POOL_ACTIVE
        stz &pool+POOL_FREEHEAD
        ; Re-initialize free list
        ldx #0
@pc_lp  stx @pc_idx
        txa
        ldx &pool+POOL_OBJSIZE
        ldy #0
@pc_mul dex
        bmi @pc_md
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        bra @pc_mul
@pc_md  ldx @pc_idx
        inx
        cpx &pool+POOL_CAPACITY
        bcs @pc_last
        txa
        sta [&pool+POOL_DATA],y
        bra @pc_lp
@pc_last
        lda #$FFFF
        sta [&pool+POOL_DATA],y
        bra @pc_exit
@pc_idx ds 2
@pc_exit
        MEND

;-----------------------------------------------------------
; _PoolGetCount - Get number of active objects
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   A = active count
;-----------------------------------------------------------
        MACRO
&lab    _PoolGetCount &pool
&lab    lda &pool+POOL_ACTIVE
        MEND

;-----------------------------------------------------------
; _PoolIsFull - Check if pool is full
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   Z = clear if full
;-----------------------------------------------------------
        MACRO
&lab    _PoolIsFull &pool
&lab    lda &pool+POOL_FREEHEAD
        cmp #$FFFF
        bne @pif_no
        lda #1
        bra @pif_done
@pif_no lda #0
@pif_done
        MEND

;-----------------------------------------------------------
; _PoolIsEmpty - Check if pool is empty
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   Z = clear if empty
;-----------------------------------------------------------
        MACRO
&lab    _PoolIsEmpty &pool
&lab    lda &pool+POOL_ACTIVE
        beq @pie_yes
        lda #0
        bra @pie_done
@pie_yes
        lda #1
@pie_done
        MEND


