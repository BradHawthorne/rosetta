;-----------------------------------------------------------
; zone.macros.asm - Zone/Area System
; Part of the Rosetta Standard Library
;
; Provides area-based game zones:
; - Named zones with callbacks
; - Entry/exit detection
; - Overlap queries
; - Zone types (damage, heal, slow, etc.)
;-----------------------------------------------------------

;-----------------------------------------------------------
; ZONE TYPE VALUES
;-----------------------------------------------------------

ZONETYPE_NORMAL equ 0           ; Generic zone
ZONETYPE_DAMAGE equ 1           ; Deals damage over time
ZONETYPE_HEAL   equ 2           ; Heals over time
ZONETYPE_SLOW   equ 3           ; Slows movement
ZONETYPE_SPEED  equ 4           ; Speeds movement
ZONETYPE_WARP   equ 5           ; Teleport destination
ZONETYPE_TRIGGER equ 6          ; One-shot trigger
ZONETYPE_SAFE   equ 7           ; Safe zone (no damage)

;-----------------------------------------------------------
; ZONE STRUCTURE
;
;   +0: X (word, top-left)
;   +2: Y (word)
;   +4: Width (word)
;   +6: Height (word)
;   +8: Type (word)
;  +10: Data (word, e.g. damage amount)
;  +12: Enter callback (long)
;  +16: Exit callback (long)
;  +20: Tick callback (long)
;  +24: Flags (word)
;  +26: Tag (word, user-defined)
;-----------------------------------------------------------

ZONE_X          equ 0
ZONE_Y          equ 2
ZONE_WIDTH      equ 4
ZONE_HEIGHT     equ 6
ZONE_TYPE       equ 8
ZONE_DATA       equ 10
ZONE_ENTERCB    equ 12
ZONE_EXITCB     equ 16
ZONE_TICKCB     equ 20
ZONE_FLAGS      equ 24
ZONE_TAG        equ 26
ZONE_SIZE       equ 28

; Zone flags
ZONEF_ACTIVE    equ $0001
ZONEF_VISIBLE   equ $0002       ; Draw debug rect
ZONEF_ONESHOT   equ $0004       ; Disable after first trigger
ZONEF_DISABLED  equ $0008

;-----------------------------------------------------------
; ZONE MANAGER STRUCTURE
;
;   +0: Zones pointer (long)
;   +4: Max zones (word)
;   +6: Zone count (word)
;   +8: Flags (word)
;-----------------------------------------------------------

ZONEMGR_ZONES   equ 0
ZONEMGR_MAX     equ 4
ZONEMGR_COUNT   equ 6
ZONEMGR_FLAGS   equ 8
ZONEMGR_SIZE    equ 10

ZONEMGRF_ACTIVE equ $0001

;-----------------------------------------------------------
; _ZoneMgrInit - Initialize zone manager
;
; INPUT:
;   &mgr = manager structure
;   &zones = zone array
;   &maxzones = maximum zone count
;-----------------------------------------------------------
        MACRO
&lab    _ZoneMgrInit &mgr,&zones,&maxzones
&lab    lda #<&zones
        sta &mgr+ZONEMGR_ZONES
        lda #>&zones
        sta &mgr+ZONEMGR_ZONES+2
        lda #&maxzones
        sta &mgr+ZONEMGR_MAX
        stz &mgr+ZONEMGR_COUNT
        lda #ZONEMGRF_ACTIVE
        sta &mgr+ZONEMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _ZoneCreate - Create a zone
;
; INPUT:
;   &mgr = manager structure
;   Stack: x, y, width, height (words)
;
; OUTPUT:
;   A = zone index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _ZoneCreate &mgr
&lab    ply                     ; Return
        pla
        sta @zc_h
        pla
        sta @zc_w
        pla
        sta @zc_y
        pla
        sta @zc_x
        phy
        ; Check capacity
        lda &mgr+ZONEMGR_COUNT
        cmp &mgr+ZONEMGR_MAX
        bcs @zc_full
        ; Get index
        sta @zc_idx
        ; Calculate offset
        asl a
        sta @zc_off
        asl a                   ; *4
        clc
        adc @zc_off             ; *6
        asl a                   ; *12
        asl a                   ; *24
        clc
        adc @zc_idx
        asl a
        asl a                   ; *28
        tay
        ; Initialize zone
        lda @zc_x
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda @zc_y
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda @zc_w
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda @zc_h
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #ZONETYPE_NORMAL
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #0
        sta [&mgr+ZONEMGR_ZONES],y   ; Data
        iny
        iny
        sta [&mgr+ZONEMGR_ZONES],y   ; Enter cb low
        iny
        iny
        sta [&mgr+ZONEMGR_ZONES],y   ; Enter cb high
        iny
        iny
        sta [&mgr+ZONEMGR_ZONES],y   ; Exit cb low
        iny
        iny
        sta [&mgr+ZONEMGR_ZONES],y   ; Exit cb high
        iny
        iny
        sta [&mgr+ZONEMGR_ZONES],y   ; Tick cb low
        iny
        iny
        sta [&mgr+ZONEMGR_ZONES],y   ; Tick cb high
        iny
        iny
        lda #ZONEF_ACTIVE
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #0
        sta [&mgr+ZONEMGR_ZONES],y   ; Tag
        ; Increment count
        inc &mgr+ZONEMGR_COUNT
        lda @zc_idx
        bra @zc_done
@zc_full
        lda #$FFFF
@zc_done
        bra @zc_exit
@zc_x   ds 2
@zc_y   ds 2
@zc_w   ds 2
@zc_h   ds 2
@zc_idx ds 2
@zc_off ds 2
@zc_exit
        MEND

;-----------------------------------------------------------
; _ZoneSetType - Set zone type
;
; INPUT:
;   &mgr = manager structure
;   A = zone index
;   X = type
;   Y = data value
;-----------------------------------------------------------
        MACRO
&lab    _ZoneSetType &mgr
&lab    sta @zst_idx
        stx @zst_type
        sty @zst_data
        ; Calculate offset (idx * 28)
        asl a
        sta @zst_off
        asl a
        asl a
        clc
        adc @zst_off
        asl a
        asl a
        clc
        adc #ZONE_TYPE
        tay
        lda @zst_type
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda @zst_data
        sta [&mgr+ZONEMGR_ZONES],y
        bra @zst_exit
@zst_idx ds 2
@zst_type ds 2
@zst_data ds 2
@zst_off ds 2
@zst_exit
        MEND

;-----------------------------------------------------------
; _ZoneSetCallbacks - Set zone callbacks
;
; INPUT:
;   &mgr = manager structure
;   A = zone index
;   &enter = enter callback
;   &exit = exit callback
;   &tick = tick callback
;-----------------------------------------------------------
        MACRO
&lab    _ZoneSetCallbacks &mgr,&enter,&exit,&tick
&lab    asl a
        sta @zscb_off
        asl a
        asl a
        clc
        adc @zscb_off
        asl a
        asl a
        clc
        adc #ZONE_ENTERCB
        tay
        lda #<&enter
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #>&enter
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #<&exit
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #>&exit
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #<&tick
        sta [&mgr+ZONEMGR_ZONES],y
        iny
        iny
        lda #>&tick
        sta [&mgr+ZONEMGR_ZONES],y
        bra @zscb_exit
@zscb_off ds 2
@zscb_exit
        MEND

;-----------------------------------------------------------
; _ZonePointTest - Test if point is in any zone
;
; INPUT:
;   &mgr = manager structure
;   A = X coord
;   X = Y coord
;
; OUTPUT:
;   A = zone index ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _ZonePointTest &mgr
&lab    sta @zpt_px
        stx @zpt_py
        lda &mgr+ZONEMGR_COUNT
        beq @zpt_none
        sta @zpt_cnt
        ldy #0
        stz @zpt_idx
@zpt_loop
        sty @zpt_off
        ; Check active
        tya
        clc
        adc #ZONE_FLAGS
        tay
        lda [&mgr+ZONEMGR_ZONES],y
        and #ZONEF_ACTIVE
        beq @zpt_next
        lda [&mgr+ZONEMGR_ZONES],y
        and #ZONEF_DISABLED
        bne @zpt_next
        ; Get bounds
        ldy @zpt_off
        lda [&mgr+ZONEMGR_ZONES],y   ; X
        sta @zpt_zx
        iny
        iny
        lda [&mgr+ZONEMGR_ZONES],y   ; Y
        sta @zpt_zy
        iny
        iny
        lda [&mgr+ZONEMGR_ZONES],y   ; Width
        sta @zpt_zw
        iny
        iny
        lda [&mgr+ZONEMGR_ZONES],y   ; Height
        sta @zpt_zh
        ; Check bounds
        lda @zpt_px
        cmp @zpt_zx
        bcc @zpt_next
        lda @zpt_zx
        clc
        adc @zpt_zw
        cmp @zpt_px
        bcc @zpt_next
        beq @zpt_next
        lda @zpt_py
        cmp @zpt_zy
        bcc @zpt_next
        lda @zpt_zy
        clc
        adc @zpt_zh
        cmp @zpt_py
        bcc @zpt_next
        beq @zpt_next
        ; Found
        lda @zpt_idx
        bra @zpt_done
@zpt_next
        ldy @zpt_off
        tya
        clc
        adc #ZONE_SIZE
        tay
        inc @zpt_idx
        dec @zpt_cnt
        bne @zpt_loop
@zpt_none
        lda #$FFFF
@zpt_done
        bra @zpt_exit
@zpt_px ds 2
@zpt_py ds 2
@zpt_cnt ds 2
@zpt_idx ds 2
@zpt_off ds 2
@zpt_zx ds 2
@zpt_zy ds 2
@zpt_zw ds 2
@zpt_zh ds 2
@zpt_exit
        MEND

;-----------------------------------------------------------
; _ZoneGetType - Get zone type at point
;
; INPUT:
;   &mgr = manager structure
;   A = X coord
;   X = Y coord
;
; OUTPUT:
;   A = zone type ($FFFF if no zone)
;-----------------------------------------------------------
        MACRO
&lab    _ZoneGetType &mgr
&lab    _ZonePointTest &mgr
        cmp #$FFFF
        beq @zgt_none
        ; Get type
        asl a
        sta @zgt_off
        asl a
        asl a
        clc
        adc @zgt_off
        asl a
        asl a
        clc
        adc #ZONE_TYPE
        tay
        lda [&mgr+ZONEMGR_ZONES],y
        bra @zgt_done
@zgt_none
        lda #$FFFF
@zgt_done
        bra @zgt_exit
@zgt_off ds 2
@zgt_exit
        MEND

;-----------------------------------------------------------
; _ZoneSetTag - Set zone tag
;
; INPUT:
;   &mgr = manager structure
;   A = zone index
;   X = tag value
;-----------------------------------------------------------
        MACRO
&lab    _ZoneSetTag &mgr
&lab    sta @zstag_idx
        stx @zstag_tag
        asl a
        sta @zstag_off
        asl a
        asl a
        clc
        adc @zstag_off
        asl a
        asl a
        clc
        adc #ZONE_TAG
        tay
        lda @zstag_tag
        sta [&mgr+ZONEMGR_ZONES],y
        bra @zstag_exit
@zstag_idx ds 2
@zstag_tag ds 2
@zstag_off ds 2
@zstag_exit
        MEND

;-----------------------------------------------------------
; _ZoneFindByTag - Find zone by tag
;
; INPUT:
;   &mgr = manager structure
;   A = tag to find
;
; OUTPUT:
;   A = zone index ($FFFF if not found)
;-----------------------------------------------------------
        MACRO
&lab    _ZoneFindByTag &mgr
&lab    sta @zfbt_tag
        lda &mgr+ZONEMGR_COUNT
        beq @zfbt_none
        sta @zfbt_cnt
        ldy #ZONE_TAG
        stz @zfbt_idx
@zfbt_loop
        sty @zfbt_off
        lda [&mgr+ZONEMGR_ZONES],y
        cmp @zfbt_tag
        beq @zfbt_found
        ldy @zfbt_off
        tya
        clc
        adc #ZONE_SIZE
        tay
        inc @zfbt_idx
        dec @zfbt_cnt
        bne @zfbt_loop
@zfbt_none
        lda #$FFFF
        bra @zfbt_done
@zfbt_found
        lda @zfbt_idx
@zfbt_done
        bra @zfbt_exit
@zfbt_tag ds 2
@zfbt_cnt ds 2
@zfbt_idx ds 2
@zfbt_off ds 2
@zfbt_exit
        MEND

;-----------------------------------------------------------
; _ZoneDisable - Disable a zone
;
; INPUT:
;   &mgr = manager structure
;   A = zone index
;-----------------------------------------------------------
        MACRO
&lab    _ZoneDisable &mgr
&lab    asl a
        sta @zd_off
        asl a
        asl a
        clc
        adc @zd_off
        asl a
        asl a
        clc
        adc #ZONE_FLAGS
        tay
        lda [&mgr+ZONEMGR_ZONES],y
        ora #ZONEF_DISABLED
        sta [&mgr+ZONEMGR_ZONES],y
        bra @zd_exit
@zd_off ds 2
@zd_exit
        MEND

;-----------------------------------------------------------
; _ZoneEnable - Enable a zone
;
; INPUT:
;   &mgr = manager structure
;   A = zone index
;-----------------------------------------------------------
        MACRO
&lab    _ZoneEnable &mgr
&lab    asl a
        sta @ze_off
        asl a
        asl a
        clc
        adc @ze_off
        asl a
        asl a
        clc
        adc #ZONE_FLAGS
        tay
        lda [&mgr+ZONEMGR_ZONES],y
        and #$FFFF-ZONEF_DISABLED
        sta [&mgr+ZONEMGR_ZONES],y
        bra @ze_exit
@ze_off ds 2
@ze_exit
        MEND

;-----------------------------------------------------------
; _ZoneClear - Clear all zones
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ZoneClear &mgr
&lab    stz &mgr+ZONEMGR_COUNT
        MEND




