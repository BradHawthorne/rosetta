; LOOP-02 live vocabulary fixture: a disk-resident S16 that executes BRK.
; The fork must report GSDIAG status=CRASH_BRK and the driver "crashed".

        KEEP    Loop02Brk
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
        LDA     #$B0B0
        STA     >$E11E00
        BRK     $00
_spin   BRA     _spin
        ENDP

        END
