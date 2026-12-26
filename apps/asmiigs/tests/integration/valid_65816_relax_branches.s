; ASM-FIX-001 Phase 1 regression fixture:
; Three forward-reference BRAs to a label that lives within 127 bytes.
; With --relax-branches OFF, pass 1 reserves 3 bytes (BRL) for each and
; pass 2 emits BRL: total code = 5 (setup) + 3*3 (three BRL) + 1 (target
; label's RTS) = 15 bytes of code before the label body.
; With --relax-branches ON, each BRA tightens to 2 bytes, saving 3 bytes
; cumulatively.  The run_relax_branches.cmake helper asserts the output
; file shrinks by exactly 3 bytes between the two runs.
        MACHINE 65816

start
        bra target
        nop
        bra target
        nop
        bra target
target
        rts
        END
