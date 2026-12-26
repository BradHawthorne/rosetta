;-----------------------------------------------------------
; animation.macros.asm - Animation Sequence System
; Part of the Rosetta Standard Library
;
; Provides sprite animation management:
; - Animation definitions with frames
; - Frame timing and looping
; - Animation events/callbacks
; - Animation blending (future)
;-----------------------------------------------------------

;-----------------------------------------------------------
; ANIMATION FRAME STRUCTURE
;
;   +0: Frame index (into sprite sheet)
;   +2: Duration (in ticks)
;   +4: X offset (for positioning)
;   +6: Y offset
;   +8: Flags
;-----------------------------------------------------------

AFRAME_INDEX    equ 0
AFRAME_DURATION equ 2
AFRAME_OFFX     equ 4
AFRAME_OFFY     equ 6
AFRAME_FLAGS    equ 8
AFRAME_SIZE     equ 10

; Frame flags
AFRMF_FLIPX     equ $0001
AFRMF_FLIPY     equ $0002
AFRMF_EVENT     equ $0004       ; Trigger event on this frame

;-----------------------------------------------------------
; ANIMATION DEFINITION STRUCTURE
;
;   +0: Frame count (word)
;   +2: Frame data pointer (long)
;   +6: Loop mode (word)
;   +8: Default speed multiplier (word)
;-----------------------------------------------------------

ANIM_FRAMECOUNT equ 0
ANIM_FRAMES     equ 2
ANIM_LOOPMODE   equ 6
ANIM_SPEED      equ 8
ANIM_DEF_SIZE   equ 10

; Loop modes
LOOP_NONE       equ 0           ; Play once and stop
LOOP_REPEAT     equ 1           ; Loop forever
LOOP_PINGPONG   equ 2           ; Play forward then backward
LOOP_HOLD       equ 3           ; Play once, hold last frame

;-----------------------------------------------------------
; ANIMATION PLAYER STATE
;
;   +0: Current animation pointer (long)
;   +4: Current frame index (word)
;   +6: Frame timer (word)
;   +8: Direction (1=forward, -1=backward)
;  +10: Speed multiplier (word, 256=1x)
;  +12: Flags (word)
;  +14: Event callback pointer (long)
;-----------------------------------------------------------

APLYR_ANIM      equ 0
APLYR_FRAME     equ 4
APLYR_TIMER     equ 6
APLYR_DIR       equ 8
APLYR_SPEED     equ 10
APLYR_FLAGS     equ 12
APLYR_CALLBACK  equ 14
APLYR_SIZE      equ 18

; Player flags
APLYRF_PLAYING  equ $0001
APLYRF_PAUSED   equ $0002
APLYRF_DONE     equ $0004
APLYRF_REVERSE  equ $0008       ; Playing in reverse

;-----------------------------------------------------------
; _AnimDefine - Define an animation
;
; INPUT:
;   &anim = animation definition structure
;   &frames = frame data array
;   &count = number of frames
;   &loop = loop mode
;-----------------------------------------------------------
        MACRO
&lab    _AnimDefine &anim,&frames,&count,&loop
&lab    lda #&count
        sta &anim+ANIM_FRAMECOUNT
        lda #<&frames
        sta &anim+ANIM_FRAMES
        lda #>&frames
        sta &anim+ANIM_FRAMES+2
        lda #&loop
        sta &anim+ANIM_LOOPMODE
        lda #256                ; 1x speed
        sta &anim+ANIM_SPEED
        MEND

;-----------------------------------------------------------
; _AnimFrame - Define a single frame (for data)
;
; INPUT:
;   &index = sprite frame index
;   &duration = ticks to display
;   &offx = X offset
;   &offy = Y offset
;   &flags = frame flags
;-----------------------------------------------------------
        MACRO
&lab    _AnimFrame &index,&duration,&offx,&offy,&flags
&lab    dc.w &index
        dc.w &duration
        dc.w &offx
        dc.w &offy
        dc.w &flags
        MEND

;-----------------------------------------------------------
; _AnimPlayerInit - Initialize animation player
;
; INPUT:
;   &player = player structure
;-----------------------------------------------------------
        MACRO
&lab    _AnimPlayerInit &player
&lab    stz &player+APLYR_ANIM
        stz &player+APLYR_ANIM+2
        stz &player+APLYR_FRAME
        stz &player+APLYR_TIMER
        lda #1
        sta &player+APLYR_DIR
        lda #256
        sta &player+APLYR_SPEED
        stz &player+APLYR_FLAGS
        stz &player+APLYR_CALLBACK
        stz &player+APLYR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _AnimPlay - Start playing an animation
;
; INPUT:
;   &player = player structure
;   &anim = animation definition
;-----------------------------------------------------------
        MACRO
&lab    _AnimPlay &player,&anim
&lab    lda #<&anim
        sta &player+APLYR_ANIM
        lda #>&anim
        sta &player+APLYR_ANIM+2
        stz &player+APLYR_FRAME
        stz &player+APLYR_TIMER
        lda #1
        sta &player+APLYR_DIR
        lda #APLYRF_PLAYING
        sta &player+APLYR_FLAGS
        MEND

;-----------------------------------------------------------
; _AnimPlayReverse - Play animation in reverse
;
; INPUT:
;   &player = player structure
;   &anim = animation definition
;-----------------------------------------------------------
        MACRO
&lab    _AnimPlayReverse &player,&anim
&lab    lda #<&anim
        sta &player+APLYR_ANIM
        lda #>&anim
        sta &player+APLYR_ANIM+2
        ; Start at last frame
        ldy #ANIM_FRAMECOUNT
        lda [&player+APLYR_ANIM],y
        dec a
        sta &player+APLYR_FRAME
        stz &player+APLYR_TIMER
        lda #$FFFF              ; -1 direction
        sta &player+APLYR_DIR
        lda #APLYRF_PLAYING+APLYRF_REVERSE
        sta &player+APLYR_FLAGS
        MEND

;-----------------------------------------------------------
; _AnimStop - Stop animation
;
; INPUT:
;   &player = player structure
;-----------------------------------------------------------
        MACRO
&lab    _AnimStop &player
&lab    lda &player+APLYR_FLAGS
        and #$FFFF-APLYRF_PLAYING
        ora #APLYRF_DONE
        sta &player+APLYR_FLAGS
        MEND

;-----------------------------------------------------------
; _AnimPause - Pause/unpause animation
;
; INPUT:
;   &player = player structure
;-----------------------------------------------------------
        MACRO
&lab    _AnimPause &player
&lab    lda &player+APLYR_FLAGS
        eor #APLYRF_PAUSED
        sta &player+APLYR_FLAGS
        MEND

;-----------------------------------------------------------
; _AnimUpdate - Update animation (call per frame)
;
; INPUT:
;   &player = player structure
;
; OUTPUT:
;   A = current frame index (sprite index)
;   X = frame flags
;-----------------------------------------------------------
        MACRO
&lab    _AnimUpdate &player
&lab    ; Check if playing
        lda &player+APLYR_FLAGS
        and #APLYRF_PLAYING
        beq @au_getframe
        lda &player+APLYR_FLAGS
        and #APLYRF_PAUSED
        bne @au_getframe
        ; Increment timer
        lda &player+APLYR_TIMER
        clc
        adc &player+APLYR_SPEED
        sta &player+APLYR_TIMER
        ; Check if >= 256 (one tick)
        cmp #256
        bcc @au_getframe
        ; Subtract 256 and advance frame
        sec
        sbc #256
        sta &player+APLYR_TIMER
        ; Get current frame duration
        lda &player+APLYR_FRAME
        asl a                   ; *2
        sta @au_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @au_t               ; *10 = AFRAME_SIZE
        clc
        adc #AFRAME_DURATION
        tay
        ; Get frame array pointer
        ldy #ANIM_FRAMES
        lda [&player+APLYR_ANIM],y
        sta @au_fptr
        iny
        iny
        lda [&player+APLYR_ANIM],y
        sta @au_fptr+2
        ; Get duration
        lda &player+APLYR_FRAME
        asl a
        sta @au_t
        asl a
        asl a
        clc
        adc @au_t
        clc
        adc #AFRAME_DURATION
        tay
        lda [@au_fptr],y
        sta @au_dur
        ; Check if frame complete
        dec @au_dur
        bpl @au_getframe
        ; Advance to next frame
        lda &player+APLYR_FRAME
        clc
        adc &player+APLYR_DIR
        sta &player+APLYR_FRAME
        ; Check bounds
        bmi @au_atstart
        ; Check if past end
        ldy #ANIM_FRAMECOUNT
        lda [&player+APLYR_ANIM],y
        cmp &player+APLYR_FRAME
        bcc @au_atend
        beq @au_atend
        bra @au_getframe
@au_atend
        ; At end of animation
        ldy #ANIM_LOOPMODE
        lda [&player+APLYR_ANIM],y
        cmp #LOOP_REPEAT
        beq @au_loopstart
        cmp #LOOP_PINGPONG
        beq @au_reverse
        cmp #LOOP_HOLD
        beq @au_hold
        ; LOOP_NONE - stop
        _AnimStop &player
        bra @au_getframe
@au_loopstart
        stz &player+APLYR_FRAME
        bra @au_getframe
@au_reverse
        ; Reverse direction
        lda &player+APLYR_DIR
        eor #$FFFF
        inc a                   ; Negate
        sta &player+APLYR_DIR
        ; Back up one frame
        ldy #ANIM_FRAMECOUNT
        lda [&player+APLYR_ANIM],y
        sec
        sbc #2
        sta &player+APLYR_FRAME
        bra @au_getframe
@au_hold
        ; Stay on last frame
        ldy #ANIM_FRAMECOUNT
        lda [&player+APLYR_ANIM],y
        dec a
        sta &player+APLYR_FRAME
        _AnimStop &player
        bra @au_getframe
@au_atstart
        ; At start (reverse)
        ldy #ANIM_LOOPMODE
        lda [&player+APLYR_ANIM],y
        cmp #LOOP_PINGPONG
        beq @au_reversefwd
        ; Stop or loop
        cmp #LOOP_REPEAT
        beq @au_loopend
        _AnimStop &player
        stz &player+APLYR_FRAME
        bra @au_getframe
@au_loopend
        ldy #ANIM_FRAMECOUNT
        lda [&player+APLYR_ANIM],y
        dec a
        sta &player+APLYR_FRAME
        bra @au_getframe
@au_reversefwd
        ; Reverse to forward
        lda #1
        sta &player+APLYR_DIR
        lda #1
        sta &player+APLYR_FRAME
@au_getframe
        ; Get current frame data
        ldy #ANIM_FRAMES
        lda [&player+APLYR_ANIM],y
        sta @au_fptr
        iny
        iny
        lda [&player+APLYR_ANIM],y
        sta @au_fptr+2
        ; Calculate frame offset
        lda &player+APLYR_FRAME
        asl a
        sta @au_t
        asl a
        asl a
        clc
        adc @au_t               ; *10
        tay
        ; Get frame index
        lda [@au_fptr],y
        sta @au_idx
        ; Get flags
        tya
        clc
        adc #AFRAME_FLAGS
        tay
        lda [@au_fptr],y
        tax
        lda @au_idx
        bra @au_exit
@au_t   ds 2
@au_fptr ds 4
@au_dur ds 2
@au_idx ds 2
@au_exit
        MEND

;-----------------------------------------------------------
; _AnimGetFrame - Get current frame without updating
;
; INPUT:
;   &player = player structure
;
; OUTPUT:
;   A = frame index
;-----------------------------------------------------------
        MACRO
&lab    _AnimGetFrame &player
&lab    lda &player+APLYR_FRAME
        MEND

;-----------------------------------------------------------
; _AnimSetSpeed - Set animation speed
;
; INPUT:
;   &player = player structure
;   A = speed (256 = 1x, 512 = 2x, 128 = 0.5x)
;-----------------------------------------------------------
        MACRO
&lab    _AnimSetSpeed &player
&lab    sta &player+APLYR_SPEED
        MEND

;-----------------------------------------------------------
; _AnimIsPlaying - Check if animation is playing
;
; INPUT:
;   &player = player structure
;
; OUTPUT:
;   Z = clear if playing
;-----------------------------------------------------------
        MACRO
&lab    _AnimIsPlaying &player
&lab    lda &player+APLYR_FLAGS
        and #APLYRF_PLAYING
        MEND

;-----------------------------------------------------------
; _AnimIsDone - Check if animation is done
;
; INPUT:
;   &player = player structure
;
; OUTPUT:
;   Z = clear if done
;-----------------------------------------------------------
        MACRO
&lab    _AnimIsDone &player
&lab    lda &player+APLYR_FLAGS
        and #APLYRF_DONE
        MEND

;-----------------------------------------------------------
; _AnimSetCallback - Set event callback
;
; INPUT:
;   &player = player structure
;   &callback = callback routine address
;-----------------------------------------------------------
        MACRO
&lab    _AnimSetCallback &player,&callback
&lab    lda #<&callback
        sta &player+APLYR_CALLBACK
        lda #>&callback
        sta &player+APLYR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _AnimGetOffset - Get current frame offset
;
; INPUT:
;   &player = player structure
;
; OUTPUT:
;   A = X offset
;   X = Y offset
;-----------------------------------------------------------
        MACRO
&lab    _AnimGetOffset &player
&lab    ; Get frame pointer
        ldy #ANIM_FRAMES
        lda [&player+APLYR_ANIM],y
        sta @ago_fptr
        iny
        iny
        lda [&player+APLYR_ANIM],y
        sta @ago_fptr+2
        ; Calculate offset
        lda &player+APLYR_FRAME
        asl a
        sta @ago_t
        asl a
        asl a
        clc
        adc @ago_t
        clc
        adc #AFRAME_OFFX
        tay
        lda [@ago_fptr],y
        sta @ago_x
        iny
        iny
        lda [@ago_fptr],y
        tax
        lda @ago_x
        bra @ago_exit
@ago_fptr ds 4
@ago_t  ds 2
@ago_x  ds 2
@ago_exit
        MEND


