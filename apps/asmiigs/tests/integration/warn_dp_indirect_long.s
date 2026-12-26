* Ledger ASM-02 regression.
*
* The 65816 has NO absolute-indirect-long mode.  `[expr]` and `[expr],Y` take a
* one-byte direct-page OFFSET and the CPU reads the 24-bit pointer from D plus
* that offset.  When `[label]` named a symbol that is not a DP offset, the
* assembler emitted the two-byte DP form with the operand set to the symbol's
* LOW BYTE -- `LDA [_ptr]` with `_ptr` at offset $CD encoded `A7 CD`, rc=0, no
* warning, and neither --strict-symbols nor --warn-mode caught it.
*
* A relocatable operand is always wrong here: the field is one byte, so no
* relocation could ever carry a full address into it.
*
* FATAL since 2026-08-29.  It was a located warning only while the shipped
* stdlib/runtime/rt.s still contained 35 instances of this exact defect
* (ledger RT-02) -- making it fatal then would have stopped the runtime
* building.  All twelve of those routines now use the guarded
* PHD / LDA #_base / TCD / [<0] / PLD idiom, so the guard is absolute: the
* assembly exits non-zero and writes no object.
*
* Both forms are here on purpose.  `[dp]` and `[dp],Y` are separate encodings
* and were separate mistakes in rt.s; a fixture covering one would not have
* caught a fix that missed the other.
        LONGA ON
        LONGI ON
prog    START
        LDA   [_ptr]
        STA   [_ptr],Y
        RTL
_ptr    DS    4
        END
