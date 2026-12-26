;-----------------------------------------------------------
; daynight.macros.asm - Day/Night Cycle System
; Part of the Rosetta Standard Library
;
; Provides time-based environment:
; - Game time tracking
; - Ambient light levels
; - Time-of-day events
; - Palette tinting
;-----------------------------------------------------------

;-----------------------------------------------------------
; TIME OF DAY CONSTANTS
;
; Game time is in minutes (0-1439 for 24 hours)
; Each real frame can advance game time by configurable amount
;-----------------------------------------------------------

; Time periods (in game minutes from midnight)
TIME_MIDNIGHT   equ 0           ; 00:00
TIME_DAWN       equ 300         ; 05:00
TIME_SUNRISE    equ 360         ; 06:00
TIME_MORNING    equ 420         ; 07:00
TIME_NOON       equ 720         ; 12:00
TIME_AFTERNOON  equ 840         ; 14:00
TIME_SUNSET     equ 1140        ; 19:00
TIME_DUSK       equ 1200        ; 20:00
TIME_NIGHT      equ 1260        ; 21:00
TIME_MAX        equ 1440        ; 24:00 (wraps)

; Time periods (enumerated)
PERIOD_NIGHT    equ 0
PERIOD_DAWN     equ 1
PERIOD_MORNING  equ 2
PERIOD_NOON     equ 3
PERIOD_AFTERNOON equ 4
PERIOD_DUSK     equ 5

;-----------------------------------------------------------
; DAY/NIGHT MANAGER STRUCTURE
;
;   +0: Current time (word, 0-1439 minutes)
;   +2: Time accumulator (word, fractional frames)
;   +4: Time scale (word, minutes per 256 frames)
;   +6: Current period (word)
;   +8: Ambient level (word, 0-255)
;  +10: Target ambient (word, for smooth transitions)
;  +12: Ambient speed (word, transition speed)
;  +14: Day count (word)
;  +16: Paused flag (word)
;  +18: Period change callback (long)
;-----------------------------------------------------------

DNMGR_TIME      equ 0
DNMGR_ACCUM     equ 2
DNMGR_SCALE     equ 4
DNMGR_PERIOD    equ 6
DNMGR_AMBIENT   equ 8
DNMGR_TARGET    equ 10
DNMGR_AMBSPEED  equ 12
DNMGR_DAYCOUNT  equ 14
DNMGR_PAUSED    equ 16
DNMGR_CALLBACK  equ 18
DNMGR_SIZE      equ 22

;-----------------------------------------------------------
; _DayNightInit - Initialize day/night manager
;
; INPUT:
;   &mgr = manager structure
;   &starttime = starting time of day (0-1439)
;   &scale = time scale (minutes per 256 frames)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightInit &mgr,&starttime,&scale
&lab    lda #&starttime
        sta &mgr+DNMGR_TIME
        stz &mgr+DNMGR_ACCUM
        lda #&scale
        sta &mgr+DNMGR_SCALE
        stz &mgr+DNMGR_PERIOD
        lda #128                ; Mid brightness
        sta &mgr+DNMGR_AMBIENT
        sta &mgr+DNMGR_TARGET
        lda #4                  ; Default transition speed
        sta &mgr+DNMGR_AMBSPEED
        stz &mgr+DNMGR_DAYCOUNT
        stz &mgr+DNMGR_PAUSED
        stz &mgr+DNMGR_CALLBACK
        stz &mgr+DNMGR_CALLBACK+2
        ; Calculate initial period
        lda #&starttime
        jsr @dni_period
        sta &mgr+DNMGR_PERIOD
        ; Set initial ambient
        jsr @dni_ambient
        sta &mgr+DNMGR_AMBIENT
        sta &mgr+DNMGR_TARGET
        bra @dni_done
@dni_period
        ; A = time -> period
        cmp #TIME_DAWN
        bcc @dni_pnight
        cmp #TIME_SUNRISE
        bcc @dni_pdawn
        cmp #TIME_NOON
        bcc @dni_pmorn
        cmp #TIME_AFTERNOON
        bcc @dni_pnoon
        cmp #TIME_SUNSET
        bcc @dni_paft
        cmp #TIME_NIGHT
        bcc @dni_pdusk
        lda #PERIOD_NIGHT
        rts
@dni_pnight
        lda #PERIOD_NIGHT
        rts
@dni_pdawn
        lda #PERIOD_DAWN
        rts
@dni_pmorn
        lda #PERIOD_MORNING
        rts
@dni_pnoon
        lda #PERIOD_NOON
        rts
@dni_paft
        lda #PERIOD_AFTERNOON
        rts
@dni_pdusk
        lda #PERIOD_DUSK
        rts
@dni_ambient
        ; Get ambient for current period
        lda &mgr+DNMGR_PERIOD
        asl a
        tax
        lda @dni_ambtbl,x
        rts
@dni_ambtbl
        dc.w 32                 ; NIGHT - dark
        dc.w 96                 ; DAWN - dim
        dc.w 192                ; MORNING - bright
        dc.w 255                ; NOON - full
        dc.w 224                ; AFTERNOON - bright
        dc.w 128                ; DUSK - dim
@dni_done
        MEND

;-----------------------------------------------------------
; _DayNightSetCallback - Set period change callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback address (A=new period)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+DNMGR_CALLBACK
        lda #>&callback
        sta &mgr+DNMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _DayNightUpdate - Update time and ambient
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _DayNightUpdate &mgr
&lab    ; Check if paused
        lda &mgr+DNMGR_PAUSED
        bne @dnu_ambient
        ; Advance time
        lda &mgr+DNMGR_ACCUM
        clc
        adc &mgr+DNMGR_SCALE
        sta &mgr+DNMGR_ACCUM
        ; Check for minute rollover (every 256 accumulator)
        xba
        and #$00FF
        beq @dnu_ambient
        ; Add minutes
        sta @dnu_mins
        stz &mgr+DNMGR_ACCUM
        lda &mgr+DNMGR_TIME
        clc
        adc @dnu_mins
        ; Check for day rollover
        cmp #TIME_MAX
        bcc @dnu_noroll
        sec
        sbc #TIME_MAX
        inc &mgr+DNMGR_DAYCOUNT
@dnu_noroll
        sta &mgr+DNMGR_TIME
        ; Check period change
        sta @dnu_t
        lda &mgr+DNMGR_PERIOD
        sta @dnu_oldp
        lda @dnu_t
        cmp #TIME_DAWN
        bcc @dnu_pnight
        cmp #TIME_SUNRISE
        bcc @dnu_pdawn
        cmp #TIME_NOON
        bcc @dnu_pmorn
        cmp #TIME_AFTERNOON
        bcc @dnu_pnoon
        cmp #TIME_SUNSET
        bcc @dnu_paft
        cmp #TIME_NIGHT
        bcc @dnu_pdusk
@dnu_pnight
        lda #PERIOD_NIGHT
        bra @dnu_setper
@dnu_pdawn
        lda #PERIOD_DAWN
        bra @dnu_setper
@dnu_pmorn
        lda #PERIOD_MORNING
        bra @dnu_setper
@dnu_pnoon
        lda #PERIOD_NOON
        bra @dnu_setper
@dnu_paft
        lda #PERIOD_AFTERNOON
        bra @dnu_setper
@dnu_pdusk
        lda #PERIOD_DUSK
@dnu_setper
        cmp @dnu_oldp
        beq @dnu_notrans
        sta &mgr+DNMGR_PERIOD
        ; Set new target ambient
        asl a
        tax
        lda @dnu_ambtbl,x
        sta &mgr+DNMGR_TARGET
        ; Call callback
        lda &mgr+DNMGR_CALLBACK+2
        ora &mgr+DNMGR_CALLBACK
        beq @dnu_notrans
        lda &mgr+DNMGR_PERIOD
        jsr @dnu_call
        bra @dnu_notrans
@dnu_call
        jml [&mgr+DNMGR_CALLBACK]
@dnu_notrans
@dnu_ambient
        ; Smooth ambient transition
        lda &mgr+DNMGR_AMBIENT
        cmp &mgr+DNMGR_TARGET
        beq @dnu_done
        bcc @dnu_inc
        ; Decrease
        sec
        sbc &mgr+DNMGR_AMBSPEED
        cmp &mgr+DNMGR_TARGET
        bcs @dnu_setamb
        lda &mgr+DNMGR_TARGET
        bra @dnu_setamb
@dnu_inc
        clc
        adc &mgr+DNMGR_AMBSPEED
        cmp &mgr+DNMGR_TARGET
        bcc @dnu_setamb
        lda &mgr+DNMGR_TARGET
@dnu_setamb
        sta &mgr+DNMGR_AMBIENT
@dnu_done
        bra @dnu_exit
@dnu_mins ds 2
@dnu_t  ds 2
@dnu_oldp ds 2
@dnu_ambtbl
        dc.w 32,96,192,255,224,128
@dnu_exit
        MEND

;-----------------------------------------------------------
; _DayNightGetTime - Get current time
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = time in minutes (0-1439)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightGetTime &mgr
&lab    lda &mgr+DNMGR_TIME
        MEND

;-----------------------------------------------------------
; _DayNightGetHourMin - Get time as hours and minutes
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = hours (0-23)
;   X = minutes (0-59)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightGetHourMin &mgr
&lab    lda &mgr+DNMGR_TIME
        ; Divide by 60 for hours
        stz @dnghm_h
@dnghm_lp
        cmp #60
        bcc @dnghm_done
        sec
        sbc #60
        inc @dnghm_h
        bra @dnghm_lp
@dnghm_done
        tax                     ; Minutes in X
        lda @dnghm_h            ; Hours in A
        bra @dnghm_exit
@dnghm_h ds 2
@dnghm_exit
        MEND

;-----------------------------------------------------------
; _DayNightGetAmbient - Get current ambient level
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = ambient level (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightGetAmbient &mgr
&lab    lda &mgr+DNMGR_AMBIENT
        MEND

;-----------------------------------------------------------
; _DayNightGetPeriod - Get current time period
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = period (PERIOD_*)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightGetPeriod &mgr
&lab    lda &mgr+DNMGR_PERIOD
        MEND

;-----------------------------------------------------------
; _DayNightPause - Pause time progression
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _DayNightPause &mgr
&lab    lda #1
        sta &mgr+DNMGR_PAUSED
        MEND

;-----------------------------------------------------------
; _DayNightResume - Resume time progression
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _DayNightResume &mgr
&lab    stz &mgr+DNMGR_PAUSED
        MEND

;-----------------------------------------------------------
; _DayNightSetTime - Set current time
;
; INPUT:
;   &mgr = manager structure
;   A = time in minutes (0-1439)
;-----------------------------------------------------------
        MACRO
&lab    _DayNightSetTime &mgr
&lab    sta &mgr+DNMGR_TIME
        MEND

;-----------------------------------------------------------
; _DayNightIsNight - Check if currently night
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if night
;-----------------------------------------------------------
        MACRO
&lab    _DayNightIsNight &mgr
&lab    lda &mgr+DNMGR_PERIOD
        cmp #PERIOD_NIGHT
        beq @dnin_yes
        cmp #PERIOD_DUSK
        beq @dnin_yes
        lda #0
        bra @dnin_done
@dnin_yes
        lda #1
@dnin_done
        MEND


