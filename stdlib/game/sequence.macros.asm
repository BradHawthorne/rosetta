;-----------------------------------------------------------
; sequence.macros.asm - Audio Sequence Player
; Part of the Rosetta Standard Library
;
; Provides simple sequenced audio for games:
; - Note playback with DOC
; - Simple song format
; - Multiple channels
; - SFX priority
;-----------------------------------------------------------

;-----------------------------------------------------------
; SEQUENCE FORMAT
;
; Each event is 4 bytes:
;   Byte 0: Command (or note number 0-127)
;   Byte 1: Parameter 1 (velocity for notes)
;   Byte 2: Parameter 2 (duration for notes)
;   Byte 3: Reserved
;
; Commands (high bit set):
;   $80 = End of sequence
;   $81 = Set tempo (param = BPM)
;   $82 = Rest (param = duration)
;   $83 = Loop start
;   $84 = Loop end (param = count, 0=infinite)
;   $85 = Set instrument
;-----------------------------------------------------------

SEQ_END         equ $80
SEQ_TEMPO       equ $81
SEQ_REST        equ $82
SEQ_LOOPSTART   equ $83
SEQ_LOOPEND     equ $84
SEQ_INSTRUMENT  equ $85

SEQ_EVENT_SIZE  equ 4

;-----------------------------------------------------------
; SEQUENCE PLAYER STATE
;
;   +0: Sequence pointer (long)
;   +4: Current position (word, event index)
;   +6: Wait counter (frames until next event)
;   +8: Tempo (BPM)
;  +10: Oscillator base (first osc for this channel)
;  +12: Current instrument
;  +14: Loop position (for SEQ_LOOPSTART)
;  +16: Loop count
;  +18: Flags
;-----------------------------------------------------------

SEQP_DATA       equ 0
SEQP_POS        equ 4
SEQP_WAIT       equ 6
SEQP_TEMPO      equ 8
SEQP_OSC        equ 10
SEQP_INSTR      equ 12
SEQP_LOOPPOS    equ 14
SEQP_LOOPCNT    equ 16
SEQP_FLAGS      equ 18
SEQP_SIZE       equ 20

; Player flags
SEQF_PLAYING    equ $0001
SEQF_LOOPING    equ $0002
SEQF_PAUSED     equ $0004

;-----------------------------------------------------------
; NOTE FREQUENCY TABLE
; MIDI note numbers to DOC frequency values (partial)
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SeqInit - Initialize sequence player
;
; INPUT:
;   &player = player structure
;   &osc = base oscillator number (0-30)
;-----------------------------------------------------------
        MACRO
&lab    _SeqInit &player,&osc
&lab    stz &player+SEQP_DATA
        stz &player+SEQP_DATA+2
        stz &player+SEQP_POS
        stz &player+SEQP_WAIT
        lda #120                ; Default tempo
        sta &player+SEQP_TEMPO
        lda #&osc
        sta &player+SEQP_OSC
        stz &player+SEQP_INSTR
        stz &player+SEQP_LOOPPOS
        stz &player+SEQP_LOOPCNT
        stz &player+SEQP_FLAGS
        MEND

;-----------------------------------------------------------
; _SeqPlay - Start playing a sequence
;
; INPUT:
;   &player = player structure
;   &seq = sequence data pointer
;-----------------------------------------------------------
        MACRO
&lab    _SeqPlay &player,&seq
&lab    lda #<&seq
        sta &player+SEQP_DATA
        lda #>&seq
        sta &player+SEQP_DATA+2
        stz &player+SEQP_POS
        stz &player+SEQP_WAIT
        lda #SEQF_PLAYING
        sta &player+SEQP_FLAGS
        MEND

;-----------------------------------------------------------
; _SeqStop - Stop playback
;
; INPUT:
;   &player = player structure
;-----------------------------------------------------------
        MACRO
&lab    _SeqStop &player
&lab    stz &player+SEQP_FLAGS
        ; Stop oscillator
        lda &player+SEQP_OSC
        _SFXStop
        MEND

;-----------------------------------------------------------
; _SeqPause - Pause/unpause playback
;
; INPUT:
;   &player = player structure
;-----------------------------------------------------------
        MACRO
&lab    _SeqPause &player
&lab    lda &player+SEQP_FLAGS
        eor #SEQF_PAUSED
        sta &player+SEQP_FLAGS
        MEND

;-----------------------------------------------------------
; _SeqUpdate - Update sequence player (call per frame)
;
; INPUT:
;   &player = player structure
;
; Processes events and plays notes.
;-----------------------------------------------------------
        MACRO
&lab    _SeqUpdate &player
&lab    ; Check if playing
        lda &player+SEQP_FLAGS
        and #SEQF_PLAYING
        beq @su_done
        lda &player+SEQP_FLAGS
        and #SEQF_PAUSED
        bne @su_done
        ; Check wait counter
        lda &player+SEQP_WAIT
        beq @su_event
        dec a
        sta &player+SEQP_WAIT
        bra @su_done
@su_event
        ; Process next event
        ; Calculate event address: data + pos * 4
        lda &player+SEQP_POS
        asl a
        asl a                   ; *4
        sta @su_off
        ; Get command byte
        tay
        lda [&player+SEQP_DATA],y
        and #$FF
        sta @su_cmd
        ; Check for command vs note
        cmp #$80
        bcs @su_command
        ; It's a note - play it
        ; Get velocity
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        sta @su_vel
        ; Get duration
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        sta @su_dur
        ; Calculate frequency from note
        ; Simplified: note * 8 (not accurate, but functional)
        lda @su_cmd
        asl a
        asl a
        asl a
        tax                     ; Frequency in X
        ; Set volume from velocity
        lda @su_vel
        asl a                   ; Scale to 0-255
        tay
        ; Play note
        lda &player+SEQP_OSC
        _SFXSetFreq
        lda &player+SEQP_OSC
        tyx
        _SFXSetVolume
        ; Set wait to duration
        lda @su_dur
        sta &player+SEQP_WAIT
        ; Advance position
        inc &player+SEQP_POS
        bra @su_done
@su_command
        ; Handle command
        lda @su_cmd
        cmp #SEQ_END
        beq @su_end
        cmp #SEQ_TEMPO
        beq @su_tempo
        cmp #SEQ_REST
        beq @su_rest
        cmp #SEQ_LOOPSTART
        beq @su_loopst
        cmp #SEQ_LOOPEND
        beq @su_loopen
        cmp #SEQ_INSTRUMENT
        beq @su_instr
        ; Unknown command, skip
        inc &player+SEQP_POS
        bra @su_event
@su_end
        ; Check if looping
        lda &player+SEQP_FLAGS
        and #SEQF_LOOPING
        beq @su_stop
        ; Restart from beginning
        stz &player+SEQP_POS
        bra @su_event
@su_stop
        ; Stop playback
        lda &player+SEQP_FLAGS
        and #$FFFF-SEQF_PLAYING
        sta &player+SEQP_FLAGS
        bra @su_done
@su_tempo
        ; Get tempo value
        ldy @su_off
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        sta &player+SEQP_TEMPO
        inc &player+SEQP_POS
        bra @su_event
@su_rest
        ; Get rest duration
        ldy @su_off
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        sta &player+SEQP_WAIT
        ; Stop current note
        lda &player+SEQP_OSC
        _SFXStop
        inc &player+SEQP_POS
        bra @su_done
@su_loopst
        ; Save loop position
        lda &player+SEQP_POS
        sta &player+SEQP_LOOPPOS
        inc &player+SEQP_POS
        bra @su_event
@su_loopen
        ; Check loop count
        ldy @su_off
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        beq @su_infloop         ; 0 = infinite
        ; Decrement loop counter
        lda &player+SEQP_LOOPCNT
        beq @su_startloop
        dec a
        sta &player+SEQP_LOOPCNT
        beq @su_loopdn          ; Loop finished
        ; Continue loop
        lda &player+SEQP_LOOPPOS
        sta &player+SEQP_POS
        bra @su_event
@su_startloop
        ; Start new loop
        ldy @su_off
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        sta &player+SEQP_LOOPCNT
        lda &player+SEQP_LOOPPOS
        sta &player+SEQP_POS
        bra @su_event
@su_loopdn
        ; Loop done
        inc &player+SEQP_POS
        bra @su_event
@su_infloop
        ; Infinite loop
        lda &player+SEQP_LOOPPOS
        sta &player+SEQP_POS
        bra @su_event
@su_instr
        ; Set instrument
        ldy @su_off
        iny
        lda [&player+SEQP_DATA],y
        and #$FF
        sta &player+SEQP_INSTR
        inc &player+SEQP_POS
        bra @su_event
@su_done
        bra @su_exit
@su_off ds 2
@su_cmd ds 2
@su_vel ds 2
@su_dur ds 2
@su_exit
        MEND

;-----------------------------------------------------------
; _SeqIsPlaying - Check if sequence is playing
;
; INPUT:
;   &player = player structure
;
; OUTPUT:
;   Z = clear if playing
;-----------------------------------------------------------
        MACRO
&lab    _SeqIsPlaying &player
&lab    lda &player+SEQP_FLAGS
        and #SEQF_PLAYING
        MEND

;-----------------------------------------------------------
; _SeqSetLooping - Enable/disable looping
;
; INPUT:
;   &player = player structure
;   A = 1 to enable, 0 to disable
;-----------------------------------------------------------
        MACRO
&lab    _SeqSetLooping &player
&lab    beq @ssl_off
        lda &player+SEQP_FLAGS
        ora #SEQF_LOOPING
        sta &player+SEQP_FLAGS
        bra @ssl_done
@ssl_off
        lda &player+SEQP_FLAGS
        and #$FFFF-SEQF_LOOPING
        sta &player+SEQP_FLAGS
@ssl_done
        MEND

;-----------------------------------------------------------
; SEQUENCE DATA MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SeqNote - Define a note event
;
; INPUT:
;   &note = MIDI note number (0-127)
;   &vel = velocity (0-127)
;   &dur = duration in ticks
;-----------------------------------------------------------
        MACRO
&lab    _SeqNote &note,&vel,&dur
&lab    dc.b &note,&vel,&dur,0
        MEND

;-----------------------------------------------------------
; _SeqRest - Define a rest event
;
; INPUT:
;   &dur = duration in ticks
;-----------------------------------------------------------
        MACRO
&lab    _SeqRest &dur
&lab    dc.b SEQ_REST,&dur,0,0
        MEND

;-----------------------------------------------------------
; _SeqTempo - Change tempo
;
; INPUT:
;   &bpm = beats per minute
;-----------------------------------------------------------
        MACRO
&lab    _SeqTempo &bpm
&lab    dc.b SEQ_TEMPO,&bpm,0,0
        MEND

;-----------------------------------------------------------
; _SeqLoopStart - Mark loop start
;-----------------------------------------------------------
        MACRO
&lab    _SeqLoopStart
&lab    dc.b SEQ_LOOPSTART,0,0,0
        MEND

;-----------------------------------------------------------
; _SeqLoopEnd - Mark loop end
;
; INPUT:
;   &count = loop count (0 = infinite)
;-----------------------------------------------------------
        MACRO
&lab    _SeqLoopEnd &count
&lab    dc.b SEQ_LOOPEND,&count,0,0
        MEND

;-----------------------------------------------------------
; _SeqInstrument - Change instrument
;
; INPUT:
;   &instr = instrument number
;-----------------------------------------------------------
        MACRO
&lab    _SeqInstrument &instr
&lab    dc.b SEQ_INSTRUMENT,&instr,0,0
        MEND

;-----------------------------------------------------------
; _SeqEnd - End of sequence marker
;-----------------------------------------------------------
        MACRO
&lab    _SeqEnd
&lab    dc.b SEQ_END,0,0,0
        MEND


