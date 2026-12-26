; Test: Block move instructions (MVN/MVP)
; Exercises: 3-byte block move encoding, native 16-bit mode
            CLC
            XCE
            REP   #$30
            LONGA ON
            LONGI ON
; Forward block move
            LDA   #$00FF         ; length - 1
            LDX   #$1000         ; source
            LDY   #$2000         ; destination
            MVN   $00,$00        ; move next (src bank, dst bank)
; Reverse block move
            LDA   #$007F         ; length - 1
            LDX   #$10FF         ; source end
            LDY   #$20FF         ; destination end
            MVP   $00,$00        ; move previous
; Done
            SEP   #$30
            SEC
            XCE
            BRK
