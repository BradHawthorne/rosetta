;-----------------------------------------------------------
; difficulty.macros.asm - Difficulty Scaling System
; Part of the Rosetta Standard Library
;
; Provides difficulty management:
; - Preset difficulty levels
; - Dynamic difficulty adjustment
; - Per-aspect scaling
; - Player performance tracking
;-----------------------------------------------------------

;-----------------------------------------------------------
; DIFFICULTY PRESET STRUCTURE
;
;   +0: Name ID (word)
;   +2: Enemy HP scale (word, 8.8, 1.0 = $0100)
;   +4: Enemy damage scale (word, 8.8)
;   +6: Enemy speed scale (word, 8.8)
;   +8: Player damage scale (word, 8.8)
;  +10: Resource scale (word, 8.8, drops/pickups)
;  +12: Time limit scale (word, 8.8)
;  +14: Flags (word)
;-----------------------------------------------------------

DIFFPRE_NAME    equ 0
DIFFPRE_EHPSCL  equ 2
DIFFPRE_EDMGSCL equ 4
DIFFPRE_ESPDSCL equ 6
DIFFPRE_PDMGSCL equ 8
DIFFPRE_RESSCL  equ 10
DIFFPRE_TIMESCL equ 12
DIFFPRE_FLAGS   equ 14
DIFFPRE_SIZE    equ 16

; Preset flags
DIFFPREF_LOCKED equ $0001       ; Must unlock
DIFFPREF_NODDA  equ $0002       ; No dynamic adjustment

; Standard difficulty levels
DIFF_EASY       equ 0
DIFF_NORMAL     equ 1
DIFF_HARD       equ 2
DIFF_VERYHARD   equ 3
DIFF_CUSTOM     equ 4

;-----------------------------------------------------------
; DIFFICULTY MANAGER STRUCTURE
;
;   +0: Presets pointer (long)
;   +4: Preset count (word)
;   +6: Current preset (word)
;   +8: Current scales (14 bytes, copy of active preset)
;  +22: DDA enabled (word)
;  +24: Performance score (word, 0-100)
;  +26: Deaths this session (word)
;  +28: Success rate (word, 8.8)
;  +30: Adjustment rate (word, 8.8)
;  +32: Min scale (word, 8.8)
;  +34: Max scale (word, 8.8)
;-----------------------------------------------------------

DIFFMGR_PRESETS equ 0
DIFFMGR_PCNT    equ 4
DIFFMGR_CURRENT equ 6
DIFFMGR_SCALES  equ 8
DIFFMGR_DDA     equ 22
DIFFMGR_PERF    equ 24
DIFFMGR_DEATHS  equ 26
DIFFMGR_SUCCESS equ 28
DIFFMGR_ADJRATE equ 30
DIFFMGR_MINSCL  equ 32
DIFFMGR_MAXSCL  equ 34
DIFFMGR_SIZE    equ 36

;-----------------------------------------------------------
; _DifficultyInit - Initialize difficulty manager
;
; INPUT:
;   &mgr = manager structure
;   &presets = preset array
;   &count = number of presets
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyInit &mgr,&presets,&count
&lab    lda #<&presets
        sta &mgr+DIFFMGR_PRESETS
        lda #>&presets
        sta &mgr+DIFFMGR_PRESETS+2
        lda #&count
        sta &mgr+DIFFMGR_PCNT
        lda #DIFF_NORMAL
        sta &mgr+DIFFMGR_CURRENT
        ; Set default scales (1.0)
        lda #$0100
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_EHPSCL
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_EDMGSCL
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_ESPDSCL
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_PDMGSCL
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_RESSCL
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_TIMESCL
        stz &mgr+DIFFMGR_SCALES+DIFFPRE_FLAGS
        stz &mgr+DIFFMGR_DDA
        lda #50                 ; Mid performance
        sta &mgr+DIFFMGR_PERF
        stz &mgr+DIFFMGR_DEATHS
        lda #$0080              ; 50% success rate
        sta &mgr+DIFFMGR_SUCCESS
        lda #$0008              ; Slow adjustment
        sta &mgr+DIFFMGR_ADJRATE
        lda #$0080              ; Min 0.5x
        sta &mgr+DIFFMGR_MINSCL
        lda #$0200              ; Max 2.0x
        sta &mgr+DIFFMGR_MAXSCL
        MEND

;-----------------------------------------------------------
; _DifficultySetPreset - Set difficulty preset
;
; INPUT:
;   &mgr = manager structure
;   A = preset index
;-----------------------------------------------------------
        MACRO
&lab    _DifficultySetPreset &mgr
&lab    sta @dsp_idx
        sta &mgr+DIFFMGR_CURRENT
        ; Calculate offset
        asl a                   ; *2
        sta @dsp_off
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        sec
        sbc @dsp_off            ; *16 - *2 = *14... no, DIFFPRE_SIZE=16
        lda @dsp_idx
        asl a
        asl a
        asl a
        asl a
        tay
        ; Copy scales
        ldx #0
@dsp_copy
        lda [&mgr+DIFFMGR_PRESETS],y
        sta &mgr+DIFFMGR_SCALES,x
        iny
        iny
        inx
        inx
        cpx #DIFFPRE_SIZE
        bcc @dsp_copy
        bra @dsp_exit
@dsp_idx ds 2
@dsp_off ds 2
@dsp_exit
        MEND

;-----------------------------------------------------------
; _DifficultyGetScale - Get a difficulty scale value
;
; INPUT:
;   &mgr = manager structure
;   A = scale offset (DIFFPRE_xxx)
;
; OUTPUT:
;   A = scale value (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyGetScale &mgr
&lab    tax
        lda &mgr+DIFFMGR_SCALES,x
        MEND

;-----------------------------------------------------------
; _DifficultyApply - Apply scale to a value
;
; INPUT:
;   &mgr = manager structure
;   A = base value
;   X = scale offset (DIFFPRE_xxx)
;
; OUTPUT:
;   A = scaled value
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyApply &mgr
&lab    sta @da_base
        lda &mgr+DIFFMGR_SCALES,x
        sta @da_scale
        ; Multiply: base * scale / 256
        lda @da_base
        sta @da_prod
        stz @da_prod+2
        ldx #8
@da_mloop
        lsr @da_scale
        bcc @da_mnext
        lda @da_prod+2
        clc
        adc @da_base
        sta @da_prod+2
@da_mnext
        asl @da_prod
        rol @da_prod+2
        dex
        bne @da_mloop
        lda @da_prod+2
        bra @da_exit
@da_base ds 2
@da_scale ds 2
@da_prod ds 4
@da_exit
        MEND

;-----------------------------------------------------------
; _DifficultyEnableDDA - Enable dynamic difficulty
;
; INPUT:
;   &mgr = manager structure
;   A = 1=enable, 0=disable
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyEnableDDA &mgr
&lab    sta &mgr+DIFFMGR_DDA
        MEND

;-----------------------------------------------------------
; _DifficultyReportDeath - Report player death
;
; INPUT:
;   &mgr = manager structure
;
; Adjusts difficulty down if DDA enabled.
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyReportDeath &mgr
&lab    inc &mgr+DIFFMGR_DEATHS
        ; Lower performance score
        lda &mgr+DIFFMGR_PERF
        sec
        sbc #10
        bpl @drd_store
        lda #0
@drd_store
        sta &mgr+DIFFMGR_PERF
        ; If DDA enabled, reduce scales
        lda &mgr+DIFFMGR_DDA
        beq @drd_done
        ; Reduce enemy stats
        lda &mgr+DIFFMGR_SCALES+DIFFPRE_EHPSCL
        sec
        sbc &mgr+DIFFMGR_ADJRATE
        cmp &mgr+DIFFMGR_MINSCL
        bcs @drd_hp
        lda &mgr+DIFFMGR_MINSCL
@drd_hp sta &mgr+DIFFMGR_SCALES+DIFFPRE_EHPSCL
        lda &mgr+DIFFMGR_SCALES+DIFFPRE_EDMGSCL
        sec
        sbc &mgr+DIFFMGR_ADJRATE
        cmp &mgr+DIFFMGR_MINSCL
        bcs @drd_dmg
        lda &mgr+DIFFMGR_MINSCL
@drd_dmg
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_EDMGSCL
@drd_done
        MEND

;-----------------------------------------------------------
; _DifficultyReportSuccess - Report player success
;
; INPUT:
;   &mgr = manager structure
;
; Adjusts difficulty up if DDA enabled.
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyReportSuccess &mgr
&lab    ; Increase performance score
        lda &mgr+DIFFMGR_PERF
        clc
        adc #5
        cmp #100
        bcc @drs_store
        lda #100
@drs_store
        sta &mgr+DIFFMGR_PERF
        ; If DDA enabled and performing well, increase
        lda &mgr+DIFFMGR_DDA
        beq @drs_done
        lda &mgr+DIFFMGR_PERF
        cmp #70
        bcc @drs_done
        ; Increase enemy stats
        lda &mgr+DIFFMGR_SCALES+DIFFPRE_EHPSCL
        clc
        adc &mgr+DIFFMGR_ADJRATE
        cmp &mgr+DIFFMGR_MAXSCL
        bcc @drs_hp
        lda &mgr+DIFFMGR_MAXSCL
@drs_hp sta &mgr+DIFFMGR_SCALES+DIFFPRE_EHPSCL
        lda &mgr+DIFFMGR_SCALES+DIFFPRE_EDMGSCL
        clc
        adc &mgr+DIFFMGR_ADJRATE
        cmp &mgr+DIFFMGR_MAXSCL
        bcc @drs_dmg
        lda &mgr+DIFFMGR_MAXSCL
@drs_dmg
        sta &mgr+DIFFMGR_SCALES+DIFFPRE_EDMGSCL
@drs_done
        MEND

;-----------------------------------------------------------
; _DifficultyGetLevel - Get current difficulty level
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = current preset index
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyGetLevel &mgr
&lab    lda &mgr+DIFFMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _DifficultyGetPerformance - Get performance score
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = performance (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyGetPerformance &mgr
&lab    lda &mgr+DIFFMGR_PERF
        MEND

;-----------------------------------------------------------
; _DifficultyReset - Reset performance tracking
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _DifficultyReset &mgr
&lab    lda #50
        sta &mgr+DIFFMGR_PERF
        stz &mgr+DIFFMGR_DEATHS
        ; Reset scales to preset
        lda &mgr+DIFFMGR_CURRENT
        _DifficultySetPreset &mgr
        MEND

;-----------------------------------------------------------
; _DifficultySetCustomScale - Set a custom scale value
;
; INPUT:
;   &mgr = manager structure
;   A = scale offset (DIFFPRE_xxx)
;   X = value (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _DifficultySetCustomScale &mgr
&lab    sta @dscs_off
        stx @dscs_val
        lda #DIFF_CUSTOM
        sta &mgr+DIFFMGR_CURRENT
        ldx @dscs_off
        lda @dscs_val
        sta &mgr+DIFFMGR_SCALES,x
        bra @dscs_exit
@dscs_off ds 2
@dscs_val ds 2
@dscs_exit
        MEND



