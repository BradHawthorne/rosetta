;-----------------------------------------------------------
; scene.macros.asm - Scene Management System
; Part of the Rosetta Standard Library
;
; Provides scene/screen management for games:
; - Scene stack for push/pop navigation
; - Scene lifecycle (enter, update, exit)
; - Transition support
; - Scene registry
;-----------------------------------------------------------

;-----------------------------------------------------------
; SCENE DEFINITION STRUCTURE
;
;   +0: Enter callback (long)
;   +4: Update callback (long)
;   +8: Draw callback (long)
;  +12: Exit callback (long)
;  +16: Scene flags (word)
;-----------------------------------------------------------

SCENE_ENTER     equ 0
SCENE_UPDATE    equ 4
SCENE_DRAW      equ 8
SCENE_EXIT      equ 12
SCENE_FLAGS     equ 16
SCENE_SIZE      equ 18

; Scene flags
SCENEF_MODAL    equ $0001       ; Block scenes below
SCENEF_TRANS    equ $0002       ; Transparent (draw below)
SCENEF_PAUSE    equ $0004       ; Pause scenes below

;-----------------------------------------------------------
; SCENE MANAGER STRUCTURE
;
;   +0: Scene table pointer (long)
;   +4: Scene count (word)
;   +6: Current scene ID (word)
;   +8: Previous scene ID (word)
;  +10: Scene stack (array of IDs, max 8)
;  +26: Stack pointer (word)
;  +28: Transition state (word)
;  +30: Transition progress (word)
;  +32: Pending scene ID (word)
;  +34: Flags (word)
;-----------------------------------------------------------

SMGR_TABLE      equ 0
SMGR_COUNT      equ 4
SMGR_CURRENT    equ 6
SMGR_PREVIOUS   equ 8
SMGR_STACK      equ 10
SMGR_STACKPTR   equ 26
SMGR_TRANSST    equ 28
SMGR_TRANSPROG  equ 30
SMGR_PENDING    equ 32
SMGR_FLAGS      equ 34
SMGR_SIZE       equ 36

; Scene stack max depth
SCENE_STACK_MAX equ 8

; Manager flags
SMGRF_TRANS     equ $0001       ; In transition
SMGRF_PUSHPEND  equ $0002       ; Push pending
SMGRF_POPPEND   equ $0004       ; Pop pending

; Transition states
TRANS_NONE      equ 0
TRANS_OUT       equ 1           ; Transitioning out
TRANS_IN        equ 2           ; Transitioning in

;-----------------------------------------------------------
; _SceneDefine - Define a scene
;
; INPUT:
;   &scene = scene structure
;   &enter = enter callback
;   &update = update callback
;   &draw = draw callback
;   &exit = exit callback
;-----------------------------------------------------------
        MACRO
&lab    _SceneDefine &scene,&enter,&update,&draw,&exit
&lab    lda #<&enter
        sta &scene+SCENE_ENTER
        lda #>&enter
        sta &scene+SCENE_ENTER+2
        lda #<&update
        sta &scene+SCENE_UPDATE
        lda #>&update
        sta &scene+SCENE_UPDATE+2
        lda #<&draw
        sta &scene+SCENE_DRAW
        lda #>&draw
        sta &scene+SCENE_DRAW+2
        lda #<&exit
        sta &scene+SCENE_EXIT
        lda #>&exit
        sta &scene+SCENE_EXIT+2
        stz &scene+SCENE_FLAGS
        MEND

;-----------------------------------------------------------
; _SceneMgrInit - Initialize scene manager
;
; INPUT:
;   &mgr = scene manager structure
;   &table = scene table pointer
;   &count = number of scenes
;-----------------------------------------------------------
        MACRO
&lab    _SceneMgrInit &mgr,&table,&count
&lab    lda #<&table
        sta &mgr+SMGR_TABLE
        lda #>&table
        sta &mgr+SMGR_TABLE+2
        lda #&count
        sta &mgr+SMGR_COUNT
        lda #$FFFF              ; No scene
        sta &mgr+SMGR_CURRENT
        sta &mgr+SMGR_PREVIOUS
        sta &mgr+SMGR_PENDING
        stz &mgr+SMGR_STACKPTR
        stz &mgr+SMGR_TRANSST
        stz &mgr+SMGR_TRANSPROG
        stz &mgr+SMGR_FLAGS
        ; Clear stack
        ldx #0
@smi_lp lda #$FFFF
        sta &mgr+SMGR_STACK,x
        inx
        inx
        cpx #SCENE_STACK_MAX*2
        bcc @smi_lp
        MEND

;-----------------------------------------------------------
; _SceneChange - Change to a new scene
;
; INPUT:
;   &mgr = scene manager
;   A = new scene ID
;
; Replaces current scene (doesn't push to stack).
;-----------------------------------------------------------
        MACRO
&lab    _SceneChange &mgr
&lab    sta @sc_newid
        ; Validate scene ID
        cmp &mgr+SMGR_COUNT
        bcs @sc_done
        ; Exit current scene if any
        lda &mgr+SMGR_CURRENT
        cmp #$FFFF
        beq @sc_enter
        ; Call exit callback
        sta @sc_oldid
        ; Calculate scene offset: id * SCENE_SIZE
        asl a                   ; *2
        sta @sc_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @sc_t               ; *18 = SCENE_SIZE
        sta @sc_off
        ; Get exit callback
        clc
        adc #SCENE_EXIT
        tay
        lda [&mgr+SMGR_TABLE],y
        sta @sc_cb
        iny
        iny
        lda [&mgr+SMGR_TABLE],y
        sta @sc_cb+2
        ; Call if not null
        lda @sc_cb
        ora @sc_cb+2
        beq @sc_enter
        jsr @sc_docall
@sc_enter
        ; Save previous
        lda &mgr+SMGR_CURRENT
        sta &mgr+SMGR_PREVIOUS
        ; Set new current
        lda @sc_newid
        sta &mgr+SMGR_CURRENT
        ; Calculate offset
        asl a
        sta @sc_t
        asl a
        asl a
        asl a
        clc
        adc @sc_t
        sta @sc_off
        ; Get enter callback
        clc
        adc #SCENE_ENTER
        tay
        lda [&mgr+SMGR_TABLE],y
        sta @sc_cb
        iny
        iny
        lda [&mgr+SMGR_TABLE],y
        sta @sc_cb+2
        ; Call if not null
        lda @sc_cb
        ora @sc_cb+2
        beq @sc_done
        jsr @sc_docall
@sc_done
        bra @sc_exit
@sc_docall
        jml [@sc_cb]
@sc_newid ds 2
@sc_oldid ds 2
@sc_t   ds 2
@sc_off ds 2
@sc_cb  ds 4
@sc_exit
        MEND

;-----------------------------------------------------------
; _ScenePush - Push current scene and switch to new one
;
; INPUT:
;   &mgr = scene manager
;   A = new scene ID
;-----------------------------------------------------------
        MACRO
&lab    _ScenePush &mgr
&lab    sta @sp_newid
        ; Check stack space
        lda &mgr+SMGR_STACKPTR
        cmp #SCENE_STACK_MAX
        bcs @sp_done            ; Stack full
        ; Push current scene
        asl a
        tax
        lda &mgr+SMGR_CURRENT
        sta &mgr+SMGR_STACK,x
        inc &mgr+SMGR_STACKPTR
        ; Change to new scene
        lda @sp_newid
        _SceneChange &mgr
@sp_done
        bra @sp_exit
@sp_newid ds 2
@sp_exit
        MEND

;-----------------------------------------------------------
; _ScenePop - Pop and return to previous scene
;
; INPUT:
;   &mgr = scene manager
;-----------------------------------------------------------
        MACRO
&lab    _ScenePop &mgr
&lab    ; Check stack
        lda &mgr+SMGR_STACKPTR
        beq @spo_done           ; Stack empty
        ; Pop scene
        dec a
        sta &mgr+SMGR_STACKPTR
        asl a
        tax
        lda &mgr+SMGR_STACK,x
        ; Change to popped scene
        _SceneChange &mgr
@spo_done
        MEND

;-----------------------------------------------------------
; _SceneUpdate - Update current scene
;
; INPUT:
;   &mgr = scene manager
;
; Calls current scene's update callback.
;-----------------------------------------------------------
        MACRO
&lab    _SceneUpdate &mgr
&lab    lda &mgr+SMGR_CURRENT
        cmp #$FFFF
        beq @su_done
        ; Calculate offset
        asl a
        sta @su_t
        asl a
        asl a
        asl a
        clc
        adc @su_t
        clc
        adc #SCENE_UPDATE
        tay
        ; Get callback
        lda [&mgr+SMGR_TABLE],y
        sta @su_cb
        iny
        iny
        lda [&mgr+SMGR_TABLE],y
        sta @su_cb+2
        ; Call if not null
        lda @su_cb
        ora @su_cb+2
        beq @su_done
        jsr @su_docall
@su_done
        bra @su_exit
@su_docall
        jml [@su_cb]
@su_t   ds 2
@su_cb  ds 4
@su_exit
        MEND

;-----------------------------------------------------------
; _SceneDraw - Draw current scene
;
; INPUT:
;   &mgr = scene manager
;-----------------------------------------------------------
        MACRO
&lab    _SceneDraw &mgr
&lab    lda &mgr+SMGR_CURRENT
        cmp #$FFFF
        beq @sd_done
        ; Calculate offset
        asl a
        sta @sd_t
        asl a
        asl a
        asl a
        clc
        adc @sd_t
        clc
        adc #SCENE_DRAW
        tay
        ; Get callback
        lda [&mgr+SMGR_TABLE],y
        sta @sd_cb
        iny
        iny
        lda [&mgr+SMGR_TABLE],y
        sta @sd_cb+2
        ; Call if not null
        lda @sd_cb
        ora @sd_cb+2
        beq @sd_done
        jsr @sd_docall
@sd_done
        bra @sd_exit
@sd_docall
        jml [@sd_cb]
@sd_t   ds 2
@sd_cb  ds 4
@sd_exit
        MEND

;-----------------------------------------------------------
; _SceneGetCurrent - Get current scene ID
;
; INPUT:
;   &mgr = scene manager
;
; OUTPUT:
;   A = scene ID
;-----------------------------------------------------------
        MACRO
&lab    _SceneGetCurrent &mgr
&lab    lda &mgr+SMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _SceneGetStackDepth - Get scene stack depth
;
; INPUT:
;   &mgr = scene manager
;
; OUTPUT:
;   A = stack depth
;-----------------------------------------------------------
        MACRO
&lab    _SceneGetStackDepth &mgr
&lab    lda &mgr+SMGR_STACKPTR
        MEND


