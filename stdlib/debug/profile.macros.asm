;-----------------------------------------------------------
; profile.macros.asm - Performance Profiling System
; Part of the Rosetta Standard Library
;
; Provides timing and performance measurement:
; - Function timing
; - Frame time tracking
; - CPU cycle estimation
; - Hotspot detection
;-----------------------------------------------------------

;-----------------------------------------------------------
; PROFILE ENTRY STRUCTURE
;
;   +0: Name pointer (long)
;   +4: Call count (long)
;   +8: Total time (long, cycles)
;  +12: Min time (word)
;  +14: Max time (word)
;  +16: Start time snapshot (word)
;-----------------------------------------------------------

PROF_NAME       equ 0
PROF_CALLS      equ 4
PROF_TOTAL      equ 8
PROF_MIN        equ 12
PROF_MAX        equ 14
PROF_START      equ 16
PROF_SIZE       equ 18

;-----------------------------------------------------------
; PROFILE MANAGER STRUCTURE
;
;   +0: Entry array pointer (long)
;   +4: Entry count (word)
;   +6: Max entries (word)
;   +8: Frame start time (word)
;  +10: Frame times array (long)
;  +14: Frame time index (word)
;  +16: Frame time count (word)
;  +18: VBL counter pointer (long)
;  +22: Enabled flag (word)
;-----------------------------------------------------------

PROFMGR_DATA    equ 0
PROFMGR_COUNT   equ 4
PROFMGR_MAX     equ 6
PROFMGR_FSTART  equ 8
PROFMGR_FTIMES  equ 10
PROFMGR_FTIDX   equ 14
PROFMGR_FTCNT   equ 16
PROFMGR_VBLPTR  equ 18
PROFMGR_ENABLED equ 22
PROFMGR_SIZE    equ 24

;-----------------------------------------------------------
; _ProfileMgrInit - Initialize profiler
;
; INPUT:
;   &mgr = manager structure
;   &entries = profile entry array
;   &max = max entries
;   &ftimes = frame time array (16 entries suggested)
;   &vblcounter = pointer to VBL/tick counter
;-----------------------------------------------------------
        MACRO
&lab    _ProfileMgrInit &mgr,&entries,&max,&ftimes,&vblcounter
&lab    lda #<&entries
        sta &mgr+PROFMGR_DATA
        lda #>&entries
        sta &mgr+PROFMGR_DATA+2
        stz &mgr+PROFMGR_COUNT
        lda #&max
        sta &mgr+PROFMGR_MAX
        stz &mgr+PROFMGR_FSTART
        lda #<&ftimes
        sta &mgr+PROFMGR_FTIMES
        lda #>&ftimes
        sta &mgr+PROFMGR_FTIMES+2
        stz &mgr+PROFMGR_FTIDX
        stz &mgr+PROFMGR_FTCNT
        lda #<&vblcounter
        sta &mgr+PROFMGR_VBLPTR
        lda #>&vblcounter
        sta &mgr+PROFMGR_VBLPTR+2
        lda #1                  ; Enabled by default
        sta &mgr+PROFMGR_ENABLED
        MEND

;-----------------------------------------------------------
; _ProfileRegister - Register a profile entry
;
; INPUT:
;   &mgr = manager structure
;   &name = profile name string
;
; OUTPUT:
;   A = entry index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _ProfileRegister &mgr,&name
&lab    lda &mgr+PROFMGR_COUNT
        cmp &mgr+PROFMGR_MAX
        bcs @pr_full
        sta @pr_idx
        ; Calculate offset
        asl a                   ; *2
        sta @pr_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @pr_t               ; *18 = PROF_SIZE
        tay
        ; Set name
        lda #<&name
        sta [&mgr+PROFMGR_DATA],y
        iny
        iny
        lda #>&name
        sta [&mgr+PROFMGR_DATA],y
        iny
        iny
        ; Clear counts
        lda #0
        sta [&mgr+PROFMGR_DATA],y       ; CALLS low
        iny
        iny
        sta [&mgr+PROFMGR_DATA],y       ; CALLS high
        iny
        iny
        sta [&mgr+PROFMGR_DATA],y       ; TOTAL low
        iny
        iny
        sta [&mgr+PROFMGR_DATA],y       ; TOTAL high
        iny
        iny
        lda #$FFFF
        sta [&mgr+PROFMGR_DATA],y       ; MIN = max
        iny
        iny
        lda #0
        sta [&mgr+PROFMGR_DATA],y       ; MAX = 0
        inc &mgr+PROFMGR_COUNT
        lda @pr_idx
        bra @pr_done
@pr_full
        lda #$FFFF
@pr_done
        bra @pr_exit
@pr_idx ds 2
@pr_t   ds 2
@pr_exit
        MEND

;-----------------------------------------------------------
; _ProfileBegin - Begin timing a section
;
; INPUT:
;   &mgr = manager structure
;   A = entry index
;
; Captures current time into entry's start snapshot.
;-----------------------------------------------------------
        MACRO
&lab    _ProfileBegin &mgr
&lab    sta @pb_idx
        lda &mgr+PROFMGR_ENABLED
        beq @pb_done
        ; Get current time
        lda [&mgr+PROFMGR_VBLPTR]
        sta @pb_now
        ; Calculate offset
        lda @pb_idx
        asl a
        sta @pb_t
        asl a
        asl a
        asl a
        clc
        adc @pb_t
        clc
        adc #PROF_START
        tay
        lda @pb_now
        sta [&mgr+PROFMGR_DATA],y
@pb_done
        bra @pb_exit
@pb_idx ds 2
@pb_now ds 2
@pb_t   ds 2
@pb_exit
        MEND

;-----------------------------------------------------------
; _ProfileEnd - End timing a section
;
; INPUT:
;   &mgr = manager structure
;   A = entry index
;
; Calculates elapsed time and updates stats.
;-----------------------------------------------------------
        MACRO
&lab    _ProfileEnd &mgr
&lab    sta @pe_idx
        lda &mgr+PROFMGR_ENABLED
        beq @pe_done
        ; Get current time
        lda [&mgr+PROFMGR_VBLPTR]
        sta @pe_now
        ; Calculate offset
        lda @pe_idx
        asl a
        sta @pe_t
        asl a
        asl a
        asl a
        clc
        adc @pe_t
        tay
        sty @pe_off
        ; Get start time
        tya
        clc
        adc #PROF_START
        tay
        lda [&mgr+PROFMGR_DATA],y
        sta @pe_start
        ; Calculate elapsed
        lda @pe_now
        sec
        sbc @pe_start
        sta @pe_elapsed
        ; Increment call count
        ldy @pe_off
        tya
        clc
        adc #PROF_CALLS
        tay
        lda [&mgr+PROFMGR_DATA],y
        clc
        adc #1
        sta [&mgr+PROFMGR_DATA],y
        bcc @pe_noc
        iny
        iny
        lda [&mgr+PROFMGR_DATA],y
        inc a
        sta [&mgr+PROFMGR_DATA],y
@pe_noc
        ; Add to total
        ldy @pe_off
        tya
        clc
        adc #PROF_TOTAL
        tay
        lda [&mgr+PROFMGR_DATA],y
        clc
        adc @pe_elapsed
        sta [&mgr+PROFMGR_DATA],y
        bcc @pe_not
        iny
        iny
        lda [&mgr+PROFMGR_DATA],y
        inc a
        sta [&mgr+PROFMGR_DATA],y
@pe_not
        ; Update min
        ldy @pe_off
        tya
        clc
        adc #PROF_MIN
        tay
        lda [&mgr+PROFMGR_DATA],y
        cmp @pe_elapsed
        bcc @pe_nomin
        lda @pe_elapsed
        sta [&mgr+PROFMGR_DATA],y
@pe_nomin
        ; Update max
        ldy @pe_off
        tya
        clc
        adc #PROF_MAX
        tay
        lda [&mgr+PROFMGR_DATA],y
        cmp @pe_elapsed
        bcs @pe_nomax
        lda @pe_elapsed
        sta [&mgr+PROFMGR_DATA],y
@pe_nomax
@pe_done
        bra @pe_exit
@pe_idx ds 2
@pe_now ds 2
@pe_t   ds 2
@pe_off ds 2
@pe_start ds 2
@pe_elapsed ds 2
@pe_exit
        MEND

;-----------------------------------------------------------
; _ProfileFrameBegin - Mark frame start
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ProfileFrameBegin &mgr
&lab    lda [&mgr+PROFMGR_VBLPTR]
        sta &mgr+PROFMGR_FSTART
        MEND

;-----------------------------------------------------------
; _ProfileFrameEnd - Mark frame end and record time
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ProfileFrameEnd &mgr
&lab    lda &mgr+PROFMGR_ENABLED
        beq @pfe_done
        ; Calculate frame time
        lda [&mgr+PROFMGR_VBLPTR]
        sec
        sbc &mgr+PROFMGR_FSTART
        sta @pfe_time
        ; Store in circular buffer
        lda &mgr+PROFMGR_FTIDX
        asl a
        tay
        lda @pfe_time
        sta [&mgr+PROFMGR_FTIMES],y
        ; Advance index
        lda &mgr+PROFMGR_FTIDX
        inc a
        and #$000F              ; Wrap at 16
        sta &mgr+PROFMGR_FTIDX
        ; Update count
        lda &mgr+PROFMGR_FTCNT
        cmp #16
        bcs @pfe_done
        inc a
        sta &mgr+PROFMGR_FTCNT
@pfe_done
        bra @pfe_exit
@pfe_time ds 2
@pfe_exit
        MEND

;-----------------------------------------------------------
; _ProfileGetAvgFrameTime - Get average frame time
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = average frame time (ticks)
;-----------------------------------------------------------
        MACRO
&lab    _ProfileGetAvgFrameTime &mgr
&lab    lda &mgr+PROFMGR_FTCNT
        beq @pgaft_zero
        sta @pgaft_cnt
        ; Sum all frame times
        stz @pgaft_sum
        ldy #0
@pgaft_lp
        lda [&mgr+PROFMGR_FTIMES],y
        clc
        adc @pgaft_sum
        sta @pgaft_sum
        iny
        iny
        dec @pgaft_cnt
        bne @pgaft_lp
        ; Divide by count
        lda @pgaft_sum
        ldx &mgr+PROFMGR_FTCNT
@pgaft_div
        cpx #1
        beq @pgaft_done
        lsr a
        dex
        bra @pgaft_div
@pgaft_done
        bra @pgaft_exit
@pgaft_zero
        lda #0
        bra @pgaft_exit
@pgaft_sum ds 2
@pgaft_cnt ds 2
@pgaft_exit
        MEND

;-----------------------------------------------------------
; _ProfileEnable - Enable profiling
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ProfileEnable &mgr
&lab    lda #1
        sta &mgr+PROFMGR_ENABLED
        MEND

;-----------------------------------------------------------
; _ProfileDisable - Disable profiling
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ProfileDisable &mgr
&lab    stz &mgr+PROFMGR_ENABLED
        MEND

;-----------------------------------------------------------
; _ProfileReset - Reset all statistics
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ProfileReset &mgr
&lab    stz @prr_idx
@prr_lp lda @prr_idx
        cmp &mgr+PROFMGR_COUNT
        bcs @prr_done
        ; Calculate offset
        asl a
        sta @prr_t
        asl a
        asl a
        asl a
        clc
        adc @prr_t
        tay
        ; Clear stats (keep name)
        tya
        clc
        adc #PROF_CALLS
        tay
        lda #0
        sta [&mgr+PROFMGR_DATA],y
        iny
        iny
        sta [&mgr+PROFMGR_DATA],y
        iny
        iny
        sta [&mgr+PROFMGR_DATA],y
        iny
        iny
        sta [&mgr+PROFMGR_DATA],y
        iny
        iny
        lda #$FFFF
        sta [&mgr+PROFMGR_DATA],y       ; MIN
        iny
        iny
        lda #0
        sta [&mgr+PROFMGR_DATA],y       ; MAX
        inc @prr_idx
        bra @prr_lp
@prr_done
        stz &mgr+PROFMGR_FTCNT
        stz &mgr+PROFMGR_FTIDX
        bra @prr_exit
@prr_idx ds 2
@prr_t  ds 2
@prr_exit
        MEND


