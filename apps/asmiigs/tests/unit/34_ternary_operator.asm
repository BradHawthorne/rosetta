* Test ternary operator (cond ? true_val : false_val)
* Rosetta v2.1.0 extension

        ORG $2000

* Define test conditions
TRUE    EQU 1
FALSE   EQU 0

* Basic ternary tests
val1    EQU TRUE ? $42 : $00        ; Should be $42
val2    EQU FALSE ? $42 : $00       ; Should be $00
val3    EQU 1 ? $AA : $BB           ; Should be $AA
val4    EQU 0 ? $AA : $BB           ; Should be $BB

* Ternary with expressions
val5    EQU (5 > 3) ? $FF : $00     ; Should be $FF (5 > 3 is true)
val6    EQU (2 > 7) ? $FF : $00     ; Should be $00 (2 > 7 is false)

* Nested ternary
val7    EQU TRUE ? (FALSE ? $11 : $22) : $33  ; Should be $22

* Use in code
        LDA #val1               ; Load $42
        LDA #val2               ; Load $00
        LDA #(TRUE ? $10 : $20) ; Inline ternary

        RTS

        END
