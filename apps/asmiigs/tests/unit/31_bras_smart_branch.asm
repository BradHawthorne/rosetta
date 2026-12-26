* Test BRAS (Smart Branch) directive
* Rosetta extension - auto-selects BRL or JMP based on distance

        ORG $2000

* Simple forward branch (within BRL range)
start   NOP
        BRAS target1      ; Should emit BRL

* Some code
        NOP
        NOP
        NOP

target1 LDA #$42
        RTS

* Backward branch (also within BRL range)
loop    INX
        BRAS loop         ; Should emit BRL (backward)

        END
