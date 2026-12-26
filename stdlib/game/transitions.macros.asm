;-----------------------------------------------------------
; transitions.macros.asm - Screen Transition Effects
; Part of the Rosetta Standard Library
;
; Provides screen transition effects for games and apps:
; - Fade to/from black
; - Wipe effects (left, right, up, down)
; - Dissolve/checkerboard
; - Palette manipulation
;-----------------------------------------------------------

;-----------------------------------------------------------
; TRANSITION STRUCTURE
;
;   +0: Type (word)
;   +2: State (word) - current progress 0-255
;   +4: Speed (word) - steps per frame
;   +6: Direction (word) - in=0, out=1
;   +8: Flags (word)
;  +10: Saved palette (32 bytes for palette 0)
;-----------------------------------------------------------

TR_TYPE         equ 0
TR_STATE        equ 2
TR_SPEED        equ 4
TR_DIR          equ 6
TR_FLAGS        equ 8
TR_PALETTE      equ 10
TR_SIZE         equ 42          ; 10 + 32

; Transition types
TR_NONE         equ 0
TR_FADE         equ 1           ; Fade to/from black
TR_FADEWHITE    equ 2           ; Fade to/from white
TR_WIPELEFT     equ 3           ; Wipe from right to left
TR_WIPERIGHT    equ 4           ; Wipe from left to right
TR_WIPEUP       equ 5           ; Wipe from bottom to top
TR_WIPEDOWN     equ 6           ; Wipe from top to bottom
TR_DISSOLVE     equ 7           ; Random dissolve

; Flags
TRF_ACTIVE      equ $0001
TRF_COMPLETE    equ $0002
TRF_PALETTESAVED equ $0004

;-----------------------------------------------------------
; _TransitionInit - Initialize transition system
;
; INPUT:
;   &tr = transition structure
;-----------------------------------------------------------
        MACRO
&lab    _TransitionInit &tr
&lab    stz &tr+TR_TYPE
        stz &tr+TR_STATE
        lda #8
        sta &tr+TR_SPEED
        stz &tr+TR_DIR
        stz &tr+TR_FLAGS
        MEND

;-----------------------------------------------------------
; _TransitionStart - Start a transition effect
;
; INPUT:
;   &tr = transition structure
;   &type = transition type (TR_*)
;   &dir = direction (0=in/appear, 1=out/disappear)
;   &speed = speed (1-32, higher=faster)
;-----------------------------------------------------------
        MACRO
&lab    _TransitionStart &tr,&type,&dir,&speed
&lab    lda #&type
        sta &tr+TR_TYPE
        lda #&dir
        sta &tr+TR_DIR
        beq @ts_in
        ; Out transition starts at 0
        stz &tr+TR_STATE
        bra @ts_cont
@ts_in  ; In transition starts at 255
        lda #255
        sta &tr+TR_STATE
@ts_cont
        lda #&speed
        sta &tr+TR_SPEED
        lda #TRF_ACTIVE
        sta &tr+TR_FLAGS
        ; Save current palette for fade
        lda #&type
        cmp #TR_FADE
        beq @ts_savepal
        cmp #TR_FADEWHITE
        bne @ts_done
@ts_savepal
        jsr @ts_dopal
@ts_done
        bra @ts_exit
@ts_dopal
        ; Save palette 0 (16 colors, 2 bytes each = 32 bytes)
        ldx #0
@ts_plp lda >$E19E00,x
        sta &tr+TR_PALETTE,x
        inx
        inx
        cpx #32
        bcc @ts_plp
        lda &tr+TR_FLAGS
        ora #TRF_PALETTESAVED
        sta &tr+TR_FLAGS
        rts
@ts_exit
        MEND

;-----------------------------------------------------------
; _TransitionUpdate - Update transition (call once per frame)
;
; INPUT:
;   &tr = transition structure
;
; OUTPUT:
;   C = set if transition complete
;-----------------------------------------------------------
        MACRO
&lab    _TransitionUpdate &tr
&lab    ; Check if active
        lda &tr+TR_FLAGS
        and #TRF_ACTIVE
        beq @tu_notactive
        ; Clear complete flag
        lda &tr+TR_FLAGS
        and #$FFFF-TRF_COMPLETE
        sta &tr+TR_FLAGS
        ; Update state based on direction
        lda &tr+TR_DIR
        bne @tu_out
        ; In transition: decrease state toward 0
        lda &tr+TR_STATE
        sec
        sbc &tr+TR_SPEED
        bcs @tu_inok
        lda #0                  ; Clamp to 0
@tu_inok
        sta &tr+TR_STATE
        bne @tu_apply
        bra @tu_complete
@tu_out
        ; Out transition: increase state toward 255
        lda &tr+TR_STATE
        clc
        adc &tr+TR_SPEED
        cmp #256
        bcc @tu_outok
        lda #255                ; Clamp to 255
@tu_outok
        sta &tr+TR_STATE
        cmp #255
        bne @tu_apply
@tu_complete
        ; Transition complete
        lda &tr+TR_FLAGS
        and #$FFFF-TRF_ACTIVE
        ora #TRF_COMPLETE
        sta &tr+TR_FLAGS
        sec
        bra @tu_done
@tu_apply
        ; Apply transition based on type
        lda &tr+TR_TYPE
        cmp #TR_FADE
        beq @tu_fade
        cmp #TR_FADEWHITE
        beq @tu_fadew
        cmp #TR_WIPELEFT
        beq @tu_wleft
        cmp #TR_WIPERIGHT
        beq @tu_wright
        cmp #TR_WIPEUP
        beq @tu_wup
        cmp #TR_WIPEDOWN
        beq @tu_wdown
        cmp #TR_DISSOLVE
        beq @tu_dissolve
        bra @tu_noapply
@tu_fade
        jsr @tu_dofade
        bra @tu_noapply
@tu_fadew
        jsr @tu_dofadew
        bra @tu_noapply
@tu_wleft
        jsr @tu_dowleft
        bra @tu_noapply
@tu_wright
        jsr @tu_dowright
        bra @tu_noapply
@tu_wup
        jsr @tu_dowup
        bra @tu_noapply
@tu_wdown
        jsr @tu_dowdown
        bra @tu_noapply
@tu_dissolve
        jsr @tu_dodissolve
@tu_noapply
        clc                     ; Not complete
@tu_done
        bra @tu_exit
@tu_notactive
        clc
        bra @tu_exit
        ; Fade to black implementation
@tu_dofade
        ; Scale each palette color by (255-state)/256
        lda &tr+TR_FLAGS
        and #TRF_PALETTESAVED
        beq @tuf_ret
        lda #255
        sec
        sbc &tr+TR_STATE        ; scale = 255-state
        sta @tuf_scale
        ldx #0
@tuf_lp ; Get saved color
        lda &tr+TR_PALETTE,x
        ; Scale each component (R, G, B are 4 bits each)
        ; Format: $0RGB
        ; Scale red (bits 8-11)
        pha
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @tuf_scl
        asl a
        asl a
        asl a
        asl a
        sta @tuf_new
        ; Scale green (bits 4-7)
        pla
        pha
        and #$F0
        lsr a
        lsr a
        lsr a
        lsr a
        jsr @tuf_scl
        asl a
        asl a
        asl a
        asl a
        ora @tuf_new
        sta @tuf_new
        ; Scale blue (bits 0-3)
        pla
        and #$0F
        jsr @tuf_scl
        ora @tuf_new
        sta >$E19E00,x
        inx
        inx
        cpx #32
        bcc @tuf_lp
@tuf_ret
        rts
@tuf_scl
        ; Scale value in A by @tuf_scale/256
        sta @tuf_val
        lda #0
        sta @tuf_acc
        ldy @tuf_scale
@tuf_sclp
        cpy #0
        beq @tuf_scdn
        lda @tuf_acc
        clc
        adc @tuf_val
        sta @tuf_acc
        dey
        bra @tuf_sclp
@tuf_scdn
        lda @tuf_acc+1          ; /256
        and #$0F
        rts
@tuf_scale ds 2
@tuf_new ds 2
@tuf_val ds 2
@tuf_acc ds 4
        ; Fade to white
@tu_dofadew
        ; Similar to fade but interpolate toward white ($0FFF)
        lda &tr+TR_FLAGS
        and #TRF_PALETTESAVED
        beq @tufw_ret
        ldx #0
@tufw_lp
        lda &tr+TR_PALETTE,x
        ; Interpolate each component toward $F
        pha
        ; Red
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @tufw_int
        asl a
        asl a
        asl a
        asl a
        sta @tufw_new
        ; Green
        pla
        pha
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        jsr @tufw_int
        ora @tufw_new
        sta @tufw_new
        ; Blue
        pla
        and #$0F
        jsr @tufw_int
        asl a
        asl a
        asl a
        asl a
        ora @tufw_new
        sta >$E19E00,x
        inx
        inx
        cpx #32
        bcc @tufw_lp
@tufw_ret
        rts
@tufw_int
        ; Interpolate A toward 15 by state/256
        sta @tufw_v
        lda #$0F
        sec
        sbc @tufw_v             ; delta = 15 - v
        sta @tufw_d
        ; result = v + delta * state / 256
        lda #0
        sta @tufw_acc
        ldy &tr+TR_STATE
@tufw_ilp
        cpy #0
        beq @tufw_idn
        lda @tufw_acc
        clc
        adc @tufw_d
        sta @tufw_acc
        dey
        bra @tufw_ilp
@tufw_idn
        lda @tufw_acc+1
        clc
        adc @tufw_v
        and #$0F
        rts
@tufw_new ds 2
@tufw_v ds 2
@tufw_d ds 2
@tufw_acc ds 4
        ; Wipe left
@tu_dowleft
        ; Fill from right based on state
        ; columns = state * 40 / 256 (40 columns in 320 mode)
        lda &tr+TR_STATE
        lsr a                   ; /2
        lsr a                   ; /4
        lsr a                   ; /8 ~ 32 columns range
        sta @tuw_cols
        ; Fill columns from right with black
        ldx #0                  ; Line
@tuw_llp
        lda #40
        sec
        sbc @tuw_cols
        tay                     ; Starting column
        lda #0
@tuw_clp
        cpy #40
        bcs @tuw_lnext
        sta >$E12000,x
        inx
        iny
        bra @tuw_clp
@tuw_lnext
        ; Next line (skip to next 160 bytes)
        txa
        clc
        adc #120                ; 160 - 40 already done
        tax
        cpx #32000              ; 200*160
        bcc @tuw_llp
        rts
@tuw_cols ds 2
        ; Wipe right
@tu_dowright
        lda &tr+TR_STATE
        lsr a
        lsr a
        lsr a
        sta @tuwr_cols
        ldx #0
@tuwr_llp
        ldy #0
        lda #0
@tuwr_clp
        cpy @tuwr_cols
        bcs @tuwr_lnxt
        sta >$E12000,x
        inx
        iny
        bra @tuwr_clp
@tuwr_lnxt
        txa
        clc
        adc #40
        sec
        sbc @tuwr_cols
        clc
        adc #120
        tax
        cpx #32000
        bcc @tuwr_llp
        rts
@tuwr_cols ds 2
        ; Wipe up
@tu_dowup
        ; rows = state * 200 / 256
        lda &tr+TR_STATE
        lsr a                   ; Approximate
        sta @tuwu_rows
        ; Fill from bottom
        lda #200
        sec
        sbc @tuwu_rows
        ; Calculate starting line address
        asl a
        asl a
        asl a
        asl a
        asl a                   ; *32
        sta @tuwu_t
        asl a
        asl a                   ; *128
        clc
        adc @tuwu_t             ; *160
        tax
        lda #0
@tuwu_fill
        cpx #32000
        bcs @tuwu_ret
        sta >$E12000,x
        inx
        bra @tuwu_fill
@tuwu_ret
        rts
@tuwu_rows ds 2
@tuwu_t ds 2
        ; Wipe down
@tu_dowdown
        lda &tr+TR_STATE
        lsr a
        sta @tuwd_rows
        ; Fill from top
        ldx #0
        lda #0
@tuwd_fill
        ; Check if past rows
        phx
        txa
        ; Divide by 160 to get row
        sta @tuwd_t
        ldy #0
@tuwd_div
        lda @tuwd_t
        cmp #160
        bcc @tuwd_divdn
        sec
        sbc #160
        sta @tuwd_t
        iny
        bra @tuwd_div
@tuwd_divdn
        ; Y = current row
        cpy @tuwd_rows
        plx
        bcs @tuwd_ret
        lda #0
        sta >$E12000,x
        inx
        bra @tuwd_fill
@tuwd_ret
        rts
@tuwd_rows ds 2
@tuwd_t ds 2
        ; Dissolve
@tu_dodissolve
        ; Random pixels based on state
        lda &tr+TR_STATE
        lsr a
        lsr a                   ; pixels = state / 4
        sta @tuds_cnt
        beq @tuds_ret
@tuds_lp
        ; Random position
        _Rand16XOR
        and #$7FFF              ; 0-32767
        cmp #32000
        bcs @tuds_lp            ; Retry if out of range
        tax
        lda #0
        sta >$E12000,x
        dec @tuds_cnt
        bne @tuds_lp
@tuds_ret
        rts
@tuds_cnt ds 2
@tu_exit
        MEND

;-----------------------------------------------------------
; _TransitionIsActive - Check if transition running
;
; INPUT:
;   &tr = transition structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _TransitionIsActive &tr
&lab    lda &tr+TR_FLAGS
        and #TRF_ACTIVE
        MEND

;-----------------------------------------------------------
; _TransitionIsComplete - Check if transition just finished
;
; INPUT:
;   &tr = transition structure
;
; OUTPUT:
;   Z = clear if just completed
;-----------------------------------------------------------
        MACRO
&lab    _TransitionIsComplete &tr
&lab    lda &tr+TR_FLAGS
        and #TRF_COMPLETE
        MEND

;-----------------------------------------------------------
; _TransitionRestorePalette - Restore saved palette
;
; INPUT:
;   &tr = transition structure
;-----------------------------------------------------------
        MACRO
&lab    _TransitionRestorePalette &tr
&lab    lda &tr+TR_FLAGS
        and #TRF_PALETTESAVED
        beq @trp_done
        ldx #0
@trp_lp lda &tr+TR_PALETTE,x
        sta >$E19E00,x
        inx
        inx
        cpx #32
        bcc @trp_lp
@trp_done
        MEND


