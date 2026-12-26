;-----------------------------------------------------------
; stats.macros.asm - Gameplay Statistics Tracking
; Part of the Rosetta Standard Library
;
; Provides gameplay statistics:
; - Counters (kills, deaths, items)
; - Time tracking
; - Session vs lifetime stats
; - Stat-based achievements
;-----------------------------------------------------------

;-----------------------------------------------------------
; STAT ENTRY STRUCTURE
;
;   +0: ID (word)
;   +2: Session value (long)
;   +6: Lifetime value (long)
;  +10: Best value (long)
;  +14: Type (word)
;  +16: Flags (word)
;-----------------------------------------------------------

STAT_ID         equ 0
STAT_SESSION    equ 2
STAT_LIFETIME   equ 6
STAT_BEST       equ 10
STAT_TYPE       equ 14
STAT_FLAGS      equ 16
STAT_SIZE       equ 18

; Stat types
STATT_COUNT     equ 0           ; Increment counter
STATT_MAX       equ 1           ; Track maximum
STATT_MIN       equ 2           ; Track minimum
STATT_TIME      equ 3           ; Time in frames
STATT_SUM       equ 4           ; Running sum

; Stat flags
STATF_ACTIVE    equ $0001
STATF_PERSIST   equ $0002       ; Save to disk
STATF_HIDDEN    equ $0004       ; Don't display

; Common stat IDs
STATID_KILLS    equ 0
STATID_DEATHS   equ 1
STATID_DAMAGE   equ 2
STATID_DAMAGETAKEN equ 3
STATID_ITEMS    equ 4
STATID_GOLD     equ 5
STATID_DISTANCE equ 6
STATID_JUMPS    equ 7
STATID_PLAYTIME equ 8
STATID_SECRETS  equ 9
STATID_COMBO    equ 10
STATID_SCORE    equ 11

;-----------------------------------------------------------
; STATS MANAGER STRUCTURE
;
;   +0: Stats pointer (long)
;   +4: Stat count (word)
;   +6: Session start (long, tick count)
;  +10: Session time (long, frames)
;  +14: Flags (word)
;-----------------------------------------------------------

STATMGR_STATS   equ 0
STATMGR_COUNT   equ 4
STATMGR_START   equ 6
STATMGR_TIME    equ 10
STATMGR_FLAGS   equ 14
STATMGR_SIZE    equ 16

;-----------------------------------------------------------
; _StatsMgrInit - Initialize stats manager
;
; INPUT:
;   &mgr = manager structure
;   &stats = stat array
;   &count = number of stats
;-----------------------------------------------------------
        MACRO
&lab    _StatsMgrInit &mgr,&stats,&count
&lab    lda #<&stats
        sta &mgr+STATMGR_STATS
        lda #>&stats
        sta &mgr+STATMGR_STATS+2
        lda #&count
        sta &mgr+STATMGR_COUNT
        stz &mgr+STATMGR_START
        stz &mgr+STATMGR_START+2
        stz &mgr+STATMGR_TIME
        stz &mgr+STATMGR_TIME+2
        lda #STATF_ACTIVE
        sta &mgr+STATMGR_FLAGS
        ; Initialize stats
        lda #&count
        sta @smi_cnt
        ldy #0
        ldx #0
@smi_loop
        sty @smi_off
        ; Set ID
        txa
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        ; Clear session
        lda #0
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        ; Clear lifetime
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        ; Clear best
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        ; Type = COUNT
        lda #STATT_COUNT
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        ; Flags
        lda #STATF_ACTIVE|STATF_PERSIST
        sta [&mgr+STATMGR_STATS],y
        ldy @smi_off
        tya
        clc
        adc #STAT_SIZE
        tay
        inx
        dec @smi_cnt
        bne @smi_loop
        bra @smi_exit
@smi_cnt ds 2
@smi_off ds 2
@smi_exit
        MEND

;-----------------------------------------------------------
; _StatsIncrement - Increment a stat
;
; INPUT:
;   &mgr = manager structure
;   A = stat ID
;   X = amount (default 1)
;-----------------------------------------------------------
        MACRO
&lab    _StatsIncrement &mgr
&lab    sta @si_id
        stx @si_amt
        cpx #0
        bne @si_find
        ldx #1
        stx @si_amt
@si_find
        ; Find stat by ID
        lda &mgr+STATMGR_COUNT
        sta @si_cnt
        ldy #0
@si_loop
        sty @si_off
        lda [&mgr+STATMGR_STATS],y
        cmp @si_id
        beq @si_found
        tya
        clc
        adc #STAT_SIZE
        tay
        dec @si_cnt
        bne @si_loop
        bra @si_done
@si_found
        ; Add to session
        ldy @si_off
        tya
        clc
        adc #STAT_SESSION
        tay
        lda [&mgr+STATMGR_STATS],y
        clc
        adc @si_amt
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        lda [&mgr+STATMGR_STATS],y
        adc #0
        sta [&mgr+STATMGR_STATS],y
        ; Add to lifetime
        ldy @si_off
        tya
        clc
        adc #STAT_LIFETIME
        tay
        lda [&mgr+STATMGR_STATS],y
        clc
        adc @si_amt
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        lda [&mgr+STATMGR_STATS],y
        adc #0
        sta [&mgr+STATMGR_STATS],y
        ; Check best (for MAX type)
        ldy @si_off
        tya
        clc
        adc #STAT_TYPE
        tay
        lda [&mgr+STATMGR_STATS],y
        cmp #STATT_MAX
        bne @si_done
        ; Check if session > best
        ldy @si_off
        tya
        clc
        adc #STAT_SESSION+2
        tay
        lda [&mgr+STATMGR_STATS],y      ; Session high
        sta @si_sh
        dey
        dey
        lda [&mgr+STATMGR_STATS],y      ; Session low
        sta @si_sl
        ldy @si_off
        tya
        clc
        adc #STAT_BEST+2
        tay
        lda [&mgr+STATMGR_STATS],y      ; Best high
        cmp @si_sh
        bcc @si_newbest
        bne @si_done
        dey
        dey
        lda [&mgr+STATMGR_STATS],y
        cmp @si_sl
        bcs @si_done
@si_newbest
        ldy @si_off
        tya
        clc
        adc #STAT_BEST
        tay
        lda @si_sl
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        lda @si_sh
        sta [&mgr+STATMGR_STATS],y
@si_done
        bra @si_exit
@si_id  ds 2
@si_amt ds 2
@si_cnt ds 2
@si_off ds 2
@si_sl  ds 2
@si_sh  ds 2
@si_exit
        MEND

;-----------------------------------------------------------
; _StatsSet - Set a stat value directly
;
; INPUT:
;   &mgr = manager structure
;   A = stat ID
;   X = low word
;   Y = high word
;-----------------------------------------------------------
        MACRO
&lab    _StatsSet &mgr
&lab    sta @ss_id
        stx @ss_lo
        sty @ss_hi
        ; Find stat
        lda &mgr+STATMGR_COUNT
        sta @ss_cnt
        ldy #0
@ss_loop
        sty @ss_off
        lda [&mgr+STATMGR_STATS],y
        cmp @ss_id
        beq @ss_found
        tya
        clc
        adc #STAT_SIZE
        tay
        dec @ss_cnt
        bne @ss_loop
        bra @ss_done
@ss_found
        ldy @ss_off
        tya
        clc
        adc #STAT_SESSION
        tay
        lda @ss_lo
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        lda @ss_hi
        sta [&mgr+STATMGR_STATS],y
@ss_done
        bra @ss_exit
@ss_id  ds 2
@ss_lo  ds 2
@ss_hi  ds 2
@ss_cnt ds 2
@ss_off ds 2
@ss_exit
        MEND

;-----------------------------------------------------------
; _StatsGet - Get a stat value
;
; INPUT:
;   &mgr = manager structure
;   A = stat ID
;
; OUTPUT:
;   A = low word (session)
;   X = high word (session)
;-----------------------------------------------------------
        MACRO
&lab    _StatsGet &mgr
&lab    sta @sg_id
        lda &mgr+STATMGR_COUNT
        sta @sg_cnt
        ldy #0
@sg_loop
        sty @sg_off
        lda [&mgr+STATMGR_STATS],y
        cmp @sg_id
        beq @sg_found
        tya
        clc
        adc #STAT_SIZE
        tay
        dec @sg_cnt
        bne @sg_loop
        ; Not found
        lda #0
        tax
        bra @sg_done
@sg_found
        ldy @sg_off
        tya
        clc
        adc #STAT_SESSION
        tay
        lda [&mgr+STATMGR_STATS],y
        sta @sg_lo
        iny
        iny
        lda [&mgr+STATMGR_STATS],y
        tax
        lda @sg_lo
@sg_done
        bra @sg_exit
@sg_id  ds 2
@sg_cnt ds 2
@sg_off ds 2
@sg_lo  ds 2
@sg_exit
        MEND

;-----------------------------------------------------------
; _StatsGetLifetime - Get lifetime stat value
;
; INPUT:
;   &mgr = manager structure
;   A = stat ID
;
; OUTPUT:
;   A = low word
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _StatsGetLifetime &mgr
&lab    sta @sgl_id
        lda &mgr+STATMGR_COUNT
        sta @sgl_cnt
        ldy #0
@sgl_loop
        sty @sgl_off
        lda [&mgr+STATMGR_STATS],y
        cmp @sgl_id
        beq @sgl_found
        tya
        clc
        adc #STAT_SIZE
        tay
        dec @sgl_cnt
        bne @sgl_loop
        lda #0
        tax
        bra @sgl_done
@sgl_found
        ldy @sgl_off
        tya
        clc
        adc #STAT_LIFETIME
        tay
        lda [&mgr+STATMGR_STATS],y
        sta @sgl_lo
        iny
        iny
        lda [&mgr+STATMGR_STATS],y
        tax
        lda @sgl_lo
@sgl_done
        bra @sgl_exit
@sgl_id ds 2
@sgl_cnt ds 2
@sgl_off ds 2
@sgl_lo ds 2
@sgl_exit
        MEND

;-----------------------------------------------------------
; _StatsUpdate - Update time tracking
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _StatsUpdate &mgr
&lab    ; Increment session time
        lda &mgr+STATMGR_TIME
        clc
        adc #1
        sta &mgr+STATMGR_TIME
        lda &mgr+STATMGR_TIME+2
        adc #0
        sta &mgr+STATMGR_TIME+2
        ; Update playtime stat
        lda #STATID_PLAYTIME
        ldx #1
        _StatsIncrement &mgr
        MEND

;-----------------------------------------------------------
; _StatsResetSession - Reset session stats
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _StatsResetSession &mgr
&lab    lda &mgr+STATMGR_COUNT
        sta @srs_cnt
        ldy #STAT_SESSION
@srs_loop
        lda #0
        sta [&mgr+STATMGR_STATS],y
        iny
        iny
        sta [&mgr+STATMGR_STATS],y
        tya
        clc
        adc #STAT_SIZE-2
        tay
        dec @srs_cnt
        bne @srs_loop
        stz &mgr+STATMGR_TIME
        stz &mgr+STATMGR_TIME+2
        bra @srs_exit
@srs_cnt ds 2
@srs_exit
        MEND

;-----------------------------------------------------------
; _StatsGetTime - Get session play time
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = low word (frames)
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _StatsGetTime &mgr
&lab    ldx &mgr+STATMGR_TIME+2
        lda &mgr+STATMGR_TIME
        MEND



