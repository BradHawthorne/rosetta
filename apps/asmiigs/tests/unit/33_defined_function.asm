* Test &DEFINED(symbol) function
* Rosetta extension for checking symbol existence

        ORG $2000

* Define some symbols
DEBUG   EQU 1
VALUE   EQU $42

* Test &DEFINED function
chk1    EQU &DEFINED(DEBUG)     ; Should be 1 (defined)
chk2    EQU &DEFINED(VALUE)     ; Should be 1 (defined)
chk3    EQU &DEFINED(UNDEF)     ; Should be 0 (not defined)

* Use in conditional assembly
        IF &DEFINED(DEBUG)
        LDA #$FF                ; Debug mode
        ELSE
        LDA #$00                ; Release mode
        ENDIF

        RTS

        END
