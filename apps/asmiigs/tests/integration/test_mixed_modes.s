; test_mixed_modes.s - Multiple segments with different initial modes
; Tests PROC-start mode and cross-segment mode handling

; Segment 1: Standard emulation-to-native entry
Seg1         PROC
            clc
            xce
            rep  #$30
            longa  on
            longi  on
            lda  #$ABCD
            ldx  #$1234
            sta  $2000
            stx  $2002
            sep  #$20           ; 8-bit M, 16-bit X
            longa  off
            lda  #$42
            ldx  #$5678
            sta  $2004
            stx  $2005
            rep  #$20           ; Back to 16-bit both
            longa  on
            lda  #$0000
            sec
            xce
            rtl
            ENDP

; Segment 2: Native 16-bit entry (no CLC/XCE)
Seg2         PROC
            LONGA ON
            LONGI ON
            lda  #$F00D
            tax
            lda  #$BABE
            tay
            lda  #$0000
            sep  #$30           ; Both 8-bit
            longa  off
            longi  off
            lda  #$11
            ldx  #$22
            ldy  #$33
            rep  #$30           ; Both 16-bit
            longa  on
            longi  on
            lda  #$0000
            rtl
            ENDP

; Segment 3: Native 16-bit M, 8-bit X entry
Seg3         PROC
            LONGA ON
            lda  #$FFFF
            ldx  #$AA
            ldy  #$BB
            sep  #$20           ; 8-bit M
            longa  off
            lda  #$CC
            rep  #$20           ; 16-bit M
            longa  on
            lda  #$EEEE
            rtl
            ENDP

            END
