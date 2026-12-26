;-----------------------------------------------------------
; recycler.macros.asm - Object Recycling Pool
; Part of the Rosetta Standard Library
;
; Provides efficient object reuse:
; - Fixed-size object pools
; - Fast allocation/deallocation
; - Iteration over active objects
; - Defragmentation support
;-----------------------------------------------------------

;-----------------------------------------------------------
; POOL HEADER STRUCTURE
;
;   +0: Objects pointer (long)
;   +4: Object size (word)
;   +6: Max objects (word)
;   +8: Active count (word)
;  +10: Free list head (word, index, $FFFF=empty)
;  +12: Active list head (word, index)
;  +14: Object flags offset (word, within object)
;  +16: Init callback (long)
;  +20: Reset callback (long)
;  +24: Flags (word)
;-----------------------------------------------------------

POOL_OBJECTS    equ 0
POOL_OBJSIZE    equ 4
POOL_MAX        equ 6
POOL_ACTIVE     equ 8
POOL_FREEHEAD   equ 10
POOL_ACTHEAD    equ 12
POOL_FLAGOFF    equ 14
POOL_INITCB     equ 16
POOL_RESETCB    equ 20
POOL_FLAGS      equ 24
POOL_SIZE       equ 26

; Pool flags
POOLF_ACTIVE    equ $0001

; Object must have these fields at offset 0:
;   +0: Flags (word) - POBJF_xxx
;   +2: Next (word) - index of next in list
POBJ_FLAGS      equ 0
POBJ_NEXT       equ 2

; Object flags
POBJF_ACTIVE    equ $0001       ; Object is in use
POBJF_DIRTY     equ $0002       ; Needs update

;-----------------------------------------------------------
; _PoolInit - Initialize object pool
;
; INPUT:
;   &pool = pool structure
;   &objects = object array
;   &objsize = size of each object
;   &max = max objects
;   &flagoff = offset to flags field in object (usually 0)
;-----------------------------------------------------------
        MACRO
&lab    _PoolInit &pool,&objects,&objsize,&max,&flagoff
&lab    lda #<&objects
        sta &pool+POOL_OBJECTS
        lda #>&objects
        sta &pool+POOL_OBJECTS+2
        lda #&objsize
        sta &pool+POOL_OBJSIZE
        lda #&max
        sta &pool+POOL_MAX
        stz &pool+POOL_ACTIVE
        stz &pool+POOL_FREEHEAD         ; First free is 0
        lda #$FFFF
        sta &pool+POOL_ACTHEAD          ; No active
        lda #&flagoff
        sta &pool+POOL_FLAGOFF
        stz &pool+POOL_INITCB
        stz &pool+POOL_INITCB+2
        stz &pool+POOL_RESETCB
        stz &pool+POOL_RESETCB+2
        lda #POOLF_ACTIVE
        sta &pool+POOL_FLAGS
        ; Build free list
        lda #&max
        dec a
        sta @pi_last
        lda #&max
        sta @pi_cnt
        ldy #0
        ldx #0
@pi_loop
        sty @pi_off
        stx @pi_idx
        ; Set flags to 0 (inactive)
        lda #0
        sta [&pool+POOL_OBJECTS],y
        ; Set next pointer
        iny
        iny
        inx
        cpx @pi_last
        bcs @pi_term
        txa
        sta [&pool+POOL_OBJECTS],y
        bra @pi_next
@pi_term
        lda #$FFFF              ; End of list
        sta [&pool+POOL_OBJECTS],y
@pi_next
        ldy @pi_off
        tya
        clc
        adc #&objsize
        tay
        ldx @pi_idx
        inx
        dec @pi_cnt
        bne @pi_loop
        bra @pi_exit
@pi_last ds 2
@pi_cnt ds 2
@pi_off ds 2
@pi_idx ds 2
@pi_exit
        MEND

;-----------------------------------------------------------
; _PoolAlloc - Allocate an object
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   A = object index ($FFFF if full)
;   Y = object offset in array
;-----------------------------------------------------------
        MACRO
&lab    _PoolAlloc &pool
&lab    ; Check free list
        lda &pool+POOL_FREEHEAD
        cmp #$FFFF
        beq @pa_full
        sta @pa_idx
        ; Calculate offset
        lda &pool+POOL_OBJSIZE
        sta @pa_size
        lda @pa_idx
        ; Multiply index by size
        stz @pa_off
        ldx #16
@pa_mul
        lsr a
        bcc @pa_mnext
        pha
        lda @pa_off
        clc
        adc @pa_size
        sta @pa_off
        pla
@pa_mnext
        asl @pa_size
        dex
        bne @pa_mul
        ; Get object
        ldy @pa_off
        ; Get next free
        iny
        iny
        lda [&pool+POOL_OBJECTS],y
        sta &pool+POOL_FREEHEAD
        ; Set object as active
        ldy @pa_off
        lda #POBJF_ACTIVE
        sta [&pool+POOL_OBJECTS],y
        ; Add to active list
        iny
        iny
        lda &pool+POOL_ACTHEAD
        sta [&pool+POOL_OBJECTS],y      ; Next = old head
        lda @pa_idx
        sta &pool+POOL_ACTHEAD
        inc &pool+POOL_ACTIVE
        ; Call init callback
        lda &pool+POOL_INITCB+2
        ora &pool+POOL_INITCB
        beq @pa_ret
        ldy @pa_off
        lda @pa_idx
        jsr @pa_init
@pa_ret
        ldy @pa_off
        lda @pa_idx
        bra @pa_done
@pa_full
        ldy #$FFFF
@pa_done
        bra @pa_exit
@pa_init
        jml [&pool+POOL_INITCB]
@pa_exit
        bra @pa_end
@pa_idx ds 2
@pa_off ds 2
@pa_size ds 2
@pa_end
        MEND

;-----------------------------------------------------------
; _PoolFree - Free an object
;
; INPUT:
;   &pool = pool structure
;   A = object index
;-----------------------------------------------------------
        MACRO
&lab    _PoolFree &pool
&lab    sta @pf_idx
        ; Calculate offset
        lda &pool+POOL_OBJSIZE
        sta @pf_size
        lda @pf_idx
        stz @pf_off
        ldx #16
@pf_mul
        lsr a
        bcc @pf_mnext
        pha
        lda @pf_off
        clc
        adc @pf_size
        sta @pf_off
        pla
@pf_mnext
        asl @pf_size
        dex
        bne @pf_mul
        ; Call reset callback
        lda &pool+POOL_RESETCB+2
        ora &pool+POOL_RESETCB
        beq @pf_deact
        ldy @pf_off
        lda @pf_idx
        jsr @pf_reset
@pf_deact
        ; Clear active flag
        ldy @pf_off
        lda #0
        sta [&pool+POOL_OBJECTS],y
        ; Add to free list
        iny
        iny
        lda &pool+POOL_FREEHEAD
        sta [&pool+POOL_OBJECTS],y
        lda @pf_idx
        sta &pool+POOL_FREEHEAD
        ; Remove from active list (simplified - rebuild)
        dec &pool+POOL_ACTIVE
        ; Rebuild active list
        lda #$FFFF
        sta &pool+POOL_ACTHEAD
        lda &pool+POOL_MAX
        sta @pf_cnt
        ldy #0
        ldx #0
@pf_rebuild
        sty @pf_off2
        stx @pf_idx2
        lda [&pool+POOL_OBJECTS],y
        and #POBJF_ACTIVE
        beq @pf_rnext
        ; Add to active list
        iny
        iny
        lda &pool+POOL_ACTHEAD
        sta [&pool+POOL_OBJECTS],y
        lda @pf_idx2
        sta &pool+POOL_ACTHEAD
@pf_rnext
        ldy @pf_off2
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        ldx @pf_idx2
        inx
        dec @pf_cnt
        bne @pf_rebuild
        bra @pf_exit
@pf_reset
        jml [&pool+POOL_RESETCB]
@pf_exit
        bra @pf_end
@pf_idx ds 2
@pf_off ds 2
@pf_size ds 2
@pf_cnt ds 2
@pf_off2 ds 2
@pf_idx2 ds 2
@pf_end
        MEND

;-----------------------------------------------------------
; _PoolGetObject - Get object pointer by index
;
; INPUT:
;   &pool = pool structure
;   A = object index
;
; OUTPUT:
;   Y = object offset
;   C = set if valid and active
;-----------------------------------------------------------
        MACRO
&lab    _PoolGetObject &pool
&lab    sta @pgo_idx
        cmp &pool+POOL_MAX
        bcs @pgo_invalid
        ; Calculate offset
        lda &pool+POOL_OBJSIZE
        sta @pgo_size
        lda @pgo_idx
        stz @pgo_off
        ldx #16
@pgo_mul
        lsr a
        bcc @pgo_mnext
        pha
        lda @pgo_off
        clc
        adc @pgo_size
        sta @pgo_off
        pla
@pgo_mnext
        asl @pgo_size
        dex
        bne @pgo_mul
        ; Check active
        ldy @pgo_off
        lda [&pool+POOL_OBJECTS],y
        and #POBJF_ACTIVE
        beq @pgo_invalid
        sec
        bra @pgo_done
@pgo_invalid
        ldy #$FFFF
        clc
@pgo_done
        bra @pgo_exit
@pgo_idx ds 2
@pgo_off ds 2
@pgo_size ds 2
@pgo_exit
        MEND

;-----------------------------------------------------------
; _PoolForEach - Iterate over active objects
;
; INPUT:
;   &pool = pool structure
;   &callback = callback (A=index, Y=offset)
;
; Callback should preserve Y if it needs the offset.
;-----------------------------------------------------------
        MACRO
&lab    _PoolForEach &pool,&callback
&lab    lda &pool+POOL_ACTIVE
        beq @pfe_done
        lda &pool+POOL_MAX
        sta @pfe_cnt
        ldy #0
        ldx #0
@pfe_loop
        sty @pfe_off
        stx @pfe_idx
        ; Check active
        lda [&pool+POOL_OBJECTS],y
        and #POBJF_ACTIVE
        beq @pfe_next
        ; Call callback
        lda @pfe_idx
        jsr @pfe_cb
@pfe_next
        ldy @pfe_off
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        ldx @pfe_idx
        inx
        dec @pfe_cnt
        bne @pfe_loop
@pfe_done
        bra @pfe_exit
@pfe_cb ldy @pfe_off
        jml &callback
@pfe_exit
        bra @pfe_end
@pfe_cnt ds 2
@pfe_off ds 2
@pfe_idx ds 2
@pfe_end
        MEND

;-----------------------------------------------------------
; _PoolGetCount - Get active object count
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
; _PoolSetCallbacks - Set init/reset callbacks
;
; INPUT:
;   &pool = pool structure
;   &initcb = init callback (A=index, Y=offset)
;   &resetcb = reset callback
;-----------------------------------------------------------
        MACRO
&lab    _PoolSetCallbacks &pool,&initcb,&resetcb
&lab    lda #<&initcb
        sta &pool+POOL_INITCB
        lda #>&initcb
        sta &pool+POOL_INITCB+2
        lda #<&resetcb
        sta &pool+POOL_RESETCB
        lda #>&resetcb
        sta &pool+POOL_RESETCB+2
        MEND

;-----------------------------------------------------------
; _PoolClear - Free all objects
;
; INPUT:
;   &pool = pool structure
;-----------------------------------------------------------
        MACRO
&lab    _PoolClear &pool
&lab    lda &pool+POOL_MAX
        sta @pc_cnt
        ldy #0
        ldx #0
@pc_loop
        sty @pc_off
        stx @pc_idx
        ; Clear flags
        lda #0
        sta [&pool+POOL_OBJECTS],y
        ; Set next in free list
        iny
        iny
        inx
        cpx &pool+POOL_MAX
        bcs @pc_term
        txa
        sta [&pool+POOL_OBJECTS],y
        bra @pc_next
@pc_term
        lda #$FFFF
        sta [&pool+POOL_OBJECTS],y
@pc_next
        ldy @pc_off
        tya
        clc
        adc &pool+POOL_OBJSIZE
        tay
        ldx @pc_idx
        inx
        dec @pc_cnt
        bne @pc_loop
        ; Reset pool state
        stz &pool+POOL_FREEHEAD
        lda #$FFFF
        sta &pool+POOL_ACTHEAD
        stz &pool+POOL_ACTIVE
        bra @pc_exit
@pc_cnt ds 2
@pc_off ds 2
@pc_idx ds 2
@pc_exit
        MEND




