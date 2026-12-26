* R9 regression: a DS whose SIZE expression is FORWARD-REFERENCED (unresolved in
* pass 1, resolved in pass 2) silently reserved 0 bytes on pass 1 and N bytes on
* pass 2 -> every later label drifted between passes, producing a corrupt OMF
* with NO diagnostic.  Post-fix: hard error "DS size must be defined before use".
* (A backward-defined EQU size is unaffected; only the genuine forward ref fires.)
        MACHINE 65816
buf     DS      BUFSZ           ; BUFSZ is defined LATER -> phase skew
after   NOP
BUFSZ   EQU     256
        END
