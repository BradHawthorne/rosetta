; Branch relaxation must not rewrite absolute low-address constants.
; This catches the case where a small numeric EQU value was mistaken
; for a code-derived label and shifted after BRA tightened.
        MACHINE 65816
        ORG $0000

start   BRA target
absval  EQU $0100
        DC I2'absval'
target  NOP
        END
