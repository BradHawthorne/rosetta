; LOOPA-05 / audit A04: EMULATE blocks run in emulation mode (E=1, D=0)
; after lib65816_sim_reset.  W65C816S datasheet 7.2.1: with E=1 and DL=0
; the direct-page range is $0000-$00FF, so `LDA $F0,X` with X=$20 reads
; $0010 (the 6502 zero-page wrap), not $0110.  The silicon value is $5A;
; this block must VERIFY clean.  Its negative control is
; emulate_dpwrap_wrong.s, which expects the old (wrong) $11 and must fail.
         MACHINE 65816
MAIN     START
         ORG $2000
         LONGA OFF
         LONGI OFF
         EMULATE VERIFY,A=$5A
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
