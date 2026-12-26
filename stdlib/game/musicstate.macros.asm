;-----------------------------------------------------------
; musicstate.macros.asm - Music State Management
; Part of the Rosetta Standard Library
;
; Provides music playback state management:
; - Track switching with crossfade
; - Context-based music selection
; - Volume control with fading
; - Loop and intro handling
;-----------------------------------------------------------

;-----------------------------------------------------------
; MUSIC TRACK STRUCTURE
;
;   +0: Track ID (word)
;   +2: Resource ID (word, sound resource)
;   +4: Intro resource (word, 0=none)
;   +6: Loop start (word, position)
;   +8: Base volume (word, 0-255)
;  +10: Context (word, when to play)
;  +12: Priority (word, higher = override)
;  +14: Flags (word)
;-----------------------------------------------------------

MTRACK_ID       equ 0
MTRACK_RES      equ 2
MTRACK_INTRO    equ 4
MTRACK_LOOP     equ 6
MTRACK_VOLUME   equ 8
MTRACK_CONTEXT  equ 10
MTRACK_PRIO     equ 12
MTRACK_FLAGS    equ 14
MTRACK_SIZE     equ 16

; Track flags
MTRACKF_LOOP    equ $0001       ; Loop track
MTRACKF_HASINT  equ $0002       ; Has intro section
MTRACKF_FADE    equ $0004       ; Can fade in/out

; Music contexts
MCTX_TITLE      equ 0
MCTX_MENU       equ 1
MCTX_GAMEPLAY   equ 2
MCTX_BOSS       equ 3
MCTX_VICTORY    equ 4
MCTX_GAMEOVER   equ 5
MCTX_CUTSCENE   equ 6
MCTX_AMBIENT    equ 7

;-----------------------------------------------------------
; MUSIC MANAGER STRUCTURE
;
;   +0: Tracks pointer (long)
;   +4: Track count (word)
;   +6: Current track (word, index)
;   +8: Current context (word)
;  +10: Master volume (word, 0-255)
;  +12: Current volume (word, 0-255)
;  +14: Target volume (word, for fading)
;  +16: Fade speed (word, per frame)
;  +18: Fade timer (word, frames)
;  +20: Play callback (long)
;  +24: Stop callback (long)
;  +28: Flags (word)
;-----------------------------------------------------------

MUSICMGR_TRACKS equ 0
MUSICMGR_COUNT  equ 4
MUSICMGR_CURR   equ 6
MUSICMGR_CTX    equ 8
MUSICMGR_MASTER equ 10
MUSICMGR_VOL    equ 12
MUSICMGR_TARVOL equ 14
MUSICMGR_FADESPD equ 16
MUSICMGR_FADETM equ 18
MUSICMGR_PLAYCB equ 20
MUSICMGR_STOPCB equ 24
MUSICMGR_FLAGS  equ 28
MUSICMGR_SIZE   equ 30

; Manager flags
MUSICMGRF_ACTIVE equ $0001
MUSICMGRF_PLAYING equ $0002
MUSICMGRF_FADING equ $0004
MUSICMGRF_FADEIN equ $0008      ; Fading in (vs out)
MUSICMGRF_MUTED equ $0010
MUSICMGRF_PAUSED equ $0020

;-----------------------------------------------------------
; _MusicMgrInit - Initialize music manager
;
; INPUT:
;   &mgr = manager structure
;   &tracks = track array
;   &count = number of tracks
;-----------------------------------------------------------
        MACRO
&lab    _MusicMgrInit &mgr,&tracks,&count
&lab    lda #<&tracks
        sta &mgr+MUSICMGR_TRACKS
        lda #>&tracks
        sta &mgr+MUSICMGR_TRACKS+2
        lda #&count
        sta &mgr+MUSICMGR_COUNT
        lda #$FFFF
        sta &mgr+MUSICMGR_CURR
        stz &mgr+MUSICMGR_CTX
        lda #255                ; Full volume
        sta &mgr+MUSICMGR_MASTER
        sta &mgr+MUSICMGR_VOL
        sta &mgr+MUSICMGR_TARVOL
        lda #4                  ; Default fade speed
        sta &mgr+MUSICMGR_FADESPD
        stz &mgr+MUSICMGR_FADETM
        stz &mgr+MUSICMGR_PLAYCB
        stz &mgr+MUSICMGR_PLAYCB+2
        stz &mgr+MUSICMGR_STOPCB
        stz &mgr+MUSICMGR_STOPCB+2
        lda #MUSICMGRF_ACTIVE
        sta &mgr+MUSICMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _MusicSetCallbacks - Set play/stop callbacks
;
; INPUT:
;   &mgr = manager structure
;   &playcb = play callback (A=resource ID)
;   &stopcb = stop callback
;-----------------------------------------------------------
        MACRO
&lab    _MusicSetCallbacks &mgr,&playcb,&stopcb
&lab    lda #<&playcb
        sta &mgr+MUSICMGR_PLAYCB
        lda #>&playcb
        sta &mgr+MUSICMGR_PLAYCB+2
        lda #<&stopcb
        sta &mgr+MUSICMGR_STOPCB
        lda #>&stopcb
        sta &mgr+MUSICMGR_STOPCB+2
        MEND

;-----------------------------------------------------------
; _MusicSetContext - Set music context
;
; INPUT:
;   &mgr = manager structure
;   A = context (MCTX_xxx)
;
; Automatically plays appropriate track for context.
;-----------------------------------------------------------
        MACRO
&lab    _MusicSetContext &mgr
&lab    sta @msc_ctx
        cmp &mgr+MUSICMGR_CTX
        beq @msc_done
        sta &mgr+MUSICMGR_CTX
        ; Find best track for context
        lda &mgr+MUSICMGR_COUNT
        sta @msc_cnt
        lda #$FFFF
        sta @msc_best
        stz @msc_bestpri
        ldy #0
        ldx #0
@msc_loop
        sty @msc_off
        stx @msc_idx
        ; Check context match
        tya
        clc
        adc #MTRACK_CONTEXT
        tay
        lda [&mgr+MUSICMGR_TRACKS],y
        cmp @msc_ctx
        bne @msc_next
        ; Check priority
        iny
        iny
        lda [&mgr+MUSICMGR_TRACKS],y
        cmp @msc_bestpri
        bcc @msc_next
        sta @msc_bestpri
        lda @msc_idx
        sta @msc_best
@msc_next
        ldy @msc_off
        tya
        clc
        adc #MTRACK_SIZE
        tay
        ldx @msc_idx
        inx
        dec @msc_cnt
        bne @msc_loop
        ; Play best track
        lda @msc_best
        cmp #$FFFF
        beq @msc_done
        _MusicPlay &mgr
@msc_done
        bra @msc_exit
@msc_ctx ds 2
@msc_cnt ds 2
@msc_off ds 2
@msc_idx ds 2
@msc_best ds 2
@msc_bestpri ds 2
@msc_exit
        MEND

;-----------------------------------------------------------
; _MusicPlay - Play a track
;
; INPUT:
;   &mgr = manager structure
;   A = track index
;-----------------------------------------------------------
        MACRO
&lab    _MusicPlay &mgr
&lab    sta @mp_idx
        cmp &mgr+MUSICMGR_CURR
        beq @mp_done            ; Already playing
        ; Stop current
        lda &mgr+MUSICMGR_FLAGS
        and #MUSICMGRF_PLAYING
        beq @mp_start
        ; Fade out current
        _MusicFadeOut &mgr
        ; Queue new track
        lda @mp_idx
@mp_start
        sta &mgr+MUSICMGR_CURR
        ; Calculate offset
        asl a
        asl a
        asl a
        asl a                   ; *16
        sta @mp_off
        ; Get resource ID
        clc
        adc #MTRACK_RES
        tay
        lda [&mgr+MUSICMGR_TRACKS],y
        sta @mp_res
        ; Get volume
        ldy @mp_off
        tya
        clc
        adc #MTRACK_VOLUME
        tay
        lda [&mgr+MUSICMGR_TRACKS],y
        sta @mp_vol
        ; Set volume
        lda @mp_vol
        sta &mgr+MUSICMGR_VOL
        sta &mgr+MUSICMGR_TARVOL
        ; Call play callback
        lda &mgr+MUSICMGR_PLAYCB+2
        ora &mgr+MUSICMGR_PLAYCB
        beq @mp_setflag
        lda @mp_res
        jsr @mp_cb
@mp_setflag
        lda &mgr+MUSICMGR_FLAGS
        ora #MUSICMGRF_PLAYING
        and #$FFFF-MUSICMGRF_FADING
        sta &mgr+MUSICMGR_FLAGS
@mp_done
        bra @mp_exit
@mp_cb  jml [&mgr+MUSICMGR_PLAYCB]
@mp_exit
        bra @mp_end
@mp_idx ds 2
@mp_off ds 2
@mp_res ds 2
@mp_vol ds 2
@mp_end
        MEND

;-----------------------------------------------------------
; _MusicStop - Stop music
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _MusicStop &mgr
&lab    lda &mgr+MUSICMGR_FLAGS
        and #MUSICMGRF_PLAYING
        beq @mst_done
        ; Call stop callback
        lda &mgr+MUSICMGR_STOPCB+2
        ora &mgr+MUSICMGR_STOPCB
        beq @mst_clear
        jsr @mst_cb
@mst_clear
        lda &mgr+MUSICMGR_FLAGS
        and #$FFFF-MUSICMGRF_PLAYING-MUSICMGRF_FADING
        sta &mgr+MUSICMGR_FLAGS
        lda #$FFFF
        sta &mgr+MUSICMGR_CURR
@mst_done
        bra @mst_exit
@mst_cb jml [&mgr+MUSICMGR_STOPCB]
@mst_exit
        MEND

;-----------------------------------------------------------
; _MusicFadeIn - Fade music in
;
; INPUT:
;   &mgr = manager structure
;   A = frames to fade
;-----------------------------------------------------------
        MACRO
&lab    _MusicFadeIn &mgr
&lab    sta &mgr+MUSICMGR_FADETM
        stz &mgr+MUSICMGR_VOL
        lda #255
        sta &mgr+MUSICMGR_TARVOL
        lda &mgr+MUSICMGR_FLAGS
        ora #MUSICMGRF_FADING+MUSICMGRF_FADEIN
        sta &mgr+MUSICMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _MusicFadeOut - Fade music out
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _MusicFadeOut &mgr
&lab    lda #60                 ; 1 second default
        sta &mgr+MUSICMGR_FADETM
        stz &mgr+MUSICMGR_TARVOL
        lda &mgr+MUSICMGR_FLAGS
        ora #MUSICMGRF_FADING
        and #$FFFF-MUSICMGRF_FADEIN
        sta &mgr+MUSICMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _MusicUpdate - Update music system
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _MusicUpdate &mgr
&lab    ; Check fading
        lda &mgr+MUSICMGR_FLAGS
        and #MUSICMGRF_FADING
        beq @mu_done
        ; Update fade
        lda &mgr+MUSICMGR_FLAGS
        and #MUSICMGRF_FADEIN
        beq @mu_fadeout
        ; Fade in
        lda &mgr+MUSICMGR_VOL
        clc
        adc &mgr+MUSICMGR_FADESPD
        cmp &mgr+MUSICMGR_TARVOL
        bcc @mu_store
        lda &mgr+MUSICMGR_TARVOL
        bra @mu_endfade
@mu_fadeout
        ; Fade out
        lda &mgr+MUSICMGR_VOL
        sec
        sbc &mgr+MUSICMGR_FADESPD
        bcs @mu_chktar
        lda #0
@mu_chktar
        cmp &mgr+MUSICMGR_TARVOL
        bcs @mu_store
        lda &mgr+MUSICMGR_TARVOL
@mu_endfade
        sta &mgr+MUSICMGR_VOL
        ; End fade
        lda &mgr+MUSICMGR_FLAGS
        and #$FFFF-MUSICMGRF_FADING-MUSICMGRF_FADEIN
        sta &mgr+MUSICMGR_FLAGS
        ; If faded out completely, stop
        lda &mgr+MUSICMGR_VOL
        bne @mu_done
        _MusicStop &mgr
        bra @mu_done
@mu_store
        sta &mgr+MUSICMGR_VOL
@mu_done
        MEND

;-----------------------------------------------------------
; _MusicSetMasterVol - Set master volume
;
; INPUT:
;   &mgr = manager structure
;   A = volume (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _MusicSetMasterVol &mgr
&lab    sta &mgr+MUSICMGR_MASTER
        MEND

;-----------------------------------------------------------
; _MusicMute - Mute/unmute music
;
; INPUT:
;   &mgr = manager structure
;   A = 1=mute, 0=unmute
;-----------------------------------------------------------
        MACRO
&lab    _MusicMute &mgr
&lab    cmp #0
        beq @mm_unmute
        lda &mgr+MUSICMGR_FLAGS
        ora #MUSICMGRF_MUTED
        bra @mm_store
@mm_unmute
        lda &mgr+MUSICMGR_FLAGS
        and #$FFFF-MUSICMGRF_MUTED
@mm_store
        sta &mgr+MUSICMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _MusicPause - Pause/resume music
;
; INPUT:
;   &mgr = manager structure
;   A = 1=pause, 0=resume
;-----------------------------------------------------------
        MACRO
&lab    _MusicPause &mgr
&lab    cmp #0
        beq @mpa_resume
        lda &mgr+MUSICMGR_FLAGS
        ora #MUSICMGRF_PAUSED
        bra @mpa_store
@mpa_resume
        lda &mgr+MUSICMGR_FLAGS
        and #$FFFF-MUSICMGRF_PAUSED
@mpa_store
        sta &mgr+MUSICMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _MusicIsPlaying - Check if music playing
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if playing
;-----------------------------------------------------------
        MACRO
&lab    _MusicIsPlaying &mgr
&lab    lda &mgr+MUSICMGR_FLAGS
        and #MUSICMGRF_PLAYING
        MEND




