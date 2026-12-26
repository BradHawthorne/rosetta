* Ledger ASM-03: a 63-character label is legal and must assemble.
* An earlier draft of the guard would have rejected it -- refusing correct
* source is a worse failure than the aliasing being fixed.
        LONGA ON
prog    START
LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL ANOP
        LDA   #$1111
        JMP   LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL
        END
