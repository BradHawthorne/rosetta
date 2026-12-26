; Comprehensive 65GS832 32-bit mode test
; Tests: immediates, long addressing, indirect long
        MACHINE 65GS832
        LONGA   ON
        LONGI   ON

;---------------------------------------
; 16-bit mode (before WDM #$32)
;---------------------------------------
        LDA     #$1234          ; 16-bit immediate
        LDX     #$5678          ; 16-bit immediate
        LDY     #$9ABC          ; 16-bit immediate
        LDA     >$123456        ; 24-bit long absolute
        STA     >$ABCDEF,X      ; 24-bit long absolute,X
        JML     [$1234]         ; 24-bit indirect long

;---------------------------------------
; Enable 32-bit mode
;---------------------------------------
        WDM     #$32

;---------------------------------------
; 32-bit mode (after WDM #$32)
;---------------------------------------
        ; 32-bit immediates
        LDA     #$12345678      ; 32-bit immediate A
        LDX     #$AABBCCDD      ; 32-bit immediate X
        LDY     #$11223344      ; 32-bit immediate Y

        ; 32-bit long addressing
        LDA     >$12345678      ; 32-bit long absolute
        STA     >$AABBCCDD,X    ; 32-bit long absolute,X

        ; 32-bit indirect long
        JML     [$12345678]     ; 32-bit indirect long

;---------------------------------------
; Disable 32-bit mode
;---------------------------------------
        WDM     #$00

;---------------------------------------
; Back to 16-bit mode
;---------------------------------------
        LDA     #$DEAD          ; 16-bit immediate
        LDA     >$COFFEE        ; 24-bit long absolute
        JML     [$BEEF]         ; 24-bit indirect long

        RTS
        END
