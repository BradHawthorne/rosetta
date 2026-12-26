; Test: Jump tables and indirect jumps
; Exercises: JMP (abs,X), computed jumps, data tables
            CLC
            XCE
            REP   #$30
            LONGA ON
            LONGI ON
; Load index and jump through table
            LDA   #$0002
            ASL   A
            TAX
            JMP   (jtable,X)

jtable      DW    case0
            DW    case1
            DW    case2
            DW    case3

case0       LDA   #$0000
            BRA   done
case1       LDA   #$0001
            BRA   done
case2       LDA   #$0002
            BRA   done
case3       LDA   #$0003
done        STA   $00
; Indirect jump
            LDA   #case1
            STA   $10
            JMP   ($0010)
