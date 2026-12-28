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
        lda #^&data
        sta &spr+SPR_DATA+2
        lda #<&mask
        sta &spr+SPR_MASK
        lda #^&mask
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
;   A = screen bank ($00E1)
;   X = low 16 bits of address
;
; Note: Address = $E12000 + Y*160 + X
;       Requires native 16-bit A, X and Y. Uses 2 bytes of stack.
;-----------------------------------------------------------
        MACRO
&lab    _CalcSHRAddr
&lab    pha                     ; Reserve a scratch word on the stack
        asl a                   ; *2
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        asl a                   ; *32
        sta 1,s
        asl a                   ; *64
        asl a                   ; *128
        clc
        adc 1,s                 ; *160
        sta 1,s
        txa                     ; X offset
        clc
        adc 1,s
        clc
        adc #<SHRMEM
        tax
        pla
        lda #^SHRMEM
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
; Note: This is a simple blit for small sprites.
; For larger areas, use the QuickDraw CopyPixels.
; Reentrant and ROM-safe: scratch is a 10-byte stack frame.
; Requires native 16-bit A, X and Y; clobbers A, X, Y and flags,
; preserves D, DBR and S.
;-----------------------------------------------------------
        MACRO
&lab    _BlitRect &src,&dstx,&dsty,&w,&h
&lab    phd                     ; Save caller's direct page
        tsc
        sec
        sbc #10
        tcs                     ; Allocate bank-$00 stack frame
        inc a
        tcd                     ; D -> frame; independent of DBR
        lda #<&src
        sta <0
        lda #^&src
        sta <2
        lda #&dsty
        ldx #&dstx
        _CalcSHRAddr
        stx <4
        sta <6
        lda #&h
        sta <8
        beq @br_empty
        ldx #&w
        bne @br_lp
@br_empty
        brl @br_done
@br_lp  ldy #0
        ldx #&w
@br_cpylp
        cpx #1
        beq @br_byte
        lda [0],y
        sta [4],y
        iny
        iny
        dex
        dex
        bne @br_cpylp
        bra @br_next
@br_byte
        sep #$20
        longa off
        lda [0],y
        sta [4],y
        rep #$20
        longa on
@br_next
        lda <0
        clc
        adc #&w
        sta <0
        bcc @br_srcok
        inc <2                 ; Carry into the bank byte
@br_srcok
        lda <4
        clc
        adc #SHR_WIDTH
        sta <4
        bcc @br_dstok
        inc <6                 ; Carry into the bank byte
@br_dstok
        dec <8
        bne @br_lp
@br_done
        tsc
        clc
        adc #10
        tcs
        pld                     ; Restore caller's direct page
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
;
; Each bit is combined as:
;   dst = (dst AND NOT mask) OR (src AND mask)
; so transparent bits keep the destination.
;
; Reentrant and ROM-safe: scratch is an 18-byte stack frame.
;   <0  source pointer (4)    <8  destination pointer (4)
;   <4  mask pointer (4)      <12 line counter (2)
;   <14 current mask (2)      <16 blend temporary (2)
; Requires native 16-bit A, X and Y; clobbers A, X, Y and flags,
; preserves D, DBR and S. Width may be odd or even.
;-----------------------------------------------------------
        MACRO
&lab    _BlitMasked &src,&mask,&dstx,&dsty,&w,&h
&lab    phd                     ; Save caller's direct page
        tsc
        sec
        sbc #18
        tcs                     ; Allocate bank-$00 stack frame
        inc a
        tcd                     ; D -> frame; independent of DBR
        lda #<&src
        sta <0
        lda #^&src
        sta <2
        lda #<&mask
        sta <4
        lda #^&mask
        sta <6
        lda #&dsty
        ldx #&dstx
        _CalcSHRAddr
        stx <8
        sta <10
        lda #&h
        sta <12
        beq @bm_empty
        ldx #&w
        bne @bm_lp
@bm_empty
        brl @bm_done
@bm_lp  ldy #0
        ldx #&w
@bm_cpylp
        cpx #1
        beq @bm_byte
        lda [4],y               ; Get mask
        beq @bm_skip            ; Skip if transparent
        cmp #$FFFF
        beq @bm_opaque          ; Full copy if opaque
        ; Partial mask - blend
        sta <14
        eor #$FFFF              ; Invert: 1 = keep destination
        and [8],y               ; Destination bits to keep
        sta <16
        lda [0],y
        and <14                 ; Source bits to draw
        ora <16
        sta [8],y
        bra @bm_skip
@bm_opaque
        lda [0],y
        sta [8],y
@bm_skip
        iny
        iny
        dex
        dex
        bne @bm_cpylp
        bra @bm_next
@bm_byte
        ; Final byte of an odd-width line
        sep #$20
        longa off
        lda [4],y
        beq @bm_bdone
        cmp #$FF
        beq @bm_bopaque
        sta <14
        eor #$FF
        and [8],y
        sta <16
        lda [0],y
        and <14
        ora <16
        sta [8],y
        bra @bm_bdone
@bm_bopaque
        lda [0],y
        sta [8],y
@bm_bdone
        rep #$20
        longa on
@bm_next
        lda <0
        clc
        adc #&w
        sta <0
        bcc @bm_srcok
        inc <2                 ; Carry into the bank byte
@bm_srcok
        lda <4
        clc
        adc #&w
        sta <4
        bcc @bm_maskok
        inc <6                 ; Carry into the bank byte
@bm_maskok
        lda <8
        clc
        adc #SHR_WIDTH
        sta <8
        bcc @bm_dstok
        inc <10                 ; Carry into the bank byte
@bm_dstok
        dec <12
        bne @bm_lp
@bm_done
        tsc
        clc
        adc #18
        tcs
        pld                     ; Restore caller's direct page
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
;
; Reentrant and ROM-safe: scratch is an 8-byte stack frame.
; Requires native 16-bit A, X and Y; clobbers A, X, Y and flags,
; preserves D, DBR and S.
;-----------------------------------------------------------
        MACRO
&lab    _ClearRect &x,&y,&w,&h,&color
&lab    phd                     ; Save caller's direct page
        tsc
        sec
        sbc #8
        tcs                     ; Allocate bank-$00 stack frame
        inc a
        tcd                     ; D -> frame; independent of DBR
        lda #&y
        ldx #&x
        _CalcSHRAddr
        stx <0
        sta <2
        lda #&h
        sta <4
        beq @cr_empty
        ldx #&w
        bne @cr_color
@cr_empty
        brl @cr_done
@cr_color
        lda #&color
        ora #&color<<8          ; Replicate to word
        sta <6
@cr_lp  ldy #0
        ldx #&w
@cr_fill
        cpx #1
        beq @cr_byte
        lda <6
        sta [0],y
        iny
        iny
        dex
        dex
        bne @cr_fill
        bra @cr_next
@cr_byte
        sep #$20
        longa off
        lda <6
        sta [0],y
        rep #$20
        longa on
@cr_next
        lda <0
        clc
        adc #SHR_WIDTH
        sta <0
        bcc @cr_dstok
        inc <2                 ; Carry into the bank byte
@cr_dstok
        dec <4
        bne @cr_lp
@cr_done
        tsc
        clc
        adc #8
        tcs
        pld                     ; Restore caller's direct page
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


