;-----------------------------------------------------------
; sprites.macros.asm - Sprite and Blitting Macros
; Part of the Rosetta Standard Library
;
; Provides macros for sprite drawing, collision detection,
; and animation on the Apple IIgs Super Hi-Res screen.
;-----------------------------------------------------------

;-----------------------------------------------------------
; SHR MEMORY LAYOUT CONSTANTS
;-----------------------------------------------------------

SHRMEM          equ $E12000     ; SHR pixel data base
SHRSCB          equ $E19D00     ; Scanline Control Bytes
SHRPAL          equ $E19E00     ; Palette data

SHR_WIDTH       equ 160         ; Bytes per line (320 mode)
SHR_HEIGHT      equ 200         ; Scanlines

;-----------------------------------------------------------
; SPRITE STRUCTURE OFFSETS
;
; A sprite structure contains:
;   +0: Width (in bytes, 320 mode: 2 pixels per byte)
;   +2: Height (in lines)
;   +4: X position (screen coordinates)
;   +6: Y position (screen coordinates)
;   +8: Pointer to pixel data (24-bit)
;  +12: Pointer to mask data (24-bit, or 0 for no mask)
;  +16: Animation frame (0-based)
;  +18: Frame count
;  +20: Ticks per frame
;  +22: Current tick counter
;  +24: Flags (bit 0=visible, bit 1=active, bit 2=flipped)
;-----------------------------------------------------------

SPR_WIDTH       equ 0
SPR_HEIGHT      equ 2
SPR_X           equ 4
SPR_Y           equ 6
SPR_DATA        equ 8
SPR_MASK        equ 12
SPR_FRAME       equ 16
SPR_FRAMECOUNT  equ 18
SPR_TICKSFRAME  equ 20
SPR_TICKCNT     equ 22
SPR_FLAGS       equ 24
SPR_SIZE        equ 26          ; Total structure size

; Sprite flags
SPRF_VISIBLE    equ $0001
SPRF_ACTIVE     equ $0002
SPRF_FLIPH      equ $0004       ; Flip horizontal

;-----------------------------------------------------------
; _SpriteInit - Initialize a sprite structure
;
; INPUT:
;   &spr = sprite structure address
;   &w = width in bytes
;   &h = height in lines
;   &data = pointer to pixel data
;   &mask = pointer to mask (or 0)
;-----------------------------------------------------------
        MACRO
&lab    _SpriteInit &spr,&w,&h,&data,&mask
&lab    lda #&w
        sta &spr+SPR_WIDTH
        lda #&h
        sta &spr+SPR_HEIGHT
        stz &spr+SPR_X
        stz &spr+SPR_Y
        lda #<&data
        sta &spr+SPR_DATA
        lda #>&data
        sta &spr+SPR_DATA+2
        lda #<&mask
        sta &spr+SPR_MASK
        lda #>&mask
        sta &spr+SPR_MASK+2
        stz &spr+SPR_FRAME
        lda #1
        sta &spr+SPR_FRAMECOUNT
        sta &spr+SPR_TICKSFRAME
        stz &spr+SPR_TICKCNT
        lda #SPRF_VISIBLE+SPRF_ACTIVE
        sta &spr+SPR_FLAGS
        MEND

;-----------------------------------------------------------
; _SpriteSetPos - Set sprite position
;
; INPUT:
;   &spr = sprite structure address
;   &x = X coordinate
;   &y = Y coordinate
;-----------------------------------------------------------
        MACRO
&lab    _SpriteSetPos &spr,&x,&y
&lab    lda #&x
        sta &spr+SPR_X
        lda #&y
        sta &spr+SPR_Y
        MEND

;-----------------------------------------------------------
; _SpriteMoveBy - Move sprite by delta
;
; INPUT:
;   &spr = sprite structure address
;   &dx = X delta
;   &dy = Y delta
;-----------------------------------------------------------
        MACRO
&lab    _SpriteMoveBy &spr,&dx,&dy
&lab    lda &spr+SPR_X
        clc
        adc #&dx
        sta &spr+SPR_X
        lda &spr+SPR_Y
        clc
        adc #&dy
        sta &spr+SPR_Y
        MEND

;-----------------------------------------------------------
; _SpriteShow - Make sprite visible
;-----------------------------------------------------------
        MACRO
&lab    _SpriteShow &spr
&lab    lda &spr+SPR_FLAGS
        ora #SPRF_VISIBLE
        sta &spr+SPR_FLAGS
        MEND

;-----------------------------------------------------------
; _SpriteHide - Make sprite invisible
;-----------------------------------------------------------
        MACRO
&lab    _SpriteHide &spr
&lab    lda &spr+SPR_FLAGS
        and #$FFFF-SPRF_VISIBLE
        sta &spr+SPR_FLAGS
        MEND

;-----------------------------------------------------------
; _CalcSHRAddr - Calculate SHR screen address
;
; INPUT:
;   A = Y coordinate (0-199)
;   X = X coordinate in bytes (0-159)
;
; OUTPUT:
;   A = 24-bit address (bank in high byte)
;   X = low 16 bits of address
;
; Note: Address = $E12000 + Y*160 + X
;-----------------------------------------------------------
        MACRO
&lab    _CalcSHRAddr
&lab    ; Y * 160 = Y * 128 + Y * 32
        pha
        asl a                   ; *2
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        asl a                   ; *32
        sta @cshr_t1
        asl a                   ; *64
        asl a                   ; *128
        clc
        adc @cshr_t1            ; *160
        sta @cshr_t1
        txa                     ; X offset
        clc
        adc @cshr_t1
        clc
        adc #<SHRMEM
        tax
        pla
        lda #>SHRMEM
        bra @cshr_done
@cshr_t1 ds 2
@cshr_done
        MEND

;-----------------------------------------------------------
; BLITTING MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BlitRect - Copy rectangle to screen (no mask)
;
; INPUT:
;   &src = source data pointer
;   &dstx = destination X (in bytes)
;   &dsty = destination Y
;   &w = width in bytes
;   &h = height in lines
;
; Note: This is a simple unrolled blit for small sprites.
; For larger areas, use the QuickDraw CopyPixels.
;-----------------------------------------------------------
        MACRO
&lab    _BlitRect &src,&dstx,&dsty,&w,&h
&lab    ; Set up source pointer
        lda #<&src
        sta @br_src
        lda #>&src
        sta @br_src+2
        ; Set up destination
        lda #&dsty
        ldx #&dstx
        _CalcSHRAddr
        stx @br_dst
        sta @br_dst+2
        ; Line counter
        lda #&h
        sta @br_lines
@br_lp  ; Copy one line
        ldy #&w-2
@br_cpylp
        lda (@br_src),y
        sta [@br_dst],y
        dey
        dey
        bpl @br_cpylp
        ; Next line
        lda @br_src
        clc
        adc #&w
        sta @br_src
        lda @br_dst
        clc
        adc #SHR_WIDTH
        sta @br_dst
        dec @br_lines
        bne @br_lp
        bra @br_done
@br_src ds 4
@br_dst ds 4
@br_lines ds 2
@br_done
        MEND

;-----------------------------------------------------------
; _BlitMasked - Copy with mask (transparent pixels)
;
; INPUT:
;   &src = source pixel data
;   &mask = source mask (0=transparent, FF=opaque)
;   &dstx = destination X (bytes)
;   &dsty = destination Y
;   &w = width in bytes
;   &h = height in lines
;-----------------------------------------------------------
        MACRO
&lab    _BlitMasked &src,&mask,&dstx,&dsty,&w,&h
&lab    ; Set up pointers
        lda #<&src
        sta @bm_src
        lda #>&src
        sta @bm_src+2
        lda #<&mask
        sta @bm_mask
        lda #>&mask
        sta @bm_mask+2
        lda #&dsty
        ldx #&dstx
        _CalcSHRAddr
        stx @bm_dst
        sta @bm_dst+2
        lda #&h
        sta @bm_lines
@bm_lp  ldy #&w-2
@bm_cpylp
        lda (@bm_mask),y        ; Get mask
        beq @bm_skip            ; Skip if transparent
        cmp #$FFFF
        beq @bm_opaque          ; Full copy if opaque
        ; Partial mask - blend
        sta @bm_mval
        lda [@bm_dst],y         ; Get screen
        and @bm_mval
        eor #$FFFF
        and @bm_mval
        sta @bm_temp
        lda (@bm_src),y
        and @bm_mval
        ora @bm_temp
        sta [@bm_dst],y
        bra @bm_skip
@bm_opaque
        lda (@bm_src),y
        sta [@bm_dst],y
@bm_skip
        dey
        dey
        bpl @bm_cpylp
        ; Next line
        lda @bm_src
        clc
        adc #&w
        sta @bm_src
        lda @bm_mask
        clc
        adc #&w
        sta @bm_mask
        lda @bm_dst
        clc
        adc #SHR_WIDTH
        sta @bm_dst
        dec @bm_lines
        bne @bm_lp
        bra @bm_done
@bm_src ds 4
@bm_mask ds 4
@bm_dst ds 4
@bm_lines ds 2
@bm_mval ds 2
@bm_temp ds 2
@bm_done
        MEND

;-----------------------------------------------------------
; _ClearRect - Fill rectangle with color
;
; INPUT:
;   &x = X position (bytes)
;   &y = Y position
;   &w = width (bytes)
;   &h = height (lines)
;   &color = fill color (byte value, replicated)
;-----------------------------------------------------------
        MACRO
&lab    _ClearRect &x,&y,&w,&h,&color
&lab    lda #&y
        ldx #&x
        _CalcSHRAddr
        stx @cr_dst
        sta @cr_dst+2
        lda #&h
        sta @cr_lines
        lda #&color
        ora #&color<<8          ; Replicate to word
@cr_lp  ldy #&w-2
@cr_fill sta [@cr_dst],y
        dey
        dey
        bpl @cr_fill
        lda @cr_dst
        clc
        adc #SHR_WIDTH
        sta @cr_dst
        dec @cr_lines
        bne @cr_lp
        bra @cr_done
@cr_dst ds 4
@cr_lines ds 2
@cr_done
        MEND

;-----------------------------------------------------------
; COLLISION DETECTION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BoxCollide - Test if two boxes overlap
;
; INPUT:
;   &spr1 = first sprite structure
;   &spr2 = second sprite structure
;
; OUTPUT:
;   Z flag = clear if collision, set if no collision
;   A = non-zero if collision
;-----------------------------------------------------------
        MACRO
&lab    _BoxCollide &spr1,&spr2
&lab    ; Check: s1.x < s2.x + s2.w
        lda &spr1+SPR_X
        cmp &spr2+SPR_X
        bcc @bc_chk2
        ; s1.x >= s2.x, check s1.x < s2.x + s2.w
        sec
        sbc &spr2+SPR_X
        cmp &spr2+SPR_WIDTH
        bcs @bc_no              ; s1.x >= s2.right
@bc_chk2
        ; Check: s2.x < s1.x + s1.w
        lda &spr2+SPR_X
        sec
        sbc &spr1+SPR_X
        bcc @bc_chky
        cmp &spr1+SPR_WIDTH
        bcs @bc_no              ; s2.x >= s1.right
@bc_chky
        ; Check Y axis similarly
        lda &spr1+SPR_Y
        cmp &spr2+SPR_Y
        bcc @bc_chk4
        sec
        sbc &spr2+SPR_Y
        cmp &spr2+SPR_HEIGHT
        bcs @bc_no
@bc_chk4
        lda &spr2+SPR_Y
        sec
        sbc &spr1+SPR_Y
        bcc @bc_yes
        cmp &spr1+SPR_HEIGHT
        bcs @bc_no
@bc_yes lda #1                  ; Collision
        bra @bc_done
@bc_no  lda #0                  ; No collision
@bc_done
        MEND

;-----------------------------------------------------------
; _PointInBox - Test if point is inside sprite bounds
;
; INPUT:
;   &spr = sprite structure
;   &px = point X
;   &py = point Y
;
; OUTPUT:
;   Z flag = clear if inside, set if outside
;   A = non-zero if inside
;-----------------------------------------------------------
        MACRO
&lab    _PointInBox &spr,&px,&py
&lab    lda #&px
        sec
        sbc &spr+SPR_X
        bcc @pib_no             ; px < spr.x
        cmp &spr+SPR_WIDTH
        bcs @pib_no             ; px >= spr.x + w
        lda #&py
        sec
        sbc &spr+SPR_Y
        bcc @pib_no             ; py < spr.y
        cmp &spr+SPR_HEIGHT
        bcs @pib_no             ; py >= spr.y + h
        lda #1                  ; Inside
        bra @pib_done
@pib_no lda #0                  ; Outside
@pib_done
        MEND

;-----------------------------------------------------------
; ANIMATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SpriteAnimate - Advance sprite animation
;
; Call once per frame. Advances frame counter based on
; ticks-per-frame setting.
;
; INPUT:
;   &spr = sprite structure
;
; OUTPUT:
;   C = set if frame changed
;-----------------------------------------------------------
        MACRO
&lab    _SpriteAnimate &spr
&lab    ; Check if active
        lda &spr+SPR_FLAGS
        and #SPRF_ACTIVE
        beq @sa_nochange
        ; Increment tick counter
        inc &spr+SPR_TICKCNT
        lda &spr+SPR_TICKCNT
        cmp &spr+SPR_TICKSFRAME
        bcc @sa_nochange
        ; Reset tick counter, advance frame
        stz &spr+SPR_TICKCNT
        inc &spr+SPR_FRAME
        lda &spr+SPR_FRAME
        cmp &spr+SPR_FRAMECOUNT
        bcc @sa_changed
        ; Wrap to frame 0
        stz &spr+SPR_FRAME
@sa_changed
        sec                     ; Frame changed
        bra @sa_done
@sa_nochange
        clc                     ; No change
@sa_done
        MEND

;-----------------------------------------------------------
; _SpriteSetAnim - Configure animation
;
; INPUT:
;   &spr = sprite structure
;   &frames = number of frames
;   &ticks = ticks per frame (60 ticks = 1 second at VBL rate)
;-----------------------------------------------------------
        MACRO
&lab    _SpriteSetAnim &spr,&frames,&ticks
&lab    lda #&frames
        sta &spr+SPR_FRAMECOUNT
        lda #&ticks
        sta &spr+SPR_TICKSFRAME
        stz &spr+SPR_FRAME
        stz &spr+SPR_TICKCNT
        MEND

;-----------------------------------------------------------
; _SpriteGetFrameData - Get pointer to current frame data
;
; INPUT:
;   &spr = sprite structure
;
; OUTPUT:
;   X:A = pointer to current frame's pixel data
;
; Note: Assumes frames are stored contiguously,
;       each frame = width * height bytes
;-----------------------------------------------------------
        MACRO
&lab    _SpriteGetFrameData &spr
&lab    ; Calculate frame size
        lda &spr+SPR_WIDTH
        ldx &spr+SPR_HEIGHT
        stx @gfd_h
        ; Multiply width * height
        ldx #0
        stx @gfd_size
@gfd_mul
        clc
        adc @gfd_size
        sta @gfd_size
        dec @gfd_h
        bne @gfd_mul
        ; Multiply by frame number
        lda &spr+SPR_FRAME
        beq @gfd_f0
        tax
        lda #0
@gfd_fmul
        clc
        adc @gfd_size
        dex
        bne @gfd_fmul
        sta @gfd_off
        bra @gfd_add
@gfd_f0 stz @gfd_off
@gfd_add
        ; Add to base pointer
        lda &spr+SPR_DATA
        clc
        adc @gfd_off
        pha
        lda &spr+SPR_DATA+2
        adc #0
        tax
        pla
        bra @gfd_done
@gfd_h ds 2
@gfd_size ds 2
@gfd_off ds 2
@gfd_done
        MEND


