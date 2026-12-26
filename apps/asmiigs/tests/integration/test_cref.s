; Test: --cref symbol cross-reference listing
        MACHINE 65816
        LONGA OFF
        LONGI OFF

COUNTER EQU $10
LIMIT   EQU $20

        ORG $8000

Start   LDA COUNTER
        CMP LIMIT
        BNE Skip
        LDA COUNTER
        STA LIMIT
Skip    RTS
