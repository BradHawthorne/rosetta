;-----------------------------------------------------------
; marker.macros.asm - Map Marker/Waypoint System
; Part of the Rosetta Standard Library
;
; Provides map markers:
; - Multiple marker types (quest, poi, custom)
; - Distance/direction indicators
; - Waypoint navigation
; - Auto-remove on reach
;-----------------------------------------------------------

;-----------------------------------------------------------
; MARKER STRUCTURE
;
;   +0: ID (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Type (word)
;   +8: Icon (word)
;  +10: Color (word)
;  +12: Flags (word)
;-----------------------------------------------------------

MARKER_ID       equ 0
MARKER_X        equ 2
MARKER_Y        equ 4
MARKER_TYPE     equ 6
MARKER_ICON     equ 8
MARKER_COLOR    equ 10
MARKER_FLAGS    equ 12
MARKER_SIZE     equ 14

; Marker types
MARKT_QUEST     equ 0           ; Quest objective
MARKT_POI       equ 1           ; Point of interest
MARKT_ENEMY     equ 2           ; Enemy/threat
MARKT_ALLY      equ 3           ; Friendly
MARKT_ITEM      equ 4           ; Collectible
MARKT_EXIT      equ 5           ; Level exit
MARKT_CUSTOM    equ 6           ; Custom marker

; Marker flags
MARKF_ACTIVE    equ $0001
MARKF_VISIBLE   equ $0002       ; Show on screen
MARKF_TRACKED   equ $0004       ; Currently tracked (waypoint)
MARKF_AUTOREMOVE equ $0008      ; Remove when reached
MARKF_OFFSCREEN equ $0010       ; Show indicator when off-screen
MARKF_DISTANCE  equ $0020       ; Show distance

;-----------------------------------------------------------
; MARKER MANAGER STRUCTURE
;
;   +0: Markers pointer (long)
;   +4: Max markers (word)
;   +6: Active count (word)
;   +8: Player X (word)
;  +10: Player Y (word)
;  +12: Tracked marker (word, index)
;  +14: Reach distance (word)
;  +16: Reach callback (long)
;-----------------------------------------------------------

MARKMGR_MARKERS equ 0
MARKMGR_MAX     equ 4
MARKMGR_COUNT   equ 6
MARKMGR_PX      equ 8
MARKMGR_PY      equ 10
MARKMGR_TRACKED equ 12
MARKMGR_REACH   equ 14
MARKMGR_REACHCB equ 16
MARKMGR_SIZE    equ 20

;-----------------------------------------------------------
; _MarkerMgrInit - Initialize marker manager
;
; INPUT:
;   &mgr = manager structure
;   &markers = marker array
;   &max = maximum markers
;   &reach = reach distance
;-----------------------------------------------------------
        MACRO
&lab    _MarkerMgrInit &mgr,&markers,&max,&reach
&lab    lda #<&markers
        sta &mgr+MARKMGR_MARKERS
        lda #>&markers
        sta &mgr+MARKMGR_MARKERS+2
        lda #&max
        sta &mgr+MARKMGR_MAX
        stz &mgr+MARKMGR_COUNT
        stz &mgr+MARKMGR_PX
        stz &mgr+MARKMGR_PY
        lda #$FFFF
        sta &mgr+MARKMGR_TRACKED
        lda #&reach
        sta &mgr+MARKMGR_REACH
        stz &mgr+MARKMGR_REACHCB
        stz &mgr+MARKMGR_REACHCB+2
        ; Clear markers
        lda #&max
        sta @mmi_cnt
        ldy #MARKER_FLAGS
@mmi_loop
        lda #0
        sta [&mgr+MARKMGR_MARKERS],y
        tya
        clc
        adc #MARKER_SIZE
        tay
        dec @mmi_cnt
        bne @mmi_loop
        bra @mmi_exit
@mmi_cnt ds 2
@mmi_exit
        MEND

;-----------------------------------------------------------
; _MarkerAdd - Add a marker
;
; INPUT:
;   &mgr = manager structure
;   A = ID
;   X = X position
;   Y = Y position
;
; OUTPUT:
;   A = marker index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _MarkerAdd &mgr
&lab    sta @ma_id
        stx @ma_x
        sty @ma_y
        ; Find empty slot
        lda &mgr+MARKMGR_MAX
        sta @ma_cnt
        ldy #0
        ldx #0
@ma_find
        sty @ma_off
        stx @ma_idx
        tya
        clc
        adc #MARKER_FLAGS
        tay
        lda [&mgr+MARKMGR_MARKERS],y
        and #MARKF_ACTIVE
        beq @ma_found
        ldy @ma_off
        tya
        clc
        adc #MARKER_SIZE
        tay
        ldx @ma_idx
        inx
        dec @ma_cnt
        bne @ma_find
        lda #$FFFF
        bra @ma_done
@ma_found
        ldy @ma_off
        lda @ma_id
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda @ma_x
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda @ma_y
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda #MARKT_CUSTOM
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda #0                  ; Default icon
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda #$0F                ; White color
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda #MARKF_ACTIVE|MARKF_VISIBLE|MARKF_OFFSCREEN
        sta [&mgr+MARKMGR_MARKERS],y
        inc &mgr+MARKMGR_COUNT
        lda @ma_idx
@ma_done
        bra @ma_exit
@ma_id  ds 2
@ma_x   ds 2
@ma_y   ds 2
@ma_cnt ds 2
@ma_off ds 2
@ma_idx ds 2
@ma_exit
        MEND

;-----------------------------------------------------------
; _MarkerSetType - Set marker type and appearance
;
; INPUT:
;   &mgr = manager structure
;   A = marker index
;   X = type
;   Y = icon
;-----------------------------------------------------------
        MACRO
&lab    _MarkerSetType &mgr
&lab    sta @mst_idx
        stx @mst_type
        sty @mst_icon
        lda @mst_idx
        asl a                   ; *2
        sta @mst_off
        asl a                   ; *4
        sta @mst_t
        asl a                   ; *8
        clc
        adc @mst_t              ; *12
        adc @mst_off            ; *14 = MARKER_SIZE
        clc
        adc #MARKER_TYPE
        tay
        lda @mst_type
        sta [&mgr+MARKMGR_MARKERS],y
        iny
        iny
        lda @mst_icon
        sta [&mgr+MARKMGR_MARKERS],y
        bra @mst_exit
@mst_idx ds 2
@mst_type ds 2
@mst_icon ds 2
@mst_off ds 2
@mst_t  ds 2
@mst_exit
        MEND

;-----------------------------------------------------------
; _MarkerRemove - Remove a marker
;
; INPUT:
;   &mgr = manager structure
;   A = marker index
;-----------------------------------------------------------
        MACRO
&lab    _MarkerRemove &mgr
&lab    sta @mr_idx
        ; Calculate offset
        asl a
        sta @mr_off
        asl a
        sta @mr_t
        asl a
        clc
        adc @mr_t
        adc @mr_off
        clc
        adc #MARKER_FLAGS
        tay
        lda #0
        sta [&mgr+MARKMGR_MARKERS],y
        dec &mgr+MARKMGR_COUNT
        ; Clear tracking if this was tracked
        lda @mr_idx
        cmp &mgr+MARKMGR_TRACKED
        bne @mr_done
        lda #$FFFF
        sta &mgr+MARKMGR_TRACKED
@mr_done
        bra @mr_exit
@mr_idx ds 2
@mr_off ds 2
@mr_t   ds 2
@mr_exit
        MEND

;-----------------------------------------------------------
; _MarkerTrack - Set tracked marker (waypoint)
;
; INPUT:
;   &mgr = manager structure
;   A = marker index ($FFFF to clear)
;-----------------------------------------------------------
        MACRO
&lab    _MarkerTrack &mgr
&lab    sta @mt_idx
        ; Clear old tracked flag
        lda &mgr+MARKMGR_TRACKED
        cmp #$FFFF
        beq @mt_set
        asl a
        sta @mt_off
        asl a
        sta @mt_t
        asl a
        clc
        adc @mt_t
        adc @mt_off
        clc
        adc #MARKER_FLAGS
        tay
        lda [&mgr+MARKMGR_MARKERS],y
        and #$FFFF-MARKF_TRACKED
        sta [&mgr+MARKMGR_MARKERS],y
@mt_set
        lda @mt_idx
        sta &mgr+MARKMGR_TRACKED
        cmp #$FFFF
        beq @mt_done
        ; Set tracked flag
        asl a
        sta @mt_off
        asl a
        sta @mt_t
        asl a
        clc
        adc @mt_t
        adc @mt_off
        clc
        adc #MARKER_FLAGS
        tay
        lda [&mgr+MARKMGR_MARKERS],y
        ora #MARKF_TRACKED
        sta [&mgr+MARKMGR_MARKERS],y
@mt_done
        bra @mt_exit
@mt_idx ds 2
@mt_off ds 2
@mt_t   ds 2
@mt_exit
        MEND

;-----------------------------------------------------------
; _MarkerSetPlayerPos - Update player position
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _MarkerSetPlayerPos &mgr
&lab    sta &mgr+MARKMGR_PX
        stx &mgr+MARKMGR_PY
        MEND

;-----------------------------------------------------------
; _MarkerGetDistance - Get distance to marker
;
; INPUT:
;   &mgr = manager structure
;   A = marker index
;
; OUTPUT:
;   A = distance (Manhattan)
;-----------------------------------------------------------
        MACRO
&lab    _MarkerGetDistance &mgr
&lab    asl a
        sta @mgd_off
        asl a
        sta @mgd_t
        asl a
        clc
        adc @mgd_t
        adc @mgd_off
        tay
        iny
        iny
        lda [&mgr+MARKMGR_MARKERS],y     ; X
        sec
        sbc &mgr+MARKMGR_PX
        bpl @mgd_dxp
        eor #$FFFF
        inc a
@mgd_dxp
        sta @mgd_dx
        iny
        iny
        lda [&mgr+MARKMGR_MARKERS],y     ; Y
        sec
        sbc &mgr+MARKMGR_PY
        bpl @mgd_dyp
        eor #$FFFF
        inc a
@mgd_dyp
        clc
        adc @mgd_dx
        bra @mgd_exit
@mgd_off ds 2
@mgd_t  ds 2
@mgd_dx ds 2
@mgd_exit
        MEND

;-----------------------------------------------------------
; _MarkerGetDirection - Get direction to tracked marker
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = direction (0-7, 0=right, 2=down, 4=left, 6=up)
;   ($FFFF if no tracked marker)
;-----------------------------------------------------------
        MACRO
&lab    _MarkerGetDirection &mgr
&lab    lda &mgr+MARKMGR_TRACKED
        cmp #$FFFF
        beq @mgdir_none
        ; Get marker position
        asl a
        sta @mgdir_off
        asl a
        sta @mgdir_t
        asl a
        clc
        adc @mgdir_t
        adc @mgdir_off
        tay
        iny
        iny
        lda [&mgr+MARKMGR_MARKERS],y     ; X
        sec
        sbc &mgr+MARKMGR_PX
        sta @mgdir_dx
        iny
        iny
        lda [&mgr+MARKMGR_MARKERS],y     ; Y
        sec
        sbc &mgr+MARKMGR_PY
        sta @mgdir_dy
        ; Determine direction
        ; Simple 8-direction based on signs and magnitudes
        lda @mgdir_dx
        bpl @mgdir_xpos
        eor #$FFFF
        inc a
@mgdir_xpos
        sta @mgdir_ax
        lda @mgdir_dy
        bpl @mgdir_ypos
        eor #$FFFF
        inc a
@mgdir_ypos
        sta @mgdir_ay
        ; Compare magnitudes
        lda @mgdir_ax
        cmp @mgdir_ay
        bcs @mgdir_xdom
        ; Y dominant
        lda @mgdir_dy
        bpl @mgdir_south
        lda #6                  ; North
        bra @mgdir_done
@mgdir_south
        lda #2                  ; South
        bra @mgdir_done
@mgdir_xdom
        ; X dominant
        lda @mgdir_dx
        bpl @mgdir_east
        lda #4                  ; West
        bra @mgdir_done
@mgdir_east
        lda #0                  ; East
        bra @mgdir_done
@mgdir_none
        lda #$FFFF
@mgdir_done
        bra @mgdir_exit
@mgdir_off ds 2
@mgdir_t ds 2
@mgdir_dx ds 2
@mgdir_dy ds 2
@mgdir_ax ds 2
@mgdir_ay ds 2
@mgdir_exit
        MEND

;-----------------------------------------------------------
; _MarkerUpdate - Update marker system
;
; INPUT:
;   &mgr = manager structure
;
; Checks for reached markers. Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _MarkerUpdate &mgr
&lab    lda &mgr+MARKMGR_MAX
        sta @mu_cnt
        ldy #0
        ldx #0
@mu_loop
        sty @mu_off
        stx @mu_idx
        ; Check active
        tya
        clc
        adc #MARKER_FLAGS
        tay
        lda [&mgr+MARKMGR_MARKERS],y
        and #MARKF_ACTIVE
        beq @mu_next
        ; Check auto-remove flag
        lda [&mgr+MARKMGR_MARKERS],y
        and #MARKF_AUTOREMOVE
        beq @mu_next
        ; Calculate distance
        ldy @mu_off
        iny
        iny
        lda [&mgr+MARKMGR_MARKERS],y     ; X
        sec
        sbc &mgr+MARKMGR_PX
        bpl @mu_dxp
        eor #$FFFF
        inc a
@mu_dxp sta @mu_dx
        iny
        iny
        lda [&mgr+MARKMGR_MARKERS],y     ; Y
        sec
        sbc &mgr+MARKMGR_PY
        bpl @mu_dyp
        eor #$FFFF
        inc a
@mu_dyp clc
        adc @mu_dx
        ; Check if reached
        cmp &mgr+MARKMGR_REACH
        bcs @mu_next
        ; Reached! Remove marker
        ldy @mu_off
        lda [&mgr+MARKMGR_MARKERS],y     ; ID
        sta @mu_id
        tya
        clc
        adc #MARKER_FLAGS
        tay
        lda #0
        sta [&mgr+MARKMGR_MARKERS],y
        dec &mgr+MARKMGR_COUNT
        ; Clear tracking if needed
        lda @mu_idx
        cmp &mgr+MARKMGR_TRACKED
        bne @mu_cb
        lda #$FFFF
        sta &mgr+MARKMGR_TRACKED
@mu_cb
        ; Call callback
        lda &mgr+MARKMGR_REACHCB+2
        ora &mgr+MARKMGR_REACHCB
        beq @mu_next
        lda @mu_id
        jsr @mu_rcb
        bra @mu_next
@mu_rcb jml [&mgr+MARKMGR_REACHCB]
@mu_next
        ldy @mu_off
        tya
        clc
        adc #MARKER_SIZE
        tay
        ldx @mu_idx
        inx
        dec @mu_cnt
        bne @mu_loop
        bra @mu_exit
@mu_cnt ds 2
@mu_off ds 2
@mu_idx ds 2
@mu_dx  ds 2
@mu_id  ds 2
@mu_exit
        MEND

;-----------------------------------------------------------
; _MarkerSetReachCallback - Set reach callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=marker ID)
;-----------------------------------------------------------
        MACRO
&lab    _MarkerSetReachCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+MARKMGR_REACHCB
        lda #>&callback
        sta &mgr+MARKMGR_REACHCB+2
        MEND



