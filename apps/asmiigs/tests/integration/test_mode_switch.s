; test_mode_switch.s - Interleaved REP/SEP mode switches
; Tests LONGA/LONGI emission after each mode change

ModeSw       PROC
            clc
            xce
; Start in native mode, 8-bit both (after XCE, M=1 X=1)
            rep  #$30           ; Switch to 16-bit both
            longa  on
            longi  on
            lda  #$1111
            ldx  #$2222
            ldy  #$3333

            sep  #$20           ; Switch M to 8-bit, X stays 16-bit
            longa  off
            lda  #$AA
            ldx  #$4444
            ldy  #$5555

            sep  #$10           ; Switch X to 8-bit too (both 8-bit)
            longi  off
            lda  #$BB
            ldx  #$66
            ldy  #$77

            rep  #$10           ; Switch X to 16-bit, M stays 8-bit
            longi  on
            lda  #$CC
            ldx  #$8888
            ldy  #$9999

            rep  #$20           ; Switch M to 16-bit (both 16-bit again)
            longa  on
            lda  #$DEAD
            ldx  #$BEEF
            ldy  #$CAFE

; Test SEP with both bits
            sep  #$30           ; Both 8-bit
            longa  off
            longi  off
            lda  #$01
            ldx  #$02
            ldy  #$03

; Final: back to 16-bit
            rep  #$30
            longa  on
            longi  on
            lda  #$0000
            sec
            xce
            rtl
            ENDP

            END
