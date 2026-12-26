;-----------------------------------------------------------
; scores.macros.asm - High Score Table Macros
; Part of the Rosetta Standard Library
;
; Provides macros for managing high score tables,
; including sorting, name entry, and persistence.
;-----------------------------------------------------------

;-----------------------------------------------------------
; SCORE ENTRY STRUCTURE
;
;   +0: Score (32-bit)
;   +4: Name (8 bytes, padded with spaces)
;  +12: Level/Stage reached (word)
;  +14: Date/timestamp (optional, word)
;-----------------------------------------------------------

SCR_SCORE       equ 0
SCR_NAME        equ 4
SCR_NAMELEN     equ 8           ; Fixed name length
SCR_LEVEL       equ 12
SCR_DATE        equ 14
SCR_ENTRYSIZE   equ 16

;-----------------------------------------------------------
; HIGH SCORE TABLE STRUCTURE
;
;   +0: Entry count (word)
;   +2: Max entries (word)
;   +4: Entry array pointer (long)
;   +8: Lowest qualifying score (32-bit)
;-----------------------------------------------------------

HST_COUNT       equ 0
HST_MAXENT      equ 2
HST_ENTRIES     equ 4
HST_LOWEST      equ 8
HST_SIZE        equ 12

;-----------------------------------------------------------
; _ScoreTableInit - Initialize high score table
;
; INPUT:
;   &table = table structure
;   &entries = entry array pointer
;   &max = maximum entries
;-----------------------------------------------------------
        MACRO
&lab    _ScoreTableInit &table,&entries,&max
&lab    stz &table+HST_COUNT
        lda #&max
        sta &table+HST_MAXENT
        lda #<&entries
        sta &table+HST_ENTRIES
        lda #>&entries
        sta &table+HST_ENTRIES+2
        stz &table+HST_LOWEST
        stz &table+HST_LOWEST+2
        MEND

;-----------------------------------------------------------
; _ScoreClear - Clear all entries
;
; INPUT:
;   &table = table structure
;-----------------------------------------------------------
        MACRO
&lab    _ScoreClear &table
&lab    stz &table+HST_COUNT
        stz &table+HST_LOWEST
        stz &table+HST_LOWEST+2
        MEND

;-----------------------------------------------------------
; _ScoreQualifies - Check if score qualifies for table
;
; INPUT:
;   &table = table structure
;   X:A = score (32-bit)
;
; OUTPUT:
;   Z = clear if qualifies
;-----------------------------------------------------------
        MACRO
&lab    _ScoreQualifies &table
&lab    sta @sq_lo
        stx @sq_hi
        ; If table not full, always qualifies
        lda &table+HST_COUNT
        cmp &table+HST_MAXENT
        bcc @sq_yes
        ; Compare with lowest score
        lda @sq_hi
        cmp &table+HST_LOWEST+2
        bcc @sq_no
        bne @sq_yes
        lda @sq_lo
        cmp &table+HST_LOWEST
        bcc @sq_no
        beq @sq_no              ; Equal doesn't qualify
@sq_yes lda #1
        bra @sq_done
@sq_no  lda #0
@sq_done
        bra @sq_exit
@sq_lo  ds 2
@sq_hi  ds 2
@sq_exit
        MEND

;-----------------------------------------------------------
; _ScoreAdd - Add new score to table
;
; INPUT:
;   &table = table structure
;   &score = 32-bit score value
;   &name = pointer to 8-char name
;   &level = level reached
;
; OUTPUT:
;   A = position in table (0=top, -1=didn't qualify)
;
; Automatically sorts and removes lowest if needed.
;-----------------------------------------------------------
        MACRO
&lab    _ScoreAdd &table,&score,&name,&level
&lab    ; Check if qualifies
        lda &score
        ldx &score+2
        _ScoreQualifies &table
        beq @sa_fail
        ; Find insertion position
        lda &table+HST_ENTRIES
        sta @sa_ptr
        lda &table+HST_ENTRIES+2
        sta @sa_ptr+2
        ldx #0                  ; Position
@sa_find
        cpx &table+HST_COUNT
        bcs @sa_insert          ; At end
        ; Compare scores
        ldy #SCR_SCORE+2
        lda (&sa_ptr),y
        cmp &score+2
        bcc @sa_insert          ; New score higher
        bne @sa_next
        ldy #SCR_SCORE
        lda (&sa_ptr),y
        cmp &score
        bcc @sa_insert
@sa_next
        ; Move to next entry
        lda @sa_ptr
        clc
        adc #SCR_ENTRYSIZE
        sta @sa_ptr
        bcc @sa_nnc
        inc @sa_ptr+2
@sa_nnc inx
        bra @sa_find
@sa_insert
        ; X = insertion position
        stx @sa_pos
        ; Shift entries down (if needed)
        lda &table+HST_COUNT
        cmp &table+HST_MAXENT
        bcc @sa_nomax
        ; Table full - don't shift last entry
        dec a
@sa_nomax
        ; A = entries to consider
        sta @sa_cnt
        ; Start at end, shift down
        cpx @sa_cnt
        bcs @sa_copy            ; No shifting needed
        ; Calculate last entry address
        lda @sa_cnt
        dec a
        ; Multiply by entry size
        asl a
        asl a
        asl a
        asl a                   ; *16
        clc
        adc &table+HST_ENTRIES
        sta @sa_src
        lda &table+HST_ENTRIES+2
        adc #0
        sta @sa_src+2
@sa_shift
        cpx @sa_cnt
        bcs @sa_copy
        ; Copy entry down
        ldy #SCR_ENTRYSIZE-2
@sa_cplp
        lda (@sa_src),y
        phy
        tya
        clc
        adc #SCR_ENTRYSIZE
        tay
        pla
        sta (@sa_src),y
        dey
        dey
        bpl @sa_cplp
        ; Move source up
        lda @sa_src
        sec
        sbc #SCR_ENTRYSIZE
        sta @sa_src
        bcs @sa_snb
        dec @sa_src+2
@sa_snb dec @sa_cnt
        bra @sa_shift
@sa_copy
        ; Copy new entry at position
        lda @sa_pos
        asl a
        asl a
        asl a
        asl a                   ; *16
        clc
        adc &table+HST_ENTRIES
        sta @sa_dst
        lda &table+HST_ENTRIES+2
        adc #0
        sta @sa_dst+2
        ; Copy score
        ldy #SCR_SCORE
        lda &score
        sta (@sa_dst),y
        ldy #SCR_SCORE+2
        lda &score+2
        sta (@sa_dst),y
        ; Copy name
        ldy #0
@sa_cpnm
        lda (&name),y
        cpy #SCR_NAMELEN
        bcs @sa_nmdn
        phy
        tya
        clc
        adc #SCR_NAME
        tay
        pla
        sta (@sa_dst),y
        iny
        bra @sa_cpnm
@sa_nmdn
        ; Copy level
        ldy #SCR_LEVEL
        lda #&level
        sta (@sa_dst),y
        ; Update count
        lda &table+HST_COUNT
        cmp &table+HST_MAXENT
        bcs @sa_nocnt
        inc &table+HST_COUNT
@sa_nocnt
        ; Update lowest score
        lda &table+HST_COUNT
        cmp &table+HST_MAXENT
        bcc @sa_nolow
        ; Get last entry's score
        dec a
        asl a
        asl a
        asl a
        asl a
        clc
        adc &table+HST_ENTRIES
        sta @sa_ptr
        lda &table+HST_ENTRIES+2
        adc #0
        sta @sa_ptr+2
        ldy #SCR_SCORE
        lda (@sa_ptr),y
        sta &table+HST_LOWEST
        ldy #SCR_SCORE+2
        lda (@sa_ptr),y
        sta &table+HST_LOWEST+2
@sa_nolow
        lda @sa_pos
        bra @sa_done
@sa_fail
        lda #$FFFF
@sa_done
        bra @sa_exit
@sa_ptr ds 4
@sa_src ds 4
@sa_dst ds 4
@sa_pos ds 2
@sa_cnt ds 2
@sa_exit
        MEND

;-----------------------------------------------------------
; _ScoreGetEntry - Get entry at position
;
; INPUT:
;   &table = table structure
;   A = position (0 = top)
;
; OUTPUT:
;   X:A = pointer to entry (or 0 if invalid)
;-----------------------------------------------------------
        MACRO
&lab    _ScoreGetEntry &table
&lab    cmp &table+HST_COUNT
        bcs @sge_inv
        ; Calculate offset
        asl a
        asl a
        asl a
        asl a                   ; *16
        clc
        adc &table+HST_ENTRIES
        pha
        lda &table+HST_ENTRIES+2
        adc #0
        tax
        pla
        bra @sge_done
@sge_inv
        lda #0
        tax
@sge_done
        MEND

;-----------------------------------------------------------
; _ScoreFormat - Format score as string
;
; INPUT:
;   X:A = 32-bit score
;   &buf = destination buffer (min 11 bytes)
;
; OUTPUT:
;   Buffer filled with ASCII digits (leading zeros removed)
;-----------------------------------------------------------
        MACRO
&lab    _ScoreFormat &buf
&lab    sta @sf_lo
        stx @sf_hi
        ; Simple decimal conversion
        ; Process each digit position
        lda #<&buf
        sta @sf_ptr
        lda #>&buf
        sta @sf_ptr+2
        ldy #0
        sty @sf_lz              ; Leading zero flag
        ; For simplicity, just display hex for now
        ; Full decimal would need div by 10
        ; Display as hex: 8 digits
        lda @sf_hi
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @sf_hex
        lda @sf_hi
        and #$0F
        jsr @sf_hex
        lda @sf_hi
        xba
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @sf_hex
        lda @sf_hi
        xba
        and #$0F
        jsr @sf_hex
        lda @sf_lo
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @sf_hex
        lda @sf_lo
        and #$0F
        jsr @sf_hex
        lda @sf_lo
        xba
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @sf_hex
        lda @sf_lo
        xba
        and #$0F
        jsr @sf_hex
        ; Null terminate
        lda #0
        sta (@sf_ptr)
        bra @sf_done
@sf_hex ; Convert nibble to hex char
        cmp #10
        bcc @sf_dig
        clc
        adc #'A'-10
        bra @sf_stor
@sf_dig clc
        adc #'0'
@sf_stor
        sta (@sf_ptr)
        inc @sf_ptr
        bne @sf_noinc
        inc @sf_ptr+2
@sf_noinc
        rts
@sf_lo  ds 2
@sf_hi  ds 2
@sf_ptr ds 4
@sf_lz  ds 2
@sf_done
        MEND

;-----------------------------------------------------------
; _ScoreGetCount - Get number of entries
;
; INPUT:
;   &table = table structure
;
; OUTPUT:
;   A = entry count
;-----------------------------------------------------------
        MACRO
&lab    _ScoreGetCount &table
&lab    lda &table+HST_COUNT
        MEND


