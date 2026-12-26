; LOOPA-05 / audit A04 negative control for emulate_dpwrap_silicon.s.
; Same block, but VERIFY expects $11 -- the value at $0110, which is what
; the simulator returned before the emulation-mode direct-page wrap was
; modelled.  Silicon reads $0010 ($5A), so this VERIFY must FAIL.  If it
; passes, either the wrap regressed or the VERIFY check is dead.
         MACHINE 65816
MAIN     START
         ORG $2000
         LONGA OFF
         LONGI OFF
         EMULATE VERIFY,A=$11
         LDA #$5A
         STA $10
         LDA #$11
         STA $0110
         LDX #$20
         LDA $F0,X
         EMULATE_END
         NOP
         RTS
         END
