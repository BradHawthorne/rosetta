;-----------------------------------------------------------
; loadscreen.macros.asm - Loading Screen System
; Part of the Rosetta Standard Library
;
; Provides loading screen management:
; - Progress bar display
; - Task-based loading
; - Animated elements
; - Tip display
;-----------------------------------------------------------

;-----------------------------------------------------------
; LOAD TASK STRUCTURE
;
;   +0: Callback (long)
;   +4: Weight (word, relative progress)
;   +6: Status (word)
;   +8: Text ID (word, task description)
;-----------------------------------------------------------

LTASK_CALLBACK  equ 0
LTASK_WEIGHT    equ 4
LTASK_STATUS    equ 6
LTASK_TEXT      equ 8
LTASK_SIZE      equ 10

; Task status
LTASKS_PENDING  equ 0
LTASKS_RUNNING  equ 1
LTASKS_DONE     equ 2
LTASKS_ERROR    equ 3

;-----------------------------------------------------------
; LOADING SCREEN STRUCTURE
;
;   +0: Tasks pointer (long)
;   +4: Task count (word)
;   +6: Current task (word)
;   +8: Total weight (word)
;  +10: Completed weight (word)
;  +12: Progress (word, 0-100)
;  +14: Display progress (word, smoothed)
;  +16: Smooth speed (word, per frame)
;  +18: Anim frame (word)
;  +20: Anim timer (word)
;  +22: Tip index (word)
;  +24: Tip timer (word)
;  +26: Tips pointer (long, array of string ptrs)
;  +30: Tip count (word)
;  +32: Draw callback (long)
;  +36: Flags (word)
;-----------------------------------------------------------

LOAD_TASKS      equ 0
LOAD_TCNT       equ 4
LOAD_CURR       equ 6
LOAD_TOTWEIGHT  equ 8
LOAD_COMPWT     equ 10
LOAD_PROGRESS   equ 12
LOAD_DISPLAY    equ 14
LOAD_SMOOTH     equ 16
LOAD_ANIMFRM    equ 18
LOAD_ANIMTM     equ 20
LOAD_TIPIDX     equ 22
LOAD_TIPTM      equ 24
LOAD_TIPS       equ 26
LOAD_TIPCNT     equ 30
LOAD_DRAWCB     equ 32
LOAD_FLAGS      equ 36
LOAD_SIZE       equ 38

; Loading flags
LOADF_ACTIVE    equ $0001
LOADF_DONE      equ $0002
LOADF_ERROR     equ $0004
LOADF_SHOWTIPS  equ $0008
LOADF_ANIMATE   equ $0010

;-----------------------------------------------------------
; _LoadScreenInit - Initialize loading screen
;
; INPUT:
;   &scr = screen structure
;   &tasks = task array
;   &count = number of tasks
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenInit &scr,&tasks,&count
&lab    lda #<&tasks
        sta &scr+LOAD_TASKS
        lda #>&tasks
        sta &scr+LOAD_TASKS+2
        lda #&count
        sta &scr+LOAD_TCNT
        stz &scr+LOAD_CURR
        ; Calculate total weight
        stz @lsi_total
        lda #&count
        sta @lsi_cnt
        ldy #LTASK_WEIGHT
@lsi_wloop
        lda [&scr+LOAD_TASKS],y
        clc
        adc @lsi_total
        sta @lsi_total
        tya
        clc
        adc #LTASK_SIZE
        tay
        dec @lsi_cnt
        bne @lsi_wloop
        lda @lsi_total
        sta &scr+LOAD_TOTWEIGHT
        stz &scr+LOAD_COMPWT
        stz &scr+LOAD_PROGRESS
        stz &scr+LOAD_DISPLAY
        lda #2                  ; Smooth speed
        sta &scr+LOAD_SMOOTH
        stz &scr+LOAD_ANIMFRM
        stz &scr+LOAD_ANIMTM
        stz &scr+LOAD_TIPIDX
        lda #300                ; Tip every 5 seconds
        sta &scr+LOAD_TIPTM
        stz &scr+LOAD_TIPS
        stz &scr+LOAD_TIPS+2
        stz &scr+LOAD_TIPCNT
        stz &scr+LOAD_DRAWCB
        stz &scr+LOAD_DRAWCB+2
        lda #LOADF_ACTIVE+LOADF_ANIMATE
        sta &scr+LOAD_FLAGS
        ; Initialize task status
        lda #&count
        sta @lsi_cnt
        ldy #LTASK_STATUS
@lsi_sloop
        lda #LTASKS_PENDING
        sta [&scr+LOAD_TASKS],y
        tya
        clc
        adc #LTASK_SIZE
        tay
        dec @lsi_cnt
        bne @lsi_sloop
        bra @lsi_exit
@lsi_total ds 2
@lsi_cnt ds 2
@lsi_exit
        MEND

;-----------------------------------------------------------
; _LoadScreenSetTips - Set loading tips
;
; INPUT:
;   &scr = screen structure
;   &tips = array of string pointers
;   &count = number of tips
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenSetTips &scr,&tips,&count
&lab    lda #<&tips
        sta &scr+LOAD_TIPS
        lda #>&tips
        sta &scr+LOAD_TIPS+2
        lda #&count
        sta &scr+LOAD_TIPCNT
        lda &scr+LOAD_FLAGS
        ora #LOADF_SHOWTIPS
        sta &scr+LOAD_FLAGS
        MEND

;-----------------------------------------------------------
; _LoadScreenSetDrawCallback - Set draw callback
;
; INPUT:
;   &scr = screen structure
;   &callback = callback (A=progress, X=anim, Y=tip idx)
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenSetDrawCallback &scr,&callback
&lab    lda #<&callback
        sta &scr+LOAD_DRAWCB
        lda #>&callback
        sta &scr+LOAD_DRAWCB+2
        MEND

;-----------------------------------------------------------
; _LoadScreenUpdate - Update loading screen
;
; INPUT:
;   &scr = screen structure
;
; OUTPUT:
;   C = set if loading complete
;
; Call once per frame during loading.
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenUpdate &scr
&lab    ; Check if done
        lda &scr+LOAD_FLAGS
        and #LOADF_DONE
        bne @lsu_done
        ; Execute current task
        lda &scr+LOAD_CURR
        cmp &scr+LOAD_TCNT
        bcs @lsu_alldone
        ; Calculate task offset
        asl a
        sta @lsu_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @lsu_off            ; *10
        sta @lsu_off
        ; Check if pending
        clc
        adc #LTASK_STATUS
        tay
        lda [&scr+LOAD_TASKS],y
        cmp #LTASKS_PENDING
        bne @lsu_chkdone
        ; Start task
        lda #LTASKS_RUNNING
        sta [&scr+LOAD_TASKS],y
        ; Call callback
        ldy @lsu_off
        lda [&scr+LOAD_TASKS],y         ; Callback low
        sta @lsu_cblo
        iny
        iny
        lda [&scr+LOAD_TASKS],y         ; Callback high
        sta @lsu_cbhi
        ora @lsu_cblo
        beq @lsu_taskdone               ; No callback = instant done
        jsr @lsu_call
        bra @lsu_chkdone
@lsu_taskdone
        ; Task complete
        ldy @lsu_off
        tya
        clc
        adc #LTASK_STATUS
        tay
        lda #LTASKS_DONE
        sta [&scr+LOAD_TASKS],y
        ; Add weight
        ldy @lsu_off
        tya
        clc
        adc #LTASK_WEIGHT
        tay
        lda [&scr+LOAD_TASKS],y
        clc
        adc &scr+LOAD_COMPWT
        sta &scr+LOAD_COMPWT
        ; Next task
        inc &scr+LOAD_CURR
@lsu_chkdone
        ; Check if task is done
        ldy @lsu_off
        tya
        clc
        adc #LTASK_STATUS
        tay
        lda [&scr+LOAD_TASKS],y
        cmp #LTASKS_DONE
        beq @lsu_taskdone
        ; Update progress
@lsu_updprog
        ; Progress = completed * 100 / total
        lda &scr+LOAD_COMPWT
        sta @lsu_prod
        lda #100
        jsr @lsu_mul
        lda @lsu_prod
        ; Divide by total weight
        ldx &scr+LOAD_TOTWEIGHT
        jsr @lsu_div
        sta &scr+LOAD_PROGRESS
        ; Smooth display progress
        lda &scr+LOAD_DISPLAY
        cmp &scr+LOAD_PROGRESS
        bcs @lsu_anim
        clc
        adc &scr+LOAD_SMOOTH
        cmp &scr+LOAD_PROGRESS
        bcc @lsu_setdisp
        lda &scr+LOAD_PROGRESS
@lsu_setdisp
        sta &scr+LOAD_DISPLAY
@lsu_anim
        ; Update animation
        lda &scr+LOAD_FLAGS
        and #LOADF_ANIMATE
        beq @lsu_tips
        inc &scr+LOAD_ANIMTM
        lda &scr+LOAD_ANIMTM
        cmp #6
        bcc @lsu_tips
        stz &scr+LOAD_ANIMTM
        inc &scr+LOAD_ANIMFRM
        lda &scr+LOAD_ANIMFRM
        cmp #4
        bcc @lsu_tips
        stz &scr+LOAD_ANIMFRM
@lsu_tips
        ; Update tips
        lda &scr+LOAD_FLAGS
        and #LOADF_SHOWTIPS
        beq @lsu_draw
        dec &scr+LOAD_TIPTM
        bne @lsu_draw
        ; Next tip
        lda #300
        sta &scr+LOAD_TIPTM
        inc &scr+LOAD_TIPIDX
        lda &scr+LOAD_TIPIDX
        cmp &scr+LOAD_TIPCNT
        bcc @lsu_draw
        stz &scr+LOAD_TIPIDX
@lsu_draw
        ; Call draw callback
        lda &scr+LOAD_DRAWCB+2
        ora &scr+LOAD_DRAWCB
        beq @lsu_notdone
        ldy &scr+LOAD_TIPIDX
        ldx &scr+LOAD_ANIMFRM
        lda &scr+LOAD_DISPLAY
        jsr @lsu_drawcb
@lsu_notdone
        clc
        bra @lsu_exit
@lsu_alldone
        lda &scr+LOAD_FLAGS
        ora #LOADF_DONE
        sta &scr+LOAD_FLAGS
        lda #100
        sta &scr+LOAD_PROGRESS
        sta &scr+LOAD_DISPLAY
@lsu_done
        sec
        bra @lsu_exit
        ; Multiply A * @lsu_prod -> @lsu_prod
@lsu_mul
        sta @lsu_m2
        stz @lsu_mres
        ldx #16
@lsu_mloop
        lsr @lsu_m2
        bcc @lsu_mnext
        lda @lsu_mres
        clc
        adc @lsu_prod
        sta @lsu_mres
@lsu_mnext
        asl @lsu_prod
        dex
        bne @lsu_mloop
        lda @lsu_mres
        sta @lsu_prod
        rts
        ; Divide A / X -> A
@lsu_div
        cpx #0
        beq @lsu_divz
        stx @lsu_div2
        stz @lsu_quot
        ldx #16
@lsu_dloop
        asl a
        rol @lsu_quot
        sec
        sbc @lsu_div2
        bcs @lsu_dnext
        clc
        adc @lsu_div2
@lsu_dnext
        rol @lsu_quot
        dex
        bne @lsu_dloop
        lda @lsu_quot
@lsu_divz
        rts
@lsu_call
        jml [@lsu_cblo]
@lsu_drawcb
        jml [&scr+LOAD_DRAWCB]
@lsu_exit
        bra @lsu_end
@lsu_off ds 2
@lsu_cblo ds 2
@lsu_cbhi ds 2
@lsu_prod ds 2
@lsu_m2 ds 2
@lsu_mres ds 2
@lsu_div2 ds 2
@lsu_quot ds 2
@lsu_end
        MEND

;-----------------------------------------------------------
; _LoadScreenGetProgress - Get current progress
;
; INPUT:
;   &scr = screen structure
;
; OUTPUT:
;   A = progress (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenGetProgress &scr
&lab    lda &scr+LOAD_DISPLAY
        MEND

;-----------------------------------------------------------
; _LoadScreenIsDone - Check if loading done
;
; INPUT:
;   &scr = screen structure
;
; OUTPUT:
;   Z = clear if done
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenIsDone &scr
&lab    lda &scr+LOAD_FLAGS
        and #LOADF_DONE
        MEND

;-----------------------------------------------------------
; _LoadScreenTaskDone - Mark current task complete
;
; INPUT:
;   &scr = screen structure
;
; Call from within task callback when async task completes.
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenTaskDone &scr
&lab    lda &scr+LOAD_CURR
        asl a
        sta @lstd_off
        asl a
        asl a
        clc
        adc @lstd_off           ; *10
        clc
        adc #LTASK_STATUS
        tay
        lda #LTASKS_DONE
        sta [&scr+LOAD_TASKS],y
        ; Add weight
        lda &scr+LOAD_CURR
        asl a
        sta @lstd_off
        asl a
        asl a
        clc
        adc @lstd_off
        clc
        adc #LTASK_WEIGHT
        tay
        lda [&scr+LOAD_TASKS],y
        clc
        adc &scr+LOAD_COMPWT
        sta &scr+LOAD_COMPWT
        ; Next task
        inc &scr+LOAD_CURR
        bra @lstd_exit
@lstd_off ds 2
@lstd_exit
        MEND

;-----------------------------------------------------------
; _LoadScreenReset - Reset for another load
;
; INPUT:
;   &scr = screen structure
;-----------------------------------------------------------
        MACRO
&lab    _LoadScreenReset &scr
&lab    stz &scr+LOAD_CURR
        stz &scr+LOAD_COMPWT
        stz &scr+LOAD_PROGRESS
        stz &scr+LOAD_DISPLAY
        stz &scr+LOAD_ANIMFRM
        stz &scr+LOAD_ANIMTM
        lda &scr+LOAD_FLAGS
        and #$FFFF-LOADF_DONE-LOADF_ERROR
        sta &scr+LOAD_FLAGS
        ; Reset task status
        lda &scr+LOAD_TCNT
        sta @lsr_cnt
        ldy #LTASK_STATUS
@lsr_loop
        lda #LTASKS_PENDING
        sta [&scr+LOAD_TASKS],y
        tya
        clc
        adc #LTASK_SIZE
        tay
        dec @lsr_cnt
        bne @lsr_loop
        bra @lsr_exit
@lsr_cnt ds 2
@lsr_exit
        MEND




