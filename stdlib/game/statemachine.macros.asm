;-----------------------------------------------------------
; statemachine.macros.asm - State Machine Macros
; Part of the Rosetta Standard Library
;
; Provides macros for implementing finite state machines,
; commonly used in games for AI, game flow, and menus.
;-----------------------------------------------------------

;-----------------------------------------------------------
; STATE MACHINE STRUCTURE
;
;   +0: Current state (word)
;   +2: Previous state (word)
;   +4: State timer (frames in current state)
;   +6: State table pointer (long)
;  +10: State count (word)
;  +12: User data (long, optional context pointer)
;-----------------------------------------------------------

SM_STATE        equ 0
SM_PREVSTATE    equ 2
SM_TIMER        equ 4
SM_TABLE        equ 6
SM_COUNT        equ 10
SM_USERDATA     equ 12
SM_SIZE         equ 16

;-----------------------------------------------------------
; STATE TABLE ENTRY STRUCTURE
;
; Each state has an entry with function pointers:
;   +0: Enter function (called when entering state)
;   +4: Update function (called every frame)
;   +8: Exit function (called when leaving state)
;  +12: State name pointer (for debugging, optional)
;
; Function signature: void func(state_machine *sm)
; Pass SM pointer in direct page or A register.
;-----------------------------------------------------------

ST_ENTER        equ 0
ST_UPDATE       equ 4
ST_EXIT         equ 8
ST_NAME         equ 12
ST_ENTRYSIZE    equ 16

;-----------------------------------------------------------
; _SMInit - Initialize state machine
;
; INPUT:
;   &sm = state machine structure address
;   &table = state table address
;   &count = number of states
;   &initial = initial state (0-based)
;-----------------------------------------------------------
        MACRO
&lab    _SMInit &sm,&table,&count,&initial
&lab    lda #&initial
        sta &sm+SM_STATE
        stz &sm+SM_PREVSTATE
        stz &sm+SM_TIMER
        lda #<&table
        sta &sm+SM_TABLE
        lda #>&table
        sta &sm+SM_TABLE+2
        lda #&count
        sta &sm+SM_COUNT
        stz &sm+SM_USERDATA
        stz &sm+SM_USERDATA+2
        ; Call initial state's enter function
        _SMCallEnter &sm
        MEND

;-----------------------------------------------------------
; _SMSetUserData - Set user data pointer
;
; INPUT:
;   &sm = state machine
;   X:A = user data pointer
;-----------------------------------------------------------
        MACRO
&lab    _SMSetUserData &sm
&lab    sta &sm+SM_USERDATA
        stx &sm+SM_USERDATA+2
        MEND

;-----------------------------------------------------------
; _SMUpdate - Update state machine (call once per frame)
;
; INPUT:
;   &sm = state machine structure
;
; Increments timer and calls current state's update function.
;-----------------------------------------------------------
        MACRO
&lab    _SMUpdate &sm
&lab    ; Increment timer
        inc &sm+SM_TIMER
        ; Call update function
        _SMCallUpdate &sm
        MEND

;-----------------------------------------------------------
; _SMChangeState - Transition to new state
;
; INPUT:
;   &sm = state machine
;   A = new state number
;
; Calls exit on old state, enter on new state.
;-----------------------------------------------------------
        MACRO
&lab    _SMChangeState &sm
&lab    cmp &sm+SM_STATE
        beq @smc_done           ; Already in this state
        pha                     ; Save new state
        ; Call exit on current state
        _SMCallExit &sm
        ; Update state
        lda &sm+SM_STATE
        sta &sm+SM_PREVSTATE
        pla
        sta &sm+SM_STATE
        stz &sm+SM_TIMER        ; Reset timer
        ; Call enter on new state
        _SMCallEnter &sm
@smc_done
        MEND

;-----------------------------------------------------------
; _SMGetState - Get current state
;
; INPUT:
;   &sm = state machine
;
; OUTPUT:
;   A = current state number
;-----------------------------------------------------------
        MACRO
&lab    _SMGetState &sm
&lab    lda &sm+SM_STATE
        MEND

;-----------------------------------------------------------
; _SMGetPrevState - Get previous state
;
; INPUT:
;   &sm = state machine
;
; OUTPUT:
;   A = previous state number
;-----------------------------------------------------------
        MACRO
&lab    _SMGetPrevState &sm
&lab    lda &sm+SM_PREVSTATE
        MEND

;-----------------------------------------------------------
; _SMGetTimer - Get frames in current state
;
; INPUT:
;   &sm = state machine
;
; OUTPUT:
;   A = timer value
;-----------------------------------------------------------
        MACRO
&lab    _SMGetTimer &sm
&lab    lda &sm+SM_TIMER
        MEND

;-----------------------------------------------------------
; _SMCallEnter - Call current state's enter function
;
; INPUT:
;   &sm = state machine
;-----------------------------------------------------------
        MACRO
&lab    _SMCallEnter &sm
&lab    ; Calculate table entry address
        lda &sm+SM_STATE
        asl a
        asl a
        asl a
        asl a                   ; *16 (ST_ENTRYSIZE)
        clc
        adc &sm+SM_TABLE
        sta @sce_ptr
        lda &sm+SM_TABLE+2
        adc #0
        sta @sce_ptr+2
        ; Get enter function pointer
        lda (@sce_ptr)
        sta @sce_func
        ldy #2
        lda (@sce_ptr),y
        sta @sce_func+2
        ; Call if not null
        ora @sce_func
        beq @sce_done
        lda #<&sm               ; Pass SM pointer in A
        jsr @sce_call
        bra @sce_done
@sce_call
        jml [@sce_func]
@sce_done
        bra @sce_exit
@sce_ptr ds 4
@sce_func ds 4
@sce_exit
        MEND

;-----------------------------------------------------------
; _SMCallUpdate - Call current state's update function
;
; INPUT:
;   &sm = state machine
;-----------------------------------------------------------
        MACRO
&lab    _SMCallUpdate &sm
&lab    ; Calculate table entry address
        lda &sm+SM_STATE
        asl a
        asl a
        asl a
        asl a                   ; *16
        clc
        adc &sm+SM_TABLE
        sta @scu_ptr
        lda &sm+SM_TABLE+2
        adc #0
        sta @scu_ptr+2
        ; Get update function pointer (offset 4)
        ldy #ST_UPDATE
        lda (@scu_ptr),y
        sta @scu_func
        iny
        iny
        lda (@scu_ptr),y
        sta @scu_func+2
        ; Call if not null
        ora @scu_func
        beq @scu_done
        lda #<&sm
        jsr @scu_call
        bra @scu_done
@scu_call
        jml [@scu_func]
@scu_done
        bra @scu_exit
@scu_ptr ds 4
@scu_func ds 4
@scu_exit
        MEND

;-----------------------------------------------------------
; _SMCallExit - Call current state's exit function
;
; INPUT:
;   &sm = state machine
;-----------------------------------------------------------
        MACRO
&lab    _SMCallExit &sm
&lab    ; Calculate table entry address
        lda &sm+SM_STATE
        asl a
        asl a
        asl a
        asl a                   ; *16
        clc
        adc &sm+SM_TABLE
        sta @scx_ptr
        lda &sm+SM_TABLE+2
        adc #0
        sta @scx_ptr+2
        ; Get exit function pointer (offset 8)
        ldy #ST_EXIT
        lda (@scx_ptr),y
        sta @scx_func
        iny
        iny
        lda (@scx_ptr),y
        sta @scx_func+2
        ; Call if not null
        ora @scx_func
        beq @scx_done
        lda #<&sm
        jsr @scx_call
        bra @scx_done
@scx_call
        jml [@scx_func]
@scx_done
        bra @scx_exit
@scx_ptr ds 4
@scx_func ds 4
@scx_exit
        MEND

;-----------------------------------------------------------
; STATE TABLE BUILDING MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _StateEntry - Define a state table entry
;
; INPUT:
;   &enter = enter function (or 0)
;   &update = update function (or 0)
;   &exit = exit function (or 0)
;   &name = name string pointer (or 0)
;-----------------------------------------------------------
        MACRO
&lab    _StateEntry &enter,&update,&exit,&name
&lab    dc.l &enter
        dc.l &update
        dc.l &exit
        dc.l &name
        MEND

;-----------------------------------------------------------
; _StateEntrySimple - Define state with just update
;
; INPUT:
;   &update = update function
;-----------------------------------------------------------
        MACRO
&lab    _StateEntrySimple &update
&lab    dc.l 0                  ; No enter
        dc.l &update
        dc.l 0                  ; No exit
        dc.l 0                  ; No name
        MEND

;-----------------------------------------------------------
; COMMON GAME STATES
;-----------------------------------------------------------

; Standard game state indices (suggestions)
GSTATE_INIT     equ 0           ; Initialization
GSTATE_TITLE    equ 1           ; Title screen
GSTATE_MENU     equ 2           ; Main menu
GSTATE_PLAY     equ 3           ; Gameplay
GSTATE_PAUSE    equ 4           ; Paused
GSTATE_GAMEOVER equ 5           ; Game over
GSTATE_WIN      equ 6           ; Victory
GSTATE_CREDITS  equ 7           ; Credits


