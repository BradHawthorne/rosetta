; Test 65GS832 32-bit addressing modes
        MACHINE 65GS832
        LONGA ON
        LONGI ON

start   LDA >$123456        ; 24-bit long (before 32-bit mode)

        WDM #$32            ; Enable 32-bit mode

        LDA >$12345678      ; 32-bit long absolute
        STA >$AABBCCDD,X    ; 32-bit long absolute,X

        WDM #$00            ; Disable 32-bit mode

        LDA >$123456        ; Back to 24-bit long
        RTS
        END
