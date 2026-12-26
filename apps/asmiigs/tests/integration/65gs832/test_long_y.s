; Test 65GS832 long,Y addressing mode
; Uses WDM prefix encoding: 0x42 + abs,Y opcode + 3/4 byte address
        MACHINE 65GS832
        LONGA   ON
        LONGI   ON

; 24-bit long,Y (before 32-bit mode)
        LDA     >$123456,Y      ; Long absolute,Y

        WDM     #$32            ; Enable 32-bit mode

; 32-bit long,Y
        LDA     >$12345678,Y    ; 32-bit long absolute,Y
        STA     >$AABBCCDD,Y    ; 32-bit store long,Y
        ORA     >$11223344,Y    ; 32-bit ORA long,Y
        AND     >$55667788,Y    ; 32-bit AND long,Y

        WDM     #$00            ; Disable 32-bit mode

; Back to 24-bit
        LDA     >$C0FFEE,Y      ; 24-bit long,Y
        RTS
        END
