; ASM-FIX-001 Phase 2: forward-reference conditional branch tightens
; from inverted+BRL trampoline (5 bytes) back to short form (2 bytes).
; Two BEQ forward refs plus one BRA forward ref: expected savings =
; 2 * 3 + 1 * 1 = 7 bytes vs default-off build.
        MACHINE 65816

start
        lda #$01
        beq target          ; forward, 5 bytes without relax, 2 with
        nop
        lda #$02
        beq target          ; forward, 5 bytes without relax, 2 with
        nop
        bra target          ; forward, 3 bytes without relax, 2 with
target
        rts
        END
