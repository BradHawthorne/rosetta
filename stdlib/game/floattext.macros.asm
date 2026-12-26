;-----------------------------------------------------------
; floattext.macros.asm - Floating Text/Damage Numbers
; Part of the Rosetta Standard Library
;
; Provides floating text display:
; - Damage numbers that rise and fade
; - Score popups
; - Status text (MISS, CRITICAL, etc.)
; - Customizable motion and timing
;-----------------------------------------------------------

;-----------------------------------------------------------
; FLOAT TEXT ENTRY STRUCTURE
;
;   +0: X position (8.8 fixed) (word)
;   +2: Y position (8.8 fixed) (word)
;   +4: Velocity X (8.8 fixed) (word)
;   +6: Velocity Y (8.8 fixed) (word)
;   +8: Lifetime remaining (word, frames)
;  +10: Total lifetime (word, for alpha calc)
;  +12: Value/ID (word)
;  +14: Type (word)
;  +16: Color (word)
;  +18: Flags (word)
;-----------------------------------------------------------

FLT_X           equ 0
FLT_Y           equ 2
FLT_VX          equ 4
FLT_VY          equ 6
FLT_LIFE        equ 8
FLT_MAXLIFE     equ 10
FLT_VALUE       equ 12
FLT_TYPE        equ 14
FLT_COLOR       equ 16
FLT_FLAGS       equ 18
FLT_SIZE        equ 20

; Float text types
FLTTYPE_NONE    equ 0
FLTTYPE_DAMAGE  equ 1           ; Damage number
FLTTYPE_HEAL    equ 2           ; Healing number (green)
FLTTYPE_SCORE   equ 3           ; Score points
FLTTYPE_MISS    equ 4           ; "MISS" text
FLTTYPE_CRIT    equ 5           ; "CRITICAL" text
FLTTYPE_XP      equ 6           ; Experience points
FLTTYPE_GOLD    equ 7           ; Gold/coins
FLTTYPE_PICKUP  equ 8           ; Item pickup text

; Float text flags
FLTF_ACTIVE     equ $0001
FLTF_SCALE      equ $0002       ; Scale based on value
FLTF_WAVE       equ $0004       ; Wavy motion
FLTF_BOUNCE     equ $0008       ; Bounce off floor

; Default motion values (8.8 fixed)
FLT_DEFAULT_VY  equ $FF00       ; -1.0 (rise up)
FLT_DEFAULT_LIFE equ 45         ; 0.75 seconds at 60fps

;-----------------------------------------------------------
; FLOAT TEXT MANAGER STRUCTURE
;
;   +0: Entry array pointer (long)
;   +4: Max entries (word)
;   +6: Active count (word)
;   +8: Frame counter (word, for animation)
;-----------------------------------------------------------

FLTMGR_DATA     equ 0
FLTMGR_MAX      equ 4
FLTMGR_ACTIVE   equ 6
FLTMGR_FRAME    equ 8
FLTMGR_SIZE     equ 10

;-----------------------------------------------------------
; _FloatTextMgrInit - Initialize float text manager
;
; INPUT:
;   &mgr = manager structure
;   &data = entry array
;   &max = maximum entries
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextMgrInit &mgr,&data,&max
&lab    lda #<&data
        sta &mgr+FLTMGR_DATA
        lda #>&data
        sta &mgr+FLTMGR_DATA+2
        lda #&max
        sta &mgr+FLTMGR_MAX
        stz &mgr+FLTMGR_ACTIVE
        stz &mgr+FLTMGR_FRAME
        ; Clear all entries
        ldy #0
        lda #&max
        sta @ftmi_cnt
@ftmi_lp
        lda @ftmi_cnt
        beq @ftmi_done
        lda #FLTTYPE_NONE
        ldy #FLT_TYPE
@ftmi_st
        sta [&mgr+FLTMGR_DATA],y
        tya
        clc
        adc #FLT_SIZE
        tay
        dec @ftmi_cnt
        bra @ftmi_lp
@ftmi_done
        bra @ftmi_exit
@ftmi_cnt ds 2
@ftmi_exit
        MEND

;-----------------------------------------------------------
; _FloatTextSpawn - Spawn floating text
;
; INPUT:
;   &mgr = manager structure
;   A = X position (screen pixels)
;   X = Y position (screen pixels)
;   Y = value (damage/score amount)
;   [&type] on stack = text type
;
; Simplified version - uses registers for position/value.
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextSpawn &mgr,&type,&color
&lab    sta @fts_x
        stx @fts_y
        sty @fts_val
        ; Find free slot
        stz @fts_idx
        stz @fts_off
@fts_lp lda @fts_idx
        cmp &mgr+FLTMGR_MAX
        bcs @fts_full
        ; Check if slot free
        ldy @fts_off
        tya
        clc
        adc #FLT_TYPE
        tay
        lda [&mgr+FLTMGR_DATA],y
        cmp #FLTTYPE_NONE
        beq @fts_got
        inc @fts_idx
        lda @fts_off
        clc
        adc #FLT_SIZE
        sta @fts_off
        bra @fts_lp
@fts_got
        ; Fill slot
        ldy @fts_off
        ; X position (convert to 8.8)
        lda @fts_x
        xba                     ; *256
        sta [&mgr+FLTMGR_DATA],y
        ; Y position
        iny
        iny
        lda @fts_y
        xba
        sta [&mgr+FLTMGR_DATA],y
        ; Velocity X (0)
        iny
        iny
        lda #0
        sta [&mgr+FLTMGR_DATA],y
        ; Velocity Y (rise up)
        iny
        iny
        lda #FLT_DEFAULT_VY
        sta [&mgr+FLTMGR_DATA],y
        ; Lifetime
        iny
        iny
        lda #FLT_DEFAULT_LIFE
        sta [&mgr+FLTMGR_DATA],y
        ; Max lifetime
        iny
        iny
        lda #FLT_DEFAULT_LIFE
        sta [&mgr+FLTMGR_DATA],y
        ; Value
        iny
        iny
        lda @fts_val
        sta [&mgr+FLTMGR_DATA],y
        ; Type
        iny
        iny
        lda #&type
        sta [&mgr+FLTMGR_DATA],y
        ; Color
        iny
        iny
        lda #&color
        sta [&mgr+FLTMGR_DATA],y
        ; Flags
        iny
        iny
        lda #FLTF_ACTIVE
        sta [&mgr+FLTMGR_DATA],y
        inc &mgr+FLTMGR_ACTIVE
@fts_full
        bra @fts_exit
@fts_x  ds 2
@fts_y  ds 2
@fts_val ds 2
@fts_idx ds 2
@fts_off ds 2
@fts_exit
        MEND

;-----------------------------------------------------------
; _FloatTextMgrUpdate - Update all floating text
;
; INPUT:
;   &mgr = manager structure
;
; Updates positions and removes expired entries.
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextMgrUpdate &mgr
&lab    inc &mgr+FLTMGR_FRAME
        stz @ftmu_idx
        stz @ftmu_off
@ftmu_lp
        lda @ftmu_idx
        cmp &mgr+FLTMGR_MAX
        bcs @ftmu_done
        ; Check if active
        ldy @ftmu_off
        tya
        clc
        adc #FLT_TYPE
        tay
        lda [&mgr+FLTMGR_DATA],y
        cmp #FLTTYPE_NONE
        beq @ftmu_next
        ; Check lifetime
        ldy @ftmu_off
        tya
        clc
        adc #FLT_LIFE
        tay
        lda [&mgr+FLTMGR_DATA],y
        beq @ftmu_expire
        dec a
        sta [&mgr+FLTMGR_DATA],y
        ; Update position with velocity
        ; X += VX
        ldy @ftmu_off
        lda [&mgr+FLTMGR_DATA],y    ; X
        sta @ftmu_x
        tya
        clc
        adc #FLT_VX
        tay
        lda [&mgr+FLTMGR_DATA],y    ; VX
        clc
        adc @ftmu_x
        ldy @ftmu_off
        sta [&mgr+FLTMGR_DATA],y
        ; Y += VY
        tya
        clc
        adc #FLT_Y
        tay
        lda [&mgr+FLTMGR_DATA],y    ; Y
        sta @ftmu_y
        tya
        clc
        adc #FLT_VY-FLT_Y
        tay
        lda [&mgr+FLTMGR_DATA],y    ; VY
        clc
        adc @ftmu_y
        tya
        sec
        sbc #FLT_VY-FLT_Y
        tay
        sta [&mgr+FLTMGR_DATA],y
        bra @ftmu_next
@ftmu_expire
        ; Clear entry
        ldy @ftmu_off
        tya
        clc
        adc #FLT_TYPE
        tay
        lda #FLTTYPE_NONE
        sta [&mgr+FLTMGR_DATA],y
        dec &mgr+FLTMGR_ACTIVE
@ftmu_next
        inc @ftmu_idx
        lda @ftmu_off
        clc
        adc #FLT_SIZE
        sta @ftmu_off
        bra @ftmu_lp
@ftmu_done
        bra @ftmu_exit
@ftmu_idx ds 2
@ftmu_off ds 2
@ftmu_x ds 2
@ftmu_y ds 2
@ftmu_exit
        MEND

;-----------------------------------------------------------
; _FloatTextSpawnDamage - Convenience macro for damage numbers
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;   Y = damage amount
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextSpawnDamage &mgr
&lab    _FloatTextSpawn &mgr,FLTTYPE_DAMAGE,$0F ; White
        MEND

;-----------------------------------------------------------
; _FloatTextSpawnHeal - Convenience macro for healing numbers
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;   Y = heal amount
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextSpawnHeal &mgr
&lab    _FloatTextSpawn &mgr,FLTTYPE_HEAL,$0C ; Green
        MEND

;-----------------------------------------------------------
; _FloatTextSpawnCrit - Spawn critical hit text
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;   Y = damage amount
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextSpawnCrit &mgr
&lab    _FloatTextSpawn &mgr,FLTTYPE_CRIT,$09 ; Orange/red
        MEND

;-----------------------------------------------------------
; _FloatTextSpawnScore - Spawn score popup
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;   Y = score amount
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextSpawnScore &mgr
&lab    _FloatTextSpawn &mgr,FLTTYPE_SCORE,$0E ; Yellow
        MEND

;-----------------------------------------------------------
; _FloatTextGetActiveCount - Get number of active entries
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = active count
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextGetActiveCount &mgr
&lab    lda &mgr+FLTMGR_ACTIVE
        MEND

;-----------------------------------------------------------
; _FloatTextClearAll - Clear all floating text
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextClearAll &mgr
&lab    stz @ftca_idx
        stz @ftca_off
@ftca_lp
        lda @ftca_idx
        cmp &mgr+FLTMGR_MAX
        bcs @ftca_done
        ldy @ftca_off
        tya
        clc
        adc #FLT_TYPE
        tay
        lda #FLTTYPE_NONE
        sta [&mgr+FLTMGR_DATA],y
        inc @ftca_idx
        lda @ftca_off
        clc
        adc #FLT_SIZE
        sta @ftca_off
        bra @ftca_lp
@ftca_done
        stz &mgr+FLTMGR_ACTIVE
        bra @ftca_exit
@ftca_idx ds 2
@ftca_off ds 2
@ftca_exit
        MEND

;-----------------------------------------------------------
; _FloatTextGetEntry - Get entry data for rendering
;
; INPUT:
;   &mgr = manager structure
;   A = entry index
;
; OUTPUT:
;   A = X position (pixels, $FFFF if inactive)
;   X = Y position (pixels)
;   Y = value
;-----------------------------------------------------------
        MACRO
&lab    _FloatTextGetEntry &mgr
&lab    sta @ftge_idx
        ; Calculate offset
        asl a                   ; *2
        sta @ftge_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @ftge_t             ; *18
        adc @ftge_t             ; *20 = FLT_SIZE
        tay
        sty @ftge_off
        ; Check if active
        tya
        clc
        adc #FLT_TYPE
        tay
        lda [&mgr+FLTMGR_DATA],y
        cmp #FLTTYPE_NONE
        beq @ftge_no
        ; Get X (convert from 8.8)
        ldy @ftge_off
        lda [&mgr+FLTMGR_DATA],y
        xba                     ; /256 (get integer part)
        and #$00FF
        sta @ftge_x
        ; Get Y
        ldy @ftge_off
        iny
        iny
        lda [&mgr+FLTMGR_DATA],y
        xba
        and #$00FF
        sta @ftge_y
        ; Get value
        ldy @ftge_off
        tya
        clc
        adc #FLT_VALUE
        tay
        lda [&mgr+FLTMGR_DATA],y
        tay
        ldx @ftge_y
        lda @ftge_x
        bra @ftge_done
@ftge_no
        lda #$FFFF
        ldx #$FFFF
        ldy #0
@ftge_done
        bra @ftge_exit
@ftge_idx ds 2
@ftge_off ds 2
@ftge_t ds 2
@ftge_x ds 2
@ftge_y ds 2
@ftge_exit
        MEND


