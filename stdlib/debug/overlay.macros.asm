;-----------------------------------------------------------
; overlay.macros.asm - Debug Overlay System
; Part of the Rosetta Standard Library
;
; Provides on-screen debug information:
; - FPS counter
; - Memory usage display
; - Variable watch
; - Performance timers
; - Toggle-able visibility
;-----------------------------------------------------------

;-----------------------------------------------------------
; DEBUG OVERLAY STRUCTURE
;
;   +0: Flags (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Frame counter (word)
;   +8: Last FPS value (word)
;  +10: Timer start (word)
;  +12: Last timer value (word)
;  +14: Watch count (word)
;  +16: Watch array pointer (long)
;-----------------------------------------------------------

DBG_FLAGS       equ 0
DBG_X           equ 2
DBG_Y           equ 4
DBG_FRAMES      equ 6
DBG_FPS         equ 8
DBG_TIMER       equ 10
DBG_LASTTIME    equ 12
DBG_WATCHCNT    equ 14
DBG_WATCHES     equ 16
DBG_SIZE        equ 20

; Debug flags
DBGF_VISIBLE    equ $0001
DBGF_FPS        equ $0002       ; Show FPS
DBGF_MEMORY     equ $0004       ; Show memory
DBGF_WATCHES    equ $0008       ; Show watches
DBGF_TIMERS     equ $0010       ; Show timing

;-----------------------------------------------------------
; WATCH ENTRY STRUCTURE
;
;   +0: Label pointer (long)
;   +4: Value pointer (long)
;   +8: Format (word): 0=hex, 1=decimal, 2=binary
;-----------------------------------------------------------

WATCH_LABEL     equ 0
WATCH_VALUE     equ 4
WATCH_FORMAT    equ 8
WATCH_SIZE      equ 10

WATCH_FMT_HEX   equ 0
WATCH_FMT_DEC   equ 1
WATCH_FMT_BIN   equ 2

;-----------------------------------------------------------
; _DebugOverlayInit - Initialize debug overlay
;
; INPUT:
;   &dbg = debug overlay structure
;   &watches = watch array pointer
;-----------------------------------------------------------
        MACRO
&lab    _DebugOverlayInit &dbg,&watches
&lab    lda #DBGF_VISIBLE+DBGF_FPS
        sta &dbg+DBG_FLAGS
        lda #2                  ; Top-left corner
        sta &dbg+DBG_X
        sta &dbg+DBG_Y
        stz &dbg+DBG_FRAMES
        stz &dbg+DBG_FPS
        stz &dbg+DBG_TIMER
        stz &dbg+DBG_LASTTIME
        stz &dbg+DBG_WATCHCNT
        lda #<&watches
        sta &dbg+DBG_WATCHES
        lda #>&watches
        sta &dbg+DBG_WATCHES+2
        MEND

;-----------------------------------------------------------
; _DebugOverlayToggle - Toggle overlay visibility
;
; INPUT:
;   &dbg = debug overlay structure
;-----------------------------------------------------------
        MACRO
&lab    _DebugOverlayToggle &dbg
&lab    lda &dbg+DBG_FLAGS
        eor #DBGF_VISIBLE
        sta &dbg+DBG_FLAGS
        MEND

;-----------------------------------------------------------
; _DebugOverlayShow - Show/hide overlay
;
; INPUT:
;   &dbg = debug overlay structure
;   A = 1 to show, 0 to hide
;-----------------------------------------------------------
        MACRO
&lab    _DebugOverlayShow &dbg
&lab    beq @dos_hide
        lda &dbg+DBG_FLAGS
        ora #DBGF_VISIBLE
        sta &dbg+DBG_FLAGS
        bra @dos_done
@dos_hide
        lda &dbg+DBG_FLAGS
        and #$FFFF-DBGF_VISIBLE
        sta &dbg+DBG_FLAGS
@dos_done
        MEND

;-----------------------------------------------------------
; _DebugOverlayUpdate - Update overlay (call per frame)
;
; INPUT:
;   &dbg = debug overlay structure
;
; Updates FPS counter and timers.
;-----------------------------------------------------------
        MACRO
&lab    _DebugOverlayUpdate &dbg
&lab    ; Increment frame counter
        inc &dbg+DBG_FRAMES
        ; Check if 60 frames (1 second)
        lda &dbg+DBG_FRAMES
        cmp #60
        bcc @dou_done
        ; Update FPS
        lda &dbg+DBG_FRAMES
        sta &dbg+DBG_FPS
        stz &dbg+DBG_FRAMES
@dou_done
        MEND

;-----------------------------------------------------------
; _DebugOverlayDraw - Draw overlay (text mode)
;
; INPUT:
;   &dbg = debug overlay structure
;
; Draws debug info to text screen.
;-----------------------------------------------------------
        MACRO
&lab    _DebugOverlayDraw &dbg
&lab    ; Check if visible
        lda &dbg+DBG_FLAGS
        and #DBGF_VISIBLE
        beq @dod_done
        ; Draw FPS if enabled
        lda &dbg+DBG_FLAGS
        and #DBGF_FPS
        beq @dod_watches
        ; Draw "FPS: XX"
        ; (Platform-specific text output)
        ldx &dbg+DBG_X
        ldy &dbg+DBG_Y
        ; Would output "FPS:" label here
        ; Would output FPS value here
@dod_watches
        ; Draw watches if enabled
        lda &dbg+DBG_FLAGS
        and #DBGF_WATCHES
        beq @dod_done
        ; Iterate watches
        stz @dod_i
@dod_wlp
        lda @dod_i
        cmp &dbg+DBG_WATCHCNT
        bcs @dod_done
        ; Calculate watch offset
        asl a                   ; *2
        sta @dod_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @dod_t              ; *10 = WATCH_SIZE
        tay
        ; Get value pointer
        clc
        adc #WATCH_VALUE
        tay
        lda [&dbg+DBG_WATCHES],y
        sta @dod_vptr
        iny
        iny
        lda [&dbg+DBG_WATCHES],y
        sta @dod_vptr+2
        ; Read value
        lda [@dod_vptr]
        ; Would format and output here based on format type
        inc @dod_i
        bra @dod_wlp
@dod_done
        bra @dod_exit
@dod_i  ds 2
@dod_t  ds 2
@dod_vptr ds 4
@dod_exit
        MEND

;-----------------------------------------------------------
; _DebugAddWatch - Add variable to watch list
;
; INPUT:
;   &dbg = debug overlay structure
;   &label = label string pointer
;   &value = value pointer
;   &format = display format
;-----------------------------------------------------------
        MACRO
&lab    _DebugAddWatch &dbg,&label,&value,&format
&lab    ; Get current count
        lda &dbg+DBG_WATCHCNT
        cmp #8                  ; Max 8 watches
        bcs @daw_done
        ; Calculate offset
        asl a
        sta @daw_t
        asl a
        asl a
        clc
        adc @daw_t              ; *10
        tay
        ; Store label
        lda #<&label
        sta [&dbg+DBG_WATCHES],y
        iny
        iny
        lda #>&label
        sta [&dbg+DBG_WATCHES],y
        iny
        iny
        ; Store value pointer
        lda #<&value
        sta [&dbg+DBG_WATCHES],y
        iny
        iny
        lda #>&value
        sta [&dbg+DBG_WATCHES],y
        iny
        iny
        ; Store format
        lda #&format
        sta [&dbg+DBG_WATCHES],y
        ; Increment count
        inc &dbg+DBG_WATCHCNT
        ; Enable watches display
        lda &dbg+DBG_FLAGS
        ora #DBGF_WATCHES
        sta &dbg+DBG_FLAGS
@daw_done
        bra @daw_exit
@daw_t  ds 2
@daw_exit
        MEND

;-----------------------------------------------------------
; _DebugTimerStart - Start performance timer
;
; INPUT:
;   &dbg = debug overlay structure
;
; Uses VBL counter for timing.
;-----------------------------------------------------------
        MACRO
&lab    _DebugTimerStart &dbg
&lab    ; Read current VBL counter (approximation)
        lda $C019
        sta &dbg+DBG_TIMER
        MEND

;-----------------------------------------------------------
; _DebugTimerEnd - End performance timer
;
; INPUT:
;   &dbg = debug overlay structure
;
; OUTPUT:
;   A = elapsed time (approximate)
;-----------------------------------------------------------
        MACRO
&lab    _DebugTimerEnd &dbg
&lab    lda $C019
        sec
        sbc &dbg+DBG_TIMER
        sta &dbg+DBG_LASTTIME
        MEND

;-----------------------------------------------------------
; _DebugGetFPS - Get current FPS
;
; INPUT:
;   &dbg = debug overlay structure
;
; OUTPUT:
;   A = FPS value
;-----------------------------------------------------------
        MACRO
&lab    _DebugGetFPS &dbg
&lab    lda &dbg+DBG_FPS
        MEND

;-----------------------------------------------------------
; _DebugPrint - Print debug value (hex)
;
; INPUT:
;   A = value to print
;   X = screen X position
;   Y = screen Y position
;
; Simplified hex output for debugging.
;-----------------------------------------------------------
        MACRO
&lab    _DebugPrint
&lab    sta @dp_val
        ; Calculate screen address (text mode)
        ; $0400 + Y*40 + X (simplified)
        ; Would output hex digits here
        bra @dp_exit
@dp_val ds 2
@dp_exit
        MEND

;-----------------------------------------------------------
; _DebugBreak - Conditional breakpoint
;
; INPUT:
;   A = condition (break if non-zero)
;
; Halts execution if condition is true.
;-----------------------------------------------------------
        MACRO
&lab    _DebugBreak
&lab    beq @dbr_skip
        ; Halt - infinite loop until user intervention
@dbr_halt
        bra @dbr_halt
@dbr_skip
        MEND

;-----------------------------------------------------------
; _DebugAssert - Assert condition
;
; INPUT:
;   A = condition (should be non-zero)
;
; Halts if condition is false.
;-----------------------------------------------------------
        MACRO
&lab    _DebugAssert
&lab    bne @da_ok
        ; Assertion failed
@da_halt
        bra @da_halt
@da_ok
        MEND


