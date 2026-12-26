;-----------------------------------------------------------
; buffer.macros.asm - Screen Buffer Management
; Part of the Rosetta Standard Library
;
; Provides double-buffering for smooth graphics:
; - Front/back buffer swapping
; - VBL synchronization
; - Buffer clearing
;-----------------------------------------------------------

;-----------------------------------------------------------
; SUPER HI-RES BUFFER LAYOUT
;
; Bank $E1:
;   $2000-$9CFF: SHR screen (200 lines * 160 bytes = 32000)
;   $9D00-$9DFF: SCBs (200 bytes)
;   $9E00-$9FFF: Palettes (16 * 32 bytes = 512)
;
; For double-buffering, we use shadow RAM at bank $01:
;   $2000-$9CFF: Back buffer
;-----------------------------------------------------------

SHR_SCREEN      equ $E12000     ; Front buffer (displayed)
SHR_BACK        equ $012000     ; Back buffer (shadow RAM)
SHR_LINESIZE    equ 160         ; Bytes per line
SHR_LINES       equ 200         ; Number of lines
SHR_BUFSIZE     equ 32000       ; Total buffer size

;-----------------------------------------------------------
; BUFFER MANAGER STATE
;
;   +0: Current display buffer (0 or 1)
;   +2: Buffer 0 address (long)
;   +6: Buffer 1 address (long)
;  +10: Flags
;-----------------------------------------------------------

BUF_CURRENT     equ 0
BUF_ADDR0       equ 2
BUF_ADDR1       equ 6
BUF_FLAGS       equ 10
BUF_SIZE        equ 12

BUFF_VSYNC      equ $0001       ; Wait for VBL on swap
BUFF_DIRTY      equ $0002       ; Back buffer was modified

;-----------------------------------------------------------
; _BufferInit - Initialize double-buffer system
;
; INPUT:
;   &mgr = buffer manager structure
;
; Sets up standard SHR double-buffering.
;-----------------------------------------------------------
        MACRO
&lab    _BufferInit &mgr
&lab    stz &mgr+BUF_CURRENT
        lda #<SHR_SCREEN
        sta &mgr+BUF_ADDR0
        lda #>SHR_SCREEN
        sta &mgr+BUF_ADDR0+2
        lda #<SHR_BACK
        sta &mgr+BUF_ADDR1
        lda #>SHR_BACK
        sta &mgr+BUF_ADDR1+2
        lda #BUFF_VSYNC
        sta &mgr+BUF_FLAGS
        MEND

;-----------------------------------------------------------
; _BufferSwap - Swap front and back buffers
;
; INPUT:
;   &mgr = buffer manager
;
; Swaps display to back buffer and starts drawing to old front.
;-----------------------------------------------------------
        MACRO
&lab    _BufferSwap &mgr
&lab    ; Wait for VBL if enabled
        lda &mgr+BUF_FLAGS
        and #BUFF_VSYNC
        beq @bs_swap
        ; Wait for VBL
@bs_vbl lda $C019
        bpl @bs_vbl
@bs_vb2 lda $C019
        bmi @bs_vb2
@bs_swap
        ; Toggle current buffer
        lda &mgr+BUF_CURRENT
        eor #1
        sta &mgr+BUF_CURRENT
        ; On IIgs, we'd change the displayed bank here
        ; For shadow RAM approach, we copy instead
        ; (See _BufferCopyToFront for actual display)
        MEND

;-----------------------------------------------------------
; _BufferCopyToFront - Copy back buffer to front (display)
;
; INPUT:
;   &mgr = buffer manager
;
; Full buffer copy - use sparingly (slow).
;-----------------------------------------------------------
        MACRO
&lab    _BufferCopyToFront &mgr
&lab    ; Copy from back buffer to display
        ldx #0
@bcf_lp ldal SHR_BACK,x
        stal SHR_SCREEN,x
        inx
        inx
        cpx #SHR_BUFSIZE
        bcc @bcf_lp
        MEND

;-----------------------------------------------------------
; _BufferGetDraw - Get drawing buffer address
;
; INPUT:
;   &mgr = buffer manager
;
; OUTPUT:
;   A = low word of draw buffer address
;   X = high word (bank)
;-----------------------------------------------------------
        MACRO
&lab    _BufferGetDraw &mgr
&lab    ; Return the non-displayed buffer
        lda &mgr+BUF_CURRENT
        beq @bgd_1
        ; Current is 1, draw to 0
        lda &mgr+BUF_ADDR0
        ldx &mgr+BUF_ADDR0+2
        bra @bgd_done
@bgd_1  ; Current is 0, draw to 1
        lda &mgr+BUF_ADDR1
        ldx &mgr+BUF_ADDR1+2
@bgd_done
        MEND

;-----------------------------------------------------------
; _BufferGetDisplay - Get display buffer address
;
; INPUT:
;   &mgr = buffer manager
;
; OUTPUT:
;   A = low word
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _BufferGetDisplay &mgr
&lab    lda &mgr+BUF_CURRENT
        bne @bgdisp_1
        ; Current is 0
        lda &mgr+BUF_ADDR0
        ldx &mgr+BUF_ADDR0+2
        bra @bgdisp_d
@bgdisp_1
        lda &mgr+BUF_ADDR1
        ldx &mgr+BUF_ADDR1+2
@bgdisp_d
        MEND

;-----------------------------------------------------------
; _BufferClear - Clear drawing buffer
;
; INPUT:
;   &mgr = buffer manager
;   A = fill color (byte, will be doubled for word writes)
;-----------------------------------------------------------
        MACRO
&lab    _BufferClear &mgr
&lab    ; Double the byte for word writes
        and #$FF
        sta @bc_col
        xba
        ora @bc_col
        sta @bc_col
        ; Get draw buffer
        _BufferGetDraw &mgr
        sta @bc_ptr
        stx @bc_ptr+2
        ; Clear
        ldx #0
        lda @bc_col
@bc_lp  stal [@bc_ptr],x
        inx
        inx
        cpx #SHR_BUFSIZE
        bcc @bc_lp
        bra @bc_exit
@bc_col ds 2
@bc_ptr ds 4
@bc_exit
        MEND

;-----------------------------------------------------------
; _BufferClearRect - Clear rectangular region
;
; INPUT:
;   &mgr = buffer manager
;   &x = left X (pixel)
;   &y = top Y
;   &w = width (pixels)
;   &h = height
;   A = fill color
;-----------------------------------------------------------
        MACRO
&lab    _BufferClearRect &mgr,&x,&y,&w,&h
&lab    and #$FF
        sta @bcr_col
        xba
        ora @bcr_col
        sta @bcr_col
        ; Get draw buffer base
        _BufferGetDraw &mgr
        sta @bcr_base
        stx @bcr_base+2
        ; Calculate starting offset: y * 160 + x/2
        lda #&y
        xba                     ; *256
        clc
        adc #&y
        adc #&y
        adc #&y                 ; *160 roughly (need proper *160)
        ; Proper: y*160 = y*128 + y*32
        lda #&y
        asl a
        asl a
        asl a
        asl a
        asl a                   ; *32
        sta @bcr_t
        asl a
        asl a                   ; *128
        clc
        adc @bcr_t              ; *160
        clc
        adc #&x/2               ; Add X offset (2 pixels per byte)
        clc
        adc @bcr_base
        sta @bcr_ptr
        lda @bcr_base+2
        adc #0
        sta @bcr_ptr+2
        ; Clear rows
        lda #&h
        sta @bcr_rows
@bcr_row
        ldx #0
        lda #&w/2               ; Bytes per row
        sta @bcr_cnt
@bcr_px lda @bcr_col
        stal [@bcr_ptr],x
        inx
        inx
        dec @bcr_cnt
        bne @bcr_px
        ; Next row
        lda @bcr_ptr
        clc
        adc #160
        sta @bcr_ptr
        lda @bcr_ptr+2
        adc #0
        sta @bcr_ptr+2
        dec @bcr_rows
        bne @bcr_row
        bra @bcr_exit
@bcr_col ds 2
@bcr_base ds 4
@bcr_ptr ds 4
@bcr_t  ds 2
@bcr_rows ds 2
@bcr_cnt ds 2
@bcr_exit
        MEND

;-----------------------------------------------------------
; _VBLWaitStart - Wait for VBL to start
;
; Waits until VBL begins (scanline >= 200).
;-----------------------------------------------------------
        MACRO
&lab    _VBLWaitStart
&lab    ; Wait for not in VBL first
@vws_w1 lda $C019
        bmi @vws_w1
        ; Now wait for VBL
@vws_w2 lda $C019
        bpl @vws_w2
        MEND

;-----------------------------------------------------------
; _VBLWaitEnd - Wait for VBL to end
;
; Waits until VBL ends (scanline < 200).
;-----------------------------------------------------------
        MACRO
&lab    _VBLWaitEnd
&lab    ; Wait for VBL first
@vwe_w1 lda $C019
        bpl @vwe_w1
        ; Now wait for active display
@vwe_w2 lda $C019
        bmi @vwe_w2
        MEND

;-----------------------------------------------------------
; _BufferSetVSync - Enable/disable VSync
;
; INPUT:
;   &mgr = buffer manager
;   A = 1 to enable, 0 to disable
;-----------------------------------------------------------
        MACRO
&lab    _BufferSetVSync &mgr
&lab    beq @bsv_off
        lda &mgr+BUF_FLAGS
        ora #BUFF_VSYNC
        sta &mgr+BUF_FLAGS
        bra @bsv_done
@bsv_off
        lda &mgr+BUF_FLAGS
        and #$FFFF-BUFF_VSYNC
        sta &mgr+BUF_FLAGS
@bsv_done
        MEND

;-----------------------------------------------------------
; _BufferCopyLine - Copy single line between buffers
;
; INPUT:
;   &mgr = buffer manager
;   A = line number (0-199)
;
; Copies from draw buffer to display buffer.
;-----------------------------------------------------------
        MACRO
&lab    _BufferCopyLine &mgr
&lab    ; Calculate line offset
        sta @bcl_line
        asl a
        asl a
        asl a
        asl a
        asl a                   ; *32
        sta @bcl_off
        lda @bcl_line
        xba                     ; *256
        clc
        adc @bcl_line
        adc @bcl_line
        adc @bcl_line           ; Roughly *160
        ; Actually do y*160 properly
        lda @bcl_line
        asl a
        asl a
        asl a
        asl a
        asl a                   ; *32
        sta @bcl_off
        asl a
        asl a                   ; *128
        clc
        adc @bcl_off            ; = *160
        sta @bcl_off
        ; Copy 160 bytes
        ldx @bcl_off
        ldy #160
@bcl_lp ldal SHR_BACK,x
        stal SHR_SCREEN,x
        inx
        inx
        dey
        dey
        bne @bcl_lp
        bra @bcl_exit
@bcl_line ds 2
@bcl_off ds 2
@bcl_exit
        MEND


