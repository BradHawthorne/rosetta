; LOOP-02 live vocabulary fixture: a disk-resident S16 that makes a stack-based
; GS/OS call GS/OS rejects (the fork records gsos_err=$0001) and then spins.
; The fork must report GSDIAG status=GSOS_ERROR; the program did not exit
; through crt0, so the driver must call that "crashed".

        KEEP    Loop02Err
        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

        SEGMENT 'Main',CODE

START   PROC
        PHK
        PLB
        REP     #$30
        LONGA     ON
        LONGI     ON
        PEA     $2010
        SEP     #$20
        LONGA     OFF
        PHK
        PLA
        REP     #$20
        LONGA     ON
        AND     #$00FF
        PHA
        PEA     Parms
        JSL     $E100B0
        LDA     #$E0E0
        STA     >$E11E00
_spin   BRA     _spin

Parms   DC.W    2
        DC.W    0
        DC.L    PathStr
PathStr DC.W    8
        DC.B    '/NO.SUCH'
        ENDP

        END
