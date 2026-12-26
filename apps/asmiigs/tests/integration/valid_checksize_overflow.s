* CheckSize fixture (ledger ASM-193).  BIG ($200) exceeds MAX ($100), so the
* "CheckSize BIG,MAX" assertion is VIOLATED: a located error and a non-zero
* exit, as Apple's CheckSize macro (AERROR, MPW 3.0 p. 182) makes it.
        MACHINE 65816
BIG     EQU     $200
MAX     EQU     $100
        CheckSize BIG,MAX
        NOP
        END
