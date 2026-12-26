; LOOP-01 disk-resident GS/OS S16 application.
; ExpressLoad KEEP app installed as SYSTEM/START.
; Folds banner into sum16/xor8/len + magic at $E11E00/$E11E10; spins.

        KEEP    Loop01GSOS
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

        STZ     SumAcc
        LDY     #$0000
        LDX     #$0000

fold
        CPY     #BanLen
        BCS     fold_done
        LDA     Banner,Y
        AND     #$00FF
        STA     Temp
        CLC
        ADC     SumAcc
        STA     SumAcc
        TXA
        EOR     Temp
        AND     #$00FF
        TAX
        INY
        BRA     fold

fold_done
        LDA     SumAcc
        STA     >$E11E00
        SEP     #$20
        LONGA     OFF
        TXA
        STA     >$E11E02
        LDA     #BanLen
        STA     >$E11E03
        LDA     #'L'
        STA     >$E11E10
        LDA     #'0'
        STA     >$E11E11
        LDA     #'1'
        STA     >$E11E12
        LDA     #$00
        STA     >$E11E13
        REP     #$20
        LONGA     ON

_spin   BRA     _spin
        ENDP

        SEGMENT 'Data',DATA

SumAcc  DS.W    1
Temp    DS.W    1
Banner  DC.B    'XOSETTA-LOOP01'
BanLen  EQU     *-Banner

        END