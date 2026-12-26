; ASM-FIX-001 equate-shift regression: `LABEL EQU *` creates a
; relocatable SYM_EQUATE tied to the current PC, so its value must
; shift when earlier relaxation tightens sites. Two forward BRA refs
; target `EQU *` labels; if relaxation skips the equate shift, the
; second reference would appear out of range after the first tightens
; and fail to tighten itself.
        MACHINE 65816

start
        bra target_a
        nop
        bra target_b
target_a EQU *
        nop
        nop
        nop
target_b EQU *
        rts
        END
