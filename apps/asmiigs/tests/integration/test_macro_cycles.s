; Test macro cycle counting
        MACHINE 65816
        LONGA   ON
        LONGI   ON

; Define a simple Add32 macro
        MACRO
&lab    _Add32 &dst,&src1,&src2
        clc
        lda &src1
        adc &src2
        sta &dst
        lda &src1+2
        adc &src2+2
        sta &dst+2
        MEND

; Use the macro
result  DS 4
src1    DS 4
src2    DS 4

        _Add32 result,src1,src2

        nop
        rts

        END
