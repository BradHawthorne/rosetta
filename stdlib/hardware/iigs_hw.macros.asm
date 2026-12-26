;-----------------------------------------------------------
; iigs_hw.macros.asm - Apple IIgs Hardware Access Macros
; Part of the Rosetta Standard Library
;
; Direct hardware register access for games and demos.
; Use these for low-level control bypassing toolbox.
;-----------------------------------------------------------

;-----------------------------------------------------------
; MEGA II REGISTERS (Soft Switches)
;-----------------------------------------------------------

; Keyboard
KBD             equ $C000       ; Keyboard data (read)
KBDSTRB         equ $C010       ; Keyboard strobe (write clears)

; Video switches
TXTCLR          equ $C050       ; Graphics mode
TXTSET          equ $C051       ; Text mode
MIXCLR          equ $C052       ; Full screen
MIXSET          equ $C053       ; Mixed mode (4 lines text)
LOWSCR          equ $C054       ; Page 1
HISCR           equ $C055       ; Page 2
LORES           equ $C056       ; Lo-res graphics
HIRES           equ $C057       ; Hi-res graphics

; 80-column / double hi-res
CLR80VID        equ $C00C       ; Disable 80-column
SET80VID        equ $C00D       ; Enable 80-column
CLR80COL        equ $C000       ; Disable 80STORE
SET80COL        equ $C001       ; Enable 80STORE
RDPAGE2         equ $C01C       ; Read PAGE2 state
RDALTCHAR       equ $C01E       ; Read ALTCHAR state
RD80COL         equ $C01F       ; Read 80COL state

; Annunciators (IIe/IIc compatible)
AN0OFF          equ $C058
AN0ON           equ $C059
AN1OFF          equ $C05A
AN1ON           equ $C05B
AN2OFF          equ $C05C
AN2ON           equ $C05D
AN3OFF          equ $C05E
AN3ON           equ $C05F

; Speaker
SPKR            equ $C030       ; Toggle speaker

; Game I/O
PADDL0          equ $C064       ; Paddle 0
PADDL1          equ $C065       ; Paddle 1
PADDL2          equ $C066       ; Paddle 2
PADDL3          equ $C067       ; Paddle 3
PTRIG           equ $C070       ; Paddle trigger
BUTN0           equ $C061       ; Button 0 (open apple)
BUTN1           equ $C062       ; Button 1 (closed apple)
BUTN2           equ $C063       ; Button 2

;-----------------------------------------------------------
; IIgs-SPECIFIC REGISTERS
;-----------------------------------------------------------

; State register
STATEREG        equ $C068       ; State register

; Shadow register
SHADOW          equ $C035       ; Shadow register
shSHR           equ $08         ; Bit 3: SHR shadowing
shHIRES         equ $10         ; Bit 4: Hires shadowing
shAUX           equ $40         ; Bit 6: Aux HGR shadowing
shTEXT          equ $80         ; Bit 7: Text shadowing

; New video register
NEWVIDEO        equ $C029       ; New video register
nvLINEAR        equ $40         ; Bit 6: Linear mode
nvSHR           equ $80         ; Bit 7: Super hi-res

; Speed register
CYAREG          equ $C036       ; CYA register (speed)

; Slot register
SLOTC3ROM       equ $C02D       ; Slot C3 ROM enable

; Border color
BORDERCOLOR     equ $C034       ; Border color (low nibble)

; Interrupt registers
INTFLAG         equ $C046       ; Interrupt flags
INTENAB         equ $C041       ; Interrupt enable

;-----------------------------------------------------------
; SUPER HI-RES REGISTERS
;-----------------------------------------------------------

SHRBASE         equ $E12000     ; SHR screen base
SHRSCB          equ $E19D00     ; Scan line control bytes
SHRPAL          equ $E19E00     ; Palettes (16 palettes x 16 colors x 2 bytes)

;-----------------------------------------------------------
; DOC (ENSONIQ) SOUND REGISTERS
;-----------------------------------------------------------

SOUNDCTL        equ $C03C       ; Sound control register
SOUNDDATA       equ $C03D       ; Sound data register
SOUNDADRL       equ $C03E       ; Sound address low
SOUNDADRH       equ $C03F       ; Sound address high

;-----------------------------------------------------------
; BASIC HARDWARE ACCESS MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ReadKey - Read keyboard (non-blocking)
;
; OUTPUT:
;   A = key code (bit 7 set if key available)
;   C = set if key available
;-----------------------------------------------------------
        MACRO
&lab    _ReadKey
&lab    lda KBD
        MEND

;-----------------------------------------------------------
; _ClearKey - Clear keyboard strobe
;-----------------------------------------------------------
        MACRO
&lab    _ClearKey
&lab    sta KBDSTRB
        MEND

;-----------------------------------------------------------
; _WaitKey - Wait for keypress
;
; OUTPUT:
;   A = key code (bit 7 cleared)
;-----------------------------------------------------------
        MACRO
&lab    _WaitKey
&lab
@wk     lda KBD
        bpl @wk
        sta KBDSTRB
        and #$7F
        MEND

;-----------------------------------------------------------
; _Click - Click speaker once
;-----------------------------------------------------------
        MACRO
&lab    _Click
&lab    lda SPKR
        MEND

;-----------------------------------------------------------
; _Beep - Simple beep (destroys A, X, Y)
;-----------------------------------------------------------
        MACRO
&lab    _Beep
&lab    ldx #$80
@bplp   lda SPKR
        ldy #$20
@bdly   dey
        bne @bdly
        dex
        bne @bplp
        MEND

;-----------------------------------------------------------
; VIDEO MODE MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _TextMode - Switch to 40-column text mode
;-----------------------------------------------------------
        MACRO
&lab    _TextMode
&lab    sta TXTSET
        sta MIXCLR
        sta LOWSCR
        MEND

;-----------------------------------------------------------
; _GrMode - Switch to lo-res graphics
;-----------------------------------------------------------
        MACRO
&lab    _GrMode
&lab    sta TXTCLR
        sta MIXCLR
        sta LOWSCR
        sta LORES
        MEND

;-----------------------------------------------------------
; _HGRMode - Switch to hi-res graphics page 1
;-----------------------------------------------------------
        MACRO
&lab    _HGRMode
&lab    sta TXTCLR
        sta MIXCLR
        sta LOWSCR
        sta HIRES
        MEND

;-----------------------------------------------------------
; _SHRMode - Switch to super hi-res mode
;
; Enables SHR, disables shadowing for full speed
;-----------------------------------------------------------
        MACRO
&lab    _SHRMode
&lab    sep #$20                ; 8-bit accumulator
        longa off
        lda NEWVIDEO
        ora #nvSHR              ; Enable SHR
        sta NEWVIDEO
        lda SHADOW
        and #$FF-shSHR          ; Disable SHR shadow
        sta SHADOW
        rep #$20                ; Back to 16-bit
        longa on
        MEND

;-----------------------------------------------------------
; _TextModeIIgs - Switch back to text from SHR
;-----------------------------------------------------------
        MACRO
&lab    _TextModeIIgs
&lab    sep #$20
        longa off
        lda NEWVIDEO
        and #$FF-nvSHR          ; Disable SHR
        sta NEWVIDEO
        lda SHADOW
        ora #shSHR+shTEXT       ; Enable shadows
        sta SHADOW
        rep #$20
        longa on
        sta TXTSET
        MEND

;-----------------------------------------------------------
; _SetBorder - Set border color (IIgs)
;
; INPUT:
;   &color = color (0-15)
;-----------------------------------------------------------
        MACRO
&lab    _SetBorder &color
&lab    sep #$20
        longa off
        lda #&color
        sta BORDERCOLOR
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; SPEED CONTROL MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _FastMode - Switch to fast mode (2.8 MHz)
;-----------------------------------------------------------
        MACRO
&lab    _FastMode
&lab    sep #$20
        longa off
        lda CYAREG
        ora #$80                ; Set bit 7 for fast
        sta CYAREG
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SlowMode - Switch to slow mode (1 MHz)
;-----------------------------------------------------------
        MACRO
&lab    _SlowMode
&lab    sep #$20
        longa off
        lda CYAREG
        and #$7F                ; Clear bit 7 for slow
        sta CYAREG
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; SHADOW REGISTER MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ShadowOn - Enable all shadowing
;-----------------------------------------------------------
        MACRO
&lab    _ShadowOn
&lab    sep #$20
        longa off
        lda #$FF
        sta SHADOW
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _ShadowOff - Disable all shadowing (faster)
;-----------------------------------------------------------
        MACRO
&lab    _ShadowOff
&lab    sep #$20
        longa off
        stz SHADOW
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; SUPER HI-RES MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SetSCB - Set scan line control byte
;
; INPUT:
;   &line = line number (0-199)
;   &value = SCB value (palette, mode bits)
;-----------------------------------------------------------
        MACRO
&lab    _SetSCB &line,&value
&lab    sep #$20
        longa off
        lda #&value
        sta >SHRSCB+&line
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SetPalette - Set palette entry
;
; INPUT:
;   &pal = palette number (0-15)
;   &idx = color index (0-15)
;   &color = IIgs color value (0RGB format)
;-----------------------------------------------------------
        MACRO
&lab    _SetPalette &pal,&idx,&color
&lab    lda #&color
        sta >SHRPAL+(&pal*32)+(&idx*2)
        MEND

;-----------------------------------------------------------
; _ClearSHR - Clear SHR screen to color
;
; INPUT:
;   &color = fill byte (color index repeated)
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _ClearSHR &color
&lab    sep #$20
        longa off
        lda #&color
        ldx #0
@cshr   sta >SHRBASE,x
        inx
        cpx #$7D00              ; 32000 bytes
        bne @cshr
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _VBLWait - Wait for vertical blank
;
; Waits for VBL by polling scan line register
;-----------------------------------------------------------
        MACRO
&lab    _VBLWait
&lab    sep #$20
        longa off
@vwt1   lda $C02E               ; Vertical counter
        bpl @vwt1               ; Wait for VBL start
@vwt2   lda $C02E
        bmi @vwt2               ; Wait for VBL end
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; GAME CONTROLLER MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ReadButton0 - Read button 0 (open apple)
;
; OUTPUT:
;   N flag set if button pressed
;-----------------------------------------------------------
        MACRO
&lab    _ReadButton0
&lab    lda BUTN0
        MEND

;-----------------------------------------------------------
; _ReadButton1 - Read button 1 (closed apple)
;
; OUTPUT:
;   N flag set if button pressed
;-----------------------------------------------------------
        MACRO
&lab    _ReadButton1
&lab    lda BUTN1
        MEND

;-----------------------------------------------------------
; _TrigPaddles - Trigger paddle read
;-----------------------------------------------------------
        MACRO
&lab    _TrigPaddles
&lab    lda PTRIG
        MEND

;-----------------------------------------------------------
; _ReadPaddle - Read paddle value
;
; INPUT:
;   &paddle = paddle number (0-3)
;
; OUTPUT:
;   X = paddle value (0-255)
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _ReadPaddle &paddle
&lab    lda PTRIG               ; Trigger
        ldx #0
@rplp   lda PADDL0+&paddle
        bpl @rpdone
        inx
        bne @rplp
@rpdone
        MEND

;-----------------------------------------------------------
; DOC (ENSONIQ 5503) SOUND MACROS
;
; The IIgs has a 32-oscillator Ensoniq DOC chip with 64KB
; of dedicated sound RAM. Direct access bypasses the
; toolbox for low-latency sound effects.
;-----------------------------------------------------------

; DOC GLU registers
DOC_SOUNDCTL    equ $C03C       ; Sound control
DOC_SOUNDDATA   equ $C03D       ; Sound data
DOC_ADDRL       equ $C03E       ; Address low
DOC_ADDRH       equ $C03F       ; Address high

; DOC control register bits
DOC_BUSY        equ $80         ; DOC is busy
DOC_AUTOINC     equ $20         ; Auto-increment address
DOC_RAM         equ $00         ; Access sound RAM
DOC_DOC         equ $40         ; Access DOC registers

; DOC oscillator registers (add oscillator# to base)
DOC_FREQ_LO     equ $00         ; Frequency low (osc * 2)
DOC_FREQ_HI     equ $01         ; Frequency high
DOC_VOL         equ $40         ; Volume
DOC_WAVE_PTR    equ $80         ; Wavetable pointer
DOC_WAVE_SIZE   equ $C0         ; Wavetable size and control

; DOC_WAVE_SIZE control bits
DOC_OSC_HALT    equ $01         ; Halt oscillator
DOC_OSC_MODE    equ $06         ; Mode bits (00=freerun, 01=oneshot, 10=sync, 11=swap)
DOC_OSC_CHAN    equ $70         ; Output channel
DOC_SIZE_MASK   equ $07         ; Wavetable size (3 bits from bits 3-5)

;-----------------------------------------------------------
; _DOCInit - Initialize DOC chip
;
; Resets all oscillators to stopped state.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _DOCInit
&lab    sep #$20
        longa off
        ; Stop all 32 oscillators
        ldx #31
@di_loop
        ; Set oscillator address
        lda #DOC_WAVE_SIZE
        clc
        adc #0                  ; Osc number in low bits
        stx @di_osc
        ora @di_osc
        sta DOC_ADDRH
        stz DOC_ADDRL
        ; Select DOC registers
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        ; Halt oscillator
        lda #DOC_OSC_HALT
        sta DOC_SOUNDDATA
        dex
        bpl @di_loop
        rep #$20
        longa on
        bra @di_exit
@di_osc ds 1
@di_exit
        MEND

;-----------------------------------------------------------
; _DOCSetOsc - Configure oscillator
;
; INPUT:
;   &osc = oscillator number (0-31)
;   &freq = frequency value (16-bit)
;   &vol = volume (0-255)
;   &ptr = wavetable pointer (page in DOC RAM)
;   &size = wavetable size code (0=256, 1=512, ..., 7=32768)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DOCSetOsc &osc,&freq,&vol,&ptr,&size
&lab    sep #$20
        longa off
        ; Select DOC registers
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        ; Set frequency low
        lda #DOC_FREQ_LO+(&osc*2)
        sta DOC_ADDRH
        stz DOC_ADDRL
        lda #<&freq
        sta DOC_SOUNDDATA
        ; Set frequency high
        lda #DOC_FREQ_HI+(&osc*2)
        sta DOC_ADDRH
        lda #>&freq
        sta DOC_SOUNDDATA
        ; Set volume
        lda #DOC_VOL+&osc
        sta DOC_ADDRH
        lda #&vol
        sta DOC_SOUNDDATA
        ; Set wavetable pointer
        lda #DOC_WAVE_PTR+&osc
        sta DOC_ADDRH
        lda #&ptr
        sta DOC_SOUNDDATA
        ; Set size and keep halted
        lda #DOC_WAVE_SIZE+&osc
        sta DOC_ADDRH
        lda #(&size<<3)+DOC_OSC_HALT
        sta DOC_SOUNDDATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _DOCPlayOsc - Start oscillator playing
;
; INPUT:
;   &osc = oscillator number (0-31)
;   &mode = mode (0=freerun, 1=oneshot, 2=sync, 3=swap)
;   &size = wavetable size code
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DOCPlayOsc &osc,&mode,&size
&lab    sep #$20
        longa off
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        lda #DOC_WAVE_SIZE+&osc
        sta DOC_ADDRH
        stz DOC_ADDRL
        ; Clear halt bit, set mode and size
        lda #((&size<<3)+(&mode<<1))
        sta DOC_SOUNDDATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _DOCStopOsc - Stop oscillator
;
; INPUT:
;   &osc = oscillator number (0-31)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DOCStopOsc &osc
&lab    sep #$20
        longa off
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        lda #DOC_WAVE_SIZE+&osc
        sta DOC_ADDRH
        stz DOC_ADDRL
        lda #DOC_OSC_HALT
        sta DOC_SOUNDDATA
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _DOCSetVolume - Set oscillator volume
;
; INPUT:
;   &osc = oscillator number (0-31)
;   A = volume (0-255)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DOCSetVolume &osc
&lab    sta @dsv_vol
        sep #$20
        longa off
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        lda #DOC_VOL+&osc
        sta DOC_ADDRH
        stz DOC_ADDRL
        lda @dsv_vol
        sta DOC_SOUNDDATA
        rep #$20
        longa on
        bra @dsv_exit
@dsv_vol ds 2
@dsv_exit
        MEND

;-----------------------------------------------------------
; _DOCSetFreq - Set oscillator frequency
;
; INPUT:
;   &osc = oscillator number (0-31)
;   A = frequency (16-bit)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DOCSetFreq &osc
&lab    sta @dsf_freq
        sep #$20
        longa off
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        ; Low byte
        lda #DOC_FREQ_LO+(&osc*2)
        sta DOC_ADDRH
        stz DOC_ADDRL
        lda @dsf_freq
        sta DOC_SOUNDDATA
        ; High byte
        lda #DOC_FREQ_HI+(&osc*2)
        sta DOC_ADDRH
        lda @dsf_freq+1
        sta DOC_SOUNDDATA
        rep #$20
        longa on
        bra @dsf_exit
@dsf_freq ds 2
@dsf_exit
        MEND

;-----------------------------------------------------------
; _DOCLoadWave - Load waveform to DOC RAM
;
; INPUT:
;   &src = source data pointer
;   &page = DOC RAM page (0-255, each page = 256 bytes)
;   &len = length in bytes (must be power of 2)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _DOCLoadWave &src,&page,&len
&lab    sep #$20
        longa off
        ; Set address to DOC RAM page
        lda #DOC_RAM+DOC_AUTOINC
        sta DOC_SOUNDCTL
        lda #&page
        sta DOC_ADDRH
        stz DOC_ADDRL
        ; Copy data
        ldy #0
@dlw_loop
        cpy #&len
        bcs @dlw_done
        lda &src,y
        sta DOC_SOUNDDATA
        iny
        bra @dlw_loop
@dlw_done
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _DOCPlayNote - Quick note playback
;
; INPUT:
;   &osc = oscillator number (0-31)
;   &freq = frequency
;   &vol = volume
;
; Assumes wavetable already loaded. Plays in freerun mode.
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DOCPlayNote &osc,&freq,&vol
&lab    sep #$20
        longa off
        lda #DOC_DOC
        sta DOC_SOUNDCTL
        ; Set frequency
        lda #DOC_FREQ_LO+(&osc*2)
        sta DOC_ADDRH
        stz DOC_ADDRL
        lda #<&freq
        sta DOC_SOUNDDATA
        lda #DOC_FREQ_HI+(&osc*2)
        sta DOC_ADDRH
        lda #>&freq
        sta DOC_SOUNDDATA
        ; Set volume
        lda #DOC_VOL+&osc
        sta DOC_ADDRH
        lda #&vol
        sta DOC_SOUNDDATA
        ; Start oscillator (freerun mode)
        lda #DOC_WAVE_SIZE+&osc
        sta DOC_ADDRH
        lda #$00                ; Freerun, no halt
        sta DOC_SOUNDDATA
        rep #$20
        longa on
        MEND


