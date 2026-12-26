; Test: Multi-segment binary with different CPU modes
; Exercises: PROC/ENDP, mixed 8/16-bit segments, cross-references
Segment1    PROC
            CLC
            XCE
            REP   #$30
            LONGA   ON
            LONGI   ON
            LONGA ON
            LONGI ON
            LDA   #$0000
            LDX   #$0001
            LDY   #$0002
            JSR   sub1
            BRA   done1
sub1        PHA
            LDA   #$FFFF
            PLA
            RTS
done1       SEP   #$30
        LONGA   OFF
        LONGI   OFF
            SEC
            XCE
            BRK
            ENDP

Segment2    PROC
; This segment runs in emulation mode (8-bit)
            LDA   #$42
            STA   $00
            LDX   #$10
            LDY   #$20
loop2       DEX
            BNE   loop2
            JSR   sub2
            BRK
sub2        INC   $00
            RTS
            ENDP

Segment3    PROC
            CLC
            XCE
            REP   #$30
            LONGA   ON
            LONGI   ON
            LONGA ON
            LONGI ON
; 16-bit operations with various addressing modes
            LDA   #$1234
            STA   $2000
            LDA   $2000
            AND   #$00FF
            ORA   #$FF00
            EOR   #$5555
            ASL   A
            LSR   A
            ROL   A
            ROR   A
            RTS
            ENDP
