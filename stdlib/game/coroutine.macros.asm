;-----------------------------------------------------------
; coroutine.macros.asm - Simple Coroutine System
; Part of the Rosetta Standard Library
;
; Provides cooperative multitasking for games:
; - Yield execution and resume later
; - Wait for conditions or frames
; - Multiple concurrent coroutines
;-----------------------------------------------------------

;-----------------------------------------------------------
; COROUTINE STRUCTURE
;
;   +0: State (word): 0=inactive, 1=running, 2=waiting
;   +2: Resume address (long)
;   +6: Wait counter (word)
;   +8: Wait type (word)
;  +10: User data (word)
;  +12: Stack save area (for registers)
;-----------------------------------------------------------

CORO_STATE      equ 0
CORO_RESUME     equ 2
CORO_WAIT       equ 6
CORO_WAITTYPE   equ 8
CORO_USERDATA   equ 10
CORO_STACK      equ 12
CORO_SIZE       equ 20

; Coroutine states
COROST_INACTIVE equ 0
COROST_RUNNING  equ 1
COROST_WAITING  equ 2
COROST_DONE     equ 3

; Wait types
COROWAIT_NONE   equ 0
COROWAIT_FRAMES equ 1           ; Wait N frames
COROWAIT_COND   equ 2           ; Wait for condition
COROWAIT_EVENT  equ 3           ; Wait for event

;-----------------------------------------------------------
; COROUTINE MANAGER STRUCTURE
;
;   +0: Coroutine array pointer (long)
;   +4: Max coroutines (word)
;   +6: Active count (word)
;   +8: Current index (word)
;-----------------------------------------------------------

COROMGR_DATA    equ 0
COROMGR_MAX     equ 4
COROMGR_ACTIVE  equ 6
COROMGR_CURRENT equ 8
COROMGR_SIZE    equ 10

;-----------------------------------------------------------
; _CoroMgrInit - Initialize coroutine manager
;
; INPUT:
;   &mgr = manager structure
;   &data = coroutine array
;   &max = maximum coroutines
;-----------------------------------------------------------
        MACRO
&lab    _CoroMgrInit &mgr,&data,&max
&lab    lda #<&data
        sta &mgr+COROMGR_DATA
        lda #>&data
        sta &mgr+COROMGR_DATA+2
        lda #&max
        sta &mgr+COROMGR_MAX
        stz &mgr+COROMGR_ACTIVE
        stz &mgr+COROMGR_CURRENT
        ; Clear all coroutines
        ldx #0
@cmi_lp cpx #&max
        bcs @cmi_done
        ; Calculate offset
        txa
        asl a
        asl a                   ; *4
        sta @cmi_t
        asl a
        asl a                   ; *16
        clc
        adc @cmi_t              ; *20 = CORO_SIZE
        tay
        ; Clear state
        lda #COROST_INACTIVE
        sta [&mgr+COROMGR_DATA],y
        inx
        bra @cmi_lp
@cmi_done
        bra @cmi_exit
@cmi_t  ds 2
@cmi_exit
        MEND

;-----------------------------------------------------------
; _CoroStart - Start a new coroutine
;
; INPUT:
;   &mgr = manager structure
;   &routine = coroutine routine address
;
; OUTPUT:
;   A = coroutine index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _CoroStart &mgr,&routine
&lab    ; Find free slot
        ldx #0
@cs_find
        cpx &mgr+COROMGR_MAX
        bcs @cs_full
        ; Calculate offset
        txa
        asl a
        asl a
        sta @cs_t
        asl a
        asl a
        clc
        adc @cs_t
        tay
        ; Check state
        lda [&mgr+COROMGR_DATA],y
        cmp #COROST_INACTIVE
        beq @cs_found
        cmp #COROST_DONE
        beq @cs_found
        inx
        bra @cs_find
@cs_found
        ; Initialize coroutine
        sty @cs_off
        lda #COROST_RUNNING
        sta [&mgr+COROMGR_DATA],y
        ; Set resume address
        iny
        iny
        lda #<&routine
        sta [&mgr+COROMGR_DATA],y
        iny
        iny
        lda #>&routine
        sta [&mgr+COROMGR_DATA],y
        ; Clear wait
        ldy @cs_off
        tya
        clc
        adc #CORO_WAIT
        tay
        lda #0
        sta [&mgr+COROMGR_DATA],y
        ; Increment active
        inc &mgr+COROMGR_ACTIVE
        ; Return index
        txa
        bra @cs_done
@cs_full
        lda #$FFFF
@cs_done
        bra @cs_exit
@cs_t   ds 2
@cs_off ds 2
@cs_exit
        MEND

;-----------------------------------------------------------
; _CoroUpdate - Update all coroutines
;
; INPUT:
;   &mgr = manager structure
;
; Runs each active coroutine until it yields.
;-----------------------------------------------------------
        MACRO
&lab    _CoroUpdate &mgr
&lab    ldx #0
@cu_lp  cpx &mgr+COROMGR_MAX
        bcs @cu_done
        stx &mgr+COROMGR_CURRENT
        ; Calculate offset
        txa
        asl a
        asl a
        sta @cu_t
        asl a
        asl a
        clc
        adc @cu_t
        tay
        sty @cu_off
        ; Check state
        lda [&mgr+COROMGR_DATA],y
        cmp #COROST_RUNNING
        beq @cu_run
        cmp #COROST_WAITING
        beq @cu_wait
        bra @cu_next
@cu_wait
        ; Check wait type
        tya
        clc
        adc #CORO_WAITTYPE
        tay
        lda [&mgr+COROMGR_DATA],y
        cmp #COROWAIT_FRAMES
        bne @cu_next
        ; Decrement frame counter
        ldy @cu_off
        tya
        clc
        adc #CORO_WAIT
        tay
        lda [&mgr+COROMGR_DATA],y
        beq @cu_resume
        dec a
        sta [&mgr+COROMGR_DATA],y
        bra @cu_next
@cu_resume
        ; Resume - set to running
        ldy @cu_off
        lda #COROST_RUNNING
        sta [&mgr+COROMGR_DATA],y
@cu_run
        ; Get resume address and call
        ldy @cu_off
        iny
        iny
        lda [&mgr+COROMGR_DATA],y
        sta @cu_addr
        iny
        iny
        lda [&mgr+COROMGR_DATA],y
        sta @cu_addr+2
        ; Call coroutine
        jsr @cu_call
@cu_next
        ldx &mgr+COROMGR_CURRENT
        inx
        bra @cu_lp
@cu_done
        bra @cu_exit
@cu_call
        jml [@cu_addr]
@cu_t   ds 2
@cu_off ds 2
@cu_addr ds 4
@cu_exit
        MEND

;-----------------------------------------------------------
; _CoroYield - Yield execution (call from coroutine)
;
; INPUT:
;   &mgr = manager structure
;
; Saves resume point and returns to caller.
;-----------------------------------------------------------
        MACRO
&lab    _CoroYield &mgr
&lab    ; Get current coroutine offset
        lda &mgr+COROMGR_CURRENT
        asl a
        asl a
        sta @cy_t
        asl a
        asl a
        clc
        adc @cy_t
        clc
        adc #CORO_RESUME
        tay
        ; Save return address (from stack) as resume point
        ; The RTS address is on stack
        pla
        sta [&mgr+COROMGR_DATA],y
        iny
        iny
        pla
        sta [&mgr+COROMGR_DATA],y
        ; Return (will continue at CoroUpdate's next iteration)
        rts
@cy_t   ds 2
        MEND

;-----------------------------------------------------------
; _CoroWait - Wait for N frames
;
; INPUT:
;   &mgr = manager structure
;   A = frames to wait
;-----------------------------------------------------------
        MACRO
&lab    _CoroWait &mgr
&lab    sta @cw_frames
        ; Get current coroutine offset
        lda &mgr+COROMGR_CURRENT
        asl a
        asl a
        sta @cw_t
        asl a
        asl a
        clc
        adc @cw_t
        tay
        ; Set state to waiting
        lda #COROST_WAITING
        sta [&mgr+COROMGR_DATA],y
        ; Set wait counter
        tya
        clc
        adc #CORO_WAIT
        tay
        lda @cw_frames
        sta [&mgr+COROMGR_DATA],y
        ; Set wait type
        iny
        iny
        lda #COROWAIT_FRAMES
        sta [&mgr+COROMGR_DATA],y
        ; Save resume point
        lda &mgr+COROMGR_CURRENT
        asl a
        asl a
        sta @cw_t
        asl a
        asl a
        clc
        adc @cw_t
        clc
        adc #CORO_RESUME
        tay
        pla
        sta [&mgr+COROMGR_DATA],y
        iny
        iny
        pla
        sta [&mgr+COROMGR_DATA],y
        rts
@cw_frames ds 2
@cw_t   ds 2
        MEND

;-----------------------------------------------------------
; _CoroStop - Stop a coroutine
;
; INPUT:
;   &mgr = manager structure
;   A = coroutine index
;-----------------------------------------------------------
        MACRO
&lab    _CoroStop &mgr
&lab    ; Calculate offset
        asl a
        asl a
        sta @cst_t
        asl a
        asl a
        clc
        adc @cst_t
        tay
        ; Set state to done
        lda #COROST_DONE
        sta [&mgr+COROMGR_DATA],y
        ; Decrement active
        dec &mgr+COROMGR_ACTIVE
        bra @cst_exit
@cst_t  ds 2
@cst_exit
        MEND

;-----------------------------------------------------------
; _CoroEnd - End current coroutine (call from coroutine)
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CoroEnd &mgr
&lab    lda &mgr+COROMGR_CURRENT
        _CoroStop &mgr
        ; Pop return address and exit
        pla
        pla
        rts
        MEND

;-----------------------------------------------------------
; _CoroIsActive - Check if coroutine is active
;
; INPUT:
;   &mgr = manager structure
;   A = coroutine index
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _CoroIsActive &mgr
&lab    asl a
        asl a
        sta @cia_t
        asl a
        asl a
        clc
        adc @cia_t
        tay
        lda [&mgr+COROMGR_DATA],y
        cmp #COROST_RUNNING
        beq @cia_yes
        cmp #COROST_WAITING
        beq @cia_yes
        lda #0
        bra @cia_done
@cia_yes
        lda #1
@cia_done
        bra @cia_exit
@cia_t  ds 2
@cia_exit
        MEND


