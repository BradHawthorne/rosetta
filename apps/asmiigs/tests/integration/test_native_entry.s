; test_native_entry.s - Segment starting in native 16-bit mode
; Tests PROC-start LONGA/LONGI emission (no CLC/XCE prefix)
; The segment assumes the caller already entered native mode.

; Segment 1: starts in emulation, switches to native (standard pattern)
Entry        PROC
            clc
            xce
            rep  #$30
            longa  on
            longi  on
            lda  #$1234
            ldx  #$5678
            ldy  #$9ABC
            jsl  NativeFunc
            sec
            xce
            rtl
            ENDP

; Segment 2: starts directly in native 16-bit (no CLC/XCE)
; This tests PROC-start mode directive emission
NativeFunc   PROC
            LONGA ON
            LONGI ON
            pha
            phx
            phy
            lda  #$0001
            ldx  #$0002
            ldy  #$0003
            sta  $10
            stx  $12
            sty  $14
            sep  #$20
            longa  off
            lda  #$FF
            sta  $16
            rep  #$20
            longa  on
            lda  #$CAFE
            sta  $17
            ply
            plx
            pla
            rtl
            ENDP

            END
