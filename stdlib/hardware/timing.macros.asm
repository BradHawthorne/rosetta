;-----------------------------------------------------------
; timing.macros.asm - Precise Timing and Benchmarking
; Part of the Rosetta Standard Library
;
; Provides timing utilities for games and demos:
; - Millisecond and microsecond delays
; - VBL-based frame delays
; - System tick counting
; - Cycle-accurate benchmarking
; - Real-time clock access
;-----------------------------------------------------------

;-----------------------------------------------------------
; IIgs TIMING CONSTANTS
;
; Fast mode: 2.8 MHz = 2,800,000 cycles/sec
; Slow mode: 1.0 MHz = 1,000,000 cycles/sec
; VBL rate: ~60 Hz (59.94 Hz NTSC)
;-----------------------------------------------------------

CYCLES_PER_MS_FAST  equ 2800        ; Cycles per ms at 2.8 MHz
CYCLES_PER_MS_SLOW  equ 1000        ; Cycles per ms at 1.0 MHz
VBL_RATE            equ 60          ; VBL interrupts per second
TICKS_PER_SEC       equ 60          ; System tick rate

; Hardware timing registers (from official Apple hw.equ.src)
RDVBLBAR            equ $C019       ; Bit 7=1 if NOT in VBL
VERTCNT             equ $C02E       ; Vertical counter (V5-VB)
INTFLAG             equ $C046       ; Interrupt flags (bit 3=VBL int)
CLRVBLINT           equ $C047       ; Clear VBL interrupt

; System tick count location (from official Apple sys.equs.asm)
TICKCNT             equ $E100DC     ; Heartbeat tick count (long)

;-----------------------------------------------------------
; _DelayMS - Delay N milliseconds (busy wait)
;
; INPUT:
;   &ms = milliseconds to delay (1-65535)
;
; Note: Timing assumes fast mode (2.8 MHz). Less accurate
; in slow mode. For precise timing, use VBL-based delays.
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _DelayMS &ms
&lab    lda #&ms
        sta @dms_cnt
@dms_loop
        lda @dms_cnt
        beq @dms_done
        ; Inner loop: ~2800 cycles = 1ms at 2.8MHz
        ; Each iteration: ~7 cycles, need ~400 iterations
        ldy #200
@dms_outer
        ldx #200
@dms_inner
        dex                     ; 2 cycles
        bne @dms_inner          ; 3 cycles (taken)
        dey
        bne @dms_outer
        dec @dms_cnt
        bra @dms_loop
@dms_done
        bra @dms_exit
@dms_cnt ds 2
@dms_exit
        MEND

;-----------------------------------------------------------
; _DelayUS - Delay N microseconds
;
; INPUT:
;   &us = microseconds to delay (1-255)
;
; Note: Very short delays. Each loop iteration at 2.8MHz
; is approximately 2.5 cycles. Limited precision.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _DelayUS &us
&lab    ldx #&us
@dus_loop
        nop                     ; 2 cycles
        nop                     ; 2 cycles
        dex                     ; 2 cycles
        bne @dus_loop           ; 3 cycles
        MEND

;-----------------------------------------------------------
; _DelayFrames - Delay N VBL frames
;
; INPUT:
;   &frames = number of frames to wait (1-65535)
;
; Waits for specified number of vertical blanks.
; Most accurate timing method for games.
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DelayFrames &frames
&lab    lda #&frames
        sta @df_cnt
@df_loop
        lda @df_cnt
        beq @df_done
        ; Wait for VBL using VERTCNT ($C02E)
        sep #$20
@df_wait1
        lda VERTCNT             ; Vertical counter
        bpl @df_wait1           ; Wait for VBL start (bit 7 set)
@df_wait2
        lda VERTCNT
        bmi @df_wait2           ; Wait for VBL end
        rep #$20
        dec @df_cnt
        bra @df_loop
@df_done
        bra @df_exit
@df_cnt ds 2
@df_exit
        MEND

;-----------------------------------------------------------
; _WaitVBLCount - Wait for N VBL interrupts
;
; INPUT:
;   A = number of VBLs to wait
;
; Uses system tick counter for accurate frame timing.
; Ticks increment at ~60Hz (same as VBL rate).
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _WaitVBLCount
&lab    sta @wvc_target
        ; Get current tick count
        lda >TICKCNT
        clc
        adc @wvc_target
        sta @wvc_target
        ; Wait for target
@wvc_loop
        lda >TICKCNT
        cmp @wvc_target
        bcc @wvc_loop
        bra @wvc_exit
@wvc_target ds 2
@wvc_exit
        MEND

;-----------------------------------------------------------
; _GetTickCount - Get system tick count
;
; OUTPUT:
;   A = current tick count (low word)
;   X = tick count (high word)
;
; Returns the system heartbeat tick count maintained
; by the Miscellaneous Tools. ~60 ticks per second.
; Location from official Apple sys.equs.asm: $E100DC
;-----------------------------------------------------------
        MACRO
&lab    _GetTickCount
&lab    lda >TICKCNT            ; Heartbeat tick (low)
        ldx >TICKCNT+2          ; Heartbeat tick (high)
        MEND

;-----------------------------------------------------------
; _GetVBLCount - Get VBL interrupt count
;
; OUTPUT:
;   A = current tick count (low word)
;
; Returns tick count which increments at VBL rate (~60Hz).
;-----------------------------------------------------------
        MACRO
&lab    _GetVBLCount
&lab    lda >TICKCNT
        MEND

;-----------------------------------------------------------
; BENCHMARKING MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BenchmarkStart - Start benchmark timer
;
; Saves current tick count for later comparison.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _BenchmarkStart
&lab    _GetTickCount
        sta @bench_start
        stx @bench_start+2
        bra @bs_exit
@bench_start ds 4
@bs_exit
        MEND

;-----------------------------------------------------------
; _BenchmarkEnd - End benchmark, get elapsed ticks
;
; OUTPUT:
;   A = elapsed ticks (low word)
;
; Returns ticks elapsed since _BenchmarkStart.
;-----------------------------------------------------------
        MACRO
&lab    _BenchmarkEnd
&lab    _GetTickCount
        sec
        sbc @be_start
        bra @be_exit
@be_start ds 4
@be_exit
        MEND

;-----------------------------------------------------------
; _CycleStart - Mark cycle counting start
;
; Uses tick counter as reference. Call at start
; of code section to benchmark.
;-----------------------------------------------------------
        MACRO
&lab    _CycleStart
&lab    lda >TICKCNT
        sta @cs_start
        bra @cs_exit
@cs_start ds 2
@cs_exit
        MEND

;-----------------------------------------------------------
; _CycleEnd - Get ticks since CycleStart
;
; OUTPUT:
;   A = ticks elapsed (1 tick = ~16.67ms)
;
; For sub-frame timing, use direct cycle counting.
;-----------------------------------------------------------
        MACRO
&lab    _CycleEnd
&lab    lda >TICKCNT
        sec
        sbc @ce_start
        bra @ce_exit
@ce_start ds 2
@ce_exit
        MEND

;-----------------------------------------------------------
; _TimeSection - Time a code section in ticks
;
; INPUT:
;   Code to time between _TimeSection and _TimeSectionEnd
;
; Saves start time. Pair with _TimeSectionEnd.
;-----------------------------------------------------------
        MACRO
&lab    _TimeSection
&lab    _GetTickCount
        sta @ts_start
        bra @ts_exit
@ts_start ds 2
@ts_exit
        MEND

;-----------------------------------------------------------
; _TimeSectionEnd - End timed section
;
; OUTPUT:
;   A = elapsed ticks
;-----------------------------------------------------------
        MACRO
&lab    _TimeSectionEnd
&lab    _GetTickCount
        sec
        sbc @tse_start
        bra @tse_exit
@tse_start ds 2
@tse_exit
        MEND

;-----------------------------------------------------------
; REAL-TIME CLOCK MACROS
;
; The IIgs clock is accessed via hardware registers:
;   CLOCKDATA ($C033) - Clock data register
;   CLOCKCTL  ($C034) - Clock control register
;
; For proper clock access, use the Miscellaneous Tools:
;   _ReadTimeHex (tool $0D03) - Returns time in hex
;
; The macros below provide simple access to the tick
; counter which is updated by the system at ~60Hz.
;-----------------------------------------------------------

; Hardware clock registers (from official Apple hw.equ.src)
CLOCKDATA           equ $C033       ; Clock data register
CLOCKCTL            equ $C034       ; Clock control register

;-----------------------------------------------------------
; _GetSeconds - Get seconds component of tick count
;
; OUTPUT:
;   A = approximate seconds (tick_count / 60)
;
; Note: This divides tick count by 60 for rough seconds.
; For accurate time, use ReadTimeHex toolbox call.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GetSeconds
&lab    lda >TICKCNT
        ldx #0
@gs_div
        cmp #60
        bcc @gs_done
        sec
        sbc #60
        inx
        bra @gs_div
@gs_done
        txa
        MEND

;-----------------------------------------------------------
; _WaitUntilVBL - Wait until next VBL starts
;
; Synchronizes to vertical blank for smooth animation.
; Uses VERTCNT ($C02E) from official Apple hw.equ.src.
;-----------------------------------------------------------
        MACRO
&lab    _WaitUntilVBL
&lab    sep #$20
        ; If already in VBL, wait for it to end first
        lda VERTCNT
        bmi @wuv_wait_end
@wuv_wait_start
        lda VERTCNT             ; Wait for VBL start
        bpl @wuv_wait_start
        bra @wuv_done
@wuv_wait_end
        lda VERTCNT             ; Wait for VBL end
        bmi @wuv_wait_end
        bra @wuv_wait_start
@wuv_done
        rep #$20
        MEND

;-----------------------------------------------------------
; _FrameSync - Synchronize to frame boundary
;
; Waits for VBL and returns immediately after.
; Use at start of game loop for consistent timing.
;-----------------------------------------------------------
        MACRO
&lab    _FrameSync
&lab    _WaitUntilVBL
        MEND

;-----------------------------------------------------------
; _GetScanLine - Get current scan line
;
; OUTPUT:
;   A = current scan line (0-262 for NTSC)
;
; Uses VERTCNT ($C02E) from official Apple hw.equ.src.
;-----------------------------------------------------------
        MACRO
&lab    _GetScanLine
&lab    sep #$20
        lda VERTCNT             ; Vertical counter
        rep #$20
        and #$00FF
        MEND

;-----------------------------------------------------------
; _GetDateTime - Get date/time via Misc Tools ReadTimeHex
;
; INPUT:
;   &buf = 8-byte buffer for result
;
; OUTPUT:
;   Buffer filled with:
;     +0: second (byte)
;     +1: minute (byte)
;     +2: hour (byte)
;     +3: year (byte, 0-99)
;     +4: day (byte, 0=Sun..6=Sat)
;     +5: month (byte, 0-11)
;     +6: (reserved)
;     +7: day of month (byte, 1-31)
;   A = error code (0 = success)
;
; Requires: Misc Tools loaded (_LoadMiscTools)
; Tool: $0D03 - ReadTimeHex
;-----------------------------------------------------------
        MACRO
&lab    _GetDateTime &buf
&lab    pha                     ; Space for result pointer
        pha
        pha
        pha
        ldx #$0D03             ; ReadTimeHex
        jsl $E10000
        pla
        sta &buf
        pla
        sta &buf+2
        pla
        sta &buf+4
        pla
        sta &buf+6
        MEND

;-----------------------------------------------------------
; _SetDateTime - Set date/time via Misc Tools WriteTimeHex
;
; INPUT:
;   &sec = seconds (0-59)
;   &min = minutes (0-59)
;   &hr  = hours (0-23)
;   &yr  = year (0-99)
;   &dow = day of week (0=Sun)
;   &mon = month (0-11)
;   &day = day of month (1-31)
;
; OUTPUT:
;   A = error code (0 = success)
;
; Requires: Misc Tools loaded (_LoadMiscTools)
; Tool: $0E03 - WriteTimeHex
;-----------------------------------------------------------
        MACRO
&lab    _SetDateTime &sec,&min,&hr,&yr,&dow,&mon,&day
&lab    lda &day
        pha
        lda &mon
        pha
        lda &dow
        pha
        lda &yr
        pha
        lda &hr
        pha
        lda &min
        pha
        lda &sec
        pha
        ldx #$0E03             ; WriteTimeHex
        jsl $E10000
        MEND

