;-----------------------------------------------------------
; sound.macros.asm - Game Sound Effects Macros
; Part of the Rosetta Standard Library
;
; Provides direct DOC (Ensoniq) chip access for fast
; game sound effects, bypassing the Sound Tools for speed.
;
; The Ensoniq DOC has 32 oscillators that can be used for
; PCM playback or waveform synthesis.
;-----------------------------------------------------------

;-----------------------------------------------------------
; DOC REGISTER ADDRESSES
;-----------------------------------------------------------

DOC_DATA        equ $C03C       ; Data register
DOC_ADDR        equ $C03D       ; Address register (low)
DOC_ADDRL       equ $C03D       ; Address low
DOC_ADDRH       equ $C03E       ; Address high + control

; Control bits for DOC_ADDRH
DOC_AUTOINCR    equ $20         ; Auto-increment address
DOC_RAM         equ $40         ; Access RAM (vs registers)

; DOC Register offsets (per oscillator)
; Registers $00-$1F are oscillator 0, $20-$3F are osc 1, etc.
DOC_FREQ_LO     equ $00         ; Frequency low byte
DOC_FREQ_HI     equ $20         ; Frequency high byte
DOC_VOLUME      equ $40         ; Volume (0-255)
DOC_WAVEDATA    equ $60         ; Waveform data pointer
DOC_WAVETABLE   equ $80         ; Wavetable size + resolution
DOC_CONTROL     equ $A0         ; Control register
DOC_TABLESIZE   equ $C0         ; Table size

; Control register bits
CTRL_HALT       equ $01         ; Halt oscillator
CTRL_MODE       equ $06         ; Mode bits (00=free, 01=oneshot, 10=sync, 11=swap)
CTRL_CHANNELSEL equ $10         ; Channel select (left/right)
CTRL_INTERRUPT  equ $08         ; Generate interrupt

; Mode values
MODE_FREERUN    equ $00         ; Free-running
MODE_ONESHOT    equ $02         ; One-shot (halt at end)
MODE_SYNC       equ $04         ; Sync mode
MODE_SWAP       equ $06         ; Swap mode

;-----------------------------------------------------------
; SOUND EFFECT STRUCTURE
;
;   +0: Waveform data pointer (long, in DOC RAM)
;   +4: Waveform size (word, in bytes)
;   +6: Base frequency (word)
;   +8: Volume (word, 0-255)
;  +10: Flags (word)
;-----------------------------------------------------------

SFX_WAVE        equ 0
SFX_SIZE        equ 4
SFX_FREQ        equ 6
SFX_VOLUME      equ 8
SFX_FLAGS       equ 10
SFX_STRUCTSIZE  equ 12

;-----------------------------------------------------------
; _DOCInit - Initialize DOC chip
;
; Halts all oscillators and prepares for sound playback.
;-----------------------------------------------------------
        MACRO
&lab    _DOCInit
&lab    ; Access DOC registers
        sep #$20
        longa off
        ; Halt all 32 oscillators
        ldx #0
@di_lp  txa
        clc
        adc #DOC_CONTROL        ; Control register for osc X
        sta DOC_ADDRL
        lda #0                  ; No RAM bit = registers
        sta DOC_ADDRH
        lda #CTRL_HALT          ; Halt
        sta DOC_DATA
        inx
        cpx #32
        bcc @di_lp
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _DOCWriteReg - Write to DOC register
;
; INPUT:
;   A = register address (8-bit)
;   X = value (8-bit)
;-----------------------------------------------------------
        MACRO
&lab    _DOCWriteReg
&lab    sep #$20
        longa off
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        txa
        sta DOC_DATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _DOCReadReg - Read from DOC register
;
; INPUT:
;   A = register address (8-bit)
;
; OUTPUT:
;   A = value (low byte only)
;-----------------------------------------------------------
        MACRO
&lab    _DOCReadReg
&lab    sep #$20
        longa off
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda DOC_DATA
        rep #$20
        longa on
        and #$FF
        MEND

;-----------------------------------------------------------
; _DOCWriteRAM - Write data to DOC RAM
;
; INPUT:
;   &src = source data pointer (in main memory)
;   &dst = destination address in DOC RAM (0-$FFFF)
;   &len = length in bytes
;-----------------------------------------------------------
        MACRO
&lab    _DOCWriteRAM &src,&dst,&len
&lab    ; Set address with auto-increment
        sep #$20
        longa off
        lda #<&dst
        sta DOC_ADDRL
        lda #>&dst
        ora #DOC_RAM+DOC_AUTOINCR
        sta DOC_ADDRH
        ; Copy data
        ldy #0
@dwr_lp cpy &len
        bcs @dwr_done
        lda &src,y
        sta DOC_DATA
        iny
        bra @dwr_lp
@dwr_done
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SFXPlay - Play a sound effect
;
; INPUT:
;   &sfx = sound effect structure
;   A = oscillator number (0-31)
;
; Starts playback immediately using the specified oscillator.
;-----------------------------------------------------------
        MACRO
&lab    _SFXPlay &sfx
&lab    sta @sp_osc
        ; Set frequency low
        sep #$20
        longa off
        lda @sp_osc
        clc
        adc #DOC_FREQ_LO
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda &sfx+SFX_FREQ
        sta DOC_DATA
        ; Set frequency high
        lda @sp_osc
        clc
        adc #DOC_FREQ_HI
        sta DOC_ADDRL
        lda &sfx+SFX_FREQ+1
        sta DOC_DATA
        ; Set volume
        lda @sp_osc
        clc
        adc #DOC_VOLUME
        sta DOC_ADDRL
        lda &sfx+SFX_VOLUME
        sta DOC_DATA
        ; Set waveform pointer
        lda @sp_osc
        clc
        adc #DOC_WAVEDATA
        sta DOC_ADDRL
        lda &sfx+SFX_WAVE
        sta DOC_DATA
        ; Set table size
        lda @sp_osc
        clc
        adc #DOC_TABLESIZE
        sta DOC_ADDRL
        lda &sfx+SFX_SIZE
        ; Convert size to table size register format
        ; (simplified - assumes power of 2)
        sta DOC_DATA
        ; Start playback (one-shot mode)
        lda @sp_osc
        clc
        adc #DOC_CONTROL
        sta DOC_ADDRL
        lda #MODE_ONESHOT       ; One-shot, not halted
        sta DOC_DATA
        rep #$20
        longa on
        bra @sp_done
@sp_osc ds 2
@sp_done
        MEND

;-----------------------------------------------------------
; _SFXStop - Stop a sound effect
;
; INPUT:
;   A = oscillator number (0-31)
;-----------------------------------------------------------
        MACRO
&lab    _SFXStop
&lab    sep #$20
        longa off
        clc
        adc #DOC_CONTROL
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda #CTRL_HALT
        sta DOC_DATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SFXSetVolume - Set oscillator volume
;
; INPUT:
;   A = oscillator number
;   X = volume (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _SFXSetVolume
&lab    sep #$20
        longa off
        clc
        adc #DOC_VOLUME
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        txa
        sta DOC_DATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SFXSetFreq - Set oscillator frequency
;
; INPUT:
;   A = oscillator number
;   X = frequency (16-bit)
;-----------------------------------------------------------
        MACRO
&lab    _SFXSetFreq
&lab    sep #$20
        longa off
        pha
        clc
        adc #DOC_FREQ_LO
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        txa
        sta DOC_DATA
        pla
        clc
        adc #DOC_FREQ_HI
        sta DOC_ADDRL
        txa
        xba                     ; Get high byte
        sta DOC_DATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; SIMPLE SOUND GENERATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Beep - Generate simple beep
;
; INPUT:
;   &freq = frequency value (higher = higher pitch)
;   &duration = duration in frames (approx)
;
; Uses oscillator 0.
;-----------------------------------------------------------
        MACRO
&lab    _Beep &freq,&duration
&lab    ; Generate square wave in DOC RAM at $0000
        sep #$20
        longa off
        lda #0
        sta DOC_ADDRL
        lda #DOC_RAM+DOC_AUTOINCR
        sta DOC_ADDRH
        ; Write simple square wave (256 bytes)
        ldx #0
@bp_wav lda #$00                ; Low
        cpx #128
        bcc @bp_wlo
        lda #$7F                ; High
@bp_wlo sta DOC_DATA
        inx
        bne @bp_wav
        ; Set up oscillator 0
        lda #DOC_FREQ_LO
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda #<&freq
        sta DOC_DATA
        lda #DOC_FREQ_HI
        sta DOC_ADDRL
        lda #>&freq
        sta DOC_DATA
        lda #DOC_VOLUME
        sta DOC_ADDRL
        lda #$80                ; Half volume
        sta DOC_DATA
        lda #DOC_WAVEDATA
        sta DOC_ADDRL
        lda #0                  ; Wave at $0000
        sta DOC_DATA
        lda #DOC_TABLESIZE
        sta DOC_ADDRL
        lda #$07                ; 256 bytes
        sta DOC_DATA
        lda #DOC_CONTROL
        sta DOC_ADDRL
        lda #MODE_FREERUN       ; Start
        sta DOC_DATA
        rep #$20
        longa on
        ; Wait for duration
        lda #&duration
        sta @bp_dur
@bp_wait
        ; Simple delay (wait for VBL)
        lda $C019
@bp_vbl bit $C019
        bpl @bp_vbl
@bp_vb2 bit $C019
        bmi @bp_vb2
        dec @bp_dur
        bne @bp_wait
        ; Stop
        sep #$20
        longa off
        lda #DOC_CONTROL
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda #CTRL_HALT
        sta DOC_DATA
        rep #$20
        longa on
        bra @bp_done
@bp_dur ds 2
@bp_done
        MEND

;-----------------------------------------------------------
; _Noise - Generate noise burst
;
; INPUT:
;   &duration = duration in frames
;
; Uses oscillator 1.
;-----------------------------------------------------------
        MACRO
&lab    _Noise &duration
&lab    ; Generate noise in DOC RAM at $0100
        sep #$20
        longa off
        lda #0
        sta DOC_ADDRL
        lda #$01+DOC_RAM+DOC_AUTOINCR
        sta DOC_ADDRH
        ; Write random noise (256 bytes)
        ldx #0
@ns_wav _Rand16XOR
        sep #$20
        longa off
        sta DOC_DATA
        inx
        bne @ns_wav
        ; Set up oscillator 1
        lda #DOC_FREQ_LO+1
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda #$FF                ; High frequency
        sta DOC_DATA
        lda #DOC_FREQ_HI+1
        sta DOC_ADDRL
        lda #$0F
        sta DOC_DATA
        lda #DOC_VOLUME+1
        sta DOC_ADDRL
        lda #$60
        sta DOC_DATA
        lda #DOC_WAVEDATA+1
        sta DOC_ADDRL
        lda #$01                ; Wave at $0100
        sta DOC_DATA
        lda #DOC_TABLESIZE+1
        sta DOC_ADDRL
        lda #$07
        sta DOC_DATA
        lda #DOC_CONTROL+1
        sta DOC_ADDRL
        lda #MODE_FREERUN
        sta DOC_DATA
        rep #$20
        longa on
        ; Wait
        lda #&duration
        sta @ns_dur
@ns_wait
        lda $C019
@ns_vbl bit $C019
        bpl @ns_vbl
@ns_vb2 bit $C019
        bmi @ns_vb2
        dec @ns_dur
        bne @ns_wait
        ; Stop
        sep #$20
        longa off
        lda #DOC_CONTROL+1
        sta DOC_ADDRL
        lda #0
        sta DOC_ADDRH
        lda #CTRL_HALT
        sta DOC_DATA
        rep #$20
        longa on
        bra @ns_done
@ns_dur ds 2
@ns_done
        MEND


