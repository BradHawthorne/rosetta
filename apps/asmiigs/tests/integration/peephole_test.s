; Peephole optimizer test patterns
; Assemble with -O to see optimizations

        PROC

; Pattern 1: PHA/PLA -> remove both
        PHA
        PLA

; Pattern 2: TAX/TXA -> remove both
        TAX
        TXA

; Pattern 3: INX/DEX -> remove both
        INX
        DEX

; Pattern 4: INY/DEY -> remove both
        INY
        DEY

; Pattern 5: CLC/CLC -> remove duplicate
        CLC
        CLC

; Pattern 6: SEC/SEC -> remove duplicate
        SEC
        SEC

; Pattern 7: NOP removal
        NOP
        NOP
        NOP

; Pattern 8: Consecutive LDA -> keep only second
        LDA #$00
        LDA #$42

; Pattern 9: Consecutive LDX -> keep only second
        LDX #$00
        LDX #$10

; Normal instructions that should not be optimized
        LDA #$55
        STA $2000
        LDX #$01
        STX $2001

        RTS

        ENDP
        END
