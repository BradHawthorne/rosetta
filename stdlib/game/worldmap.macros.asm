;-----------------------------------------------------------
; worldmap.macros.asm - World Map Navigation
; Part of the Rosetta Standard Library
;
; Provides overworld map navigation:
; - Location nodes with connections
; - Path drawing
; - Unlock progression
; - Fast travel
;-----------------------------------------------------------

;-----------------------------------------------------------
; MAP LOCATION STRUCTURE
;
;   +0: ID (word)
;   +2: X position (word, map coordinates)
;   +4: Y position (word)
;   +6: Type (word)
;   +8: Name ID (word, string table)
;  +10: Connections (4 bytes, up to 4 neighbor IDs)
;  +14: Flags (word)
;-----------------------------------------------------------

MAPLOC_ID       equ 0
MAPLOC_X        equ 2
MAPLOC_Y        equ 4
MAPLOC_TYPE     equ 6
MAPLOC_NAME     equ 8
MAPLOC_CONN     equ 10          ; 4 bytes for 4 connections
MAPLOC_FLAGS    equ 14
MAPLOC_SIZE     equ 16

; Location types
MAPLOCT_TOWN    equ 0
MAPLOCT_DUNGEON equ 1
MAPLOCT_SHOP    equ 2
MAPLOCT_BOSS    equ 3
MAPLOCT_SECRET  equ 4
MAPLOCT_SAVE    equ 5
MAPLOCT_EVENT   equ 6

; Location flags
MAPLOCF_ACTIVE  equ $0001
MAPLOCF_VISITED equ $0002       ; Has been visited
MAPLOCF_UNLOCKED equ $0004      ; Can travel to
MAPLOCF_CURRENT equ $0008       ; Player is here
MAPLOCF_HIDDEN  equ $0010       ; Not visible until revealed
MAPLOCF_CLEARED equ $0020       ; Dungeon/boss cleared

;-----------------------------------------------------------
; MAP PATH STRUCTURE (for path drawing)
;
;   +0: Start location (word, index)
;   +2: End location (word, index)
;   +4: Flags (word)
;-----------------------------------------------------------

MAPPATH_START   equ 0
MAPPATH_END     equ 2
MAPPATH_FLAGS   equ 4
MAPPATH_SIZE    equ 6

; Path flags
MAPPATHF_ACTIVE equ $0001
MAPPATHF_WALKED equ $0002       ; Player has walked this path
MAPPATHF_HIDDEN equ $0004

;-----------------------------------------------------------
; WORLD MAP STRUCTURE
;
;   +0: Locations pointer (long)
;   +4: Location count (word)
;   +6: Paths pointer (long)
;  +10: Path count (word)
;  +12: Current location (word, index)
;  +14: Selected location (word, index)
;  +16: Cursor X (word)
;  +18: Cursor Y (word)
;  +20: Travel callback (long)
;  +24: Flags (word)
;-----------------------------------------------------------

WMAP_LOCS       equ 0
WMAP_LOCCOUNT   equ 4
WMAP_PATHS      equ 6
WMAP_PATHCOUNT  equ 10
WMAP_CURRENT    equ 12
WMAP_SELECTED   equ 14
WMAP_CURSORX    equ 16
WMAP_CURSORY    equ 18
WMAP_TRAVELCB   equ 20
WMAP_FLAGS      equ 24
WMAP_SIZE       equ 26

; World map flags
WMAPF_ACTIVE    equ $0001
WMAPF_CURSOR    equ $0002       ; Free cursor mode
WMAPF_FASTTRAVEL equ $0004      ; Can fast travel

;-----------------------------------------------------------
; _WorldMapInit - Initialize world map
;
; INPUT:
;   &map = map structure
;   &locs = location array
;   &loccount = number of locations
;   &paths = path array
;   &pathcount = number of paths
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapInit &map,&locs,&loccount,&paths,&pathcount
&lab    lda #<&locs
        sta &map+WMAP_LOCS
        lda #>&locs
        sta &map+WMAP_LOCS+2
        lda #&loccount
        sta &map+WMAP_LOCCOUNT
        lda #<&paths
        sta &map+WMAP_PATHS
        lda #>&paths
        sta &map+WMAP_PATHS+2
        lda #&pathcount
        sta &map+WMAP_PATHCOUNT
        lda #$FFFF
        sta &map+WMAP_CURRENT
        sta &map+WMAP_SELECTED
        stz &map+WMAP_CURSORX
        stz &map+WMAP_CURSORY
        stz &map+WMAP_TRAVELCB
        stz &map+WMAP_TRAVELCB+2
        lda #WMAPF_ACTIVE|WMAPF_FASTTRAVEL
        sta &map+WMAP_FLAGS
        MEND

;-----------------------------------------------------------
; _WorldMapSetCurrent - Set current location
;
; INPUT:
;   &map = map structure
;   A = location index
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapSetCurrent &map
&lab    sta @wmsc_idx
        ; Clear old current
        lda &map+WMAP_CURRENT
        cmp #$FFFF
        beq @wmsc_set
        asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        and #$FFFF-MAPLOCF_CURRENT
        sta [&map+WMAP_LOCS],y
@wmsc_set
        ; Set new current
        lda @wmsc_idx
        sta &map+WMAP_CURRENT
        sta &map+WMAP_SELECTED
        cmp #$FFFF
        beq @wmsc_done
        asl a
        asl a
        asl a
        asl a
        sta @wmsc_off
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        ora #MAPLOCF_CURRENT|MAPLOCF_VISITED|MAPLOCF_UNLOCKED
        sta [&map+WMAP_LOCS],y
        ; Set cursor to location position
        ldy @wmsc_off
        iny
        iny
        lda [&map+WMAP_LOCS],y
        sta &map+WMAP_CURSORX
        iny
        iny
        lda [&map+WMAP_LOCS],y
        sta &map+WMAP_CURSORY
@wmsc_done
        bra @wmsc_exit
@wmsc_idx ds 2
@wmsc_off ds 2
@wmsc_exit
        MEND

;-----------------------------------------------------------
; _WorldMapNavigate - Navigate to connected location
;
; INPUT:
;   &map = map structure
;   A = direction (0=up, 1=down, 2=left, 3=right)
;
; OUTPUT:
;   A = new selected location ($FFFF if no connection)
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapNavigate &map
&lab    sta @wmn_dir
        ; Get current selection's connections
        lda &map+WMAP_SELECTED
        cmp #$FFFF
        beq @wmn_fail
        asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_CONN
        clc
        adc @wmn_dir            ; Add direction offset
        tay
        ; Get connection (byte)
        lda [&map+WMAP_LOCS],y
        and #$00FF
        cmp #$FF                ; No connection
        beq @wmn_fail
        sta @wmn_new
        ; Check if unlocked
        asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        and #MAPLOCF_UNLOCKED
        beq @wmn_fail
        lda [&map+WMAP_LOCS],y
        and #MAPLOCF_HIDDEN
        bne @wmn_fail
        ; Select it
        lda @wmn_new
        sta &map+WMAP_SELECTED
        ; Update cursor
        asl a
        asl a
        asl a
        asl a
        tay
        iny
        iny
        lda [&map+WMAP_LOCS],y
        sta &map+WMAP_CURSORX
        iny
        iny
        lda [&map+WMAP_LOCS],y
        sta &map+WMAP_CURSORY
        lda @wmn_new
        bra @wmn_done
@wmn_fail
        lda #$FFFF
@wmn_done
        bra @wmn_exit
@wmn_dir ds 2
@wmn_new ds 2
@wmn_exit
        MEND

;-----------------------------------------------------------
; _WorldMapTravel - Travel to selected location
;
; INPUT:
;   &map = map structure
;
; OUTPUT:
;   C = set if traveled
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapTravel &map
&lab    lda &map+WMAP_SELECTED
        cmp #$FFFF
        beq @wmt_fail
        cmp &map+WMAP_CURRENT
        beq @wmt_fail           ; Already there
        ; Check if can fast travel
        lda &map+WMAP_FLAGS
        and #WMAPF_FASTTRAVEL
        beq @wmt_check
        ; Fast travel - any unlocked location
        lda &map+WMAP_SELECTED
        asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        and #MAPLOCF_UNLOCKED
        beq @wmt_fail
        bra @wmt_go
@wmt_check
        ; Must be adjacent
        lda &map+WMAP_CURRENT
        asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_CONN
        tay
        lda &map+WMAP_SELECTED
        sta @wmt_sel
        ; Check all 4 connections
        ldx #4
@wmt_cloop
        lda [&map+WMAP_LOCS],y
        and #$00FF
        cmp @wmt_sel
        beq @wmt_go
        iny
        dex
        bne @wmt_cloop
        ; Not adjacent
        bra @wmt_fail
@wmt_go
        ; Mark path as walked
        jsr @wmt_markpath
        ; Move to new location
        lda &map+WMAP_SELECTED
        _WorldMapSetCurrent &map
        ; Call travel callback
        lda &map+WMAP_TRAVELCB+2
        ora &map+WMAP_TRAVELCB
        beq @wmt_ok
        lda &map+WMAP_CURRENT
        jsr @wmt_tcb
@wmt_ok sec
        bra @wmt_done
@wmt_fail
        clc
@wmt_done
        bra @wmt_exit
@wmt_tcb
        jml [&map+WMAP_TRAVELCB]
        ; Mark path between current and selected as walked
@wmt_markpath
        lda &map+WMAP_PATHCOUNT
        sta @wmt_pcnt
        ldy #0
@wmt_ploop
        sty @wmt_poff
        ; Get start/end
        lda [&map+WMAP_PATHS],y
        sta @wmt_ps
        iny
        iny
        lda [&map+WMAP_PATHS],y
        sta @wmt_pe
        ; Check if matches (either direction)
        lda @wmt_ps
        cmp &map+WMAP_CURRENT
        bne @wmt_chkrev
        lda @wmt_pe
        cmp @wmt_sel
        beq @wmt_mark
        bra @wmt_pnext
@wmt_chkrev
        lda @wmt_ps
        cmp @wmt_sel
        bne @wmt_pnext
        lda @wmt_pe
        cmp &map+WMAP_CURRENT
        bne @wmt_pnext
@wmt_mark
        ; Mark as walked
        ldy @wmt_poff
        tya
        clc
        adc #MAPPATH_FLAGS
        tay
        lda [&map+WMAP_PATHS],y
        ora #MAPPATHF_WALKED
        sta [&map+WMAP_PATHS],y
        rts
@wmt_pnext
        ldy @wmt_poff
        tya
        clc
        adc #MAPPATH_SIZE
        tay
        dec @wmt_pcnt
        bne @wmt_ploop
        rts
@wmt_sel ds 2
@wmt_pcnt ds 2
@wmt_poff ds 2
@wmt_ps ds 2
@wmt_pe ds 2
@wmt_exit
        MEND

;-----------------------------------------------------------
; _WorldMapUnlock - Unlock a location
;
; INPUT:
;   &map = map structure
;   A = location index
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapUnlock &map
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        ora #MAPLOCF_UNLOCKED
        sta [&map+WMAP_LOCS],y
        MEND

;-----------------------------------------------------------
; _WorldMapReveal - Reveal a hidden location
;
; INPUT:
;   &map = map structure
;   A = location index
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapReveal &map
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        and #$FFFF-MAPLOCF_HIDDEN
        ora #MAPLOCF_ACTIVE
        sta [&map+WMAP_LOCS],y
        MEND

;-----------------------------------------------------------
; _WorldMapSetCleared - Mark location as cleared
;
; INPUT:
;   &map = map structure
;   A = location index
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapSetCleared &map
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        ora #MAPLOCF_CLEARED
        sta [&map+WMAP_LOCS],y
        MEND

;-----------------------------------------------------------
; _WorldMapGetLocation - Get location info
;
; INPUT:
;   &map = map structure
;   A = location index
;
; OUTPUT:
;   A = X position
;   X = Y position
;   Y = type
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapGetLocation &map
&lab    asl a
        asl a
        asl a
        asl a
        tay
        iny
        iny
        lda [&map+WMAP_LOCS],y
        sta @wmgl_x
        iny
        iny
        lda [&map+WMAP_LOCS],y
        sta @wmgl_y
        iny
        iny
        lda [&map+WMAP_LOCS],y
        tay
        ldx @wmgl_y
        lda @wmgl_x
        bra @wmgl_exit
@wmgl_x ds 2
@wmgl_y ds 2
@wmgl_exit
        MEND

;-----------------------------------------------------------
; _WorldMapIsVisited - Check if location visited
;
; INPUT:
;   &map = map structure
;   A = location index
;
; OUTPUT:
;   Z = clear if visited
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapIsVisited &map
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #MAPLOC_FLAGS
        tay
        lda [&map+WMAP_LOCS],y
        and #MAPLOCF_VISITED
        MEND

;-----------------------------------------------------------
; _WorldMapSetCallback - Set travel callback
;
; INPUT:
;   &map = map structure
;   &callback = callback (A=location index)
;-----------------------------------------------------------
        MACRO
&lab    _WorldMapSetCallback &map,&callback
&lab    lda #<&callback
        sta &map+WMAP_TRAVELCB
        lda #>&callback
        sta &map+WMAP_TRAVELCB+2
        MEND



