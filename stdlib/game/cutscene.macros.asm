;-----------------------------------------------------------
; cutscene.macros.asm - Cutscene/Cinematic System
; Part of the Rosetta Standard Library
;
; Provides scripted sequence playback:
; - Timed actions and waits
; - Camera movements
; - Dialog sequences
; - Fade transitions
; - Skip support
;-----------------------------------------------------------

;-----------------------------------------------------------
; CUTSCENE ACTION STRUCTURE
;
;   +0: Action type (word)
;   +2: Parameter 1 (word)
;   +4: Parameter 2 (word)
;   +6: Parameter 3 (word)
;   +8: Duration (word, frames)
;-----------------------------------------------------------

CSACT_TYPE      equ 0
CSACT_P1        equ 2
CSACT_P2        equ 4
CSACT_P3        equ 6
CSACT_DUR       equ 8
CSACT_SIZE      equ 10

; Action types
CSTYPE_END      equ 0           ; End of cutscene
CSTYPE_WAIT     equ 1           ; Wait for duration
CSTYPE_FADEIN   equ 2           ; Fade from black
CSTYPE_FADEOUT  equ 3           ; Fade to black
CSTYPE_DIALOG   equ 4           ; Show dialog (P1=text ID)
CSTYPE_MOVECAM  equ 5           ; Move camera (P1=X, P2=Y)
CSTYPE_MOVEENT  equ 6           ; Move entity (P1=ID, P2=X, P3=Y)
CSTYPE_ANIM     equ 7           ; Play animation (P1=entity, P2=anim)
CSTYPE_SOUND    equ 8           ; Play sound (P1=sound ID)
CSTYPE_MUSIC    equ 9           ; Change music (P1=track ID)
CSTYPE_SETFLAG  equ 10          ; Set game flag (P1=flag)
CSTYPE_SPAWN    equ 11          ; Spawn entity (P1=type, P2=X, P3=Y)
CSTYPE_DESPAWN  equ 12          ; Remove entity (P1=ID)
CSTYPE_CALLBACK equ 13          ; Call function (P1/P2=address)
CSTYPE_SHAKE    equ 14          ; Screen shake (P1=intensity)
CSTYPE_FLASH    equ 15          ; Screen flash (P1=color)
CSTYPE_PARALLEL equ 16          ; Start parallel actions
CSTYPE_ENDPAR   equ 17          ; End parallel block
CSTYPE_BRANCH   equ 18          ; Branch if flag (P1=flag, P2=offset)

;-----------------------------------------------------------
; CUTSCENE MANAGER STRUCTURE
;
;   +0: Action array pointer (long)
;   +4: Action count (word)
;   +6: Current action index (word)
;   +8: Action timer (word)
;  +10: Status (word)
;  +12: Skip requested (word)
;  +14: Dialog callback (long)
;  +18: Camera callback (long)
;  +22: Parallel depth (word)
;  +24: Parallel timers (word * 4)
;-----------------------------------------------------------

CSMGR_DATA      equ 0
CSMGR_COUNT     equ 4
CSMGR_CURRENT   equ 6
CSMGR_TIMER     equ 8
CSMGR_STATUS    equ 10
CSMGR_SKIP      equ 12
CSMGR_DIALOGCB  equ 14
CSMGR_CAMERACB  equ 18
CSMGR_PARDEPTH  equ 22
CSMGR_PARTIMERS equ 24
CSMGR_SIZE      equ 32

; Cutscene status
CSSTAT_IDLE     equ 0
CSSTAT_PLAYING  equ 1
CSSTAT_PAUSED   equ 2
CSSTAT_FINISHED equ 3

;-----------------------------------------------------------
; _CutsceneMgrInit - Initialize cutscene manager
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneMgrInit &mgr
&lab    stz &mgr+CSMGR_DATA
        stz &mgr+CSMGR_DATA+2
        stz &mgr+CSMGR_COUNT
        stz &mgr+CSMGR_CURRENT
        stz &mgr+CSMGR_TIMER
        lda #CSSTAT_IDLE
        sta &mgr+CSMGR_STATUS
        stz &mgr+CSMGR_SKIP
        stz &mgr+CSMGR_DIALOGCB
        stz &mgr+CSMGR_DIALOGCB+2
        stz &mgr+CSMGR_CAMERACB
        stz &mgr+CSMGR_CAMERACB+2
        stz &mgr+CSMGR_PARDEPTH
        MEND

;-----------------------------------------------------------
; _CutsceneSetCallbacks - Set dialog and camera callbacks
;
; INPUT:
;   &mgr = manager structure
;   &dialogcb = dialog display callback
;   &cameracb = camera move callback
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneSetCallbacks &mgr,&dialogcb,&cameracb
&lab    lda #<&dialogcb
        sta &mgr+CSMGR_DIALOGCB
        lda #>&dialogcb
        sta &mgr+CSMGR_DIALOGCB+2
        lda #<&cameracb
        sta &mgr+CSMGR_CAMERACB
        lda #>&cameracb
        sta &mgr+CSMGR_CAMERACB+2
        MEND

;-----------------------------------------------------------
; _CutsceneStart - Start playing a cutscene
;
; INPUT:
;   &mgr = manager structure
;   &data = action array
;   &count = number of actions
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneStart &mgr,&data,&count
&lab    lda #<&data
        sta &mgr+CSMGR_DATA
        lda #>&data
        sta &mgr+CSMGR_DATA+2
        lda #&count
        sta &mgr+CSMGR_COUNT
        stz &mgr+CSMGR_CURRENT
        stz &mgr+CSMGR_TIMER
        lda #CSSTAT_PLAYING
        sta &mgr+CSMGR_STATUS
        stz &mgr+CSMGR_SKIP
        stz &mgr+CSMGR_PARDEPTH
        MEND

;-----------------------------------------------------------
; _CutsceneUpdate - Update cutscene playback
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = status (CSSTAT_*)
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneUpdate &mgr
&lab    lda &mgr+CSMGR_STATUS
        cmp #CSSTAT_PLAYING
        bne @csu_done
        ; Check skip
        lda &mgr+CSMGR_SKIP
        beq @csu_notskip
        ; Skip to end
        lda #CSSTAT_FINISHED
        sta &mgr+CSMGR_STATUS
        bra @csu_done
@csu_notskip
        ; Check timer
        lda &mgr+CSMGR_TIMER
        beq @csu_next
        dec a
        sta &mgr+CSMGR_TIMER
        bra @csu_done
@csu_next
        ; Process next action
        lda &mgr+CSMGR_CURRENT
        cmp &mgr+CSMGR_COUNT
        bcs @csu_end
        ; Calculate offset
        asl a                   ; *2
        sta @csu_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @csu_t              ; *10 = CSACT_SIZE
        tay
        sty @csu_off
        ; Get action type
        lda [&mgr+CSMGR_DATA],y
        sta @csu_type
        ; Get duration
        tya
        clc
        adc #CSACT_DUR
        tay
        lda [&mgr+CSMGR_DATA],y
        sta &mgr+CSMGR_TIMER
        ; Process action
        lda @csu_type
        beq @csu_end            ; CSTYPE_END
        cmp #CSTYPE_WAIT
        beq @csu_advance
        cmp #CSTYPE_DIALOG
        beq @csu_dialog
        cmp #CSTYPE_MOVECAM
        beq @csu_camera
        ; Other actions - just advance
        bra @csu_advance
@csu_dialog
        ; Call dialog callback with text ID
        lda &mgr+CSMGR_DIALOGCB+2
        ora &mgr+CSMGR_DIALOGCB
        beq @csu_advance
        ldy @csu_off
        iny
        iny                     ; P1 = text ID
        lda [&mgr+CSMGR_DATA],y
        jsr @csu_dcall
        bra @csu_advance
@csu_dcall
        jml [&mgr+CSMGR_DIALOGCB]
@csu_camera
        ; Call camera callback with X,Y
        lda &mgr+CSMGR_CAMERACB+2
        ora &mgr+CSMGR_CAMERACB
        beq @csu_advance
        ldy @csu_off
        iny
        iny
        lda [&mgr+CSMGR_DATA],y ; P1 = X
        sta @csu_p1
        iny
        iny
        lda [&mgr+CSMGR_DATA],y ; P2 = Y
        tax
        lda @csu_p1
        jsr @csu_ccall
        bra @csu_advance
@csu_ccall
        jml [&mgr+CSMGR_CAMERACB]
@csu_advance
        inc &mgr+CSMGR_CURRENT
        bra @csu_done
@csu_end
        lda #CSSTAT_FINISHED
        sta &mgr+CSMGR_STATUS
@csu_done
        lda &mgr+CSMGR_STATUS
        bra @csu_exit
@csu_off ds 2
@csu_t  ds 2
@csu_type ds 2
@csu_p1 ds 2
@csu_exit
        MEND

;-----------------------------------------------------------
; _CutsceneSkip - Request skip
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneSkip &mgr
&lab    lda #1
        sta &mgr+CSMGR_SKIP
        MEND

;-----------------------------------------------------------
; _CutscenePause - Pause cutscene
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CutscenePause &mgr
&lab    lda &mgr+CSMGR_STATUS
        cmp #CSSTAT_PLAYING
        bne @csp_done
        lda #CSSTAT_PAUSED
        sta &mgr+CSMGR_STATUS
@csp_done
        MEND

;-----------------------------------------------------------
; _CutsceneResume - Resume cutscene
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneResume &mgr
&lab    lda &mgr+CSMGR_STATUS
        cmp #CSSTAT_PAUSED
        bne @csr_done
        lda #CSSTAT_PLAYING
        sta &mgr+CSMGR_STATUS
@csr_done
        MEND

;-----------------------------------------------------------
; _CutsceneIsPlaying - Check if cutscene is playing
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if playing
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneIsPlaying &mgr
&lab    lda &mgr+CSMGR_STATUS
        cmp #CSSTAT_PLAYING
        MEND

;-----------------------------------------------------------
; _CutsceneIsFinished - Check if cutscene finished
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if finished
;-----------------------------------------------------------
        MACRO
&lab    _CutsceneIsFinished &mgr
&lab    lda &mgr+CSMGR_STATUS
        cmp #CSSTAT_FINISHED
        MEND

;-----------------------------------------------------------
; CUTSCENE ACTION DATA MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _CSWait - Wait action
;-----------------------------------------------------------
        MACRO
&lab    _CSWait &frames
&lab    dc.w CSTYPE_WAIT,0,0,0,&frames
        MEND

;-----------------------------------------------------------
; _CSFadeIn - Fade in action
;-----------------------------------------------------------
        MACRO
&lab    _CSFadeIn &frames
&lab    dc.w CSTYPE_FADEIN,0,0,0,&frames
        MEND

;-----------------------------------------------------------
; _CSFadeOut - Fade out action
;-----------------------------------------------------------
        MACRO
&lab    _CSFadeOut &frames
&lab    dc.w CSTYPE_FADEOUT,0,0,0,&frames
        MEND

;-----------------------------------------------------------
; _CSDialog - Show dialog action
;-----------------------------------------------------------
        MACRO
&lab    _CSDialog &textid,&frames
&lab    dc.w CSTYPE_DIALOG,&textid,0,0,&frames
        MEND

;-----------------------------------------------------------
; _CSMoveCamera - Move camera action
;-----------------------------------------------------------
        MACRO
&lab    _CSMoveCamera &x,&y,&frames
&lab    dc.w CSTYPE_MOVECAM,&x,&y,0,&frames
        MEND

;-----------------------------------------------------------
; _CSSound - Play sound action
;-----------------------------------------------------------
        MACRO
&lab    _CSSound &soundid
&lab    dc.w CSTYPE_SOUND,&soundid,0,0,0
        MEND

;-----------------------------------------------------------
; _CSEnd - End cutscene marker
;-----------------------------------------------------------
        MACRO
&lab    _CSEnd
&lab    dc.w CSTYPE_END,0,0,0,0
        MEND


