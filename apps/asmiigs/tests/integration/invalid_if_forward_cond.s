* R10 regression: a FORWARD-REFERENCED IF condition (a plain symbol unresolved in
* pass 1 but resolved in pass 2) silently evaluated as FALSE on pass 1, so the set
* of assembled lines differed between passes -> pass-1 label addresses were wrong
* for pass 2 with NO diagnostic.  Post-fix: hard error "IF condition must be
* resolved before use".  NB the MPW &TYPE(...)='UNDEFINED' defined-test idiom and
* other never-resolving forms stay silently false (no skew) and must NOT trip this.
        MACHINE 65816
        IF      FEATURE         ; FEATURE is defined LATER -> condition flips
        NOP
        ENDIF
FEATURE EQU     1
        END
