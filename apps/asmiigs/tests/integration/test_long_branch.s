; Test: Long branches (BRL) and stack-relative addressing
; Exercises: BRL encoding, stack-relative modes, PEA/PER/PEI
            CLC
            XCE
            REP   #$30
            LONGA ON
            LONGI ON
; Stack-relative addressing
            LDA   $03,S          ; stack-relative
            STA   $05,S
            LDA   ($07,S),Y      ; stack-relative indirect indexed
; PEA/PER/PEI
            PEA   $1234          ; push effective absolute
            PER   skip1          ; push effective relative
            PEI   ($10)          ; push effective indirect
; Long branch forward
            BRL   skip1
            NOP
            NOP
            NOP
skip1       LDA   #$0001
; BIT immediate (size depends on M flag)
            BIT   #$00FF         ; 16-bit immediate
            SEP   #$20
            LONGA OFF
            BIT   #$42           ; 8-bit immediate
            LDA   #$80
            REP   #$20
            LONGA ON
; Long branch backward
            BRL   skip1
; Indirect addressing
            LDA   [$20]          ; direct page indirect long
            LDA   [$20],Y        ; DP indirect long indexed Y
            JML   [$0040]        ; jump indirect long
