;-----------------------------------------------------------
; leaderboard.macros.asm - Leaderboard/Rankings System
; Part of the Rosetta Standard Library
;
; Provides ranking and leaderboard:
; - Sorted score entries
; - Multiple categories
; - Entry insertion
; - Rank lookup
;-----------------------------------------------------------

;-----------------------------------------------------------
; LEADERBOARD ENTRY STRUCTURE
;
;   +0: Score (long, 32-bit)
;   +4: Name pointer (long)
;   +8: Date (word, packed)
;  +10: Level (word)
;  +12: Flags (word)
;-----------------------------------------------------------

LBENT_SCORE     equ 0
LBENT_NAME      equ 4
LBENT_DATE      equ 8
LBENT_LEVEL     equ 10
LBENT_FLAGS     equ 12
LBENT_SIZE      equ 14

; Entry flags
LBENTF_VALID    equ $0001
LBENTF_NEW      equ $0002       ; New entry (highlight)
LBENTF_CURRENT  equ $0004       ; Current player

;-----------------------------------------------------------
; LEADERBOARD STRUCTURE
;
;   +0: Entry array pointer (long)
;   +4: Max entries (word)
;   +6: Current count (word)
;   +8: Sort order (word, 0=high-to-low, 1=low-to-high)
;  +10: Last insert rank (word, $FFFF if not ranked)
;-----------------------------------------------------------

LB_ENTRIES      equ 0
LB_MAXENT       equ 4
LB_COUNT        equ 6
LB_ORDER        equ 8
LB_LASTRANK     equ 10
LB_SIZE         equ 12

; Sort orders
LB_HIGHTOLOW    equ 0           ; Highest score at top
LB_LOWTOHIGH    equ 1           ; Lowest score at top (time trials)

;-----------------------------------------------------------
; _LeaderboardInit - Initialize leaderboard
;
; INPUT:
;   &lb = leaderboard structure
;   &entries = entry array
;   &max = maximum entries
;   &order = sort order (LB_HIGHTOLOW or LB_LOWTOHIGH)
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardInit &lb,&entries,&max,&order
&lab    lda #<&entries
        sta &lb+LB_ENTRIES
        lda #>&entries
        sta &lb+LB_ENTRIES+2
        lda #&max
        sta &lb+LB_MAXENT
        stz &lb+LB_COUNT
        lda #&order
        sta &lb+LB_ORDER
        lda #$FFFF
        sta &lb+LB_LASTRANK
        ; Clear entries
        lda #&max
        sta @lbi_cnt
        ldy #0
@lbi_loop
        lda #0
        sta [&lb+LB_ENTRIES],y  ; Clear flags
        tya
        clc
        adc #LBENT_SIZE
        tay
        dec @lbi_cnt
        bne @lbi_loop
        bra @lbi_exit
@lbi_cnt ds 2
@lbi_exit
        MEND

;-----------------------------------------------------------
; _LeaderboardInsert - Insert a score
;
; INPUT:
;   &lb = leaderboard structure
;   A:X = score (A=high word, X=low word)
;   Y = name pointer (must remain valid)
;
; OUTPUT:
;   A = rank (0-based, $FFFF if not ranked)
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardInsert &lb
&lab    sta @lbin_sh
        stx @lbin_sl
        sty @lbin_name
        ; Find insertion point
        lda &lb+LB_COUNT
        beq @lbin_first         ; Empty, insert at 0
        sta @lbin_max
        stz @lbin_rank
        ldy #0
@lbin_find
        sty @lbin_off
        ; Get entry score
        lda [&lb+LB_ENTRIES],y
        sta @lbin_esl
        iny
        iny
        lda [&lb+LB_ENTRIES],y
        sta @lbin_esh
        ; Compare based on sort order
        lda &lb+LB_ORDER
        bne @lbin_lowhi
        ; High-to-low: insert if new > entry
        lda @lbin_sh
        cmp @lbin_esh
        bcc @lbin_next          ; new < entry, keep looking
        bne @lbin_found         ; new > entry, insert here
        lda @lbin_sl
        cmp @lbin_esl
        bcc @lbin_next
        bra @lbin_found
@lbin_lowhi
        ; Low-to-high: insert if new < entry
        lda @lbin_sh
        cmp @lbin_esh
        bcc @lbin_found         ; new < entry, insert here
        bne @lbin_next          ; new > entry, keep looking
        lda @lbin_sl
        cmp @lbin_esl
        bcc @lbin_found
@lbin_next
        inc @lbin_rank
        ldy @lbin_off
        tya
        clc
        adc #LBENT_SIZE
        tay
        lda @lbin_rank
        cmp @lbin_max
        bcc @lbin_find
        ; Not better than any - check if room at end
        lda &lb+LB_COUNT
        cmp &lb+LB_MAXENT
        bcc @lbin_append
        ; No room
        lda #$FFFF
        sta &lb+LB_LASTRANK
        bra @lbin_done
@lbin_first
        stz @lbin_rank
        ldy #0
        bra @lbin_store
@lbin_found
        ; Shift entries down
        lda &lb+LB_COUNT
        cmp &lb+LB_MAXENT
        bcc @lbin_shift
        ; Already full, use max-1 as end
        lda &lb+LB_MAXENT
        dec a
        sta @lbin_max
@lbin_shift
        ; Shift from end to insertion point
        lda @lbin_max
        dec a
        bmi @lbin_store         ; No shift needed
        sta @lbin_idx
@lbin_sloop
        ; Calculate source offset
        lda @lbin_idx
        asl a                   ; *2
        sta @lbin_t
        asl a                   ; *4
        sta @lbin_t2
        asl a                   ; *8
        clc
        adc @lbin_t2            ; *12
        adc @lbin_t             ; *14 = LBENT_SIZE
        tay
        ; Copy to next position
        ldx #LBENT_SIZE/2
@lbin_copy
        lda [&lb+LB_ENTRIES],y
        phy
        tya
        clc
        adc #LBENT_SIZE
        tay
        pla
        sta [&lb+LB_ENTRIES],y
        dey
        dey
        dex
        bne @lbin_copy
        ; Next source
        dec @lbin_idx
        lda @lbin_idx
        cmp @lbin_rank
        bcs @lbin_sloop
        bra @lbin_store
@lbin_append
        lda &lb+LB_COUNT
        sta @lbin_rank
@lbin_store
        ; Calculate offset for rank
        lda @lbin_rank
        asl a
        sta @lbin_t
        asl a
        sta @lbin_t2
        asl a
        clc
        adc @lbin_t2
        adc @lbin_t
        tay
        ; Store score
        lda @lbin_sl
        sta [&lb+LB_ENTRIES],y
        iny
        iny
        lda @lbin_sh
        sta [&lb+LB_ENTRIES],y
        iny
        iny
        ; Store name pointer
        lda @lbin_name
        sta [&lb+LB_ENTRIES],y
        iny
        iny
        lda #0                  ; High byte of pointer
        sta [&lb+LB_ENTRIES],y
        iny
        iny
        ; Date = 0 for now
        lda #0
        sta [&lb+LB_ENTRIES],y
        iny
        iny
        ; Level = 0
        lda #0
        sta [&lb+LB_ENTRIES],y
        iny
        iny
        ; Flags
        lda #LBENTF_VALID+LBENTF_NEW
        sta [&lb+LB_ENTRIES],y
        ; Update count
        lda &lb+LB_COUNT
        cmp &lb+LB_MAXENT
        bcs @lbin_setrank
        inc &lb+LB_COUNT
@lbin_setrank
        lda @lbin_rank
        sta &lb+LB_LASTRANK
@lbin_done
        lda &lb+LB_LASTRANK
        bra @lbin_exit
@lbin_sh ds 2
@lbin_sl ds 2
@lbin_name ds 2
@lbin_rank ds 2
@lbin_off ds 2
@lbin_esl ds 2
@lbin_esh ds 2
@lbin_max ds 2
@lbin_idx ds 2
@lbin_t  ds 2
@lbin_t2 ds 2
@lbin_exit
        MEND

;-----------------------------------------------------------
; _LeaderboardGetRank - Get entry at rank
;
; INPUT:
;   &lb = leaderboard structure
;   A = rank (0-based)
;
; OUTPUT:
;   A:X = score (A=high, X=low)
;   Y = name pointer
;   C = set if valid
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardGetRank &lb
&lab    cmp &lb+LB_COUNT
        bcs @lgr_invalid
        ; Calculate offset
        asl a
        sta @lgr_t
        asl a
        sta @lgr_t2
        asl a
        clc
        adc @lgr_t2
        adc @lgr_t
        tay
        ; Get score
        lda [&lb+LB_ENTRIES],y
        sta @lgr_sl
        iny
        iny
        lda [&lb+LB_ENTRIES],y
        sta @lgr_sh
        iny
        iny
        ; Get name
        lda [&lb+LB_ENTRIES],y
        sta @lgr_name
        ; Return values
        ldy @lgr_name
        ldx @lgr_sl
        lda @lgr_sh
        sec
        bra @lgr_done
@lgr_invalid
        lda #0
        tax
        tay
        clc
@lgr_done
        bra @lgr_exit
@lgr_t   ds 2
@lgr_t2  ds 2
@lgr_sl  ds 2
@lgr_sh  ds 2
@lgr_name ds 2
@lgr_exit
        MEND

;-----------------------------------------------------------
; _LeaderboardFindRank - Find rank for a score
;
; INPUT:
;   &lb = leaderboard structure
;   A:X = score (A=high, X=low)
;
; OUTPUT:
;   A = rank (0-based, or count if not ranked)
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardFindRank &lb
&lab    sta @lfr_sh
        stx @lfr_sl
        lda &lb+LB_COUNT
        beq @lfr_zero
        sta @lfr_max
        stz @lfr_rank
        ldy #0
@lfr_loop
        ; Get entry score
        lda [&lb+LB_ENTRIES],y
        sta @lfr_esl
        iny
        iny
        lda [&lb+LB_ENTRIES],y
        sta @lfr_esh
        dey
        dey
        ; Compare based on order
        lda &lb+LB_ORDER
        bne @lfr_lowhi
        ; High-to-low
        lda @lfr_sh
        cmp @lfr_esh
        bcc @lfr_next
        bne @lfr_found
        lda @lfr_sl
        cmp @lfr_esl
        bcc @lfr_next
        bra @lfr_found
@lfr_lowhi
        ; Low-to-high
        lda @lfr_sh
        cmp @lfr_esh
        bcc @lfr_found
        bne @lfr_next
        lda @lfr_sl
        cmp @lfr_esl
        bcc @lfr_found
@lfr_next
        inc @lfr_rank
        tya
        clc
        adc #LBENT_SIZE
        tay
        lda @lfr_rank
        cmp @lfr_max
        bcc @lfr_loop
@lfr_found
        lda @lfr_rank
        bra @lfr_done
@lfr_zero
        lda #0
@lfr_done
        bra @lfr_exit
@lfr_sh  ds 2
@lfr_sl  ds 2
@lfr_rank ds 2
@lfr_max ds 2
@lfr_esl ds 2
@lfr_esh ds 2
@lfr_exit
        MEND

;-----------------------------------------------------------
; _LeaderboardGetCount - Get number of entries
;
; INPUT:
;   &lb = leaderboard structure
;
; OUTPUT:
;   A = entry count
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardGetCount &lb
&lab    lda &lb+LB_COUNT
        MEND

;-----------------------------------------------------------
; _LeaderboardClear - Clear all entries
;
; INPUT:
;   &lb = leaderboard structure
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardClear &lb
&lab    stz &lb+LB_COUNT
        lda #$FFFF
        sta &lb+LB_LASTRANK
        MEND

;-----------------------------------------------------------
; _LeaderboardClearNew - Clear "new" flag on all entries
;
; INPUT:
;   &lb = leaderboard structure
;-----------------------------------------------------------
        MACRO
&lab    _LeaderboardClearNew &lb
&lab    lda &lb+LB_COUNT
        beq @lcn_done
        sta @lcn_cnt
        ldy #LBENT_FLAGS
@lcn_loop
        lda [&lb+LB_ENTRIES],y
        and #$FFFF-LBENTF_NEW
        sta [&lb+LB_ENTRIES],y
        tya
        clc
        adc #LBENT_SIZE
        tay
        dec @lcn_cnt
        bne @lcn_loop
@lcn_done
        bra @lcn_exit
@lcn_cnt ds 2
@lcn_exit
        MEND


