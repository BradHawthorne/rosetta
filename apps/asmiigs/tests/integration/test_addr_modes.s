; Test: Comprehensive addressing mode coverage
; Exercises: All 65816 addressing modes in native 16-bit
            CLC
            XCE
            REP   #$30
            LONGA ON
            LONGI ON
; Immediate
            LDA   #$ABCD
            LDX   #$1234
            LDY   #$5678
; Direct page
            LDA   $10
            STA   $20
            LDX   $30
            STX   $40
; Direct page indexed
            LDA   $10,X
            STA   $20,X
            LDX   $30,Y
            LDY   $40,X
; Absolute
            LDA   $1000
            STA   $2000
            LDX   $3000
            STX   $4000
            LDY   $5000
            STY   $6000
; Absolute indexed
            LDA   $1000,X
            STA   $2000,X
            LDA   $3000,Y
            STA   $4000,Y
; Absolute long
            LDA   $011000
            STA   $022000
; Absolute long indexed
            LDA   $013000,X
; DP indirect
            LDA   ($10)
            STA   ($20)
; DP indirect indexed Y
            LDA   ($10),Y
            STA   ($20),Y
; DP indexed indirect X
            LDA   ($10,X)
            STA   ($20,X)
; DP indirect long
            LDA   [$10]
            STA   [$20]
; DP indirect long indexed Y
            LDA   [$10],Y
            STA   [$20],Y
; Stack relative
            LDA   $01,S
            STA   $03,S
; Stack relative indirect indexed Y
            LDA   ($05,S),Y
            STA   ($07,S),Y
; Accumulator
            ASL   A
            LSR   A
            ROL   A
            ROR   A
            INC   A
            DEC   A
; Implied
            TAX
            TAY
            TXA
            TYA
            TSX
            TXS
            TCD
            TDC
            TCS
            TSC
            NOP
            XBA
; Stack operations
            PHA
            PLA
            PHX
            PLX
            PHY
            PLY
            PHB
            PLB
            PHD
            PLD
            PHK
            PHP
            PLP
            RTS
