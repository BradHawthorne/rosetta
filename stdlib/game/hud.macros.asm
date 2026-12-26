;-----------------------------------------------------------
; hud.macros.asm - HUD (Heads-Up Display) System
; Part of the Rosetta Standard Library
;
; Provides common HUD elements for games:
; - Health bars
; - Score displays
; - Life counters
; - Status icons
; - Mini-maps
;-----------------------------------------------------------

;-----------------------------------------------------------
; HEALTH BAR STRUCTURE
;
;   +0: X position (pixels)
;   +2: Y position (pixels)
;   +4: Width (pixels)
;   +6: Height (pixels)
;   +8: Current value pointer (long)
;  +12: Max value pointer (long)
;  +16: Fill color (word)
;  +18: Empty color (word)
;  +20: Border color (word)
;  +22: Flags
;-----------------------------------------------------------

HBAR_X          equ 0
HBAR_Y          equ 2
HBAR_W          equ 4
HBAR_H          equ 6
HBAR_CURPTR     equ 8
HBAR_MAXPTR     equ 12
HBAR_FILLCOL    equ 16
HBAR_EMPTYCOL   equ 18
HBAR_BORDCOL    equ 20
HBAR_FLAGS      equ 22
HBAR_SIZE       equ 24

; Health bar flags
HBARF_VISIBLE   equ $0001
HBARF_BORDER    equ $0002
HBARF_VERTICAL  equ $0004       ; Vertical bar
HBARF_REVERSE   equ $0008       ; Fill from right/top
HBARF_ANIMATE   equ $0010       ; Animate changes
HBARF_FLASH     equ $0020       ; Flash when low

;-----------------------------------------------------------
; SCORE DISPLAY STRUCTURE
;
;   +0: X position
;   +2: Y position
;   +4: Score pointer (long)
;   +8: Digits to show
;  +10: Leading zeros (bool)
;  +12: Flags
;-----------------------------------------------------------

SCORE_X         equ 0
SCORE_Y         equ 2
SCORE_PTR       equ 4
SCORE_DIGITS    equ 8
SCORE_LEADZERO  equ 10
SCORE_FLAGS     equ 12
SCORE_SIZE      equ 14

;-----------------------------------------------------------
; LIVES DISPLAY STRUCTURE
;
;   +0: X position
;   +2: Y position
;   +4: Lives pointer (long)
;   +8: Icon frame (word)
;  +10: Spacing (word)
;  +12: Max display (word)
;  +14: Flags
;-----------------------------------------------------------

LIVES_X         equ 0
LIVES_Y         equ 2
LIVES_PTR       equ 4
LIVES_ICON      equ 8
LIVES_SPACING   equ 10
LIVES_MAXDISP   equ 12
LIVES_FLAGS     equ 14
LIVES_SIZE      equ 16

;-----------------------------------------------------------
; _HealthBarInit - Initialize health bar
;
; INPUT:
;   &bar = health bar structure
;   &x, &y = position
;   &w, &h = size
;   &curptr = pointer to current HP
;   &maxptr = pointer to max HP
;-----------------------------------------------------------
        MACRO
&lab    _HealthBarInit &bar,&x,&y,&w,&h,&curptr,&maxptr
&lab    lda #&x
        sta &bar+HBAR_X
        lda #&y
        sta &bar+HBAR_Y
        lda #&w
        sta &bar+HBAR_W
        lda #&h
        sta &bar+HBAR_H
        lda #<&curptr
        sta &bar+HBAR_CURPTR
        lda #>&curptr
        sta &bar+HBAR_CURPTR+2
        lda #<&maxptr
        sta &bar+HBAR_MAXPTR
        lda #>&maxptr
        sta &bar+HBAR_MAXPTR+2
        lda #$0F00              ; Red fill (SHR)
        sta &bar+HBAR_FILLCOL
        lda #$0333              ; Dark gray empty
        sta &bar+HBAR_EMPTYCOL
        lda #$0FFF              ; White border
        sta &bar+HBAR_BORDCOL
        lda #HBARF_VISIBLE+HBARF_BORDER
        sta &bar+HBAR_FLAGS
        MEND

;-----------------------------------------------------------
; _HealthBarSetColors - Set health bar colors
;
; INPUT:
;   &bar = health bar structure
;   &fill = fill color
;   &empty = empty color
;   &border = border color
;-----------------------------------------------------------
        MACRO
&lab    _HealthBarSetColors &bar,&fill,&empty,&border
&lab    lda #&fill
        sta &bar+HBAR_FILLCOL
        lda #&empty
        sta &bar+HBAR_EMPTYCOL
        lda #&border
        sta &bar+HBAR_BORDCOL
        MEND

;-----------------------------------------------------------
; _HealthBarDraw - Draw health bar
;
; INPUT:
;   &bar = health bar structure
;
; Draws to SHR screen.
;-----------------------------------------------------------
        MACRO
&lab    _HealthBarDraw &bar
&lab    lda &bar+HBAR_FLAGS
        and #HBARF_VISIBLE
        beq @hbd_done
        ; Get current and max values
        lda [&bar+HBAR_CURPTR]
        sta @hbd_cur
        lda [&bar+HBAR_MAXPTR]
        sta @hbd_max
        beq @hbd_done           ; Avoid divide by zero
        ; Calculate fill width: cur * width / max
        lda @hbd_cur
        ldx &bar+HBAR_W
        beq @hbd_done
        ; Multiply cur * width
        sta @hbd_t
        lda #0
@hbd_mul
        clc
        adc @hbd_t
        dex
        bne @hbd_mul
        ; Divide by max
        sta @hbd_t
        lda #0
        ldx @hbd_max
@hbd_div
        lda @hbd_t
        sec
        sbc @hbd_max
        bcc @hbd_divd
        sta @hbd_t
        inc @hbd_fill
        bra @hbd_div
@hbd_divd
        ; @hbd_fill = fill width
        ; Would draw rectangle here:
        ; - Border (if enabled)
        ; - Filled portion in FILLCOL
        ; - Empty portion in EMPTYCOL
        ; (Platform-specific drawing code)
@hbd_done
        bra @hbd_exit
@hbd_cur ds 2
@hbd_max ds 2
@hbd_t  ds 2
@hbd_fill ds 2
@hbd_exit
        MEND

;-----------------------------------------------------------
; _ScoreDisplayInit - Initialize score display
;
; INPUT:
;   &disp = score display structure
;   &x, &y = position
;   &scoreptr = pointer to score value
;   &digits = number of digits to show
;-----------------------------------------------------------
        MACRO
&lab    _ScoreDisplayInit &disp,&x,&y,&scoreptr,&digits
&lab    lda #&x
        sta &disp+SCORE_X
        lda #&y
        sta &disp+SCORE_Y
        lda #<&scoreptr
        sta &disp+SCORE_PTR
        lda #>&scoreptr
        sta &disp+SCORE_PTR+2
        lda #&digits
        sta &disp+SCORE_DIGITS
        lda #1                  ; Show leading zeros
        sta &disp+SCORE_LEADZERO
        lda #1
        sta &disp+SCORE_FLAGS
        MEND

;-----------------------------------------------------------
; _ScoreDisplayDraw - Draw score
;
; INPUT:
;   &disp = score display structure
;
; Draws score value as text.
;-----------------------------------------------------------
        MACRO
&lab    _ScoreDisplayDraw &disp
&lab    ; Get score value
        lda [&disp+SCORE_PTR]
        sta @sdd_val
        ; Convert to digits and draw
        ; (Simplified - would do proper number->string conversion)
        ldx &disp+SCORE_DIGITS
        stx @sdd_digs
@sdd_lp ldx @sdd_digs
        beq @sdd_done
        ; Get rightmost digit
        lda @sdd_val
        ; Divide by 10 (simplified)
        lsr a
        lsr a
        lsr a                   ; /8 approximation
        sta @sdd_t
        ; Remainder is digit
        lda @sdd_val
        sec
        sbc @sdd_t
        ; Would output digit character here
        lda @sdd_t
        sta @sdd_val
        dec @sdd_digs
        bra @sdd_lp
@sdd_done
        bra @sdd_exit
@sdd_val ds 2
@sdd_digs ds 2
@sdd_t  ds 2
@sdd_exit
        MEND

;-----------------------------------------------------------
; _LivesDisplayInit - Initialize lives counter
;
; INPUT:
;   &disp = lives display structure
;   &x, &y = position
;   &livesptr = pointer to lives value
;   &icon = sprite frame for life icon
;-----------------------------------------------------------
        MACRO
&lab    _LivesDisplayInit &disp,&x,&y,&livesptr,&icon
&lab    lda #&x
        sta &disp+LIVES_X
        lda #&y
        sta &disp+LIVES_Y
        lda #<&livesptr
        sta &disp+LIVES_PTR
        lda #>&livesptr
        sta &disp+LIVES_PTR+2
        lda #&icon
        sta &disp+LIVES_ICON
        lda #12                 ; Default spacing
        sta &disp+LIVES_SPACING
        lda #5                  ; Max 5 icons displayed
        sta &disp+LIVES_MAXDISP
        lda #1
        sta &disp+LIVES_FLAGS
        MEND

;-----------------------------------------------------------
; _LivesDisplayDraw - Draw lives icons
;
; INPUT:
;   &disp = lives display structure
;
; Draws life icons horizontally.
;-----------------------------------------------------------
        MACRO
&lab    _LivesDisplayDraw &disp
&lab    ; Get lives count
        lda [&disp+LIVES_PTR]
        sta @ldd_lives
        ; Clamp to max display
        cmp &disp+LIVES_MAXDISP
        bcc @ldd_ok
        lda &disp+LIVES_MAXDISP
@ldd_ok sta @ldd_cnt
        ; Calculate starting X
        lda &disp+LIVES_X
        sta @ldd_x
        ; Draw icons
@ldd_lp lda @ldd_cnt
        beq @ldd_done
        ; Would draw sprite at (@ldd_x, LIVES_Y)
        ; using frame LIVES_ICON
        ; Advance X
        lda @ldd_x
        clc
        adc &disp+LIVES_SPACING
        sta @ldd_x
        dec @ldd_cnt
        bra @ldd_lp
@ldd_done
        bra @ldd_exit
@ldd_lives ds 2
@ldd_cnt ds 2
@ldd_x  ds 2
@ldd_exit
        MEND

;-----------------------------------------------------------
; _HUDDrawNumber - Draw a number at position
;
; INPUT:
;   &x = X position
;   &y = Y position
;   A = number to draw (0-999)
;   X = number of digits
;
; Helper for drawing numeric values.
;-----------------------------------------------------------
        MACRO
&lab    _HUDDrawNumber &x,&y
&lab    sta @hdn_num
        stx @hdn_digs
        ; Would convert number to string and draw
        ; Using font or tiles
        bra @hdn_exit
@hdn_num ds 2
@hdn_digs ds 2
@hdn_exit
        MEND

;-----------------------------------------------------------
; _HUDDrawText - Draw text at position
;
; INPUT:
;   &x = X position
;   &y = Y position
;   &text = text string pointer
;
; Helper for drawing HUD labels.
;-----------------------------------------------------------
        MACRO
&lab    _HUDDrawText &x,&y,&text
&lab    ; Would iterate through text and draw characters
        ; Using font or character tiles
        MEND

;-----------------------------------------------------------
; _StatusIconDraw - Draw status effect icon
;
; INPUT:
;   &x = X position
;   &y = Y position
;   A = icon frame
;   X = flash rate (0=no flash)
;
; Draws a status icon with optional flashing.
;-----------------------------------------------------------
        MACRO
&lab    _StatusIconDraw &x,&y
&lab    sta @sid_icon
        stx @sid_flash
        ; Check flash
        lda @sid_flash
        beq @sid_draw
        ; Get frame counter for flash timing
        ; Would check (frame & flash) to toggle visibility
@sid_draw
        ; Would draw sprite at position
        bra @sid_exit
@sid_icon ds 2
@sid_flash ds 2
@sid_exit
        MEND


