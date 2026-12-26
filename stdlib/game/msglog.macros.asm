;-----------------------------------------------------------
; msglog.macros.asm - In-Game Message Log
; Part of the Rosetta Standard Library
;
; Provides scrolling message log:
; - Fixed-size circular buffer
; - Message types and colors
; - Auto-scroll and manual scroll
; - Message grouping/stacking
;-----------------------------------------------------------

;-----------------------------------------------------------
; MESSAGE ENTRY STRUCTURE
;
;   +0: Text pointer (long)
;   +4: Type (word, message category)
;   +6: Param1 (word, for formatting)
;   +8: Param2 (word)
;  +10: Timestamp (word, frame number)
;  +12: Count (word, for stacking)
;  +14: Flags (word)
;-----------------------------------------------------------

MSGENT_TEXT     equ 0
MSGENT_TYPE     equ 4
MSGENT_PARAM1   equ 6
MSGENT_PARAM2   equ 8
MSGENT_TIME     equ 10
MSGENT_COUNT    equ 12
MSGENT_FLAGS    equ 14
MSGENT_SIZE     equ 16

; Message types
MSGTYPE_INFO    equ 0           ; General info
MSGTYPE_COMBAT  equ 1           ; Combat messages
MSGTYPE_ITEM    equ 2           ; Item pickup/use
MSGTYPE_SYSTEM  equ 3           ; System messages
MSGTYPE_QUEST   equ 4           ; Quest updates
MSGTYPE_DIALOG  equ 5           ; NPC dialog
MSGTYPE_ERROR   equ 6           ; Errors/warnings
MSGTYPE_DEBUG   equ 7           ; Debug only

; Message flags
MSGF_ACTIVE     equ $0001
MSGF_NEW        equ $0002       ; Newly added
MSGF_STACK      equ $0004       ; Can stack with same
MSGF_PERSIST    equ $0008       ; Don't auto-remove
MSGF_IMPORTANT  equ $0010       ; Highlight

;-----------------------------------------------------------
; MESSAGE LOG STRUCTURE
;
;   +0: Entries pointer (long)
;   +4: Max entries (word)
;   +6: Head index (word, newest)
;   +8: Tail index (word, oldest)
;  +10: Count (word)
;  +12: Visible lines (word)
;  +14: Scroll offset (word, from bottom)
;  +16: Frame counter (word)
;  +18: Type filter (word, bitmask)
;  +20: Add callback (long)
;  +24: Flags (word)
;-----------------------------------------------------------

MSGLOG_ENTRIES  equ 0
MSGLOG_MAXENT   equ 4
MSGLOG_HEAD     equ 6
MSGLOG_TAIL     equ 8
MSGLOG_COUNT    equ 10
MSGLOG_VISIBLE  equ 12
MSGLOG_SCROLL   equ 14
MSGLOG_FRAME    equ 16
MSGLOG_FILTER   equ 18
MSGLOG_ADDCB    equ 20
MSGLOG_FLAGS    equ 24
MSGLOG_SIZE     equ 26

; Log flags
MSGLOGF_ACTIVE  equ $0001
MSGLOGF_AUTO    equ $0002       ; Auto-scroll to newest
MSGLOGF_STACK   equ $0004       ; Stack duplicate messages
MSGLOGF_FILTER  equ $0008       ; Apply type filter

;-----------------------------------------------------------
; _MsgLogInit - Initialize message log
;
; INPUT:
;   &log = log structure
;   &entries = entry array
;   &maxent = max entries
;   &visible = visible lines
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogInit &log,&entries,&maxent,&visible
&lab    lda #<&entries
        sta &log+MSGLOG_ENTRIES
        lda #>&entries
        sta &log+MSGLOG_ENTRIES+2
        lda #&maxent
        sta &log+MSGLOG_MAXENT
        stz &log+MSGLOG_HEAD
        stz &log+MSGLOG_TAIL
        stz &log+MSGLOG_COUNT
        lda #&visible
        sta &log+MSGLOG_VISIBLE
        stz &log+MSGLOG_SCROLL
        stz &log+MSGLOG_FRAME
        lda #$FFFF              ; All types
        sta &log+MSGLOG_FILTER
        stz &log+MSGLOG_ADDCB
        stz &log+MSGLOG_ADDCB+2
        lda #MSGLOGF_ACTIVE+MSGLOGF_AUTO+MSGLOGF_STACK
        sta &log+MSGLOG_FLAGS
        ; Clear entries
        lda #&maxent
        sta @mli_cnt
        ldy #MSGENT_FLAGS
@mli_loop
        lda #0
        sta [&log+MSGLOG_ENTRIES],y
        tya
        clc
        adc #MSGENT_SIZE
        tay
        dec @mli_cnt
        bne @mli_loop
        bra @mli_exit
@mli_cnt ds 2
@mli_exit
        MEND

;-----------------------------------------------------------
; _MsgLogAdd - Add message to log
;
; INPUT:
;   &log = log structure
;   A = text pointer low
;   X = text pointer high
;   Y = type (MSGTYPE_xxx)
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogAdd &log
&lab    sta @mla_text
        stx @mla_text+2
        sty @mla_type
        ; Check stacking
        lda &log+MSGLOG_FLAGS
        and #MSGLOGF_STACK
        beq @mla_new
        ; Check last message
        lda &log+MSGLOG_COUNT
        beq @mla_new
        ; Get last entry
        lda &log+MSGLOG_HEAD
        beq @mla_wrapl
        dec a
        bra @mla_chkl
@mla_wrapl
        lda &log+MSGLOG_MAXENT
        dec a
@mla_chkl
        ; Calculate offset
        asl a
        asl a
        asl a
        asl a                   ; *16
        sta @mla_off
        ; Check text match
        tay
        lda [&log+MSGLOG_ENTRIES],y
        cmp @mla_text
        bne @mla_new
        iny
        iny
        lda [&log+MSGLOG_ENTRIES],y
        cmp @mla_text+2
        bne @mla_new
        ; Check type match
        ldy @mla_off
        tya
        clc
        adc #MSGENT_TYPE
        tay
        lda [&log+MSGLOG_ENTRIES],y
        cmp @mla_type
        bne @mla_new
        ; Stack it
        ldy @mla_off
        tya
        clc
        adc #MSGENT_COUNT
        tay
        lda [&log+MSGLOG_ENTRIES],y
        inc a
        sta [&log+MSGLOG_ENTRIES],y
        ; Update timestamp
        iny
        iny
        iny
        iny                     ; Back to TIME
        dey
        dey
        lda &log+MSGLOG_FRAME
        sta [&log+MSGLOG_ENTRIES],y
        bra @mla_done
@mla_new
        ; Add new entry
        lda &log+MSGLOG_HEAD
        asl a
        asl a
        asl a
        asl a
        sta @mla_off
        tay
        ; Set text
        lda @mla_text
        sta [&log+MSGLOG_ENTRIES],y
        iny
        iny
        lda @mla_text+2
        sta [&log+MSGLOG_ENTRIES],y
        ; Set type
        iny
        iny
        lda @mla_type
        sta [&log+MSGLOG_ENTRIES],y
        ; Clear params
        iny
        iny
        lda #0
        sta [&log+MSGLOG_ENTRIES],y
        iny
        iny
        sta [&log+MSGLOG_ENTRIES],y
        ; Set timestamp
        iny
        iny
        lda &log+MSGLOG_FRAME
        sta [&log+MSGLOG_ENTRIES],y
        ; Set count
        iny
        iny
        lda #1
        sta [&log+MSGLOG_ENTRIES],y
        ; Set flags
        iny
        iny
        lda #MSGF_ACTIVE+MSGF_NEW
        sta [&log+MSGLOG_ENTRIES],y
        ; Advance head
        lda &log+MSGLOG_HEAD
        inc a
        cmp &log+MSGLOG_MAXENT
        bcc @mla_seth
        lda #0
@mla_seth
        sta &log+MSGLOG_HEAD
        ; Update count
        lda &log+MSGLOG_COUNT
        cmp &log+MSGLOG_MAXENT
        bcs @mla_full
        inc &log+MSGLOG_COUNT
        bra @mla_auto
@mla_full
        ; Move tail
        lda &log+MSGLOG_TAIL
        inc a
        cmp &log+MSGLOG_MAXENT
        bcc @mla_sett
        lda #0
@mla_sett
        sta &log+MSGLOG_TAIL
@mla_auto
        ; Auto-scroll
        lda &log+MSGLOG_FLAGS
        and #MSGLOGF_AUTO
        beq @mla_cb
        stz &log+MSGLOG_SCROLL
@mla_cb
        ; Call callback
        lda &log+MSGLOG_ADDCB+2
        ora &log+MSGLOG_ADDCB
        beq @mla_done
        lda @mla_type
        jsr @mla_docb
@mla_done
        bra @mla_exit
@mla_docb
        jml [&log+MSGLOG_ADDCB]
@mla_exit
        bra @mla_end
@mla_text ds 4
@mla_type ds 2
@mla_off ds 2
@mla_end
        MEND

;-----------------------------------------------------------
; _MsgLogAddParams - Add message with parameters
;
; INPUT:
;   &log = log structure
;   Stack: text ptr (long), type (word), p1 (word), p2 (word)
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogAddParams &log
&lab    ; Get params from stack
        ply                     ; Return address
        plx                     ; P2
        stx @mlap_p2
        plx                     ; P1
        stx @mlap_p1
        pla                     ; Type
        sta @mlap_type
        plx                     ; Text high
        pla                     ; Text low
        phy                     ; Restore return
        ; Add base message
        ldy @mlap_type
        _MsgLogAdd &log
        ; Set params
        lda &log+MSGLOG_HEAD
        beq @mlap_wrap
        dec a
        bra @mlap_setoff
@mlap_wrap
        lda &log+MSGLOG_MAXENT
        dec a
@mlap_setoff
        asl a
        asl a
        asl a
        asl a
        clc
        adc #MSGENT_PARAM1
        tay
        lda @mlap_p1
        sta [&log+MSGLOG_ENTRIES],y
        iny
        iny
        lda @mlap_p2
        sta [&log+MSGLOG_ENTRIES],y
        bra @mlap_exit
@mlap_type ds 2
@mlap_p1 ds 2
@mlap_p2 ds 2
@mlap_exit
        MEND

;-----------------------------------------------------------
; _MsgLogScroll - Scroll log
;
; INPUT:
;   &log = log structure
;   A = lines to scroll (negative = up, positive = down)
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogScroll &log
&lab    clc
        adc &log+MSGLOG_SCROLL
        bpl @mls_chkmax
        lda #0
        bra @mls_store
@mls_chkmax
        ; Max scroll = count - visible
        pha
        lda &log+MSGLOG_COUNT
        sec
        sbc &log+MSGLOG_VISIBLE
        bpl @mls_hasmax
        lda #0
@mls_hasmax
        sta @mls_max
        pla
        cmp @mls_max
        bcc @mls_store
        lda @mls_max
@mls_store
        sta &log+MSGLOG_SCROLL
        ; Disable auto-scroll if scrolled up
        cmp #0
        beq @mls_done
        lda &log+MSGLOG_FLAGS
        and #$FFFF-MSGLOGF_AUTO
        sta &log+MSGLOG_FLAGS
@mls_done
        bra @mls_exit
@mls_max ds 2
@mls_exit
        MEND

;-----------------------------------------------------------
; _MsgLogUpdate - Update log (call per frame)
;
; INPUT:
;   &log = log structure
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogUpdate &log
&lab    inc &log+MSGLOG_FRAME
        ; Clear new flags after a few frames
        lda &log+MSGLOG_COUNT
        beq @mlu_done
        sta @mlu_cnt
        lda &log+MSGLOG_TAIL
        asl a
        asl a
        asl a
        asl a
        tay
@mlu_loop
        sty @mlu_off
        tya
        clc
        adc #MSGENT_FLAGS
        tay
        lda [&log+MSGLOG_ENTRIES],y
        and #MSGF_NEW
        beq @mlu_next
        ; Check age
        ldy @mlu_off
        tya
        clc
        adc #MSGENT_TIME
        tay
        lda &log+MSGLOG_FRAME
        sec
        sbc [&log+MSGLOG_ENTRIES],y
        cmp #30                 ; 0.5 seconds
        bcc @mlu_next
        ; Clear new flag
        ldy @mlu_off
        tya
        clc
        adc #MSGENT_FLAGS
        tay
        lda [&log+MSGLOG_ENTRIES],y
        and #$FFFF-MSGF_NEW
        sta [&log+MSGLOG_ENTRIES],y
@mlu_next
        ldy @mlu_off
        tya
        clc
        adc #MSGENT_SIZE
        cmp &log+MSGLOG_MAXENT
        bcc @mlu_nowrap
        lda #0
@mlu_nowrap
        tay
        dec @mlu_cnt
        bne @mlu_loop
@mlu_done
        bra @mlu_exit
@mlu_cnt ds 2
@mlu_off ds 2
@mlu_exit
        MEND

;-----------------------------------------------------------
; _MsgLogGetEntry - Get entry at visible index
;
; INPUT:
;   &log = log structure
;   A = visible line (0 = bottom)
;
; OUTPUT:
;   A = entry pointer low (0 if invalid)
;   X = entry pointer high
;   Y = entry offset in array
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogGetEntry &log
&lab    sta @mlge_line
        ; Calculate actual index
        clc
        adc &log+MSGLOG_SCROLL
        cmp &log+MSGLOG_COUNT
        bcs @mlge_invalid
        ; Entry index = (head - 1 - idx) mod max
        sta @mlge_idx
        lda &log+MSGLOG_HEAD
        sec
        sbc #1
        sec
        sbc @mlge_idx
        bpl @mlge_calcoff
        clc
        adc &log+MSGLOG_MAXENT
@mlge_calcoff
        asl a
        asl a
        asl a
        asl a
        tay
        ; Return pointer
        clc
        adc &log+MSGLOG_ENTRIES
        tax
        lda &log+MSGLOG_ENTRIES+2
        xba
        txa
        xba
        ; A = low, need to swap
        lda &log+MSGLOG_ENTRIES
        clc
        tya
        adc &log+MSGLOG_ENTRIES
        pha
        lda &log+MSGLOG_ENTRIES+2
        adc #0
        tax
        pla
        bra @mlge_done
@mlge_invalid
        lda #0
        tax
        ldy #$FFFF
@mlge_done
        bra @mlge_exit
@mlge_line ds 2
@mlge_idx ds 2
@mlge_exit
        MEND

;-----------------------------------------------------------
; _MsgLogClear - Clear all messages
;
; INPUT:
;   &log = log structure
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogClear &log
&lab    stz &log+MSGLOG_HEAD
        stz &log+MSGLOG_TAIL
        stz &log+MSGLOG_COUNT
        stz &log+MSGLOG_SCROLL
        MEND

;-----------------------------------------------------------
; _MsgLogSetFilter - Set type filter
;
; INPUT:
;   &log = log structure
;   A = type bitmask (bit N = show type N)
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogSetFilter &log
&lab    sta &log+MSGLOG_FILTER
        lda &log+MSGLOG_FLAGS
        ora #MSGLOGF_FILTER
        sta &log+MSGLOG_FLAGS
        MEND

;-----------------------------------------------------------
; _MsgLogSetCallback - Set add callback
;
; INPUT:
;   &log = log structure
;   &callback = callback (A=type)
;-----------------------------------------------------------
        MACRO
&lab    _MsgLogSetCallback &log,&callback
&lab    lda #<&callback
        sta &log+MSGLOG_ADDCB
        lda #>&callback
        sta &log+MSGLOG_ADDCB+2
        MEND




