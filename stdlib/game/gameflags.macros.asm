;-----------------------------------------------------------
; gameflags.macros.asm - Game Flags and Conditions
; Part of the Rosetta Standard Library
;
; Provides game state flag management:
; - Named boolean flags
; - Integer counters
; - Conditional checks
; - Flag groups
;-----------------------------------------------------------

;-----------------------------------------------------------
; FLAG ENTRY STRUCTURE
;
;   +0: ID (word)
;   +2: Value (word)
;   +4: Min value (word, for counters)
;   +6: Max value (word)
;   +8: Flags (word)
;-----------------------------------------------------------

GFLAG_ID        equ 0
GFLAG_VALUE     equ 2
GFLAG_MIN       equ 4
GFLAG_MAX       equ 6
GFLAG_FLAGS     equ 8
GFLAG_SIZE      equ 10

; Flag entry flags
GFLAGF_ACTIVE   equ $0001
GFLAGF_PERSIST  equ $0002       ; Save with game
GFLAGF_COUNTER  equ $0004       ; Is a counter, not boolean
GFLAGF_LOCKED   equ $0008       ; Cannot be changed

;-----------------------------------------------------------
; CONDITION STRUCTURE (for compound conditions)
;
;   +0: Flag ID (word)
;   +2: Operator (word)
;   +4: Operand (word)
;   +6: Logic (word, AND/OR with next)
;-----------------------------------------------------------

COND_FLAGID     equ 0
COND_OP         equ 2
COND_OPERAND    equ 4
COND_LOGIC      equ 6
COND_SIZE       equ 8

; Operators
CONDOP_EQ       equ 0           ; ==
CONDOP_NE       equ 1           ; !=
CONDOP_LT       equ 2           ; <
CONDOP_LE       equ 3           ; <=
CONDOP_GT       equ 4           ; >
CONDOP_GE       equ 5           ; >=
CONDOP_SET      equ 6           ; Flag is set (non-zero)
CONDOP_CLEAR    equ 7           ; Flag is clear (zero)

; Logic operators
CONDLOG_END     equ 0           ; End of conditions
CONDLOG_AND     equ 1
CONDLOG_OR      equ 2

;-----------------------------------------------------------
; FLAG MANAGER STRUCTURE
;
;   +0: Flags pointer (long)
;   +4: Max flags (word)
;   +6: Flag count (word)
;   +8: Change callback (long)
;  +12: Flags (word)
;-----------------------------------------------------------

GFLAGMGR_FLAGS  equ 0
GFLAGMGR_MAX    equ 4
GFLAGMGR_COUNT  equ 6
GFLAGMGR_CHGCB  equ 8
GFLAGMGR_MFLAGS equ 12
GFLAGMGR_SIZE   equ 14

;-----------------------------------------------------------
; _GameFlagsInit - Initialize flag manager
;
; INPUT:
;   &mgr = manager structure
;   &flags = flag array
;   &max = max flags
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagsInit &mgr,&flags,&max
&lab    lda #<&flags
        sta &mgr+GFLAGMGR_FLAGS
        lda #>&flags
        sta &mgr+GFLAGMGR_FLAGS+2
        lda #&max
        sta &mgr+GFLAGMGR_MAX
        stz &mgr+GFLAGMGR_COUNT
        stz &mgr+GFLAGMGR_CHGCB
        stz &mgr+GFLAGMGR_CHGCB+2
        lda #1
        sta &mgr+GFLAGMGR_MFLAGS
        ; Clear flags
        lda #&max
        sta @gfi_cnt
        ldy #0
@gfi_loop
        lda #0
        sta [&mgr+GFLAGMGR_FLAGS],y     ; ID
        iny
        iny
        sta [&mgr+GFLAGMGR_FLAGS],y     ; Value
        iny
        iny
        sta [&mgr+GFLAGMGR_FLAGS],y     ; Min
        iny
        iny
        lda #$FFFF
        sta [&mgr+GFLAGMGR_FLAGS],y     ; Max
        iny
        iny
        lda #0
        sta [&mgr+GFLAGMGR_FLAGS],y     ; Flags
        iny
        iny
        dec @gfi_cnt
        bne @gfi_loop
        bra @gfi_exit
@gfi_cnt ds 2
@gfi_exit
        MEND

;-----------------------------------------------------------
; _GameFlagSet - Set a flag value
;
; INPUT:
;   &mgr = manager structure
;   A = flag ID
;   X = value
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagSet &mgr
&lab    sta @gfs_id
        stx @gfs_val
        ; Find or create flag
        jsr @gfs_find
        lda @gfs_slot
        cmp #$FFFF
        beq @gfs_done
        ; Check locked
        tya
        clc
        adc #GFLAG_FLAGS
        tay
        lda [&mgr+GFLAGMGR_FLAGS],y
        and #GFLAGF_LOCKED
        bne @gfs_done
        ; Set value
        ldy @gfs_off
        iny
        iny
        lda @gfs_val
        sta [&mgr+GFLAGMGR_FLAGS],y
        ; Call callback
        lda &mgr+GFLAGMGR_CHGCB+2
        ora &mgr+GFLAGMGR_CHGCB
        beq @gfs_done
        ldx @gfs_val
        lda @gfs_id
        jsr @gfs_cb
@gfs_done
        bra @gfs_exit
@gfs_find
        ; Find flag by ID or empty slot
        lda &mgr+GFLAGMGR_MAX
        sta @gfs_cnt
        ldy #0
        ldx #0
        lda #$FFFF
        sta @gfs_empty
@gfs_floop
        sty @gfs_off
        stx @gfs_idx
        ; Check active
        tya
        clc
        adc #GFLAG_FLAGS
        tay
        lda [&mgr+GFLAGMGR_FLAGS],y
        and #GFLAGF_ACTIVE
        beq @gfs_chkempty
        ; Check ID
        ldy @gfs_off
        lda [&mgr+GFLAGMGR_FLAGS],y
        cmp @gfs_id
        beq @gfs_ffound
        bra @gfs_fnext
@gfs_chkempty
        lda @gfs_empty
        cmp #$FFFF
        bne @gfs_fnext
        lda @gfs_idx
        sta @gfs_empty
        lda @gfs_off
        sta @gfs_emptyoff
@gfs_fnext
        ldy @gfs_off
        tya
        clc
        adc #GFLAG_SIZE
        tay
        ldx @gfs_idx
        inx
        dec @gfs_cnt
        bne @gfs_floop
        ; Not found, use empty
        lda @gfs_empty
        cmp #$FFFF
        beq @gfs_fret
        sta @gfs_slot
        lda @gfs_emptyoff
        sta @gfs_off
        tay
        ; Initialize new flag
        lda @gfs_id
        sta [&mgr+GFLAGMGR_FLAGS],y
        tya
        clc
        adc #GFLAG_FLAGS
        tay
        lda #GFLAGF_ACTIVE
        sta [&mgr+GFLAGMGR_FLAGS],y
        inc &mgr+GFLAGMGR_COUNT
        ldy @gfs_off
        rts
@gfs_ffound
        lda @gfs_idx
        sta @gfs_slot
@gfs_fret
        rts
@gfs_cb jml [&mgr+GFLAGMGR_CHGCB]
@gfs_exit
        bra @gfs_end
@gfs_id ds 2
@gfs_val ds 2
@gfs_cnt ds 2
@gfs_off ds 2
@gfs_idx ds 2
@gfs_slot ds 2
@gfs_empty ds 2
@gfs_emptyoff ds 2
@gfs_end
        MEND

;-----------------------------------------------------------
; _GameFlagGet - Get a flag value
;
; INPUT:
;   &mgr = manager structure
;   A = flag ID
;
; OUTPUT:
;   A = value (0 if not found)
;   C = set if found
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagGet &mgr
&lab    sta @gfg_id
        ; Find flag
        lda &mgr+GFLAGMGR_MAX
        sta @gfg_cnt
        ldy #0
@gfg_loop
        sty @gfg_off
        ; Check active
        tya
        clc
        adc #GFLAG_FLAGS
        tay
        lda [&mgr+GFLAGMGR_FLAGS],y
        and #GFLAGF_ACTIVE
        beq @gfg_next
        ; Check ID
        ldy @gfg_off
        lda [&mgr+GFLAGMGR_FLAGS],y
        cmp @gfg_id
        bne @gfg_next
        ; Found
        iny
        iny
        lda [&mgr+GFLAGMGR_FLAGS],y
        sec
        bra @gfg_done
@gfg_next
        ldy @gfg_off
        tya
        clc
        adc #GFLAG_SIZE
        tay
        dec @gfg_cnt
        bne @gfg_loop
        ; Not found
        lda #0
        clc
@gfg_done
        bra @gfg_exit
@gfg_id ds 2
@gfg_cnt ds 2
@gfg_off ds 2
@gfg_exit
        MEND

;-----------------------------------------------------------
; _GameFlagIncrement - Increment a counter flag
;
; INPUT:
;   &mgr = manager structure
;   A = flag ID
;   X = amount (default 1 if 0)
;
; OUTPUT:
;   A = new value
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagIncrement &mgr
&lab    sta @gfinc_id
        cpx #0
        bne @gfinc_hasamt
        ldx #1
@gfinc_hasamt
        stx @gfinc_amt
        ; Get current
        _GameFlagGet &mgr
        clc
        adc @gfinc_amt
        tax
        lda @gfinc_id
        _GameFlagSet &mgr
        lda @gfinc_amt
        bra @gfinc_exit
@gfinc_id ds 2
@gfinc_amt ds 2
@gfinc_exit
        MEND

;-----------------------------------------------------------
; _GameFlagCheck - Check a condition
;
; INPUT:
;   &mgr = manager structure
;   A = flag ID
;   X = operator (CONDOP_xxx)
;   Y = operand
;
; OUTPUT:
;   C = set if condition true
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagCheck &mgr
&lab    sta @gfc_id
        stx @gfc_op
        sty @gfc_opnd
        ; Get flag value
        _GameFlagGet &mgr
        sta @gfc_val
        ; Apply operator
        lda @gfc_op
        cmp #CONDOP_EQ
        beq @gfc_eq
        cmp #CONDOP_NE
        beq @gfc_ne
        cmp #CONDOP_LT
        beq @gfc_lt
        cmp #CONDOP_LE
        beq @gfc_le
        cmp #CONDOP_GT
        beq @gfc_gt
        cmp #CONDOP_GE
        beq @gfc_ge
        cmp #CONDOP_SET
        beq @gfc_set
        cmp #CONDOP_CLEAR
        beq @gfc_clear
        clc
        bra @gfc_done
@gfc_eq lda @gfc_val
        cmp @gfc_opnd
        beq @gfc_true
        clc
        bra @gfc_done
@gfc_ne lda @gfc_val
        cmp @gfc_opnd
        bne @gfc_true
        clc
        bra @gfc_done
@gfc_lt lda @gfc_val
        cmp @gfc_opnd
        bcc @gfc_true
        clc
        bra @gfc_done
@gfc_le lda @gfc_val
        cmp @gfc_opnd
        bcc @gfc_true
        beq @gfc_true
        clc
        bra @gfc_done
@gfc_gt lda @gfc_opnd
        cmp @gfc_val
        bcc @gfc_true
        clc
        bra @gfc_done
@gfc_ge lda @gfc_opnd
        cmp @gfc_val
        bcc @gfc_true
        beq @gfc_true
        clc
        bra @gfc_done
@gfc_set
        lda @gfc_val
        bne @gfc_true
        clc
        bra @gfc_done
@gfc_clear
        lda @gfc_val
        beq @gfc_true
        clc
        bra @gfc_done
@gfc_true
        sec
@gfc_done
        bra @gfc_exit
@gfc_id ds 2
@gfc_op ds 2
@gfc_opnd ds 2
@gfc_val ds 2
@gfc_exit
        MEND

;-----------------------------------------------------------
; _GameFlagClear - Clear a flag (set to 0)
;
; INPUT:
;   &mgr = manager structure
;   A = flag ID
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagClear &mgr
&lab    ldx #0
        _GameFlagSet &mgr
        MEND

;-----------------------------------------------------------
; _GameFlagToggle - Toggle a boolean flag
;
; INPUT:
;   &mgr = manager structure
;   A = flag ID
;
; OUTPUT:
;   A = new value
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagToggle &mgr
&lab    sta @gft_id
        _GameFlagGet &mgr
        eor #$0001
        tax
        lda @gft_id
        _GameFlagSet &mgr
        txa
        bra @gft_exit
@gft_id ds 2
@gft_exit
        MEND

;-----------------------------------------------------------
; _GameFlagSetCallback - Set change callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=flag ID, X=new value)
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+GFLAGMGR_CHGCB
        lda #>&callback
        sta &mgr+GFLAGMGR_CHGCB+2
        MEND

;-----------------------------------------------------------
; _GameFlagsReset - Reset all flags
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _GameFlagsReset &mgr
&lab    lda &mgr+GFLAGMGR_MAX
        sta @gfr_cnt
        ldy #GFLAG_FLAGS
@gfr_loop
        lda #0
        sta [&mgr+GFLAGMGR_FLAGS],y
        tya
        clc
        adc #GFLAG_SIZE
        tay
        dec @gfr_cnt
        bne @gfr_loop
        stz &mgr+GFLAGMGR_COUNT
        bra @gfr_exit
@gfr_cnt ds 2
@gfr_exit
        MEND




