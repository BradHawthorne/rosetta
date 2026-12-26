        longa on
        longi on

; A template always has an operand: MPW 3.0 Assembler Reference p. 76.  An
; operandless `Layout record` is a data module (storage), not a template, and a
; template body is DS/ORG/ALIGN/EQU/SET (same page), so its fields use DS.
Layout  record 0
first   ds.w 1
second  ds.l 1
third   ds.b 1
        endr

Positioned record 0
        org $20
value   ds.b 1
marker  equ *
        endr

main    proc
Alias~Value equ $34
        with Layout
        lda first
        ldx second
        lda Layout.third
        with Positioned
        lda value
        lda marker
        lda Positioned.marker
        lda Alias~Value
        endp
