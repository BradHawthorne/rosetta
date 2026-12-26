;-----------------------------------------------------------
; platform.macros.asm - Platformer Physics
; Part of the Rosetta Standard Library
;
; Provides platformer-specific physics:
; - Jump mechanics (variable height)
; - Ground detection
; - Wall sliding
; - Coyote time / jump buffering
;-----------------------------------------------------------

;-----------------------------------------------------------
; PLATFORMER ACTOR STRUCTURE
;
;   +0: X position (word, 8.8 fixed)
;   +2: Y position (word, 8.8 fixed)
;   +4: X velocity (word, 8.8 signed)
;   +6: Y velocity (word, 8.8 signed)
;   +8: Width (word)
;  +10: Height (word)
;  +12: State (word)
;  +14: Grounded (word, frames since grounded)
;  +16: Jump buffer (word, frames since jump pressed)
;  +18: Wall contact (word, -1=left, 0=none, 1=right)
;  +20: Facing (word, -1=left, 1=right)
;  +22: Flags (word)
;-----------------------------------------------------------

PLAT_X          equ 0
PLAT_Y          equ 2
PLAT_VX         equ 4
PLAT_VY         equ 6
PLAT_W          equ 8
PLAT_H          equ 10
PLAT_STATE      equ 12
PLAT_GROUNDED   equ 14
PLAT_JUMPBUF    equ 16
PLAT_WALL       equ 18
PLAT_FACING     equ 20
PLAT_FLAGS      equ 22
PLAT_SIZE       equ 24

; Platformer states
PLATST_IDLE     equ 0
PLATST_WALK     equ 1
PLATST_JUMP     equ 2
PLATST_FALL     equ 3
PLATST_WALLSLIDE equ 4
PLATST_WALLJUMP equ 5

; Platformer flags
PLATF_GROUNDED  equ $0001
PLATF_JUMPING   equ $0002
PLATF_CANJUMP   equ $0004
PLATF_WALLJUMP  equ $0008       ; Can wall jump
PLATF_WALLSLIDE equ $0010       ; Can wall slide

;-----------------------------------------------------------
; PLATFORMER CONFIG STRUCTURE
;
;   +0: Gravity (word, 8.8)
;   +2: Max fall speed (word, 8.8)
;   +4: Walk speed (word, 8.8)
;   +6: Walk accel (word, 8.8)
;   +8: Walk friction (word, 8.8)
;  +10: Air accel (word, 8.8)
;  +12: Air friction (word, 8.8)
;  +14: Jump velocity (word, 8.8 negative)
;  +16: Jump cut multiplier (word, 8.8, applied when jump released)
;  +18: Coyote time (word, frames)
;  +20: Jump buffer (word, frames)
;  +22: Wall slide speed (word, 8.8)
;  +24: Wall jump X velocity (word, 8.8)
;  +26: Wall jump Y velocity (word, 8.8 negative)
;-----------------------------------------------------------

PCFG_GRAVITY    equ 0
PCFG_MAXFALL    equ 2
PCFG_WALKSPD    equ 4
PCFG_WALKACC    equ 6
PCFG_WALKFRIC   equ 8
PCFG_AIRACC     equ 10
PCFG_AIRFRIC    equ 12
PCFG_JUMPVEL    equ 14
PCFG_JUMPCUT    equ 16
PCFG_COYOTE     equ 18
PCFG_JUMPBUF    equ 20
PCFG_WALLSLIDE  equ 22
PCFG_WALLJUMPX  equ 24
PCFG_WALLJUMPY  equ 26
PCFG_SIZE       equ 28

;-----------------------------------------------------------
; _PlatformerInit - Initialize platformer actor
;
; INPUT:
;   &actor = actor structure
;   &x, &y = starting position (integers)
;   &w, &h = size
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerInit &actor,&x,&y,&w,&h
&lab    lda #&x
        xba                     ; Convert to 8.8
        sta &actor+PLAT_X
        lda #&y
        xba
        sta &actor+PLAT_Y
        stz &actor+PLAT_VX
        stz &actor+PLAT_VY
        lda #&w
        sta &actor+PLAT_W
        lda #&h
        sta &actor+PLAT_H
        lda #PLATST_FALL
        sta &actor+PLAT_STATE
        lda #255                ; Not grounded
        sta &actor+PLAT_GROUNDED
        stz &actor+PLAT_JUMPBUF
        stz &actor+PLAT_WALL
        lda #1
        sta &actor+PLAT_FACING
        lda #PLATF_WALLJUMP+PLATF_WALLSLIDE
        sta &actor+PLAT_FLAGS
        MEND

;-----------------------------------------------------------
; _PlatformerConfigDefault - Set default config values
;
; INPUT:
;   &cfg = config structure
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerConfigDefault &cfg
&lab    lda #$0040              ; 0.25 gravity
        sta &cfg+PCFG_GRAVITY
        lda #$0600              ; 6.0 max fall
        sta &cfg+PCFG_MAXFALL
        lda #$0200              ; 2.0 walk speed
        sta &cfg+PCFG_WALKSPD
        lda #$0080              ; 0.5 walk accel
        sta &cfg+PCFG_WALKACC
        lda #$0040              ; 0.25 friction
        sta &cfg+PCFG_WALKFRIC
        lda #$0040              ; 0.25 air accel
        sta &cfg+PCFG_AIRACC
        lda #$0010              ; 0.0625 air friction
        sta &cfg+PCFG_AIRFRIC
        lda #$FC00              ; -4.0 jump velocity
        sta &cfg+PCFG_JUMPVEL
        lda #$0080              ; 0.5 jump cut
        sta &cfg+PCFG_JUMPCUT
        lda #6                  ; 6 frames coyote
        sta &cfg+PCFG_COYOTE
        lda #6                  ; 6 frames buffer
        sta &cfg+PCFG_JUMPBUF
        lda #$0100              ; 1.0 wall slide
        sta &cfg+PCFG_WALLSLIDE
        lda #$0300              ; 3.0 wall jump X
        sta &cfg+PCFG_WALLJUMPX
        lda #$FC00              ; -4.0 wall jump Y
        sta &cfg+PCFG_WALLJUMPY
        MEND

;-----------------------------------------------------------
; _PlatformerApplyGravity - Apply gravity to actor
;
; INPUT:
;   &actor = actor structure
;   &cfg = config structure
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerApplyGravity &actor,&cfg
&lab    lda &actor+PLAT_VY
        clc
        adc &cfg+PCFG_GRAVITY
        ; Clamp to max fall
        cmp &cfg+PCFG_MAXFALL
        bmi @pag_store
        beq @pag_store
        ; Check wall slide
        lda &actor+PLAT_FLAGS
        and #PLATF_WALLSLIDE
        beq @pag_max
        lda &actor+PLAT_WALL
        beq @pag_max
        ; Wall sliding - use slower speed
        lda &cfg+PCFG_WALLSLIDE
        bra @pag_store
@pag_max
        lda &cfg+PCFG_MAXFALL
@pag_store
        sta &actor+PLAT_VY
        MEND

;-----------------------------------------------------------
; _PlatformerMoveX - Apply horizontal input
;
; INPUT:
;   &actor = actor structure
;   &cfg = config structure
;   A = input direction (-1, 0, or 1)
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerMoveX &actor,&cfg
&lab    sta @pmx_dir
        beq @pmx_friction
        sta &actor+PLAT_FACING
        ; Accelerate
        lda &actor+PLAT_FLAGS
        and #PLATF_GROUNDED
        bne @pmx_ground
        ; Air movement
        lda @pmx_dir
        bpl @pmx_airr
        ; Air left
        lda &actor+PLAT_VX
        sec
        sbc &cfg+PCFG_AIRACC
        bra @pmx_clamp
@pmx_airr
        lda &actor+PLAT_VX
        clc
        adc &cfg+PCFG_AIRACC
        bra @pmx_clamp
@pmx_ground
        lda @pmx_dir
        bpl @pmx_groundr
        ; Ground left
        lda &actor+PLAT_VX
        sec
        sbc &cfg+PCFG_WALKACC
        bra @pmx_clamp
@pmx_groundr
        lda &actor+PLAT_VX
        clc
        adc &cfg+PCFG_WALKACC
@pmx_clamp
        ; Clamp to walk speed
        sta @pmx_vel
        bpl @pmx_cpos
        ; Negative - clamp to -walkspd
        lda &cfg+PCFG_WALKSPD
        eor #$FFFF
        inc a
        cmp @pmx_vel
        bpl @pmx_store
        sta @pmx_vel
        bra @pmx_store
@pmx_cpos
        cmp &cfg+PCFG_WALKSPD
        bmi @pmx_store
        beq @pmx_store
        lda &cfg+PCFG_WALKSPD
        sta @pmx_vel
@pmx_store
        lda @pmx_vel
        sta &actor+PLAT_VX
        bra @pmx_done
@pmx_friction
        ; Apply friction
        lda &actor+PLAT_FLAGS
        and #PLATF_GROUNDED
        bne @pmx_gfric
        ; Air friction
        lda &actor+PLAT_VX
        beq @pmx_done
        bpl @pmx_afpos
        clc
        adc &cfg+PCFG_AIRFRIC
        bmi @pmx_afs
        lda #0
@pmx_afs sta &actor+PLAT_VX
        bra @pmx_done
@pmx_afpos
        sec
        sbc &cfg+PCFG_AIRFRIC
        bpl @pmx_afs
        lda #0
        bra @pmx_afs
@pmx_gfric
        ; Ground friction
        lda &actor+PLAT_VX
        beq @pmx_done
        bpl @pmx_gfpos
        clc
        adc &cfg+PCFG_WALKFRIC
        bmi @pmx_gfs
        lda #0
@pmx_gfs sta &actor+PLAT_VX
        bra @pmx_done
@pmx_gfpos
        sec
        sbc &cfg+PCFG_WALKFRIC
        bpl @pmx_gfs
        lda #0
        bra @pmx_gfs
@pmx_done
        bra @pmx_exit
@pmx_dir ds 2
@pmx_vel ds 2
@pmx_exit
        MEND

;-----------------------------------------------------------
; _PlatformerJump - Attempt to jump
;
; INPUT:
;   &actor = actor structure
;   &cfg = config structure
;
; OUTPUT:
;   C = set if jump occurred
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerJump &actor,&cfg
&lab    ; Buffer the jump input
        lda &cfg+PCFG_JUMPBUF
        sta &actor+PLAT_JUMPBUF
        ; Check if can jump (grounded or coyote)
        lda &actor+PLAT_GROUNDED
        cmp &cfg+PCFG_COYOTE
        bcs @pj_chkwall
        ; Can jump!
        lda &cfg+PCFG_JUMPVEL
        sta &actor+PLAT_VY
        lda #255                ; Clear grounded
        sta &actor+PLAT_GROUNDED
        lda &actor+PLAT_FLAGS
        ora #PLATF_JUMPING
        and #$FFFF-PLATF_GROUNDED
        sta &actor+PLAT_FLAGS
        lda #PLATST_JUMP
        sta &actor+PLAT_STATE
        sec
        bra @pj_done
@pj_chkwall
        ; Check wall jump
        lda &actor+PLAT_FLAGS
        and #PLATF_WALLJUMP
        beq @pj_fail
        lda &actor+PLAT_WALL
        beq @pj_fail
        ; Wall jump!
        sta @pj_wdir
        lda &cfg+PCFG_WALLJUMPY
        sta &actor+PLAT_VY
        ; X velocity opposite to wall
        lda @pj_wdir
        bpl @pj_wjl
        ; Wall on right, jump left
        lda &cfg+PCFG_WALLJUMPX
        eor #$FFFF
        inc a
        bra @pj_wjx
@pj_wjl
        ; Wall on left, jump right
        lda &cfg+PCFG_WALLJUMPX
@pj_wjx
        sta &actor+PLAT_VX
        stz &actor+PLAT_WALL
        lda #PLATST_WALLJUMP
        sta &actor+PLAT_STATE
        sec
        bra @pj_done
@pj_fail
        clc
@pj_done
        bra @pj_exit
@pj_wdir ds 2
@pj_exit
        MEND

;-----------------------------------------------------------
; _PlatformerJumpRelease - Handle jump button release
;
; INPUT:
;   &actor = actor structure
;   &cfg = config structure
;
; Cuts jump short for variable jump height.
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerJumpRelease &actor,&cfg
&lab    lda &actor+PLAT_FLAGS
        and #PLATF_JUMPING
        beq @pjr_done
        ; Only cut if still moving up
        lda &actor+PLAT_VY
        bpl @pjr_done
        ; Multiply Y velocity by jump cut
        sta @pjr_vel
        bpl @pjr_pos
        eor #$FFFF
        inc a
@pjr_pos
        sta @pjr_abs
        ; Multiply by cut factor
        lda &cfg+PCFG_JUMPCUT
        sta @pjr_m
        lda #0
        ldx #8
@pjr_mul
        lsr @pjr_m
        bcc @pjr_na
        clc
        adc @pjr_abs
@pjr_na asl @pjr_abs
        dex
        bne @pjr_mul
        xba
        and #$00FF
        ; Restore sign
        ldx @pjr_vel
        bpl @pjr_set
        eor #$FFFF
        inc a
@pjr_set
        sta &actor+PLAT_VY
        ; Clear jumping flag
        lda &actor+PLAT_FLAGS
        and #$FFFF-PLATF_JUMPING
        sta &actor+PLAT_FLAGS
@pjr_done
        bra @pjr_exit
@pjr_vel ds 2
@pjr_abs ds 2
@pjr_m  ds 2
@pjr_exit
        MEND

;-----------------------------------------------------------
; _PlatformerSetGrounded - Set grounded state
;
; INPUT:
;   &actor = actor structure
;   A = 1 if grounded, 0 if not
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerSetGrounded &actor
&lab    beq @psg_air
        ; Grounded
        stz &actor+PLAT_GROUNDED
        stz &actor+PLAT_VY
        lda &actor+PLAT_FLAGS
        ora #PLATF_GROUNDED
        and #$FFFF-PLATF_JUMPING
        sta &actor+PLAT_FLAGS
        bra @psg_done
@psg_air
        ; Not grounded - increment counter
        lda &actor+PLAT_GROUNDED
        cmp #255
        beq @psg_clrflag
        inc a
        sta &actor+PLAT_GROUNDED
@psg_clrflag
        lda &actor+PLAT_FLAGS
        and #$FFFF-PLATF_GROUNDED
        sta &actor+PLAT_FLAGS
@psg_done
        MEND

;-----------------------------------------------------------
; _PlatformerApplyVelocity - Apply velocity to position
;
; INPUT:
;   &actor = actor structure
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerApplyVelocity &actor
&lab    lda &actor+PLAT_X
        clc
        adc &actor+PLAT_VX
        sta &actor+PLAT_X
        lda &actor+PLAT_Y
        clc
        adc &actor+PLAT_VY
        sta &actor+PLAT_Y
        MEND

;-----------------------------------------------------------
; _PlatformerGetPos - Get position as integers
;
; INPUT:
;   &actor = actor structure
;
; OUTPUT:
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _PlatformerGetPos &actor
&lab    lda &actor+PLAT_Y
        xba
        and #$00FF
        tax
        lda &actor+PLAT_X
        xba
        and #$00FF
        MEND


