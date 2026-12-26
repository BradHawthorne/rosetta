;-----------------------------------------------------------
; viewport.macros.asm - Viewport and Camera Bounds
; Part of the Rosetta Standard Library
;
; Provides viewport management:
; - Camera bounds and clamping
; - Screen-to-world conversion
; - Visibility culling
; - Split-screen support
;-----------------------------------------------------------

;-----------------------------------------------------------
; VIEWPORT STRUCTURE
;
;   +0: Screen X (word, viewport position on screen)
;   +2: Screen Y (word)
;   +4: Width (word, viewport size)
;   +6: Height (word)
;   +8: World X (word, camera position in world)
;  +10: World Y (word)
;  +12: World min X (word, camera bounds)
;  +14: World min Y (word)
;  +16: World max X (word)
;  +18: World max Y (word)
;  +20: Zoom (word, 8.8 fixed, $0100=1x)
;  +22: Flags (word)
;-----------------------------------------------------------

VP_SCREENX      equ 0
VP_SCREENY      equ 2
VP_WIDTH        equ 4
VP_HEIGHT       equ 6
VP_WORLDX       equ 8
VP_WORLDY       equ 10
VP_MINX         equ 12
VP_MINY         equ 14
VP_MAXX         equ 16
VP_MAXY         equ 18
VP_ZOOM         equ 20
VP_FLAGS        equ 22
VP_SIZE         equ 24

; Viewport flags
VPF_ACTIVE      equ $0001
VPF_CLAMP       equ $0002       ; Clamp to bounds
VPF_VISIBLE     equ $0004

;-----------------------------------------------------------
; _ViewportInit - Initialize viewport
;
; INPUT:
;   &vp = viewport structure
;   &screenx = screen X position
;   &screeny = screen Y position
;   &width = viewport width
;   &height = viewport height
;-----------------------------------------------------------
        MACRO
&lab    _ViewportInit &vp,&screenx,&screeny,&width,&height
&lab    lda #&screenx
        sta &vp+VP_SCREENX
        lda #&screeny
        sta &vp+VP_SCREENY
        lda #&width
        sta &vp+VP_WIDTH
        lda #&height
        sta &vp+VP_HEIGHT
        stz &vp+VP_WORLDX
        stz &vp+VP_WORLDY
        stz &vp+VP_MINX
        stz &vp+VP_MINY
        lda #$7FFF              ; Large default bounds
        sta &vp+VP_MAXX
        sta &vp+VP_MAXY
        lda #$0100              ; 1x zoom
        sta &vp+VP_ZOOM
        lda #VPF_ACTIVE+VPF_CLAMP+VPF_VISIBLE
        sta &vp+VP_FLAGS
        MEND

;-----------------------------------------------------------
; _ViewportSetBounds - Set world bounds
;
; INPUT:
;   &vp = viewport structure
;   Stack: minx, miny, maxx, maxy (words)
;-----------------------------------------------------------
        MACRO
&lab    _ViewportSetBounds &vp
&lab    ply                     ; Return addr
        pla
        sta &vp+VP_MAXY
        pla
        sta &vp+VP_MAXX
        pla
        sta &vp+VP_MINY
        pla
        sta &vp+VP_MINX
        phy
        MEND

;-----------------------------------------------------------
; _ViewportSetPosition - Set camera position
;
; INPUT:
;   &vp = viewport structure
;   A = world X
;   X = world Y
;-----------------------------------------------------------
        MACRO
&lab    _ViewportSetPosition &vp
&lab    sta @vsp_x
        stx @vsp_y
        ; Check clamping
        lda &vp+VP_FLAGS
        and #VPF_CLAMP
        beq @vsp_store
        ; Clamp X
        lda @vsp_x
        cmp &vp+VP_MINX
        bcs @vsp_chkmaxx
        lda &vp+VP_MINX
        sta @vsp_x
        bra @vsp_clampy
@vsp_chkmaxx
        ; Max X = bound - viewport width
        lda &vp+VP_MAXX
        sec
        sbc &vp+VP_WIDTH
        cmp @vsp_x
        bcs @vsp_clampy
        sta @vsp_x
@vsp_clampy
        lda @vsp_y
        cmp &vp+VP_MINY
        bcs @vsp_chkmaxy
        lda &vp+VP_MINY
        sta @vsp_y
        bra @vsp_store
@vsp_chkmaxy
        lda &vp+VP_MAXY
        sec
        sbc &vp+VP_HEIGHT
        cmp @vsp_y
        bcs @vsp_store
        sta @vsp_y
@vsp_store
        lda @vsp_x
        sta &vp+VP_WORLDX
        lda @vsp_y
        sta &vp+VP_WORLDY
        bra @vsp_exit
@vsp_x  ds 2
@vsp_y  ds 2
@vsp_exit
        MEND

;-----------------------------------------------------------
; _ViewportCenter - Center on a point
;
; INPUT:
;   &vp = viewport structure
;   A = world X
;   X = world Y
;-----------------------------------------------------------
        MACRO
&lab    _ViewportCenter &vp
&lab    ; Calculate top-left from center
        sec
        sbc &vp+VP_WIDTH
        lsr a                   ; Width/2 subtracted
        pha
        txa
        sec
        sbc &vp+VP_HEIGHT
        lsr a
        tax
        pla
        ; Now A=x, X=y for top-left
        _ViewportSetPosition &vp
        MEND

;-----------------------------------------------------------
; _ViewportWorldToScreen - Convert world to screen coords
;
; INPUT:
;   &vp = viewport structure
;   A = world X
;   X = world Y
;
; OUTPUT:
;   A = screen X
;   X = screen Y
;   C = set if on screen
;-----------------------------------------------------------
        MACRO
&lab    _ViewportWorldToScreen &vp
&lab    sta @vwts_wx
        stx @vwts_wy
        ; Screen X = world X - camera X + screen X
        sec
        sbc &vp+VP_WORLDX
        clc
        adc &vp+VP_SCREENX
        sta @vwts_sx
        ; Screen Y
        txa
        sec
        sbc &vp+VP_WORLDY
        clc
        adc &vp+VP_SCREENY
        sta @vwts_sy
        ; Check visibility
        lda @vwts_sx
        cmp &vp+VP_SCREENX
        bcc @vwts_offscreen
        sec
        sbc &vp+VP_SCREENX
        cmp &vp+VP_WIDTH
        bcs @vwts_offscreen
        lda @vwts_sy
        cmp &vp+VP_SCREENY
        bcc @vwts_offscreen
        sec
        sbc &vp+VP_SCREENY
        cmp &vp+VP_HEIGHT
        bcs @vwts_offscreen
        ; On screen
        ldx @vwts_sy
        lda @vwts_sx
        sec
        bra @vwts_done
@vwts_offscreen
        ldx @vwts_sy
        lda @vwts_sx
        clc
@vwts_done
        bra @vwts_exit
@vwts_wx ds 2
@vwts_wy ds 2
@vwts_sx ds 2
@vwts_sy ds 2
@vwts_exit
        MEND

;-----------------------------------------------------------
; _ViewportScreenToWorld - Convert screen to world coords
;
; INPUT:
;   &vp = viewport structure
;   A = screen X
;   X = screen Y
;
; OUTPUT:
;   A = world X
;   X = world Y
;-----------------------------------------------------------
        MACRO
&lab    _ViewportScreenToWorld &vp
&lab    ; World X = screen X - viewport screen X + camera X
        sec
        sbc &vp+VP_SCREENX
        clc
        adc &vp+VP_WORLDX
        sta @vstw_wx
        ; World Y
        txa
        sec
        sbc &vp+VP_SCREENY
        clc
        adc &vp+VP_WORLDY
        tax
        lda @vstw_wx
        bra @vstw_exit
@vstw_wx ds 2
@vstw_exit
        MEND

;-----------------------------------------------------------
; _ViewportIsVisible - Check if rect is visible
;
; INPUT:
;   &vp = viewport structure
;   Stack: x, y, width, height (words)
;
; OUTPUT:
;   C = set if visible
;-----------------------------------------------------------
        MACRO
&lab    _ViewportIsVisible &vp
&lab    ply                     ; Return
        pla
        sta @viv_h
        pla
        sta @viv_w
        pla
        sta @viv_y
        pla
        sta @viv_x
        phy
        ; Convert to screen
        ldx @viv_y
        lda @viv_x
        _ViewportWorldToScreen &vp
        sta @viv_sx
        stx @viv_sy
        ; Check overlap with viewport
        ; Right edge < viewport left?
        lda @viv_sx
        clc
        adc @viv_w
        cmp &vp+VP_SCREENX
        bcc @viv_no
        ; Left edge >= viewport right?
        lda &vp+VP_SCREENX
        clc
        adc &vp+VP_WIDTH
        cmp @viv_sx
        bcc @viv_no
        beq @viv_no
        ; Bottom < viewport top?
        lda @viv_sy
        clc
        adc @viv_h
        cmp &vp+VP_SCREENY
        bcc @viv_no
        ; Top >= viewport bottom?
        lda &vp+VP_SCREENY
        clc
        adc &vp+VP_HEIGHT
        cmp @viv_sy
        bcc @viv_no
        beq @viv_no
        ; Visible
        sec
        bra @viv_done
@viv_no clc
@viv_done
        bra @viv_exit
@viv_x  ds 2
@viv_y  ds 2
@viv_w  ds 2
@viv_h  ds 2
@viv_sx ds 2
@viv_sy ds 2
@viv_exit
        MEND

;-----------------------------------------------------------
; _ViewportMove - Move camera by delta
;
; INPUT:
;   &vp = viewport structure
;   A = delta X
;   X = delta Y
;-----------------------------------------------------------
        MACRO
&lab    _ViewportMove &vp
&lab    sta @vm_dx
        stx @vm_dy
        lda &vp+VP_WORLDX
        clc
        adc @vm_dx
        sta @vm_x
        lda &vp+VP_WORLDY
        clc
        adc @vm_dy
        tax
        lda @vm_x
        _ViewportSetPosition &vp
        bra @vm_exit
@vm_dx  ds 2
@vm_dy  ds 2
@vm_x   ds 2
@vm_exit
        MEND

;-----------------------------------------------------------
; _ViewportGetPosition - Get camera position
;
; INPUT:
;   &vp = viewport structure
;
; OUTPUT:
;   A = world X
;   X = world Y
;-----------------------------------------------------------
        MACRO
&lab    _ViewportGetPosition &vp
&lab    ldx &vp+VP_WORLDY
        lda &vp+VP_WORLDX
        MEND

;-----------------------------------------------------------
; _ViewportSetZoom - Set zoom level
;
; INPUT:
;   &vp = viewport structure
;   A = zoom (8.8 fixed, $0100=1x, $0200=2x)
;-----------------------------------------------------------
        MACRO
&lab    _ViewportSetZoom &vp
&lab    sta &vp+VP_ZOOM
        MEND

;-----------------------------------------------------------
; _ViewportSetClamp - Enable/disable clamping
;
; INPUT:
;   &vp = viewport structure
;   A = 1=clamp, 0=no clamp
;-----------------------------------------------------------
        MACRO
&lab    _ViewportSetClamp &vp
&lab    cmp #0
        beq @vsc_off
        lda &vp+VP_FLAGS
        ora #VPF_CLAMP
        bra @vsc_store
@vsc_off
        lda &vp+VP_FLAGS
        and #$FFFF-VPF_CLAMP
@vsc_store
        sta &vp+VP_FLAGS
        MEND

;-----------------------------------------------------------
; _ViewportGetRect - Get viewport screen rectangle
;
; INPUT:
;   &vp = viewport structure
;
; OUTPUT:
;   A = X
;   X = Y
;   Y = width (use separate call for height)
;-----------------------------------------------------------
        MACRO
&lab    _ViewportGetRect &vp
&lab    ldy &vp+VP_WIDTH
        ldx &vp+VP_SCREENY
        lda &vp+VP_SCREENX
        MEND




