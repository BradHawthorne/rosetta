;-----------------------------------------------------------
; gameclock.macros.asm - Game Clock System
; Part of the Rosetta Standard Library
;
; Provides in-game time management:
; - Game time separate from real time
; - Speed control (pause, slow, fast)
; - Scheduled events
; - Time-based triggers
;-----------------------------------------------------------

;-----------------------------------------------------------
; TIME CONSTANTS
;-----------------------------------------------------------
FRAMES_PER_SECOND equ 60
SECONDS_PER_MINUTE equ 60
MINUTES_PER_HOUR equ 60

;-----------------------------------------------------------
; SCHEDULED EVENT STRUCTURE
;
;   +0: Trigger time (long, frames)
;   +4: Callback (long)
;   +8: Param (word)
;  +10: Flags (word)
;-----------------------------------------------------------

SCHEDEV_TIME    equ 0
SCHEDEV_CALLBACK equ 4
SCHEDEV_PARAM   equ 8
SCHEDEV_FLAGS   equ 10
SCHEDEV_SIZE    equ 12

; Event flags
SCHEDEVF_ACTIVE equ $0001
SCHEDEVF_REPEAT equ $0002       ; Repeat at interval
SCHEDEVF_DONE   equ $0004

;-----------------------------------------------------------
; GAME CLOCK STRUCTURE
;
;   +0: Total frames (long)
;   +4: Game seconds (word)
;   +6: Game minutes (word)
;   +8: Game hours (word)
;  +10: Game days (word)
;  +12: Time scale (word, 8.8 fixed, $0100=1x)
;  +14: Accumulator (word, for fractional frames)
;  +16: Events pointer (long)
;  +20: Event count (word)
;  +22: Max events (word)
;  +24: Paused (word)
;  +26: Flags (word)
;-----------------------------------------------------------

GCLOCK_FRAMES   equ 0
GCLOCK_SECONDS  equ 4
GCLOCK_MINUTES  equ 6
GCLOCK_HOURS    equ 8
GCLOCK_DAYS     equ 10
GCLOCK_SCALE    equ 12
GCLOCK_ACCUM    equ 14
GCLOCK_EVENTS   equ 16
GCLOCK_EVCNT    equ 20
GCLOCK_EVMAX    equ 22
GCLOCK_PAUSED   equ 24
GCLOCK_FLAGS    equ 26
GCLOCK_SIZE     equ 28

; Clock flags
GCLOCKF_ACTIVE  equ $0001

;-----------------------------------------------------------
; _GameClockInit - Initialize game clock
;
; INPUT:
;   &clk = clock structure
;   &events = scheduled event array
;   &maxevents = max events
;-----------------------------------------------------------
        MACRO
&lab    _GameClockInit &clk,&events,&maxevents
&lab    stz &clk+GCLOCK_FRAMES
        stz &clk+GCLOCK_FRAMES+2
        stz &clk+GCLOCK_SECONDS
        stz &clk+GCLOCK_MINUTES
        stz &clk+GCLOCK_HOURS
        stz &clk+GCLOCK_DAYS
        lda #$0100              ; 1.0x speed
        sta &clk+GCLOCK_SCALE
        stz &clk+GCLOCK_ACCUM
        lda #<&events
        sta &clk+GCLOCK_EVENTS
        lda #>&events
        sta &clk+GCLOCK_EVENTS+2
        stz &clk+GCLOCK_EVCNT
        lda #&maxevents
        sta &clk+GCLOCK_EVMAX
        stz &clk+GCLOCK_PAUSED
        lda #GCLOCKF_ACTIVE
        sta &clk+GCLOCK_FLAGS
        ; Clear events
        lda #&maxevents
        sta @gci_cnt
        ldy #SCHEDEV_FLAGS
@gci_loop
        lda #0
        sta [&clk+GCLOCK_EVENTS],y
        tya
        clc
        adc #SCHEDEV_SIZE
        tay
        dec @gci_cnt
        bne @gci_loop
        bra @gci_exit
@gci_cnt ds 2
@gci_exit
        MEND

;-----------------------------------------------------------
; _GameClockUpdate - Update game clock
;
; INPUT:
;   &clk = clock structure
;
; Call once per real frame.
;-----------------------------------------------------------
        MACRO
&lab    _GameClockUpdate &clk
&lab    ; Check paused
        lda &clk+GCLOCK_PAUSED
        bne @gcu_done
        ; Add scaled time
        lda &clk+GCLOCK_ACCUM
        clc
        adc &clk+GCLOCK_SCALE
        sta &clk+GCLOCK_ACCUM
        ; Check if we advanced a frame
        xba                     ; Get integer part
        and #$00FF
        beq @gcu_checkev
        sta @gcu_frames
        ; Clear integer part of accumulator
        lda &clk+GCLOCK_ACCUM
        and #$00FF
        sta &clk+GCLOCK_ACCUM
        ; Add frames
@gcu_addframe
        lda @gcu_frames
        beq @gcu_checkev
        ; Increment frame counter
        lda &clk+GCLOCK_FRAMES
        clc
        adc #1
        sta &clk+GCLOCK_FRAMES
        lda &clk+GCLOCK_FRAMES+2
        adc #0
        sta &clk+GCLOCK_FRAMES+2
        ; Update time units
        lda &clk+GCLOCK_FRAMES
        and #$003F              ; mod 64 (approx 60)
        bne @gcu_decfrm
        ; Increment seconds
        inc &clk+GCLOCK_SECONDS
        lda &clk+GCLOCK_SECONDS
        cmp #SECONDS_PER_MINUTE
        bcc @gcu_decfrm
        stz &clk+GCLOCK_SECONDS
        ; Increment minutes
        inc &clk+GCLOCK_MINUTES
        lda &clk+GCLOCK_MINUTES
        cmp #MINUTES_PER_HOUR
        bcc @gcu_decfrm
        stz &clk+GCLOCK_MINUTES
        ; Increment hours
        inc &clk+GCLOCK_HOURS
        lda &clk+GCLOCK_HOURS
        cmp #24
        bcc @gcu_decfrm
        stz &clk+GCLOCK_HOURS
        inc &clk+GCLOCK_DAYS
@gcu_decfrm
        dec @gcu_frames
        bra @gcu_addframe
@gcu_checkev
        ; Check scheduled events
        lda &clk+GCLOCK_EVCNT
        beq @gcu_done
        lda &clk+GCLOCK_EVMAX
        sta @gcu_cnt
        ldy #0
@gcu_evloop
        sty @gcu_off
        ; Check active
        tya
        clc
        adc #SCHEDEV_FLAGS
        tay
        lda [&clk+GCLOCK_EVENTS],y
        and #SCHEDEVF_ACTIVE
        beq @gcu_evnext
        ; Check time
        ldy @gcu_off
        lda [&clk+GCLOCK_EVENTS],y      ; Time low
        cmp &clk+GCLOCK_FRAMES
        iny
        iny
        lda [&clk+GCLOCK_EVENTS],y      ; Time high
        sbc &clk+GCLOCK_FRAMES+2
        bcs @gcu_evnext                 ; Not yet
        ; Event triggered
        ldy @gcu_off
        tya
        clc
        adc #SCHEDEV_PARAM
        tay
        lda [&clk+GCLOCK_EVENTS],y
        sta @gcu_param
        ; Get callback
        ldy @gcu_off
        tya
        clc
        adc #SCHEDEV_CALLBACK
        tay
        lda [&clk+GCLOCK_EVENTS],y
        sta @gcu_cblo
        iny
        iny
        lda [&clk+GCLOCK_EVENTS],y
        sta @gcu_cbhi
        ; Call callback
        ora @gcu_cblo
        beq @gcu_evdone
        lda @gcu_param
        jsr @gcu_call
@gcu_evdone
        ; Check repeat
        ldy @gcu_off
        tya
        clc
        adc #SCHEDEV_FLAGS
        tay
        lda [&clk+GCLOCK_EVENTS],y
        and #SCHEDEVF_REPEAT
        beq @gcu_evdeact
        ; Reschedule (add interval stored in param as frames)
        ldy @gcu_off
        lda [&clk+GCLOCK_EVENTS],y
        clc
        adc @gcu_param
        sta [&clk+GCLOCK_EVENTS],y
        iny
        iny
        lda [&clk+GCLOCK_EVENTS],y
        adc #0
        sta [&clk+GCLOCK_EVENTS],y
        bra @gcu_evnext
@gcu_evdeact
        lda #0
        sta [&clk+GCLOCK_EVENTS],y
        dec &clk+GCLOCK_EVCNT
@gcu_evnext
        ldy @gcu_off
        tya
        clc
        adc #SCHEDEV_SIZE
        tay
        dec @gcu_cnt
        bne @gcu_evloop
@gcu_done
        bra @gcu_exit
@gcu_call
        jml [@gcu_cblo]
@gcu_exit
        bra @gcu_end
@gcu_frames ds 2
@gcu_cnt ds 2
@gcu_off ds 2
@gcu_param ds 2
@gcu_cblo ds 2
@gcu_cbhi ds 2
@gcu_end
        MEND

;-----------------------------------------------------------
; _GameClockSchedule - Schedule an event
;
; INPUT:
;   &clk = clock structure
;   A = frames until trigger
;   X = callback low
;   Y = callback high
;
; OUTPUT:
;   A = event slot ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _GameClockSchedule &clk
&lab    sta @gcs_delay
        stx @gcs_cblo
        sty @gcs_cbhi
        ; Find slot
        lda &clk+GCLOCK_EVMAX
        sta @gcs_cnt
        ldy #0
        ldx #0
@gcs_find
        sty @gcs_off
        stx @gcs_idx
        tya
        clc
        adc #SCHEDEV_FLAGS
        tay
        lda [&clk+GCLOCK_EVENTS],y
        and #SCHEDEVF_ACTIVE
        beq @gcs_found
        ldy @gcs_off
        tya
        clc
        adc #SCHEDEV_SIZE
        tay
        ldx @gcs_idx
        inx
        dec @gcs_cnt
        bne @gcs_find
        lda #$FFFF
        bra @gcs_done
@gcs_found
        ; Calculate trigger time
        lda &clk+GCLOCK_FRAMES
        clc
        adc @gcs_delay
        sta @gcs_time
        lda &clk+GCLOCK_FRAMES+2
        adc #0
        sta @gcs_time+2
        ; Set up event
        ldy @gcs_off
        lda @gcs_time
        sta [&clk+GCLOCK_EVENTS],y
        iny
        iny
        lda @gcs_time+2
        sta [&clk+GCLOCK_EVENTS],y
        iny
        iny
        lda @gcs_cblo
        sta [&clk+GCLOCK_EVENTS],y
        iny
        iny
        lda @gcs_cbhi
        sta [&clk+GCLOCK_EVENTS],y
        iny
        iny
        lda #0
        sta [&clk+GCLOCK_EVENTS],y      ; Param
        iny
        iny
        lda #SCHEDEVF_ACTIVE
        sta [&clk+GCLOCK_EVENTS],y
        inc &clk+GCLOCK_EVCNT
        lda @gcs_idx
@gcs_done
        bra @gcs_exit
@gcs_delay ds 2
@gcs_cblo ds 2
@gcs_cbhi ds 2
@gcs_time ds 4
@gcs_cnt ds 2
@gcs_off ds 2
@gcs_idx ds 2
@gcs_exit
        MEND

;-----------------------------------------------------------
; _GameClockPause - Pause/unpause clock
;
; INPUT:
;   &clk = clock structure
;   A = 1=pause, 0=unpause
;-----------------------------------------------------------
        MACRO
&lab    _GameClockPause &clk
&lab    sta &clk+GCLOCK_PAUSED
        MEND

;-----------------------------------------------------------
; _GameClockSetScale - Set time scale
;
; INPUT:
;   &clk = clock structure
;   A = scale (8.8 fixed, $0100=1x, $0200=2x)
;-----------------------------------------------------------
        MACRO
&lab    _GameClockSetScale &clk
&lab    sta &clk+GCLOCK_SCALE
        MEND

;-----------------------------------------------------------
; _GameClockGetTime - Get formatted time
;
; INPUT:
;   &clk = clock structure
;
; OUTPUT:
;   A = hours
;   X = minutes
;   Y = seconds
;-----------------------------------------------------------
        MACRO
&lab    _GameClockGetTime &clk
&lab    ldy &clk+GCLOCK_SECONDS
        ldx &clk+GCLOCK_MINUTES
        lda &clk+GCLOCK_HOURS
        MEND

;-----------------------------------------------------------
; _GameClockGetFrames - Get total frames
;
; INPUT:
;   &clk = clock structure
;
; OUTPUT:
;   A = frames low
;   X = frames high
;-----------------------------------------------------------
        MACRO
&lab    _GameClockGetFrames &clk
&lab    ldx &clk+GCLOCK_FRAMES+2
        lda &clk+GCLOCK_FRAMES
        MEND

;-----------------------------------------------------------
; _GameClockReset - Reset clock to zero
;
; INPUT:
;   &clk = clock structure
;-----------------------------------------------------------
        MACRO
&lab    _GameClockReset &clk
&lab    stz &clk+GCLOCK_FRAMES
        stz &clk+GCLOCK_FRAMES+2
        stz &clk+GCLOCK_SECONDS
        stz &clk+GCLOCK_MINUTES
        stz &clk+GCLOCK_HOURS
        stz &clk+GCLOCK_DAYS
        stz &clk+GCLOCK_ACCUM
        MEND

;-----------------------------------------------------------
; _GameClockCancelEvent - Cancel scheduled event
;
; INPUT:
;   &clk = clock structure
;   A = event slot
;-----------------------------------------------------------
        MACRO
&lab    _GameClockCancelEvent &clk
&lab    ; Calculate offset
        asl a
        asl a
        sta @gcce_off
        asl a                   ; *8
        clc
        adc @gcce_off           ; *12
        clc
        adc #SCHEDEV_FLAGS
        tay
        lda [&clk+GCLOCK_EVENTS],y
        and #SCHEDEVF_ACTIVE
        beq @gcce_done
        lda #0
        sta [&clk+GCLOCK_EVENTS],y
        dec &clk+GCLOCK_EVCNT
@gcce_done
        bra @gcce_exit
@gcce_off ds 2
@gcce_exit
        MEND




