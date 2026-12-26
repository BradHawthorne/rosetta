; ============================================================================
; fmt.s — Number and string formatting engine
; ============================================================================
; Shared formatting core used by C printf AND Pascal Write/WriteLn.
; Converts integers, strings, and characters to text output via a callback.
;
; The callback-based design means the same formatter works for:
;   printf  → callback writes to FILE buffer
;   sprintf → callback writes to char buffer
;   WriteLn → callback writes to Pascal Output file
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

; ============================================================================
; _fmt_putchar — Output one character via callback
; Input: A = character, _fmt_cb = callback address, _fmt_ctx = context
; ============================================================================
_fmt_putchar START
        ENTRY

        PHX
        PHY
        LDX _fmt_ctx
        JSL (_fmt_cb)           ; callback(ctx, char)
        PLY
        PLX
        INC _fmt_count
        RTL
        ENDP

; ============================================================================
; _fmt_puts — Output a null-terminated string via callback
; Input: A = string pointer
; ============================================================================
_fmt_puts START
        ENTRY

        STA _sp
        LDY #0
_loop   LDA (_sp),Y
        AND #$00FF
        BEQ _done
        JSL _fmt_putchar
        INY
        BRA _loop
_done   RTL

_sp     DS 2
        ENDP

; ============================================================================
; _fmt_uint16 — Format unsigned 16-bit integer as decimal
; Input: A = value
; ============================================================================
_fmt_uint16 START
        ENTRY

        STA _val
        LDX #0                  ; digit count

; Divide by 10 repeatedly, push digits onto stack
_div10  LDA _val
        BEQ _emit
        STZ _rem
        LDY #16                 ; 16-bit division
_dloop  ASL _val
        ROL _rem
        LDA _rem
        SEC
        SBC #10
        BCC _dskip
        STA _rem
        INC _val
_dskip  DEY
        BNE _dloop
; _val = quotient, _rem = remainder (0-9)
        LDA _rem
        CLC
        ADC #'0'
        PHA
        INX
        BRA _div10

_emit   CPX #0
        BNE _pop
; Value was 0 — output '0'
        LDA #'0'
        JSL _fmt_putchar
        RTL

_pop    PLA
        JSL _fmt_putchar
        DEX
        BNE _pop
        RTL

_val    DS 2
_rem    DS 2
        ENDP

; ============================================================================
; _fmt_int16 — Format signed 16-bit integer as decimal
; Input: A = value (signed)
; ============================================================================
_fmt_int16 START
        ENTRY

        CMP #$8000
        BCC _pos                ; positive if < $8000
; Negative: output '-' then negate
        PHA
        LDA #'-'
        JSL _fmt_putchar
        PLA
        EOR #$FFFF
        INC A                   ; two's complement negate
_pos    JSL _fmt_uint16
        RTL
        ENDP

; ============================================================================
; _fmt_uint32 — Format unsigned 32-bit integer as decimal
; Input: _fmt_val32 (4 bytes) = value
; ============================================================================
_fmt_uint32 START
        ENTRY

        LDX #0                  ; digit count

_div10  LDA _fmt_val32
        ORA _fmt_val32+2
        BEQ _emit
; 32-bit divide by 10
        STZ _rem32
        LDY #32
_dloop  ASL _fmt_val32
        ROL _fmt_val32+2
        ROL _rem32
        LDA _rem32
        SEC
        SBC #10
        BCC _dskip
        STA _rem32
        INC _fmt_val32
_dskip  DEY
        BNE _dloop
        LDA _rem32
        CLC
        ADC #'0'
        PHA
        INX
        BRA _div10

_emit   CPX #0
        BNE _pop
        LDA #'0'
        JSL _fmt_putchar
        RTL
_pop    PLA
        JSL _fmt_putchar
        DEX
        BNE _pop
        RTL

_rem32  DS 2
        ENDP

; ============================================================================
; _fmt_hex16 — Format 16-bit value as hexadecimal
; Input: A = value, X = uppercase flag (0=lower, 1=upper)
; ============================================================================
_fmt_hex16 START
        ENTRY

        STA _val
        STX _upper

; Output 4 hex digits (leading zeros included for %04x style)
        LDA _val
        XBA                     ; high byte first
        LSR A
        LSR A
        LSR A
        LSR A
        AND #$000F
        JSR _hexdig
        LDA _val
        XBA
        AND #$000F
        JSR _hexdig
        LDA _val
        LSR A
        LSR A
        LSR A
        LSR A
        AND #$000F
        JSR _hexdig
        LDA _val
        AND #$000F
        JSR _hexdig
        RTL

_hexdig AND #$000F
        CMP #10
        BCS _letter
        CLC
        ADC #'0'
        JSL _fmt_putchar
        RTS
_letter SEC
        SBC #10
        CLC
        LDX _upper
        BEQ _lower
        ADC #'A'
        JSL _fmt_putchar
        RTS
_lower  ADC #'a'
        JSL _fmt_putchar
        RTS

_val    DS 2
_upper  DS 2
        ENDP

; ============================================================================
; _fmt_char — Output single character
; Input: A = character
; ============================================================================
_fmt_char START
        ENTRY
        AND #$00FF
        JSL _fmt_putchar
        RTL
        ENDP

; ============================================================================
; _fmt_pad — Output N copies of a character
; Input: A = character, X = count
; ============================================================================
_fmt_pad START
        ENTRY

        STA _ch
_loop   CPX #0
        BEQ _done
        LDA _ch
        JSL _fmt_putchar
        DEX
        BRA _loop
_done   RTL

_ch     DS 2
        ENDP

; ============================================================================
; Formatting state (set by printf/sprintf/WriteLn before calling formatters)
; ============================================================================
_fmt_cb     DS 4                ; callback address (long pointer)
_fmt_ctx    DS 2                ; callback context (FILE*, buffer ptr, etc.)
_fmt_count  DS 2                ; characters output so far
_fmt_val32  DS 4                ; 32-bit value scratch

        ENTRY _fmt_cb
        ENTRY _fmt_ctx
        ENTRY _fmt_count
        ENTRY _fmt_val32

        END
