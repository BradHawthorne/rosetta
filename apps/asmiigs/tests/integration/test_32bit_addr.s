; test_32bit_addr.s - Test EXT32 32-bit addressing modes
        MACHINE EXT32
        LONGA   ON
        LONGI   ON

; Start in 24-bit mode
start:
        CLC
        XCE                     ; Enter native mode
        REP     #$30            ; 16-bit A and X/Y

; 24-bit long addressing (before 32-bit mode)
        LDA     >$123456        ; Should be 4 bytes: AF 56 34 12
        STA     >$ABCDEF,X      ; Should be 4 bytes: 9F EF CD AB

; Enable 32-bit mode
        WDM     #$32            ; 32-bit mode on

; 32-bit long addressing
        LDA     >$12345678      ; Should be 5 bytes: AF 78 56 34 12
        STA     >$AABBCCDD,X    ; Should be 5 bytes: 9F DD CC BB AA
        JML     [$12340000]     ; 32-bit indirect long

; Disable 32-bit mode
        WDM     #$00            ; 32-bit mode off

; Back to 24-bit
        LDA     >$123456        ; Should be 4 bytes again

        RTS
        END
