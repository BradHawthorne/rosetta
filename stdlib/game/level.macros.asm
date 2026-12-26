;-----------------------------------------------------------
; level.macros.asm - Level/Stage Progression System
; Part of the Rosetta Standard Library
;
; Provides level management:
; - Stage progression
; - Difficulty scaling
; - Level requirements
; - Unlocks and gating
;-----------------------------------------------------------

;-----------------------------------------------------------
; LEVEL DEFINITION STRUCTURE
;
;   +0: Level ID (word)
;   +2: Name pointer (long, null-terminated)
;   +6: Unlock requirement (word, previous level)
;   +8: Par time (word, seconds)
;  +10: Stars available (word)
;  +12: Enemy count (word)
;  +14: Boss flag (word)
;  +16: Difficulty (word, 1-10)
;  +18: Flags (word)
;-----------------------------------------------------------

LVLDEF_ID       equ 0
LVLDEF_NAME     equ 2
LVLDEF_UNLOCK   equ 6
LVLDEF_PARTIME  equ 8
LVLDEF_STARS    equ 10
LVLDEF_ENEMIES  equ 12
LVLDEF_BOSS     equ 14
LVLDEF_DIFF     equ 16
LVLDEF_FLAGS    equ 18
LVLDEF_SIZE     equ 20

; Level flags
LVLF_UNLOCKED   equ $0001
LVLF_COMPLETED  equ $0002
LVLF_PERFECT    equ $0004       ; All stars
LVLF_SPEEDRUN   equ $0008       ; Beat par time
LVLF_HIDDEN     equ $0010       ; Secret level

;-----------------------------------------------------------
; LEVEL STATE STRUCTURE (per-level save data)
;
;   +0: Stars earned (word)
;   +2: Best time (word, seconds)
;   +4: Play count (word)
;   +6: Flags (word)
;-----------------------------------------------------------

LVLST_STARS     equ 0
LVLST_TIME      equ 2
LVLST_PLAYS     equ 4
LVLST_FLAGS     equ 6
LVLST_SIZE      equ 8

;-----------------------------------------------------------
; LEVEL MANAGER STRUCTURE
;
;   +0: Level definitions pointer (long)
;   +4: Level count (word)
;   +6: State array pointer (long)
;  +10: Current level (word)
;  +12: Total stars (word, cached)
;  +14: Levels completed (word, cached)
;  +16: Difficulty multiplier (word, 8.8)
;  +18: Unlock callback (long)
;-----------------------------------------------------------

LVLMGR_DEFS     equ 0
LVLMGR_COUNT    equ 4
LVLMGR_STATE    equ 6
LVLMGR_CURRENT  equ 10
LVLMGR_TSTARS   equ 12
LVLMGR_COMPLETED equ 14
LVLMGR_DIFFMULT equ 16
LVLMGR_UNLOCKCB equ 18
LVLMGR_SIZE     equ 22

;-----------------------------------------------------------
; _LevelMgrInit - Initialize level manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = level definitions array
;   &state = level state array
;   &count = number of levels
;-----------------------------------------------------------
        MACRO
&lab    _LevelMgrInit &mgr,&defs,&state,&count
&lab    lda #<&defs
        sta &mgr+LVLMGR_DEFS
        lda #>&defs
        sta &mgr+LVLMGR_DEFS+2
        lda #&count
        sta &mgr+LVLMGR_COUNT
        lda #<&state
        sta &mgr+LVLMGR_STATE
        lda #>&state
        sta &mgr+LVLMGR_STATE+2
        stz &mgr+LVLMGR_CURRENT
        stz &mgr+LVLMGR_TSTARS
        stz &mgr+LVLMGR_COMPLETED
        lda #$0100              ; 1.0 difficulty
        sta &mgr+LVLMGR_DIFFMULT
        stz &mgr+LVLMGR_UNLOCKCB
        stz &mgr+LVLMGR_UNLOCKCB+2
        ; Unlock first level
        ldy #LVLST_FLAGS
        lda #LVLF_UNLOCKED
        sta [&mgr+LVLMGR_STATE],y
        MEND

;-----------------------------------------------------------
; _LevelIsUnlocked - Check if level is unlocked
;
; INPUT:
;   &mgr = manager structure
;   A = level index
;
; OUTPUT:
;   Z = clear if unlocked
;-----------------------------------------------------------
        MACRO
&lab    _LevelIsUnlocked &mgr
&lab    ; Calculate state offset
        asl a                   ; *2
        sta @liu_off
        asl a                   ; *4
        asl a                   ; *8 = LVLST_SIZE
        adc #LVLST_FLAGS
        tay
        lda [&mgr+LVLMGR_STATE],y
        and #LVLF_UNLOCKED
        bra @liu_exit
@liu_off ds 2
@liu_exit
        MEND

;-----------------------------------------------------------
; _LevelUnlock - Unlock a level
;
; INPUT:
;   &mgr = manager structure
;   A = level index
;-----------------------------------------------------------
        MACRO
&lab    _LevelUnlock &mgr
&lab    sta @lu_idx
        ; Calculate state offset
        asl a
        sta @lu_off
        asl a
        asl a
        adc #LVLST_FLAGS
        tay
        ; Check if already unlocked
        lda [&mgr+LVLMGR_STATE],y
        and #LVLF_UNLOCKED
        bne @lu_done
        ; Unlock
        lda [&mgr+LVLMGR_STATE],y
        ora #LVLF_UNLOCKED
        sta [&mgr+LVLMGR_STATE],y
        ; Call unlock callback
        lda &mgr+LVLMGR_UNLOCKCB+2
        ora &mgr+LVLMGR_UNLOCKCB
        beq @lu_done
        lda @lu_idx
        jsr @lu_cb
        bra @lu_done
@lu_cb  jml [&mgr+LVLMGR_UNLOCKCB]
@lu_done
        bra @lu_exit
@lu_idx ds 2
@lu_off ds 2
@lu_exit
        MEND

;-----------------------------------------------------------
; _LevelComplete - Mark level completed and unlock next
;
; INPUT:
;   &mgr = manager structure
;   A = stars earned
;   X = time (seconds)
;
; Uses current level from manager.
;-----------------------------------------------------------
        MACRO
&lab    _LevelComplete &mgr
&lab    sta @lc_stars
        stx @lc_time
        ; Get current level state offset
        lda &mgr+LVLMGR_CURRENT
        asl a
        sta @lc_off
        asl a
        asl a
        tay
        ; Update stars (if better)
        lda [&mgr+LVLMGR_STATE],y
        cmp @lc_stars
        bcs @lc_time
        lda @lc_stars
        sta [&mgr+LVLMGR_STATE],y
@lc_time
        iny
        iny
        ; Update time (if better, 0 = not set)
        lda [&mgr+LVLMGR_STATE],y
        beq @lc_settime
        cmp @lc_time
        bcc @lc_plays           ; Current time is better
@lc_settime
        lda @lc_time
        sta [&mgr+LVLMGR_STATE],y
@lc_plays
        iny
        iny
        ; Increment play count
        lda [&mgr+LVLMGR_STATE],y
        inc a
        sta [&mgr+LVLMGR_STATE],y
        iny
        iny
        ; Set completed flag
        lda [&mgr+LVLMGR_STATE],y
        ora #LVLF_COMPLETED
        sta [&mgr+LVLMGR_STATE],y
        ; Check for perfect
        lda @lc_stars
        ; Get max stars from definition
        lda &mgr+LVLMGR_CURRENT
        asl a                   ; *2
        sta @lc_doff
        asl a                   ; *4
        sta @lc_t
        asl a                   ; *8
        clc
        adc @lc_t               ; *12
        adc @lc_doff            ; *14
        adc @lc_doff            ; *16
        adc @lc_doff            ; *18
        adc @lc_doff            ; *20 = LVLDEF_SIZE
        adc #LVLDEF_STARS
        tay
        lda [&mgr+LVLMGR_DEFS],y
        cmp @lc_stars
        bne @lc_chkspeed
        ; Perfect!
        ldy @lc_off
        tya
        asl a
        asl a
        adc #LVLST_FLAGS
        tay
        lda [&mgr+LVLMGR_STATE],y
        ora #LVLF_PERFECT
        sta [&mgr+LVLMGR_STATE],y
@lc_chkspeed
        ; Check par time
        lda &mgr+LVLMGR_CURRENT
        asl a
        sta @lc_doff
        asl a
        sta @lc_t
        asl a
        clc
        adc @lc_t
        adc @lc_doff
        adc @lc_doff
        adc @lc_doff
        adc @lc_doff
        adc #LVLDEF_PARTIME
        tay
        lda [&mgr+LVLMGR_DEFS],y
        cmp @lc_time
        bcc @lc_unlock          ; Par is less than our time
        beq @lc_unlock
        ; Speedrun!
        ldy @lc_off
        tya
        asl a
        asl a
        adc #LVLST_FLAGS
        tay
        lda [&mgr+LVLMGR_STATE],y
        ora #LVLF_SPEEDRUN
        sta [&mgr+LVLMGR_STATE],y
@lc_unlock
        ; Unlock next level
        lda &mgr+LVLMGR_CURRENT
        inc a
        cmp &mgr+LVLMGR_COUNT
        bcs @lc_update          ; No more levels
        _LevelUnlock &mgr
@lc_update
        ; Update cached totals
        _LevelUpdateTotals &mgr
        bra @lc_exit
@lc_stars ds 2
@lc_time ds 2
@lc_off ds 2
@lc_doff ds 2
@lc_t   ds 2
@lc_exit
        MEND

;-----------------------------------------------------------
; _LevelUpdateTotals - Recalculate total stars/completed
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _LevelUpdateTotals &mgr
&lab    stz @lut_stars
        stz @lut_comp
        lda &mgr+LVLMGR_COUNT
        sta @lut_cnt
        ldy #0
@lut_loop
        sty @lut_off
        ; Add stars
        lda [&mgr+LVLMGR_STATE],y
        clc
        adc @lut_stars
        sta @lut_stars
        ; Check completed
        tya
        clc
        adc #LVLST_FLAGS
        tay
        lda [&mgr+LVLMGR_STATE],y
        and #LVLF_COMPLETED
        beq @lut_next
        inc @lut_comp
@lut_next
        ldy @lut_off
        tya
        clc
        adc #LVLST_SIZE
        tay
        dec @lut_cnt
        bne @lut_loop
        ; Store totals
        lda @lut_stars
        sta &mgr+LVLMGR_TSTARS
        lda @lut_comp
        sta &mgr+LVLMGR_COMPLETED
        bra @lut_exit
@lut_stars ds 2
@lut_comp ds 2
@lut_cnt ds 2
@lut_off ds 2
@lut_exit
        MEND

;-----------------------------------------------------------
; _LevelSetCurrent - Set current level
;
; INPUT:
;   &mgr = manager structure
;   A = level index
;-----------------------------------------------------------
        MACRO
&lab    _LevelSetCurrent &mgr
&lab    sta &mgr+LVLMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _LevelGetCurrent - Get current level index
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = current level
;-----------------------------------------------------------
        MACRO
&lab    _LevelGetCurrent &mgr
&lab    lda &mgr+LVLMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _LevelGetStars - Get stars for a level
;
; INPUT:
;   &mgr = manager structure
;   A = level index
;
; OUTPUT:
;   A = stars earned
;-----------------------------------------------------------
        MACRO
&lab    _LevelGetStars &mgr
&lab    asl a
        asl a
        asl a
        tay
        lda [&mgr+LVLMGR_STATE],y
        MEND

;-----------------------------------------------------------
; _LevelGetTotalStars - Get total stars earned
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = total stars
;-----------------------------------------------------------
        MACRO
&lab    _LevelGetTotalStars &mgr
&lab    lda &mgr+LVLMGR_TSTARS
        MEND

;-----------------------------------------------------------
; _LevelGetCompleted - Get count of completed levels
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = completed count
;-----------------------------------------------------------
        MACRO
&lab    _LevelGetCompleted &mgr
&lab    lda &mgr+LVLMGR_COMPLETED
        MEND

;-----------------------------------------------------------
; _LevelGetDifficulty - Get difficulty for current level
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = scaled difficulty (base * multiplier)
;-----------------------------------------------------------
        MACRO
&lab    _LevelGetDifficulty &mgr
&lab    ; Get base difficulty from definition
        lda &mgr+LVLMGR_CURRENT
        asl a
        sta @lgd_off
        asl a
        sta @lgd_t
        asl a
        clc
        adc @lgd_t
        adc @lgd_off
        adc @lgd_off
        adc @lgd_off
        adc @lgd_off
        adc #LVLDEF_DIFF
        tay
        lda [&mgr+LVLMGR_DEFS],y
        sta @lgd_base
        ; Multiply by difficulty multiplier
        lda &mgr+LVLMGR_DIFFMULT
        sta @lgd_m
        lda #0
        ldx #8
@lgd_mul
        lsr @lgd_m
        bcc @lgd_noadd
        clc
        adc @lgd_base
@lgd_noadd
        asl @lgd_base
        dex
        bne @lgd_mul
        xba
        and #$00FF
        bra @lgd_exit
@lgd_off ds 2
@lgd_t  ds 2
@lgd_base ds 2
@lgd_m  ds 2
@lgd_exit
        MEND

;-----------------------------------------------------------
; _LevelSetDifficultyMult - Set global difficulty multiplier
;
; INPUT:
;   &mgr = manager structure
;   A = multiplier (8.8, $100 = 1.0)
;-----------------------------------------------------------
        MACRO
&lab    _LevelSetDifficultyMult &mgr
&lab    sta &mgr+LVLMGR_DIFFMULT
        MEND


