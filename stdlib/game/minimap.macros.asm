;-----------------------------------------------------------
; minimap.macros.asm - Minimap Display System
; Part of the Rosetta Standard Library
;
; Provides minimap rendering:
; - Scaled world view
; - Entity markers (player, enemies, items)
; - Fog of war
; - Configurable position/size
;-----------------------------------------------------------

;-----------------------------------------------------------
; MINIMAP STRUCTURE
;
;   +0: Screen X position (word)
;   +2: Screen Y position (word)
;   +4: Width in pixels (word)
;   +6: Height in pixels (word)
;   +8: World width (word)
;  +10: World height (word)
;  +12: Scale X (8.8 fixed) (word)
;  +14: Scale Y (8.8 fixed) (word)
;  +16: Camera X offset (word)
;  +18: Camera Y offset (word)
;  +20: Background color (word)
;  +22: Border color (word)
;  +24: Flags (word)
;-----------------------------------------------------------

MMAP_SCREENX    equ 0
MMAP_SCREENY    equ 2
MMAP_WIDTH      equ 4
MMAP_HEIGHT     equ 6
MMAP_WORLDW     equ 8
MMAP_WORLDH     equ 10
MMAP_SCALEX     equ 12
MMAP_SCALEY     equ 14
MMAP_CAMX       equ 16
MMAP_CAMY       equ 18
MMAP_BGCOLOR    equ 20
MMAP_BORDER     equ 22
MMAP_FLAGS      equ 24
MMAP_SIZE       equ 26

; Minimap flags
MMAPF_VISIBLE   equ $0001       ; Minimap visible
MMAPF_BORDER    equ $0002       ; Draw border
MMAPF_FOG       equ $0004       ; Use fog of war
MMAPF_ROTATE    equ $0008       ; Rotate with player

;-----------------------------------------------------------
; MINIMAP MARKER STRUCTURE
;
;   +0: World X position (word)
;   +2: World Y position (word)
;   +4: Marker type (word)
;   +6: Color (word)
;   +8: Flags (word)
;-----------------------------------------------------------

MMARK_X         equ 0
MMARK_Y         equ 2
MMARK_TYPE      equ 4
MMARK_COLOR     equ 6
MMARK_FLAGS     equ 8
MMARK_SIZE      equ 10

; Marker types
MARKTYPE_NONE   equ 0
MARKTYPE_PLAYER equ 1           ; Player position (usually centered)
MARKTYPE_ENEMY  equ 2           ; Enemy
MARKTYPE_ALLY   equ 3           ; Friendly NPC
MARKTYPE_ITEM   equ 4           ; Pickup/treasure
MARKTYPE_GOAL   equ 5           ; Objective marker
MARKTYPE_DOOR   equ 6           ; Exit/entrance
MARKTYPE_CUSTOM equ 7           ; Custom marker

; Marker flags
MARKF_ACTIVE    equ $0001
MARKF_BLINK     equ $0002       ; Blink on/off
MARKF_PULSE     equ $0004       ; Pulse size
MARKF_ARROW     equ $0008       ; Show direction arrow

;-----------------------------------------------------------
; _MinimapInit - Initialize minimap
;
; INPUT:
;   &mmap = minimap structure
;   &sx, &sy = screen position
;   &w, &h = minimap size in pixels
;   &ww, &wh = world size
;-----------------------------------------------------------
        MACRO
&lab    _MinimapInit &mmap,&sx,&sy,&w,&h,&ww,&wh
&lab    lda #&sx
        sta &mmap+MMAP_SCREENX
        lda #&sy
        sta &mmap+MMAP_SCREENY
        lda #&w
        sta &mmap+MMAP_WIDTH
        lda #&h
        sta &mmap+MMAP_HEIGHT
        lda #&ww
        sta &mmap+MMAP_WORLDW
        lda #&wh
        sta &mmap+MMAP_WORLDH
        ; Calculate scale (world/minimap * 256)
        ; scaleX = worldW * 256 / width
        lda #&ww
        xba                     ; *256
        ldx #&w
        stx @mi_t
        ; Simple division
        stz @mi_q
@mi_dx  cmp @mi_t
        bcc @mi_ddone
        sec
        sbc @mi_t
        inc @mi_q
        bra @mi_dx
@mi_ddone
        lda @mi_q
        sta &mmap+MMAP_SCALEX
        ; scaleY = worldH * 256 / height
        lda #&wh
        xba
        ldx #&h
        stx @mi_t
        stz @mi_q
@mi_dy  cmp @mi_t
        bcc @mi_ddone2
        sec
        sbc @mi_t
        inc @mi_q
        bra @mi_dy
@mi_ddone2
        lda @mi_q
        sta &mmap+MMAP_SCALEY
        ; Defaults
        stz &mmap+MMAP_CAMX
        stz &mmap+MMAP_CAMY
        lda #$00                ; Black background
        sta &mmap+MMAP_BGCOLOR
        lda #$0F                ; White border
        sta &mmap+MMAP_BORDER
        lda #MMAPF_VISIBLE+MMAPF_BORDER
        sta &mmap+MMAP_FLAGS
        bra @mi_exit
@mi_t   ds 2
@mi_q   ds 2
@mi_exit
        MEND

;-----------------------------------------------------------
; _MinimapSetCamera - Set camera offset
;
; INPUT:
;   &mmap = minimap structure
;   A = camera X (world coords)
;   X = camera Y (world coords)
;-----------------------------------------------------------
        MACRO
&lab    _MinimapSetCamera &mmap
&lab    sta &mmap+MMAP_CAMX
        stx &mmap+MMAP_CAMY
        MEND

;-----------------------------------------------------------
; _MinimapWorldToScreen - Convert world coords to minimap coords
;
; INPUT:
;   &mmap = minimap structure
;   A = world X
;   X = world Y
;
; OUTPUT:
;   A = minimap X ($FFFF if off minimap)
;   X = minimap Y
;-----------------------------------------------------------
        MACRO
&lab    _MinimapWorldToScreen &mmap
&lab    sta @mwts_wx
        stx @mwts_wy
        ; x = (worldX - camX) * 256 / scaleX + screenX
        lda @mwts_wx
        sec
        sbc &mmap+MMAP_CAMX
        bmi @mwts_off
        xba                     ; *256
        ; Divide by scale
        ldx &mmap+MMAP_SCALEX
        stx @mwts_t
        stz @mwts_q
@mwts_dx
        cmp @mwts_t
        bcc @mwts_ddone
        sec
        sbc @mwts_t
        inc @mwts_q
        bra @mwts_dx
@mwts_ddone
        lda @mwts_q
        ; Check bounds
        cmp &mmap+MMAP_WIDTH
        bcs @mwts_off
        clc
        adc &mmap+MMAP_SCREENX
        sta @mwts_sx
        ; Same for Y
        lda @mwts_wy
        sec
        sbc &mmap+MMAP_CAMY
        bmi @mwts_off
        xba
        ldx &mmap+MMAP_SCALEY
        stx @mwts_t
        stz @mwts_q
@mwts_dy
        cmp @mwts_t
        bcc @mwts_ddone2
        sec
        sbc @mwts_t
        inc @mwts_q
        bra @mwts_dy
@mwts_ddone2
        lda @mwts_q
        cmp &mmap+MMAP_HEIGHT
        bcs @mwts_off
        clc
        adc &mmap+MMAP_SCREENY
        tax
        lda @mwts_sx
        bra @mwts_done
@mwts_off
        lda #$FFFF
        ldx #$FFFF
@mwts_done
        bra @mwts_exit
@mwts_wx ds 2
@mwts_wy ds 2
@mwts_sx ds 2
@mwts_t ds 2
@mwts_q ds 2
@mwts_exit
        MEND

;-----------------------------------------------------------
; _MinimapMarkerInit - Initialize a marker
;
; INPUT:
;   &mark = marker structure
;   &type = marker type
;   &color = marker color
;-----------------------------------------------------------
        MACRO
&lab    _MinimapMarkerInit &mark,&type,&color
&lab    stz &mark+MMARK_X
        stz &mark+MMARK_Y
        lda #&type
        sta &mark+MMARK_TYPE
        lda #&color
        sta &mark+MMARK_COLOR
        lda #MARKF_ACTIVE
        sta &mark+MMARK_FLAGS
        MEND

;-----------------------------------------------------------
; _MinimapMarkerSetPos - Set marker position
;
; INPUT:
;   &mark = marker structure
;   A = world X
;   X = world Y
;-----------------------------------------------------------
        MACRO
&lab    _MinimapMarkerSetPos &mark
&lab    sta &mark+MMARK_X
        stx &mark+MMARK_Y
        MEND

;-----------------------------------------------------------
; _MinimapDrawMarker - Draw a single marker
;
; INPUT:
;   &mmap = minimap structure
;   &mark = marker structure
;
; Draws marker at appropriate position on minimap.
; (Actual pixel drawing would be hardware-specific)
;-----------------------------------------------------------
        MACRO
&lab    _MinimapDrawMarker &mmap,&mark
&lab    ; Check if active
        lda &mark+MMARK_FLAGS
        and #MARKF_ACTIVE
        beq @mdm_done
        ; Check blinking
        lda &mark+MMARK_FLAGS
        and #MARKF_BLINK
        beq @mdm_noblink
        ; Toggle visibility based on frame counter
        ; (Would use game frame counter)
@mdm_noblink
        ; Convert world to screen coords
        lda &mark+MMARK_X
        ldx &mark+MMARK_Y
        _MinimapWorldToScreen &mmap
        cmp #$FFFF
        beq @mdm_done
        ; A = screen X, X = screen Y
        ; Would draw pixel/marker here based on type
        sta @mdm_sx
        stx @mdm_sy
        ; Marker color
        lda &mark+MMARK_COLOR
        sta @mdm_col
        ; Draw based on type (simplified - single pixel)
        ; Actual drawing would plot to SHR screen
@mdm_done
        bra @mdm_exit
@mdm_sx ds 2
@mdm_sy ds 2
@mdm_col ds 2
@mdm_exit
        MEND

;-----------------------------------------------------------
; _MinimapShow - Show minimap
;
; INPUT:
;   &mmap = minimap structure
;-----------------------------------------------------------
        MACRO
&lab    _MinimapShow &mmap
&lab    lda &mmap+MMAP_FLAGS
        ora #MMAPF_VISIBLE
        sta &mmap+MMAP_FLAGS
        MEND

;-----------------------------------------------------------
; _MinimapHide - Hide minimap
;
; INPUT:
;   &mmap = minimap structure
;-----------------------------------------------------------
        MACRO
&lab    _MinimapHide &mmap
&lab    lda &mmap+MMAP_FLAGS
        and #$FFFF-MMAPF_VISIBLE
        sta &mmap+MMAP_FLAGS
        MEND

;-----------------------------------------------------------
; _MinimapToggle - Toggle minimap visibility
;
; INPUT:
;   &mmap = minimap structure
;-----------------------------------------------------------
        MACRO
&lab    _MinimapToggle &mmap
&lab    lda &mmap+MMAP_FLAGS
        eor #MMAPF_VISIBLE
        sta &mmap+MMAP_FLAGS
        MEND

;-----------------------------------------------------------
; _MinimapIsVisible - Check if minimap is visible
;
; INPUT:
;   &mmap = minimap structure
;
; OUTPUT:
;   Z = clear if visible
;-----------------------------------------------------------
        MACRO
&lab    _MinimapIsVisible &mmap
&lab    lda &mmap+MMAP_FLAGS
        and #MMAPF_VISIBLE
        MEND

;-----------------------------------------------------------
; _MinimapSetColors - Set minimap colors
;
; INPUT:
;   &mmap = minimap structure
;   A = background color
;   X = border color
;-----------------------------------------------------------
        MACRO
&lab    _MinimapSetColors &mmap
&lab    sta &mmap+MMAP_BGCOLOR
        stx &mmap+MMAP_BORDER
        MEND


