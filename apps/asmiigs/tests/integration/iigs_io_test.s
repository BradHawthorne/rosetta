; IIgs I/O Test Program
; Tests hardware register access for Phase 4 integration
;
        MACHINE 65816
        LONGA   OFF
        LONGI   OFF

START   CLC
        XCE                     ; Enter native mode
        REP     #$30            ; 16-bit A/X/Y
        LONGA   ON
        LONGI   ON

; =============================================================================
; Keyboard handling
; =============================================================================
KEYWAIT LDA     $C000           ; KBD - Read keyboard
        BPL     KEYWAIT         ; Wait for keypress
        STA     $C010           ; KBDSTRB - Clear keyboard strobe

; =============================================================================
; Speaker click
; =============================================================================
        LDA     $C030           ; SPKR - Toggle speaker

; =============================================================================
; Video mode setup
; =============================================================================
        STA     $C050           ; TXTCLR - Graphics mode
        STA     $C052           ; MIXCLR - Full screen
        STA     $C054           ; LOWSCR - Page 1
        STA     $C057           ; HIRES - Hi-res mode

; =============================================================================
; VBL wait
; =============================================================================
VBLWAIT LDA     $C019           ; VBL - Check vertical blank
        BMI     VBLWAIT         ; Wait for VBL

; =============================================================================
; Toolbox call pattern (Memory Manager - NewHandle)
; =============================================================================
        PEA     $0000           ; Space for result
        PEA     $0000
        PEA     $1000           ; Size (4K)
        PEA     $0000
        PEA     $C005           ; Attributes
        LDX     #$0902          ; NewHandle
        JSL     $E10000         ; Tool dispatch

; =============================================================================
; GS/OS speed control
; =============================================================================
        SEP     #$20            ; 8-bit A
        LONGA   OFF
        LDA     $C036           ; CYAREG - Speed register
        ORA     #$80            ; Set fast mode bit
        STA     $C036           ; Store back

; =============================================================================
; IWM disk access pattern
; =============================================================================
        LDA     $C0E8           ; IWM - Drive off
        LDA     $C0E9           ; IWM - Drive on
        LDA     $C0EC           ; IWM - Q6L
        LDA     $C0EE           ; IWM - Q7L (read mode)

; =============================================================================
; Language card setup
; =============================================================================
        LDA     $C08B           ; LCBANK2 - Read RAM, write RAM, bank 2
        LDA     $C08B           ; Double access for write enable

; =============================================================================
; Return
; =============================================================================
        REP     #$30
        LONGA   ON
        LONGI   ON
        SEC
        XCE                     ; Back to emulation mode
        RTS

        END     START
