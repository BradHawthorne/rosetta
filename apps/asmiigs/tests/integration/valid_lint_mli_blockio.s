* --lint fixture: a ProDOS MLI READ_BLOCK ($80) call.  READ_BLOCK does direct
* block I/O that BYPASSES the GS/OS FST drivers — exactly what the MLI->GS/OS
* migration linter flags.
*
* The "JSR $BF00 ; DB cmd ; DW paramblk" idiom is the canonical ProDOS-8 MLI
* call site; asmiigs detects the JSR $BF00 and inspects the following command
* byte.
*
*   Default (no flag):  the existing soft MLI warning fires (assembly succeeds).
*   --lint:             an additional dedicated "[lint] ... bypasses GS/OS FST
*                       drivers" finding is surfaced.  Assembly still SUCCEEDS
*                       (lint is additive — no emitted byte changes).
        MACHINE 65816
        JSR     $BF00           ; ProDOS-8 MLI entry
        DC      I1'$80'         ; READ_BLOCK command (FST-bypassing block I/O)
        DC      I2'parmblk'     ; pointer to the parameter block
parmblk DS      8
        END
