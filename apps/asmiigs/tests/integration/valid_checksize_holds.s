* CheckSize fixture (ledger ASM-193): SMALL ($80) is within MAX ($100), so the
* check holds and the file assembles with no CheckSize diagnostic.
        MACHINE 65816
SMALL   EQU     $80
MAX     EQU     $100
        CheckSize SMALL,MAX
        NOP
        END
