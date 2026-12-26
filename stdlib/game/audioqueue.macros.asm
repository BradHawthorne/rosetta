;-----------------------------------------------------------
; audioqueue.macros.asm - Audio Queue System
; Part of the Rosetta Standard Library
;
; Provides sound effect queueing:
; - Priority-based playback
; - Channel management
; - Volume/pan control
; - Cooldown prevention
;-----------------------------------------------------------

;-----------------------------------------------------------
; AUDIO REQUEST STRUCTURE
;
;   +0: Sound ID (word)
;   +2: Priority (word, higher = more important)
;   +4: Volume (word, 0-255)
;   +6: Pan (word, 0=left, 128=center, 255=right)
;   +8: Flags (word)
;-----------------------------------------------------------

AREQ_SOUND      equ 0
AREQ_PRIORITY   equ 2
AREQ_VOLUME     equ 4
AREQ_PAN        equ 6
AREQ_FLAGS      equ 8
AREQ_SIZE       equ 10

; Request flags
AREQF_PENDING   equ $0001
AREQF_LOOP      equ $0002
AREQF_URGENT    equ $0004       ; Interrupt current

;-----------------------------------------------------------
; AUDIO CHANNEL STRUCTURE
;
;   +0: Current sound (word, $FFFF=none)
;   +2: Priority (word)
;   +4: Remaining frames (word)
;   +6: Flags (word)
;-----------------------------------------------------------

ACHAN_SOUND     equ 0
ACHAN_PRIORITY  equ 2
ACHAN_REMAIN    equ 4
ACHAN_FLAGS     equ 6
ACHAN_SIZE      equ 8

ACHANF_PLAYING  equ $0001
ACHANF_LOOPING  equ $0002

;-----------------------------------------------------------
; AUDIO QUEUE STRUCTURE
;
;   +0: Queue pointer (long)
;   +4: Queue size (word)
;   +6: Queue head (word)
;   +8: Queue tail (word)
;  +10: Channels pointer (long)
;  +14: Channel count (word)
;  +16: Play callback (long, A=sound, X=vol, Y=pan)
;  +20: Stop callback (long, A=channel)
;  +24: Cooldowns pointer (long)
;  +28: Cooldown time (word, frames)
;  +30: Master volume (word, 0-255)
;  +32: Flags (word)
;-----------------------------------------------------------

AQUEUE_QUEUE    equ 0
AQUEUE_SIZE     equ 4
AQUEUE_HEAD     equ 6
AQUEUE_TAIL     equ 8
AQUEUE_CHANS    equ 10
AQUEUE_CHANCNT  equ 14
AQUEUE_PLAYCB   equ 16
AQUEUE_STOPCB   equ 20
AQUEUE_COOLS    equ 24
AQUEUE_COOLTIME equ 28
AQUEUE_MASTERVOL equ 30
AQUEUE_FLAGS    equ 32
AQUEUE_MGRSIZE  equ 34

; Manager flags
AQUEUEF_ACTIVE  equ $0001
AQUEUEF_MUTED   equ $0002

;-----------------------------------------------------------
; _AudioQueueInit - Initialize audio queue
;
; INPUT:
;   &q = queue structure
;   &queue = request queue array
;   &qsize = queue size
;   &channels = channel array
;   &chancount = number of channels
;   &cooldowns = cooldown array (one word per sound ID)
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueueInit &q,&queue,&qsize,&channels,&chancount,&cooldowns
&lab    lda #<&queue
        sta &q+AQUEUE_QUEUE
        lda #>&queue
        sta &q+AQUEUE_QUEUE+2
        lda #&qsize
        sta &q+AQUEUE_SIZE
        stz &q+AQUEUE_HEAD
        stz &q+AQUEUE_TAIL
        lda #<&channels
        sta &q+AQUEUE_CHANS
        lda #>&channels
        sta &q+AQUEUE_CHANS+2
        lda #&chancount
        sta &q+AQUEUE_CHANCNT
        stz &q+AQUEUE_PLAYCB
        stz &q+AQUEUE_PLAYCB+2
        stz &q+AQUEUE_STOPCB
        stz &q+AQUEUE_STOPCB+2
        lda #<&cooldowns
        sta &q+AQUEUE_COOLS
        lda #>&cooldowns
        sta &q+AQUEUE_COOLS+2
        lda #6                  ; 6 frame cooldown default
        sta &q+AQUEUE_COOLTIME
        lda #255
        sta &q+AQUEUE_MASTERVOL
        lda #AQUEUEF_ACTIVE
        sta &q+AQUEUE_FLAGS
        ; Clear channels
        lda #&chancount
        sta @aqi_cnt
        ldy #0
@aqi_cloop
        lda #$FFFF
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        lda #0
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        dec @aqi_cnt
        bne @aqi_cloop
        bra @aqi_exit
@aqi_cnt ds 2
@aqi_exit
        MEND

;-----------------------------------------------------------
; _AudioQueuePlay - Queue a sound
;
; INPUT:
;   &q = queue structure
;   A = sound ID
;   X = priority
;   Y = volume (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueuePlay &q
&lab    sta @aqp_sound
        stx @aqp_pri
        sty @aqp_vol
        ; Check muted
        lda &q+AQUEUE_FLAGS
        and #AQUEUEF_MUTED
        bne @aqp_done
        ; Check cooldown
        lda @aqp_sound
        asl a
        tay
        lda [&q+AQUEUE_COOLS],y
        bne @aqp_done           ; On cooldown
        ; Add to queue
        lda &q+AQUEUE_TAIL
        asl a
        sta @aqp_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @aqp_off            ; *10
        tay
        lda @aqp_sound
        sta [&q+AQUEUE_QUEUE],y
        iny
        iny
        lda @aqp_pri
        sta [&q+AQUEUE_QUEUE],y
        iny
        iny
        lda @aqp_vol
        sta [&q+AQUEUE_QUEUE],y
        iny
        iny
        lda #128                ; Center pan
        sta [&q+AQUEUE_QUEUE],y
        iny
        iny
        lda #AREQF_PENDING
        sta [&q+AQUEUE_QUEUE],y
        ; Advance tail
        lda &q+AQUEUE_TAIL
        inc a
        cmp &q+AQUEUE_SIZE
        bcc @aqp_settail
        lda #0
@aqp_settail
        sta &q+AQUEUE_TAIL
        ; Set cooldown
        lda @aqp_sound
        asl a
        tay
        lda &q+AQUEUE_COOLTIME
        sta [&q+AQUEUE_COOLS],y
@aqp_done
        bra @aqp_exit
@aqp_sound ds 2
@aqp_pri ds 2
@aqp_vol ds 2
@aqp_off ds 2
@aqp_exit
        MEND

;-----------------------------------------------------------
; _AudioQueueUpdate - Process queue and update channels
;
; INPUT:
;   &q = queue structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueueUpdate &q
&lab    ; Update cooldowns
        lda #256                ; Assume max 256 sound IDs
        sta @aqu_cnt
        ldy #0
@aqu_coolloop
        lda [&q+AQUEUE_COOLS],y
        beq @aqu_coolnext
        dec a
        sta [&q+AQUEUE_COOLS],y
@aqu_coolnext
        iny
        iny
        dec @aqu_cnt
        bne @aqu_coolloop
        ; Update channels
        lda &q+AQUEUE_CHANCNT
        sta @aqu_cnt
        ldy #0
@aqu_chanloop
        sty @aqu_choff
        ; Check playing
        tya
        clc
        adc #ACHAN_FLAGS
        tay
        lda [&q+AQUEUE_CHANS],y
        and #ACHANF_PLAYING
        beq @aqu_channext
        ; Decrement remaining
        ldy @aqu_choff
        tya
        clc
        adc #ACHAN_REMAIN
        tay
        lda [&q+AQUEUE_CHANS],y
        beq @aqu_channext       ; Already done
        dec a
        sta [&q+AQUEUE_CHANS],y
        bne @aqu_channext
        ; Sound finished
        ldy @aqu_choff
        tya
        clc
        adc #ACHAN_FLAGS
        tay
        lda [&q+AQUEUE_CHANS],y
        and #ACHANF_LOOPING
        bne @aqu_channext       ; Keep looping
        ; Clear channel
        lda #0
        sta [&q+AQUEUE_CHANS],y
        ldy @aqu_choff
        lda #$FFFF
        sta [&q+AQUEUE_CHANS],y
@aqu_channext
        ldy @aqu_choff
        tya
        clc
        adc #ACHAN_SIZE
        tay
        dec @aqu_cnt
        bne @aqu_chanloop
        ; Process queue
@aqu_procqueue
        lda &q+AQUEUE_HEAD
        cmp &q+AQUEUE_TAIL
        beq @aqu_done           ; Queue empty
        ; Get request
        asl a
        sta @aqu_off
        asl a
        asl a
        clc
        adc @aqu_off
        tay
        lda [&q+AQUEUE_QUEUE],y
        sta @aqu_sound
        iny
        iny
        lda [&q+AQUEUE_QUEUE],y
        sta @aqu_pri
        iny
        iny
        lda [&q+AQUEUE_QUEUE],y
        sta @aqu_vol
        iny
        iny
        lda [&q+AQUEUE_QUEUE],y
        sta @aqu_pan
        ; Find channel
        lda &q+AQUEUE_CHANCNT
        sta @aqu_cnt
        ldy #0
        lda #$FFFF
        sta @aqu_bestch
        sta @aqu_bestpri
@aqu_findch
        sty @aqu_choff
        ; Check if free
        lda [&q+AQUEUE_CHANS],y
        cmp #$FFFF
        bne @aqu_chkpri
        ; Free channel found
        tya
        lsr a
        lsr a
        lsr a                   ; /8 = channel index
        sta @aqu_bestch
        bra @aqu_usech
@aqu_chkpri
        ; Check priority
        iny
        iny
        lda [&q+AQUEUE_CHANS],y
        cmp @aqu_pri
        bcs @aqu_findnext       ; Higher or equal priority
        cmp @aqu_bestpri
        bcs @aqu_findnext
        sta @aqu_bestpri
        ldy @aqu_choff
        tya
        lsr a
        lsr a
        lsr a
        sta @aqu_bestch
@aqu_findnext
        ldy @aqu_choff
        tya
        clc
        adc #ACHAN_SIZE
        tay
        dec @aqu_cnt
        bne @aqu_findch
@aqu_usech
        lda @aqu_bestch
        cmp #$FFFF
        beq @aqu_advhead        ; No channel available
        ; Set up channel
        asl a
        asl a
        asl a
        tay
        lda @aqu_sound
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        lda @aqu_pri
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        lda #30                 ; Default duration
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        lda #ACHANF_PLAYING
        sta [&q+AQUEUE_CHANS],y
        ; Call play callback
        lda &q+AQUEUE_PLAYCB+2
        ora &q+AQUEUE_PLAYCB
        beq @aqu_advhead
        ldy @aqu_pan
        ldx @aqu_vol
        lda @aqu_sound
        jsr @aqu_play
@aqu_advhead
        ; Advance head
        lda &q+AQUEUE_HEAD
        inc a
        cmp &q+AQUEUE_SIZE
        bcc @aqu_sethead
        lda #0
@aqu_sethead
        sta &q+AQUEUE_HEAD
        bra @aqu_procqueue
@aqu_done
        bra @aqu_exit
@aqu_play
        jml [&q+AQUEUE_PLAYCB]
@aqu_exit
        bra @aqu_end
@aqu_cnt ds 2
@aqu_choff ds 2
@aqu_off ds 2
@aqu_sound ds 2
@aqu_pri ds 2
@aqu_vol ds 2
@aqu_pan ds 2
@aqu_bestch ds 2
@aqu_bestpri ds 2
@aqu_end
        MEND

;-----------------------------------------------------------
; _AudioQueueSetCallbacks - Set play/stop callbacks
;
; INPUT:
;   &q = queue structure
;   &playcb = play callback (A=sound, X=vol, Y=pan)
;   &stopcb = stop callback (A=channel)
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueueSetCallbacks &q,&playcb,&stopcb
&lab    lda #<&playcb
        sta &q+AQUEUE_PLAYCB
        lda #>&playcb
        sta &q+AQUEUE_PLAYCB+2
        lda #<&stopcb
        sta &q+AQUEUE_STOPCB
        lda #>&stopcb
        sta &q+AQUEUE_STOPCB+2
        MEND

;-----------------------------------------------------------
; _AudioQueueMute - Mute/unmute
;
; INPUT:
;   &q = queue structure
;   A = 1=mute, 0=unmute
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueueMute &q
&lab    cmp #0
        beq @aqm_unmute
        lda &q+AQUEUE_FLAGS
        ora #AQUEUEF_MUTED
        bra @aqm_store
@aqm_unmute
        lda &q+AQUEUE_FLAGS
        and #$FFFF-AQUEUEF_MUTED
@aqm_store
        sta &q+AQUEUE_FLAGS
        MEND

;-----------------------------------------------------------
; _AudioQueueSetVolume - Set master volume
;
; INPUT:
;   &q = queue structure
;   A = volume (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueueSetVolume &q
&lab    sta &q+AQUEUE_MASTERVOL
        MEND

;-----------------------------------------------------------
; _AudioQueueClear - Clear queue and stop all
;
; INPUT:
;   &q = queue structure
;-----------------------------------------------------------
        MACRO
&lab    _AudioQueueClear &q
&lab    stz &q+AQUEUE_HEAD
        stz &q+AQUEUE_TAIL
        ; Clear channels
        lda &q+AQUEUE_CHANCNT
        sta @aqc_cnt
        ldy #0
@aqc_loop
        lda #$FFFF
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        lda #0
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        sta [&q+AQUEUE_CHANS],y
        iny
        iny
        dec @aqc_cnt
        bne @aqc_loop
        bra @aqc_exit
@aqc_cnt ds 2
@aqc_exit
        MEND




